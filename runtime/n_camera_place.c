/* Camera-space placement tail and object lighting setup (USA 80042058, 8003CE70).
 *
 * Hand-written drawing code:
 *   80042058  camera_place_tail: takes the object's world position (gp+0x60..0x68), optionally adds
 *             the frame offset (blended between two frames when sp+0x1c bit 29 is set) scaled by
 *             the object and model scales, stores world Y to scratchpad +0xFC, subtracts the camera
 *             origin (pad+0x34..0x3C), multiplies by the 3x3 matrix at a0, and writes GTE TR (37..39).
 *             Clobbers s0..s2 on the frame-offset path without saving them, so ours leaves the exact
 *             same s0..s2. Not marked "whole" because 8003CFFC enters at 80042060.
 *   8003CE70  place_lit_object: builds the object's light rotation from its angles (gp+0x6C..0x74),
 *             transforms the two light vectors on the stack (sp+0x50, sp+0x58) into the GTE light
 *             matrix (regs 40, 41, 43, 44), loads the object matrix (sp+0x14), multiplies by the
 *             camera matrix (pad+0x20), and runs camera_place_tail. */
#include "parts.h"

int sine_cosine(void);
int set_rotation(void);
int multiply_matrix(void);
int load_and_multiply_matrix(void);

static inline int32_t mul_shr12(int32_t a, int32_t b)
{
    return (int32_t)((uint64_t)((int64_t)a * b) >> 12);
}

static void camera_place_at(uint32_t mat, uint32_t pad, uint32_t rec, uint32_t sp)
{
    int32_t x = i32(rec + 0x60u), y = i32(rec + 0x64u), z = i32(rec + 0x68u);
    uint32_t flags = r32(sp + 0x1Cu);

    if ((int32_t)(flags << 1) < 0) {
        uint32_t f1 = r32(sp + 0x30u), st = r32(sp + 0x6Cu);
        uint32_t xy = r32(f1 + 8u), zw = r32(f1 + 12u);
        int32_t s0 = i32(st), s1 = i32(st + 4u), s2 = i32(st + 8u);
        if ((int32_t)(flags << 2) < 0) {
            uint32_t f2 = r32(sp + 0x34u);
            uint32_t xy2 = r32(f2 + 8u), zw2 = r32(f2 + 12u);
            int32_t hi = (((int32_t)xy >> 16) + ((int32_t)xy2 >> 16)) >> 1;
            int32_t lo = (((int32_t)(xy << 16) + (int32_t)(xy2 << 16)) >> 17) & 0xFFFF;
            zw = (uint32_t)(((int32_t)zw + (int32_t)zw2) >> 1);
            xy = ((uint32_t)hi << 16) | (uint32_t)lo;
        }
        if (xy | zw) {
            int32_t ox = (int32_t)((uint32_t)((int32_t)(xy << 16) >> 16) * (uint32_t)(i32(rec + 0x78u) * s0 >> 12)) >> 4;
            int32_t oy = (int32_t)((uint32_t)((int32_t)xy >> 16) * (uint32_t)(i32(rec + 0x7Cu) * s1 >> 12)) >> 4;
            int32_t oz = (int32_t)(zw * (uint32_t)(i32(rec + 0x80u) * s2 >> 12)) >> 4;
            x += ox; y += oy; z += oz;
            s0 = ox; s1 = oy; s2 = oz;
        }
        R[S0] = (uint32_t)s0;
        R[S1] = (uint32_t)s1;
        R[S2] = (uint32_t)s2;
    }

    w32(pad + 0xFCu, (uint32_t)y);
    x = (x >> 8) - i32(pad + 0x34u);
    y = (y >> 8) - i32(pad + 0x38u);
    z = (z >> 8) - i32(pad + 0x3Cu);

    gte_write(37, (uint32_t)(mul_shr12(x, i16(mat + 0u)) + mul_shr12(y, i16(mat + 2u)) + mul_shr12(z, i16(mat + 4u))));
    gte_write(38, (uint32_t)(mul_shr12(x, i16(mat + 6u)) + mul_shr12(y, i16(mat + 8u)) + mul_shr12(z, i16(mat + 10u))));
    gte_write(39, (uint32_t)(mul_shr12(x, i16(mat + 12u)) + mul_shr12(y, i16(mat + 14u)) + mul_shr12(z, i16(mat + 16u))));
}

int camera_place_tail(void)
{
    camera_place_at(R[A0], R[V1], R[GP], R[SP]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

int place_lit_object(void)
{
    uint32_t saved_also = native_also;
    uint32_t pad = R[V1], rec = R[GP], sp = R[SP], m;
    uint32_t rx = r32(rec + 0x6Cu), ry = r32(rec + 0x70u), rz = r32(rec + 0x74u);

    w32(pad + 0x64u, R[RA]);

    R[A0] = 0u - rz;
    sine_cosine();
    R[T0] = R[V0]; R[T1] = R[A1]; R[T2] = 0x1000u; R[11] = (0u - R[A1]) & 0xFFFFu; R[12] = R[V0];
    set_rotation();

    if (rx) {
        R[A0] = 0u - rx;
        sine_cosine();
        R[T0] = 0x1000u; R[T1] = 0u; R[T2] = ((0u - R[A1]) << 16) | R[V0]; R[11] = R[A1] << 16; R[12] = R[V0];
        multiply_matrix();
    }

    if (rz != ry) {
        R[A0] = rz - ry;
        sine_cosine();
        R[T0] = R[V0]; R[T1] = R[A1]; R[T2] = 0x1000u; R[11] = (0u - R[A1]) & 0xFFFFu; R[12] = R[V0];
        multiply_matrix();
    }

    gte_write(0, r32(sp + 0x50u));
    gte_write(1, r32(sp + 0x54u));
    gte_command(0x4A486012u);
    gte_write(40, (gte_read(9) & 0xFFFFu) | (gte_read(10) << 16));
    gte_write(41, gte_read(11));

    gte_write(0, r32(sp + 0x58u));
    gte_write(1, r32(sp + 0x5Cu));
    gte_command(0x4A486012u);
    gte_write(43, (gte_read(9) & 0xFFFFu) | (gte_read(10) << 16));
    gte_write(44, gte_read(11));

    m = r32(sp + 0x14u);
    R[T0] = r32(m); R[T1] = r32(m + 4u); R[T2] = r32(m + 8u); R[11] = r32(m + 12u); R[12] = r32(m + 16u);
    set_rotation();

    R[A0] = pad + 0x20u;
    load_and_multiply_matrix();
    camera_place_at(pad + 0x20u, pad, rec, sp);

    native_also = saved_also;
    SPARE(COMPILED | NO_V0);
    return 1;
}
