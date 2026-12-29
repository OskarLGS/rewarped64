/* PSX hardware registers: interrupt controller, DMA, timers and the routing to
 * each device. Devices that do not exist yet remember what is written, answer
 * "ready" where the libraries poll, and log the first access. */
#include <stdio.h>
#include <string.h>
#include "r64.h"

/* Instructions per video frame. ponytail: a made-up figure, not real timing.
 * Too few and the game cannot finish a frame's work in time, so it drops frames.
 * Too many and the library's wait-for-frame loop gives up ("VSync: timeout"): it counts
 * 32768 turns of about 13 instructions per frame waited, some 426000 instructions,
 * tuned for a real console where each turn takes much longer than here. */
enum { FRAME = 380000 };

#ifdef R64_NO_DRIVE /* built without the CD drive (N64): the library's calls are done by hand (n_cd.c), and nothing may knock at the drive's door */
#define cd_tick(n) ((void)0)
#define cd_next() 0x7FFFFFFF
#define cd_read(reg) (fatal("the game read the CD drive, and this build has none (make -C n64 DRIVE=1 has one)"), 0u)
#define cd_write(reg, v) fatal("the game wrote to the CD drive, and this build has none (make -C n64 DRIVE=1 has one)")
#define cd_dma(addr, bytes) fatal("the game asked the CD drive for data, and this build has none (make -C n64 DRIVE=1 has one)")
#endif

static uint8_t io[0x2000]; /* 0x1F801000-0x1F802FFF */
static uint32_t i_stat, i_mask, dicr;
static uint64_t now, next_vblank = FRAME;

/* Most ticks of the clock find nothing to do. So after a tick that did look at everything, it is
 * known how long until the next event, and until then ticks are only counted. The devices
 * count their own time down, and are told of the time gone by when it matters: at the next
 * event, or before the program touches one of them (which can also bring an event forward). */
static int owed;  /* cycles the devices have not been told of */
static int quiet; /* how many of those can pass before something happens */

void hw_first_vblank(uint64_t at) { interp_give_back(); next_vblank = at; quiet = 0; } /* for the tests: a short first frame */
unsigned long hw_frames;

/* Timer 2 counts the system clock (optionally divided by 8) and can interrupt every
 * time it reaches a target. Our clock counts instructions, so real cycles are scaled
 * by the ratio between a real frame (564480 cycles) and ours. */
/* European consoles show 50 frames a second instead of 60, so each frame is longer: more
 * clock cycles, more sound samples, more scanlines. The program picks the video standard. */
int hw_pal;
#define REAL_FRAME (hw_pal ? 677376u : 564480u)
#define FRAME_SAMPLES (hw_pal ? 882u : 735u)
#define SCANLINES (hw_pal ? 314u : 263u)
static uint32_t t2_mode, t2_target;
static uint64_t t2_start, t2_next;

static uint64_t t2_period(void) /* in instructions; 0 = no interrupt wanted */
{
    uint64_t cycles = (uint64_t)(t2_target ? t2_target : 0x10000) * ((t2_mode & 0x200) ? 8 : 1);
    uint64_t n = cycles * FRAME / REAL_FRAME;
    return (t2_mode & 0x10) ? (n ? n : 1) : 0;
}

static void irq_changed(void) { hw_irq = (i_stat & i_mask) != 0; interp_attend(); }

int hw_take_irq(int bit) /* the kernel handles this interrupt itself: acknowledge it */
{
    if (!(i_stat & i_mask & (1u << bit))) return 0;
    i_stat &= ~(1u << bit);
    irq_changed();
    return 1;
}

static uint32_t io32(uint32_t off) { return le_r32(io + off); }

void hw_raise(int bit)
{
    i_stat |= 1u << bit;
    irq_changed();
}

static uint64_t spu_clock;

static void settle(void)
{
    if (!owed) return;
    spu_clock += (uint64_t)owed * FRAME_SAMPLES; /* 44100 samples a second */
    cd_tick(owed); /* (nothing comes of it: an event would not have waited) */
    sio_tick(owed);
    quiet -= owed;
    owed = 0;
}

/* The sound chip is not run at every tick of the clock: its samples are owed, and made in
 * one go when somebody could notice (the program touches the chip, or the frame ends).
 * Same samples, same answers; far fewer visits to its data, which is what costs on a
 * machine with a small cache. */
static void spu_catch_up(void)
{
    settle();
    if (spu_clock >= FRAME) { spu_tick((int)(spu_clock / FRAME)); spu_clock %= FRAME; }
}

/* Is the game's clock, a function that adds one to a word, done here with no interrupt (docs/06, "Without the serial port")? The first two
 * games have the same function, but not our controller library: theirs is asked for by itself (R64_HW=timer on the PC). */
#if defined R64_FIRST_GAMES && defined N64
#define T2_DIRECT 1
#elif defined R64_FIRST_GAMES
#include <stdlib.h>
static int t2_asked(void) { static int asked = -1; if (asked < 0) asked = getenv("R64_HW") && !strcmp(getenv("R64_HW"), "timer"); return asked; }
#define T2_DIRECT (hw_direct || t2_asked())
#else
#define T2_DIRECT hw_direct
#endif
static __attribute__((noinline)) void t2_fire(void)
{
    uint32_t counter = (T2_DIRECT && (i_mask & (1u << 6)) && (cpu.cop0[12] & 0x401) == 0x401) ? hw_t2_direct_addr() : 0;
    if (counter) { mem_w32(counter, mem_r32(counter) + 1); hw_t2_direct_ticked(); }
    else hw_raise(6);
}

int level_code_stays; /* the trace's R64_STAYS: no, only when something is written there (docs/14) */
void hw_tick(int cycles)
{
    uint64_t next;

    now += (uint64_t)cycles;
    if (owed + cycles < quiet) { owed += cycles; return; }
    settle();
    spu_clock += (uint64_t)cycles * FRAME_SAMPLES;
    if (now >= next_vblank) {
        spu_catch_up(); /* the platform takes the frame's samples after this */
        spu_settle();
        next_vblank += FRAME;
        hw_frames++;
        if (!(hw_frames & 63) && !level_code_stays) mem_epoch++; /* level code is looked at again now and then, whatever happened (interp.c, level_find) */
        interp_stop = 1; /* noticed with hw_raise, below */
        kernel_vblank();
        hw_raise(0);
    }
    while (t2_next && now >= t2_next) {
        uint64_t period = t2_period();
        t2_fire();
        t2_next = (period && (t2_mode & 0x40)) ? t2_next + period : 0; /* repeat, or one shot */
    }
    cd_tick(cycles);
    sio_tick(cycles);

    next = next_vblank - now;
    if (t2_next && t2_next - now < next) next = t2_next - now;
    if ((uint32_t)cd_next() < next) next = (uint32_t)cd_next();
    if ((uint32_t)sio_next() < next) next = (uint32_t)sio_next();
    quiet = (int)next;
}

/* For whoever only waits: how many cycles can be counted before a tick would find something to do, and counting them. */
int hw_idle(void) { return quiet - owed - 1; }
void hw_pass(int cycles) { now += (uint64_t)(int64_t)cycles; owed += cycles; }

void hw_snap(void)
{
    interp_give_back();
    snap_tag("HW  ");
    snap_bytes(io, sizeof io);
    SNAP(i_stat); SNAP(i_mask); SNAP(dicr); SNAP(now); SNAP(next_vblank); SNAP(owed); SNAP(quiet); SNAP(hw_frames); SNAP(hw_pal);
    SNAP(t2_mode); SNAP(t2_target); SNAP(t2_start); SNAP(t2_next); SNAP(spu_clock);
}

static unsigned long dma_runs[7];

/* How often each register is touched: shows what the program is polling while it waits. */
#ifdef R64_SMALL /* no counting: 64 KB, and a place in the cache at every access */
#define COUNT(n, p) ((void)0)
#else
static uint32_t n_reads[0x2000], n_writes[0x2000];
#define COUNT(n, p) ((p) >= 0x1F801000 && (p) < 0x1F803000 ? (void)n[(p) - 0x1F801000]++ : (void)0)

void hw_profile_reset(void)
{
    memset(n_reads, 0, sizeof n_reads);
    memset(n_writes, 0, sizeof n_writes);
}

void hw_profile_report(void)
{
    int pass, k, i;
    for (pass = 0; pass < 2; pass++) {
        uint32_t *n = pass ? n_writes : n_reads;
        printf("most %s registers:", pass ? "written" : "read");
        for (k = 0; k < 40; k++) {
            int best = 0;
            for (i = 0; i < 0x2000; i++)
                if (n[i] > n[best]) best = i;
            if (!n[best]) break;
            printf(" %08X x%u", 0x1F801000 + best, n[best]);
            n[best] = 0;
        }
        printf("\n");
    }
}
#endif

void hw_report(void)
{
    printf("hardware: interrupt status %04X, mask %04X, DMA interrupt register %08X, %llu frames\n",
           i_stat, i_mask, dicr, (unsigned long long)(now / FRAME));
    printf("DMA transfers: graphics %lu, CD %lu, sound %lu, ordering table %lu\n", dma_runs[2], dma_runs[3], dma_runs[4], dma_runs[6]);
}

/* Apart from the rest of the transfers, to have its own place in the N64's instruction cache (n64/code.ld). */
static __attribute__((noinline)) void draw_list(uint32_t addr)
{
    /* The frame's drawing list: a chain of packets, each with a word count and the address of the next. */
    int guard;
    Scene *scene = 0; /* scenery that is not in the list: its turn comes by the places of the table the list goes through */
    uint32_t place = 0, slot = addr, looked = 1;
    for (guard = 0; guard < 0x100000; guard++) {
        uint32_t at = addr, header, n, i, was = place;
        while ((header = ram_r32(ram + at)) == at + 4 && at < RAM_SIZE - 4) at += 4; /* nine in ten are places of the table with nothing in them, one behind another */
        if (at != addr) { guard += (int)(at - addr) / 4; slot = at - 4; addr = at; }
        n = header >> 24;
        if (!n) slot = addr; /* a place of the table, most likely */
        else if (scene_hooks.make) {
            if (!scene && slot != looked) scene = scene_at(looked = slot);
            if (scene && slot - scene->table < 0x2000) place = (slot - scene->table) / 4 + 1;
            if (place != was || place == 1) { /* another place, or the first one: what is behind this place goes first */
                int end = scene->first;
                while (end < scene->end && scene->slots[end] < place - 1) end++;
                gpu_scene(scene, end, (int)place - 2); /* the objects handed over of this same place come after what is here: the order to clear the screen is in the first one, and so may the sky be */
                if (place == 1 && addr == scene->ahead) gpu_scene(scene, end, 0); /* ...but not after what was there before them: hills in front of that sky */
            }
        }
        if (n && addr + 4 + n * 4 <= RAM_SIZE) {
#ifdef R64_FLIP /* a PC imitating the N64's memory: its numbers are not its own */
            uint32_t copy[255];
            for (i = 0; i < n; i++) copy[i] = ram_r32(ram + addr + 4 + i * 4);
            gpu_packet(copy, (int)n);
#else
            gpu_packet((const uint32_t *)(const void *)(ram + addr + 4), (int)n); /* numbers in memory are kept as this machine keeps its own */
#endif
        } else for (i = 0; i < n; i++) gpu_gp0(mem_r32(addr + 4 + i * 4)); /* goes round the end of memory */
        if (header & 0x800000) break;
        addr = header & 0x1FFFFC;
    }
    if (!scene && scene_hooks.make) scene = scene_at(slot); /* a list with nothing else in it */
    if (scene) { gpu_scene(scene, scene->end, 0x7FF); scene_done(); }
    if (gpu_list_sent) gpu_list_sent();
}

static void dma_run(int ch)
{
    uint32_t addr = io32(0x80 + ch * 0x10) & 0x1FFFFC, bcr = io32(0x84 + ch * 0x10), words = bcr & 0xFFFF;
    uint32_t chcr = io32(0x88 + ch * 0x10) & ~0x01000000u;

    dma_runs[ch]++;
    if (!words) words = 0x10000;
    if (ch == 6) level_written(addr - 4 * (words - 1), 4 * words); /* the ordering table, emptied backwards */
    else if (!(chcr & 1)) level_written(addr, 4 * words * (((chcr >> 9) & 3) == 1 ? bcr >> 16 : 1)); /* into memory: level code may have arrived (interp.c, level_find) */
    if (ch == 2 && ((chcr >> 9) & 3) == 2) draw_list(addr);
    else if (ch == 2) { /* a plain block, to the chip (textures) or from it */
        if (((chcr >> 9) & 3) == 1) words *= bcr >> 16;
        for (; words--; addr += 4) {
#ifdef TEXTURE_CART
            uint32_t n = chcr & 1 ? gpu_drop(words + 1) : 0;
            if (n) { addr += 4 * (n - 1); words -= n - 1; continue; }
#endif
            if (chcr & 1) gpu_gp0(mem_r32(addr));
            else mem_w32(addr, gpu_read());
        }
    }
    else if (ch == 3) cd_dma(addr, words * 4);
    else if (ch == 4) spu_catch_up(), spu_dma(addr, words * (((chcr >> 9) & 3) == 1 ? bcr >> 16 : 1) * 4, chcr & 1);
    else if (ch == 6) { /* build an empty ordering table: each entry points to the one below */
        while (words--) {
            mem_w32(addr, words ? (addr - 4) & 0xFFFFFF : 0xFFFFFF);
            addr -= 4;
        }
    } else log_once(0xD3A00000 | ch, "DMA channel %d not implemented", ch);

    le_w32(io + 0x88 + ch * 0x10, chcr); /* transfer finished */
    if ((dicr & (1u << (16 + ch))) && (dicr & (1u << 23))) {
        dicr |= (1u << (24 + ch)) | 0x80000000u;
        hw_raise(3);
    }
}

uint32_t hw_read(uint32_t addr, int size)
{
    uint32_t p = addr & 0x1FFFFFFF, v = 0;
    int i;

    interp_give_back();
    COUNT(n_reads, p);
    switch (p) {
    case 0x1F801070: return i_stat;
    case 0x1F801074: return i_mask;
    case 0x1F8010F4: return dicr;
    case 0x1F801810: return gpu_read();
    case 0x1F801814: return gpu_status();
    case 0x1F801100: return (uint32_t)now & 0xFFFF;
    case 0x1F801120: {
        uint64_t count = (now - t2_start) * REAL_FRAME / FRAME / ((t2_mode & 0x200) ? 8 : 1);
        return (uint32_t)((t2_mode & 0x08) && t2_target ? count % (t2_target + 1) : count & 0xFFFF);
    }
    case 0x1F801124: return t2_mode;
    case 0x1F801128: return t2_target;
    case 0x1F801110: return (uint32_t)(now / (FRAME / SCANLINES)) & 0xFFFF; /* timer 1 counts scanlines */
    }
    if (p >= 0x1F801800 && p < 0x1F801804) return cd_read((int)(p & 3));
    if (p >= 0x1F801040 && p < 0x1F801050) return sio_read(p & 0xF);
    if (p >= 0x1F801C00 && p < 0x1F801E00) { spu_catch_up(); return spu_read(p - 0x1F801C00); }
    if (p < 0x1F801000 || p >= 0x1F803000) {
        log_once(0x10000000 | (p & 0xFFFFFF), "read from unmapped address %08X (%d bytes)", addr, size);
        return 0;
    }
    if (p < 0x1F801C00 || p >= 0x1F802000) /* the sound chip is too chatty to log */
        log_once(0x10000000 | (p & 0xFFFFFF), "hardware read  %08X (%d bytes)", p, size);
    for (v = 0, i = 0; i < size; i++) v |= (uint32_t)io[p - 0x1F801000 + (uint32_t)i] << (8 * i); /* low byte first, whatever the host */
    return v;
}

#ifndef R64_SMALL
/* The interrupt lines, kept while the original runs once to be compared (natives.c), and put back before it runs for good: else an
 * interrupt that the first run answers is gone for the second. */
void hw_lines(uint32_t kept[3], int put_back)
{
    if (put_back) { i_stat = kept[0]; i_mask = kept[1]; dicr = kept[2]; irq_changed(); }
    else { kept[0] = i_stat; kept[1] = i_mask; kept[2] = dicr; }
}
void (*hw_write_seen)(uint32_t addr, uint32_t v, int size); /* natives.c, while the original runs to be compared */
#endif
void hw_write(uint32_t addr, uint32_t v, int size)
{
    uint32_t p = addr & 0x1FFFFFFF;
    int i;
#ifndef R64_SMALL
    if (hw_write_seen) hw_write_seen(addr, v, size);
#endif

    interp_give_back(); settle(); quiet = 0; /* whatever this sets going counts from now: the next tick looks at everything again */
    COUNT(n_writes, p);
    switch (p) {
    case 0x1F801070: i_stat &= v; irq_changed(); return;
    case 0x1F801074: i_mask = v; irq_changed(); return;
    case 0x1F8010F4: /* writing 1 to a flag bit acknowledges that channel */
        dicr = (v & 0x00FF803F) | (dicr & 0x7F000000 & ~v);
        if (dicr & 0x7F000000) dicr |= 0x80000000u;
        return;
    case 0x1F801124: case 0x1F801128: /* writing the mode restarts the count */
        if (p == 0x1F801124) { t2_mode = v & 0xFFFF; t2_start = now; } else t2_target = v & 0xFFFF;
        t2_next = t2_period() ? now + t2_period() : 0;
        return;
    case 0x1F801810: gpu_gp0(v); return;
    case 0x1F801814: gpu_gp1(v); return;
    }
    if (p >= 0x1F801800 && p < 0x1F801804) { cd_write((int)(p & 3), v); return; }
    if (p >= 0x1F801040 && p < 0x1F801050) { sio_write(p & 0xF, v); return; }
    if (p >= 0x1F801C00 && p < 0x1F801E00) { spu_catch_up(); spu_write(p - 0x1F801C00, v); return; }
    if (p < 0x1F801000 || p >= 0x1F803000) {
        log_once(0x20000000 | (p & 0xFFFFFF), "write to unmapped address %08X = %08X (%d bytes)", addr, v, size);
        return;
    }
    if (p < 0x1F801C00 || p >= 0x1F802000)
        log_once(0x20000000 | (p & 0xFFFFFF), "hardware write %08X = %08X (%d bytes)", p, v, size);
    for (i = 0; i < size; i++) io[p - 0x1F801000 + (uint32_t)i] = (uint8_t)(v >> (8 * i));
    if (p >= 0x1F801080 && p < 0x1F8010F0 && (p & 0xF) == 8 && (v & 0x01000000))
        dma_run((int)((p - 0x1F801080) >> 4));
}
