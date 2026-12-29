/* The game's CD library done by hand: the seven calls the game makes to it (runtime/natives.txt, the lines
 * marked "cd"), answered straight from the disc (pack.c) with no drive behind them. docs/08, "No drive".
 *
 * The library talks to the drive through its registers: it sends a command, the drive answers with an
 * interrupt, sectors arrive one by one and are copied by DMA, and the game asks now and then how many are
 * still to come. Here a read is done the moment it is asked for: every sector is in the game's memory
 * before the call returns, and every question about it is answered "finished". No drive, no sector
 * timing, no CD interrupt. What the game sees: the same data in the same places, sooner.
 *
 * Unlike the other functions rewritten by hand these are not compared with the original at every call
 * (R64_NATIVE=check): the original waits for a drive and ours does not, so they cannot agree. They have a
 * switch of their own, cd_direct, and are checked by the data they deliver (R64_CDDATA) and by playing. */
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

#if defined R64_NO_DRIVE
int cd_direct = 1; /* the N64 without cdrom.c: there is nothing else */
#else
int cd_direct;     /* R64_CD=direct in the trace and the window */
#endif
uint8_t cd_loaded[32];
unsigned long cd_direct_reads, cd_direct_sectors;
static uint32_t where; /* the sector of the last position the game set */

enum { COMPLETE = 2 /* CdlComplete */ };

void cd_landed(uint32_t addr, uint32_t bytes) /* for world.c and objects.c: what they keep from that memory may be stale */
{
    cd_loaded[(addr & (RAM_SIZE - 1)) >> 16]++;
    if (bytes) cd_loaded[((addr + bytes - 1) & (RAM_SIZE - 1)) >> 16]++;
}

#ifndef R64_SMALL
int (*cd_landing)(uint32_t to, uint32_t lba, uint32_t size);
void cd_data_log(uint32_t addr, const uint8_t *p, uint32_t n) /* R64_CDDATA: what arrived where, to compare the two ways */
{
    static int on = -1;
    uint32_t h = 2166136261u;
    if (on < 0) on = getenv("R64_CDDATA") != NULL;
    if (!on) return;
    while (n--) h = (h ^ *p++) * 16777619u;
    printf("cddata %08X %08X\n", (unsigned)addr, (unsigned)h);
}
#endif

static uint32_t unbcd(uint32_t v) { return (v >> 4) * 10 + (v & 15); }

/* CdInit(): the drive is ready. */
int cd_lib_init(void) { cpu.r[V0] = 1; return 1; }

/* CdControl(command, parameter, result), and CdControlB(command, parameter), which also waits for the drive:
 * the same here. Commands that take a position take it from the parameter (the library sets it first). Only
 * the ones the game sends; any other goes to the original. The drive's answer is not written where the result
 * should go: the game passes nothing there, or a place on its stack it never reads (and CdControlB's third
 * register holds whatever the caller left in it). */
int cd_lib_control(void)
{
    uint32_t command = cpu.r[A0] & 0xFF, p = cpu.r[A1];
    switch (command) {
    case 0x01: case 0x08: case 0x09: break; /* status, stop, pause */
    case 0x02: case 0x15: case 0x16: /* set the position; seek to it */
        if (p) where = (unbcd(mem_r8(p)) * 60 + unbcd(mem_r8(p + 1))) * 75 + unbcd(mem_r8(p + 2)) - 150;
        break;
    default: return 0;
    }
    cpu.r[V0] = 1;
    return 1;
}

/* CdSync(mode, result) and CdReadSync(mode, result): the last command is finished; no sector is left to come.
 * (The game passes no place for the result.) */
int cd_lib_sync(void) { cpu.r[V0] = COMPLETE; return 1; }
int cd_lib_read_sync(void) { cpu.r[V0] = 0; return 1; }
/* CdDataSync(mode): no copy is on its way. */
int cd_lib_data_sync(void) { cpu.r[V0] = 0; return 1; }

/* CdRead(sectors, buffer, mode): from the position set last, 2,048 bytes a sector, or 2,340 (all but the
 * sync bytes) when the mode asks for whole sectors. The library starts every read from that position again,
 * so it does not move. */
int cd_lib_read(void)
{
    static uint8_t raw[2352];
    uint32_t n = cpu.r[A0], to = cpu.r[A1], size = cpu.r[A2] & 0x20 ? 2340 : 2048, i, first = to;
#ifndef R64_SMALL
    if (getenv("R64_CDLOG")) printf("cdlog %lu %u %u\n", hw_frames, (unsigned)where, (unsigned)n); /* as the drive's: which sector, when; and how many */
#endif
#ifdef NO_SAMPLES
    pack_covered(to, n * size);
#endif
    for (i = 0; i < n; i++, to += size) {
        const uint8_t *data = raw + 12;
#ifdef R64_POOL /* a page comes whole to one of its places: by pieces, when they are looked at (n64/pool.c) */
        if (size == 2048 && n - i >= 32 && guest_lands(to, -1) && !pack_put_sounds(where + i, to)) {
            int page = pack_page_of(where + i);
            if (page >= 0) { guest_lands(to, page); cd_landed(to, 0x10000); i += 31; to += 31 * 2048; continue; }
        }
#endif
#ifdef NO_SAMPLES
        if (size == 2048 && n - i >= 32 && pack_put_sounds(where + i, to)) { cd_landed(to, 0x10000); i += 31; to += 31 * 2048; continue; }
#endif
        if (size == 2048) data = disc_data(where + i, raw); else disc_sector(where + i, raw);
        cd_landed(to, size);
        if (!data) continue; /* the texels of a page of textures, which nobody reads there (r64.h, NO_TEXELS) */
#ifndef R64_SMALL
        cd_data_log(to, data, size);
        if (cd_landing && cd_landing(to, where + i, size)) continue;
#endif
        if (MEM_FAST(to) && MEM_WRITABLE && (to & (RAM_SIZE - 1)) + size <= RAM_SIZE) mem_put(to, data, size);
        else { uint32_t k; for (k = 0; k < size; k++) mem_w8(to + k, data[k]); }
    }
    level_written(first, to - first); /* perhaps over level code (interp.c, level_find), as after a DMA. Not each time: a level that is read while it is played had all its code summed again seven times a second */
    cd_direct_reads++; cd_direct_sectors += n;
    cpu.r[V0] = 1;
    return 1;
}

/* The CD's part of a snapshot: this file's few numbers, then the drive's, when it was in use. A machine
 * with no drive cannot take a snapshot made with one: it may stop in the middle of a read. */
void cd_snap(void)
{
    int drive = !cd_direct;
    snap_tag("CD2 ");
    SNAP(where); snap_bytes(cd_loaded, sizeof cd_loaded);
    SNAP(drive);
    if (!drive) return;
#ifdef R64_NO_DRIVE
    fatal("this snapshot was made with the CD drive: make it again with R64_CD=direct (make snapshot N64=1 does)");
#else
    cd_drive_snap();
#endif
}
