/* Things that move by a place in a cycle of pictures of two halves and a series of bands: in the middle of it, the place
 * blends between two places it was given, ahead of a call out (with a fixed list of what to ask for from flags it was
 * given as arguments); out of it, it keeps to the last of those; and, in between, its pace along a path is kept to a limit and
 * bounced by a sign. Written by hand from piece 60225673F70A861C, in three level files (docs/11, "The code of the level
 * files"). */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    F_STEP_IN = 0xE4, F_CYCLE = 0x144, F_SECOND_HALF = 0x114, F_BAND = 0xEC, F_OUT = 0x140, F_LOOK = 0x94,
    F_BLEND = 0xD8, F_FROM_X = 0x15C, F_FROM_Y = 0x160, F_FROM_Z = 0x164, F_TO_X = 0x150, F_TO_Y = 0x154, F_TO_Z = 0x158,
    F_FLAG_OF_ONE = 0x148, F_FLAG_OF_TWO = 0x14C, F_SHAKE = 0xF4, F_SHAKE_LEN = 0xF8, F_KEPT = 0x170, F_LIMIT = 0x138,
    F_SIGN = 0x168, F_MAKES = 0x16C, F_DRIFT_X = 0x9C, F_DRIFT_Y = 0xA0, F_DRIFT_Z = 0xA4, F_TURN_TO = 0x118,
    G_FAR = 0x9C
};

static inline uint32_t is_less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
static inline void push_one(uint32_t v) { w32(R[S6], v); stack_moves(1); }
static inline void push_pair(uint32_t low, uint32_t high) { w32(R[S6] + 4, high); w32(R[S6], low); stack_moves(2); }
static inline uint32_t bit_of(uint32_t n)
{
    return (int32_t)n >= 0 ? 1u << (n & 31) : 1u >> ((0u - n) & 31);
}
/* The top of the stack made a little different from itself: its sum with a number, a sixty-fourth, at a quarter of a step */
static inline void make_it_vary(void) { w32(R[S6] - 4, sar((0xE66 + r32(R[S6] - 4)) << 6, 8)); }
/* Where it is in a cycle of 0xF6 pictures with a start of its own, in two halves */
static inline void place_in_cycle(uint32_t o)
{
    const uint32_t v = remainder_of(r32(S_PICTURE) + get(F_STEP_IN), PAL(0xF6, 0xCC));
    put(F_CYCLE, v); put(F_SECOND_HALF, 0);
    if (!is_less(v, PAL(0x7B, 0x66))) { put(F_CYCLE, v - PAL(0x7B, 0x66)); put(F_SECOND_HALF, 1); }
}
/* The look it is given at the end of the bands, with a full scale */
static inline void ends_the_bands(uint32_t o, uint32_t base)
{
    push_pair(get(F_LOOK), 0x1000);
    GO(0x554);
}
static inline void asks_for(uint32_t y, uint32_t base, uint32_t then)
{
    w32(R[S6] + 0x0C, 0x19000); w32(R[S6] + 0x08, 0x200); w32(R[S6] + 0x04, y); w32(R[S6], 0xFFFFFF00u);
    stack_moves(4);
    GO(then);
}

/* The bands of the cycle: by where it is in the cycle, it either goes about its way, blends towards the places it holds, or
 * calls out for what the flags it was given ask for */
static void from_the_cycle(uint32_t o, uint32_t base)
{
    uint32_t t, share, x, y, z, flags;
    place_in_cycle(o);
    t = remainder_of(get(F_CYCLE), PAL(0x29, 0x22)) << 8;
    put(F_BAND, t);
    if (!is_less(t, PAL(0xB00, 0x900)) && is_less(t, PAL(0xF01, 0xC01))) {
        if (get(F_OUT) != 0) { put(F_OUT, 0); GO(0x2C0); }
        ends_the_bands(o, base);
        return;
    }
    if (!(!is_less(t, PAL(0x1000, 0xD00)) && is_less(t, PAL(0x1901, 0x1501)))) {
        put(F_OUT, 1);
        ends_the_bands(o, base);
        return;
    }
    share = divide((sar(t, 8) - PAL(0x10, 0xD)) << 8, PAL(9, 8));
    x = get(F_FROM_X) + sar((get(F_TO_X) - get(F_FROM_X)) * share, 8);
    y = get(F_FROM_Y) + sar((get(F_TO_Y) - get(F_FROM_Y)) * share, 8);
    z = get(F_FROM_Z) + sar((get(F_TO_Z) - get(F_FROM_Z)) * share, 8);
    put(0x68, z); put(F_BLEND, share); put(0x60, x); put(0x64, y);
    flags = r32(ARG(8));
    if (t == PAL(0x1000, 0xD00)) {
        if (bit_of(get(F_FLAG_OF_ONE)) & flags) { asks_for(y, base, 0x3E4); return; }
        ends_the_bands(o, base);
        return;
    }
    if (t == PAL(0x1900, 0x1500)) {
        if (bit_of(get(F_FLAG_OF_TWO)) & flags) { asks_for(y, base, 0x494); return; }
        GO(0x4E0);
    }
    ends_the_bands(o, base);
}

/* How far it is from the game's far mark decides what it is told to do, and who it asks */
static void limits(uint32_t o, uint32_t base)
{
    const uint32_t d = game(G_FAR) - get(0x68);
    put(F_BLEND, d);
    if (!is_less(d, r32(ARG(3)))) put(F_TURN_TO, !is_less(d, r32(ARG(1))) ? r32(ARG(2)) : r32(ARG(4)));
    else put(F_TURN_TO, r32(ARG(5)));
    push_one(0x6400);
    GO(0x160);
}

/* The start: how many it has, how fast it goes through the cycle and what it is told to do */
void wobbler_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x000:
        v = sar(r32(ARG(10)) * PAL(0xF6, 0xCC), 8);
        put(F_LIMIT, r32(ARG(9))); put(F_MAKES, r32(ARG(6))); put(F_STEP_IN, v);
        if (!is_less(v, PAL(0xF6, 0xCC))) put(F_STEP_IN, PAL(0xF5, 0xCB));
        put(O_DOES, 0x10);
        GO(0x054);
    case 0x05C:
        place_in_cycle(o);
        GO(0x0A8);
    case 0x0B4:
        put(F_KEPT, r32(R[S6] - 4));
        stack_moves(-1);
        limits(o, base);
        return;
    case 0x580: limits(o, base); return;
    case 0x16C:
        if (get(F_MAKES) != 0) { push_one(0x6400); GO(0x194); }
        /* fall through */
    case 0x19C:
        v = get(F_KEPT) - 1;
        put(F_KEPT, v);
        if (!is_less(v, 1)) { from_the_cycle(o, base); return; }
        GO(0x1C0);
    case 0x1C8:
        put(F_KEPT, r32(R[S6] - 4) + PAL(6, 5));
        stack_moves(-1);
        GO(0x1E8);
    case 0x1F0: make_it_vary(); GO(0x210);
    }
    DONE;
}

/* What comes back from the calls the bands made */
void wobbler_bands(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x220: from_the_cycle(o, base); return;
    case 0x2C8: case 0x420: case 0x4D0: case 0x518: ends_the_bands(o, base); return;
    case 0x3F0: make_it_vary(); GO(0x410);
    case 0x4A0: make_it_vary(); GO(0x4C0);
    case 0x4E8: make_it_vary(); GO(0x508);
    case 0x55C:
        put(0x70, r32(R[S6] - 4));
        stack_moves(-1);
        GO(0x578);
    }
    DONE;
}

/* The pace along the path: the place's share is kept to its limit and bounced by a sign */
void wobbler_steps(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, length;
    switch (at) {
    case 0x684:
        for (v = 0; v < 7; v++) w32(OWN(v), 0);
        stack_moves(7);
        a = get(F_FLAG_OF_TWO) << 8;
        put(F_SHAKE, a);
        if (!is_less(a, get(F_SHAKE_LEN))) put(F_SHAKE, get(F_SHAKE_LEN) - 1);
        GO(0x700);
    case 0x708:
        w32(OWN(2), get(F_DRIFT_X)); w32(OWN(3), get(F_DRIFT_Z));
        a = get(F_FLAG_OF_TWO);
        put(F_FLAG_OF_ONE, a);
        if (get(F_SECOND_HALF)) {
            put(F_FLAG_OF_TWO, a - 1);
            if (is_less(a - 1, 0)) put(F_FLAG_OF_TWO, 1);
        } else {
            put(F_FLAG_OF_TWO, a + 1);
            if (is_less(3, a + 1)) put(F_FLAG_OF_TWO, 2);
        }
        put(F_FROM_X, get(F_TO_X)); put(F_FROM_Y, get(F_TO_Y)); put(F_FROM_Z, get(F_TO_Z));
        length = get(F_FLAG_OF_TWO) << 8;
        put(F_SHAKE, length);
        if (!is_less(length, get(F_SHAKE_LEN))) put(F_SHAKE, get(F_SHAKE_LEN) - 1);
        GO(0x7C4);
    case 0x7CC:
        {
            const uint32_t x = get(F_DRIFT_X), y = get(F_DRIFT_Y), z = get(F_DRIFT_Z);
            push_pair(x - r32(OWN(2)), z - r32(OWN(3)));
            put(F_TO_X, x); put(F_TO_Y, y); put(F_TO_Z, z);
        }
        GO(0x814);
    case 0x81C:
        {
            const uint32_t pace = r32(R[S6] - 4), who = get(0x54);
            const uint32_t dx = sar(r32(who + 0x60) - get(F_TO_X), 8), dz = sar(r32(who + 0x68) - get(F_TO_Z), 8);
            w32(R[S6] - 4, 0u - pace);
            w32(OWN(6), pace); w32(OWN(2), dx); w32(OWN(3), dz);
        }
        GO(0x86C);
    case 0x874: push_one(0u - r32(OWN(6))); GO(0x894);
    }
    DONE;
}

/* The pace along the path: kept to the limit, and the sign changed at each other turn of the cycle */
void wobbler_pulls(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, c, limit, kept;
    switch (at) {
    case 0x89C:
        a = sar(r32(OWN(3)) * r32(OWN(5)) + r32(OWN(2)) * r32(OWN(4)), 4);
        limit = get(F_LIMIT);
        w32(OWN(0), a);
        if (is_less(limit, size_of(a))) w32(OWN(0), (int32_t)a >= 0 ? limit : 0u - limit);
        if (is_less(get(F_FLAG_OF_ONE), get(F_FLAG_OF_TWO))) {
            kept = 0u - get(F_SIGN);
            w32(OWN(0), kept);
        } else {
            kept = r32(OWN(0));
            put(F_SIGN, kept);
        }
        w32(OWN(2), sar(kept, 8));
        GO(0x964);
    case 0x96C:
        v = r32(R[S6] - 4);
        w32(OWN(1), sar(0u - r32(OWN(2)) * v, 4));
        stack_moves(-1);
        GO(0x99C);
    case 0x9A4:
        v = r32(R[S6] - 4);
        a = get(F_TO_X) + sar(r32(OWN(2)) * v, 4);
        b = get(F_TO_Z) + r32(OWN(1));
        c = get(F_FROM_X);
        w32(R[S6] - 0x1C, b - get(F_FROM_Z)); w32(R[S6] - 0x20, a - c);
        put(F_TO_X, a); put(F_TO_Z, b);
        stack_moves(-6);
        GO(0xA10);
    case 0xA18:
        put(F_LOOK, r32(R[S6] - 4));
        stack_moves(-1);
        DONE;
    }
    DONE;
}
