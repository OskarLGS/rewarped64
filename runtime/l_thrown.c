/* Things sent off by another object: they find out whether what sent them holds something, are given a speed from the
 * script's arguments and a start from their sender, move by that speed each picture, and fade their colour when they have
 * got far from the sender's height (docs/11, "The code of the level files"). The piece is in one level file. Written by hand
 * from piece 4C5EDD10BF711986. */
#include "disc.h"
#include "stretch.h"

enum { T_SENDER = 0x50, T_HELD = 0x13C, T_HELD_FLAGS = 0x100, HOLDS_SOMETHING = 0x100000,
       T_TIME = 0x118, T_PART = 0x5C, T_CARRIES = 0x58, T_APART = 0x150, T_GOAL = 0x9C, T_ANCHOR = 0x54,
       G_LOAD = 0x248, FAR_APART = 0x1F4000 };

/* What the sender holds, and whether it holds it in the way that sets this one on its path; the script is told by where it
 * goes on */
static inline void asks_what_is_held(uint32_t o)
{
    const uint32_t held = r32(r32(o + T_SENDER) + T_HELD);
    uint32_t way = 0;
    put(0xD8, 0); put(T_PART, held);
    if (held) way = r32(held + T_HELD_FLAGS) & HOLDS_SOMETHING;
    put(O_WAIT, way);
}

/* When the game is loaded past 0x500 the first argument is doubled; a short time is set, and the colour word gets its low
 * byte made 5 */
static inline void sets_its_time(uint32_t o)
{
    if ((int32_t)game(G_LOAD) >= 0x500) w32(ARG(1), r32(ARG(1)) << 1);
    put(T_TIME, 0u - 0x3C);
    put(O_KIND, (get(O_KIND) & 0xFFFFFF00u) | 5);
}

/* The script is asked what to do about its colour, unless that is already whole (at 0x1000); a stretch that calls this
 * has nothing more to do */
static inline void colour_asked_for_unless_whole(uint32_t o, uint32_t base)
{
    if (i16(o + O_COLOUR) == 0x1000) DONE;
    push2(get(T_CARRIES), sar(r32(ARG(1)), 8));
    GO(0x1FC);
}

/* The sender decides which of two ways the script goes on */
void thrown_asks(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x00: GO(0x08);
    case 0x10: asks_what_is_held(o); if (!get(O_WAIT)) GO(0x88); GO(0x70);
    case 0x78: case 0x90: sets_its_time(o); GO(0xE8);
    }
    DONE;
}

/* A number the script gave is scaled: a little more than itself, and by 75 out of 256 */
void thrown_scales(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    w32(TOP, sar((0xE66 + r32(TOP)) * 0x4B, 8));
    GO(0x118);
}

/* Its speed is the three it was given, its goal is where those take it from here (a thirty-second part of each) */
void thrown_gets_a_speed(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t x = r32(ARG(4)), y = r32(ARG(3)), z = r32(ARG(2));
    (void)at;
    put(O_SPEED, x); put(O_SPEED + 4, y); put(O_SPEED + 8, z);
    put(T_GOAL, get(O_AT) + sar(x, 5)); put(T_GOAL + 4, get(O_AT + 4) + sar(y, 5)); put(T_GOAL + 8, get(O_AT + 8) + sar(z, 5));
    GO(0x188);
}

/* The turn and the tilt come from the script and from the sender; what it carries is told to the script with the argument,
 * a 256th of it */
void thrown_takes_turns(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x190: {
        const uint32_t turn = r32(TOP), tilt = r32(get(T_SENDER) + O_TURN + 8);
        put(O_TURN + 4, turn); put(O_TURN + 8, tilt);
        stack_moves(-1);
        GO(0x1B8);
    }
    case 0x1C0: put(O_TURN, pop()); push2(get(T_CARRIES), sar(r32(ARG(1)), 8)); GO(0x1FC);
    case 0x204: put(T_CARRIES, get(O_WAIT)); GO(0x218);
    }
    DONE;
}

/* Each picture it goes on by its speed; if it has got far from the one it keeps by, along the third axis, the colour is
 * asked for again, by the answer that comes next */
void thrown_moves(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t x, y, z, apart;
    if (at == 0x2E8) {
        mem_w16(o + O_COLOUR, pop());
        colour_asked_for_unless_whole(o, base);
        return;
    }
    x = get(O_AT) + in_a_picture(get(O_SPEED));
    y = get(O_AT + 4) + in_a_picture(get(O_SPEED + 4));
    z = get(O_AT + 8) + in_a_picture(get(O_SPEED + 8));
    apart = size_of(z - r32(get(T_ANCHOR) + O_AT + 8));
    put(O_AT, x); put(O_AT + 4, y); put(O_AT + 8, z); put(T_APART, apart);
    if ((int32_t)FAR_APART < (int32_t)apart) {
        push3((uint32_t)i16(o + O_COLOUR), 0x1000, PAL(0x1C7, 0x222));
        GO(0x2E0);
    }
    colour_asked_for_unless_whole(o, base);
}
