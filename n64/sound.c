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
 * With -DSOUND_CHECK every list is mixed here as well, in C, and the two results compared. */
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
enum { OUT = 2 * 1024, RING = 2 * LIST_STRETCHES }; /* values in a frame's output: a frame is 368 pairs, and a list may hold a little more */
static struct {
    int16_t out[OUT];
    int at, n, made;       /* where its list is in the ring, its entries, the values they will give; made = 0: nothing on its way */
    rspq_syncpoint_t sent;
} turn[TURNS] __attribute__((aligned(16)));
static Stretch ring[RING] __attribute__((aligned(16))); /* written and read past the cache, like the outputs */
static int now;            /* the one being written */
static int16_t pcm[24][32] __attribute__((aligned(16))); /* the second processor's own: the block every voice is in, expanded */
static uint32_t overlay;
unsigned sound_made, sound_taken;
int sound_peak;

DEFINE_RSP_UCODE(rsp_sound);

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
    if (spu_dirty_lo < spu_dirty_hi) { /* recordings uploaded since the last list: the other processor reads them from memory */
        data_cache_hit_writeback(spu_ram + spu_dirty_lo, spu_dirty_hi - spu_dirty_lo);
        spu_dirty_lo = sizeof spu_ram; spu_dirty_hi = 0;
    }
    rspq_write(overlay, 0, PhysicalAddr(l->stretch), n, PhysicalAddr(pcm), PhysicalAddr(out));
}

void sound_open(void)
{
    spu_ram_at = PhysicalAddr(spu_ram); /* before the first list is written: it carries addresses in it */
    data_cache_hit_writeback_invalidate(turn, sizeof turn);
    data_cache_hit_writeback_invalidate(ring, sizeof ring);
    begin();
}

#ifdef SOUND_CHECK
static void compare(int k)
{
    static int16_t here[OUT];
    static unsigned long same, wrong, looks;
    const int16_t *there = UncachedAddr(turn[k].out);
    int i;
    spu_list_mix(UncachedAddr(&ring[turn[k].at]), turn[k].n, here);
    for (i = 0; i < turn[k].made; i++) if (here[i] == there[i]) same++; else if (!wrong++) debugf("sound: value %d is %d, should be %d\n", i, there[i], here[i]);
    if (++looks % 60 == 0) debugf("sound check: %lu values the same, %lu not\n", same, wrong);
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
}

void sound_frame(void)
{
    int i, k;
    turn[now].n = spu_list_n;
    turn[now].made = spu_out_n;
    if (spu_out_n) {
        sound_mix((const SoundList *)&ring[turn[now].at], spu_list_n, turn[now].out);
        turn[now].sent = rspq_syncpoint_new();
        rspq_flush();
    }
    for (i = 1; i <= TURNS; i++) { /* from the oldest on, those that are ready; only the first has to be: its output is the next to be written */
        k = (now + i) % TURNS;
        if (!turn[k].made) continue;
        if (i > 1 && !rspq_syncpoint_check(turn[k].sent)) break;
        take(k);
    }
    now = (now + 1) % TURNS;
    begin();
}
