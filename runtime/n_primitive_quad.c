/* Hand-written drawing code (USA 800192F8): makes one four-cornered, textured and shaded primitive of 0x34 bytes in the
 * list the game is filling (the pointer at 0x80061A84, a word further along at +8) and links it into the ordering table.
 *
 * a0: a record with, from +0x28, twelve halfwords that scale the colours (three for each of the four corners);
 * a1: the colours (bytes 0-2 of the first word), the other three corners' words, and the primitive's flag byte at +3;
 * a2: a depth that is added to; the stack (+0x10 on): a record of three points to put through the 3D coprocessor (halfwords
 * at +0, +0xC, and words at +4 and +0x10), the ordering table, whether to scale the colours (otherwise the first colour
 * word goes to all four corners) and whether to look for a place in the table that is not taken (a link that points to
 * the end, 0xFFFFFF, is skipped on to what the table says there).
 * The three points are done at once; if the coprocessor's flags say a problem, nothing is made. The depth is the average of
 * the three, made from a2's, half the word at 0x80065D54 and the sum of the depths divided by 32, and cut to the table's
 * size. A fourth point is projected last, for the fourth corner.
 * Every register the original leaves is left the same (hi and lo too when it scales). */
#include "parts.h"

int primitive_quad_made(void)
{
    uint32_t *r = cpu.r;
    uint32_t t0 = r[A0], a1 = r[A1], a2 = r[A2], sp = r[SP];
    uint32_t t2 = r32(sp + 0x10), t4 = r32(sp + 0x14), t3 = r32(sp + 0x18), t5 = r32(sp + 0x1C);
    uint32_t v0, v1, a0, a3, t1, t6, depth;

    v1 = r32(t2 + 0x10);
    a0 = mem_r16(t2);
    v1 <<= 16;
    gte_write(0, a0 | v1);
    t6 = 0;
    gte_write(1, 0);
    v0 = mem_r16(t2 + 0xC);
    gte_write(2, v0 | v1);
    gte_write(3, 0);
    v0 = r32(t2 + 4);
    v0 <<= 16;
    gte_write(4, a0 | v0);
    gte_write(5, 0);
    gte_command(0x4A280030);
    a3 = gte_read(63);
    if ((int32_t)a3 < 0) {
        r[A0] = a0; r[A2] = a2; r[A3] = a3; r[V0] = 0x80060000u; r[V1] = v1;
        r[8] = t0; r[10] = t2; r[11] = t3; r[12] = t4; r[13] = t5; r[14] = t6;
        native_also = 1u << A0 | 1u << A2 | 1u << A3 | 1u << 8 | 1u << 10 | 1u << 11 | 1u << 12 | 1u << 13 | 1u << 14;
        SPARE(COMPILED);
        return 1;
    }
    v1 = r32(0x80061A84u);
    a0 = r32(v1 + 8);
    v0 = a0 + 0x34;
    t1 = a0;
    w32(v1 + 8, v0);
    if (t3 != 0) {
        static const uint8_t pick[12] = { 0, 1, 2, 0, 1, 2, 0, 1, 2, 0, 1, 2 };
        static const uint8_t into[12] = { 4, 5, 6, 0x10, 0x11, 0x12, 0x1C, 0x1D, 0x1E, 0x28, 0x29, 0x2A };
        uint32_t i;
        int64_t product = 0;
        for (i = 0; i < 12; i++) {
            v1 = mem_r8(a1 + pick[i]);
            v0 = (uint32_t)(int32_t)i16(t0 + 0x28 + 2 * i);
            product = (int64_t)(int32_t)v1 * (int32_t)v0;
            t6 = (uint32_t)product;
            v0 = (uint32_t)((int32_t)t6 >> 7);
            mem_w8(t1 + into[i], v0);
        }
        cpu.lo = t6;
        cpu.hi = (uint32_t)((uint64_t)product >> 32);
    } else {
        v0 = r32(a1);
        w32(t1 + 4, v0); w32(t1 + 0x10, v0); w32(t1 + 0x1C, v0); w32(t1 + 0x28, v0);
    }
    t0 = gte_read(17);
    v0 = mem_r8(a1 + 3);
    v0 |= 0x3C;
    mem_w8(t1 + 7, v0);
    a3 = gte_read(18);
    w32(t1 + 0x20, gte_read(14));
    t0 += a3;
    a3 = gte_read(19);
    w32(t1 + 0x14, gte_read(13));
    v0 = r32(0x80065D54u);
    a0 = a2 + 0x800;
    v1 = v0 >> 31;
    v0 = (uint32_t)((int32_t)(v0 + v1) >> 1);
    a0 -= v0;
    v0 = (t0 + a3) >> 5;
    t0 = a0 - v0;
    depth = t0;
    v0 = (int32_t)depth < 0x7FF;
    if (v0 == 0) a0 = t4 + 0x1FFC;
    else if ((int32_t)depth < 0) a0 = t4;
    else {
        v0 = depth << 2;
        a0 = t4 + v0;
    }
    a2 = r32(a0);
    if (t5 != 0) {
        v0 = 0x00FFFFFFu;
        v1 = a2 & v0;
        if (v1 != v0) {
            v0 = a0 & 0xFF000000u;
            a0 = v0 | v1;
            a2 = r32(a0);
        }
    }
    v1 = 0x00FFFFFFu;
    v0 = a2 | 0x0C000000u;
    v1 = t1 & v1;
    w32(t1, v0);
    v0 = a2 & 0xFF000000u;
    v1 |= v0;
    w32(a0, v1);
    v0 = r32(t2 + 4);
    v1 = mem_r16(t2 + 0xC);
    v0 <<= 16;
    a3 = v1 | v0;
    w32(t1 + 8, gte_read(12));
    gte_write(0, a3);
    t6 = 0;
    gte_write(1, 0);
    gte_command(0x4A180001);
    v0 = r32(a1 + 4);
    w32(t1 + 0xC, v0);
    v0 = r32(a1 + 8);
    w32(t1 + 0x18, v0);
    v0 = r32(a1 + 0xC);
    mem_w16(t1 + 0x24, v0);
    v0 >>= 16;
    mem_w16(t1 + 0x30, v0);
    w32(t1 + 0x2C, gte_read(14));
    r[A0] = a0; r[A2] = a2; r[A3] = a3; r[V0] = v0; r[V1] = v1;
    r[8] = t0; r[9] = t1; r[10] = t2; r[11] = t3; r[12] = t4; r[13] = t5; r[14] = t6;
    native_also = 1u << A0 | 1u << A2 | 1u << A3 | 1u << 8 | 1u << 9 | 1u << 10 | 1u << 11 | 1u << 12 | 1u << 13 | 1u << 14;
    SPARE(COMPILED);
    return 1;
}
