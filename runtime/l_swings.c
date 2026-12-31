/* Things that hang about a point and swing round it: each follows the object that made it, turned by the angle it is given,
 * or flies off in a line from it (docs/11, "The code of the level files"). The piece is in four level files. Written by
 * hand from piece 02A77C8F13B54691. */
#include "disc.h"
#include "stretch.h"

enum { O_WHERE_FIXED = 0x9C, O_DISTANCE = 0xD8, O_WAYS = 0x134, O_BY = 0x13C, O_SHOWN = 0x120,
       G_X = 0x94, G_Y = 0x98, G_Z = 0x9C };

/* The difference of two angles, of 4,096 to the turn, within half a turn either way */
static inline uint32_t angle_diff(uint32_t a, uint32_t b) { return sar((a << 20) - (b << 20), 20); }

/* The place it aims at is what the game keeps as its fixed point */
static inline void aim_at_the_fixed_point(uint32_t o)
{
    const uint32_t g = r32(S_GAME);
    const uint32_t x = r32(g + G_X), y = r32(g + G_Y), z = r32(g + G_Z);
    put(O_WHERE_FIXED, x); put(O_WHERE_FIXED + 4, y); put(O_WHERE_FIXED + 8, z);
}

/* Begins at rest, grows to the size of a quarter and takes the kind of the one that made it; and swings on its angle */
void swing_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, who, diff, farther;
    switch (at) {
    case 0x000: put(O_TURN, 0); put(O_TURN + 4, 0); put(O_TURN + 8, 0); GO(0x020);
    case 0x028:
        who = get(O_FROM);
        put(O_SIZE + 8, 0x400); put(O_SIZE + 4, 0x400); put(O_SIZE, 0x400);
        put(0x118, r32(who + 0x118));
        __attribute__((fallthrough)); /* and to the fixed point */
    case 0x128:
        aim_at_the_fixed_point(o);
        GO(0x070);
    case 0x07C:
        who = get(O_FROM); v = r32(TOP);
        diff = 0x40 - angle_diff(r32(who + O_TURN + 4), v);
        put(O_DISTANCE, diff);
        stack_moves(-1);
        farther = r32(who + O_TURN + 8) + r32(who + O_BY);
        put(O_TURN + 8, (int32_t)size_of(diff) < 0x400 ? farther : 0u - farther);
        w32(R[S6], (diff & 0xFFF) >> 7 << 8 & 0xFFF);
        stack_moves(1);
        GO(0x120);
    case 0x150: GO(0x158);
    case 0x160: put(O_WAYS, pop()); put(0x118, 0x32); GO(0x180);
    }
}

/* How far from its owner it is, in the end: nearer than a limit it stays, then it is drawn in one of three sizes by distance.
 * Whether it is over is kept in a word that the script asks about */
void swing_ends(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, d, shown, g;
    switch (at) {
    case 0x188:
        v = pop(); g = r32(S_GAME);
        mem_w16(o + O_COLOUR, 0);
        put(O_DISTANCE, v);
        put(O_WHERE_FIXED, r32(g + G_X)); put(O_WHERE_FIXED + 4, r32(g + G_Y)); put(O_WHERE_FIXED + 8, r32(g + G_Z));
        put(O_WAIT, (int32_t)0xBB8000 < (int32_t)v);
        if (get(O_WAIT)) goto over;
        GO(0x1DC);
    case 0x1E4:
        v = pop();
        d = size_of(angle_diff(game(0xA4), v));
        put(O_HEADING, v);
        put(O_WAIT, (int32_t)0x271 < (int32_t)d);
        goto over;
    case 0x264: case 0x3D8: GO(0x180);
    case 0x2A0:
        /* near enough to be drawn the largest way */
        mem_w16(o + O_COLOUR, (uint32_t)((int32_t)(sar(get(O_DISTANCE) + 0xFF63C000u, 8) << 12) / 0x1F40));
        put(O_SHOWN, (get(O_SHOWN) & 0xFF00FFFFu) | 0x20000);
        goto picture;
    case 0x318: put(O_SHOWN, get(O_SHOWN) & 0xFF00FFFFu); goto picture;
    case 0x348: put(O_SHOWN, (get(O_SHOWN) & 0xFF00FFFFu) | 0x10000); goto picture;
    }
over:
    if (get(O_WAIT)) { put(0xE8, 0); GO(0x25C); }
    if ((int32_t)0x9C4000 < (int32_t)get(O_DISTANCE)) GO(0x298);
    if ((int32_t)0x1F4000 < (int32_t)get(O_DISTANCE)) GO(0x310);
    GO(0x340);
picture:
    shown = ((get(O_HEADING) + get(O_WAYS)) & 0xFFF) / 0x16;
    push(0xB300 - ((shown % 0xB4) << 8));
    put(O_TURN + 4, game(0xA4));
    GO(0x3D0);
}

/* One that goes off from the fixed point at the speeds it is given, until it has gone a time, and keeps a flag of its own */
void swing_goes_off(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x3EC: put(0x118, 0u - 0x3C); GO(0x3FC);
    case 0x404: w32(TOP, 0x399 + r32(TOP)); GO(0x41C);
    case 0x42C: mem_w16(o + 0x34, 0xFF); mem_w16(o + 0x36, 0xFF); mem_w16(o + 0x38, 0xFF); GO(0x444);
    case 0x450: put(O_SPEED, r32(ARG(3)) + pop()); GO(0x474);
    case 0x47C: put(O_SPEED + 4, r32(ARG(2)) + pop()); GO(0x4A0);
    case 0x4A8:
        v = r32(ARG(1)) + r32(TOP);
        w32(TOP, get(O_SINCE)); put(O_SPEED + 8, v);
        push2(get(O_CARRIED), 0);
        GO(0x4E8);
    case 0x4F0: put(O_CARRIED, get(O_WAIT)); GO(0x504);
    case 0x50C:
        put(O_WHERE_FIXED, get(O_AT) + get(O_SPEED));
        put(O_WHERE_FIXED + 4, get(O_AT + 4) + get(O_SPEED + 4));
        put(O_WHERE_FIXED + 8, get(O_AT + 8) + get(O_SPEED + 8));
        GO(0x550);
    case 0x558: put(0xE8, 0); GO(0x568);
    case 0x570: {
        const uint32_t x = get(O_AT) + get(O_SPEED), y = get(O_AT + 4) + get(O_SPEED + 4), z = get(O_AT + 8) + get(O_SPEED + 8);
        v = get(O_SINCE) - r32(OWN(0));
        put(O_AT, x); put(O_AT + 4, y); put(O_AT + 8, z);
        if ((int32_t)v < PAL(0xF, 0xC)) { push2(get(O_CARRIED), 0); GO(0x4E8); }
        stack_moves(-1);
        DONE;
    }
    }
}

/* One that begins beside its place, as large as what made it says, and takes the size again each picture as it grows */
void swing_gets_its_size(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0xF84) {
        put(O_SIZE, 0x51B); put(O_SIZE + 4, 0x103); put(O_SIZE + 8, 0x1000);
        put(O_AT, get(O_AT) + 0x4400);
        put(O_SHOWN, (get(O_SHOWN) & 0xFFFFFF00u) | 6);
    }
    put(O_SIZE, (uint32_t)((int32_t)(r32(get(0x54) + 0xE4) * 0x51Bu) / 0x6400));
    GO(0xFFC);
}
