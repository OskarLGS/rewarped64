/* A creature that walks along a winding track and keeps away from the one it follows (docs/11, "The code of the level
 * files"). The track is four points whose heights (z) fall one after the other, so it has three straight pieces. For the
 * place it is in, the creature takes the piece it is on, cuts it in four by its middle, and of the two spots at the sides of
 * the piece that lie on its diagonal it aims at the one farther from the one it follows. It goes there at a pace it is
 * given, in a straight line, and sets down on the last bit. The piece is in two level files. Written by hand from piece
 * E86C722D39377422. */
#include "disc.h"
#include "stretch.h"

enum {
    O_FOLLOWED = 0x54,                 /* the object it keeps away from */
    O_X = 0x60, O_UP = 0x64, O_Z = 0x68,
    O_STEP_X = 0x84, O_STEP_Z = 0x8C,  /* what it moves in a picture, and 0x9C, 0xA4 the same without their signs */
    O_SIZE_X = 0x9C, O_SIZE_Z = 0xA4,
    O_ROUND = 0x70, O_FACING = 0x94,
    O_GROUND = 0xA0,                   /* the height it settles to */
    O_SAVED = 0xD8, O_NEAR = 0xD4,
    O_BEAT = 0x140, O_AIM_X = 0x148, O_AIM_Z = 0x14C, O_FAR = 0x150, O_STRIDE = 0x154, O_PAUSE = 0x158,
    O_TRACK_X = 0x15C, O_TRACK_Z = 0x16C, /* four of each, one word apart */
    O_MARGIN = 0x17C,                  /* how far to the side of the track it may stand */
    O_SIDE = 0x188,
};
enum { FAR_LIMIT = 0x57800, GROUND_NEAR = 0x4B000, LIFT = 0x19000 };

/* A signed division as the processor does it, so that nonsense in the registers does not stop the program */
static inline uint32_t divide(uint32_t a, uint32_t b)
{
    if (!b) return (int32_t)a < 0 ? 1u : 0xFFFFFFFFu;
    if (a == 0x80000000u && b == 0xFFFFFFFFu) return a;
    return (uint32_t)((int32_t)a / (int32_t)b);
}

/* Its aim moves to a place a number of sixteenths of 800 from where the object is, the number coming off the stack */
static inline void aim_by(uint32_t o, uint32_t from, uint32_t to) { put(to, get(from) + sar(0x320 * pop(), 4)); }

/* Which of the three straight pieces of the track holds a height z: its two ends */
static inline void piece_at(uint32_t o, uint32_t z, uint32_t *x0, uint32_t *z0, uint32_t *x1, uint32_t *z1)
{
    if ((int32_t)z >= (int32_t)get(O_TRACK_Z + 4)) {
        *x0 = get(O_TRACK_X); *z0 = get(O_TRACK_Z); *x1 = get(O_TRACK_X + 4); *z1 = get(O_TRACK_Z + 4);
    } else if ((int32_t)z >= (int32_t)get(O_TRACK_Z + 8)) {
        *x0 = get(O_TRACK_X + 4); *z0 = get(O_TRACK_Z + 4); *x1 = get(O_TRACK_X + 8); *z1 = get(O_TRACK_Z + 8);
    } else {
        *x0 = get(O_TRACK_X + 8); *z0 = get(O_TRACK_Z + 8); *x1 = get(O_TRACK_X + 12); *z1 = get(O_TRACK_Z + 12);
    }
}

/* How far, going along one axis and then the other, the one it follows is from a place */
static inline uint32_t walk_from(uint32_t who, uint32_t x, uint32_t z)
{
    return size_of(r32(who + O_X) - x) + size_of(r32(who + O_Z) - z);
}

/* Which of four spots: 0 and 1 stand at the left of the piece's ends, 2 and 3 at the right, the diagonal pairs being 0 and 2,
 * 1 and 3. In the half of the piece where it is, the one farther from the one it follows. */
static inline uint32_t farther_spot(uint32_t o, uint32_t x0, uint32_t z0, uint32_t x1, uint32_t z1, uint32_t mid_x, uint32_t mid_z)
{
    const uint32_t who = get(O_FOLLOWED), m = get(O_MARGIN);
    const int same_side = ((int32_t)get(O_Z) >= (int32_t)mid_z) == ((int32_t)get(O_X) >= (int32_t)mid_x);
    uint32_t a, b;
    if (same_side) {
        a = walk_from(who, x0 - m, z0); b = walk_from(who, x0 + m, z1);
        return (int32_t)a < (int32_t)b ? 2 : 0;
    }
    a = walk_from(who, x1 - m, z1); b = walk_from(who, x0 + m, z0);
    return (int32_t)a < (int32_t)b ? 3 : 1;
}

/* Where it will stand for a spot, and a push of the way there */
static inline void aim_at_spot(uint32_t o, uint32_t spot)
{
    const uint32_t m = get(O_MARGIN);
    if (spot == 0) { put(O_AIM_Z, r32(OWN(1))); put(O_AIM_X, r32(OWN(0)) - m); }
    else if (spot == 1) { put(O_AIM_Z, r32(OWN(3))); put(O_AIM_X, r32(OWN(2)) - m); }
    else if (spot == 2) { put(O_AIM_Z, r32(OWN(3))); put(O_AIM_X, r32(OWN(2)) + m); }
    else if (spot == 3) { put(O_AIM_Z, r32(OWN(1))); put(O_AIM_X, r32(OWN(0)) + m); }
}

/* Its steps, to the aim, and whether the aim is within one pace in both ways */
static inline int step_to_aim(uint32_t o)
{
    const uint32_t ax = get(O_AIM_X), az = get(O_AIM_Z);
    const uint32_t dx = ax - get(O_X), dz = az - get(O_Z), sx = size_of(dx), sz = size_of(dz);
    const int32_t pace = (int32_t)get(O_STRIDE);
    put(O_STEP_X, dx); put(O_STEP_Z, dz); put(O_SIZE_X, sx); put(O_SIZE_Z, sz);
    if (pace >= (int32_t)sx && pace >= (int32_t)sz) { put(O_X, ax); put(O_Z, az); return 1; }
    return 0;
}

/* The script's early set-up: what it needs to find its aims, and its pace from how far it is. */
void dodger_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t i, far, who, ex, ez;
    (void)at;
    for (i = 0; i < 7; i++) w32(OWN(i), 0);
    stack_moves(7);
    put(O_PAUSE, PAL(0xF, 0xC));
    far = get(O_FAR);
    if ((int32_t)far > FAR_LIMIT) far = FAR_LIMIT;
    w32(OWN(3), far);
    who = get(O_FOLLOWED);
    ex = get(O_X) - r32(who + O_X); ez = get(O_Z) - r32(who + O_Z);
    put(O_STRIDE, divide(sar(FAR_LIMIT - far, 8) * PAL(0x5D55, 0x7000), 0x578) + PAL(0x42AA, 0x5000));
    push2(ex, ez);
    GO(0xE0);
}

/* Aim, side and spot. A side is a number off to the left or right of where it is; the spot is chosen from the track. */
void dodger_aims(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t i, v, x0, z0, x1, z1, mid_x, mid_z, spot;
    switch (at) {
    case 0x0E8: put(O_SIDE, pop()); GO(0x104);
    case 0x10C: aim_by(o, O_Z, O_AIM_Z); GO(0x140);
    case 0x148: aim_by(o, O_X, O_AIM_X); GO(0x17C);
    case 0x264: aim_by(o, O_Z, O_AIM_Z); GO(0x298);
    case 0x2A0: aim_by(o, O_X, O_AIM_X); GO(0x2D4);
    case 0x31C: aim_by(o, O_Z, O_AIM_Z); GO(0x350);
    case 0x358: aim_by(o, O_X, O_AIM_X); GO(0x38C);
    case 0x3E8: aim_by(o, O_Z, O_AIM_Z); GO(0x41C);
    case 0x424: aim_by(o, O_X, O_AIM_X); GO(0x458);
    case 0x184:
        if (get(O_SAVED)) DONE;
        push(divide(sar(r32(OWN(3)), 8) * 0x555, 0x578));
        w32(OWN(0), get(O_SIDE));
        GO(0x1E0);
    case 0x1E8:
        v = r32(R[S6] - 4);
        w32(OWN(2), r32(R[S6] - 8) + (0x71 - v));
        stack_moves(-2);
        GO(0x214);
    case 0x21C:
        if (pop()) w32(OWN(2), 0u - r32(OWN(2)));
        put(O_SIDE, r32(OWN(0)) + r32(OWN(2)));
        GO(0x25C);
    case 0x2DC:
        if (get(O_SAVED)) goto flip_back;
        v = 0u - r32(OWN(2));
        put(O_SIDE, r32(OWN(0)) + v);
        w32(OWN(2), v);
        GO(0x314);
    case 0x394:
        if (!get(O_SAVED)) goto choose;
flip_back:
        w32(OWN(6), get(O_SIDE)); w32(OWN(4), get(O_AIM_X)); w32(OWN(5), get(O_AIM_Z));
        put(O_SIDE, r32(OWN(0)) + sar(r32(OWN(2)), 1));
        GO(0x3E0);
    case 0x460:
        if (!get(O_SAVED)) { put(O_SIDE, r32(OWN(6))); put(O_AIM_X, r32(OWN(4))); put(O_AIM_Z, r32(OWN(5))); }
        DONE;
    choose:
        for (i = 0; i < 7; i++) w32(OWN(i), 0);
        stack_moves(7);
        piece_at(o, get(O_Z), &x0, &z0, &x1, &z1);
        w32(OWN(0), x0); w32(OWN(1), z0); w32(OWN(2), x1); w32(OWN(3), z1);
        mid_x = sar(x1 + x0, 1); mid_z = sar(z1 + z0, 1);
        w32(OWN(5), mid_x); w32(OWN(6), mid_z);
        spot = farther_spot(o, x0, z0, x1, z1, mid_x, mid_z);
        w32(OWN(4), spot);
        w32(OWN(7), spot);
        stack_moves(1);
        aim_at_spot(o, spot);
        w32(R[S6] - 4, get(O_AIM_X) - get(O_X));
        w32(R[S6], get(O_AIM_Z) - get(O_Z));
        stack_moves(1);
        GO(0x9BC);
    case 0x9C4:
        v = r32(TOP);
        put(O_SIDE, v); put(O_PAUSE, PAL(0x1E, 0x19));
        put(O_AIM_X, sar(get(O_AIM_X) + get(O_X), 1));
        put(O_AIM_Z, sar(get(O_AIM_Z) + get(O_Z), 1));
        stack_moves(-8);
        DONE;
    case 0xA18:
        put(O_SAVED, 0);
        if ((int32_t)get(O_TRACK_Z) < (int32_t)get(O_AIM_Z) || (int32_t)get(O_AIM_Z) < (int32_t)get(O_TRACK_Z + 12)) DONE;
        for (i = 0; i < 4; i++) w32(OWN(i), 0);
        stack_moves(4);
        v = get(O_AIM_Z);
        piece_at(o, v, &x0, &z0, &x1, &z1);
        w32(OWN(0), x0); w32(OWN(1), z0); w32(OWN(2), x1); w32(OWN(3), z1);
        /* Where the piece lies at the height of the aim; it only counts if the aim is within the margin of that */
        x0 = (divide(sar(v - z0, 8) * sar(x1 - x0, 8), sar(z1 - z0, 8)) << 8) + x0;
        w32(OWN(0), x0);
        if ((int32_t)(x0 + get(O_MARGIN)) < (int32_t)get(O_AIM_X) || (int32_t)get(O_AIM_X) < (int32_t)(x0 - get(O_MARGIN))) DONE;
        put(O_SAVED, 1);
        stack_moves(-4);
        DONE;
    }
    DONE;
}

/* It counts down a wait, and when that is over, or the script said so, goes for its aim: one step at a time, or all of it if
 * the aim is within a pace */
void dodger_walks(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0xE34:
        v = get(O_PAUSE);
        if ((int32_t)v <= 0) GO(0xE60);
        put(O_PAUSE, v - 1);
        goto go;
    case 0xE68:
        v = r32(TOP);
        put(O_FAR, v);
        stack_moves(-1);
        if ((int32_t)get(O_PAUSE) < 0 || (int32_t)v <= FAR_LIMIT) GO(0xEA8);
        __attribute__((fallthrough));
    case 0xEB0:
go:
        if (step_to_aim(o)) GO(0xF38);
        GO(0xFE4);
    case 0xF40:
        v = r32(TOP);
        put(O_FAR, v);
        stack_moves(-1);
        GO((int32_t)v > FAR_LIMIT ? 0xFD0 : 0xF70);
    case 0xF78:
        v = get(O_AIM_X) - get(O_X);
        put(O_STEP_X, v); put(O_SIZE_X, size_of(v));
        v = get(O_AIM_Z) - get(O_Z);
        put(O_STEP_Z, v); put(O_SIZE_Z, size_of(v));
        GO(0xFE4);
    case 0xFD8: GO(0xFE4);
    }
    DONE;
}

/* How big a step it takes along each axis, the larger one first, and the stepping itself; then its height */
void dodger_steps(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, along, across, size, flag, a;
    switch (at) {
    case 0xFEC:
        put(O_FACING, r32(TOP));
        w32(OWN(0), 0); w32(OWN(1), 0);
        stack_moves(1);
        put(O_SAVED, sar(get(O_STRIDE), 8));
        GO(0x1028);
    case 0x1030:
        w32(OWN(1), size_of(sar(get(O_SAVED) * r32(TOP), 4)));
        stack_moves(-1);
        GO(0x1068);
    case 0x1070:
        along = size_of(sar(get(O_SAVED) * r32(TOP), 4));
        across = get(O_SIZE_X); size = get(O_SIZE_Z);
        w32(OWN(0), along);
        stack_moves(-1);
        if ((int32_t)across < (int32_t)size) {
            /* the way along z is the longer: its step is the one that is cut to the size asked for in z */
            a = r32(OWN(1));
            if ((int32_t)a < (int32_t)size) {
                v = divide(sar(a, 8) * sar(get(O_STEP_X), 8), sar(size, 8)) << 8;
                put(O_STEP_X, v);
                put(O_STEP_Z, (int32_t)get(O_STEP_Z) >= 0 ? a : 0u - a);
                put(O_SIZE_X, size_of(v)); put(O_SIZE_Z, a);
            }
        } else if ((int32_t)along < (int32_t)across) {
            v = divide(sar(along, 8) * sar(get(O_STEP_Z), 8), sar(across, 8)) << 8;
            flag = (int32_t)get(O_STEP_X) >= 0;
            put(O_STEP_Z, v);
            put(O_STEP_X, flag ? along : 0u - along);
            put(O_SIZE_X, along); put(O_SIZE_Z, size_of(v));
        }
        put(O_X, get(O_X) + get(O_STEP_X));
        put(O_Z, get(O_Z) + get(O_STEP_Z));
        stack_moves(-2);
        if (get(O_BEAT)) { v = get(O_UP); put(O_SAVED, v); put(O_UP, v + LIFT); GO(0x1224); }
        goto onward;
    case 0x122C:
        flag = 0;
        if (get(O_NEAR)) flag = (int32_t)size_of(get(O_GROUND) - get(O_SAVED)) <= GROUND_NEAR;
        put(O_NEAR, flag);
        v = get(O_SAVED);
        put(O_UP, flag ? v + sar(get(O_GROUND) - v, 2) : v);
onward:
        push2(get(O_FACING), 0x1AAA);
        GO(0x12E0);
    case 0x12E8: put(O_ROUND, pop()); DONE;
    }
    DONE;
}
