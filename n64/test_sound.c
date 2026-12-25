/* The sound chip's checks (runtime/test_spu.c) as a ROM of its own, with the lists mixed by the second
 * processor: voices drawn by lot, and every sample must be the one the sound chip's own road gives.
 * No game in it. From the MSYS2 shell: make -C n64 test_sound.z64, then run it in the emulator. */
#include <libdragon.h>
#include "../runtime/r64.h"
#include "sound.h"

static void mix(SoundList *l, int n, int16_t *out)
{
    rspq_syncpoint_t s;
    data_cache_hit_writeback_invalidate(l, sizeof *l);
    data_cache_hit_writeback_invalidate(out, (unsigned long)spu_out_max * 2);
    sound_mix(l->stretch, n, out);
    s = rspq_syncpoint_new();
    do rspq_flush(); while (!rspq_syncpoint_check(s)); /* not rspq_wait: see draw_wait in draw.c */
}
#define MIX mix
#define RUNS 12 /* a fraction of the PC's: this takes a while here */
#define main checks
#define printf debugf
#include "../runtime/test_spu.c"
#undef main

int main(void)
{
    debug_init_isviewer();
    rspq_init();
    spu_ram_at = PhysicalAddr(spu_ram);
    checks();
    debugf("sound: all checks passed\n");
    for (;;) {}
}
