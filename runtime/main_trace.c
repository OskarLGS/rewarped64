/* Boot trace: loads a PS-X EXE, runs it in the interpreter with placeholder
 * hardware and reports how far it gets and what it asked for.
 *
 * Usage: trace <PS-X EXE> <disc image .bin> [millions of instructions, default 50] */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r64.h"

void log_once(uint32_t key, const char *fmt, ...)
{
    static uint32_t seen[4096];
    static int count;
    va_list ap;
    int i;

    for (i = 0; i < count; i++)
        if (seen[i] == key) return;
    if (count < 4096) seen[count++] = key;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

void fatal(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    printf("FATAL: ");
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n(ra %08X, sp %08X)\n", cpu.r[RA], cpu.r[SP]);
    kernel_report();
    exit(1);
}

int main(int argc, char **argv)
{
    static uint8_t file[RAM_SIZE];
    uint32_t pc, gp, load, size, sp;
    uint64_t budget, n;
    size_t got;
    FILE *f;

    if (argc < 3 || !(f = fopen(argv[1], "rb"))) {
        printf("usage: trace <PS-X EXE> <disc image .bin> [millions of instructions]\n");
        return 2;
    }
    cd_open(argv[2]);
    kernel_init();
    got = fread(file, 1, sizeof file, f);
    fclose(f);
    if (got < 0x800 || memcmp(file, "PS-X EXE", 8)) fatal("not a PS-X EXE");
    memcpy(&pc, file + 0x10, 4); memcpy(&gp, file + 0x14, 4);
    memcpy(&load, file + 0x18, 4); memcpy(&size, file + 0x1C, 4);
    memcpy(&sp, file + 0x30, 4);
    if (size > got - 0x800 || !mem_ptr(load) || (load & 0x1FFFFF) + size > RAM_SIZE) fatal("bad EXE header");
    memcpy(mem_ptr(load), file + 0x800, size);

    cpu.r[GP] = gp;
    cpu.r[SP] = cpu.r[FP] = sp;
    cpu.r[RA] = RETURN_TO_HOST;
    budget = (argc > 3 ? strtoull(argv[3], 0, 10) : 50) * 1000000;

    n = interp_run(pc, budget);
    printf("\nran %llu instructions; stopped at %08X (ra %08X, sp %08X)\n",
           (unsigned long long)n, interp_pc, cpu.r[RA], cpu.r[SP]);
    kernel_report();
    hw_report();
    cd_report();
    gpu_report();
    gte_report();
    gpu_dump("build/pc/vram.bin");
    if (interp_pc != RETURN_TO_HOST) {
        /* Where is it spinning? Sample the range of addresses of a further stretch. */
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
