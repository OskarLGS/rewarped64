/* PSX hardware registers: interrupt controller, DMA, timers and the routing to
 * each device. Devices that do not exist yet remember what is written, answer
 * "ready" where the libraries poll, and log the first access. */
#include <stdio.h>
#include <string.h>
#include "r64.h"

/* Instructions per video frame. ponytail: a made-up figure, not real timing. It has to stay
 * under ~190000: the library's wait-for-frame loop gives up ("VSync: timeout") after a fixed
 * number of turns, tuned for a real console where each turn takes far longer than here.
 * The playable builds will take frames from the host clock instead. */
enum { FRAME = 150000 };

static uint8_t io[0x2000]; /* 0x1F801000-0x1F802FFF */
static uint32_t i_stat, i_mask, dicr, gte[64];
static uint64_t now, next_vblank = FRAME;
int hw_irq;

static uint32_t io32(uint32_t off) { uint32_t v; memcpy(&v, io + off, 4); return v; }

void hw_raise(int bit)
{
    i_stat |= 1u << bit;
    hw_irq = (i_stat & i_mask) != 0;
}

void hw_tick(int cycles)
{
    now += (uint64_t)cycles;
    if (now >= next_vblank) {
        next_vblank += FRAME;
        kernel_vblank();
        hw_raise(0);
    }
    cd_tick(cycles);
}

void hw_report(void)
{
    printf("hardware: interrupt status %04X, mask %04X, DMA interrupt register %08X, %llu frames\n",
           i_stat, i_mask, dicr, (unsigned long long)(now / FRAME));
}

static void dma_run(int ch)
{
    uint32_t addr = io32(0x80 + ch * 0x10) & 0x1FFFFC, words = io32(0x84 + ch * 0x10) & 0xFFFF;
    uint32_t chcr = io32(0x88 + ch * 0x10) & ~0x01000000u;

    if (!words) words = 0x10000;
    if (ch == 3) cd_dma(addr, words * 4);
    else if (ch == 6) { /* build an empty ordering table: each entry points to the one below */
        while (words--) {
            mem_w32(addr, words ? (addr - 4) & 0xFFFFFF : 0xFFFFFF);
            addr -= 4;
        }
    } else log_once(0xD3A00000 | ch, "DMA channel %d not implemented", ch);

    memcpy(io + 0x88 + ch * 0x10, &chcr, 4); /* transfer finished */
    if ((dicr & (1u << (16 + ch))) && (dicr & (1u << 23))) {
        dicr |= (1u << (24 + ch)) | 0x80000000u;
        hw_raise(3);
    }
}

uint32_t hw_read(uint32_t addr, int size)
{
    uint32_t p = addr & 0x1FFFFFFF, v = 0;
    static uint32_t polls;

    switch (p) {
    case 0x1F801070: return i_stat;
    case 0x1F801074: return i_mask;
    case 0x1F8010F4: return dicr;
    case 0x1F801810: return 0;
    case 0x1F801814: return 0x1C000000 | ((polls++ & 1) << 31); /* GPU idle and ready; line bit toggles */
    case 0x1F801100: case 0x1F801120: return (uint32_t)now & 0xFFFF;
    case 0x1F801110: return (uint32_t)(now / (FRAME / 263)) & 0xFFFF; /* timer 1 counts scanlines */
    case 0x1F801DAE: return io32(0xDAA) & 0x3F;                       /* sound status mirrors control */
    }
    if (p >= 0x1F801800 && p < 0x1F801804) return cd_read((int)(p & 3));
    if (p < 0x1F801000 || p >= 0x1F803000) {
        log_once(0x10000000 | (p & 0xFFFFFF), "read from unmapped address %08X (%d bytes)", addr, size);
        return 0;
    }
    if (p < 0x1F801C00 || p >= 0x1F802000) /* the sound chip is too chatty to log */
        log_once(0x10000000 | (p & 0xFFFFFF), "hardware read  %08X (%d bytes)", p, size);
    memcpy(&v, io + (p - 0x1F801000), (size_t)size);
    return v;
}

void hw_write(uint32_t addr, uint32_t v, int size)
{
    uint32_t p = addr & 0x1FFFFFFF;

    switch (p) {
    case 0x1F801070: i_stat &= v; hw_irq = (i_stat & i_mask) != 0; return;
    case 0x1F801074: i_mask = v; hw_irq = (i_stat & i_mask) != 0; return;
    case 0x1F8010F4: /* writing 1 to a flag bit acknowledges that channel */
        dicr = (v & 0x00FF803F) | (dicr & 0x7F000000 & ~v);
        if (dicr & 0x7F000000) dicr |= 0x80000000u;
        return;
    }
    if (p >= 0x1F801800 && p < 0x1F801804) { cd_write((int)(p & 3), v); return; }
    if (p < 0x1F801000 || p >= 0x1F803000) {
        log_once(0x20000000 | (p & 0xFFFFFF), "write to unmapped address %08X = %08X (%d bytes)", addr, v, size);
        return;
    }
    if (p < 0x1F801C00 || p >= 0x1F802000)
        log_once(0x20000000 | (p & 0xFFFFFF), "hardware write %08X = %08X (%d bytes)", p, v, size);
    memcpy(io + (p - 0x1F801000), &v, (size_t)size);
    if (p >= 0x1F801080 && p < 0x1F8010F0 && (p & 0xF) == 8 && (v & 0x01000000))
        dma_run((int)((p - 0x1F801080) >> 4));
}

uint32_t gte_read(int reg) { return gte[reg]; }
void gte_write(int reg, uint32_t v) { gte[reg] = v; }
void gte_command(uint32_t opcode) { log_once(0x67E00000 | (opcode & 63), "GTE command %02X not implemented", opcode & 63); }
