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
#include <malloc.h>
#include <string.h>
#include "r64.h"

uint32_t guest_pc GP_AREA, guest_bad GP_AREA; /* the last instruction stopped, and the address it wanted (n64/mem.S) */
unsigned long guest_faults;
void guest_vector(void), guest_first(void), guest_refill(void);
#ifdef R64_PIECES
#define FIRST guest_first
#else
#define FIRST guest_vector
#endif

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

static void hook(uint32_t vector, void (*to)(void))
{
    uint32_t *at = (uint32_t *)vector;
    at[0] = 0x08000000 | ((uint32_t)to >> 2 & 0x03FFFFFF); /* j */
    at[1] = 0;
    data_cache_hit_writeback(at, 8);
    inst_cache_hit_invalidate(at, 8);
}

#ifdef R64_POOL
int pieces_open(void); /* pool.c */
#elif defined R64_PIECES
/* The first 384 KB of the game's memory are the kernel's and the original program: 72 KB are looked at while playing, and
 * the rest is code that ours has replaced (docs/14, "The holes given back"). So a piece of 4 KB is there only if somebody
 * has touched it: the first time the instruction stops, guest_missing (mem.S) calls guest_piece, and it goes on. What a
 * piece has in it comes from the executable in the cartridge. When all the places are taken the oldest one that nobody has
 * written goes; so a piece is closed to writing until the first write, which stops too.
 * The rest of the 2 MB is always there, in one stretch and in pages of 64 KB that stay in the table. */
__asm__(".globl ram\nram = 0x40000000"); /* 80000000 + GUEST_HOME: the same names as the functions by hand use */
#ifndef PIECES_ROOM
#define PIECES_ROOM 20
#endif
enum { PIECE = 0x1000, PLACES = PIECES_ROOM, LOW = PIECES_END / PIECE };
static uint8_t *places, *high;                /* PLACES pieces; and from PIECES_END on */
static uint8_t place_of[LOW], written[LOW];   /* plus one, 0: it is not there */
static uint8_t holds[PLACES];                 /* the piece in each place, plus one */
static uint32_t program_at, program, program_end, fixed; /* in the cartridge; from and to where in memory; entries of the table that stay */
uint32_t guest_pieces, guest_most, guest_brought;
static uint32_t written_now;

int guest_program(uint32_t load, uint32_t size)
{
    uint32_t i;
    program = load & (RAM_SIZE - 1); program_end = program + size;
    program_at = dfs_rom_addr("game.exe") + 0x800;
    if (program >= PIECES_END || program_end > RAM_SIZE || (program & 3) || (size & 3)) return 1;
    if (program_end > PIECES_END) { /* what lies in the part that is always there */
        uint32_t *w = (uint32_t *)(void *)high, n = program_end - PIECES_END;
        data_cache_hit_invalidate(w, (n + 15) & ~15u);
        dma_read(w, program_at + PIECES_END - program, n);
        for (i = 0; i < n / 4; i++) w[i] = __builtin_bswap32(w[i]);
        program_end = PIECES_END;
    }
    for (i = 0; i < LOW; i++) if (place_of[i] && (i + 1) * PIECE > program && i * PIECE < program_end) fatal("a piece of the program was wanted before the program");
    return 0;
}

static uint32_t lo_of(uint32_t p) /* its half of an entry: 1 is "for everybody", and nothing there */
{
    return place_of[p] ? (((uint32_t)places & 0x1FFFFFFF) / PIECE + place_of[p] - 1u) << 6 | 0x1B | (written[p] ? 4 : 0) : 1;
}

static void entry(uint32_t p) /* the pair of pieces that p is in, as it is now: over its entry if it has one, or over anyone that does not stay */
{
    static uint32_t turn;
    p &= ~1u;
    C0_WRITE_PAGEMASK(0);
    C0_WRITE_ENTRYHI((uint32_t)ram + p * PIECE);
    __asm__ volatile("nop; nop; tlbp; nop; nop; nop");
    if ((int32_t)C0_INDEX() < 0) { C0_WRITE_INDEX(fixed + turn); if (++turn == 32 - fixed) turn = 0; }
    C0_WRITE_ENTRYLO0(lo_of(p));
    C0_WRITE_ENTRYLO1(lo_of(p + 1));
    __asm__ volatile("nop; nop; tlbwi; nop; nop; nop");
}

/* An even piece only goes to an even place: the data cache looks at one bit more of the address than the pieces change, so this
 * way a place is found by both its names at the same spot of the cache, and nothing has to be written back. */
static void bring(uint32_t p)
{
    static uint8_t next[2];
    uint32_t odd = p & 1, n, i, k, from = p * PIECE, to = from + PIECE;
    uint32_t *w;
    for (n = 0; ; n++) {
        k = next[odd] * 2u + odd;
        if (++next[odd] == PLACES / 2) next[odd] = 0;
        if (!holds[k] || !written[holds[k] - 1]) break;
        if (n == PLACES) fatal("no place for the piece %05X of the game's memory: %d are written", (unsigned)from, PLACES / 2);
    }
    if (holds[k]) {
        uint32_t old = holds[k] - 1u;
        place_of[old] = 0; guest_pieces--;
        entry(old);
    }
    holds[k] = (uint8_t)(p + 1); place_of[p] = (uint8_t)(k + 1); written[p] = 0;
    guest_pieces++; guest_brought++;
    w = (uint32_t *)(void *)(places + k * PIECE);
    if (from < program) from = program;
    if (to > program_end) to = program_end;
    data_cache_hit_invalidate(w, PIECE);
    if (from < to) dma_read((uint8_t *)w + from % PIECE, program_at + (from - program), to - from);
    for (i = 0; i < PIECE; i += 4) w[i / 4] = p * PIECE + i >= from && p * PIECE + i < to ? __builtin_bswap32(w[i / 4]) : 0;
}

/* Called with everything stopped, from the exception itself. why: 1 a write where only reading was allowed, 2 or 3 it is not in the table (3: to write) */
void guest_piece(uint32_t a, uint32_t why)
{
    uint32_t p = (a - (uint32_t)ram) / PIECE;
    if (p >= LOW) fatal("the game's memory at %08X is not in the table", (unsigned)a);
    if (!place_of[p]) bring(p);
    if (why != 2 && !written[p]) { written[p] = 1; if (++written_now > guest_most) guest_most = written_now; }
    entry(p);
}

uint32_t guest_physical(const void *place)
{
    uint32_t at = (uint32_t)place - (uint32_t)ram;
    if (at < PIECES_END || at >= RAM_SIZE) fatal("%08X has no fixed place", (unsigned)(uint32_t)place);
    return ((uint32_t)high & 0x1FFFFFFF) + at - PIECES_END;
}

static __attribute__((noinline)) int pieces_open(void) /* how many entries it takes */
{
    int n = 0;
    uint32_t a;
    const uint8_t *all;
    if (((uint32_t)scratch & 0x1FFF)) fatal("the scratchpad is at %p: not where the translation can find it", scratch);
    if (!(high = memalign(PAGE, RAM_SIZE - PIECES_END)) || !(places = memalign(PIECE * 2, PLACES * PIECE))) fatal("no memory for the game's");
    memset(high, 0, RAM_SIZE - PIECES_END);
    data_cache_hit_writeback_invalidate(high, RAM_SIZE - PIECES_END); /* from here on by its other name */
    data_cache_hit_writeback_invalidate(places, PLACES * PIECE);
    all = high - PIECES_END;
    for (a = PIECES_END; a < RAM_SIZE; a += 2 * PAGE) translate(n++, 0x80000000 + a, all + a, all + a + PAGE, PAGE);
    fixed = (uint32_t)n + 1; /* and the scratchpad's */
    return n;
}
#else
uint32_t guest_physical(const void *place) { return PhysicalAddr(place); }
#endif

void guest_map(void)
{
    int n = 0;
    uint32_t a;
#ifdef R64_PIECES
    n = pieces_open();
#else
    if (((uint32_t)ram & (PAGE - 1)) || ((uint32_t)scratch & 0x1FFF)) fatal("the game's memory is at %p and %p: not where the translation can find it", ram, scratch);
    for (a = 0; a < RAM_SIZE; a += 2 * PAGE) translate(n++, 0x80000000 + a, ram + a, ram + a + PAGE, PAGE);
#endif
    translate(n++, 0x1F800000, scratch, 0, 0x1000); /* ponytail: the smallest page is 4 KB, so the 3 KB after the scratchpad reach our own small variables; the game never goes there (counted on the PC) */
    for (a = 0; n < 32; a += 0x2000) translate(n++, 0x60000000 + a, 0, 0, 0x1000); /* the rest, with nothing: addresses nobody looks up */
#ifdef R64_POOL
    __asm__ volatile("mtc0 %0, $6; mtc0 $0, $5; nop; nop" : : "r"(1)); /* the first entry stays (wired), the others change hands; pages of 4 KB */
    hook(0x80000080, guest_refill);
    hook(0x80000000, guest_refill);
#else
    hook(0x80000080, FIRST); /* translation missing, 64-bit addresses */
    hook(0x80000000, FIRST); /* the same, 32-bit */
#endif
    hook(0x80000180, FIRST); /* the rest */
}

/* The instruction stopped was right after a jump, which has to be made again: to where. (Functions by hand have loads there: "return what
 * this points at".) The registers are those from before the load, as the jump saw them. */
static uint32_t jump_from(const uint64_t *r, uint32_t pc)
{
    uint32_t w = *(uint32_t *)pc, op = w >> 26, rs = w >> 21 & 31, rt = w >> 16 & 31, near = pc + 4 + ((uint32_t)(int32_t)(int16_t)w << 2);
    int64_t s = (int64_t)r[rs], t = (int64_t)r[rt];
    int yes;
    if (op == 2 || op == 3) return ((pc + 4) & 0xF0000000) | (w & 0x03FFFFFF) << 2;
    if (rs == 1 || (rs > 25 && rs < 30) || (op != 0 && op != 1 && (rt == 1 || (rt > 25 && rt < 30)))) fatal("a jump at %08X by a register that is not kept", (unsigned)pc);
    if (op == 0 && ((w & 63) == 8 || (w & 63) == 9)) return (uint32_t)s;
    switch (op == 1 ? 64 + (rt & 1) : op & ~16u) { /* 16 more: the "likely" ones, which do not get here if they do not jump */
    case 64: yes = s < 0; break;
    case 65: yes = s >= 0; break;
    case 4: yes = s == t; break;
    case 5: yes = s != t; break;
    case 6: yes = s <= 0; break;
    case 7: yes = s > 0; break;
    default: yes = 0; fatal("no way back to the jump %08X at %08X", (unsigned)w, (unsigned)pc);
    }
    return yes ? near : pc + 8;
}

void guest_access(uint64_t *r, uint32_t pc, uint32_t a)
{
    if (pc & 1) { pc &= ~1u; guest_pc = jump_from(r, pc) - 4; pc += 4; } /* guest_fault goes on 4 after guest_pc */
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
