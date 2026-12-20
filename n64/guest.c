/* The game's memory, found by the processor's address translation (docs/06, "Memory without a call").
 *
 * Translated code loads and stores at the game's own addresses moved by GUEST_HOME (r64.h). Here those are given
 * their memory: the game's 2 MB by its usual name (80000000) and the scratchpad. Everything else (hardware, the
 * other names of the same memory, numbers at odd places) ends in guest_access, one instruction at a time, with
 * the same rules as always. (Not seen: the names from C0000000 on, which would reach this program's own memory. None
 * in ten thousand million accesses over every USA level, counted on the PC.)
 *
 * The data cache has two ways to a byte this way, and goes by the lower 13 bits of the address: they must
 * be the same in both, or it would keep two copies. Hence the places of ram and scratch (n64/Makefile). */
#include <libdragon.h>
#include "r64.h"

uint32_t guest_pc GP_AREA, guest_bad GP_AREA; /* the last instruction stopped, and the address it wanted (n64/mem.S) */
unsigned long guest_faults;
void guest_vector(void);

enum { PAGE = 0x10000 }; /* 64 KB: 16 pairs of the 32 there are */

static void translate(int n, uint32_t guest, const uint8_t *even, const uint8_t *odd, uint32_t page)
{
    /* valid, may be written, for everybody, kept in the cache like any other memory (3 << 3); a page with nothing is not valid */
    uint32_t lo0 = even ? ((uint32_t)even & 0x1FFFFFFF) >> 12 << 6 | 0x1F : 1, lo1 = odd ? ((uint32_t)odd & 0x1FFFFFFF) >> 12 << 6 | 0x1F : 1;
    C0_WRITE_INDEX(n);
    C0_WRITE_PAGEMASK((page * 2 - 1) & ~0x1FFFu);
    C0_WRITE_ENTRYHI(guest + GUEST_HOME);
    C0_WRITE_ENTRYLO0(lo0);
    C0_WRITE_ENTRYLO1(lo1);
    C0_TLBWI();
}

static void hook(uint32_t vector)
{
    uint32_t *at = (uint32_t *)vector;
    at[0] = 0x08000000 | ((uint32_t)guest_vector >> 2 & 0x03FFFFFF); /* j guest_vector */
    at[1] = 0;
    data_cache_hit_writeback(at, 8);
    inst_cache_hit_invalidate(at, 8);
}

void guest_map(void)
{
    int n = 0;
    uint32_t a;
    if (((uint32_t)ram & (PAGE - 1)) || ((uint32_t)scratch & 0x1FFF)) fatal("the game's memory is at %p and %p: not where the translation can find it", ram, scratch);
    for (a = 0; a < RAM_SIZE; a += 2 * PAGE) translate(n++, 0x80000000 + a, ram + a, ram + a + PAGE, PAGE);
    translate(n++, 0x1F800000, scratch, 0, 0x1000); /* ponytail: the smallest page is 4 KB, so the 3 KB after the scratchpad reach our own small variables; the game never goes there (counted on the PC) */
    for (a = 0; n < 32; a += 0x2000) translate(n++, 0x40000000 + a, 0, 0, 0x1000); /* the rest, with nothing: addresses nobody looks up */
    hook(0x80000080); /* translation missing, 64-bit addresses */
    hook(0x80000000); /* the same, 32-bit */
    hook(0x80000180); /* the rest */
}

void guest_access(uint64_t *r, uint32_t pc, uint32_t a)
{
    uint32_t w = *(uint32_t *)pc, rt = w >> 16 & 31, v = (uint32_t)r[rt];
    a -= GUEST_HOME;
    guest_faults++;
    interp_until_tick = (int32_t)r[30]; /* the countdown, where C looks for it */
    switch (w >> 26) {
    case 0x20: r[rt] = (uint64_t)(int8_t)mem_r8_slow(a ^ BX); break;
    case 0x21: r[rt] = (uint64_t)(int16_t)mem_r16_slow(a ^ HX); break;
    case 0x23: r[rt] = (uint64_t)(int32_t)mem_r32_slow(a); break;
    case 0x24: r[rt] = mem_r8_slow(a ^ BX); break;
    case 0x25: r[rt] = mem_r16_slow(a ^ HX); break;
    case 0x28: mem_w8_slow(a ^ BX, v); break;
    case 0x29: mem_w16_slow(a ^ HX, v); break;
    case 0x2B: mem_w32_slow(a, v); break;
    default: fatal("the instruction %08X at %08X wants %08X", (unsigned)w, (unsigned)pc, (unsigned)a);
    }
    r[30] = (uint64_t)(int64_t)interp_until_tick;
}
