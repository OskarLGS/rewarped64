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

uint32_t native_also; /* set by a native function: registers to compare besides the usual ones, one bit each (results handed back where no compiled function would) */
enum { KEPT = 64 };
static struct { uint32_t start; unsigned long calls, left, wrong; } tally[KEPT];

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

int native_call(int (*fn)(void), uint32_t start, int link)
{
#ifndef R64_SMALL
    static int busy;
    static const uint8_t handed_back[] = { 2, 3, 16, 17, 18, 19, 20, 21, 22, 23, 28, 29, 30, 31 };
    Cpu was, mine;
    uint8_t scratch_before[sizeof scratch], scratch_ours[sizeof scratch];
    uint32_t gte_before[64], gte_mine[64], sp = cpu.r[29] & (RAM_SIZE - 1), bad = 0, a, i;
    const char *what = "memory";
    int k, mine_n, j;

    if (busy) return 0; /* inside the original's run of another one: the game's own code only */
    for (k = 0; k < KEPT - 1 && tally[k].start && tally[k].start != start; k++) ;
    tally[k].start = start; tally[k].calls++;
    if (!native_check) { if (fn()) return 1; tally[k].left++; return 0; }

    if (!backup) { backup = malloc(RAM_SIZE); ours = malloc(RAM_SIZE); }
    if (!backup || !ours) fatal("no memory for the check");
    memcpy(scratch_before, scratch, sizeof scratch);
    memcpy(gte_before, gte_reg, sizeof gte_before);
    was = cpu;
    busy = 1; native_also = 0;
    n_dirty = 0; mem_dirty_on = 1; /* every write to main memory saves its page first: see MEM_NOTE in r64.h */
    if (!fn()) {
        busy = 0; mem_dirty_on = 0;
        for (j = 0; j < n_dirty; j++) dirty[dirty_list[j]] = 0;
        if (n_dirty || memcmp(scratch_before, scratch, sizeof scratch) || memcmp(&was, &cpu, sizeof cpu))
            fatal("native %08X answered 0 after changing something", (unsigned)start);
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
    interp_run(start, ~0ull);
    interp_flush_load();
    cpu.r[link] = was.r[link];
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
    for (i = 0; !bad && i < 64; i++) if (gte_mine[i] != gte_read((int)i)) { what = "the 3D coprocessor, register"; bad = i + 1; }
    for (i = 0; !bad && i < sizeof handed_back; i++) if (mine.r[handed_back[i]] != cpu.r[handed_back[i]]) { what = "register"; bad = handed_back[i]; }
    for (i = 0; !bad && i < 32; i++) if ((native_also >> i & 1) && mine.r[i] != cpu.r[i]) { what = "register"; bad = i; }
    if (!bad && (mine.hi != cpu.hi || mine.lo != cpu.lo)) { what = "hi or lo"; bad = 1; }
    if (bad && tally[k].wrong++ < 10) {
        if (bad >= 0x80000000u) printf("native %08X differs in memory at %08X: %08X, the original says %08X (frame %lu, a0-a3 %08X %08X %08X %08X)\n", (unsigned)start, (unsigned)bad,
                                       (unsigned)ram_r32(ours + (bad & (RAM_SIZE - 1))), (unsigned)mem_r32(bad), hw_frames, (unsigned)was.r[4], (unsigned)was.r[5], (unsigned)was.r[6], (unsigned)was.r[7]);
        else printf("native %08X differs in %s %u (frame %lu, a0-a3 %08X %08X %08X %08X; v0 %08X, the original says %08X)\n", (unsigned)start, what, (unsigned)bad, hw_frames,
                    (unsigned)was.r[4], (unsigned)was.r[5], (unsigned)was.r[6], (unsigned)was.r[7], (unsigned)mine.r[2], (unsigned)cpu.r[2]);
    }
    pad_lib_vblank_flush();
    return 1;
#else
    (void)start; (void)link;
    return fn();
#endif
}

void natives_report(void)
{
    int k;
    for (k = 0; k < KEPT && tally[k].start; k++)
        printf("native %08X: %lu calls, %lu left to the original, %s%lu different\n", (unsigned)tally[k].start, tally[k].calls, tally[k].left, native_check ? "" : "not compared, ", tally[k].wrong);
}
