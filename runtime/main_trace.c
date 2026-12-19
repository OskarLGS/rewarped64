/* Boot trace: loads a PS-X EXE, runs it in the interpreter for a number of
 * instructions and reports how far it got and what it asked for.
 *
 * Usage: trace <PS-X EXE> <disc image .bin> [millions of instructions, default 50] [input recording]
 *
 * The input recording is what rewarped.exe writes to build/pc/input.rec: the 16 button
 * bits of every video frame. Nothing here depends on real time, so replaying a
 * recording repeats a played session exactly. */
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

int main(int argc, char **argv)
{
    uint64_t budget, n = 0;
    FILE *rec = 0;
    uint32_t pc;

    if (argc < 3) {
        printf("usage: trace <PS-X EXE> <disc image .bin> [millions of instructions]\n");
        return 2;
    }
    cd_open(argv[2]);
    kernel_init();
    pc = load_exe(argv[1]);
    budget = (argc > 3 ? strtoull(argv[3], 0, 10) : 50) * 1000000;

    if (argc > 4 && !(rec = fopen(argv[4], "rb"))) fatal("cannot open %s", argv[4]);
    interp_pc = pc;
    while (n < budget && interp_pc != RETURN_TO_HOST) { /* same stepping as the window, frame by frame */
        unsigned long frame = hw_frames;
        uint8_t b[2];
        pad_buttons = rec && fread(b, 1, 2, rec) == 2 ? (uint16_t)(b[0] | b[1] << 8) : 0xFFFF;
        while (hw_frames == frame && interp_pc != RETURN_TO_HOST) n += interp_run(interp_pc, 20000);
        if (hw_frames % 600 == 0) printf("frame %lu: the game has swapped buffers %lu times\n", hw_frames, gpu_flips);
    }
    printf("\nran %llu instructions; stopped at %08X (ra %08X, sp %08X)\n",
           (unsigned long long)n, interp_pc, cpu.r[RA], cpu.r[SP]);
    kernel_report();
    hw_report();
    cd_report();
    gpu_report();
    gte_report();
    pad_report();
    spu_report();
    gpu_dump("build/pc/vram.bin");
    if (interp_pc != RETURN_TO_HOST) {
        /* Where is it spinning, and what is it asking for? Sample a further stretch. */
        static uint32_t hits[RAM_SIZE / 64]; /* instructions per 64-byte stretch of code */
        uint32_t lo = 0xFFFFFFFF, hi = 0;
        int i, k;
        hw_profile_reset();
        for (i = 0; i < 20000000; i++) {
            interp_run(interp_pc, 1);
            if (interp_pc < lo) lo = interp_pc;
            if (interp_pc > hi) hi = interp_pc;
            hits[(interp_pc & (RAM_SIZE - 1)) / 64]++;
        }
        hw_profile_report();
        printf("next 20 million instructions stay within %08X-%08X; busiest code:\n", lo, hi);
        for (k = 0; k < 8; k++) {
            uint32_t best = 0;
            for (i = 0; i < RAM_SIZE / 64; i++)
                if (hits[i] > hits[best]) best = (uint32_t)i;
            if (!hits[best]) break;
            printf("  %08X  %4.1f%%\n", 0x80000000u + best * 64, hits[best] / 200000.0);
            hits[best] = 0;
        }
    }
    return 0;
}
