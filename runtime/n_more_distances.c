/* More small tests and lengths (USA 8003188C, 80031C74, 80031D4C, 80031DDC): compiled C that calls nothing but the
 * square root and the angle, which are ours. */
#include "parts.h"
#include "n_math.h"

static int32_t word(uint32_t at) { return (int32_t)r32(at); }

/* The place a0 (x, y, z) is inside the box a1 (the three smallest, then the three largest): not below the smallest, below
 * the largest (USA 8003188C). */
int place_inside_box(void)
{
    uint32_t a = R[A0], b = R[A1];
    SPARE(COMPILED);
    R[V0] = !(word(a) < word(b)) && !(word(a + 4) < word(b + 4)) && !(word(a + 8) < word(b + 8)) &&
            word(a) < word(b + 0xC) && word(a + 4) < word(b + 0x10) && word(a + 8) < word(b + 0x14);
    return 1;
}

/* The exact length between two places in all three directions, in 256ths: each difference in 256ths of a unit, squared,
 * the square root of the sum, times 256 (USA 80031C74). */
int distance_3d(void)
{
    uint32_t p = or_low(R[A0]), q = or_low(R[A1]);
    int32_t dx = (int32_t)(r32(p) - r32(q)) >> 8, dy = (int32_t)(r32(p + 4) - r32(q + 4)) >> 8,
            dz = (int32_t)(r32(p + 8) - r32(q + 8)) >> 8;
    SPARE(COMPILED);
    R[V0] = root_of((uint32_t)dx * (uint32_t)dx + (uint32_t)dy * (uint32_t)dy + (uint32_t)dz * (uint32_t)dz) << 8;
    return 1;
}

/* The same along x and z only, the differences in 65,536ths, the answer times 65,536 (USA 80031D4C). */
int distance_flat_wide(void)
{
    uint32_t p = or_low(R[A0]), q = or_low(R[A1]);
    int32_t dx = (int32_t)(r32(p) - r32(q)) >> 16, dz = (int32_t)(r32(p + 8) - r32(q + 8)) >> 16;
    SPARE(COMPILED);
    R[V0] = root_of((uint32_t)dx * (uint32_t)dx + (uint32_t)dz * (uint32_t)dz) << 16;
    return 1;
}

/* The angle from place a0 to place a1 along x and y (USA 80031DDC). */
int angle_to_place_xy(void)
{
    uint32_t p = or_low(R[A0]), q = or_low(R[A1]);
    SPARE(COMPILED);
    R[V0] = (uint32_t)angle_of((int32_t)(r32(q) - r32(p)), (int32_t)(r32(q + 4) - r32(p + 4))) & 0xFFF;
    return 1;
}
