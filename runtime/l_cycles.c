/* Things that go round on a cycle of the clock: each has a length of cycle and a place in it, turns once round in that
 * time and moves by a wave of the same length; the piece also holds a few small jobs that go with them: a height taken from
 * the script's stack, a tilt that follows the hero's way, and what the script is given back for its next question (docs/11,
 * "The code of the level files"). The piece is in four level files. Written by hand from piece 7167359D2C9AB569. */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    O_CYCLE = 0x178, O_PLACE_IN_CYCLE = 0x17C,              /* how long its cycle is, and where in it it starts */
    O_WAVE_LENGTH = 0x140, O_WAVE_AT = 0x144, O_WAVE_SIZE = 0x148, O_WAVE_NOW = 0xF4, O_CYCLE_HALF = 0xF8,
    O_REMEMBERED = 0x9C,                                     /* three words: where it stood when it last was on the ground */
    O_LEAN = O_PITCH, O_TILT = O_TURN + 8, O_HEIGHT = O_AT + 4,
    IS_ON_THE_GROUND = 0x20, IS_ABOVE = 0x1000, IS_PAST_HALF = 0x4, IS_FIRST = 0x1,
    G_ANGLE = 0xA4
};

/* On the ground it keeps its place; it turns once round in a cycle, backwards; and the script is handed two zeros */
void cycle_turns(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t length, in_cycle;
    (void)at;
    if (get(O_IS) & IS_ON_THE_GROUND) { put(O_REMEMBERED, get(O_AT)); put(O_REMEMBERED + 4, get(O_AT + 4)); put(O_REMEMBERED + 8, get(O_AT + 8)); }
#ifdef R64_EUR /* the lengths are written for 30 pictures a second, and this disc shows 20 of those */
    if (get(O_IS) & IS_ON_THE_GROUND) {
        const uint32_t cycle = divide(get(O_CYCLE) * 2000, 3000), place = divide(get(O_PLACE_IN_CYCLE) * 2000, 3000);
        put(O_CYCLE, cycle); put(O_PLACE_IN_CYCLE, place);
    }
#endif
    length = get(O_CYCLE);
    in_cycle = remainder_of(r32(S_PICTURE) + get(O_PLACE_IN_CYCLE), length);
    push2(0, 0);
    put(O_HEADING, divide(in_cycle * (0u - 0x1000), length));
    GO(0x08C);
}

/* Its height is what the script left on the stack plus a rise, and what it leaves there in its place is whether it is
 * above, if something stands on it, else nothing. Two stretches of the same code */
void height_from_the_stack(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t rise = r32(TOP) + 0xBC00, above = get(O_IS) & IS_ABOVE;
    w32(TOP, get(O_CARRIED) ? above : 0);
    put(O_HEIGHT, rise);
    GO(at == 0x098 ? 0x0D8 : 0x2D8);
}

/* A wave of its own, up and down once in a length. On the ground its length, step and starting place are made from the cycle's;
 * where the clock puts it in the wave goes in the object's frame, and its distance from the middle, scaled, is the size
 * of the wave now. The second stretch marks it when it is past the middle */
/* How long the wave is, in pictures */
static inline uint32_t in_pictures(uint32_t length) { return PAL(length, divide(length * 25, 30)); }
void cycle_wave(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t length, from_middle;
    if (at == 0x24C) {
        if (!((int32_t)r32(OWN(0)) < (int32_t)sar(in_pictures(get(O_WAVE_LENGTH)), 1))) put(O_IS, get(O_IS) | IS_PAST_HALF);
        stack_moves(-1);
        GO(0x290);
    }
    if (get(O_IS) & IS_ON_THE_GROUND) {
        const uint32_t cycle = PAL(get(O_CYCLE), divide(get(O_CYCLE) * 2000, 3000)), more = cycle + 1;
        put(O_WAVE_SIZE, divide(get(O_CYCLE_HALF) << 1, more));
        put(O_WAVE_AT, sar(get(O_PLACE_IN_CYCLE) * more, 16));
        put(O_WAVE_LENGTH, cycle);
    }
    length = in_pictures(get(O_WAVE_LENGTH));
    w32(OWN(0), remainder_of(r32(S_PICTURE) + get(O_WAVE_AT), length));
    stack_moves(1);
    from_middle = r32(OWN(0)) - sar(in_pictures(get(O_WAVE_LENGTH)), 1);
    put(O_WAVE_NOW, size_of(from_middle * get(O_WAVE_SIZE)));
    GO(0x244);
}

/* On the ground its lean starts at 0x1000. It leans one way or the other by whether its place in the cycle lies within a
 * quarter turn of the hero's way, moved on by a quarter, and what it leans by tilts it for each picture */
void tilt_by_the_hero(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t apart, lean;
    (void)at;
    if (get(O_IS) & IS_ON_THE_GROUND) put(O_LEAN, 0x1000);
    apart = size_of(sar((get(O_PLACE_IN_CYCLE) << 20) - ((game(G_ANGLE) + 0x400) << 20), 20));
    lean = size_of(get(O_LEAN));
    put(O_LEAN, (int32_t)apart < 0x400 ? lean : 0u - lean);
    put(O_TILT, get(O_TILT) + in_a_picture(get(O_LEAN)));
    GO(0x678);
}

/* The script gives a floor to stand on. If it is the first kind (bit 1 of what happened to it) it is taken to the kind 0x30,
 * its upward speed is taken from its fall, and its lean is nine eighths of what it was; else the cycle's place goes on the stack */
void floor_is_given(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t first = get(O_IS) & IS_FIRST;
    (void)at;
    put(O_FLOOR, pop());
    if (first) {
        put(0x118, 0x30);
        put(O_SPEED + 4, sar(get(O_FALL) * 0xFFFFFFFDu, 2));
        put(O_LEAN, sar(get(O_LEAN) * 9, 3));
        GO(0x6EC);
    }
    push(get(O_PLACE_IN_CYCLE));
    GO(0x790);
}

/* A height asked about: below a limit the script is handed 0x19000, else the cycle's place */
void height_is_judged(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if ((int32_t)pop() < 0x1F4000) { push(0x19000); GO(0x734); }
    push(get(O_PLACE_IN_CYCLE));
    GO(0x790);
}

/* A number the script gave, with a start added, comes back as a quarter of itself (shifted up by six and down by eight) */
void number_is_scaled(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    w32(TOP, sar((r32(TOP) + 0xE66) << 6, 8));
    GO(0x760);
}

/* The cycle's place goes on the stack, for the script */
void place_is_pushed(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    push(get(O_PLACE_IN_CYCLE));
    GO(0x790);
}
