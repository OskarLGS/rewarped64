/* The first program of a ROM for consoles with 4 MB and with 8 (make -C n64 both; docs/14, "One ROM for both"): it looks at how much
 * memory there is, loads the program made for it as the SDK's boot code would have, and is gone. The boot code loads the first
 * program that it finds in the ROM; the others are found in the table of contents that n64tool writes. No SDK in here: it
 * would take the memory, and the notes left by the boot code, that the program to come expects untouched. */
#include <stdint.h>

#define PI ((volatile uint32_t *)0xA4600000)
#define NOTES ((volatile uint32_t *)0xA4000000) /* the boot code's: how much memory, a number by chance, the television, where the program was */
#define rom(at) (*(volatile uint32_t *)(0xB0000000u + (at)))
enum { TOC_MAGIC = 0x544F4330, LOAD = 1, UNPACKER = 0x64E36341, PACKED = 0x1000 };
extern uint32_t leave[], leave_end[];
extern uint8_t choose_start[], choose_end[];
static uint32_t unpacker[256] __attribute__((aligned(16)));

static void cache_out(void *p, uint32_t n) /* written back, and forgotten */
{
    uint32_t a = (uint32_t)p & ~15u;
    for (; a < (uint32_t)p + n; a += 16) __asm__ volatile("cache 0x15, 0(%0)" :: "r"(a));
}
static void pi_wait(void) { while (PI[4] & 3) {} }
static void bring(void *to, uint32_t from, uint32_t n)
{
    pi_wait();
    PI[0] = (uint32_t)to & 0x1FFFFFFF; PI[1] = 0x10000000 + from; PI[3] = ((n + 1) & ~1u) - 1;
}

void choose(void)
{
    const uint32_t memory = NOTES[0];
    uint32_t toc = 0x1000, elf, start, table, n, i, k, h[8];
    while (rom(toc) != TOC_MAGIC) toc += 16; /* right after the boot code, whose length varies */
    elf = rom(toc + 16 + rom(toc + 8) * (memory > 0x400000 ? 1 : 2)); /* number 0 is this one */
    start = rom(elf + 0x18); table = elf + rom(elf + 0x1C); n = rom(elf + 0x2C) >> 16;
    for (i = 0; i < n; i++) {
        for (k = 0; k < 8; k++) h[k] = rom(table + i * 32 + k * 4); /* kind, place in the file, where to, where to once unpacked, length, -, marks */
        if (h[0] == UNPACKER && h[4] <= sizeof unpacker) {
            cache_out(unpacker, sizeof unpacker);
            bring(unpacker, elf + h[1], h[4]);
            pi_wait();
        } else if (h[0] == LOAD && h[4]) {
            uint8_t *const to = (uint8_t *)h[2], *const out = (uint8_t *)h[3], *p;
            bring(to, elf + h[1], h[4]);
            if (h[6] & PACKED) { /* it may begin before all has come: it follows the transfer */
                const int long_ = ((int (*)(void *, int, void *))unpacker)(to, (int)h[4], out);
                pi_wait();
                for (p = to; p < to + h[4]; p++) if (p < out || p >= out + long_) *p = 0; /* what is left of the packed one: memory starts as zeros */
            }
            pi_wait();
        }
    }
    PI[4] = 2; /* its interrupt, not left waiting */
    NOTES[3] = (0x10000000 + elf) << 8;
    /* the last steps wipe this program, so they run from the RSP's memory, as the boot code's first do */
    for (k = 0; leave + k < leave_end; k++) NOTES[16 + k] = leave[k];
    ((void (*)(uint32_t, uint32_t, uint32_t, uint32_t))0xA4000040)(start, 0x80000000 + memory - 16, (uint32_t)choose_start | 0x20000000, (uint32_t)choose_end | 0x20000000);
}

__asm__(
    ".section .text.first, \"ax\"\n.set push\n.set noreorder\n.globl _start\n_start:\n"
    "  la $29, choose_end - 16\n  j choose\n  nop\n"
    ".balign 8\n.globl leave\nleave:\n" /* where to, its stack, and the memory to wipe */
    "  li $8, 0x80000000\n  addiu $9, $8, 0x2000\n"
    "1: cache 1, 0($8)\n  addiu $8, 16\n  bne $8, $9, 1b\n  nop\n"  /* the data cache, written back */
    "  li $8, 0x80000000\n  addiu $9, $8, 0x4000\n"
    "2: cache 0, 0($8)\n  addiu $8, 32\n  bne $8, $9, 2b\n  nop\n"  /* the instructions' */
    "3: sw $0, 0($6)\n  addiu $6, 4\n  bne $6, $7, 3b\n  nop\n"
    "  jr $4\n  move $29, $5\n"
    ".globl leave_end\nleave_end:\n.set pop\n.text\n");
