/* Small tests on boxes, distances and angles (USA 8003191C, 800319B8, 80031FB4, 80031B50 with 80031B64, 80031CF0,
 * 80031DA8, 80031E10, 80031E34, 80032250, 80030A34), and what the level asks for by its kind (80033000). All are
 * compiled C that calls nothing but sine, direction and square root, which are ours: plain natives. An angle is in 4,096ths
 * of a turn. Names are guesses. v1, hi and lo are not compared (compiled leaves). */
#include "parts.h"
#include "n_math.h"

static int32_t word(uint32_t at) { return (int32_t)r32(at); }

/* Two boxes of six numbers (the three smallest, then the three largest) touch: a1's smallest are below a0's largest, and its largest not
 * below a0's smallest. The odd mix of < and <= is the original's. */
int boxes_touch(void)
{
    uint32_t a = R[A0], b = R[A1];
    SPARE(COMPILED);
    R[V0] = !(word(b + 0x10) < word(a + 4)) && word(b + 4) < word(a + 0x10) && word(b) < word(a + 0xC) &&
            word(b + 8) < word(a + 0x14) && !(word(b + 0xC) < word(a)) && !(word(b + 0x14) < word(a + 8));
    return 1;
}

/* The box a0 lies inside the box a1: its smallest not below a1's smallest, its largest below a1's largest. */
int box_inside_box(void)
{
    uint32_t a = R[A0], b = R[A1];
    SPARE(COMPILED);
    R[V0] = !(word(a) < word(b)) && !(word(a + 4) < word(b + 4)) && !(word(a + 8) < word(b + 8)) &&
            word(a + 0xC) < word(b + 0xC) && word(a + 0x10) < word(b + 0x10) && word(a + 0x14) < word(b + 0x14);
    return 1;
}

/* Does the box a0 (six numbers, in 256ths) meet a1: a place and a size (six numbers, whole units)? */
int box_meets_small_box(void)
{
    uint32_t a = R[A0], b = R[A1];
    int32_t x = word(b), y = word(b + 4), z = word(b + 8);
    SPARE(COMPILED);
    R[V0] = (int32_t)((uint32_t)x << 8) < word(a + 0xC) && (int32_t)((uint32_t)y << 8) < word(a + 0x10) &&
            (int32_t)((uint32_t)z << 8) < word(a + 0x14) &&
            !((int32_t)((uint32_t)(x + word(b + 0xC)) << 8) < word(a)) && !((int32_t)((uint32_t)(y + word(b + 0x10)) << 8) < word(a + 4)) &&
            !((int32_t)((uint32_t)(z + word(b + 0x14)) << 8) < word(a + 8));
    return 1;
}

/* A cheap length of the way across between two places, along x and z: the longer of the two sides plus a quarter of the
 * shorter. (The function's second half, 80031B64, starts in the delay slot of the first's branch: one function.) */
int distance_cheap(void)
{
    uint32_t p = or_low(R[A0]), q = or_low(R[A1]);
    uint32_t dx = r32(p) - r32(q), dz = r32(p + 8) - r32(q + 8);
    int32_t x = (int32_t)dx < 0 ? -(int32_t)dx : (int32_t)dx, z = (int32_t)dz < 0 ? -(int32_t)dz : (int32_t)dz;
    SPARE(COMPILED);
    R[V0] = x < z ? (uint32_t)(z + (x + (x < 0 ? 3 : 0)) / 4) : (uint32_t)(x + (z + (z < 0 ? 3 : 0)) / 4);
    return 1;
}

/* The exact length of the way across along x and z, in 256ths: the square root of the squares of the differences (each in
 * 256ths of a unit, so the answer is as well) times 256. */
int distance_flat(void)
{
    uint32_t p = or_low(R[A0]), q = or_low(R[A1]);
    int32_t dx = (int32_t)(r32(p) - r32(q)) >> 8, dz = (int32_t)(r32(p + 8) - r32(q + 8)) >> 8;
    SPARE(COMPILED);
    R[V0] = root_of((uint32_t)dx * (uint32_t)dx + (uint32_t)dz * (uint32_t)dz) << 8;
    return 1;
}

/* The angle from place a0 to place a1, along x and z. */
int angle_to_place(void)
{
    uint32_t p = or_low(R[A0]), q = or_low(R[A1]);
    SPARE(COMPILED);
    R[V0] = (uint32_t)angle_of((int32_t)(r32(q) - r32(p)), (int32_t)(r32(q + 8) - r32(p + 8))) & 0xFFF;
    return 1;
}

static int32_t shortest_turn(uint32_t from, uint32_t to) { return (int32_t)((to - from) << 20) >> 20; }

/* An angle moved from a0 towards a1 by a2/256ths of the shortest turn. */
int angle_eased(void)
{
    int32_t t = shortest_turn(R[A0], R[A1]);
    SPARE(COMPILED);
    R[V0] = (R[A0] + (uint32_t)((int32_t)((uint32_t)(int32_t)R[A2] * (uint32_t)t) >> 8)) & 0xFFF;
    return 1;
}

/* The same, the turn cut to at most a3 either way (written as the original does it: a limit under 0 would be taken as it is). */
int angle_eased_limited(void)
{
    int32_t t = shortest_turn(R[A0], R[A1]), limit = (int32_t)R[A3];
    SPARE(COMPILED);
    if (t > 0) { if (limit < t) t = limit; }
    else if (t < 0) { if (t < -limit) t = -limit; }
    R[V0] = (R[A0] + (uint32_t)((int32_t)((uint32_t)(int32_t)R[A2] * (uint32_t)t) >> 8)) & 0xFFF;
    return 1;
}

/* |a0 - a1|. */
int difference_between(void)
{
    int32_t d = (int32_t)(R[A0] - R[A1]);
    SPARE(COMPILED);
    R[V0] = (uint32_t)(d < 0 ? (int32_t)(R[A1] - R[A0]) : d);
    return 1;
}

/* A point from a length (a1, in 256ths) and two angles (a2: up, a3: round): the height is length * sin(up), the rest of the
 * length * cos(up) is spread over x and z by the second angle. Written at a0 as x, y, z; the numbers in 4,096ths. */
int point_from_angles(void)
{
    uint32_t out = R[A0];
    int32_t r = (int32_t)R[A1] >> 8, side, y, x;
    SPARE(COMPILED);
    y = (int32_t)((uint32_t)r * (uint32_t)sine_of(R[A2])) >> 4;
    w32(out + 4, (uint32_t)y);
    side = (int32_t)((uint32_t)r * (uint32_t)cosine_of(R[A2])) >> 12;
    x = (int32_t)((uint32_t)side * (uint32_t)sine_of(R[A3])) >> 4;
    w32(out, (uint32_t)x);
    R[V0] = (uint32_t)((int32_t)((uint32_t)side * (uint32_t)cosine_of(R[A3])) >> 4);
    w32(out + 8, R[V0]);
    return 1;
}

/* The reverb a level wants, as the sound chip's own numbers 5 and 6 (a guess: hall and space): 6 for sixteen of the 35 kinds
 * of level the game has, 5 for the rest and for kinds outside the table (80033000). */
int reverb_of_level(void)
{
    uint32_t k = r32(r32(0x80061044) + 8) - 5;
    SPARE(COMPILED);
    R[V0] = k < 35 && (0x51C95D321ull >> k & 1) ? 6 : 5;
    return 1;
}
