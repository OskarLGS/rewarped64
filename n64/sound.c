/* Sound: the sound chip's lists (Stretch in r64.h) handed to the second processor.
 *
 * Three lists and three outputs take turns. While the game writes this frame's, those of the frames before
 * are mixed, in their turn among the drawing commands that share the second processor; so the sound is heard
 * a frame or two late. With only two, this processor had to stand and wait for the drawing. All of it is written and read past the cache: nothing here is read twice, and
 * the other processor does not look into our cache.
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
enum { OUT = 2 * 1024 }; /* values in a frame's output: a frame is 368 pairs, and a list may hold a little more */
static struct {
    SoundList list;
    int16_t out[OUT];
    int n, made;           /* entries in the list, values they will give; 0: nothing on its way */
    rspq_syncpoint_t sent;
} turn[TURNS] __attribute__((aligned(16)));
static int now;            /* the one being written */
static int16_t pcm[24][32] __attribute__((aligned(16))); /* the second processor's own: the block every voice is in, expanded */
static uint32_t overlay;
unsigned sound_made, sound_taken;
int sound_peak;

DEFINE_RSP_UCODE(rsp_sound);

static void begin(void)
{
    spu_list_start(UncachedAddr(&turn[now].list));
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
    begin();
}

#ifdef SOUND_CHECK
static void compare(int k)
{
    static int16_t here[OUT];
    static unsigned long same, wrong, looks;
    const int16_t *there = UncachedAddr(turn[k].out);
    int i;
    spu_list_mix(UncachedAddr(&turn[k].list), turn[k].n, here);
    for (i = 0; i < turn[k].made; i++) if (here[i] == there[i]) same++; else if (!wrong++) debugf("sound: value %d is %d, should be %d\n", i, there[i], here[i]);
    if (++looks % 60 == 0) debugf("sound check: %lu values the same, %lu not\n", same, wrong);
}
#endif

void sound_frame(void)
{
    int i, j, k;
    turn[now].n = spu_list_n;
    turn[now].made = spu_out_n;
    if (spu_out_n) {
        sound_mix(&turn[now].list, spu_list_n, turn[now].out);
        turn[now].sent = rspq_syncpoint_new();
        rspq_flush();
    }
    for (i = 1; i <= TURNS; i++) { /* from the oldest on, those that are ready; only the first has to be: its place is the next to be written */
        k = (now + i) % TURNS;
        if (!turn[k].made) continue;
        while (!rspq_syncpoint_check(turn[k].sent)) { /* not rspq_syncpoint_wait: see draw_wait */
            if (i > 1) goto out;
            rspq_flush();
        }
#ifdef SOUND_CHECK
        compare(k);
#endif
        {
            /* While the game runs slower than the real thing there is not enough sound, and it comes out in
             * bursts with silence between: nothing to do about that but run faster. */
            const int16_t *out = UncachedAddr(turn[k].out);
            sound_taken += (unsigned)audio_push(out, turn[k].made / 2, true);
            sound_made += (unsigned)turn[k].made / 2;
            for (j = 0; j < turn[k].made; j += 16) if (abs(out[j]) > sound_peak) sound_peak = abs(out[j]); /* a look here and there */
        }
        turn[k].made = 0;
    }
out:
    now = (now + 1) % TURNS;
    begin();
}
