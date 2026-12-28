/* MIPS I interpreter and guest memory.
 *
 * Runs whatever is not recompiled: code that jumps through registers in ways
 * that cannot be resolved ahead of time, and code loaded from level files.
 * It is also the reference the recompiled code is checked against.
 *
 * ponytail: no overflow traps; compiled code does not depend on them.
 * ponytail: memory access assumes a little-endian host. The N64 is big-endian:
 * swap here (or store RAM byte-swapped) when that port starts. */
#include <stdio.h>
#include <string.h>
#include "r64.h"

Cpu cpu;
uint8_t scratch[0x400] __attribute__((aligned(8)));
#ifndef R64_PIECES /* else n64/guest.c says where it is */
uint8_t ram[RAM_SIZE] __attribute__((aligned(4096)));
#endif
uint32_t interp_pc;

uint8_t *mem_ptr(uint32_t addr)
{
    uint32_t p = addr & 0x1FFFFFFF;
    if (p < 0x800000) /* 2 MB mirrored four times */
        return ram + (p & (RAM_SIZE - 1));
    if (p >= 0x1F800000 && p < 0x1F800400)
        return scratch + (p & 0x3FF);
    return 0;
}

uint8_t *mem_byte(uint32_t addr)
{
    uint8_t *p = mem_ptr(addr & ~3u);
    return p ? p + ((addr & 3) ^ BX) : 0;
}

void mem_get(void *dst, uint32_t addr, uint32_t n)
{
    uint8_t *d = dst, *p;
    while (n--) { p = mem_byte(addr++); *d++ = p ? *p : 0; }
}

void mem_put(uint32_t addr, const void *src, uint32_t n)
{
    const uint8_t *s = src;
    uint8_t *p;
#ifdef N64
    if (!(addr & 3) && MEM_FAST(addr) && MEM_WRITABLE && (addr & (RAM_SIZE - 1)) + n <= RAM_SIZE) { /* all of it in main memory: one question is enough */
        p = MEM_AT(addr);
        about_to_fill(p, n & ~3u);
        if (!(((uintptr_t)p | (uintptr_t)s) & 7)) { /* two words at a time */
            typedef uint64_t __attribute__((may_alias)) Eight;
            for (; n >= 8; addr += 8, p += 8, s += 8, n -= 8) {
                uint64_t v = *(const Eight *)s;
                v = (v & 0x00FF00FF00FF00FF) << 8 | (v >> 8 & 0x00FF00FF00FF00FF);
                *(Eight *)p = (v & 0x0000FFFF0000FFFF) << 16 | (v >> 16 & 0x0000FFFF0000FFFF);
            }
        }
        for (addr += n & ~3u; n >= 4; p += 4, s += 4, n -= 4) ram_w32(p, le_r32(s));
    }
#endif
    if (!(addr & 3)) /* whole words while they last: this is how the disc's data comes in */
        for (; n >= 4 && (p = mem_ptr(addr)) != 0; addr += 4, s += 4, n -= 4) ram_w32(p, le_r32(s));
    for (; n; n--, addr++) if ((p = mem_byte(addr)) != 0) *p = *s++; else s++;
}

/* A number that is not at a multiple of its size, where the layout keeps bytes out of order. */
static uint32_t bytes_r(uint32_t a, int n)
{
    uint32_t v = 0;
    int i;
    for (i = 0; i < n; i++) { uint8_t *p = mem_byte(a + (uint32_t)i); if (p) v |= (uint32_t)*p << (8 * i); }
    return v;
}
static void bytes_w(uint32_t a, uint32_t v, int n)
{
    int i;
    for (i = 0; i < n; i++) { uint8_t *p = mem_byte(a + (uint32_t)i); if (p) *p = (uint8_t)(v >> (8 * i)); }
}

/* Of what is not main memory, nearly all is the scratchpad: the hand-written drawing code keeps
 * its tables and its variables there. So that is asked first, in one test. */
#define SCRATCH_OK(a, n) (((a) & (0x1FFFFC00u | ((n) - 1u))) == 0x1F800000u) /* scratchpad, and a multiple of n */
#define SCRATCH_AT(a) (scratch + ((a) & 0x3FF))

uint32_t mem_r8_slow(uint32_t a) { if (SCRATCH_OK(a, 1)) return *SCRATCH_AT(a ^ BX); uint8_t *p = mem_byte(a); return p ? *p : hw_read(a, 1); }
uint32_t mem_r16_slow(uint32_t a) { if (SCRATCH_OK(a, 2)) return ram_r16(SCRATCH_AT(a ^ HX)); uint8_t *p = mem_ptr(a & ~3u); return !p ? hw_read(a, 2) : MEM_FLIP && (a & 1) ? bytes_r(a, 2) : ram_r16(p + ((a & 3) ^ HX)); }
uint32_t mem_r32_slow(uint32_t a) { if (SCRATCH_OK(a, 4)) return ram_r32(SCRATCH_AT(a)); uint8_t *p = mem_ptr(a & ~3u); return !p ? hw_read(a, 4) : MEM_FLIP && (a & 3) ? bytes_r(a, 4) : ram_r32(p + (a & 3)); }

void mem_w8_slow(uint32_t a, uint32_t v) { if (SCRATCH_OK(a, 1)) { if (!CACHE_ISOLATED) *SCRATCH_AT(a ^ BX) = (uint8_t)v; return; } uint8_t *p = mem_byte(a); if (!p) hw_write(a, v, 1); else if (!CACHE_ISOLATED) { MEM_NOTE(a); *p = (uint8_t)v; } }
void mem_w16_slow(uint32_t a, uint32_t v)
{
    if (SCRATCH_OK(a, 2)) { if (!CACHE_ISOLATED) ram_w16(SCRATCH_AT(a ^ HX), v); return; }
    uint8_t *p = mem_ptr(a & ~3u);
    if (!p) { hw_write(a, v, 2); return; }
    if (CACHE_ISOLATED) return;
    MEM_NOTE(a); MEM_NOTE(a + 1);
    if (MEM_FLIP && (a & 1)) bytes_w(a, v, 2);
    else ram_w16(p + ((a & 3) ^ HX), v);
}
void mem_w32_slow(uint32_t a, uint32_t v)
{
    if (SCRATCH_OK(a, 4)) { if (!CACHE_ISOLATED) ram_w32(SCRATCH_AT(a), v); return; }
    uint8_t *p = mem_ptr(a & ~3u);
    if (!p) { hw_write(a, v, 4); return; }
    if (CACHE_ISOLATED) return;
    MEM_NOTE(a); MEM_NOTE(a + 3);
    if (MEM_FLIP && (a & 3)) bytes_w(a, v, 4);
    else ram_w32(p + (a & 3), v);
}

/* Load delay check. On the real CPU the instruction right after a load still sees the
 * register's old value; neither engine imitates that. With interp_check_delay set, the
 * interpreter notes every executed instruction that reads a register loaded by the one
 * before it: each would behave differently on the console. */
int interp_check_delay;
static uint32_t delay_hits[64], delay_counts[64], overflow_first FAR_AREA;
static unsigned long overflow_count FAR_AREA;

static int reads_reg(uint32_t w, unsigned reg)
{
    unsigned op = w >> 26, rs = (w >> 21) & 31, rt = (w >> 16) & 31, fn = w & 63;
    if (op == 0) {
        if (fn == 0 || fn == 2 || fn == 3) return rt == reg;
        if (fn == 8 || fn == 9 || fn == 0x11 || fn == 0x13) return rs == reg;
        if (fn == 0x10 || fn == 0x12 || fn == 0xC || fn == 0xD) return 0;
        return rs == reg || rt == reg;
    }
    if (op == 1 || op == 6 || op == 7 || (op >= 8 && op <= 0xE) || op == 0x32 || op == 0x3A) return rs == reg;
    if (op == 4 || op == 5 || (op >= 0x28 && op <= 0x2E)) return rs == reg || rt == reg;
    if (op == 0x10 || op == 0x12) return (rs == 4 || rs == 6) && rt == reg;
    if (op >= 0x20 && op <= 0x26) return rs == reg || ((op == 0x22 || op == 0x26) && rt == reg);
    return 0;
}

void interp_delay_report(void)
{
    int i;
    for (i = 0; i < 64 && delay_hits[i]; i++)
        printf("load delay: %08X reads a register loaded by the instruction before it (%u times)\n", delay_hits[i], delay_counts[i]);
    if (!delay_hits[0]) printf("load delay: no executed instruction read a register loaded by the one before it\n");
    if (overflow_count) printf("overflow: %lu additions or subtractions would have trapped on the console, the first at %08X\n", overflow_count, overflow_first);
    else printf("overflow: no addition or subtraction overflowed\n");
}

/* Instructions the interpreter had to run itself, by where they are: below the executable
 * (our stand-in for kernel code), inside it (what the translator left out), above it (code
 * loaded from level files). */
uint64_t interp_slow[3];
uint32_t interp_poke[4]; /* testing aid, interpreter only: at this address, set this register to this value, after skipping this many visits */
uint32_t interp_watch = 0xFFFFFFFF; /* interpreter only: report 32-bit stores to this address */
uint8_t *interp_cover; /* optional, interpreter only: one byte per word of memory, set when it is executed */
uint32_t *interp_profile; /* optional: per word of memory, times interpreted, then the instruction seen there */

/* Load delay. A value read from memory (or from a coprocessor) reaches its register one
 * instruction late: the instruction right after the load still sees the old value. The load
 * therefore goes to this waiting place first. If the next instruction writes the same
 * register itself, its result wins. */
union interp_event interp_event;
uint32_t interp_load_val;
int interp_force;                          /* translated code asks for one block to be interpreted */

void interp_flush_load(void) /* for the kernel replacement, which reads registers directly */
{
    if (interp_load_reg) { cpu.r[interp_load_reg] = interp_load_val; interp_load_reg = 0; }
}

int interp_depth, interp_compiled = 1, interp_until_tick, interp_held;
uint64_t interp_count_base;

void interp_attend(void)
{
    int held = (interp_stop && interp_depth == 1) || interp_load_reg || (hw_irq && (cpu.cop0[12] & 0x401) == 0x401) ? 0x40000000 : 0;
    interp_until_tick += interp_held - held;
    interp_held = held;
}

/* Between frames: no call of the interpreter is under way. The countdown is kept as it truly is (interp_left). */
void interp_snap(void)
{
    interp_give_back();
    int left = interp_left;
    snap_tag("INTP");
    SNAP(left);
    SNAP(interp_event.b.stop); SNAP(interp_event.b.load_reg); SNAP(interp_event.b.irq);
    SNAP(interp_load_val); SNAP(interp_force); SNAP(interp_pc); SNAP(interp_count_base);
    if (!snap_loading && interp_depth) fatal("a snapshot can only be made between frames");
    if (snap_loading) { interp_until_tick = left; interp_held = 0; interp_attend(); }
}

void load_waits(int reg, uint32_t v)
{
    interp_load_reg = (uint8_t)reg;
    interp_load_val = v;
    interp_attend();
}

/* Translated code is about to go on at addr with a loaded value still on its way. It lands now,
 * unless the instruction there has to see the old one: then 1, and the
 * interpreter takes it, which does that exactly. The two halves of an unaligned load merge with
 * the value on its way instead of reading the register. */
static int load_in_the_way(uint32_t addr)
{
    uint32_t w = mem_r32(addr), op = w >> 26;
    if (op == 0x22 || op == 0x26 ? ((w >> 21) & 31) == interp_load_reg : reads_reg(w, interp_load_reg)) { interp_force = 1; return 1; }
    cpu.r[interp_load_reg] = interp_load_val;
    interp_load_reg = 0;
    return 0;
}

/* The clock is told of the time in steps of 256 instructions, and most steps find nothing to do. The hardware knows how
 * many of the coming ones will not (hw_idle), so those are given out at once: the countdown gets their instructions
 * and the clock their time. Whoever looks at the clock or changes what it is waiting for (hw_read, hw_write, a
 * snapshot) first has the steps not yet reached taken back (interp_give_back), and sees what it always saw. */
static int given;
void interp_tick(void)
{
    interp_until_tick += 256;
    interp_count_base += 256;
    given = 0;
    hw_tick(256);
    if ((given = hw_idle() >> 8) > 0) {
        interp_until_tick += 256 * given;
        interp_count_base += (uint64_t)(256 * given);
        hw_pass(256 * given);
    }
}
void interp_give_back(void)
{
    int n = (interp_left - 1) >> 8; /* a step comes when the countdown gets to 0 */
    if (n > given) n = given;
    if (n <= 0) return;
    given = 0;
    interp_until_tick -= 256 * n;
    interp_count_base -= (uint64_t)(256 * n);
    hw_pass(-256 * n);
}

/* A memory access inside a run of level code has left an interrupt waiting. If it is let
 * through, the run gives back the time of the instructions it has not executed and ends. */
int interp_touched(unsigned left)
{
    if ((cpu.cop0[12] & 0x401) != 0x401) return 0;
    interp_until_tick += (int)left;
    return 1;
}

uint32_t recomp_bad(uint32_t pc)
{
    fatal("translated code entered at %08X, where no block starts", pc);
    return 0;
}

/* The start of a run of translated level-file code when something may need doing. Such code
 * has no blocks in the interpreter's eyes: it is charged, and can be stopped, at every
 * instruction. A run may only be taken in one go if nothing would have stopped it inside;
 * if a clock tick falls in it or an interrupt is due, the interpreter takes one instruction
 * (interp_force) and goes on by itself until the next place a run starts. Returns 1 to leave
 * the translated code, 0 to begin the run again (it charges its time itself). */
int run_slow(unsigned k, uint32_t pc)
{
    if (interp_stop && interp_depth == 1) return 1;
    if (interp_load_reg && load_in_the_way(pc)) return 1;
    if (interp_left <= (int)k || (hw_irq && (cpu.cop0[12] & 0x401) == 0x401)) { interp_force = 1; return 1; }
    interp_attend(); /* and the run, begun again, charges its time */
    return 0;
}

/* The start of a translated block when something may need doing: the host wants control,
 * a loaded value has to land, the clock is due, or an interrupt waits. This is the full
 * rule; the translated code only decides, in one test, whether to come here. The length of the
 * block and what it reads first are looked up, so as not to write them down at every block. Returns 1 to
 * leave the translated code at interp_leave, or 0 to go on with the block. */
uint32_t interp_leave;

int block_enter(uint32_t addr)
{
    unsigned n = recomp_code(addr);
    if (n == 0 || n == 255) recomp_bad(addr);
    interp_leave = addr;
    if (n == RECOMP_MIDDLE) return interp_load_reg && load_in_the_way(addr); /* inside a block: nothing to charge or to stop for */
    if (recomp_quick(addr)) { /* no questions here, as when the code falls into it */
        if (interp_load_reg && load_in_the_way(addr)) return 1;
        interp_until_tick -= (int)n;
        return 0;
    }
    if (interp_stop && interp_depth == 1) return 1;
    if (interp_load_reg && load_in_the_way(addr)) return 1;
    interp_until_tick -= (int)n;
    if (interp_left <= 0) interp_tick();
    if (hw_irq && (cpu.cop0[12] & 0x401) == 0x401) { interp_leave = exception_enter(addr); return 1; }
    if (interp_held) interp_attend();
    return 0;
}

/* The block has been charged already, which is how the translated code found out. */
int block_slow(uint32_t addr)
{
    interp_until_tick += (int)recomp_code(addr);
    return block_enter(addr);
}

/* Is the instruction at pc part of a translated piece of level code? Level pages are loaded
 * wherever there is room, so the answer comes from the contents of memory: the instruction
 * word at pc is looked up among all entry points, and a candidate counts only if the whole
 * piece is in memory around it, word for word. The last answer for each address is kept,
 * and checked again every time, because pages come and go.
 * The check is two 32-bit sums of the words in memory (their sum, and the sum of the running sums,
 * which sees order) against the piece's own (checksum() in tools/recomp_levels.py): the N64 has
 * no room for the pieces' words. The answer for a piece at a place, yes or no, is kept until
 * mem_epoch moves, not summed again for each of its entry points or each instruction whose word
 * matches one of them: that made the summing cost more than the code it let run translated. */
uint32_t mem_epoch; /* moved on by whatever writes memory in bulk over a piece that is in use (level_written), and every 64th video frame */
/* The pieces found in memory since mem_epoch last moved. Most bulk writes (the ordering table emptied, sound, a
 * copy of a few bytes) go nowhere near them, and summing them all again after each was 3.5% of level 1. */
static struct { uint32_t from, bytes; } level_used[16];
static uint32_t level_n;
void level_written(uint32_t at, uint32_t bytes)
{
    uint32_t k;
    at &= RAM_SIZE - 1;
    if (level_n <= 16 && at + bytes <= RAM_SIZE) {
        for (k = 0; k < level_n; k++) if (at < level_used[k].from + level_used[k].bytes && level_used[k].from < at + bytes) break;
        if (k == level_n) return;
    }
    mem_epoch++;
}
static int level_here(uint32_t base, const struct level_unit *u)
{
    static struct { const struct level_unit *u; uint32_t base, epoch, yes; } seen[256];
    __typeof__(&seen[0]) s = &seen[((u - level_units) * 37 + (base >> 2)) & 255];
    const uint8_t *p = mem_ptr(base);
    uint32_t a = 0, b = 0;
    if (ram_r32(p + 4 * u->sign_at) != u->sign) return 0; /* most candidates go here, unsummed */
    if (s->u == u && s->base == base && s->epoch == mem_epoch) return s->yes;
    for (uint32_t i = 0; i < u->count; i++) { a += ram_r32(p + 4 * i); b += a; } /* no multiplying: it is done often */
    s->u = u; s->base = base; s->epoch = mem_epoch;
    s->yes = ((uint64_t)b << 32 | a) == u->sum;
#ifdef R64_EUR
    /* a pack with one language has the answer where the scripts ask for it, the same everywhere: so much more, so many times */
    for (uint32_t l = 0, more = 0x11800E1Fu - 0x1FBE0897u; u->asks && !s->yes && l < 5; l++, more += 0x1000u)
        s->yes = a - (u->asks >> 24) * more == (uint32_t)u->sum && b - (u->asks & 0xFFFFFFu) * more == (uint32_t)(u->sum >> 32);
#endif
    if (s->yes) {
        static uint32_t since;
        if (since != mem_epoch) since = mem_epoch, level_n = 0;
        if (level_n < 16) level_used[level_n].from = base & (RAM_SIZE - 1), level_used[level_n].bytes = u->count * 4;
        if (level_n <= 16) level_n++; /* 17: more than it can hold, any write counts */
    }
    return s->yes;
}
/* R64_UNITS=<from>,<to> in the trace: how often each piece of level code is entered between those
 * video frames, and the instructions run inside (with whatever it calls), to choose the pieces the N64 keeps */
unsigned long units_from, units_to;
uint64_t units_in[1024], units_ran[1024];
#ifdef R64_CARTRIDGE_LEVELS
/* Is this piece in memory? If not it is brought, unless one that shares its place has been in use in the last few frames:
 * two that take turns would be read from the cartridge again and again (the biggest takes as long as a picture and a half),
 * so the one that is there stays and the interpreter runs the other. One that had to go a moment ago waits longer. */
static struct { uint32_t used, wait, gone; uint8_t in, running; } level_now[64]; /* the last frame it ran in; until which one there is no asking again; when it had to go; is it in memory; C functions of it under way (level_enter is the only one that calls them) */
static int level_ready(const struct level_unit *u)
{
    const uint32_t now = (uint32_t)hw_frames;
    const int n = (int)(u - level_units), many = sizeof level_now / sizeof level_now[0];
    const struct level_place *p = &level_places[n], *q;
    uint32_t quiet;
    int k;
    if (level_now[n].in) { level_now[n].used = now; return 1; }
    if ((int32_t)(now - level_now[n].wait) < 0) return 0;
    quiet = level_now[n].gone && now - level_now[n].gone < 60 ? 30 : 4;
#define SHARES(k) (level_now[k].in && (q = &level_places[k])->place < p->place + p->size && p->place < q->place + q->size)
    for (k = 0; k < many; k++) if (SHARES(k) && (level_now[k].running || now - level_now[k].used < quiet)) { level_now[n].wait = level_now[k].running ? now + 1 : level_now[k].used + quiet; return 0; }
    for (k = 0; k < many; k++) if (SHARES(k)) { level_now[k].in = 0; level_now[k].gone = now; }
#undef SHARES
    level_bring(n);
    level_now[n].in = 1; level_now[n].used = now;
    return 1;
}
#define LEVEL_RUNS(u, d) (level_now[(u) - level_units].running += (d))
#else
#define LEVEL_RUNS(u, d) ((void)0)
#define level_ready(u) 1
#endif
static const struct level_unit *level_find(uint32_t pc, uint32_t *base)
{
    /* 40 KB (memory, docs/06): 4,096 places were no faster. A quarter where only the ways in to ours are looked up, not each
     * run of a translated piece (docs/11, "Batch 28"). */
#ifdef R64_CARTRIDGE_LEVELS
    enum { KNOWN_PLACES = 512 };
#else
    enum { KNOWN_PLACES = 2048 };
#endif
    static struct { uint32_t pc, base, word, epoch; const struct level_unit *u; } cache[KNOWN_PLACES], *c;
    uint32_t w = mem_r32(pc), lo = 0, hi = level_nkeys, room = 0x80200000u - pc;

    c = &cache[(pc >> 2) & (KNOWN_PLACES - 1)];
    if (c->pc == pc) {
        if (!c->u) { if (c->word == w) return 0; } /* not ours last time, and it has not changed */
        /* Ours last time: the whole piece is compared again only when something may have written it since,
         * a DMA, a kernel call or a new video frame (mem_epoch). Every time, it was most of the console's time at the
         * level hub, where the 14 KB extra code file is entered thousands of times a frame (19 s for 60
         * frames). Code arrives by DMA; the game would not write it by hand and run it in the same frame. */
        else if (c->word == w && c->epoch == mem_epoch) { *base = c->base; return c->u; }
        else if (level_here(c->base, c->u)) { c->word = w; c->epoch = mem_epoch; *base = c->base; return c->u; }
    }
    c->pc = pc; c->word = w; c->u = 0; c->epoch = mem_epoch;
#ifdef R64_CARTRIDGE_LEVELS
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (level_packed[mid] >> 20 < level_hash(w)) lo = mid + 1; else hi = mid;
    }
    for (; lo < level_nkeys && level_packed[lo] >> 20 == level_hash(w); lo++) {
        const struct level_unit *u = &level_units[level_packed[lo] >> 14 & 63];
        uint32_t off = (level_packed[lo] & 0x3FFF) * 4;
#else
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (level_keys[mid].word < w) lo = mid + 1; else hi = mid;
    }
    for (; lo < level_nkeys && level_keys[lo].word == w; lo++) {
        const struct level_unit *u = &level_units[level_keys[lo].unit];
        uint32_t off = (uint32_t)level_keys[lo].off * 4;
#endif
        if (pc - off < 0x80000000u + (recomp_base & 0xFFFFFF) || (u->count * 4 - off) > room) continue;
        if (level_here(pc - off, u)) { c->base = *base = pc - off; return c->u = u; }
    }
    return 0;
}

#ifndef R64_SMALL
/* Is this place written by hand (runtime/level_natives.txt)? Then ours does it, or is compared. A stretch of a script is
 * told where it is by its place in the piece and where the piece is, and goes back through ra. One answer more than
 * the original's: 0, it has to do it itself. On the N64 ours are inside the pieces (STRETCH, tools/recomp_levels.py). */
extern uint32_t native_as, native_place;
static struct { const struct level_hand *h; uint32_t at, base; } hand;
static uint8_t in_parts[1024]; /* pieces with functions that call the game (parts.h). Checked, the original is interpreted there: the
                                * translation goes on by itself after a call, and ours was never asked where the call comes back */
int native_check_levels; /* R64_NATIVE=levels: ours everywhere, and compared only here */
static int hand_stretch(void) { hand.h->stretch(hand.at, hand.base); return 1; }
static int level_hand(const struct level_unit *u, uint32_t *pc, uint32_t base)
{
    uint32_t where = (uint32_t)(u - level_units) << 16 | (*pc - base), lo = 0, hi = level_nhands;
    if (interp_stop || interp_load_reg) return 0;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (level_hands[mid].where < where) lo = mid + 1; else hi = mid;
    }
    if (lo == level_nhands || level_hands[lo].where != where) return 0;
    native_place = 1u << 31 | where;
    const int all = native_check;
    int done;
    native_check |= native_check_levels;
    if (level_hands[lo].part) { in_parts[u - level_units] = 1; done = native_part(level_hands[lo].part, *pc, level_hands[lo].start, pc); native_check = all; return done; }
    hand.h = &level_hands[lo]; hand.at = *pc - base; hand.base = base;
    native_as = where;
    done = native_call(hand_stretch, *pc, 31);
    native_check = all;
    if (!done) { native_place = 0; return 0; }
    *pc = cpu.r[31];
    return 1;
}
#endif

/* If there is translated level code at pc, runs it and leaves in pc where to go on. */
static inline __attribute__((always_inline)) int level_enter(uint32_t *pc)
{
    uint32_t base; /* above the executable: perhaps code from a level file */
    const struct level_unit *u;
    if (*pc - recomp_base - recomp_words * 4 >= 0x80200000u - recomp_base - recomp_words * 4 || (*pc & 3)) return 0;
    if (!(u = level_find(*pc, &base)) || !level_ready(u)) return 0;
#ifndef R64_SMALL
    uint64_t before = interp_count;
    int counted = hw_frames >= units_from && hw_frames < units_to;
    if (native_on && level_hand(u, pc, base)) return 1;
    if ((native_check || native_check_levels) && in_parts[u - level_units]) return 0;
    LEVEL_RUNS(u, 1);
    *pc = ENTER(u->fn, *pc, base);
    LEVEL_RUNS(u, -1);
    if (counted) { units_in[u - level_units]++; units_ran[u - level_units] += interp_count - before; }
#else
    LEVEL_RUNS(u, 1);
    *pc = ENTER(u->fn, *pc, base);
    LEVEL_RUNS(u, -1);
#endif
    return 1;
}

/* Translated code calls something that is not in the executable. Level code is entered here, on top of the caller, so that
 * its return finds it there; handed back to interp_run, as anything else is, it undid every C call under way, and
 * each return after that went through interp_run too. Scripts do this thousands of times a second (docs/06). */
uint32_t level_call(uint32_t pc)
{
    if (!interp_stop && !interp_load_reg) level_enter(&pc);
    return pc;
}

/* The same for machine code inside a script, pc being right behind the word that announces it (n_script.c), so every pc in
 * a piece known to be there is a way in: no need to look each up, only which piece. */
uint32_t level_call_script(uint32_t pc)
{
    static struct { uint32_t from, bytes, epoch; const struct level_unit *u; } known[16], *k;
    uint32_t base;
    const struct level_unit *u;
    if (interp_stop || interp_load_reg) return pc;
    k = &known[pc >> 12 & 15];
    if (pc - k->from >= k->bytes || k->epoch != mem_epoch) {
        if (pc - recomp_base - recomp_words * 4 >= 0x80200000u - recomp_base - recomp_words * 4 || !(u = level_find(pc, &base))) return pc;
        k->from = base; k->bytes = u->count * 4; k->epoch = mem_epoch; k->u = u;
    }
    u = k->u;
    if (!level_ready(u)) return pc;
#ifndef R64_SMALL
    if (units_to || native_on) { level_enter(&pc); return pc; } /* counted there, or ours */
#endif
    LEVEL_RUNS(u, 1);
    pc = ENTER(u->fn, pc, k->from);
    LEVEL_RUNS(u, -1);
    return pc;
}

/* Runs from pc until the program returns to the host, the host asks for control back
 * (interp_stop, set at every vertical blank) or about `budget` instructions have run.
 *
 * Time is charged at fixed places so that interpreted and compiled code agree exactly:
 * in code the translator knows, once per block, at the block's first instruction, for the
 * whole block; elsewhere, once per instruction. Interrupts are taken, and runs are paused,
 * only at those places. With interp_compiled set, a block start is also where the
 * interpreter hands over to the compiled version of the function. */
#define LOAD(value) do { interp_load_val = (value); interp_load_reg = rt; } while (0)

/* Half of everything the game executes is one loop of the library: waiting for the next
 * video frame. Each turn takes one off a time-out counter kept on the stack, and goes round
 * again while a frame counter, which only the frame interrupt changes, is below a target:
 *
 *   head:  t = stack[0x10] - 1;  stack[0x10] = t;  if (t == -1) give up     8 instructions, one block
 *   tail:  if (counter < a0) goto head                                      6 instructions, one block
 *
 * Nothing can happen before the next event (a timer, the drive, the frame's end), and the
 * hardware knows when that is. So the turns that fit before the clock tick that will bring it
 * are taken at once: same memory, same registers, same time charged, to the instruction.
 * The loop is recognised by its instructions, so this works for every disc. */
int interp_skip_wait = 1;
static uint32_t wait_head, wait_counter; /* address of the loop, and of the frame counter it watches */

/* The controller's driver has waits of another kind: it asks a small function whether timer 2 has passed a
 * time it noted (a pause between two bytes), or whether the controller has answered, and asks again, a few
 * dozen instructions a turn. What those turns read (the timer, the controller's status, the time noted)
 * only changes at a tick of the clock, since a device is told of the time gone by only then, and a turn
 * writes nothing. So when a turn ends where it began, with every register the same and no tick between,
 * every later turn before the next tick is the same: they are taken at once, the time they cost charged.
 * The loops are recognised by their call to that function (its first instructions), and checked to store
 * nothing and call nothing else; the turn is measured, not known in advance. They run inside the frame
 * interrupt's handler, with other interrupts waiting and the frame's stop flagged: neither can act there.
 * ponytail: up to the next tick only (the timer moves at every one); four loops at most. */
#ifndef R64_ALL_OURS /* there the driver's work is done by hand a level higher (n_hw.c) and nobody waits */
static uint32_t idle_head[4], idle_lo, idle_span;
uint64_t interp_idle_turns FAR_AREA; /* taken at once, for the trace's report */

static int stores_or_calls(uint32_t w)
{
    uint32_t op = w >> 26, fn = w & 63;
    return (op >= 0x28 && op <= 0x2E) || op == 0x3A || op == 3 || op == 0x10 || op == 0x12 || (op == 0 && (fn == 9 || fn == 12 || fn == 13));
}

static void find_idle(void)
{
    static const uint32_t check[6] = { 0x3C031F80, 0x94631124, 0x2402FFFF, 0x10620007, 0x3C041F80, 0x34841124 };
    uint32_t a, b, i, t = 0, n = 0;
    idle_lo = idle_span = 0;
    memset(idle_head, 0, sizeof idle_head);
    for (a = recomp_base; a < recomp_base + recomp_words * 4 && !t; a += 4) {
        for (i = 0; i < 6 && mem_r32(a + i * 4) == check[i]; i++) {}
        if (i < 6) continue;
        for (i = 0; i < 64 && mem_r32(a + i * 4) != 0x03E00008 && !stores_or_calls(mem_r32(a + i * 4)); i++) {}
        if (i < 64 && mem_r32(a + i * 4) == 0x03E00008 && !stores_or_calls(mem_r32(a + i * 4 + 4))) t = a;
    }
    if (!t) return;
    for (a = recomp_base; a < recomp_base + recomp_words * 4 && n < 4; a += 4) {
        if (mem_r32(a) != (0x0C000000 | ((t >> 2) & 0x3FFFFFF)) || mem_r32(a + 4) || recomp_code(a) == 0 || recomp_code(a) >= RECOMP_MIDDLE) continue;
        for (b = a + 8; b < a + 64 && !stores_or_calls(mem_r32(b)) && mem_r32(b) >> 26 != 2 && !(mem_r32(b) >> 26 == 0 && (mem_r32(b) & 63) == 8); b += 4) {
            uint32_t w = mem_r32(b), op = w >> 26;
            if ((op == 1 || (op >= 4 && op <= 7)) && b + 4 + (uint32_t)((int32_t)(int16_t)w << 2) == a) {
                if (stores_or_calls(mem_r32(b + 4))) break;
                idle_head[n++] = a;
                break;
            }
        }
    }
    if (!n) return;
    idle_lo = idle_head[0]; /* found in order */
    idle_span = idle_head[n - 1] - idle_lo + 1;
}

/* At the start of such a loop's first block, after it has been charged: in both engines, every time the block runs. */
void interp_idle_turn(uint32_t pc, uint64_t room)
{
    static uint32_t was_pc FAR_AREA, was_r[32], was_hi FAR_AREA, was_lo FAR_AREA;
    static uint64_t was_count FAR_AREA, was_base FAR_AREA;
    interp_give_back(); /* what these turns read changes at every step */
    uint64_t count = interp_count, turn = count - was_count, k;
    if (pc == was_pc && interp_count_base == was_base && turn - 1 < 255) { /* a whole turn since the last visit, in this tick */
        if (cpu.hi == was_hi && cpu.lo == was_lo && !memcmp(cpu.r, was_r, sizeof was_r)) { /* and it changed nothing */
            if (interp_skip_wait && interp_left > 0 && !interp_load_reg && !(interp_stop && interp_depth == 1) && !(hw_irq && (cpu.cop0[12] & 0x401) == 0x401) && !interp_cover && !interp_profile) {
                k = (uint64_t)(interp_left - 1) / turn; /* the turns that end before the tick */
                if (k > room / turn) k = room / turn;
                interp_until_tick -= (int)(k * turn);
                interp_idle_turns += k;
                was_count = count + k * turn;
            }
            return;
        }
    }
    was_pc = pc; was_count = count; was_base = interp_count_base;
    was_hi = cpu.hi; was_lo = cpu.lo; memcpy(was_r, cpu.r, sizeof was_r);
}

int interp_is_idle(uint32_t pc)
{
    return pc - idle_lo < idle_span && (pc == idle_head[0] || pc == idle_head[1] || pc == idle_head[2] || pc == idle_head[3]);
}
#endif

void interp_find_wait(void)
{
    static const uint32_t head[8] = { 0x8FA20010, 0, 0x2442FFFF, 0xAFA20010, 0x8FA20010, 0, 0x1443000C, 0 };
    uint32_t a, i;
#ifndef R64_ALL_OURS
    find_idle();
#endif
    wait_head = 0;
    for (a = recomp_base; a < recomp_base + recomp_words * 4; a += 4) {
        for (i = 0; i < 8 && mem_r32(a + i * 4) == head[i]; i++) {}
        if (i < 8) continue;
        if (mem_r32(a + 0x4C) >> 16 != 0x3C02 || mem_r32(a + 0x50) >> 16 != 0x8C42 || mem_r32(a + 0x54) != 0 ||
            mem_r32(a + 0x58) != 0x0044102A || mem_r32(a + 0x5C) != 0x1440FFE8 || mem_r32(a + 0x60) != 0) continue;
#ifndef R64_ALL_OURS
        if (recomp_code(a) != 8 || recomp_code(a + 0x4C) != 6) continue; /* the blocks both engines charge by */
#endif
        wait_head = a;
        wait_counter = (mem_r32(a + 0x4C) << 16) + (uint32_t)(int16_t)mem_r32(a + 0x50);
        return;
    }
}

/* At the head of the wait loop: take as many whole turns as fit before the clock tick that finds something to do. */
void interp_wait_turns(uint64_t room)
{
    if (!interp_skip_wait) return;
    uint32_t slot = cpu.r[SP] + 0x10, t, k;
    int ticks = hw_idle() >> 8; /* of 256 cycles, with nothing in them */
    if (ticks < 0) ticks = 0;
    if (interp_left <= 0 || interp_event.any || cpu.r[3] != 0xFFFFFFFFu || interp_cover || interp_profile) return;
    if ((slot & 3) || !MEM_FAST(slot) || !MEM_WRITABLE || !MEM_FAST(wait_counter)) return;
    if (((slot ^ wait_counter) & (RAM_SIZE - 4)) == 0) return;                   /* the time-out must not be the counter itself */
    if ((slot & (RAM_SIZE - 1)) - (wait_head & (RAM_SIZE - 1)) < 0x64) return;   /* nor the loop's own instructions */
    if ((int32_t)mem_r32(wait_counter) >= (int32_t)cpu.r[A0]) return;            /* the wait is over: let the code say so */
    t = mem_r32(slot);
    k = (uint32_t)(interp_left - 1 + 256 * ticks) / 14;
    if (k > t) k = t;                                 /* stop before the turn where the time-out runs out */
    if (room < 14ull * k) k = (uint32_t)(room / 14);  /* and before the caller's instruction budget does */
    if (!k) return;
    mem_w32(slot, t - k);
    cpu.r[V0] = 1;
    interp_until_tick -= (int)(14 * k);
    if (interp_left <= 0) { /* the ticks passed over */
        ticks = (-(interp_left) >> 8) + 1;
        interp_until_tick += 256 * ticks;
        interp_count_base += (uint64_t)(256 * ticks);
        hw_pass(256 * ticks);
    }
}

#ifndef R64_SMALL
int interp_before_kernel;
#endif
uint64_t interp_run(uint32_t pc, uint64_t budget)
{
    uint32_t *r = cpu.r, npc = pc + 4;
    uint64_t start = interp_count;
    unsigned loaded = 0; /* register loaded by the previous instruction, for the load delay check */
    int branched = 0, in_slot; /* the instruction after a jump or branch, taken or not, is its delay slot */

    interp_depth++;
    interp_attend();
    for (;;) {
        uint32_t w, cur, rs, rt, rd, s, t, imm, simm, ea, sh, m;
        unsigned code;

        in_slot = branched;
        branched = 0;
        if (pc == RETURN_TO_HOST)
            break;
        if (pc == 0xA0 || pc == 0xB0 || pc == 0xC0) { /* BIOS entry points */
#ifndef R64_SMALL
            if (interp_before_kernel) break; /* a comparison of a function that goes in there (native_part, natives.c) */
#endif
            pc = bios_call(pc);
            npc = pc + 4;
            loaded = 0; /* the real BIOS runs plenty of instructions in between */
            continue;
        }
        if (pc == wait_head && wait_head && !in_slot && interp_count - start < budget) interp_wait_turns(budget - (interp_count - start));
        code = recomp_code(pc);
        if (code == RECOMP_MIDDLE) { /* inside a block: nothing to charge or to stop for, whoever runs it */
            if (interp_compiled && !interp_force && !in_slot) {
                pc = recomp_run(pc);
                npc = pc + 4;
                continue;
            }
            if (!in_slot) interp_force = 0;
            code = 255;
        }
        if (in_slot) { /* never stop or interrupt here; in translated code the block has paid for it */
            if (!code && (--interp_until_tick, interp_left <= 0)) interp_tick();
        } else if (code != 255) {
            unsigned n = code ? code : 1;
            int quick = code && recomp_quick(pc);
            if (!quick && ((interp_stop && interp_depth == 1) || interp_count - start >= budget))
                break;
            if (interp_load_reg) interp_attend(); /* translated code may be next, and would not know */
            if (code && interp_compiled && !interp_force) {
                pc = recomp_run(pc);
                npc = pc + 4;
                continue;
            }
            if (!code && interp_compiled && !interp_force && level_enter(&pc)) {
                npc = pc + 4;
                continue;
            }
            interp_force = 0;
#ifdef R64_ALL_OURS
            /* No function of the program is translated, and nothing leaves its rest to the original but from a snapshot (leave_it, parts.h).
             * It is run here all the same, right but slow, and said once for each place where such a stretch begins. */
            if (!code && pc - recomp_base < recomp_words * 4) {
                static uint32_t goes_on;
                static int told;
                if (pc != goes_on && told < 30) { told++; log_once(pc, "the program's own code is interpreted from %08X (from %08X)", (unsigned)pc, (unsigned)r[RA]); }
                goes_on = pc + 4;
            }
#endif
            /* charged below, with the countdown */
            if (!code) interp_slow[pc < recomp_base ? 0 : (pc - recomp_base) >> 2 < recomp_words ? 1 : 2]++;
            if (interp_profile && (!code || !interp_compiled)) { uint32_t i = (pc & 0x1FFFFF) >> 2; interp_profile[i] += n; /* interpreting everything: a whole block, counted at its start */ interp_profile[0x80000 + i] = mem_r32(pc); }
            interp_until_tick -= (int)n;
            if (!quick && interp_left <= 0) interp_tick();
            if (!quick && hw_irq && (cpu.cop0[12] & 0x401) == 0x401) {
                pc = exception_enter(pc);
                npc = pc + 4;
                loaded = 0;
                continue;
            }
#ifndef R64_ALL_OURS
            if (interp_is_idle(pc)) interp_idle_turn(pc, budget - (interp_count - start));
#endif
            if (cd_direct && code && cd_hook(pc)) { pc = r[RA]; npc = pc + 4; continue; } /* the CD library done by hand (n_cd.c), here too: both engines run the same game */
            if (hw_direct && code && hw_hook(pc)) { pc = r[RA]; npc = pc + 4; continue; } /* the pad library done by hand (n_hw.c) */
        }
        if ((pc & 3) || !mem_ptr(pc))
            fatal("jump to %08X (ra %08X)", pc, r[RA]);

        w = mem_r32(pc);
        if (interp_cover) interp_cover[(pc & (RAM_SIZE - 1)) >> 2] = 1;
        if (pc == interp_poke[0] && interp_poke[3]-- == 0) { r[interp_poke[1] & 31] = interp_poke[2]; interp_poke[0] = 0; }
        if (interp_check_delay) {
            unsigned op = w >> 26, was = loaded, i;
            loaded = ((op >= 0x20 && op <= 0x26) || ((op == 0x10 || op == 0x12) && !(w & (1 << 25)) && ((w >> 21) & 31) < 4)) ? (w >> 16) & 31 : 0;
            /* lwl/lwr pairs on the same register are the standard unaligned load: the chip merges them */
            if (was && reads_reg(w, was) && !((op == 0x22 || op == 0x26) && ((w >> 16) & 31) == was)) {
                for (i = 0; i < 63 && delay_hits[i] && delay_hits[i] != pc; i++) ;
                delay_hits[i] = pc; delay_counts[i]++;
            }
        }
        cur = pc;
        pc = npc;
        npc += 4;
        rs = (w >> 21) & 31; rt = (w >> 16) & 31; rd = (w >> 11) & 31;
        s = r[rs]; t = r[rt];
        imm = w & 0xFFFF;
        simm = (uint32_t)(int16_t)imm;
        ea = s + simm;
        if (interp_check_delay) { /* the same kind of check for the other thing we leave out: arithmetic that traps on overflow */
            unsigned op = w >> 26, fn = w & 63;
            uint32_t ov = (op == 0 && fn == 0x20) ? ~(s ^ t) & (s ^ (s + t)) : (op == 0 && fn == 0x22) ? (s ^ t) & (s ^ (s - t)) : op == 8 ? ~(s ^ simm) & (s ^ (s + simm)) : 0;
            if (ov >> 31) { if (!overflow_count++) overflow_first = cur; }
        }
        if (interp_load_reg) { /* the previous instruction's load arrives now: after our reads, before our write */
            if (((w >> 26) == 0x22 || (w >> 26) == 0x26) && rt == interp_load_reg) t = interp_load_val; /* these two merge with it */
            r[interp_load_reg] = interp_load_val;
            interp_load_reg = 0;
        }

        switch (w >> 26) {
        case 0x00:
            switch (w & 63) {
            case 0x00: r[rd] = t << ((w >> 6) & 31); break;
            case 0x02: r[rd] = t >> ((w >> 6) & 31); break;
            case 0x03: r[rd] = (uint32_t)((int32_t)t >> ((w >> 6) & 31)); break;
            case 0x04: r[rd] = t << (s & 31); break;
            case 0x06: r[rd] = t >> (s & 31); break;
            case 0x07: r[rd] = (uint32_t)((int32_t)t >> (s & 31)); break;
            case 0x08: npc = s; branched = 1; break;
            case 0x09: r[rd] = cur + 8; npc = s; branched = 1; break;
            case 0x0C: sys_call(); break;
            case 0x0D: fatal("break at %08X", cur); break;
            case 0x10: r[rd] = cpu.hi; break;
            case 0x11: cpu.hi = s; break;
            case 0x12: r[rd] = cpu.lo; break;
            case 0x13: cpu.lo = s; break;
            case 0x18: { int64_t x = (int64_t)(int32_t)s * (int32_t)t; cpu.lo = (uint32_t)x; cpu.hi = (uint32_t)(x >> 32); break; }
            case 0x19: { uint64_t x = (uint64_t)s * t; cpu.lo = (uint32_t)x; cpu.hi = (uint32_t)(x >> 32); break; }
            case 0x1A:
                if (t == 0) { cpu.lo = (int32_t)s < 0 ? 1 : 0xFFFFFFFF; cpu.hi = s; }
                else if (s == 0x80000000 && t == 0xFFFFFFFF) { cpu.lo = s; cpu.hi = 0; }
                else { cpu.lo = (uint32_t)((int32_t)s / (int32_t)t); cpu.hi = (uint32_t)((int32_t)s % (int32_t)t); }
                break;
            case 0x1B:
                if (t == 0) { cpu.lo = 0xFFFFFFFF; cpu.hi = s; }
                else { cpu.lo = s / t; cpu.hi = s % t; }
                break;
            case 0x20: case 0x21: r[rd] = s + t; break;
            case 0x22: case 0x23: r[rd] = s - t; break;
            case 0x24: r[rd] = s & t; break;
            case 0x25: r[rd] = s | t; break;
            case 0x26: r[rd] = s ^ t; break;
            case 0x27: r[rd] = ~(s | t); break;
            case 0x2A: r[rd] = (int32_t)s < (int32_t)t; break;
            case 0x2B: r[rd] = s < t; break;
            default: fatal("unknown instruction %08X at %08X", w, cur);
            }
            break;
        case 0x01: /* bltz, bgez, bltzal, bgezal */
            branched = 1;
            if ((rt & 0x1E) == 0x10) r[RA] = cur + 8;
            if (((int32_t)s < 0) != (rt & 1)) npc = cur + 4 + (simm << 2);
            break;
        case 0x03: r[RA] = cur + 8; /* fall through */
        case 0x02: npc = (cur & 0xF0000000) | ((w & 0x3FFFFFF) << 2); branched = 1; break;
        case 0x04: branched = 1; if (s == t) npc = cur + 4 + (simm << 2); break;
        case 0x05: branched = 1; if (s != t) npc = cur + 4 + (simm << 2); break;
        case 0x06: branched = 1; if ((int32_t)s <= 0) npc = cur + 4 + (simm << 2); break;
        case 0x07: branched = 1; if ((int32_t)s > 0) npc = cur + 4 + (simm << 2); break;
        case 0x08: case 0x09: r[rt] = s + simm; break;
        case 0x0A: r[rt] = (int32_t)s < (int32_t)simm; break;
        case 0x0B: r[rt] = s < simm; break;
        case 0x0C: r[rt] = s & imm; break;
        case 0x0D: r[rt] = s | imm; break;
        case 0x0E: r[rt] = s ^ imm; break;
        case 0x0F: r[rt] = imm << 16; break;
        case 0x10:
            if (rs == 0) LOAD(cpu.cop0[rd]);
            else if (rs == 4) cop0_write((int)rd, t);
            else if (rs == 0x10) cop0_restore(); /* rfe */
            else fatal("unknown COP0 instruction %08X at %08X", w, cur);
            break;
        case 0x12:
            if (w & (1 << 25)) gte_command(w);
            else if (rs == 0) LOAD(gte_read(rd));
            else if (rs == 2) LOAD(gte_read(rd + 32));
            else if (rs == 4) gte_write(rd, t);
            else if (rs == 6) gte_write(rd + 32, t);
            else fatal("unknown GTE instruction %08X at %08X", w, cur);
            break;
        case 0x20: LOAD((uint32_t)(int8_t)mem_r8(ea)); break;
        case 0x21: LOAD((uint32_t)(int16_t)mem_r16(ea)); break;
        case 0x22: sh = (ea & 3) * 8; m = mem_r32(ea & ~3u); LOAD((t & (0x00FFFFFFu >> sh)) | (m << (24 - sh))); break;
        case 0x23: LOAD(mem_r32(ea)); break;
        case 0x24: LOAD(mem_r8(ea)); break;
        case 0x25: LOAD(mem_r16(ea)); break;
        case 0x26: sh = (ea & 3) * 8; m = mem_r32(ea & ~3u); LOAD(sh ? (t & (0xFFFFFF00u << (24 - sh))) | (m >> sh) : m); break;
        case 0x28: mem_w8(ea, t); break;
        case 0x29: mem_w16(ea, t); break;
        case 0x2A: sh = (ea & 3) * 8; m = mem_r32(ea & ~3u); mem_w32(ea & ~3u, sh == 24 ? t : (m & (0xFFFFFF00u << sh)) | (t >> (24 - sh))); break;
        case 0x2B:
            if (!((ea ^ interp_watch) & 0x1FFFFC)) printf("store %08X to %08X at %08X (ra %08X, a0 %08X, frame %lu)\n", t, ea, cur, r[RA], r[4], hw_frames);
            mem_w32(ea, t); break;
        case 0x2E: sh = (ea & 3) * 8; m = mem_r32(ea & ~3u); mem_w32(ea & ~3u, sh ? (m & (0x00FFFFFFu >> (24 - sh))) | (t << sh) : t); break;
        case 0x32: gte_write(rt, mem_r32(ea)); break;
        case 0x3A: mem_w32(ea, gte_read(rt)); break;
        default: fatal("unknown instruction %08X at %08X", w, cur);
        }
        r[0] = 0;
    }
    interp_depth--;
    interp_attend();
    interp_pc = pc;
    return interp_count - start;
}
