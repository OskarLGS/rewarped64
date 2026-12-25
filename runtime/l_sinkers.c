/* Things that are set up from what the script gives them (a height to reach, a size, a picture) and then go down by a
 * fixed amount each picture until their own height has come below it (docs/11, "The code of the level files"). The piece is
 * in two level files. Written by hand from piece 3A9A7706033480DA. */
#include "stretch.h"

enum { S_GOAL = 0xFC, S_HEIGHT = 0x64, S_TIME = 0x118, S_DROP = 0x88, S_FLAGS_ASKED = 0x4060, S_SHOWN = 0xEC,
       S_IS = 0xA8, ON_THE_GROUND = 0x1, SHOWN_BIG = 0x100, SIZE_ADDED = 0x199, SIZE_Z = 0x1000,
       DROP_PER_STEP = -0x1F4000 };

/* The height to reach is the argument at hand; it begins unturned, with half a second ahead of it (thirty pictures) */
static inline void begins_at(uint32_t o, uint32_t goal)
{
    put(S_GOAL, goal); put(O_TURN, 0); put(O_TURN + 4, 0); put(O_TURN + 8, 0); put(S_TIME, 0x1E);
}

/* In both ways the script says which argument is the goal, or that there is none, by -0x100: then it goes on without one */
void sinker_starts(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x000: if (r32(ARG(4)) != 0u - O_NEVER) GO(0x24); __attribute__((fallthrough));
    case 0x02C: begins_at(o, r32(ARG(3))); GO(0x5C);
    case 0x174: if (r32(ARG(2)) != 0u - O_NEVER) GO(0x198); __attribute__((fallthrough));
    case 0x1A0: begins_at(o, r32(ARG(1))); GO(0x1D0);
    }
    DONE;
}

/* The size comes from the top of the stack, and a little more; the third scale is whole. One of these takes the picture
 * from an argument, the other what to do from a number */
void sinker_sized(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t size = SIZE_ADDED + r32(TOP);
    put(O_SIZE + 8, SIZE_Z); put(O_SIZE + 4, size); put(O_SIZE, size);
    if (at == 0x064) { put(O_HEADING, r32(ARG(2))); stack_moves(-1); GO(0x98); }
    put(O_DOES, 0x40); stack_moves(-1);
    GO(0x20C);
}

/* If the script gave a number, a distance above a start is made of it; either way the thing is asked to be done each
 * picture, in the way of its flags */
void sinker_may_drop(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0x0A4) {
        if (!r32(ARG(1))) { put(O_DOES, S_FLAGS_ASKED); GO(0xF0); }
        GO(0xBC);
    }
    put(S_DROP, 0xC8000 + pop());
    put(O_DOES, S_FLAGS_ASKED);
    GO(0xF0);
}

/* The drop grows by a fixed amount for each picture */
static inline void goes_down(uint32_t o)
{
    put(S_DROP, get(S_DROP) + in_a_picture(DROP_PER_STEP));
}

/* Whether it shows big is what the script says; from 0x218 it also goes down once at once */
void sinker_shows(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    put(S_SHOWN, pop() ? SHOWN_BIG : 0);
    if (at == 0x0FC) GO(0x134);
    goes_down(o);
    GO(0x278);
}

/* The run is over while it is on the ground and its drop is negative; else the script goes on */
void sinker_waits(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if ((get(S_IS) & ON_THE_GROUND) && (int32_t)get(S_DROP) < 0) DONE;
    GO(0x134);
}

/* Down by the drop each picture until its own height is lower than the height to reach */
void sinker_goes_down(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (!((int32_t)get(S_GOAL) < (int32_t)get(S_HEIGHT))) DONE;
    goes_down(o);
    GO(0x278);
}
