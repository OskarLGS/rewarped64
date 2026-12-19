/* Placeholder hardware: remembers what is written, answers "ready" where the
 * libraries poll, and logs every register the first time it is touched.
 * Used to find out what the game needs before the real layers exist. */
#include <string.h>
#include "r64.h"

static uint8_t io[0x2000]; /* 0x1F801000-0x1F802FFF */
static uint32_t gte[64];

uint32_t hw_read(uint32_t addr, int size)
{
    uint32_t p = addr & 0x1FFFFFFF, v = 0;
    static uint32_t ticks;

    log_once(0x10000000 | (p & 0xFFFFFF), "hardware read  %08X (%d bytes)", p, size);
    if (p == 0x1F801814) /* GPU status: idle and ready, odd/even line bit toggling */
        return 0x1C000000 | ((ticks++ & 1) << 31);
    if (p >= 0x1F801100 && p < 0x1F801130 && (p & 0xF) == 0) /* timer counters */
        return (ticks += 17) & 0xFFFF;
    if (p >= 0x1F801000 && p < 0x1F803000)
        memcpy(&v, io + (p - 0x1F801000), (size_t)size);
    return v;
}

void hw_write(uint32_t addr, uint32_t v, int size)
{
    uint32_t p = addr & 0x1FFFFFFF;

    log_once(0x20000000 | (p & 0xFFFFFF), "hardware write %08X = %08X (%d bytes)", p, v, size);
    if (p >= 0x1F801080 && p < 0x1F8010F0 && (p & 0xF) == 8)
        v &= ~0x01000000u; /* DMA channel control: the transfer finishes at once */
    if (p == 0x1F801070) /* interrupt status: writing 0 acknowledges */
        v &= hw_read(p, size);
    if (p >= 0x1F801000 && p < 0x1F803000)
        memcpy(io + (p - 0x1F801000), &v, (size_t)size);
}

uint32_t gte_read(int reg) { return gte[reg]; }
void gte_write(int reg, uint32_t v) { gte[reg] = v; }
void gte_command(uint32_t opcode) { log_once(0x67E00000 | (opcode & 63), "GTE command %02X not implemented", opcode & 63); }
