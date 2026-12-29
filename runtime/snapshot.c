/* Snapshots: the whole emulated machine at the start of a video frame, in a file any host can read.
 *
 * A run that starts from one goes on exactly as the run that wrote it (docs/06, "Starting from a
 * snapshot"). Saving and loading are the same walk over the same variables: each part of the machine
 * has a function that names what it keeps (interp_snap, kernel_snap...), and snapshot_walk calls them
 * in order. Numbers are written as eight bytes, low byte first, whatever their size here; memory and
 * the big tables as the console has them, low byte first. No pointers: places, where there are any.
 *
 * Not in it: what our own routines keep only to go faster (world.c, objects.c, the platform's
 * textures), which is thrown away on loading and made again; the memory card when the platform keeps
 * it itself (the N64: its cartridge memory stays as it is); counters for the reports. */
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

static FILE *file;
int snap_loading;

static void move(void *p, size_t n)
{
    if (snap_loading ? fread(p, 1, n, file) != n : fwrite(p, 1, n, file) != n)
        fatal("the snapshot could not be %s", snap_loading ? "read: it ends early" : "written");
}

void snap_bytes(void *p, size_t n) { move(p, n); }

uint64_t snap_num(uint64_t v)
{
    uint8_t b[8];
    int i;
    if (!snap_loading) for (i = 0; i < 8; i++) b[i] = (uint8_t)(v >> (8 * i));
    move(b, 8);
    if (snap_loading) for (v = 0, i = 0; i < 8; i++) v |= (uint64_t)b[i] << (8 * i);
    return v;
}

void snap_tag(const char *tag) /* a name between the parts: a file from another build stops here, not somewhere later */
{
    char b[4];
    memcpy(b, tag, 4);
    move(b, 4);
    if (memcmp(b, tag, 4)) fatal("this snapshot was made by another version of the program (%.4s where %.4s was expected)", b, tag);
}

void snap_u16s(uint16_t *p, size_t n)
{
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    uint16_t b[512];
    size_t i, k;
    for (i = 0; i < n; i += k) {
        k = n - i < 512 ? n - i : 512;
        if (!snap_loading) { size_t j; for (j = 0; j < k; j++) b[j] = LE16(p[i + j]); }
        move(snap_loading ? p + i : b, k * 2);
        if (snap_loading) { size_t j; for (j = 0; j < k; j++) p[i + j] = LE16(p[i + j]); }
    }
#else
    move(p, n * 2);
#endif
}

void snap_guest(uint8_t *mem, uint32_t n) /* main memory or the scratchpad: words as this host keeps them (r64.h) */
{
    uint8_t b[4096];
    uint32_t i, j, k;
    for (i = 0; i < n; i += k) {
        k = n - i < sizeof b ? n - i : (uint32_t)sizeof b;
#ifdef R64_POOL
        if (mem == ram && i == 0x62000) guest_from_snapshot(); /* the game's table of pages is here by now, and the pages come after */
#endif
        if (!snap_loading) for (j = 0; j < k; j += 4) le_w32(b + j, ram_r32(mem + i + j));
        move(b, k);
        if (snap_loading) for (j = 0; j < k; j += 4) {
#ifdef R64_POOL
            if (mem == ram && guest_skips(i + j)) continue;
#endif
            if (ram_r32(mem + i + j) != le_r32(b + j)) ram_w32(mem + i + j, le_r32(b + j));
        } /* only what is another: a piece that is as in the cartridge can go back there (n64/guest.c) */
    }
}

static void walk(void)
{
    uint32_t sum = recomp_sum;
    snap_tag("R64S");
    SNAP(sum);
    if (sum != recomp_sum) fatal("this snapshot was made with another executable");
    snap_tag("CPU ");
    SNAP_ALL(cpu.r); SNAP(cpu.hi); SNAP(cpu.lo); SNAP_ALL(cpu.cop0);
    SNAP_ALL(gte_reg);
    snap_tag("RAM ");
    snap_guest(ram, RAM_SIZE);
    snap_guest(scratch, sizeof scratch);
    kernel_snap();
    hw_snap();
    cd_snap();
    pad_snap();
    hw_direct_snap();
    cardfs_snap();
    spu_snap();
    gpu_snap();
    interp_snap(); /* last: it works out what needs attention from all the rest */
    snap_tag("END ");
}

void snapshot_save(const char *path)
{
    if (!(file = fopen(path, "wb"))) fatal("cannot write %s", path);
    snap_loading = 0;
    walk();
    fclose(file);
    file = 0;
}

void snapshot_load(FILE *f)
{
    file = f;
    snap_loading = 1;
    walk();
    snap_loading = 0;
    file = 0;
    /* What our own routines kept, they kept for a game that is no longer there. */
    scene_forget();
    objects_forget();
    if (gpu_written) gpu_written(0, 0, GPU_VRAM_W, GPU_VRAM_H); /* the platform's textures made from video memory */
}
