/* Hand-written code of the drawing routines (USA 80041F18, and 80041EF0 in front of it): the 3D coprocessor's
 * rotation matrix times another one, the result becoming the rotation. Every object is drawn after a few of
 * these (its own turn, the camera's, a tilt), some forty times a picture in level 1.
 *
 * The other matrix comes in t0-t4, packed as the coprocessor keeps its matrices (two 16-bit numbers a word,
 * row after row, the last word with one). The original feeds its three columns to the coprocessor as
 * vectors V0, V1 and V2 and multiplies each by the rotation (MVMVA, divided by 4096, no translation), reads
 * the three results back and packs them into t0-t4 again, then writes them over the rotation. 80041EF0 first
 * loads the rotation from the five words at a0.
 *
 * Hand-written code reads whatever registers its callers leave, so ours leaves all the original touches:
 * t0-t4 with the product, t8 and t9 with the last bits of packing, a0 with 0xFFFF0000; and in the
 * coprocessor the three vectors, MAC1-3 and IR1-3 of the last column, and its flags. */
#include "r64.h"

static int32_t lo16(uint32_t w) { return (int16_t)w; }
static int32_t hi16(uint32_t w) { return (int16_t)(w >> 16); }

/* One column: the rotation times (x, y, z), divided by 4096, into MAC1-3 and IR1-3 as MVMVA leaves them.
 * Three products of 16 bits fit the 44-bit accumulators, so only IR can be cut short (and flagged). */
static void column(const int32_t r[9], int32_t x, int32_t y, int32_t z)
{
    uint32_t flag = 0;
    for (int i = 0; i < 3; i++) {
        int32_t m = (int32_t)(((int64_t)r[3 * i] * x + (int64_t)r[3 * i + 1] * y + (int64_t)r[3 * i + 2] * z) >> 12);
        int32_t ir = m < -0x8000 ? -0x8000 : m > 0x7FFF ? 0x7FFF : m;
        if (ir != m) flag |= 1u << (24 - i);
        gte_reg[25 + i] = (uint32_t)m;  /* MAC1-3 */
        gte_reg[9 + i] = (uint32_t)ir;  /* IR1-3 */
    }
    gte_reg[63] = flag ? flag | 0x80000000u : 0;
}

int multiply_matrix(void)
{
    uint32_t *g = gte_reg + 32, *r = cpu.r;
    uint32_t t0 = r[T0], t1 = r[T1], t2 = r[T2], t3 = r[11], t4 = r[12];
    int32_t m[9] = { lo16(g[0]), hi16(g[0]), lo16(g[1]), hi16(g[1]), lo16(g[2]), hi16(g[2]), lo16(g[3]), hi16(g[3]), lo16(g[4]) };
    int32_t c0[3], c1[3];

    native_also = 1u << A0 | 1u << T0 | 1u << T1 | 1u << T2 | 1u << 11 | 1u << 12 | 1u << 24 | 1u << 25;
    /* the other matrix's columns, as the original puts them in V0-V2 */
    gte_write(0, (t0 & 0xFFFF) | (t1 & 0xFFFF0000)); gte_write(1, t3);
    gte_write(2, t0 >> 16 | t2 << 16); gte_write(3, t3 >> 16);
    gte_write(4, (t1 & 0xFFFF) | (t2 & 0xFFFF0000)); gte_write(5, t4);
    column(m, lo16(t0), hi16(t1), lo16(t3));
    for (int i = 0; i < 3; i++) c0[i] = (int32_t)gte_reg[9 + i];
    column(m, hi16(t0), lo16(t2), hi16(t3));
    for (int i = 0; i < 3; i++) c1[i] = (int32_t)gte_reg[9 + i];
    column(m, lo16(t1), hi16(t2), lo16(t4));
    t0 = (c0[0] & 0xFFFF) | (uint32_t)c1[0] << 16;
    t1 = (uint32_t)c0[1] << 16 | (gte_reg[9] & 0xFFFF);
    t2 = (c1[1] & 0xFFFF) | gte_reg[10] << 16;
    t3 = (c0[2] & 0xFFFF) | (uint32_t)c1[2] << 16;
    t4 = gte_reg[11];
    g[0] = t0; g[1] = t1; g[2] = t2; g[3] = t3; g[4] = t4;
    r[T0] = t0; r[T1] = t1; r[T2] = t2; r[11] = t3; r[12] = t4;
    r[24] = gte_reg[9] & 0xFFFF; r[25] = gte_reg[10] << 16; r[A0] = 0xFFFF0000;
    return 1;
}

int load_and_multiply_matrix(void)
{
    uint32_t a = cpu.r[A0];
    for (int i = 0; i < 5; i++) gte_write(32 + i, mem_r32(a + 4 * i));
    return multiply_matrix();
}
