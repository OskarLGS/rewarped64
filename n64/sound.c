/* Sound: the sound chip's lists (Stretch in r64.h) handed to the second processor.
 *
 * Three lists and three outputs take turns. While the game writes this frame's, those of the frames before
 * are mixed, in their turn among the drawing commands that share the second processor; so the sound is heard
 * a frame or two late. With only two, this processor had to stand and wait for the drawing. All of it is written and read past the cache: nothing here is read twice, and
 * the other processor does not look into our cache.
 *
 * The lists share one ring of entries: a frame's list starts where the one before ended, and one that gets to the end goes
 * on at the start; both processors know how (spu_list_end in runtime/spu.c, TO_END in rsp_sound.S). So all of the ring serves,
 * whatever the lengths. Most lists are short (about 100 entries in level 1, 560 in the busiest place, the longest seen
 * 1,275), and the ring holds two of the longest, or three of 850.
 *
 * With -DSOUND_CHECK every list is mixed here as well, in C, and the two results compared; and a sum of all that was
 * played is printed, to compare two ROMs. */
#include <libdragon.h>
#ifdef SOUND_CHECK
#include "../runtime/spu_list.h"
#else
#include "../runtime/r64.h"
#endif
#include "sound.h"

#ifndef SOUND_MOST /* pieces of sound kept, at most; more than usual: see sound_level_begins */
#ifdef R64_POOL
#define SOUND_MOST 35
#else
#define SOUND_MOST 19
#endif
#endif
#ifndef SCREEN_PICTURES
#define SCREEN_PICTURES 3
#endif
#ifndef TURNS
#define TURNS 3
#endif
enum { RING = spu_list_back, EIGHT = 8 }; /* the other processor brings eight entries at a time: every list starts at a multiple */
enum { OUT = 2 * 1024 }; /* values in a frame's output: a frame is 368 pairs, and a list may hold a little more */
static struct {
    int16_t out[OUT] __attribute__((aligned(16))); /* the other processor writes 8 bytes at a time */
    int at, n, made;       /* where its list is in the ring, its entries, the values they will give; made = 0: nothing on its way */
    rspq_syncpoint_t sent;
#ifdef SOUND_CART
    uint32_t no, needs;    /* its number, and the last fetch from the cartridge that it cannot be mixed before */
    int asked;             /* handed to the other processor */
#endif
} turn[TURNS] __attribute__((aligned(16)));
static struct {
    int16_t pcm[24][32];   /* the second processor's own: the block every voice is in, expanded */
    Stretch ring[RING];    /* written and read past the cache, like the outputs. Right after pcm: that is how rsp_sound.S finds its start */
} store __attribute__((aligned(16)));
_Static_assert(offsetof(__typeof__(store), ring) == 0x600, "rsp_sound.S has this figure");
#define ring store.ring
static int now;            /* the one being written */
static uint32_t overlay;
unsigned sound_made, sound_taken;
int sound_peak;

DEFINE_RSP_UCODE(rsp_sound);

#ifdef SOUND_CART
/* The recordings come from the cartridge while the game goes on: whoever wants a line writes it down here (spu_fetch,
 * called by runtime/spu_cart.c), and the cartridge's own interrupt, at the end of each transfer, starts the next. Others
 * use the cartridge too (the game's pages): between two of theirs one of ours may go, and nobody notices. */
enum { FETCHES = 256 }; /* more than are ever on their way: a place is not given to another line until the list that uses it is mixed */
static struct { uint32_t place, at; } wanted[FETCHES];
static volatile uint32_t asked, started, done; /* counted from the start; the fetch number n is wanted[n % FETCHES] */
static uint32_t sounds_at;                     /* where the recordings are in the cartridge */
unsigned sound_late;                           /* lists that had to wait a frame for their recordings; and this processor for them */
unsigned sound_stood;

static void next_fetch(void) /* with interrupts off */
{
    if (*PI_STATUS & 3) return; /* busy, with ours or another's: its end will bring us back here */
    done = started;
    if (started == asked) return;
    started++;
    dma_read_raw_async(spu_room + wanted[started % FETCHES].place, sounds_at + wanted[started % FETCHES].at, SPU_LINE);
}

void spu_fetch(uint32_t place, uint32_t at)
{
    while (asked - done >= FETCHES - 1) {}
    wanted[(asked + 1) % FETCHES].place = place;
    wanted[(asked + 1) % FETCHES].at = at;
    disable_interrupts();
    asked++;
    next_fetch();
    enable_interrupts();
}

uint32_t sound_fetched(void) { return done; }
#endif

/* The way out to the loudspeakers. The SDK has one, but in buffers of 40 ms: and as it is there that the game waits when it is ahead, some pictures
 * came 15 ms after the one before and others 79 (docs/06, "Two turns each"). Here the pieces are of half a frame of the game. */
enum { PAIRS = 184, USUAL = 19 /* 158 ms: as much as the SDK kept */, PIECES = SOUND_MOST, DRY = 5 /* once it has run out, how many to have before it starts again */ };
#ifndef LOW_SOUND
#define LOW_SOUND 4 /* pieces: see fed (-DLOW_SOUND=-1: never) */
#endif
static int16_t (*pieces)[PAIRS * 2];
static volatile unsigned filled, given, heard; /* pieces, counted from the start: written whole, handed to the sound's chip, played */
int sound_keeps = USUAL;
unsigned sound_dry;                            /* times it ran out: silence, which is heard */
static int sound_out_of = 1, sound_most;
uint32_t sound_silent;                         /* and how long all of that, in ticks */
static int in_piece;                           /* values in the one being written */
static volatile uint32_t *const AI = (volatile uint32_t *)0xA4500000;

static void feed(void) /* in the chip's interrupt, or with interrupts off */
{
    static uint32_t last; /* when the piece that plays began: the chip says that, and nothing when the last one ends */
    const uint32_t state = AI[3];
    const unsigned were = heard;
    if (exception_reset_time() > RESET_TIME_LENGTH - TICKS_FROM_MS(20)) return; /* the reset button: nothing may be on its way when the console goes */
    if (given - heard > 1 && !(state >> 31)) heard++;
    if (given - heard > 0 && !(state >> 30 & 1)) heard++;
    if (given != heard) { if (heard != were) last = C0_COUNT(); }
    else { /* it ran out: as much as there can be */
        if (sound_keeps < USUAL) sound_keeps = USUAL;
        if (!sound_out_of) sound_dry++;
        sound_out_of = 1;
        if (filled - given < DRY) return;
        if (last) sound_silent += C0_COUNT() - last - 46875 * 8345 / 1000;
        last = C0_COUNT();
    }
    while (given != filled && given - heard < 2) {
        AI[0] = PhysicalAddr(pieces[given % PIECES]);
        MEMORY_BARRIER();
        AI[1] = sizeof pieces[0];
        MEMORY_BARRIER();
        AI[2] = 1;
        given++; sound_out_of = 0;
    }
}
static void take(int k);
/* In one long picture the sound runs low while two frames of it are ready, mixed by the other processor, and nobody hands them over: that was done
 * only after each frame of the game. So when there is little left, the sound chip's own interrupt takes them. */
static volatile int framing; /* sound_frame is at it */
static void fed(void)
{
    int i;
    for (i = 1; i < TURNS && !framing && sound_has() <= LOW_SOUND; i++) {
        const int k = (now + i) % TURNS; /* from the oldest on */
        if (!turn[k].made) continue;
#ifdef SOUND_CART
        if (!turn[k].asked) break;
#endif
        if (!rspq_syncpoint_check(turn[k].sent)) break;
        take(k);
    }
    feed();
}
static __attribute__((noinline)) void sound_wait(void) { while ((int)(filled - heard) >= sound_keeps) {} } /* a function for the profile's sake: here is what is left of each frame */
static void play(const int16_t *from, int n)
{
    while (n) {
        int some = PAIRS * 2 - in_piece;
        if (!in_piece) sound_wait();
        if (some > n) some = n;
        memcpy(pieces[filled % PIECES] + in_piece, from, (size_t)some * 2);
        from += some; n -= some; in_piece += some;
        if (in_piece < PAIRS * 2) break;
        in_piece = 0;
        disable_interrupts();
        filled++;
        if ((int)(filled - heard) > sound_most) sound_most = (int)(filled - heard);
        feed();
        enable_interrupts();
    }
}
/* How fast it plays: 22,050 pairs a second, or rather as many as the game makes in one turn of the screen, which is 0.3% slower (59.83 turns a second,
 * 59.94 in the big sizes). With exactly 22,050 the game would go a little faster than the screen, and every eleven seconds a picture would get one turn. */
void sound_rate(void)
{
    const volatile uint32_t *const vi = (volatile uint32_t *)0xA4400000;
    const int tv = get_tv_type(), clock = tv == TV_PAL ? 49656530 : tv == TV_MPAL ? 48628316 : 48681818;
    const int plain = (clock + 11025) / 22050, turns = (int)((vi[7] & 0xFFF) + 1) * (int)((vi[6] & 0x3FF) + 1) / (hw_pal ? 882 : 735);
    AI[4] = (uint32_t)(abs(turns - plain) * 50 < plain ? turns : plain) - 1;
    AI[5] = 15;
}
int sound_has(void) { return (int)(filled - heard); }
int sound_behind(void) { return sound_has() < sound_keeps - (SCREEN_PICTURES == 2 ? 4 : 6); } /* just before the frame's sound is written it has two less, and the picture's other frame two more */
void sound_less(void) /* if it is the screen that holds the game back, there is never as much as may be kept: a piece less than there has been, then */
{
    if (sound_keeps > sound_most) sound_keeps = sound_most;
    if (sound_keeps > USUAL - 5) sound_keeps--;
    else sound_keeps = USUAL - 5;
    sound_most = 0;
}
#if SOUND_MOST > 19
/* A level file has just come. What is ahead is known: some seconds with all the time in the world, and then the camera goes where nothing has been drawn
 * yet, and one picture after another is late. So for those seconds more sound is made beforehand, and afterwards it goes back, a piece every half second. */
static unsigned long level_since;
void sound_level_begins(void) { level_since = hw_frames; sound_keeps = PIECES; }
static void sound_back_to_usual(void)
{
    if (sound_keeps > USUAL && hw_frames - level_since > 240 && (hw_frames % 30 == 0 || sound_has() + 7 < sound_keeps)) sound_keeps--; /* (when all goes well there are two to four less than that here) */
}
#else
#define sound_back_to_usual() ((void)0)
#endif
void sound_out(void)
{
    int16_t *room = malloc_uncached_aligned(16, PIECES * sizeof *pieces + 64);
    int i;
    if (!room) fatal("no memory for the sound's way out");
    for (i = 1; i <= PIECES; i++) if (!((uint32_t)(uintptr_t)(room + i * PAIRS * 2) & 0x1FFF)) { room += 8; i = 0; } /* a piece that ends just there confuses the chip */
    pieces = (void *)room;
    sound_rate();
    register_AI_handler(fed);
    set_AI_interrupt(1);
}

static void begin(void)
{
    int before = (now + TURNS - 1) % TURNS, at = turn[before].at + ((turn[before].n + EIGHT - 1) & -EIGHT), room = RING, i;
    /* All that the lists not mixed yet leave, from the oldest of them to the last one.
     * Nobody waits for a list to be mixed: that would be waiting for the drawing (see "Waiting for nothing", docs/06). */
    if (at >= RING) at -= RING;
    for (i = 1; i < TURNS; i++) {
        int t = (now + i) % TURNS;
        if (turn[t].made || room < RING) room -= (turn[t].n + EIGHT - 1) & -EIGHT;
    }
    turn[now].at = at;
    spu_list_start(UncachedAddr(&ring[at]));
    spu_list_end = RING - at;
    spu_list_room = room < LIST_STRETCHES ? room : LIST_STRETCHES; /* what does not fit is not heard (spu_list_lost) */
    spu_out = UncachedAddr(turn[now].out);
    spu_out_max = OUT;
    spu_out_n = 0;
}

void sound_mix(const Stretch *l, int n, int16_t *out)
{
    static int open;
    if (!open++) { /* the other processor's pool: our cache must not hold lines of it that could be written back over its work */
        overlay = rspq_overlay_register(&rsp_sound);
        data_cache_hit_writeback_invalidate(store.pcm, sizeof store.pcm);
    }
#ifndef SOUND_CART
    if (spu_dirty_lo < spu_dirty_hi) { /* recordings uploaded since the last list: the other processor reads them from memory */
        data_cache_hit_writeback(spu_ram + spu_dirty_lo, spu_dirty_hi - spu_dirty_lo);
        spu_dirty_lo = sizeof spu_ram; spu_dirty_hi = 0;
    }
#endif
    rspq_write(overlay, 0, PhysicalAddr(l), (l >= ring && l < ring + RING ? (uint32_t)(ring + RING - l) / EIGHT << 16 : 0) | (uint32_t)n, PhysicalAddr(store.pcm), PhysicalAddr(out));
}

void sound_open(void)
{
#ifdef SOUND_CART
    spu_ram_at = PhysicalAddr(spu_room);
    data_cache_hit_writeback_invalidate(spu_room, sizeof spu_room);
    sounds_at = (dfs_rom_addr("disc.bin") & 0x1FFFFFFF) + pack_sounds;
    register_PI_handler(next_fetch);
    set_PI_interrupt(1);
#else
    spu_ram_at = PhysicalAddr(spu_ram); /* before the first list is written: it carries addresses in it */
#endif
    data_cache_hit_writeback_invalidate(turn, sizeof turn);
    data_cache_hit_writeback_invalidate(ring, sizeof ring);
    begin();
}

#ifdef SOUND_CHECK
static void compare(int k)
{
    static int16_t here[OUT];
    static unsigned long same, wrong, looks, values;
    static uint32_t sum = 2166136261u; /* of all that was played, to compare two ROMs: FNV, 16 bits at a time */
    const int16_t *there = UncachedAddr(turn[k].out);
    int i;
    static SoundList whole; /* in one piece */
    for (i = 0; i < turn[k].n; i++) whole.stretch[i] = ((Stretch *)UncachedAddr(ring))[(turn[k].at + i) % RING];
    spu_list_mix(&whole, turn[k].n, here);
    for (i = 0; i < turn[k].made; i++) if (here[i] == there[i]) same++; else if (!wrong++) debugf("sound: value %d is %d, should be %d\n", i, there[i], here[i]);
    for (i = 0; i < turn[k].made; i++) sum = (sum ^ (uint16_t)there[i]) * 16777619u;
    values += (unsigned long)turn[k].made;
    if (++looks % 60 == 0) debugf("sound check: %lu values the same, %lu not; the first %lu sum %08lX\n", same, wrong, values, (unsigned long)sum);
}
#endif

static void take(int k) /* waits for turn k to be mixed, and plays it */
{
    int j;
    const int16_t *out = UncachedAddr(turn[k].out);
    while (!rspq_syncpoint_check(turn[k].sent)) rspq_flush(); /* not rspq_syncpoint_wait: see draw_wait */
#ifdef SOUND_CHECK
    compare(k);
#endif
    /* While the game runs slower than the real thing there is not enough sound, and it comes out in
     * bursts with silence between: nothing to do about that but run faster. */
    play(out, turn[k].made);
    sound_taken += (unsigned)turn[k].made / 2;
    sound_made += (unsigned)turn[k].made / 2;
    for (j = 0; j < turn[k].made; j += 16) if (abs(out[j]) > sound_peak) sound_peak = abs(out[j]); /* a look here and there */
    turn[k].made = 0;
#ifdef SOUND_CART
    spu_mixed_no = turn[k].no;
#endif
}

#ifdef SOUND_CART
/* Hands over the lists written so far, in their order, up to the first whose recordings are not all here yet: that one
 * and those after it stay for the next frame. All: waits for them, because the oldest is wanted now. */
static void hand_over(int all)
{
    int i, k;
    for (i = 1; i <= TURNS; i++) {
        k = (now + i) % TURNS;
        if (!turn[k].made || turn[k].asked) continue;
        if ((int32_t)(done - turn[k].needs) < 0) {
            if (!all) { sound_late++; return; }
            sound_stood++;
            while ((int32_t)(done - turn[k].needs) < 0) {}
        }
        sound_mix(&ring[turn[k].at], turn[k].n, turn[k].out);
        turn[k].sent = rspq_syncpoint_new();
        turn[k].asked = 1;
        rspq_flush();
        all = 0;
    }
}
#endif

void sound_frame(void)
{
    int i, k;
    framing = 1; MEMORY_BARRIER();
    sound_back_to_usual();
    turn[now].n = spu_list_n;
    turn[now].made = spu_out_n;
#ifdef SOUND_CART
    turn[now].no = spu_list_no;
    turn[now].needs = spu_needs ? spu_needs : done;
    turn[now].asked = 0;
    k = (now + 1) % TURNS; /* the oldest */
    hand_over(turn[k].made && !turn[k].asked);
#else
    if (spu_out_n) {
        sound_mix(&ring[turn[now].at], spu_list_n, turn[now].out);
        turn[now].sent = rspq_syncpoint_new();
        rspq_flush();
    }
#endif
    for (i = 1; i <= TURNS; i++) { /* from the oldest on, those that are ready; only the first has to be: its output is the next to be written */
        k = (now + i) % TURNS;
        if (!turn[k].made) continue;
#ifdef SOUND_CART
        if (!turn[k].asked) break;
#endif
        if (i > 1 && !rspq_syncpoint_check(turn[k].sent)) break;
        take(k);
    }
    now = (now + 1) % TURNS;
    begin();
    MEMORY_BARRIER(); framing = 0;
}
