/* Messages shared by every program built on the runtime. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

void log_once(uint32_t key, const char *fmt, ...)
{
    static uint32_t seen[1024];
    static int count;
    va_list ap;
    int i;

    for (i = 0; i < count; i++)
        if (seen[i] == key) return;
    if (count < 1024) seen[count++] = key;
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
    uint8_t file[0x800]; /* the header; the rest goes straight into guest memory */
    uint32_t pc, gp, load, size, sp, i;
    FILE *f = fopen(path, "rb");

    if (!f) fatal("cannot open %s", path);
    if (fread(file, 1, sizeof file, f) != sizeof file || file[0] != 'P' || file[1] != 'S' || file[2] != '-' || file[3] != 'X') fatal("%s is not a PS-X EXE", path);
#define WORD(off) ((uint32_t)file[off] | (uint32_t)file[(off) + 1] << 8 | (uint32_t)file[(off) + 2] << 16 | (uint32_t)file[(off) + 3] << 24)
    pc = WORD(0x10); gp = WORD(0x14); load = WORD(0x18); size = WORD(0x1C); sp = WORD(0x30);
#undef WORD
    if (!mem_ptr(load) || (load & 3) || (load & (RAM_SIZE - 1)) + (uint64_t)size > RAM_SIZE) fatal("bad EXE header in %s", path);
#ifdef R64_PIECES
    if (guest_program(load, size)) fatal("%s is not where the pieces expect it", path); /* it comes when it is looked at */
#else
    if (fread(mem_ptr(load), 1, size, f) != size) fatal("%s is cut short", path);
    for (i = 0; MEM_FLIP && i + 3 < size; i += 4) ram_w32(mem_ptr(load) + i, le_r32(mem_ptr(load) + i)); /* the file is in byte order; memory may not be */
#endif
    fclose(f);
    {   /* The translated code is this executable in another form: with any other one it would be nonsense. */
        uint32_t sum = 0;
        for (i = 0; i + 3 < size; i += 4) sum += mem_r32(load + i);
        if (recomp_words && sum != recomp_sum) fatal("%s is not the executable this program was translated from (build with REGION=...)", path);
    }

    interp_find_wait();
    cpu.r[GP] = gp;
    cpu.r[SP] = cpu.r[FP] = sp ? sp : 0x801FFF00u; /* what the PSX BIOS does when a header leaves SP at 0 */
    cpu.r[RA] = RETURN_TO_HOST;
    return pc;
}

/* One number for the whole machine state: two runs that agree here agree everywhere that
 * matters. Numbers go in low byte first, so every host gets the same answer. */
uint64_t state_hash(void)
{
    uint64_t h = 1469598103934665603ull;
    const uint32_t *c = (const uint32_t *)&cpu;
    size_t i;
    int k;
#define BYTE(b) (h = (h ^ (uint8_t)(b)) * 1099511628211ull)
    for (i = 0; i < RAM_SIZE; i++) BYTE(ram[i ^ BX]);
    for (i = 0; i < sizeof scratch; i++) BYTE(scratch[i ^ BX]);
    for (i = 0; i < sizeof cpu / 4; i++) for (k = 0; k < 32; k += 8) BYTE(c[i] >> k);
    for (i = 0; i < GPU_VRAM_H; i++) { const uint16_t *v = gpu_part(0, (int)i, 0, GPU_VRAM_W); for (k = 0; k < GPU_VRAM_W; k++) { BYTE(v[k]); BYTE(v[k] >> 8); } }
#undef BYTE
    return h;
}
