/* Rewarped 64 runtime: PSX machine state shared by the interpreter, the
 * recompiled code and the hardware layer of each platform. */
#ifndef R64_H
#define R64_H

/* What only the first two games need (docs/12). The PC has it always; on the N64 only their own builds do, so
 * that the third game's code stays where it is in the instruction cache: a few hundred bytes more in the kernel
 * made level 1 2% slower. */
#ifndef R64_SMALL
#define R64_FIRST_GAMES
#define R64_OLD_PAGES /* the first alone: its compressed pages (pack_old.c) */
#endif
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "disc.h"
#define LOW(a) (0x##a##u & 0xFFFF) /* half an address, for a table: LOW(80012345); written whole, tools/handfor.py finds it */

typedef struct {
    uint32_t r[32], hi, lo;
    uint32_t cop0[32];
} Cpu;

enum { V0 = 2, V1, A0, A1, A2, A3, T0, T1, T2, GP = 28, SP, FP, RA };

#define RAM_SIZE 0x200000
#define RETURN_TO_HOST 0xFFFFFFF0u /* fake return address: running into it ends interp_run */

/* On the N64 one register always points at a 64 KB area of "small" variables, and what is in there is
 * reached with one instruction. Anywhere else the address has to be made first, with two more. Nearly
 * every statement of translated code touches the program's registers, so they live in that area. */
#ifdef N64
#define GP_AREA __attribute__((section(".sbss")))
#define FAR_AREA __attribute__((section(".bss.far"))) /* small but seldom used: kept out of that area, which is full */
#else
#define GP_AREA
#define FAR_AREA
#endif
extern Cpu cpu GP_AREA;
#ifdef N64 /* each where the address translation wants it (guest_map, n64/guest.c) */
#ifdef R64_PIECES /* an address that the processor translates, and not a variable: guest_physical says where a place of it really is */
extern uint8_t ram[RAM_SIZE];
enum { PIECES_END = 0x60000 }; /* up to here (the original's program), by pieces of 4 KB; from here on, all of it and in one stretch */
#else
extern uint8_t ram[RAM_SIZE] __attribute__((section(".guest_ram"), aligned(0x10000)));
#endif
uint32_t guest_physical(const void *place); /* for who does not translate: the second processor, the cartridge */
extern uint8_t scratch[0x400] __attribute__((section(".sdata.first"), aligned(0x2000)));
#else
extern uint8_t ram[RAM_SIZE], scratch[0x400];
#endif

/* Guest memory. Addresses are PSX addresses in any segment. */
uint8_t *mem_ptr(uint32_t addr);  /* where the words at an address (a multiple of 4) are kept; NULL for hardware */
uint8_t *mem_byte(uint32_t addr); /* where one byte is kept; NULL for hardware. Never walk from it: use these */
void mem_get(void *dst, uint32_t addr, uint32_t n);       /* bytes out of memory (zeros where there is none) */
void mem_put(uint32_t addr, const void *src, uint32_t n); /* bytes into memory */
#define PACK_NOTE 0x34365250u /* the first game on the N64: a packed page that is only a note of which it is (pack.c, n_open_page.c) */
void pack_page_to(uint32_t recipe, uint32_t to);
uint32_t mem_r8_slow(uint32_t addr), mem_r16_slow(uint32_t addr), mem_r32_slow(uint32_t addr);
void mem_w8_slow(uint32_t addr, uint32_t v), mem_w16_slow(uint32_t addr, uint32_t v), mem_w32_slow(uint32_t addr, uint32_t v);

/* The console stores numbers low byte first. Files, tables and registers kept as bytes
 * are read with these; on a PC they do nothing. (Main memory has its own rule: below.) */
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define LE16(v) __builtin_bswap16((uint16_t)(v))
#define LE32(v) __builtin_bswap32((uint32_t)(v))
#else
#define LE16(v) ((uint16_t)(v))
#define LE32(v) ((uint32_t)(v))
#endif

/* A number in memory, low byte first, at any address. */
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
/* byte by byte: the compiler would otherwise call memcpy and a swap routine for each access */
static inline uint32_t le_r16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static inline uint32_t le_r32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static inline void le_w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void le_w32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
#else
static inline uint32_t le_r16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static inline uint32_t le_r32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static inline void le_w16(uint8_t *p, uint32_t v) { uint16_t x = (uint16_t)v; memcpy(p, &x, 2); }
static inline void le_w32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
#endif

/* How main memory is laid out here.
 * On a PC: byte for byte as on the console.
 * On a host that stores numbers high byte first (the N64): each group of four bytes is
 * kept turned over, so that a 32-bit number, by far the commonest access, is read with one
 * instruction and no swapping. The price: the byte at address a lives at a ^ 3 (BX) and the
 * 16-bit number at a ^ 2 (HX), and nothing may copy bytes in or out without knowing
 * (mem_get, mem_put, mem_byte). -DR64_FLIP makes a PC use that layout too, swapping as
 * it goes: slower, but it lets every test on the PC check the layout the N64 runs. */
#if (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__) || defined(R64_FLIP)
#define MEM_FLIP 1
#define BX 3u
#define HX 2u
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define MEMW(v) ((uint32_t)(v))
#define MEMH(v) ((uint16_t)(v))
#define MEMWC(v) (v)
#else
#define MEMW(v) __builtin_bswap32((uint32_t)(v))
#define MEMH(v) __builtin_bswap16((uint16_t)(v))
#define MEMWC(v) ((uint32_t)(v) >> 24 | ((uint32_t)(v) >> 8 & 0xFF00u) | ((uint32_t)(v) << 8 & 0xFF0000u) | (uint32_t)(v) << 24)
#endif
typedef uint32_t __attribute__((may_alias)) mem_u32;
typedef uint16_t __attribute__((may_alias)) mem_u16;
/* a number at its place in memory; the place must be a multiple of its size */
static inline uint32_t ram_r16(const uint8_t *p) { return MEMH(*(const mem_u16 *)p); }
static inline uint32_t ram_r32(const uint8_t *p) { return MEMW(*(const mem_u32 *)p); }
static inline void ram_w16(uint8_t *p, uint32_t v) { *(mem_u16 *)p = MEMH(v); }
static inline void ram_w32(uint8_t *p, uint32_t v) { *(mem_u32 *)p = MEMW(v); }
#define MEM_OK(a, n) (!((a) & (0x1F800000u | ((n) - 1u)))) /* main memory, and a multiple of n */
#else
#define MEM_FLIP 0
#define BX 0u
#define HX 0u
#define MEMWC(v) (v)
#define ram_r16 le_r16
#define ram_r32 le_r32
#define ram_w16 le_w16
#define ram_w32 le_w32
#define MEM_OK(a, n) MEM_FAST(a)
#endif

/* Nearly every access is to main memory, so that case is decided right where the access
 * is made, with no call: one mask, one compare. Everything else (scratchpad, hardware,
 * writes while the program has the cache "isolated") takes the slow road. */
#define MEM_FAST(a) (((a) & 0x1FFFFFFF) < 0x800000) /* main memory, in any of its mirrors */
#define MEM_AT(a) (ram + ((a) & (RAM_SIZE - 1)))
void fatal(const char *fmt, ...);
/* return NOT_OURS("..."): a function by hand meets what its page says cannot happen. On the PC the original does it; the N64 has
 * no original, and stops with a message. */
#ifdef R64_SMALL
#define NOT_OURS(what) (fatal(what), 0)
#else
#define NOT_OURS(what) 0
#endif
void interp_attend(void); /* below */
#ifdef R64_NEVER_ISOLATED /* the N64: the question costs as much as the write, and no disc known ever isolates the cache (docs/06) */
#define CACHE_ISOLATED 0
static inline void cop0_write(int r, uint32_t v) { if (r == 12 && (v & 0x10000)) fatal("the program isolates the cache, and this build does not know how"); cpu.cop0[r] = v; interp_attend(); }
#else
#define CACHE_ISOLATED (cpu.cop0[12] & 0x10000) /* writes go to the cache, not to memory */
static inline void cop0_write(int r, uint32_t v) { cpu.cop0[r] = v; interp_attend(); }
#endif
static inline void cop0_restore(void) { cpu.cop0[12] = (cpu.cop0[12] & ~0xFu) | ((cpu.cop0[12] >> 2) & 0xF); interp_attend(); } /* rfe: interrupts as they were */
#define MEM_WRITABLE (!CACHE_ISOLATED)

/* Before writing all of p..p+n: the N64's data cache would first read from memory the lines it is
 * about to lose, and that wait is most of what a write to new memory costs. This tells it not to,
 * for the 16-byte lines that lie wholly inside. */
static inline void about_to_fill(uint8_t *p, uint32_t n)
{
#ifdef __mips__
    uint8_t *line = (uint8_t *)(((uintptr_t)p + 15) & ~(uintptr_t)15), *end = p + n;
    for (; line + 16 <= end; line += 16) __asm__ volatile ("cache 0x0D, 0(%0)" : : "r" (line) : "memory"); /* create dirty exclusive */
#else
    (void)p; (void)n;
#endif
}
/* While a function rewritten by hand is checked (natives.c), every write to main memory notes its 4 KB page first,
 * so that only the pages written have to be copied and compared. Not on the N64. */
#ifndef R64_SMALL
extern uint8_t mem_dirty_on;
void mem_dirty_note(uint32_t a);
#define MEM_NOTE(a) do { if (mem_dirty_on) mem_dirty_note(a); } while (0)
#else
#define MEM_NOTE(a) ((void)0)
#endif
static inline uint32_t mem_r8(uint32_t a) { return MEM_FAST(a) ? *MEM_AT(a ^ BX) : mem_r8_slow(a); }
static inline uint32_t mem_r16(uint32_t a) { return MEM_OK(a, 2) ? ram_r16(MEM_AT(a ^ HX)) : mem_r16_slow(a); }
static inline uint32_t mem_r32(uint32_t a) { return MEM_OK(a, 4) ? ram_r32(MEM_AT(a)) : mem_r32_slow(a); }
static inline void mem_w8(uint32_t a, uint32_t v) { if (MEM_FAST(a) && MEM_WRITABLE) { MEM_NOTE(a); *MEM_AT(a ^ BX) = (uint8_t)v; } else mem_w8_slow(a, v); }
static inline void mem_w16(uint32_t a, uint32_t v) { if (MEM_OK(a, 2) && MEM_WRITABLE) { MEM_NOTE(a); ram_w16(MEM_AT(a ^ HX), v); } else mem_w16_slow(a, v); }
static inline void mem_w32(uint32_t a, uint32_t v) { if (MEM_OK(a, 4) && MEM_WRITABLE) { MEM_NOTE(a); ram_w32(MEM_AT(a), v); } else mem_w32_slow(a, v); }

/* Functions rewritten by hand (runtime/n_*.c, built with HAND) reach the game's memory on the N64 the way translated
 * code does (see GUEST_AT below): at its own address moved by GUEST_HOME, in one instruction and with no test,
 * where the calls above take a dozen. Only for main memory and the scratchpad: any other address stops the
 * instruction, and here the compiler may have put it where it cannot be taken up again.
 * ponytail: no way out for hardware addresses; a native that may get one uses the calls (mem_r32_slow and friends). */
#if defined N64 && defined HAND
#define HAND_AT(t, a, x) (*(t *)((((uint32_t)(a)) ^ (x)) + GUEST_HOME))
#define mem_r8(a) ((uint32_t)HAND_AT(uint8_t, a, BX))
#define mem_r16(a) ((uint32_t)HAND_AT(uint16_t, a, HX))
#define mem_r32(a) HAND_AT(uint32_t, a, 0)
#define mem_w8(a, v) (HAND_AT(uint8_t, a, BX) = (uint8_t)(v))
#define mem_w16(a, v) (HAND_AT(uint16_t, a, HX) = (uint16_t)(v))
#define mem_w32(a, v) (HAND_AT(uint32_t, a, 0) = (uint32_t)(v))
#endif

#if defined N64 && defined TRANSLATED
register int32_t countdown __asm__("$30");
#else
#define countdown interp_until_tick
#endif

/* Translated code says GUEST(register, offset) for an address, because on the N64 it has its own ways to
 * memory. One is the routines in n64/mem.S, called so that the compiler knows how little they change. Of
 * the variables of this program only those listed here may be different afterwards (a hardware register
 * may have been written); in particular not cpu, so the program's registers can stay in real ones. */
#if defined N64 && defined TRANSLATED
#define GUEST(base, off) base, off
#define MEM_STATE "+r"(countdown), "+m"(interp_held), "+m"(interp_event)
#define MEM_CALL(name) ".set push; .set noreorder; jal " name "; addiu $4, %z[base], %[off]; .set pop"
#define MEM_READ(name, b, o) ({ register uint32_t v_ __asm__("$2"); \
    __asm__ volatile(MEM_CALL(name) : "=r"(v_), MEM_STATE : [base]"dJ"(b), [off]"I"((int32_t)(o)) : "$1", "$4", "$31", "hi", "lo"); v_; })
#define MEM_WRITE(name, b, o, v) ({ uint32_t b_ = (b), t_ = (v); register uint32_t v_ __asm__("$5") = t_; \
    __asm__ volatile(MEM_CALL(name) : MEM_STATE : [base]"dJ"(b_), [off]"I"((int32_t)(o)), "r"(v_) : "$1", "$2", "$4", "$31", "hi", "lo"); })
/* The functions that talk to the hardware (the translator knows them) use those routines. */
#define any_r8(...) MEM_READ("near_r8", __VA_ARGS__)
#define any_r16(...) MEM_READ("near_r16", __VA_ARGS__)
#define any_r32(...) MEM_READ("near_r32", __VA_ARGS__)
#define any_w8(...) MEM_WRITE("near_w8", __VA_ARGS__)
#define any_w16(...) MEM_WRITE("near_w16", __VA_ARGS__)
#define any_w32(...) MEM_WRITE("near_w32", __VA_ARGS__)
/* All the others read and write memory with the processor's own instruction, with the game's address:
 * its address translation (guest_map, n64/guest.c) finds the game's memory and the scratchpad there. An
 * address with neither behind it, or an odd one, stops the instruction, and guest_access does it the long way.
 * The translation does not look at addresses from 80000000 to BFFFFFFF, where the game's are, so all of them are
 * moved first, by GUEST_HOME, kept in a register of its own: 80000000 is then 40000000, and the scratchpad DF800000. */
register uint32_t guest_home __asm__("$23"); /* (s7: enter_translated) */
#define GUEST_AT(b) ((b) + (__builtin_constant_p(b) ? GUEST_HOME : guest_home))
/* noreorder: or the assembler may put it right after a jump, where an instruction cannot be stopped and taken up again */
#define GUEST_ASM(text) ".set push; .set noreorder; " text "; .set pop"
#define GUEST_LOAD(op, at, off) ({ uint32_t v_; __asm__ volatile(GUEST_ASM(op " %[v], %[o](%[b])") : [v]"=d"(v_), MEM_STATE : [b]"d"(at), [o]"I"(off)); v_; })
#define GUEST_STORE(op, at, off, v) __asm__ volatile(GUEST_ASM(op " %z[x], %[o](%[b])") : MEM_STATE : [x]"dJ"(v), [b]"d"(at), [o]"I"(off))
/* Smaller numbers are turned over inside their word (BX, HX); whole words of the offset do not change that. */
#define GUEST_PART(b, o, flip) ((GUEST_AT(b) + ((o) & 3u)) ^ (flip))
#define GUEST_REST(o) ((int32_t)(o) & ~3)
#define mem_r8_(b, o) GUEST_LOAD("lbu", GUEST_PART(b, o, BX), GUEST_REST(o))
#define mem_s8_(b, o) GUEST_LOAD("lb", GUEST_PART(b, o, BX), GUEST_REST(o))
#define mem_r16_(b, o) GUEST_LOAD("lhu", GUEST_PART(b, o, HX), GUEST_REST(o))
#define mem_s16_(b, o) GUEST_LOAD("lh", GUEST_PART(b, o, HX), GUEST_REST(o))
#define mem_r32_(b, o) GUEST_LOAD("lw", GUEST_AT(b), (int32_t)(o))
#define mem_w8_(b, o, v) ({ uint32_t x_ = (v); GUEST_STORE("sb", GUEST_PART(b, o, BX), GUEST_REST(o), x_); })
#define mem_w16_(b, o, v) ({ uint32_t x_ = (v); GUEST_STORE("sh", GUEST_PART(b, o, HX), GUEST_REST(o), x_); })
#define mem_w32_(b, o, v) ({ uint32_t x_ = (v); GUEST_STORE("sw", GUEST_AT(b), (int32_t)(o), x_); })
#define mem_r8(...) mem_r8_(__VA_ARGS__)
#define mem_s8(...) mem_s8_(__VA_ARGS__)
#define mem_r16(...) mem_r16_(__VA_ARGS__)
#define mem_s16(...) mem_s16_(__VA_ARGS__)
#define mem_r32(...) mem_r32_(__VA_ARGS__)
#define mem_w8(...) mem_w8_(__VA_ARGS__)
#define mem_w16(...) mem_w16_(__VA_ARGS__)
#define mem_w32(...) mem_w32_(__VA_ARGS__)
#else
#define GUEST(base, off) ((base) + (off))
#define any_r8 mem_r8
#define any_r16 mem_r16
#define any_r32 mem_r32
#define any_w8 mem_w8
#define any_w16 mem_w16
#define any_w32 mem_w32
#define mem_s8(a) ((uint32_t)(int8_t)mem_r8(a))
#define mem_s16(a) ((uint32_t)(int16_t)mem_r16(a))
#endif
#define any_s8(...) ((uint32_t)(int8_t)any_r8(__VA_ARGS__))
#define any_s16(...) ((uint32_t)(int16_t)any_r16(__VA_ARGS__))
#ifdef N64
#define GUEST_HOME 0xC0000000u
void guest_map(void);                  /* before any translated code runs */
int guest_program(uint32_t load, uint32_t size); /* what the pieces have in them the first time: rom:/game.exe, there. Not 0: it does not fit */
extern uint32_t guest_pieces, guest_most, guest_brought; /* pieces in memory; the most written ones at once; brought so far */
extern unsigned long guest_faults;     /* accesses done the long way so far */
#endif

/* Runs guest code at pc until it returns to RETURN_TO_HOST or the budget runs out.
 * Returns the number of instructions executed. */
uint64_t interp_run(uint32_t pc, uint64_t budget);
extern uint32_t interp_pc; /* where the interpreter stopped */

/* The three things that can break the flow at the start of a block. They are rare, and the
 * common case must be short because it is repeated at every block: so translated code asks only
 * one question, whether the countdown to the next clock tick ran out. Whoever makes one of the
 * three happen calls interp_attend, which takes a huge number (interp_held) off the countdown
 * while there is something to see to; the true countdown is interp_left. Calling it late only
 * costs time when the thing has gone away, but is an error when it has just come. */
extern union interp_event {
    struct { uint8_t stop, load_reg, irq, unused; } b;
    uint32_t any;
} interp_event;
#define interp_stop interp_event.b.stop         /* set at every vertical blank: the run returns to the host */
#define interp_load_reg interp_event.b.load_reg /* register a loaded value is on its way to; 0 = none */
#define hw_irq interp_event.b.irq               /* non-zero while an enabled interrupt is waiting */
extern int interp_held;
#define interp_left (interp_until_tick + interp_held)
void load_waits(int reg, uint32_t v);                       /* a load whose value must not reach its register yet */
int block_slow(uint32_t addr); /* a block, already charged, that needs attention; 1 = leave, for interp_leave */
extern uint32_t native_next GP_AREA; /* where the script interpreter by hand (n_script.c) had to be left, when not through a3; else 0 */
uint32_t level_call_script(uint32_t pc); /* the same for the code after a script's instruction 0x49 */
uint32_t level_call(uint32_t pc); /* translated code calls an address outside the executable: level code runs there; the rest comes back as it is, for interp_run */
int block_enter(uint32_t addr); /* coming into translated code from outside: the whole rule, charge included; the same answer */
extern uint32_t interp_leave;                              /* (not the return value: any address is possible, 0 too) */
int run_slow(unsigned k, uint32_t pc);                       /* the same for a run of level-file code; 1 = leave */

/* Hardware registers. */
uint32_t hw_read(uint32_t addr, int size);
void hw_write(uint32_t addr, uint32_t v, int size);
#ifndef R64_SMALL
void hw_lines(uint32_t kept[3], int put_back);
extern int interp_before_kernel; /* interp_run stops at the kernel's door and does not go in */
extern void (*hw_write_seen)(uint32_t addr, uint32_t v, int size); /* called with every write while set (natives.c) */
#endif
void hw_tick(int cycles);  /* advances time: video frames, CD drive */
int hw_idle(void);         /* cycles that can pass with nothing happening; */
void hw_pass(int cycles);  /* and letting them pass, in one go */
void hw_raise(int bit);    /* requests an interrupt (bit of the interrupt status register) */
extern int hw_pal;         /* the program chose the European video standard: 50 frames per second */
void hw_first_vblank(uint64_t at);
extern unsigned long hw_frames; /* video frames since power on */
int hw_take_irq(int bit);  /* if that interrupt is waiting and enabled, acknowledge it and return 1 */

/* The disc (pack.c): a raw image or a pack, whatever the file is. */
void cd_open(const char *path);
uint32_t disc_size(void);                       /* in sectors */
void disc_sector(uint32_t lba, uint8_t *raw);   /* 2352 bytes, as the drive reads them */
const uint8_t *disc_data(uint32_t lba, uint8_t *raw); /* only its 2,048 bytes of data: in raw, or where they are already */
/* A page of textures passes through the game's memory only to be put in video memory, and with TEXTURE_CART all that is looked
 * at there is its head (gpu_cart.c). So on the N64 the rest is not even read, and disc_data gives 0 for it. */
#if defined N64 && defined TEXTURE_CART
#define NO_TEXELS
#endif
/* The same for the pages of sound with SOUND_CART: the recordings are not brought (pack.c). A PC can be built so too, to try it. */
#if defined N64 && defined SOUND_CART
#define NO_SAMPLES
#endif
#ifdef NO_SAMPLES
typedef struct { int32_t at; uint32_t blocks, first, flags; int32_t loop; } PackSound; /* in blocks of 16 bytes: where in the upload (before it: negative), how long, which in the cartridge; its last block's flags (1 end, 2 goes back), its loop point (-1: none) */
int pack_put_sounds(uint32_t lba, uint32_t to);
void pack_covered(uint32_t from, uint32_t bytes);
int pack_uploaded(uint32_t guest, uint32_t n, const PackSound **list);
#endif
#if defined N64 && defined SOUND_CART && !defined R64_POOL /* the third game's USA disc: its pages are known by number */
#define PACK_AHEAD
void pack_ahead(uint32_t ticks);
void pack_let_go(int all);
extern uint32_t pack_found, pack_missed;
#endif
#ifdef R64_POOL /* a part of a page, without making all of it (n64/pool.c) */
typedef struct { uint32_t recipe; uint16_t table, n, only_head; struct { uint16_t k, at; } first[16]; } PackMap; /* first: for each 4 KB of the page, the entry it starts in, and where that one starts */
int pack_page_of(uint32_t lba);                 /* the page that starts at that sector: its number in the pack, or -1 */
void pack_page_map(uint32_t page, PackMap *map);
void pack_part(const PackMap *map, uint32_t from, uint32_t to, uint8_t *out);
void guest_slots(uint32_t at, uint32_t n), guest_emptied(uint32_t at, uint32_t size), guest_picture(void), guest_from_snapshot(void);
int guest_idle(void);
int guest_lands(uint32_t to, int page), guest_skips(uint32_t at);
uint32_t guest_changed(uint32_t a); /* by how much the word at a is not as the cartridge says, without bringing it */
void pack_landed(uint32_t p), pack_lists_go(void), pack_lists_ahead(uint32_t ticks); /* pack.c, for pool.c and main.c: the lists of the next pages */
void *guest_lend_idle(void); /* 0: every piece has been wanted lately */
void *guest_lend(void), guest_given_back(void *place), *guest_lend_room(uint32_t bytes), guest_room_back(void);
uint32_t guest_page_with(uint32_t at, uint32_t first, uint32_t second);
int guest_heap_at(uint32_t a);
extern uint32_t guest_away, guest_apart, guest_apart_most, guest_opened, guest_ticks, guest_stays, guest_tidied, guest_own;
#endif
int pack_open(FILE *file);                      /* sectors on the disc, 0 if the file is not a packed disc */
void pack_sector(uint32_t lba, uint8_t *out);
#ifdef TEXTURE_CART /* the pages of textures, left in blocks before them (textures) */
extern uint32_t pack_textures;                  /* where they start in the pack */
int pack_texture(uint32_t name, uint32_t sum);  /* the page with that name and checksum; -1: none */
void pack_texture_bytes(uint32_t at, uint8_t *out, uint32_t n);
#endif
#ifdef SOUND_CART /* the recordings, left as they are at the end of the pack (tools/pack.py, sounds) */
extern uint32_t pack_sounds;                    /* where they start in the pack */
int pack_find(uint64_t sum, uint32_t blocks, uint32_t *first); /* whether one has that sum and length, and its first block among them */
int pack_sound(uint32_t i, uint64_t *sum, uint32_t *first, uint32_t *blocks); /* the i-th of the index; 0: there are no more */
void pack_sound_bytes(uint32_t at, uint8_t *out, uint32_t n);
#endif

/* The CD library's calls done by hand (n_cd.c): data straight from the disc into the game's memory,
 * no drive. Off on the PC unless R64_CD=direct; on the N64 always, unless built with DRIVE=1. */
extern int cd_direct;
int cd_hook(uint32_t pc);                       /* generated by tools/recomp.py: that call of the library, done here (1), or not one (0) */
extern int pages_even; /* n_level_entered.c, for the same */
extern int (*cd_landing)(uint32_t to, uint32_t lba, uint32_t size); /* the trace's pool of pieces: takes a sector instead of the memory (trace_pool.c) */
void cd_landed(uint32_t addr, uint32_t bytes);  /* the disc's data has been written there: cd_loaded */
void cd_snap(void), cd_drive_snap(void);

/* The pad library and timer-2 callback done directly (n_hw.c): no serial-port byte exchange,
 * acknowledge delay, I_STAT/timer-2 polling, or timer-2 interrupt storm. Off on the PC unless
 * R64_HW=direct; on the N64 always, unless built with HW=1. */
extern int hw_direct;
int hw_hook(uint32_t pc);                       /* generated by tools/recomp.py */
void pad_lib_vblank(void);                      /* called from kernel_vblank() when hw_direct */
#ifndef R64_SMALL
void pad_lib_vblank_flush(void);                /* run a vblank deferred during native_call's check */
#endif
uint32_t hw_t2_direct_addr(void);               /* bios.c: counter address if timer-2 callback only increments a word */
void hw_t2_direct_ticked(void);
void hw_direct_report(void), hw_direct_snap(void);

/* CD-ROM drive (cdrom.c). */
extern int cd_sector_delay;
void cd_tick(int cycles);
int cd_next(void);          /* cycles until the drive has something to say, if nobody touches it */
uint32_t cd_read(int reg);
void cd_write(int reg, uint32_t v);
void cd_dma(uint32_t addr, uint32_t bytes);

/* Graphics chip. */
/* A platform with graphics hardware takes the drawing commands itself (fills, polygons, lines,
 * rectangles), as the game sent them, with the drawing offset and the corner of the drawing
 * area in video memory. Video memory is then no longer drawn to. */
extern void (*gpu_list_sent)(void); /* a whole drawing list has gone through gpu_draw and the hooks of scenery and objects */
extern void (*gpu_draw)(const uint32_t *words, int n, int off_x, int off_y, int clip_x, int clip_y);
extern int (*gpu_shadow)(const uint32_t *words, int n, int off_x, int off_y, int clip_x0, int clip_y0, int clip_x1, int clip_y1);
/* A short cut between our own drawing routines and the platform's graphics hardware (0 = none). An opaque
 * textured polygon with a colour per corner (commands 34 and 3C) can be handed over before it goes into
 * the list: gpu_prepare rewrites its words in place, as many as before, starting with GPU_PREPARED, in
 * whatever form suits the hardware; when the list is sent, gpu_prepared gets them back. */
enum { GPU_PREPARED = 0x0B }; /* a command number the original chip ignores */
/* Another of ours: the hero's shadow, drawn from below as some two hundred triangles of one colour, goes in the list as a few
 * packets of up to IN_PACKET of them, three corners each, after this word, whole; as commands, each was a packet.
 * gpu_silhouette takes a packet's triangles, as gpu_shadow would each; 0, or none: they are done one by one. */
enum { GPU_SILHOUETTE = 0x0C5178A3, IN_PACKET = 84, SILHOUETTE_COMMAND = 0x20204088 };
enum { GPU_SHADOW_LIST = 0x0C5178A4, GPU_LIGHT_LIST = 0x0C5178A5 }; /* or this word and another, for object_hooks.shadow_out: the platform has the triangles already */
extern int (*gpu_silhouette)(const uint32_t *corners, int triangles, int off_x, int off_y, int clip_x0, int clip_y0, int clip_x1, int clip_y1);
extern void (*gpu_prepare)(uint32_t *words, int corners);
extern void (*gpu_prepared)(const uint32_t *words, int corners, int off_x, int off_y);

/* The scenery without commands (docs/09, "The second processor does the geometry"). A platform that can
 * turn, project and draw polygons by itself gets them as they are in the level: each is prepared once and
 * kept, and a picture is a list of which ones, from far to near. runtime/world.c makes the list;
 * the drawing list's walker (hw.c) has each stretch of it drawn when its turn among the objects comes. */
typedef struct {
    int16_t x[4], y[4], z[4];  /* the corners, from the place of their piece of scenery; three: the last one twice */
    uint16_t quad, how;        /* how and what follows belong to the platform, which fills them in (make) */
    uint32_t tile, rgba[4], st[4];
} SceneRecord;
/* What an effect does to all the scenery of a picture (docs/09, "The effects too"): whoever draws the list works it out for
 * each corner. A corner says in the two low bits of its z, which are 0 in the level's data, what it takes part in (1: it moves
 * with the waves, or no lamp changes it; 2: it does not shine, or it has some light of its own). Third game only. */
enum { SCENE_WAVES = 1, SCENE_SHINE = 2, SCENE_LAMPS = 4 };
typedef struct {
    int16_t kind, phase, unused[6];
    int16_t far[8];            /* the colour that shining corners go towards: red, green, blue and the strongest of the three, times 128; twice */
    int16_t lamp[2][4];        /* x, y, z */
    int16_t wave[64][4];       /* for (x + z + phase) / 4, going round: how much x moves, and z, and how far towards that colour (32,768 would be all the way; below 0, away from it) */
} SceneEffect;
enum { SCENE_LIT_TWICE = 0x1000, SCENE_LIT_ALPHA = 0x80 }; /* in a record's how, from raw: its colours are to be doubled after the effect; the effect is for the fourth value only */
#ifdef R64_FOUR
enum { SCENE_MAX = 1408 };     /* as below; one that is longer goes as commands. With a backdrop only half are taken, and those have been seen with 610 */
#else
enum { SCENE_MAX = 2048 };     /* items in a list: the game's has 11 bits for the number, and has been seen with 949 */
#endif
typedef struct {
    uint32_t table;            /* the ordering table it belongs to, as a place in main memory */
    int first, end;            /* what is left to draw of the arrays below */
    uint32_t *items;           /* where the record is (a multiple of 64, 24 bits), plus the number of its piece of scenery (0 to 7), plus its slot: the low 3 bits times 8, the other 8 at the top. SCENE_MAX of them */
    uint16_t slots[SCENE_MAX]; /* its place in the table: 0 is the farthest */
    int16_t place[8][4];       /* of each piece of scenery: x, y, z */
    int32_t view[8];           /* the coprocessor's rotation (5 words), distance to the screen, and the screen's centre */
    uint32_t screen;           /* its far corner: y, x */
    const SceneEffect *effect; /* 0: none */
    int begun;
    int slot;                  /* drawn up to this place of the table, -1 at first */
    uint32_t ahead;            /* the command that was first in the farthest place when the last object was handed over: that one and those behind it are drawn after the objects there */
    int objects, faces;        /* handed over for this picture (below): how many, and their triangles */
#ifdef R64_FIRST_GAMES
    int centred;               /* the first game: the corners' places are from the middle of the picture, which the chip's drawing offset says (gpu_scene) */
#endif
    uint32_t turn, since;      /* counts pictures; how much object_hooks.memory had been given out when it began */
} Scene;
extern struct SceneHooks {     /* all zero: this platform takes commands */
    SceneRecord *records;      /* SCENE_RECORDS of them, and as the platform wants them in its lists, the first one's address */
    uint32_t records_at;
    /* words: the command as the original would have it, but for the places. Returns a number for still */
    uint32_t (*make)(SceneRecord *r, const uint32_t *words, int corners);
    /* the same record again, right after make (which answered what), with colours as an effect wants them: before anything that cannot be undone */
    void (*raw)(SceneRecord *r, uint32_t what, const uint32_t *words, int corners);
    int (*still)(uint32_t what); /* is what make prepared still good? It will be used in this picture */
    void (*draw)(Scene *s, int end, int slot, int off_x, int off_y);
    void (*dropped)(void); /* may be zero. A picture that was begun will not be shown: nobody has waited for what it had sent, and its room is given again now */
} scene_hooks;
#ifndef SCENE_ROOM /* to try less: EXTRA="-DSCENE_ROOM=2048 -DOBJECT_ROOM=0x40000" (docs/14) */
#define SCENE_ROOM 4096
#endif
#ifndef SCENE_MOST
#define SCENE_MOST 2304 /* with two pictures in memory, two pictures' worth is enough: 1536 (a list is not begun before the last but one is drawn) */
#endif
#ifndef OBJECT_ROOM
#define OBJECT_ROOM 0x80000
#endif
enum { SCENE_KEPT = SCENE_ROOM, SCENE_PASSING = SCENE_ROOM < 4096 ? SCENE_MOST : 2048 /* three pictures' worth: with fewer kept more are made for the occasion, seen 2,059 (1,056 with 4,096) */, SCENE_RECORDS = SCENE_KEPT + SCENE_PASSING };
Scene *scene_at(uint32_t addr); /* the list still to be drawn whose table has that place in it, or 0 */
int first_hand_over(uint32_t list, uint32_t n, uint32_t table, uint32_t bias, uint32_t moves, uint32_t uvs, uint32_t *last, uint32_t *lowest); /* the first game's scenery as a list (n_first_scenery.c); 0: no */
#ifdef R64_FIRST_GAMES
extern int (*first_object_draw_hook)(uint32_t pose, uint32_t table, uint32_t face, uint32_t model, uint32_t side, uint32_t bias, uint32_t uvs, uint32_t extremes);
void gpu_drawing_offset(int *x, int *y);
#endif
void scene_done(void);         /* the last one found is drawn */
void gpu_scene(Scene *s, int end, int slot); /* draws it up to there (not included), and its objects up to that place of the table */
Scene *scene_now(uint32_t table, uint32_t screen); /* the one being made for that table, or a new one; 0: this platform takes commands */

/* The objects, the same way (docs/09, "The objects too"). What does not change from one picture to the next is kept
 * in a piece of memory that the platform reads by itself: the triangles of each model, its textures, and the
 * corners of each pose. An object of a picture is then a few numbers and the places of those three. */
typedef struct { uint16_t corner[3], how; uint32_t rgba[3]; } ObjectFace; /* how: these, plus 32 times the number of its texture. corner: 4 times its number */
enum { FACE_ONE_SIDED = 1, FACE_TURNED = 2, FACE_NO_FOG = 4, FACE_BASE_2 = 8 };
typedef struct { uint32_t st[3], tile, far, tints; uint16_t tag, how; uint32_t what; } ObjectTexture; /* as SceneRecord's; far: the fog's colour; tints: ~0, or 0 if the fog changes only the fourth value of a colour; what: for still */
typedef struct {               /* one object of one picture. Its matrix and the rest are in the coprocessor */
    uint32_t faces, textures, pose[2]; /* places in the memory. A pose: for every eight corners, 8 x, 8 y and 8 z; a corner is the sum of both, times 16, plus origin */
    int n_faces, n_corners;
    int32_t origin[3], base[2], average; /* the place in the table: base less a third of the sum of the depths, as average says */
    int back;                  /* how many places farther base[1] is for a polished thing: it stays that many short of the table's end too (0: not one) */
    uint32_t side, fog, screen; /* side: the top bit turns all its triangles round; fog: how much, of 4,096; the screen's far corner */
    int cut, level;            /* cut: only what is over (y greater than) that level is drawn, before turning; then n_corners is OBJECT_CUT_CORNERS at most */
    int16_t up[3];             /* which way is up, for that: 0, 4096, 0 (y), or a row of the matrix the water has of its own */
    int fade;                  /* fog in its place, a different one for each corner, by its depth (DARK_FROM, below); average is then OBJECT_THIRD */
#ifdef LIGHT_LAYER
    uint32_t light;            /* 0, or what object_hooks.light answered: its triangles, in their colours, are for that list */
#endif
    uint32_t shadow;           /* 0, or what object_hooks.shadow answered: its triangles, all of one colour, are for that list and not for the table */
#ifdef R64_FIRST_GAMES
    int small;                 /* the second game's: a corner is the sum of both poses times 2; a triangle, by the depths' sum over 2 to the 4th; and it is not drawn if a corner is behind */
#endif
} ObjectCall;
/* What fades towards the camera: none of a corner's colour up to that depth, all of it that much farther on, and by shares between. A
 * triangle whose three corners have none is not drawn. rsp_object.S has these too, multiplied by the third that averages are made with. */
enum { DARK_FROM = 0xC00, FADES_IN = 0x800, OBJECT_THIRD = 0x555 };
enum { OBJECT_CORNERS = 448, OBJECT_CUT_CORNERS = 296 /* rsp_object.S */, OBJECT_PARTS = 8, OBJECT_FACES = 3072, OBJECT_DRAWN = 2400,
#if defined(PROFILE) && defined(R64_SNAPSHOTS) /* the profiler's 76 KB do not fit next to the snapshot reader otherwise (docs/06): objects remade a little more often */
    OBJECT_MEMORY = 0x40000, OBJECT_PASSING = 0, OBJECT_TURNS = 4 };
#else
#if defined R64_FIRST_GAMES && defined R64_SMALL /* their textures are still in memory: no room for more */
    OBJECT_MEMORY = 0x30000, OBJECT_PASSING = 0, OBJECT_TURNS = 4 };
#else
    OBJECT_MEMORY = OBJECT_ROOM, 
#ifdef R64_FOUR
    OBJECT_PASSING = 0xA000, OBJECT_TURNS = 2 /* two pictures in memory: a list is not begun before the last but one is drawn */
#else
    OBJECT_PASSING = OBJECT_ROOM / 4, OBJECT_TURNS = 4
#endif
    /* of it, the end: for what is written anew for every picture (object_passing) */ };
#endif
#endif /* at most: corners in a part of an object, parts, triangles of all the objects in a picture, and those of them that are drawn (the rest look away or are outside: measured, one in four at least) */
/* The land under the levels flown over, or the sea (n_surface.c, which explains it): a grid of 48 by 48 cells of which the platform
 * works out every corner. A line is the corners of one row; a row of cells is between two lines, the farthest first. */
enum { SURFACE_LINES = 26, SURFACE_COLUMNS = 56 /* 49, in eights */, LAND_DRAWN = 800, SEA_DRAWN = 1000 /* triangles at most, out of OBJECT_DRAWN: seen, 700 and 926 */ };
typedef struct {
    int sea, along_x, back;    /* the lines run along x; they go from the last row to the first */
    int32_t from_x, from_z, up; /* the grid's corner and its height, seen from the camera */
    uint32_t cell_x, cell_z;   /* that corner in the maps, which repeat for ever */
    uint32_t map, patterns, screen; /* in the game's memory: the land's map, 64 by 64, and patterns, or the sea's first waves, 32 by 32, and its texture */
    uint32_t waves, mix;       /* the sea's second waves; how much of them, of 4,096 */
    uint8_t row[SURFACE_LINES - 1][2]; /* the first cell of each row and the one after its last */
    uint8_t coast[SURFACE_LINES][SURFACE_COLUMNS] __attribute__((aligned(8))); /* the sea's: for each corner how high the waves are (five bits) and, above, what the cell before it in x and after it in z has: 0 nothing, 1 sea, 4 to 7 sea in half of it (sea_cell) */
} Surface;
extern struct ObjectHooks {    /* all zero: this platform takes commands */
    uint8_t *memory;           /* OBJECT_MEMORY bytes */
    void (*texture)(ObjectTexture *t, uint32_t code, const uint32_t *uv, uint32_t far, uint32_t *tint); /* code: the command's, plus 0x100 if its solid colours pass 128. fills it in; tint: whatever it is about the texture that its triangles' colours depend on */
    void (*paint)(uint32_t *rgba, const uint32_t *colors, uint32_t code, const uint32_t *uv, const ObjectTexture *t);
    uint32_t (*paint_one)(uint32_t colour, uint32_t code, uint32_t uv, const ObjectTexture *t); /* the same with one colour for the three corners; uv: the second word. Only the third game's */
    int (*draw)(Scene *s, const ObjectCall *o); /* 0: not one it can do */
    int (*surface)(Scene *s, const Surface *o); /* the same; may be zero */
    uint32_t (*shadow)(Scene *s); /* may be zero. A new list for a shadow of that picture, to put in ObjectCall; 0: not now */
    void (*shadow_out)(uint32_t list, int off_x, int off_y, int clip_x0, int clip_y0, int clip_x1, int clip_y1); /* draws it */
#ifdef LIGHT_LAYER
    uint32_t (*light)(Scene *s, int far, const int *box, int *fresh); /* a list for an object that only adds light, that far away and within those places of the screen (left, top, right, bottom). fresh: give 1 for a light that goes over everything, and 2 more for one to be cut in two by its depth (box goes on with the depth of its middle and how many places each half is from there). It answers how many lists the game's table does not say yet when to draw (GPU_LIGHT_LIST and the list): 2, the one answered, which has 1 << 16 too, for the nearer half, and the one before */
    void (*light_out)(uint32_t list, int off_x, int off_y); /* draws it */
#endif
} object_hooks;
uint32_t object_memory(uint32_t bytes); /* a place in that memory, for now: it goes round and round */
uint32_t object_passing(uint32_t turn, uint32_t bytes); /* the same, for what only that picture needs (its Scene's turn) */
extern uint32_t object_given;  /* how much of it has been given out, all in all */
uint32_t scene_since(void);    /* the same when the oldest picture not drawn yet began */
extern uint8_t cd_loaded[32];  /* for each 64 KB of main memory, how many times the CD drive has written there (it wraps) */

static inline void gpu_ready(uint32_t *words, int corners) { if (gpu_prepare && (words[0] >> 24 & 0xF7) == 0x34) gpu_prepare(words, corners); }
#define PHOTOGRAPH 0x80000000u /* in a triangle's word with the texture page, whose top bit says nothing: objects.c to n64/draw.c */
extern void (*gpu_written)(int x, int y, int w, int h); /* that rectangle of video memory is about to change: textures made from it are stale */
extern int gpu_nodraw;       /* drawing commands are read and dropped: faster, for tests that compare the two engines */
void gpu_gp0(uint32_t word); /* drawing commands and pixel data */
void gpu_packet(const uint32_t *words, int n); /* the same for many words that sit together */
void gpu_gp1(uint32_t word); /* display control */
extern int gpu_left; /* where the picture starts on the TV's line, 2,560 ticks for all its width; 0x260: in its place */
uint32_t gpu_read(void), gpu_status(void);
void gpu_report(void);
void gpu_dump(const char *path); /* raw video memory, for tools/vram2png.py */
enum { GPU_VRAM_W = 1024, GPU_VRAM_H = 512 };
#if defined R64_SMALL && defined R64_JPN && defined TEXTURE_CART
#define GPU_KEPT 240  /* the Japanese disc has its own letters in the 16 rows between the pictures and the textures */
#elif defined R64_SMALL
#define GPU_KEPT 256  /* N64: video memory is kept only from this row down, under the pictures (gpu.c). A macro: gpu.c tests it with #if */
#else
#define GPU_KEPT 0
#endif
const uint16_t *gpu_vram(void);                     /* 15-bit pixels, red in the low bits: the rows from GPU_KEPT down */
extern uint16_t gpu_kept[];                         /* the same, here for gpu_row */
extern const uint16_t gpu_black[];                  /* a row of nothing */
static inline const uint16_t *gpu_row(int y)        /* a row of video memory, any row (black above GPU_KEPT) */
{
    y &= GPU_VRAM_H - 1;
    return y >= GPU_KEPT ? gpu_kept + (y - GPU_KEPT) * GPU_VRAM_W : gpu_black;
}
/* Pixels x to x + n - 1 of a row, to be read as if the answer were the whole row, which it is where video memory is kept. With
 * TEXTURE_CART only those are there, brought from the cartridge (gpu_cart.c); until the next call with the same `colours` (0:
 * texels, 1: a palette). */
#ifndef TEXTURE_CART
static inline const uint16_t *gpu_part(int colours, int y, int x, int n) { (void)colours; (void)x; (void)n; return gpu_row(y); }
#else
const uint16_t *gpu_part(int colours, int y, int x, int n);
void gpu_raw(uint64_t *to, int x, int y, int across, int rows); /* y: 256 or more */
uint16_t tex_get(int x, int y);             /* one pixel, anywhere */
void tex_set(int x, int y, uint16_t c);     /* one from row 256 down */
int tex_page(int x, int y, int w, int h, const uint32_t *head);
void tex_snap(void);
extern uint32_t tex_ticks; /* on the N64, the processor ticks bringing them took */
extern unsigned tex_blocks, tex_pieces, tex_unknown, tex_own; /* for the reports */
uint32_t gpu_drop(uint32_t words);          /* how many of the words about to be sent need not be: the pixels of a page that is in the cartridge */
#endif
void gpu_display(int *x, int *y, int *w, int *h);   /* the part of video memory on screen */
extern unsigned long gpu_flips;                     /* times the program changed that part */

/* Controller port. */
uint32_t sio_read(uint32_t reg);
void sio_write(uint32_t reg, uint32_t v);
void sio_tick(int cycles);
int sio_next(void);          /* cycles until the port acts by itself */
uint32_t spu_read(uint32_t off);            /* sound chip registers, offset from 0x1F801C00 */
void spu_write(uint32_t off, uint32_t v);
void spu_dma(uint32_t addr, uint32_t bytes, int to_chip);
void spu_tick(int samples);
void spu_settle(void);          /* with a list, samples may be owed (spu_tick): made now, into the list and spu_out_n */
void spu_report(void);
extern int spu_slow;       /* always sample by sample, for the test that compares the two roads */
extern int spu_half;       /* make every second sample only: the platform plays at 22,050 Hz */
extern int spu_mute;       /* nothing is mixed; what the program can notice of the chip still happens */
void spu_init(void);
extern int16_t *spu_out;    /* sound produced since the platform last took it: left, right, left... */
extern int spu_out_max;     /* the room there is; a platform may put its own buffer in place of ours */
extern int spu_out_n;       /* how many values; the platform sets it back to 0 */

/* Mixing by somebody else. With a list in place (spu_list_start) the quick road keeps every voice up to
 * date as always, but where it would mix it writes down what there is to mix: one Stretch for each run of
 * samples out of the same block of a recording. spu_list.h does what a list says, in C, as the reference;
 * the N64 has its second processor do it (n64/rsp_sound.S, which knows this layout by heart). */
typedef struct {
    uint32_t pcm;              /* the block's 29 samples: bytes from the mixer's store, 64 for each voice */
    uint32_t at;               /* where in it the first sample is (20.12) */
    uint16_t stride;           /* and how far apart they are */
    uint8_t to, n;             /* they are added to sums to, to + 1... n of them */
    uint16_t level;            /* the envelope falls by `fall` (rises, if that is negative) every 1 << slow units of time... */
    uint8_t slow, down;        /* (down: only for the falls of the first two games that get slower and slower, slow & 0x80) */
    int16_t vol[4];            /* left, -1 if that is negative, right, the same */
    uint16_t gone, turn;       /* ...the first sample being at time gone, and the next ones turn apart */
    int16_t fall;
    uint16_t unused;
} __attribute__((aligned(8))) Stretch;
/* With n = 0: the sums so far are complete. Those from `to` (0 or 1) up to, not including, `at` are put out,
 * under the main volumes vol[0] and vol[1], to the place for number 0: `pcm` bytes into the output. */
/* The mixer keeps, for each voice, the block of its recording it is in, expanded, and the address of the
 * one after it. A stretch's `at` counts from the start of that block; at or past its end (28 << 12) the
 * mixer expands the next block, in spu_ram, and takes 28 << 12 off. With n = LIST_UNPACK the entry says
 * something about the voice whose place is `pcm`, by `at`: MIX_START, it starts at the block whose address
 * is in vol[0] and vol[1] (as one 32-bit word: spu_ram_at plus the place in spu_ram), with nothing before
 * it; MIX_JUMP, its next block is that one (a recording that loops back), and if vol[2] is not 0, after that many blocks
 * from there it comes back by itself, for as long as nothing else is said; MIX_ON, expand the next block
 * now (one the voice went through without a sample being asked of it). */
#ifdef R64_SMALL /* the N64 makes half the samples: at most 1,275 entries seen (build/level3.rec), most of them envelopes rising */
enum { LIST_STRETCHES = 1280, LIST_UNPACK = 255 };
#else
enum { LIST_STRETCHES = 1664, LIST_UNPACK = 255 };
#endif
enum { MIX_JUMP, MIX_START, MIX_ON };
typedef struct { Stretch stretch[LIST_STRETCHES]; } SoundList;
#ifndef SOUND_CART
extern uint8_t spu_ram[0x80000];        /* the sound chip's memory, where the mixer reads the recordings */
#else /* no such memory: they are read from the cartridge as they sound (spu_cart.c) */
enum { SPU_LINE = 512, SPU_LINES = 96, SPU_COPIES = 2048 };
extern uint8_t spu_room[(SPU_LINES + 1) * SPU_LINE + SPU_COPIES]; /* where the mixer reads those that are sounding */
extern uint32_t spu_list_no, spu_mixed_no; /* the number of the list being written; the platform's: of the last one it has done with */
extern uint32_t spu_needs;              /* the fetch (they are numbered from 1) that this list cannot be mixed before */
extern unsigned long spu_unheard, spu_crowded; /* both should stay 0 */
#ifdef N64
void spu_fetch(uint32_t place, uint32_t at); /* the platform's: SPU_LINE bytes of the recordings to that place of spu_room, in its own time, in order */
#endif
typedef struct { uint32_t place, first, last; uint8_t flags, mark; int16_t round; } CartRun; /* round is spu.c's: the blocks of the loop that the mixer goes round by itself, 0 if none, -1 if it does but must be told where to go at the next block. The rest: blocks that follow one another in spu_room: from which place, the first and the last (addresses of the chip), the flags of the last, and whether the first is a loop point */
void rec_init(void);
void rec_upload(uint32_t to, uint32_t guest, const uint8_t *buf, uint32_t blocks);
void rec_poke(uint32_t at, uint32_t v);
void rec_block(uint32_t block, uint8_t *out);
void rec_enter(uint32_t block, CartRun *r, int hear);
void rec_ahead(uint32_t block);
void rec_still(uint32_t place);
int rec_flags(uint32_t block);
void rec_snap(void);
void rec_report(void);
#endif
extern uint32_t spu_ram_at FAR_AREA;           /* where the mixer finds it: 0, or its physical address on the N64 */
extern uint32_t spu_dirty_lo FAR_AREA, spu_dirty_hi FAR_AREA; /* written since the platform last looked (lo >= hi: nothing); it sets them back */
void spu_list_start(SoundList *list); /* a new, empty list from now on; NULL: mix here again */
extern int spu_list_n;                  /* what is in it so far */
extern int spu_list_room;                      /* how much it can hold: LIST_STRETCHES unless the platform says less after spu_list_start */
#ifdef N64 /* there the lists share a ring (n64/sound.c): after spu_list_end entries this one goes on spu_list_back entries before */
extern int spu_list_end;
#ifdef R64_FOUR
enum { spu_list_back = 1024 }; /* the longest list of the 42 level files is 409 entries; what does not fit is counted in spu_list_lost */
#else
enum { spu_list_back = 2 * LIST_STRETCHES };
#endif
#endif
extern unsigned long spu_list_lost;     /* stretches there was no room for: not heard */
extern unsigned long spu_unborn;        /* voices let go before their first sample */
void pad_report(void);
void card_open(const char *path);                           /* the memory card file; 0 = a fresh card, never saved */
void card_write_sector(unsigned sector, const uint8_t *data);
extern void (*card_written)(unsigned sector, const uint8_t *data); /* called with every sector that changes */
extern const uint8_t *(*card_fetch)(unsigned sector);       /* set by a platform that keeps the card itself: both before card_open */
const uint8_t *card_sector_ptr(unsigned sector);
int cardfs_first(const char *path, char name[21], uint32_t *size); /* files on the card (cardfs.c) */
int cardfs_next(char name[21], uint32_t *size);
int cardfs_open(const char *path, uint32_t mode);
int cardfs_close(int fd);
int cardfs_seek(int fd, int32_t offset, int whence);
int cardfs_rw(int fd, uint32_t buf, uint32_t len, int write);
int cardfs_erase(const char *path);
extern uint16_t pad_buttons; /* bit clear = pressed */
extern int pad_kind;          /* set by the platform. 0: digital pad, the default; 1: with two motors and sticks */
extern uint8_t pad_sticks[4]; /* set by the platform. Right x, right y, left x, left y: 0 left or up, 128 centre, 255 */
extern uint8_t pad_motors[2]; /* for the platform, to look at every frame: small motor 0 or 1, big motor 0-255 */
extern int pad_log;           /* print what the program sends to the controller, when it changes */

/* BIOS replacement. bios_call and exception_enter return the address to continue at. */
void kernel_init(void);
void kernel_vblank(void);
void kernel_report(void), hw_report(void), cd_report(void);
void hw_profile_reset(void), hw_profile_report(void); /* register access counts over a stretch of the run */ /* print state, for the trace */
uint32_t bios_call(uint32_t table); /* table is 0xA0, 0xB0 or 0xC0; function number in t1 */
uint32_t exception_enter(uint32_t pc);
void sys_call(void);

/* 3D coprocessor. Translated code nearly always names the register and the command as
 * constants, so the choice of what to do is made by the compiler: a register access becomes
 * a load or a store (smaller than a call, too) and a command a call to its own function.
 * 0-31 are the data registers, 32-63 the control registers. Registers 1, 3, 5, 36, 44, 52,
 * 58, 59, 61 and 62 are 16 bits wide and kept as they were written: whoever uses them takes
 * the low half. Those the commands write (8-11 and 16-19) are kept as the program reads them. */
#define GTE_HALF(reg) ((reg) < 32 ? 0x2Au >> (reg) & 1 : 0x6C101010u >> ((reg) - 32) & 1)
#define GTE_ODD_READ(reg) ((reg) == 28 || (reg) == 29)
#define GTE_ODD_WRITE(reg) ((reg) == 15 || ((reg) >= 28 && (reg) <= 31) || (reg) == 63)
#define GTE_INLINE static inline __attribute__((always_inline))
extern uint32_t gte_reg[64] GP_AREA;
uint32_t gte_read_any(int reg);
void gte_write_any(int reg, uint32_t v);
void gte_command_any(uint32_t op);
void gte_project(uint32_t odd, int slot), gte_nclip(void), gte_average3(void), gte_average4(void);
void gte_fog(uint32_t odd), gte_fog3(uint32_t odd), gte_multiply(uint32_t op), gte_rare(uint32_t op);

GTE_INLINE uint32_t gte_plain_read(int reg)
{
    return GTE_HALF(reg) ? (uint32_t)(int16_t)gte_reg[reg] : gte_reg[reg == 15 ? 14 : reg];
}

GTE_INLINE void gte_plain_write(int reg, uint32_t v)
{
    if (reg >= 8 && reg <= 11) v = (uint32_t)(int16_t)v;
    else if (reg == 7 || (reg >= 16 && reg <= 19)) v &= 0xFFFF;
    gte_reg[reg] = v;
}

/* Two bits of a command change how results are kept: GTE_SHIFT, divide by 4096, and GTE_POSITIVE,
 * negative numbers become 0. The game always sets the first and never the second, so the fast
 * code assumes that, and is told how a command differs from it: `odd`, normally 0. */
#define GTE_SHIFT 0x80000u
#define GTE_POSITIVE 0x400u
GTE_INLINE void gte_choose(uint32_t op)
{
    uint32_t odd = (op ^ GTE_SHIFT) & (GTE_SHIFT | GTE_POSITIVE);
    switch (op & 63) {
    case 0x01: gte_project(odd, 2); break;  /* RTPS */
    case 0x30: gte_project(odd, 0); break;  /* RTPT */
    case 0x06: gte_nclip(); break;          /* NCLIP */
    case 0x10: gte_fog(odd); break;         /* DPCS */
    case 0x12: gte_multiply(op); break;     /* MVMVA */
    case 0x2A: gte_fog3(odd); break;        /* DPCT */
    case 0x2D: gte_average3(); break;       /* AVSZ3 */
    case 0x2E: gte_average4(); break;       /* AVSZ4 */
    default: gte_rare(op);
    }
}

GTE_INLINE uint32_t gte_read(int reg)
{
    return __builtin_constant_p(reg) && !GTE_ODD_READ(reg) ? gte_plain_read(reg) : gte_read_any(reg);
}
GTE_INLINE void gte_write(int reg, uint32_t v)
{
    if (__builtin_constant_p(reg) && !GTE_ODD_WRITE(reg)) gte_plain_write(reg, v);
    else gte_write_any(reg, v);
}
GTE_INLINE void gte_command(uint32_t op)
{
    if (__builtin_constant_p(op)) gte_choose(op);
    else gte_command_any(op);
}
void gte_report(void);
uint32_t gte_sides(uint32_t xy, uint32_t z, uint32_t w, uint32_t h);          /* off the screen? without the division */
int gte_light(int32_t x, int32_t y, int32_t z, int16_t *out);              /* NCCT for our own routines: the light on a normal (the first game's builds only) */
int gte_box_seen(uint32_t xy, uint32_t z);
void gte_point(uint32_t xy, uint32_t z, uint32_t *screen, uint32_t *far); /* RTPS for our own routines: place on the screen and depth, nothing else */
void gte_shape(const uint8_t *a, const uint8_t *b, uint32_t n, uint32_t oxy, uint32_t oz, uint32_t *out); /* the same for a whole pose */
/* RTPT for the specks that fly past (n_draw_streaks.c): lines around the camera, both ends moved by the same amount. */
typedef struct {
    uint32_t xy[2], z[2];           /* what is added to every speck's numbers for each of its two ends */
    uint32_t done;                  /* how many the original gives the coprocessor; what follows is for its registers */
    uint32_t tried[2], last_xy[2], last_z[2];
} Streaks;
int gte_streaks_can(void);
uint32_t gte_streaks(Streaks *s, const uint32_t *speck, uint32_t n, uint32_t *ends);
void gte_streaks_end(const Streaks *s);

/* Prints the message only the first time it is seen with this key. */
void log_once(uint32_t key, const char *fmt, ...);
uint32_t load_exe(const char *path);

/* The translated code (generated by tools/recomp.py) and what it shares with the interpreter. */
typedef uint32_t (*RecompFn)(uint32_t pc);  /* runs from a block start (0: the function's first); returns where to go on */
extern const uint32_t recomp_base, recomp_words, recomp_sum;
extern const uint8_t recomp_map[];          /* per instruction: 0 not translated, 255 inside a block, 254 (MIDDLE_LINE) the same but with a way in, else block length */
enum { RECOMP_MIDDLE = 254 };
extern const uint16_t recomp_index[];       /* per block start: which function, and RECOMP_START if it is the function's first */
enum { RECOMP_START = 0x8000, RECOMP_QUICK = 0x4000, RECOMP_RETURN = 0x2000 }; /* QUICK: under R64_FEW that block only charges its time; RETURN: a call comes back there */
extern const RecompFn recomp_fns[];
#ifdef R64_ALL_OURS /* the N64 when every function is by hand: a smaller table in place of those three (tools/recomp_ways.py) */
unsigned recomp_code(uint32_t pc);          /* what recomp_map says, for a place where ours can be entered; 0 anywhere else */
uint32_t way_run(uint32_t pc);              /* enters ours there */
#endif
/* The same for the machine code inside level files (tools/recomp_levels.py). It has no fixed
 * address, so each piece carries its own words and is recognised in memory by them. */
typedef uint32_t (*LevelFn)(uint32_t pc, uint32_t base);
#ifdef R64_EUR /* the only disc with a choice of language: tools/pack.py answers its scripts' question */
#define ASKS(n) , n
#else
#define ASKS(n)
#endif
struct level_unit { const uint32_t *words; uint32_t count; LevelFn fn; uint64_t sum; uint32_t sign_at, sign
#ifdef R64_EUR
    , asks
#endif
    ; }; /* words: not on the N64 (R64_SMALL); sum: checksum() in the tool; sign: its rarest word, and which one it is; asks: asks() there, 0 in most */
struct level_key { uint32_t word; uint16_t unit, off; }; /* every entry point, sorted by its instruction word */
#ifdef R64_CARTRIDGE_LEVELS /* the N64 with all of them in the cartridge: tools/levelcode.py, n64/levels.c, docs/06 "Code from level files" */
struct level_place { uint32_t place, size, at; }; /* where in level_room, how much, and where in the file */
extern const struct level_place level_places[];
extern uint8_t level_room[];
extern const uint32_t level_packed[];       /* the entry points in a word each: level_hash of its instruction, the piece (6 bits), the place in it (14) */
#define level_hash(w) ((w) * 0x9E3779B1u >> 20)
void level_bring(int n);                    /* reads piece n into its place */
#endif
#if defined N64 && defined R64_CARTRIDGE_LEVELS
void *lasting(uint32_t n); /* memory that is never given back: the holes that the alignment leaves (levels.c) */
#else
#define lasting(n) malloc(n)
#endif
/* Written by hand (runtime/level_natives.txt, l_*.c): the piece's number and the place in it, in order. stretch: of a
 * script; part: of the extra code file, as those of parts.h. Only on the PC; on the N64 they are inside the pieces. */
struct level_hand { uint32_t where; void (*stretch)(uint32_t at, uint32_t base); uint32_t (*part)(uint32_t pc); int start; };
extern const struct level_hand level_hands[];
extern const uint32_t level_nhands;
void level_written(uint32_t at, uint32_t bytes); /* memory written in bulk: moves mem_epoch on if there was level code there */
extern uint32_t mem_epoch;                /* moved on by DMA and kernel calls: level code may have changed (interp.c) */
extern int level_code_stays;             /* it is only looked at again when something was written over it, not every 64 frames (hw.c) */
extern const struct level_unit level_units[];
extern const struct level_key level_keys[];
extern const uint32_t level_nkeys;
extern unsigned long units_from, units_to;   /* R64_UNITS (interp.c) */
extern uint64_t units_in[1024], units_ran[1024];
extern int interp_depth;                    /* 1 in the main run, more inside calls made by the kernel */
extern int interp_compiled;                 /* 0 = interpret everything (the reference) */
extern int interp_until_tick;
extern uint32_t interp_load_val;             /* the value of a load on its way to a register (the CPU's load delay) */
extern int interp_force;
void interp_flush_load(void);
extern uint64_t interp_slow[3];             /* interpreted instructions: kernel area, executable, above it */
extern uint32_t interp_watch, interp_poke[4];
extern uint8_t *interp_cover;
extern uint32_t *interp_profile;            /* set to 2 x 0x80000 zeroed words to collect what the interpreter runs */
extern int interp_check_delay;              /* interpreter only: note instructions that depend on the load delay */
void interp_delay_report(void);
/* Instructions charged so far. Not a counter of its own: translated code would have to
 * update two numbers at every block. It is told from the countdown to the next clock tick. */
extern uint64_t interp_count_base;
#define interp_count (interp_count_base - (uint64_t)(int64_t)interp_left)
void interp_give_back(void);                /* before looking at the clock: the time given out in advance (interp_tick) */
void interp_tick(void);                     /* the countdown ran out: the clock advances 256 instructions */
int interp_touched(unsigned left);          /* translated level code, after a memory access that left an interrupt waiting */
void interp_wait_turns(uint64_t room);      /* at the head of that loop: takes the turns in which nothing can happen */
void interp_idle_turn(uint32_t pc, uint64_t room); /* at the head of the controller driver's waits: the same, for turns that repeat until the next tick */
int interp_is_idle(uint32_t pc);
extern uint64_t interp_idle_turns;
void interp_find_wait(void);                /* after loading the executable: looks for the library's wait-for-frame loop */
extern int interp_skip_wait;                /* 0 = run that loop turn by turn, as the console does (same result, slower) */
/* Our own versions of game routines (world.c), called by the translated code in their place. */
extern int native_on;                       /* 0 = the game's own code everywhere (the reference) */
#ifdef R64_SMALL /* the N64: no memory to spare for the checks */
#define native_check 0
#else
extern int native_check, native_check_levels;
#endif
                                           /* run both and compare what they leave */
int native_world(uint32_t start);           /* the scenery; 1 = done */
int native_objects(uint32_t start);         /* an object (objects.c); 1 = done */
extern uint32_t object_colours FAR_AREA;    /* how many colours of the model are still to be copied to the scratchpad, if it goes as commands; 0: they are there already */
int native_reflection(uint32_t start);      /* an object reflected in water (objects.c); 1 = done */
int native_cut(uint32_t start);             /* an object cut along the water (objects.c); 1 = done */
int native_mirror(uint32_t start);          /* an object drawn mirrored and then as it is (objects.c); 1 = done */
void native_report(void), native_objects_report(void);
int native_call(int (*fn)(void), uint32_t start, int link); /* link: the register holding where it returns to */ /* natives.c: a function rewritten by hand, in place of the original; 1 = done */
void natives_report(void);
extern uint32_t native_also;
/* One that calls the game's code half way (parts.h): from its start or from where a call came back, to its next call
 * or its end. 1 = done, going on at *next. Only on the PC: the N64 calls it as it is. */
int native_part(uint32_t (*fn)(uint32_t pc), uint32_t at, int start, uint32_t *next);
uint64_t state_hash(void);                  /* memory, processor and video memory in one number, the same on any host */
/* Snapshots (snapshot.c): the whole machine between two video frames, in a file any host reads. */
void snapshot_save(const char *path);
void snapshot_load(FILE *f);
/* Each part of the machine walks what it keeps with these; the same walk saves and loads. */
extern int snap_loading;
uint64_t snap_num(uint64_t v);
void snap_bytes(void *p, size_t n), snap_u16s(uint16_t *p, size_t n), snap_guest(uint8_t *mem, uint32_t n), snap_tag(const char *tag);
#define SNAP(x) ((x) = (__typeof__(x))snap_num((uint64_t)(x))) /* a number of any size */
/* in a test that takes one part of the machine alone, and never saves it */
#define SNAP_NOTHING int snap_loading; uint64_t snap_num(uint64_t v) { return v; } void snap_bytes(void *p, size_t n) { (void)p; (void)n; } \
    void snap_u16s(uint16_t *p, size_t n) { (void)p; (void)n; } void snap_tag(const char *t) { (void)t; }
#define SNAP_ALL(a) do { size_t i_; for (i_ = 0; i_ < sizeof (a) / sizeof (a)[0]; i_++) SNAP((a)[i_]); } while (0)
void interp_snap(void), kernel_snap(void), hw_snap(void), cd_snap(void), pad_snap(void), cardfs_snap(void), spu_snap(void), gpu_snap(void);
void scene_forget(void), objects_forget(void); /* what world.c and objects.c keep to go faster: gone */
uint32_t recomp_bad(uint32_t pc);           /* translated code entered where no block starts: stops the program */

#ifndef R64_ALL_OURS
static inline unsigned recomp_code(uint32_t pc)
{
    uint32_t i = (pc - recomp_base) >> 2;
    return (i < recomp_words && !(pc & 3)) ? recomp_map[i] : 0;
}
#endif

#if defined R64_FEW && !defined R64_ALL_OURS /* does this block start only charge its time? (Function.few_checks, tools/recomp.py) pc: a block start */
#define recomp_quick(pc) (recomp_index[((pc) - recomp_base) >> 2] & RECOMP_QUICK)
#else
#define recomp_quick(pc) 0
#endif

/* Translated code asks for the countdown to the next clock tick at every block, so on the N64 it keeps
 * it in a register of its own, s8, from the moment it is entered (enter_translated, n64/mem.S) to the
 * moment it returns. Everybody else finds it in interp_until_tick: what translated code calls and may
 * touch it is wrapped here to put it there and fetch it again. */
#ifdef N64
uint32_t enter_translated(uint32_t pc, uint32_t base, void *fn);
#define ENTER(fn, pc, base) enter_translated(pc, base, (void *)(fn))
#ifdef TRANSLATED
#define ENTER_HERE(fn, pc) (fn)(pc)
#define OUT(call) ({ interp_until_tick = countdown; __auto_type r_ = (call); countdown = interp_until_tick; r_; })
#define OUT_VOID(call) ({ interp_until_tick = countdown; call; countdown = interp_until_tick; })
#define block_enter(a) OUT(block_enter(a))
#define level_call(a) OUT(level_call(a))
#define block_slow(a) OUT(block_slow(a))
#define run_slow(k, pc) OUT(run_slow(k, pc))
#define interp_touched(left) OUT(interp_touched(left))
#define bios_call(t) OUT(bios_call(t))
#define native_world(a) OUT(native_world(a))
#define native_objects(a) OUT(native_objects(a))
#define native_reflection(a) OUT(native_reflection(a))
#define native_cut(a) OUT(native_cut(a))
#define native_mirror(a) OUT(native_mirror(a))
#define interp_tick() OUT_VOID(interp_tick())
#define interp_wait_turns(room) OUT_VOID(interp_wait_turns(room))
#define interp_idle_turn(pc, room) OUT_VOID(interp_idle_turn(pc, room))
#define load_waits(reg, v) ({ uint32_t w_ = (v); OUT_VOID(load_waits(reg, w_)); })
#define sys_call() OUT_VOID(sys_call())
#define cop0_write(r, v) OUT_VOID(cop0_write(r, v))
#define cop0_restore() OUT_VOID(cop0_restore())
#endif
#else
#define ENTER(fn, pc, base) (fn)(pc, base)
#define ENTER_HERE(fn, pc) (fn)(pc)
#endif
#ifndef ENTER_HERE
#define ENTER_HERE(fn, pc) ENTER(fn, pc, 0)
#endif

/* Runs the translated code at pc, where recomp_code says there is a way in. */
static inline uint32_t recomp_run(uint32_t pc)
{
#ifdef R64_ALL_OURS
    return ENTER_HERE(way_run, pc);
#else
    unsigned i = recomp_index[(pc - recomp_base) >> 2];
    return ENTER_HERE(recomp_fns[i & (RECOMP_RETURN - 1)], i & RECOMP_START ? 0 : pc);
#endif
}

#endif
