/* The land drawing's helper that samples three corners of a cell (USA 80044F74, called by the shared piece at 8004511C
 * with its arguments in t8/t9, a0/a1 and a2/a3, each pair the two coordinates of a corner). Each corner picks a byte of a
 * height map (the table the record at a2's old value keeps at +0xAC, here in t7), and a pair of words in two tables (t2
 * and t3) by the low five bits of both coordinates; the words' top bytes are loaded into the 3D coprocessor as a start
 * value and a step for each corner, the coprocessor's interpolation (command 0x1A0003E) is run, and each result is multiplied
 * by sixteen times the low five bits of the map's byte; the three products come back in s0 to s2. Names and meanings are
 * guesses from what the function touches. */
#include "parts.h"

enum { T3 = 11, T7 = 15, T8 = 24, T9 = 25 };

/* One corner: coordinates x, y; answers the map's byte address, and puts start and step into the coprocessor's registers. */
static uint32_t corner(uint32_t x, uint32_t y, int start_reg, int step_reg)
{
    uint32_t v0, i, start, step;
    x &= 0xFF; y &= 0xFF00;
    v0 = (y == 0xFF00 ? x : (x | y)) + R[T7];
    x &= 0x1F;
    i = ((((y & 0x1F00) >> 3) | x) << 2);
    start = (uint32_t)((int32_t)r32(i + R[T2]) >> 24);
    step = (uint32_t)((int32_t)r32(i + R[T3]) >> 24);
    step -= start;
    gte_write(start_reg, start << 3);
    gte_write(step_reg, step);
    return v0;
}

int cell_heights(void)
{
    uint32_t v0, h1, h2, h3, ir1, ir2, ir3;
    int64_t p;
    v0 = corner(R[T8], R[T9], 25, 9);
    h1 = mem_r8(v0);
    v0 = corner(R[A0], R[A1], 26, 10);
    h2 = mem_r8(v0);
    v0 = corner(R[A2], R[A3], 27, 11);
    gte_command(0x4BA0003Eu);
    h3 = mem_r8(v0);
    ir1 = gte_read(9); ir2 = gte_read(10); ir3 = gte_read(11);
    h1 = (h1 & 0x1F) << 4; h2 = (h2 & 0x1F) << 4; h3 = (h3 & 0x1F) << 4;
    R[S0] = (uint32_t)((int32_t)ir1 * (int32_t)h1);
    R[S1] = (uint32_t)((int32_t)ir2 * (int32_t)h2);
    p = (int64_t)(int32_t)ir3 * (int32_t)h3;
    R[S2] = (uint32_t)p;
    cpu.lo = (uint32_t)p; cpu.hi = (uint32_t)((uint64_t)p >> 32);
    R[V0] = v0; R[T8] = h1; R[T9] = ir1; R[A0] = h2; R[A1] = ir2; R[A2] = h3; R[A3] = ir3;
    return 1;
}
