/* Things that follow a cycle of the clock of their own length and start (docs/11, "The code of the level files"): where they
 * are in it, if that is a place inside the cycle, becomes a share of a limit they hold. Written by hand from piece
 * 21E67C6FC2894553; it is in two level files. */
#include "stretch.h"
#include "stretch_divide.h"

enum { Y_STEPS = 0x148, Y_START = 0x14C, Y_LIMIT = 0xF8, Y_TURNING = 0x90, Y_FLOW = 0xF4, Y_SET = 0x20, Y_ON_THE_GROUND = 0x10 };

/* The first thing is, once, to be set up: the turning is given its rate, its flags a pair of bits, and one bit of what
 * happened to it let go. Then where it is in its cycle: the picture count and the start taken round the steps. If that is
 * a place inside the cycle (not before it, not past its steps, and the steps above nothing) the script is asked for a
 * share of the limit, less 0x100, by that place over the steps; either way the three words of the run are given back */
void cycle_run_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t steps, place;
    (void)at;
    if (get(O_IS) & Y_SET) {
        put(Y_TURNING, 0x800);
        put(O_DOES, get(O_DOES) | 0x20000001u);
        put(O_IS, get(O_IS) & ~(uint32_t)Y_ON_THE_GROUND);
    }
    w32(OWN(0), get(Y_STEPS));
    stack_moves(1);
    place = remainder_of(r32(S_PICTURE) + get(Y_START), get(Y_STEPS));
    w32(OWN(1), place); w32(OWN(2), 0);
    stack_moves(2);
    steps = get(Y_STEPS);
    if ((int32_t)steps > 0 && (int32_t)place >= 0 && !((int32_t)steps < (int32_t)place)) {
        w32(OWN(2), place);
        w32(OWN(3), divide(place * (get(Y_LIMIT) - 0x100), steps));
        stack_moves(1);
        GO(0x110);
    }
    stack_moves(-3);
    GO(0x138);
}

/* The share that the script worked out is where its flow goes; the three words are given back */
void cycle_run_ends(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = r32(OWN(3));
    (void)at;
    stack_moves(-1);
    put(Y_FLOW, v);
    stack_moves(-3);
    GO(0x138);
}

/* A height of its own is taken from the stack, which is left with 0x6400 in its place */
void cycle_run_height(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = r32(TOP);
    (void)at;
    w32(TOP, 0x6400);
    put(O_AT + 4, v);
    GO(0x158);
}
