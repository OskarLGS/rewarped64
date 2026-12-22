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

int set_rotation_but_one(void);

/* All in one piece and with one loop, a row of the product at a time: on the N64 what it costs is bringing it into the
 * instruction cache. Three products of 16 bits fit the 44-bit accumulators, so only IR can be cut short (and flagged). */
int multiply_matrix(void)
{
    uint32_t *g = gte_reg + 32, *r = cpu.r;
    const uint32_t t0 = r[T0], t1 = r[T1], t2 = r[T2], t3 = r[11], t4 = r[12];
    /* the other matrix's columns, as the original puts them in V0-V2 */
    const int32_t x0 = (int16_t)t0, y0 = (int32_t)t1 >> 16, z0 = (int16_t)t3, x1 = (int32_t)t0 >> 16, y1 = (int16_t)t2, z1 = (int32_t)t3 >> 16, x2 = (int16_t)t1, y2 = (int32_t)t2 >> 16, z2 = (int16_t)t4;
    uint32_t out[3][3], flag = 0, i;

    native_also = 1u << A0 | 1u << T0 | 1u << T1 | 1u << T2 | 1u << 11 | 1u << 12 | 1u << 24 | 1u << 25;
    for (i = 0; i < 3; i++) {
        uint32_t k = i + (i >> 1), w0 = g[k], w1 = g[k + 1]; /* rows 0, 1, 2 start in words 0, 1 (its upper half), 3 */
        int32_t a, b, c, m, ir;
        if (i == 1) { a = (int32_t)w0 >> 16; b = (int16_t)w1; c = (int32_t)w1 >> 16; }
        else { a = (int16_t)w0; b = (int32_t)w0 >> 16; c = (int16_t)w1; }
#define COLUMN(x, y, z) m = (int32_t)(((int64_t)(a * (x)) + (b * (y)) + (c * (z))) >> 12); ir = m < -0x8000 ? -0x8000 : m > 0x7FFF ? 0x7FFF : m
        COLUMN(x0, y0, z0); out[i][0] = (uint32_t)ir;
        COLUMN(x1, y1, z1); out[i][1] = (uint32_t)ir;
        COLUMN(x2, y2, z2); out[i][2] = (uint32_t)ir;
        gte_reg[25 + i] = (uint32_t)m;  /* MAC1-3 and IR1-3 are left as the last column leaves them */
        gte_reg[9 + i] = (uint32_t)ir;
        if (ir != m) flag |= 0x80000000u | 1u << (24 - i);
    }
    gte_reg[63] = flag;
    gte_reg[0] = (uint32_t)(uint16_t)t0 | (t1 & 0xFFFF0000); gte_reg[1] = (uint32_t)z0;
    gte_reg[2] = t0 >> 16 | t2 << 16; gte_reg[3] = (uint32_t)z1;
    gte_reg[4] = (uint32_t)(uint16_t)t1 | (t2 & 0xFFFF0000); gte_reg[5] = (uint32_t)z2;
    g[0] = r[T0] = (out[0][0] & 0xFFFF) | out[0][1] << 16;
    g[1] = r[T1] = out[1][0] << 16 | (out[0][2] & 0xFFFF);
    g[2] = r[T2] = (out[1][1] & 0xFFFF) | out[1][2] << 16;
    g[3] = r[11] = (out[2][0] & 0xFFFF) | out[2][1] << 16;
    g[4] = r[12] = out[2][2];
    r[24] = out[0][2] & 0xFFFF; r[25] = out[1][2] << 16; r[A0] = 0xFFFF0000;
    return 1;
}

int load_and_multiply_matrix(void)
{
    uint32_t a = cpu.r[A0];
    gte_write(32, mem_r32(a)); gte_write(33, mem_r32(a + 4)); gte_write(34, mem_r32(a + 8)); gte_write(35, mem_r32(a + 12)); gte_write(36, mem_r32(a + 16));
    return multiply_matrix();
}

/* The routine's end, which others jump to with a matrix of their own in t0-t4: it becomes the rotation. */
int set_rotation(void)
{
    gte_write(32, cpu.r[T0]);
    return set_rotation_but_one();
}
int set_rotation_but_one(void) /* the first word is there already */
{
    gte_write(33, cpu.r[T1]); gte_write(34, cpu.r[T2]); gte_write(35, cpu.r[11]); gte_write(36, cpu.r[12]);
    return 1;
}
