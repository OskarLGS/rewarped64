/* Boot trace: loads a PS-X EXE, runs it in the interpreter for a number of
 * instructions and reports how far it got and what it asked for.
 *
 * Usage: trace <PS-X EXE> <disc image .bin> [millions of instructions, default 50] */
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

int main(int argc, char **argv)
{
    uint64_t budget, n;
    uint32_t pc;

    if (argc < 3) {
        printf("usage: trace <PS-X EXE> <disc image .bin> [millions of instructions]\n");
        return 2;
    }
    cd_open(argv[2]);
    kernel_init();
    pc = load_exe(argv[1]);
    budget = (argc > 3 ? strtoull(argv[3], 0, 10) : 50) * 1000000;

    n = interp_run(pc, budget);
    printf("\nran %llu instructions; stopped at %08X (ra %08X, sp %08X)\n",
           (unsigned long long)n, interp_pc, cpu.r[RA], cpu.r[SP]);
    kernel_report();
    hw_report();
    cd_report();
    gpu_report();
    gte_report();
    pad_report();
    gpu_dump("build/pc/vram.bin");
    if (interp_pc != RETURN_TO_HOST) {
        /* Where is it spinning, and what is it asking for? Sample a further stretch. */
        static uint32_t hits[RAM_SIZE / 64]; /* instructions per 64-byte stretch of code */
        uint32_t lo = 0xFFFFFFFF, hi = 0;
        int i, k;
        hw_profile_reset();
        for (i = 0; i < 1000000; i++) {
            interp_run(interp_pc, 1);
            if (interp_pc < lo) lo = interp_pc;
            if (interp_pc > hi) hi = interp_pc;
            hits[(interp_pc & (RAM_SIZE - 1)) / 64]++;
        }
        hw_profile_report();
        printf("next million instructions stay within %08X-%08X; busiest code:\n", lo, hi);
        for (k = 0; k < 8; k++) {
            uint32_t best = 0;
            for (i = 0; i < RAM_SIZE / 64; i++)
                if (hits[i] > hits[best]) best = (uint32_t)i;
            if (!hits[best]) break;
            printf("  %08X  %4.1f%%\n", 0x80000000u + best * 64, hits[best] / 10000.0);
            hits[best] = 0;
        }
    }
    return 0;
}
