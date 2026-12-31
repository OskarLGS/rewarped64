/* Things that trail behind the object that made them: they take its pace, drift to the side while it is near, and ease their
 * own speed, drift and turn back to nothing (docs/11, "The code of the level files"). Written by hand from piece
 * FB9537B3A81DA415. */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    T_OWNER = 0x54, T_SPEED = 0x140, T_SIDE = 0x144, T_SPIN = 0x148, T_WAY = 0x70, T_WAY_FROM = 0x74,
    T_KIND = 0x15C, T_DISTANCE = 0x14C, T_PACE = 0xD8, T_DRIFT = 0xA0, T_FACING = 0xA4,
    IS_ASKED = 0x20
};

/* Every way through ends by easing what moves it: its speed and its side speed give way by a fifteenth, a side speed that
 * crossed over loses half, its turn halves and is let go under two; and the speed is the turn it shows */
static void ease_and_end(uint32_t o)
{
    if (get(T_SPEED) | get(T_SIDE)) {
        const uint32_t speed = get(T_SPEED), side = get(T_SIDE) - divide(speed, PAL(0xF, 0xC)), second = speed + side;
        uint32_t spin, way, half;
        w32(OWN(0), speed);
        stack_moves(1);
        put(T_SPEED, second); put(T_SIDE, side);
        if ((int32_t)r32(OWN(0)) >= 0) { if ((int32_t)second < 1) put(T_SIDE, side - sar(side, 1)); }
        else if ((int32_t)second >= 0) put(T_SIDE, side - sar(side, 1));
        spin = get(T_SPIN);
        way = get(T_WAY) + spin;
        half = sar(spin, 1);
        put(T_WAY_FROM, way + 0x400); put(T_WAY, way); put(T_SPIN, half);
        stack_moves(-1);
        if ((int32_t)size_of(half) < 2) put(T_SPIN, 0);
    }
    put(O_TURN, get(T_SPEED));
}
static void nothing_to_ask(uint32_t o)
{
    stack_moves(-2);
    ease_and_end(o);
}

/* The kind that was given says where the script goes on: 1 and 2 ask something first, any other has nothing */
void trailer_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t kind;
    switch (at) {
    case 0x00:
        if (get(O_IS) & IS_ASKED) { put(T_SPEED, 0); put(T_SIDE, 0); put(T_SPIN, 0); put(O_TURN, 0); }
        w32(OWN(0), get(T_KIND));
        stack_moves(1);
        kind = r32(OWN(0));
        if (kind == 1) GO(0x6C);
        if (kind == 2) GO(0x94);
        stack_moves(-1);
        GO(0xB0);
    case 0x74: case 0x9C: stack_moves(-1); GO(0xB0);
    }
    DONE;
}

/* The distance and the owner's pace are given, then how far round the owner is turned (a size at the stretch's top) and
 * how far, in height, it is from the owner; the owner within reach is asked about */
void trailer_asks(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0xB8: {
        const uint32_t v = r32(TOP);
        w32(TOP, (int32_t)v >= 0x3E8000);
        put(T_DISTANCE, v);
        GO(0xDC);
    }
    case 0xE4:
        if ((int32_t)get(T_DISTANCE) > 0x96000) { ease_and_end(o); DONE; }
        GO(0x10C);
    case 0x114: {
        const uint32_t v = r32(TOP);
        put(T_FACING, v); put(T_PACE, r32(get(T_OWNER) + 0x104));
        stack_moves(-1);
        GO(0x13C);
    }
    case 0x144: {
        const uint32_t given = r32(TOP), apart = size_of(sar((given << 20) - (get(T_WAY) << 20), 20));
        w32(OWN(0), apart); w32(OWN(1), 0);
        stack_moves(1);
        w32(OWN(1), ((int32_t)apart < 0x155 || 0x6AA < (int32_t)apart) ? 0x46000 : 0x2A800);
        GO(0x1C8);
    }
    case 0x1D0: {
        const uint32_t reach = r32(OWN(1)), v = r32(TOP), here = get(O_AT + 4);
        uint32_t theirs;
        put(O_WAIT, (int32_t)v < (int32_t)reach);
        stack_moves(-1);
        if ((int32_t)v < (int32_t)reach) {
            theirs = r32(get(T_OWNER) + O_AT + 4);
            put(O_WAIT, (int32_t)theirs < (int32_t)(here + 0x32000));
            if ((int32_t)theirs < (int32_t)(here + 0x32000)) {
                put(O_WAIT, (int32_t)(here - 0x32000) < (int32_t)theirs);
                if ((int32_t)(here - 0x32000) < (int32_t)theirs) {
                    w32(R[S6] + 4, 0); w32(R[S6], reach);
                    stack_moves(2);
                    GO(0x260);
                }
            }
        }
        put(O_WAIT, 0);
        nothing_to_ask(o);
        DONE;
    }
    }
    DONE;
}

/* The answer from the script says whether the owner was within reach; if it was, its pace is held between two limits and,
 * by its size, either another question is asked (a pace above 0x64000) or the object is made to drift by it */
void trailer_drifts(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x268: {
        uint32_t pace;
        const uint32_t asked = get(O_WAIT);
        put(O_WAIT, asked);
        if (!asked) { nothing_to_ask(o); DONE; }
        pace = get(T_PACE);
        if (0x12C000 < (int32_t)pace) put(T_PACE, 0x12C000);
        pace = get(T_PACE);
        if (!(0x19000 < (int32_t)pace)) { nothing_to_ask(o); DONE; }
        if ((int32_t)pace >= 0x64000) GO(0x2E4);
        goto drifts;
    }
    case 0x2F0: drifts: {
        const uint32_t pace = get(T_PACE), side = get(T_SIDE) + divide(pace * PAL(0x1A, 0x1F), 0x12C000), drift = divide(pace * PAL(0x44, 0x51), 0x12C000);
        const uint32_t facing = sar((get(T_FACING) << 20) - (get(T_WAY_FROM) << 20), 20);
        const uint32_t bent = ((int32_t)facing < 0 ? (int32_t)facing >= -0x400 : 0) | (0x400 < (int32_t)facing);
        put(T_KIND, 0); put(T_SIDE, side); put(T_DRIFT, drift); put(T_FACING, facing);
        if (bent) put(T_DRIFT, 0u - drift);
        put(T_SPIN, get(T_SPIN) + get(T_DRIFT));
        nothing_to_ask(o);
        DONE;
    }
    }
    DONE;
}
