/* Messages shared by every program built on the runtime. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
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
    fflush(stdout);
    exit(1);
}

/* Loads a PS-X EXE into guest memory and sets the registers as the console's loader would. Returns the entry point. */
uint32_t load_exe(const char *path)
{
    static uint8_t file[RAM_SIZE];
    uint32_t pc, gp, load, size, sp, i;
    size_t got;
    FILE *f = fopen(path, "rb");

    if (!f) fatal("cannot open %s", path);
    got = fread(file, 1, sizeof file, f);
    fclose(f);
    if (got < 0x800 || file[0] != 'P' || file[1] != 'S' || file[2] != '-' || file[3] != 'X') fatal("%s is not a PS-X EXE", path);
#define WORD(off) ((uint32_t)file[off] | (uint32_t)file[(off) + 1] << 8 | (uint32_t)file[(off) + 2] << 16 | (uint32_t)file[(off) + 3] << 24)
    pc = WORD(0x10); gp = WORD(0x14); load = WORD(0x18); size = WORD(0x1C); sp = WORD(0x30);
#undef WORD
    if (size > got - 0x800 || !mem_ptr(load) || (load & (RAM_SIZE - 1)) + size > RAM_SIZE) fatal("bad EXE header in %s", path);
    for (i = 0; i < size; i++) mem_ptr(load)[i] = file[0x800 + i];
    {   /* The translated code is this executable in another form: with any other one it would be nonsense. */
        uint32_t sum = 0;
        for (i = 0; i + 3 < size; i += 4) sum += mem_r32(load + i);
        if (recomp_words && sum != recomp_sum) fatal("%s is not the executable this program was translated from (build with REGION=...)", path);
    }

    cpu.r[GP] = gp;
    cpu.r[SP] = cpu.r[FP] = sp;
    cpu.r[RA] = RETURN_TO_HOST;
    return pc;
}
