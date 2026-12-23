/* Sound: the sound chip's lists (Stretch in r64.h) handed to the second processor.
 *
 * Three lists and three outputs take turns. While the game writes this frame's, those of the frames before
 * are mixed, in their turn among the drawing commands that share the second processor; so the sound is heard
 * a frame or two late. With only two, this processor had to stand and wait for the drawing. All of it is written and read past the cache: nothing here is read twice, and
 * the other processor does not look into our cache.
 *
 * The lists share one ring of entries: a frame's list starts where the one before ended, or back at the start
 * when that leaves it more room (begin). Most lists are short (about 100 entries in
 * level 1, the longest seen 1,230), so the ring holds two of the longest instead of each turn keeping that
 * much for itself: 40 KB less.
 *
 * With -DSOUND_CHECK every list is mixed here as well, in C, and the two results compared; and a sum of all that was
 * played is printed, for tools/wavsum.py to compare with a file of the PC's. */
#include <libdragon.h>
#ifdef SOUND_CHECK
#include "../runtime/spu_list.h"
#else
#include "../runtime/r64.h"
#endif
#include "sound.h"

#ifndef TURNS
#define TURNS 3
#endif
#ifdef SOUND_CART
enum { RING = 3 * LIST_STRETCHES }; /* the ends of the lines of recordings are entries too, and a level with 550 a frame lost a few; now none up to 900 */
#else
enum { RING = 2 * LIST_STRETCHES };
#endif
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
static Stretch ring[RING] __attribute__((aligned(16))); /* written and read past the cache, like the outputs */
static int now;            /* the one being written */
static int16_t pcm[24][32] __attribute__((aligned(16))); /* the second processor's own: the block every voice is in, expanded */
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

static void begin(void)
{
    int before = (now + TURNS - 1) % TURNS, at = turn[before].at + turn[before].n, room = RING - at, start = RING, i;
    /* Two places it can go: after the last list, up to the end or to a list not mixed yet that lies ahead; or
     * back at the start, up to the first list not mixed yet. The larger one. (Going back as soon as fewer than
     * a whole list's worth were left at the end threw that end away, and a list of the frame before could
     * still be at the start: at 50 frames a second, with lists of 900 entries, whole frames went unheard.)
     * Nobody waits for a list to be mixed: that would be waiting for the drawing (see "Waiting for nothing", docs/06). */
    for (i = 1; i < TURNS; i++) {
        int t = (now + i) % TURNS;
        if (!turn[t].made) continue;
        if (turn[t].at >= at && turn[t].at - at < room) room = turn[t].at - at;
        if (turn[t].at < start) start = turn[t].at;
    }
    if (room < LIST_STRETCHES && start > room) at = 0, room = start;
    turn[now].at = at;
    spu_list_start(UncachedAddr(&ring[at]));
    spu_list_room = room < LIST_STRETCHES ? room : LIST_STRETCHES; /* what does not fit is not heard (spu_list_lost) */
    spu_out = UncachedAddr(turn[now].out);
    spu_out_max = OUT;
    spu_out_n = 0;
}

void sound_mix(const SoundList *l, int n, int16_t *out)
{
    static int open;
    if (!open++) { /* the other processor's pool: our cache must not hold lines of it that could be written back over its work */
        overlay = rspq_overlay_register(&rsp_sound);
        data_cache_hit_writeback_invalidate(pcm, sizeof pcm);
    }
#ifndef SOUND_CART
    if (spu_dirty_lo < spu_dirty_hi) { /* recordings uploaded since the last list: the other processor reads them from memory */
        data_cache_hit_writeback(spu_ram + spu_dirty_lo, spu_dirty_hi - spu_dirty_lo);
        spu_dirty_lo = sizeof spu_ram; spu_dirty_hi = 0;
    }
#endif
    rspq_write(overlay, 0, PhysicalAddr(l->stretch), n, PhysicalAddr(pcm), PhysicalAddr(out));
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
    static uint32_t sum = 2166136261u; /* of all that was played, to compare with the PC's (R64_WAV): FNV, 16 bits at a time */
    const int16_t *there = UncachedAddr(turn[k].out);
    int i;
    spu_list_mix(UncachedAddr(&ring[turn[k].at]), turn[k].n, here);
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
    sound_taken += (unsigned)audio_push(out, turn[k].made / 2, true);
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
        sound_mix((const SoundList *)&ring[turn[k].at], turn[k].n, turn[k].out);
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
        sound_mix((const SoundList *)&ring[turn[now].at], spu_list_n, turn[now].out);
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
}
