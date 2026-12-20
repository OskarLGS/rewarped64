/* Checks of translated code's way to memory (guest.c, mem.S) as a ROM without the game's data:
 *   make -C n64 test_memory.z64, then run it in ares and read the last line.
 * Every kind of access, at places of every kind (both memories, the other names of main memory, hardware, odd
 * numbers), by its usual road and by the exception, must do what mem_r8_slow and its family do. */
#define TRANSLATED
#include <libdragon.h>
#include "r64.h"

static int bad, done;
static void same(const char *what, uint32_t at, uint32_t got, uint32_t want)
{
    done++;
    if (got != want && bad++ < 20) debugf("%s at %08lX: %08lX instead of %08lX\n", what, (unsigned long)at, (unsigned long)got, (unsigned long)want);
}

/* base and offset apart, as the game has them */
#define TRY(off) do { \
    uint32_t a = base + (uint32_t)(off), v = a * 2654435761u; \
    same("r8", a, mem_r8(base, off), mem_r8_slow(a)); same("s8", a, mem_s8(base, off), (uint32_t)(int8_t)mem_r8_slow(a)); \
    same("r16", a, mem_r16(base, off), mem_r16_slow(a)); same("s16", a, mem_s16(base, off), (uint32_t)(int16_t)mem_r16_slow(a)); \
    same("r32", a, mem_r32(base, off), mem_r32_slow(a)); \
    if ((a & 0x1FFFFFFFu) >= 0x1F800400u) break; /* writing to hardware: below */ \
    mem_w8(base, off, v); same("w8", a, mem_r8_slow(a), v & 0xFF); \
    mem_w16(base, off, v); same("w16", a, mem_r16_slow(a), v & 0xFFFF); same("w16", a - 4, mem_r32_slow((a & ~3u) - 4), low); \
    mem_w32(base, off, ~v); same("w32", a, mem_r32_slow(a), ~v); } while (0)

static uint32_t __attribute__((noinline)) checks(uint32_t pc, uint32_t unused)
{
    static const uint32_t places[] = { 0x80000010, 0x80060000, 0x8010FFF0, 0x801FFF00, 0x1F800010, 0x1F8003A0, 0x00001000, 0x80234560, 0xA0012340, 0x807FFF00, 0x1F801070, 0x1F801C00 };
    unsigned i, j;
    for (i = 0; i < sizeof places / sizeof *places; i++)
        for (j = 0; j < 4; j++) {
            uint32_t base = places[i] + j, low = mem_r32_slow((base & ~3u) - 4);
            TRY(0);
            low = mem_r32_slow((base & ~3u)); TRY(4);
            base += 0x8000; low = mem_r32_slow(((base - 0x7FF1) & ~3u) - 4); TRY(-0x7FF1);
            base -= 0x10000; low = mem_r32_slow(((base + 0x7FFE) & ~3u) - 4); TRY(0x7FFE);
        }
    /* constant addresses are made another way */
    mem_w32(0x80060000u, 0x1234, 0x89ABCDEF); same("constant", 0x80061234, mem_r32_slow(0x80061234), 0x89ABCDEF);
    same("constant", 0x80061235, mem_r8(0x80060000u, 0x1235), 0xCD); same("constant", 0x80061236, mem_s16(0x80060000u, 0x1236), 0xFFFF89AB);
    mem_w32(0x1F800000u, 0x44, 77); same("constant", 0x1F800044, mem_r32_slow(0x1F800044), 77);
    /* a write to the hardware that lets an interrupt through must be seen by the countdown */
    {
        volatile uint32_t mask = 0x1F801000u;
        int32_t before;
        hw_raise(0); cpu.cop0[12] = 0x401;
        before = countdown;
        mem_w32(mask, 0x74, 1);
        same("countdown", 0x1F801074, (uint32_t)(before - countdown), 0x40000000);
        same("held", 0x1F801074, (uint32_t)interp_held, 0x40000000);
    }
    { /* everything else is as it was: multiplication's result, say */
        uint32_t hi, lo, v, from = 0x1F801074u + GUEST_HOME;
        __asm__ volatile("mthi %4; mtlo %5; lw %2, 0(%3); mfhi %0; mflo %1" : "=&d"(hi), "=&d"(lo), "=&d"(v) : "d"(from), "d"(0x11223344), "d"(0x55667788) : "hi", "lo");
        same("hi", 0, hi, 0x11223344); same("lo", 0, lo, 0x55667788); same("mask", 0x1F801074, v, 1);
    }
    return pc + unused;
}

int main(void)
{
    debug_init_isviewer();
    guest_map();
    interp_until_tick = 1000;
    ENTER(checks, 0, 0);
    debugf("memory: %d checks, %d wrong, %lu accesses done the long way\n", done, bad, guest_faults);
    for (;;) {}
}
