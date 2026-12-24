/* Multiplies a 3-word vector by a row-major 3x3 signed 16-bit matrix (USA 80018DD4).
 * Each component is shifted right by 12 (Q12 fixed-point scaling), keeping the exact
 * 32-bit wrap of the original's low-product additions. */
#include "parts.h"

int matrix_mul_three(void)
{
    uint32_t vec = R[A0], mat = R[A1], out = R[A2];
    int32_t vx = i32(vec), vy = i32(vec + 4u), vz = i32(vec + 8u);
    uint32_t last = 0;
    int r;

    for (r = 0; r < 3; r++) {
        uint32_t row = mat + (uint32_t)(r * 6);
        uint32_t sum = (uint32_t)i16(row) * (uint32_t)vx
                     + (uint32_t)i16(row + 2u) * (uint32_t)vy
                     + (uint32_t)i16(row + 4u) * (uint32_t)vz;
        last = (uint32_t)((int32_t)sum >> 12);
        w32(out + (uint32_t)(r * 4), last);
    }
    R[V0] = last;
    SPARE(COMPILED);
    return 1;
}
