/* Functions of the game rewritten by hand (runtime/n_<address>.c), called by the translated code in place
 * of the original: tools/recomp.py puts the call at the function's first instruction for every line of
 * runtime/natives.txt, and at every jal or j of translated code that names it (NATIVE in the generated code,
 * which on the N64 calls ours with no stop here). One of them answers 1 when it has done the whole function's work (memory and
 * registers as the original leaves them, as far as the rules below ask) and 0, having changed nothing,
 * to leave this call to the original.
 *
 * With native_check (R64_NATIVE=check in the trace) both run on the same situation and what they leave is
 * compared; the original's is kept. Compared: all of memory, the scratchpad, the 3D coprocessor, and the
 * registers a compiled function must hand back (v0, v1, s0-s7, gp, sp, fp, ra, hi, lo). Not compared: the
 * registers any function may spoil (at, a0-a3, t0-t9), and the 4 KB below the stack pointer, where the
 * original keeps its own variables and ours has no need to. Only the 4 KB pages that one of the two wrote are
 * copied and compared (MEM_NOTE in r64.h): a native function writes the game's memory through mem_w8/16/32.
 *
 * A native function takes no clock time and no interrupt happens inside it (nor in the original's run while checking). It must not call the game's
 * code: only functions that do everything themselves, or that call other functions of ours as C. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r64.h"

uint32_t native_next GP_AREA;
uint32_t native_also; /* set by a native function: registers to compare besides the usual ones, one bit each (results handed back where no compiled function would) */
#ifndef R64_SMALL
enum { KEPT = 2048 }; /* more than there are: what does not fit is counted under the name of the last */
#else
enum { KEPT = 256 };
#endif
#ifndef R64_SMALL
static struct { uint32_t start, where; unsigned long calls, left, wrong, compared; } tally[KEPT]; /* where: for level code, 1<<31 | piece << 16 | place in it (the PC's report only) */
uint32_t native_place; /* set by level_hand (interp.c) just before it asks for a call or a part, taken by the tally */
#define WHERE(k) tally[k].where = native_place; native_place = 0
#else
static struct { uint32_t start; unsigned long calls, left, wrong; } tally[KEPT];
#define WHERE(k)
#endif
#ifndef R64_SMALL
uint32_t native_as; /* what to call it in the lists, if not by its address: level code has none of its own (interp.c) */
uint32_t native_spare; /* set by a native function (parts.h): registers not to compare, one bit each; bit 0, hi and lo; bit 1, the coprocessor's vectors and answers */
#define SPARED(i) ((native_spare & 2) && ((i) < 32 || (i) == 63))
int native_stopped;
static int busy;
/* Ports that cannot be read back (the graphics chip's two, the interrupt status, the DMA channels, the sound chip): what is written is not what a
 * read gives. For those the original's writes are caught as they happen (hw_write_seen, hw.c) and compared with the ones
 * ours noted: the same address, size and value, in the same order. */
typedef struct { uint32_t at, v; int bytes; } PortWrite;
static PortWrite port_ours[4096], port_orig[4096];
static int n_port_ours, n_port_orig;
static char port_told[200];
static int port_unreadable(uint32_t a)
{
    a &= 0x1FFFFFFF;
    return a == 0x1F801070 || (a >= 0x1F801080 && a < 0x1F801100) || a == 0x1F801810 || a == 0x1F801814 || (a >= 0x1F801C00 && a < 0x1F801E00); /* the last: the sound chip keeps answering for itself (envelope levels) */
}
static void port_note(uint32_t a, uint32_t v, int bytes, int ours_not_original)
{
    int *n = ours_not_original ? &n_port_ours : &n_port_orig;
    if (ours_not_original && a == 0x1F801814 && (v >> 24) == 0x10) gpu_gp1(v); /* a question to the graphics chip: only what it answers to the read that follows changes, and the original asks the same */
    if (*n == 4096) fatal("too many writes to the ports in one native function");
    (ours_not_original ? port_ours : port_orig)[*n].at = a & 0x1FFFFFFF;
    (ours_not_original ? port_ours : port_orig)[*n].v = bytes == 4 ? v : v & (bytes == 2 ? 0xFFFF : 0xFF);
    (ours_not_original ? port_ours : port_orig)[*n].bytes = bytes;
    ++*n;
}
static void port_seen(uint32_t a, uint32_t v, int bytes) { if (port_unreadable(a)) port_note(a, v, bytes, 0); }
/* -1 when the same, else a number to tell the first difference by (and port_told says it) */
static int port_sound(uint32_t a) { return a >= 0x1F801C00u && a < 0x1F801E00u; }
static int port_differs(void)
{
    /* the chip's registers are independent of each other: only the last value written to each counts, not the order;
       every other port is compared write by write, in order */
    static PortWrite a[4096], b[4096];
    int i, j, na = 0, nb = 0;
    for (i = 0; i < n_port_ours; i++) if (!port_sound(port_ours[i].at)) a[na++] = port_ours[i];
    for (i = 0; i < n_port_orig; i++) if (!port_sound(port_orig[i].at)) b[nb++] = port_orig[i];
    {
        int n = na < nb ? na : nb;
        for (i = 0; i < n && !memcmp(&a[i], &b[i], sizeof a[i]); i++) ;
        if (i < na || i < nb) {
            if (i < na && i < nb)
                sprintf(port_told, "write %d to a port: ours %08X (%d bytes) = %X, the original %08X (%d bytes) = %X", i, (unsigned)a[i].at, a[i].bytes, (unsigned)a[i].v,
                        (unsigned)b[i].at, b[i].bytes, (unsigned)b[i].v);
            else sprintf(port_told, "writes to the ports: ours %d, the original %d (the first that differs, %d)", na, nb, i);
            return i;
        }
    }
    for (i = 0; i < n_port_ours; i++) {
        uint32_t at = port_ours[i].at;
        int last_o, last_g = -1, k;
        if (!port_sound(at)) continue;
        for (last_o = i; ; last_o = k) { for (k = last_o + 1; k < n_port_ours && port_ours[k].at != at; k++) ; if (k >= n_port_ours) break; }
        for (j = 0; j < n_port_orig; j++) if (port_orig[j].at == at) last_g = j;
        if (last_g < 0 || port_orig[last_g].v != port_ours[last_o].v || port_orig[last_g].bytes != port_ours[last_o].bytes) {
            sprintf(port_told, "last write to the sound chip at %08X: ours %X, the original %s%X", (unsigned)at, (unsigned)port_ours[last_o].v, last_g < 0 ? "none " : "", last_g < 0 ? 0u : (unsigned)port_orig[last_g].v);
            return 1000000 + i;
        }
    }
    for (j = 0; j < n_port_orig; j++) {
        uint32_t at = port_orig[j].at;
        if (!port_sound(at)) continue;
        for (i = 0; i < n_port_ours && port_ours[i].at != at; i++) ;
        if (i >= n_port_ours) { sprintf(port_told, "the original wrote the sound chip at %08X, ours did not", (unsigned)at); return 2000000 + j; }
    }
    return -1;
}
static struct { uint32_t at, v; int bytes; } chip[256];
static int n_chip;
static void chip_noted(uint32_t a, uint32_t v, int bytes)
{
    int i;
    if (port_unreadable(a)) { port_note(a, v, bytes, 1); return; }
    for (i = 0; i < n_chip && chip[i].at != a; i++) ;
    if (i == 256) fatal("too many writes to the sound chip in one native function");
    chip[i].at = a; chip[i].v = bytes == 4 ? v : v & 0xFFFF; chip[i].bytes = bytes;
    if (i == n_chip) n_chip++;
}
void native_chip_w16(uint32_t a, uint32_t v) { chip_noted(a, v, 2); }
void native_chip_w32(uint32_t a, uint32_t v) { chip_noted(a, v, 4); } /* the same for a register of 32 bits: the interrupt and timer registers, the library's tables of them */
static int chip_differs(void) { int i; for (i = 0; i < n_chip && (chip[i].bytes == 4 ? mem_r32(chip[i].at) : mem_r16(chip[i].at)) == chip[i].v; i++) ; return i == n_chip ? -1 : i; }
static unsigned long odd;
uint32_t native_odd(uint32_t a) /* a function of parts.h reads or writes where the N64 cannot do it in one instruction */
{
    static uint32_t seen[64]; /* once for each place it is called from */
    int i;
    if (!native_check || !++odd) return a;
    for (i = 0; i < 64 && seen[i] && seen[i] != cpu.r[31]; i++) {}
    if (i < 64 && !seen[i]) {
        seen[i] = cpu.r[31];
        printf("a native function at an address that would stop the N64: %08X (frame %lu, ra %08X)\n", (unsigned)a, hw_frames, (unsigned)cpu.r[31]);
    }
    return a;
}
#endif

/* Pages of main memory written during a check: each saved as it was before its first write. */
enum { PAGE = 4096, PAGES = RAM_SIZE / PAGE };
uint8_t mem_dirty_on;
static uint8_t dirty[PAGES], *backup, *ours;
static uint16_t dirty_list[PAGES];
static int n_dirty;
void mem_dirty_note(uint32_t a)
{
    uint32_t p = (a & (RAM_SIZE - 1)) / PAGE;
    if (dirty[p]) return;
    dirty[p] = 1; dirty_list[n_dirty++] = (uint16_t)p;
    memcpy(backup + p * PAGE, ram + p * PAGE, PAGE);
}

#ifndef R64_SMALL
/* The clock held while the original runs to be compared: the sound chip, for one, would go on, and what it answers with
 * it. The countdown is put far off and what was charged is given back after (interp_count: what has been charged). */
enum { HELD = 1 << 28 };
static uint64_t clock_held(void) { interp_until_tick += HELD; return interp_count; }
static void clock_goes_on(uint64_t since) { interp_until_tick += (int)(interp_count - since) - HELD; }
#endif

#ifndef R64_SMALL
/* R64_CHECK_ONLY=8002EDF0,8002F0F8,...: compare only these functions, or places where one goes on after a call, and run ours
 * everywhere: as quick as not comparing, and the game goes on as without the check up to the first of them. */
static int listed(uint32_t at)
{
    static uint32_t only[64];
    static int n = -1, i;
    if (n < 0) {
        const char *p = getenv("R64_CHECK_ONLY");
        char *q;
        for (n = 0; p && *p && n < 64; p = *q == ',' ? q + 1 : q) { only[n++] = (uint32_t)strtoul(p, &q, 16); if (q == p) fatal("R64_CHECK_ONLY: addresses in hex"); }
    }
    for (i = 0; i < n && only[i] != at; i++) ;
    return i < n;
}
#endif

static int native_called(int (*fn)(void), uint32_t start, int link);
int native_call(int (*fn)(void), uint32_t start, int link)
{
#ifndef R64_SMALL
    if (!native_check && !native_as && listed(start)) { int done; native_check = 1; done = native_called(fn, start, link); native_check = 0; return done; }
#endif
    return native_called(fn, start, link);
}
static int native_called(int (*fn)(void), uint32_t start, int link)
{
#ifndef R64_SMALL
    static const uint8_t handed_back[] = { 2, 3, 16, 17, 18, 19, 20, 21, 22, 23, 28, 29, 30, 31 };
    Cpu was, mine;
    uint8_t scratch_before[sizeof scratch], scratch_ours[sizeof scratch];
    uint32_t gte_before[64], gte_mine[64], sp = cpu.r[29] & (RAM_SIZE - 1), bad = 0, a, i;
    const char *what = "memory";
    uint64_t since;
    uint32_t called = native_as ? native_as : start;
    int k, mine_n, j;

    native_as = 0;
    if (busy) return 0; /* inside the original's run of another one: the game's own code only */
    for (k = 0; k < KEPT - 1 && tally[k].start && tally[k].start != called; k++) ;
    tally[k].start = called; tally[k].calls++; WHERE(k);
    if (!native_check) { if (fn()) return 1; tally[k].left++; return 0; }
    tally[k].compared++;

    if (!backup) { backup = malloc(RAM_SIZE); ours = malloc(RAM_SIZE); }
    if (!backup || !ours) fatal("no memory for the check");
    memcpy(scratch_before, scratch, sizeof scratch);
    memcpy(gte_before, gte_reg, sizeof gte_before);
    was = cpu;
    busy = 1; native_also = 0; native_spare = 0; n_chip = 0; n_port_ours = n_port_orig = 0;
    n_dirty = 0; mem_dirty_on = 1; /* every write to main memory saves its page first: see MEM_NOTE in r64.h */
    if (!fn()) {
        busy = 0; mem_dirty_on = 0;
        for (j = 0; j < n_dirty; j++) dirty[dirty_list[j]] = 0;
        if (n_dirty || memcmp(scratch_before, scratch, sizeof scratch) || memcmp(&was, &cpu, sizeof cpu))
            fatal("native %08X answered 0 after changing something", (unsigned)called);
        pad_lib_vblank_flush();
        tally[k].left++;
        return 0;
    }
    /* keep what ours wrote, and put memory back as it was */
    for (j = 0; j < n_dirty; j++) {
        uint32_t p = dirty_list[j] * (uint32_t)PAGE;
        memcpy(ours + p, ram + p, PAGE); memcpy(ram + p, backup + p, PAGE);
    }
    mine_n = n_dirty;
    memcpy(scratch_ours, scratch, sizeof scratch); memcpy(scratch, scratch_before, sizeof scratch);
    mine = cpu;
    for (i = 0; i < 64; i++) gte_mine[i] = gte_read((int)i);
    memcpy(gte_reg, gte_before, sizeof gte_before); /* the original starts from the same coprocessor */
    cpu = was;
    cpu.r[link] = RETURN_TO_HOST; /* where it returns to: ra, or another register for hand-written code */
    cpu.cop0[12] &= ~1u; /* no interrupt in the middle: what its handler did would count as the function's */
    since = clock_held();
    hw_write_seen = port_seen;
    interp_run(start, ~0ull);
    hw_write_seen = 0;
    clock_goes_on(since);
    interp_flush_load();
    cpu.r[link] = was.r[link];
    for (i = 0; i < sizeof scratch; i += 4) if (ram_r32(scratch + i) == RETURN_TO_HOST && ram_r32(scratch_ours + i) == was.r[link]) ram_w32(scratch + i, was.r[link]); /* some keep it there */
    cpu.cop0[12] = (cpu.cop0[12] & ~1u) | (was.cop0[12] & 1u);
    interp_attend();
    busy = 0; mem_dirty_on = 0;

    /* pages only the original wrote: ours left them as they were */
    for (j = mine_n; j < n_dirty; j++) { uint32_t p = dirty_list[j] * (uint32_t)PAGE; memcpy(ours + p, backup + p, PAGE); }
    for (j = 0; j < n_dirty; j++) {
        uint32_t p = dirty_list[j] * (uint32_t)PAGE;
        dirty[dirty_list[j]] = 0;
        for (a = p; !bad && a < p + PAGE; a += 4)
            if (ram_r32(ours + a) != ram_r32(ram + a) && sp - a - 1 >= 0x1000) bad = 0x80000000u + a;
    }
    if (!bad && memcmp(scratch_ours, scratch, sizeof scratch)) { what = "the scratchpad"; bad = 1; }
    for (i = 0; !bad && i < 64; i++) if (gte_mine[i] != gte_read((int)i) && !SPARED(i)) { what = "the 3D coprocessor, register"; bad = i + 1; }
    for (i = 0; !bad && i < sizeof handed_back; i++) if (mine.r[handed_back[i]] != cpu.r[handed_back[i]] && !(native_spare >> handed_back[i] & 1)) { what = "register"; bad = handed_back[i]; }
    for (i = 0; !bad && i < 32; i++) if ((native_also >> i & 1) && mine.r[i] != cpu.r[i]) { what = "register"; bad = i; }
    if (!bad && !(native_spare & 1) && (mine.hi != cpu.hi || mine.lo != cpu.lo)) { what = "hi or lo"; bad = 1; }
    if (!bad && (i = (uint32_t)chip_differs()) != ~0u) { what = "a register of the sound chip, number"; bad = chip[i].at & 0xFFF; }
    if (!bad && (i = (uint32_t)port_differs()) != ~0u) { what = port_told; bad = i + 1; }
    if (bad && tally[k].wrong++ < 10) {
        if (bad >= 0x80000000u) printf("native %08X differs in memory at %08X: %08X, the original says %08X (frame %lu, a0-a3 %08X %08X %08X %08X)\n", (unsigned)called, (unsigned)bad,
                                       (unsigned)ram_r32(ours + (bad & (RAM_SIZE - 1))), (unsigned)mem_r32(bad), hw_frames, (unsigned)was.r[4], (unsigned)was.r[5], (unsigned)was.r[6], (unsigned)was.r[7]);
        else printf("native %08X differs in %s %u (frame %lu, a0-a3 %08X %08X %08X %08X; v0 %08X, the original says %08X)\n", (unsigned)called, what, (unsigned)bad, hw_frames,
                    (unsigned)was.r[4], (unsigned)was.r[5], (unsigned)was.r[6], (unsigned)was.r[7], (unsigned)mine.r[2], (unsigned)cpu.r[2]);
    }
    pad_lib_vblank_flush();
    return 1;
#else
    (void)start; (void)link;
    return fn();
#endif
}

#ifndef R64_SMALL
/* A function that calls the game's code (parts.h), entered at its start or where a call came back. Checked, ours
 * runs as far as its next call or its end; everything is put back; the original runs, interpreted a block at a
 * time, no time passing and no interrupt, until it is at the same place with the same stack (and, at a call, the
 * same arguments: ours may have done earlier calls to the same function itself); and the two are compared: memory
 * but the 4 KB under the stack pointer, scratchpad, coprocessor, saved registers. Then everything is put back
 * again and the translated original does it for real, so the game that runs is exactly the original's. */
static const char *tell(char *to, const char *what, uint32_t at, uint32_t ours_v, uint32_t orig_v) { sprintf(to, "%s %X (%08X, the original %08X)", what, (unsigned)at, (unsigned)ours_v, (unsigned)orig_v); return to; }
static int native_parted(uint32_t (*fn)(uint32_t pc), uint32_t at, int start, uint32_t *next);
int native_part(uint32_t (*fn)(uint32_t pc), uint32_t at, int start, uint32_t *next)
{
    if (!native_check && listed(at)) { int done; native_check = 1; done = native_parted(fn, at, start, next); native_check = 0; return done; }
    return native_parted(fn, at, start, next);
}
static int native_parted(uint32_t (*fn)(uint32_t pc), uint32_t at, int start, uint32_t *next)
{
    Cpu was = cpu, mine;
    uint8_t scratch_before[sizeof scratch], scratch_ours[sizeof scratch];
    uint32_t gte_before[64], gte_mine[64], lines[3], pc = at, t, a, i;
    union interp_event event = interp_event;
    int compiled = interp_compiled, k, mine_n, j, args, near = 0, left = 0;
    uint64_t since;
    long step;
    char bad[200] = "";

    if (busy) return 0;
    for (k = 0; k < KEPT - 1 && tally[k].start && tally[k].start != at; k++) ;
    tally[k].start = at; tally[k].calls++; WHERE(k);
    if (!native_check) { *next = fn(start ? 0 : at); if (interp_force) { tally[k].left++; if (*next == at) { interp_force = 0; return 0; } } return 1; }
    tally[k].compared++;

    if (!backup) { backup = malloc(RAM_SIZE); ours = malloc(RAM_SIZE); }
    if (!backup || !ours) fatal("no memory for the check");
    memcpy(scratch_before, scratch, sizeof scratch);
    memcpy(gte_before, gte_reg, sizeof gte_before);
    busy = 1; n_chip = 0; n_port_ours = n_port_orig = 0; native_also = 0; native_spare = 1u << 3 | 3u; /* COMPILED, parts.h */ native_stopped = -1;
    n_dirty = 0; mem_dirty_on = 1;
    t = fn(start ? 0 : at);
    args = native_stopped;
    interp_force = 0;
    for (j = 0; j < n_dirty; j++) {
        uint32_t p = dirty_list[j] * (uint32_t)PAGE;
        memcpy(ours + p, ram + p, PAGE); memcpy(ram + p, backup + p, PAGE);
    }
    mine_n = n_dirty; mine = cpu;
    memcpy(scratch_ours, scratch, sizeof scratch); memcpy(scratch, scratch_before, sizeof scratch);
    for (i = 0; i < 64; i++) gte_mine[i] = gte_read((int)i);
    memcpy(gte_reg, gte_before, sizeof gte_before);
    cpu = was;
    if (args == -2) { /* left to the original, from here or from farther on */
        tally[k].left++;
        if (t == at) {
            if (n_dirty || memcmp(&mine, &was, sizeof was) || memcmp(scratch_ours, scratch, sizeof scratch)) sprintf(bad, "something: it left the rest at %08X after changing it", (unsigned)t);
            goto back;
        }
        args = 0; left = 1;
    }

    cpu.cop0[12] &= ~1u;
    interp_compiled = 0;
    hw_lines(lines, 0);
    since = clock_held();
    hw_write_seen = port_seen;
    interp_before_kernel = t == 0xA0 || t == 0xB0 || t == 0xC0; /* ours is a door: what is behind is done once, by the original */
    for (step = 0; step < 400000; step++) {
        interp_run(pc, 1);
        pc = interp_pc;
        if (pc != t || cpu.r[29] != mine.r[29] || (cpu.r[31] != mine.r[31] && !left)) continue;
        interp_flush_load();
        if (left) { /* the same place of a loop, maybe, some turns too soon: the saved registers tell */
            for (i = 16; i < 24 && (cpu.r[i] == mine.r[i] || (native_spare >> i & 1)); i++) ;
            if (i < 24) { if (!near++) tell(bad, "register", i, mine.r[i], cpu.r[i]); continue; }
        }
        for (i = 0; (int)i < args && cpu.r[4 + i] == mine.r[4 + i]; i++) ;
        if ((int)i >= args) break;
        if (!near++) tell(bad, "argument", i, mine.r[4 + i], cpu.r[4 + i]);
    }
    hw_write_seen = 0; interp_before_kernel = 0;
    if (step < 400000) bad[0] = 0;
    else if (!near) sprintf(bad, "where it goes: the original never got to %08X with sp %08X, ra %08X", (unsigned)t, (unsigned)mine.r[29], (unsigned)mine.r[31]);
    else goto out;
    for (j = mine_n; j < n_dirty; j++) { uint32_t p = dirty_list[j] * (uint32_t)PAGE; memcpy(ours + p, backup + p, PAGE); }
    for (i = 16; !bad[0] && i < 32 - (uint32_t)left; i++) if (i != 24 && i != 25 && i != 26 && i != 27 && !(native_spare >> i & 1) && mine.r[i] != cpu.r[i]) tell(bad, "register", i, mine.r[i], cpu.r[i]);
    for (i = 1; !bad[0] && args >= 0 && i < 32; i++) if ((native_also >> i & 1) && mine.r[i] != cpu.r[i]) tell(bad, "register", i, mine.r[i], cpu.r[i]);
    if (args < 0) {
        for (i = 2; !bad[0] && i < 4; i++) if (mine.r[i] != cpu.r[i] && !(native_spare >> i & 1)) tell(bad, "register", i, mine.r[i], cpu.r[i]);
        if (!bad[0] && !(native_spare & 1) && (mine.hi != cpu.hi || mine.lo != cpu.lo)) tell(bad, "hi and", 10, mine.lo, cpu.lo);
    }
    for (j = 0; j < n_dirty; j++) {
        uint32_t p = dirty_list[j] * (uint32_t)PAGE, sp = cpu.r[29] & (RAM_SIZE - 1);
        for (a = p; !bad[0] && a < p + PAGE; a += 4)
            if (ram_r32(ours + a) != ram_r32(ram + a) && sp - a - 1 >= 0x1000) tell(bad, "memory at", 0x80000000u + a, ram_r32(ours + a), ram_r32(ram + a));
    }
    for (a = 0; !bad[0] && a < sizeof scratch; a += 4) if (ram_r32(scratch_ours + a) != ram_r32(scratch + a)) tell(bad, "the scratchpad at", a, ram_r32(scratch_ours + a), ram_r32(scratch + a));
    if (!bad[0] && port_differs() >= 0) strcpy(bad, port_told);
    if (!bad[0] && (j = chip_differs()) >= 0) tell(bad, "the sound chip at", chip[j].at, chip[j].v, chip[j].bytes == 4 ? mem_r32(chip[j].at) : mem_r16(chip[j].at));
    for (i = 0; !bad[0] && i < 64; i++) if (gte_mine[i] != gte_read((int)i) && !SPARED(i)) tell(bad, "the 3D coprocessor, register", i, gte_mine[i], gte_read((int)i));
out:
    for (j = 0; j < n_dirty; j++) { uint32_t p = dirty_list[j] * (uint32_t)PAGE; memcpy(ram + p, backup + p, PAGE); }
    memcpy(scratch, scratch_before, sizeof scratch);
    memcpy(gte_reg, gte_before, sizeof gte_before);
    cpu = was;
    clock_goes_on(since);
    interp_compiled = compiled; interp_event = event;
    hw_lines(lines, 1);
    interp_attend();
back:
    busy = 0; mem_dirty_on = 0; interp_force = 0;
    for (j = 0; j < n_dirty; j++) dirty[dirty_list[j]] = 0;
    if (bad[0] && tally[k].wrong++ < 10)
        printf("native %08X differs in %s, going to %08X (frame %lu, a0-a3 %08X %08X %08X %08X, s0-s2 %08X %08X %08X)\n", (unsigned)at, bad, (unsigned)t, hw_frames,
               (unsigned)was.r[4], (unsigned)was.r[5], (unsigned)was.r[6], (unsigned)was.r[7], (unsigned)was.r[16], (unsigned)was.r[17], (unsigned)was.r[18]);
    pad_lib_vblank_flush();
    return 0;
}
#endif

#ifndef R64_SMALL
#define TOLD(k) (native_check || tally[k].compared == tally[k].calls ? "" : "not compared, ") /* under R64_NATIVE=levels only level code is */
#else
#define TOLD(k) "not compared, "
#endif
void natives_report(void)
{
    int k;
    for (k = 0; k < KEPT && tally[k].start; k++)
    {
        printf("native %08X: %lu calls, %lu left to the original, %s%lu different", (unsigned)tally[k].start, tally[k].calls, tally[k].left, TOLD(k), tally[k].wrong);
#ifndef R64_SMALL
        if (tally[k].where >> 31) /* level code: tools/level_coverage.py adds these up */
            printf(", level piece %016llX place %05X", (unsigned long long)level_units[tally[k].where >> 16 & 0x7FFF].sum, (unsigned)(tally[k].where & 0xFFFF));
#endif
        printf("\n");
    }
#ifndef R64_SMALL
    if (odd) printf("native functions at addresses that would stop the N64: %lu times\n", odd);
#endif
}
