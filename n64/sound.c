/* Sound: the sound chip's lists (Stretch in r64.h) handed to the second processor.
 *
 * Two lists and two outputs take turns. While the game writes this frame's, the other one, of the frame
 * before, is mixed, in its turn among the drawing commands that share the second processor; so the sound
 * is heard one frame late. All of it is written and read past the cache: nothing here is read twice, and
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

enum { OUT = 2 * 1024 }; /* values in a frame's output: a frame is 368 pairs, and a list may hold a little more */
static struct {
    SoundList list;
    int16_t out[OUT];
    int n, made;           /* entries in the list, values they will give; 0: nothing on its way */
    rspq_syncpoint_t sent;
} turn[2] __attribute__((aligned(16)));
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
    if (!open++) overlay = rspq_overlay_register(&rsp_sound);
    rspq_write(overlay, 0, PhysicalAddr(l->stretch), n, PhysicalAddr(pcm), PhysicalAddr(out));
}

void sound_open(void)
{
    data_cache_hit_writeback_invalidate(turn, sizeof turn);
    data_cache_hit_writeback_invalidate(pcm, sizeof pcm);
    begin();
}

#ifdef SOUND_CHECK
static void compare(int k)
{
    static int16_t here[OUT];
    static unsigned long same, wrong;
    const int16_t *there = UncachedAddr(turn[k].out);
    int i;
    spu_list_mix(UncachedAddr(&turn[k].list), turn[k].n, here);
    for (i = 0; i < turn[k].made; i++) if (here[i] == there[i]) same++; else if (!wrong++) debugf("sound: value %d is %d, should be %d\n", i, there[i], here[i]);
    if (hw_frames % 60 == 0) debugf("sound check: %lu values the same, %lu not\n", same, wrong);
}
#endif

void sound_frame(void)
{
    int k = now ^ 1, i;
    if (turn[k].made) { /* the frame before: done long ago, unless drawing holds everything up */
        const int16_t *out = UncachedAddr(turn[k].out);
        while (!rspq_syncpoint_check(turn[k].sent)) rspq_flush(); /* not rspq_syncpoint_wait: see draw_wait */
#ifdef SOUND_CHECK
        compare(k);
#endif
        /* While the game runs slower than the real thing there is not enough sound, and it comes out in
         * bursts with silence between: nothing to do about that but run faster. */
        sound_taken += (unsigned)audio_push(out, turn[k].made / 2, false);
        sound_made += (unsigned)turn[k].made / 2;
        for (i = 0; i < turn[k].made; i += 16) if (abs(out[i]) > sound_peak) sound_peak = abs(out[i]); /* a look here and there */
        turn[k].made = 0;
    }
    turn[now].n = spu_list_n;
    turn[now].made = spu_out_n;
    if (spu_out_n) {
        sound_mix(&turn[now].list, spu_list_n, turn[now].out);
        turn[now].sent = rspq_syncpoint_new();
        rspq_flush();
    }
    now = k;
    begin();
}
