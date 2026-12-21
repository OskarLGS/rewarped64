/* Hand-written code of the drawing routines (USA 8003CB24, and its unfogged tail 80040B10): emits one
 * Gouraud-shaded triangle, textured or not, into the packet buffer (s7) and links it into the ordering
 * table (fp) at the depth stored in the scratchpad work area (v1 + 0xF0, biased by v1 + 0x120 >> 17).
 *
 * The three corner colours arrive in t5-t7 and are placed into the 3D coprocessor's colour queue (RGB0-2),
 * while the projected screen coordinates are already in SXY0-2 (registers 12-14). The low 16 bits of
 * v1 + 0xE8 hold the fog factor (IR0). When it is non-zero, 8003CB24 runs DPCT to blend the colours toward
 * the fog colour and emits a semi-transparent black/grey overlay triangle before the shaded triangle (with
 * the textured triangle's semi-transparency bits set to the "back + front" blend mode). When the fog factor
 * is zero, or when a caller enters 80040B10 directly (for example from 80040A9C), only the shaded triangle
 * is emitted, preserving its texture page flags (0x34 when both bits of 0x00600000 are set, 0x36 otherwise).
 *
 * Since this is hand-written assembly, every register the original modifies (v0, a0, a1, a3, s7, t8, t9) is
 * left with the exact same value and included in native_also for checking. */
#include "r64.h"

int emit_triangle(void)
{
    uint32_t *r = cpu.r;
    uint32_t v0 = r[V0], a2 = r[A2], s1 = r[17], s7 = r[23];
    uint32_t t8, t9, a0, a1;

    native_also = (1u << A0) | (1u << A1) | (1u << 24) | (1u << 25);
    if (a2 == s1) {
        t9 = gte_read(20);
        t8 = 0x30000000u | t9;
        mem_w32(s7 + 0x04u, t8);
        mem_w32(s7 + 0x08u, gte_read(12));
        mem_w32(s7 + 0x0Cu, gte_read(21));
        mem_w32(s7 + 0x10u, gte_read(13));
        mem_w32(s7 + 0x14u, gte_read(22));
        mem_w32(s7 + 0x18u, gte_read(14));
        a0 = 0x1Cu;
        t9 = 0x06000000u;
    } else {
        t8 = mem_r32(a2 - 0x0Cu);
        t9 = mem_r32(a2 - 0x08u);
        a0 = mem_r32(a2 - 0x04u);
        mem_w32(s7 + 0x08u, gte_read(12));
        mem_w32(s7 + 0x14u, gte_read(13));
        mem_w32(s7 + 0x20u, gte_read(14));
        mem_w32(s7 + 0x0Cu, t8);
        mem_w32(s7 + 0x18u, t9);
        mem_w32(s7 + 0x24u, a0);
        a0 = gte_read(20);
        t8 = (t9 & 0x00600000u) == 0x00600000u ? 0x34000000u : 0x36000000u;
        t8 |= a0;
        mem_w32(s7 + 0x04u, t8);
        mem_w32(s7 + 0x10u, gte_read(21));
        mem_w32(s7 + 0x1Cu, gte_read(22));
        a0 = 0x28u;
        t9 = 0x09000000u;
    }
    t8 = mem_r32(v0 + 0x20u) | t9;
    mem_w32(s7 + 0x00u, t8);
    a1 = s7 & 0x00FFFFFFu;
    mem_w32(v0 + 0x20u, a1);
    r[23] = s7 + a0;
    r[A0] = a0;
    r[A1] = a1;
    r[24] = t8;
    r[25] = t9;
    return 1;
}

int emit_fog_triangle(void)
{
    uint32_t *r = cpu.r;
    uint32_t v1 = r[V1], fp = r[30], a2 = r[A2], s1 = r[17], s7 = r[23];
    uint32_t v0, t8, t9, a0, a1, a3;

    v0 = mem_r32(v1 + 0xF0u) - (mem_r32(v1 + 0x120u) >> 17);
    if ((int32_t)v0 >= 0) v0 <<= 2;
    else v0 = 0u;
    t8 = v0 + 0xFFFFE004u;
    if ((int32_t)t8 <= 0) v0 += fp;
    else v0 = fp + 0x1FFCu;
    r[V0] = v0;

    a3 = mem_r32(v1 + 0xE8u);
    gte_write(20, r[13]);
    gte_write(21, r[14]);
    gte_write(22, r[15]);
    a1 = a3 & 0xFFFFu;
    gte_write(8, a1);
    r[A3] = a3;
    r[A1] = a1;
    r[24] = t8;

    if (!a1) {
        emit_triangle();
        native_also |= (1u << A3);
        return 1;
    }

    native_also = (1u << A0) | (1u << A1) | (1u << A3) | (1u << 24) | (1u << 25);
    gte_command(0x4AF8002Au); /* DPCT, sf=1 */
    mem_w32(s7 + 0x04u, 0xE1000A40u);
    mem_w32(s7 + 0x08u, 0u);
    a1 = 0x1000u - a1;
    t9 = a1 >> 5;
    a1 = t9 << 8;
    t9 |= a1;
    a1 <<= 8;
    t9 |= a1;
    t8 = 0x22000000u | t9;
    mem_w32(s7 + 0x0Cu, t8);
    mem_w32(s7 + 0x10u, gte_read(12));
    mem_w32(s7 + 0x14u, gte_read(13));
    mem_w32(s7 + 0x18u, gte_read(14));

    if (a2 == s1) {
        mem_w32(s7 + 0x1Cu, 0xE1000A20u);
        mem_w32(s7 + 0x20u, 0u);
        t9 = gte_read(20);
        t8 = 0x32000000u | t9;
        mem_w32(s7 + 0x24u, t8);
        mem_w32(s7 + 0x28u, gte_read(12));
        mem_w32(s7 + 0x2Cu, gte_read(21));
        mem_w32(s7 + 0x30u, gte_read(13));
        mem_w32(s7 + 0x34u, gte_read(22));
        mem_w32(s7 + 0x38u, gte_read(14));
        t9 = 0x0E000000u;
        t8 = mem_r32(v0 + 0x20u) | t9;
        mem_w32(s7 + 0x00u, t8);
        a1 = s7 & 0x00FFFFFFu;
        mem_w32(v0 + 0x20u, a1);
        r[23] = s7 + 0x3Cu;
    } else {
        t9 = (mem_r32(a2 - 0x08u) & ~0x00600000u) | 0x00200000u;
        t8 = mem_r32(a2 - 0x0Cu);
        a0 = mem_r32(a2 - 0x04u);
        mem_w32(s7 + 0x20u, gte_read(12));
        mem_w32(s7 + 0x2Cu, gte_read(13));
        mem_w32(s7 + 0x38u, gte_read(14));
        mem_w32(s7 + 0x24u, t8);
        mem_w32(s7 + 0x30u, t9);
        mem_w32(s7 + 0x3Cu, a0);
        a0 = gte_read(20);
        t8 = 0x36000000u | a0;
        mem_w32(s7 + 0x1Cu, t8);
        mem_w32(s7 + 0x28u, gte_read(21));
        mem_w32(s7 + 0x34u, gte_read(22));
        t9 = 0x0F000000u;
        t8 = mem_r32(v0 + 0x20u) | t9;
        a1 = s7 & 0x00FFFFFFu;
        mem_w32(s7 + 0x00u, t8);
        mem_w32(v0 + 0x20u, a1);
        r[23] = s7 + 0x40u;
        r[A0] = a0;
    }
    r[A1] = a1;
    r[24] = t8;
    r[25] = t9;
    return 1;
}
