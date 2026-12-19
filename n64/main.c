/* The game's core on the N64: the translated executable and the machine around it, with
 * no picture, sound or controller yet. It runs a fixed number of instructions and prints
 * the same state number as the PC trace program, so the two can be compared: if they
 * agree, the console is running the same game. Text goes to the emulator's debug channel.
 *
 * The disc image and the executable are files inside the ROM (see the Makefile). */
#include <libdragon.h>
#include "r64.h"

/* ponytail: no translated level-file code yet (it does not fit in 8 MB next to everything
 * else until it is loaded per level); the interpreter runs that code, with the same result. */
const struct level_unit level_units[1];
const struct level_key level_keys[1];
const uint32_t level_nkeys = 0;

#define MILLIONS 20 /* compare with: trace.exe <executable> <image> 20 */

int main(void)
{
    uint64_t n = 0;
    uint32_t t0;

    debug_init_isviewer();
    console_init();
    console_set_debug(true); /* what the runtime prints goes to the debug channel too */
    debugf("rewarped64: %d MB\n", get_memory_size() >> 20);
    if (dfs_init(DFS_DEFAULT_LOCATION) != DFS_ESUCCESS) { debugf("no files in the ROM\n"); for (;;) {} }

    cd_open("rom:/disc.bin");
    card_open(0);
    kernel_init();
    spu_init();
    interp_pc = load_exe("rom:/game.exe");
    t0 = get_ticks_ms();
    while (n < MILLIONS * 1000000ull && interp_pc != RETURN_TO_HOST) { /* whole frames, like the trace program */
        unsigned long frame = hw_frames;
        pad_buttons = 0xFFFF;
        interp_stop = 0;
        while (hw_frames == frame && interp_pc != RETURN_TO_HOST) n += interp_run(interp_pc, ~0ull);
        if (hw_frames % 10 == 0) debugf("frame %lu\n", hw_frames);
    }
    debugf("ran %llu instructions in %lu ms\n", (unsigned long long)n, (unsigned long)(get_ticks_ms() - t0));
    debugf("state after %lu frames: %016llX\n", hw_frames, (unsigned long long)state_hash());
    for (;;) {}
}
