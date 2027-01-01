/* Riding on the sea (n_surface.c draws it): how high it is at a place and which way it faces (USA 800450D4), the ride's step
 * over it, kept off the coast (80044CA0), and the wake it leaves behind: a new piece of it at every step (8005D968)
 * and its drawing (8005D370). Hand-written code of the game's; what they ask one another in registers of their own
 * (80044F74, three corners of the sea; 8005D898, its height at a place) is here `level`.
 *
 * The wake is a ring of eight pieces (block +140, 40 bytes hexadecimal each; +138 which is the newest). A piece has four points,
 * two for each side of the ride, each a place (x, z) and how much it moves at every step (x, z): so the wake opens as it gets
 * older. Between the two points of a side and those of the next piece goes a picture of foam that adds its light. */
#include "parts.h"
#include "n_math.h"
#include "n_sea.h"

enum { V = 0x1F800000, NEWEST = 0x138, FOAM = 0x13C, RING = 0x140, PIECE = 0x40, ROUND = PIECE * 8 - 1 };

#ifdef R64_SMALL /* on the N64 the sea is no light but a cover, and a square of it (32 places of the drawing order) drawn after the foam hid it: bands (docs/09). So the foam is two squares nearer */
enum { FOAM_AT = 0x770 + 64 };
#else
enum { FOAM_AT = 0x770 };
#endif

typedef struct { int32_t dx, dz, far; } Slope; /* from the corner with the right angle; far: of the cell's two triangles, the second */

/* The sea's height, 256 to a unit, at (x, z) in the same measure. A cell is two triangles: which one the place is in,
 * and how far along each of its two sides. */
static int32_t level(const Sea *s, int32_t x, int32_t z, Slope *slope)
{
    int32_t fx, fz, far, h[3], dx, dz, i;
    uint32_t cx, cz, other;
    x >>= 8; z >>= 8;
    fx = x & 0x3FF; fz = z & 0x3FF; far = fx + fz >= 0x400;
    cx = ((uint32_t)x >> 10) + (uint32_t)far; cz = ((uint32_t)z >> 10) + (uint32_t)far; other = 1u - 2u * (uint32_t)far;
    for (i = 0; i < 3; i++) { /* the corner with the right angle, the next along x, the next along z */
        uint32_t high;
        int32_t w = sea_wave(s, i == 1 ? cx + other : cx, i == 2 ? cz + other : cz, &high);
        h[i] = (w < -0x8000 ? -0x8000 : w > 0x7FFF ? 0x7FFF : w) * (int32_t)(high * 16);
    }
    if (far) { fx = 0x400 - fx; fz = 0x400 - fz; }
    dx = h[1] - h[0]; dz = h[2] - h[0];
    if (slope) { slope->dx = dx; slope->dz = dz; slope->far = far; }
    return (dx * fx >> 10) + h[0] + (dz * fz >> 10);
}

/* The height there, and in `out` (if not 0) which way the water faces: three numbers, 4,096 being one. */
static uint32_t height_and_facing(uint32_t out, uint32_t block, int32_t x, int32_t z)
{
    Sea s = sea_now(block);
    Slope to;
    int32_t height;
    s.mix = (int16_t)s.mix;
    height = level(&s, x, z, &to);
    if (out) {
        int32_t dx = (to.far ? to.dx : -to.dx) >> 5, dz = (to.far ? to.dz : -to.dz) >> 5, length = (int32_t)root_of((uint32_t)(dx * dx + dz * dz + 0x1000000));
        w32(out, (uint32_t)((dx * 4096) / length)); w32(out + 4, (uint32_t)(0x1000000 / length)); w32(out + 8, (uint32_t)((dz * 4096) / length));
    }
    w32(V, R[SP] - 0x40); w32(V + 0x384, R[RA]);
    SPARE(COMPILED);
    return (uint32_t)height;
}

/* a0: where to put the facing, or 0; a1: the place; a2: the game's block. */
int sea_height(void)
{
    R[V0] = height_and_facing(R[A0], R[A2], i32(R[A1]), i32(R[A1] + 8));
    return 1;
}

static int crossed(int32_t was, int32_t is) { return was < 0 && is >= 0; }

/* a0: as above; a1: who rides (+60 his place, +84 and +8C his speed in x and z); a2: the block, with the map of the coast's
 * walls at +B0; a3: his step. A cell of that map has a bit for each side of it, and for each corner that a slanted line
 * cuts off: eight walls, each stopping only who crosses it from the open side. A straight one leaves him just outside
 * with no speed that way; a slanted one pushes him back along its normal, and his speed is what he did move. After each push all
 * is looked at again from the cell where he is now. */
int sea_ridden(void)
{
    enum { CELL = 0x40000, HALF = 0x100 };
    uint32_t rider = R[A1], block = R[A2], walls = r32(block + 0xB0), high = r32(rider + 0x64) + r32(R[A3] + 4), b;
    const int32_t x0 = i32(rider + 0x60), z0 = i32(rider + 0x68);
    int32_t x = x0 + i32(R[A3]), z = z0 + i32(R[A3] + 8);
    while ((b = mem_r8(walls + map_cell((uint32_t)(x >> 18), (uint32_t)(z >> 18))))) {
        const int32_t left = x & -CELL, near = z & -CELL, right = left + CELL, ahead = near + CELL;
        int32_t in, push_x, push_z;
        if (b & 0x80 && crossed(z0 - near, z - near)) { z = near - HALF; w32(rider + 0x8C, 0); continue; }
        if (b & 0x40 && crossed(x0 - left + (z0 - near) - CELL, in = x - left + (z - near) - CELL)) { push_x = -1; push_z = -1; }
        else if (b & 0x20 && crossed(x0 - left, x - left)) { x = left - HALF; w32(rider + 0x84, 0); continue; }
        else if (b & 0x10 && crossed(x0 - left + (ahead - z0) - CELL, in = x - left + (ahead - z) - CELL)) { push_x = -1; push_z = 1; }
        else if (b & 0x08 && z0 - ahead >= 0 && z - ahead < 0) { z = ahead + HALF; w32(rider + 0x8C, 0); continue; }
        else if (b & 0x04 && crossed(right - x0 + (ahead - z0) - CELL, in = right - x + (ahead - z) - CELL)) { push_x = 1; push_z = 1; }
        else if (b & 0x02 && x0 - right >= 0 && x - right < 0) { x = right + HALF; w32(rider + 0x84, 0); continue; }
        else if (b & 0x01 && crossed(right - x0 + (z0 - near) - CELL, in = right - x + (z - near) - CELL)) { push_x = 1; push_z = -1; }
        else break;
        in = (in >> 1) + HALF;
        x += push_x * in; z += push_z * in;
        w32(rider + 0x84, (uint32_t)(A_SECOND * (x - x0))); w32(rider + 0x8C, (uint32_t)(A_SECOND * (z - z0)));
    }
    w32(rider + 0x60, (uint32_t)x); w32(rider + 0x64, high); w32(rider + 0x68, (uint32_t)z);
    R[V0] = height_and_facing(R[A0], block, x, z);
    return 1;
}

static int32_t scaled(int32_t v, int32_t by) { return (int32_t)((uint32_t)v * (uint32_t)by) >> 12; } /* 4,096 being one */
static int32_t halved(int32_t v) { v >>= 1; return v == -1 ? 0 : v; }

/* A new piece at the tail of the ride, and all the pieces a step wider. a0: the block, +348 who rides: +60 his place, +70
 * his heading, +74 how much he leans, which makes one side of the wake wider than the other, +104 his speed, which makes both. Out
 * of the water, or deep in it, he makes none: the new piece opens half as fast as the one before. */
int wake_step(void)
{
    uint32_t block = R[A0], rider = r32(block + 0x348), ring = block + RING, newest = (r32(block + NEWEST) + PIECE) & ROUND, piece = ring + newest, i;
    int32_t x = i32(rider + 0x60), z = i32(rider + 0x68), cosine = cosine_of(r32(rider + 0x70)), sine = sine_of(r32(rider + 0x70));
    int32_t one_x = -0x315C * cosine >> 12, one_z = 0x315C * sine >> 12, other_x = 0x315C * cosine >> 12, other_z = -0x315C * sine >> 12;
    int32_t back_x = 0xD3E1 * sine >> 12, back_z = 0xD3E1 * cosine >> 12, wide = (int32_t)(r32(rider + 0x104) * PAL(0x88, 0xA4)) >> 13;
    int32_t push_x = scaled(wide, cosine), push_z = scaled(wide, sine), lean = (int32_t)(r32(rider + 0x74) << 20) >> 18, above;
    Sea s = sea_now(block);

    w32(block + NEWEST, newest);
    w32(piece, (uint32_t)(one_x + back_x + x)); w32(piece + 0x10, r32(piece));
    w32(piece + 0x20, (uint32_t)(other_x + back_x + x)); w32(piece + 0x30, r32(piece + 0x20));
    w32(piece + 4, (uint32_t)(one_z + back_z + z)); w32(piece + 0x14, r32(piece + 4));
    w32(piece + 0x24, (uint32_t)(other_z + back_z + z)); w32(piece + 0x34, r32(piece + 0x24));

    s.mix = (int16_t)s.mix;
    above = ((int32_t)(r32(rider + 0x64) - (uint32_t)level(&s, i32(piece), i32(piece + 4), 0)) >> 8) - 100;
    if (above > 0 || above < -600) {
        uint32_t before = ring + ((newest - PIECE) & ROUND);
        for (i = 8; i < PIECE; i += i & 4 ? 12 : 4) w32(piece + i, (uint32_t)halved(i32(before + i)));
    } else { /* the outer point of each side, and before it the inner one, 32 times slower */
        const int32_t to[8] = { -push_x >> 5, -(-push_z >> 5), -push_x, push_z, -(-push_x >> 5), -push_z >> 5, push_x, -push_z };
        for (i = 0; i < 8; i++) w32(piece + 8 + (i >> 1) * 0x10 + (i & 1) * 4, (uint32_t)scaled(to[i], i < 4 ? 0x1000 + lean : 0x1000 - lean));
    }
    for (i = 0; i < 8; i++) {
        uint32_t p = ring + ((newest - i * PIECE) & ROUND), end = p + PIECE;
        for (; p < end; p += 0x10) { w32(p, r32(p) + r32(p + 8)); w32(p + 4, r32(p + 4) + r32(p + 12)); }
    }

    gte_write(32 + 5, 0); gte_write(32 + 6, 0); gte_write(32 + 7, 0);
    w32(V, R[SP] - 0x40); w32(V + 0x60, R[RA]); w32(V + 0x64, 0x8005DB58); w32(V + 0x68, block); w32(V + 0x6C, ring);
    w32(V + 0x78, r32(rider + 0x64)); w32(V + 0x7C, (uint32_t)lean);
    w32(R[S8] + 8, R[S7]); /* a slip of the original's: it ends as the drawing does, putting away where its next command goes, which here is the caller's */
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* How much a side of a piece shows: by how fast its outer point moves. */
static uint32_t shows(uint32_t point)
{
    int32_t x = i32(point + 8), z = i32(point + 12), much;
    x = x < 0 ? (int32_t)(0 - (uint32_t)x) : x; z = z < 0 ? (int32_t)(0 - (uint32_t)z) : z;
    much = (int32_t)((int32_t)((uint32_t)x - (uint32_t)z) >= 0 ? (uint32_t)x + (uint32_t)(z >> 2) : (uint32_t)z + (uint32_t)(x >> 2)) >> 2;
    return (uint32_t)(much < 0x1000 ? much : 0x1000);
}

/* An amount of 4,096 as a grey, 0x80 being the picture as it is. */
static uint32_t grey(int32_t amount) { return amount <= 0 ? 0 : (uint32_t)(amount >> 5) * 0x010101; }

/* a0: the clock, which moves the foam along the wake; a1: the drawing state; a2: the block. Older pieces show less.
 * What each point is on the screen goes where the original keeps it, in the scratchpad: 28 bytes hexadecimal a piece, the oldest first. */
int draw_wake(void)
{
    enum { ON_SCREEN = V + 0x88, EACH = 0x28 };
    uint32_t state = R[A1], block = R[A2], camera = r32(block + 12), ring = block + RING, at = r32(block + NEWEST), pictures = r32(block + FOAM), next = r32(state + 8), n, i, to;
    int32_t from_x = (int32_t)(r32(camera + 0x14) << 8), from_y = (int32_t)(r32(camera + 0x18) << 8), from_z = (int32_t)(r32(camera + 0x1C) << 8), older;
    Sea s = sea_now(block);

    s.mix = (int16_t)s.mix;
    gte_write(32 + 5, 0); gte_write(32 + 6, 0); gte_write(32 + 7, 0);
    w32(V, R[SP] - 0x40); w32(V + 0x60, R[RA]); w32(V + 0x64, 0x8005D5CC); w32(V + 0x6C, ring); w32(V + 0x70, pictures); w32(V + 0x84, R[A0]);

    for (n = 0, to = ON_SCREEN + 7 * EACH; n < 8; n++, to -= EACH, at = (at - PIECE) & ROUND) {
        uint32_t piece = ring + at, xy[4], z[4];
        w32(V + 0x80, piece);
        w32(to + 0x20, shows(piece + 0x10)); w32(to + 0x24, shows(piece + 0x30));
        for (i = 0; i < 4; i++) {
            int32_t px = i32(piece + i * 0x10), pz = i32(piece + i * 0x10 + 4);
            xy[i] = ((uint32_t)((px - from_x) >> 10) & 0xFFFF) | (uint32_t)((level(&s, px, pz, 0) - from_y) >> 11) << 17;
            z[i] = (uint32_t)((pz - from_z) >> 10);
            if (i < 2) { gte_point(xy[i], z[i], &xy[i], &z[i]); w32(to + i * 8, xy[i]); w32(to + i * 8 + 4, z[i]); }
            else { /* the original forgets that projecting leaves there how far a point is, where how much of the second table was */
                gte_write(0, xy[i]); gte_write(1, z[i]);
                gte_command(0x0180001);
                w32(to + i * 8, gte_read(14)); w32(to + i * 8 + 4, gte_read(19));
                s.mix = (int32_t)gte_read(8);
            }
        }
    }

    gte_write(32 + 21, 0x800); gte_write(32 + 22, 0x800); gte_write(32 + 23, 0x800);
    for (n = 0, older = 0, to = ON_SCREEN + 6 * EACH; n < 7; n++, older += 0x200, to -= EACH) {
        for (i = 0; i < 2; i++) { /* a side */
            uint32_t p = to + i * 0x10, picture = pictures + ((n - R[A0] + i * 4) & 7) * 16, first = r32(picture + 4), second = r32(picture + 8), last = r32(picture + 12), place;
            /* the first side counts one of its corners twice, and another not at all */
            uint32_t depths = r32(p + EACH + 12) + r32(p + 4) + r32(p + 12) + r32(p + EACH + (i ? 4 : 12));
            int32_t slot = FOAM_AT - ((int32_t)depths >> 5);
            place = state + 0x20 + (uint32_t)(slot < 0 ? 0 : slot) * 4;
            w32(next + 4, 0x3E000000); w32(next + 8, r32(p + EACH)); w32(next + 12, first);
            w32(next + 16, grey(i32(to + EACH + 0x20 + i * 4) - older)); w32(next + 20, r32(p + EACH + 8)); w32(next + 24, second);
            w32(next + 28, 0); w32(next + 32, r32(p)); w32(next + 36, last & 0xFFFF);
            w32(next + 40, grey(i32(to + 0x20 + i * 4) - older - 0x200)); w32(next + 44, r32(p + 8)); w32(next + 48, last >> 16);
            w32(next, r32(place) | 0x0C000000);
            w32(place, next & 0xFFFFFF);
            next += 52;
        }
    }
    w32(state + 8, next);
    SPARE(COMPILED | NO_V0);
    return 1;
}
