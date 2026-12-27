/* Two pieces of the geometry written by hand that compiled code calls.
 *
 *   picture_matrix (8003C3D0)  leaves in the 3D coprocessor where a flat thing is for the camera and how it is turned, for its
 *                              corners to be projected. Its three turns are multiplied out by hand (the coprocessor makes the
 *                              products, a diagonal matrix at a time), and as what is drawn is flat, its depth axis is of no
 *                              use and the matrix has the other two alone. Answers 0 when it is too near or too far.
 *   points_moved (8003F520)    a list of places turned by a matrix and moved, halved first as many times as asked so that they
 *                              fit the coprocessor. The scenes that use it never come up in the recordings we have. */
#include "parts.h"
#include "n_math.h"

enum { PAD_AT = 0x1F800000, FARTHEST = 12000 };

static int32_t fits(int32_t v) { return v < -0x8000 ? -0x8000 : v > 0x7FFF ? 0x7FFF : v; } /* as the coprocessor's answers */
static int32_t by(int32_t a, int32_t b) { return a * b >> 12; }

/* v by the three scales. They are written as whole words over pairs of the matrix: the high half of the first two (all ones
 * when a scale is negative) falls on the neighbour's place. */
static void scaled(int32_t v[3], const uint32_t scale[3])
{
    int32_t x = (int16_t)v[0], y = (int16_t)v[1], z = (int16_t)v[2];
    v[0] = fits((int32_t)(((int64_t)x * (int16_t)scale[0] + (int64_t)y * ((int32_t)scale[0] >> 16)) >> 12));
    v[1] = fits((int32_t)(((int64_t)y * (int16_t)scale[1] + (int64_t)z * ((int32_t)scale[1] >> 16)) >> 12));
    v[2] = fits((int32_t)(((int64_t)z * (int16_t)scale[2]) >> 12));
}

/* a0: the thing: its place, its three turns, its three scales. a1: the camera's place. a2: it goes with the screen, not with the
 * world. a3: halvings of the scales. On the stack: the camera's matrix; the nearest allowed, or how far it is when
 * it goes with the screen; and the farthest, or 0. */
int picture_matrix(void)
{
    uint32_t it = R[A0], camera = R[A1], matrix = r32(R[SP] + 0x10), scale[3], i;
    int32_t near = i32(R[SP] + 0x14), far = i32(R[SP] + 0x18);
    int32_t sx, cx, sy, cy, sz, cz, sxsy, sxcy, across[3], down[3];

    SPARE(COMPILED);
    for (i = 0; i < 16; i++) w32(PAD_AT + i * 4, R[S0 + i]);
    for (i = 0; i < 5; i++) gte_write(32 + (int)i, r32(matrix + i * 4));
    if (R[A2]) {
        gte_write(37, (uint32_t)(i32(it) >> 8));
        gte_write(38, (uint32_t)((int32_t)(0 - r32(it + 4)) >> 8));
        gte_write(39, (uint32_t)near);
    } else {
        int32_t ahead;
        for (i = 0; i < 3; i++) gte_write(9 + (int)i, (uint32_t)((int32_t)(r32(it + i * 4) - r32(camera + i * 4)) >> 8));
        gte_command(0x4A49E012);
        for (i = 0; i < 3; i++) gte_write(37 + (int)i, gte_read(9 + (int)i));
        ahead = (int32_t)gte_read(11);
        if (ahead <= near || ahead > FARTHEST || (far && ahead > far)) { R[V0] = 0; return 1; }
    }

    sx = sine_of(r32(it + 0xC)); cx = cosine_of(r32(it + 0xC));
    sy = sine_of(r32(it + 0x10)); cy = cosine_of(r32(it + 0x10));
    sz = sine_of(r32(it + 0x14)); cz = cosine_of(r32(it + 0x14));
    sxsy = by(sx, sy); sxcy = by(sx, cy);
    across[0] = by(cz, cy) - by(sz, sxsy);
    across[1] = -by(sz, cx);
    across[2] = by(cz, sy) + by((uint16_t)sz, sxcy); /* the original loses the sign of that sine: 16 sxcy too many when it is below 0 */
    down[0] = by(sz, cy) + by(sxsy, cz);
    down[1] = by(cx, cz);
    down[2] = by(sz, sy) - by(sxcy, cz);
    for (i = 0; i < 3; i++) scale[i] = (uint32_t)(i32(it + 0x18 + i * 4) >> (R[A3] & 31));
    scaled(across, scale);
    scaled(down, scale);
    for (i = 0; i < 3; i++) down[i] = -PAL(down[i] * 5 >> 3, down[i] * 3 >> 2); /* the screen: down is up, and its dots are not square */
#define PAIR(a, b) ((uint32_t)(uint16_t)(a) | (uint32_t)(b) << 16)
    gte_write(32, PAIR(across[0], across[1]));
    gte_write(33, PAIR(across[2], down[0]));
    gte_write(34, PAIR(down[1], down[2]));
    gte_write(35, 0); gte_write(36, 0);
    R[V0] = 1;
    return 1;
}

/* a0: to; a1: from; a2: the matrix; a3: what to add. On the stack: how many, and the halvings. */
int points_moved(void)
{
    uint32_t to = R[A0], from = R[A1], add[3], i, halved = r32(R[SP] + 0x14) & 31;
    int32_t n = i32(R[SP] + 0x10);

    for (i = 0; i < 5; i++) gte_write(32 + (int)i, r32(R[A2] + i * 4));
    for (i = 0; i < 3; i++) add[i] = r32(R[A3] + i * 4);
    for (; n > 0; n--, to += 12, from += 12) {
        gte_write(0, PAIR(i32(from) >> halved, i32(from + 4) >> halved));
        gte_write(1, (uint32_t)(i32(from + 8) >> halved));
        gte_command(0x4A486012);
        for (i = 0; i < 3; i++) w32(to + i * 4, (gte_read(9 + (int)i) << halved) + add[i]);
    }
    SPARE(COMPILED | NO_V0);
    return 1;
}
