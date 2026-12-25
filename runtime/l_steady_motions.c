/* Small steady motions of things in the scripts: a turn that goes on with the clock, a picture that cycles, speeds taken
 * for each picture, a size that is held near a wanted one (docs/11, "The code of the level files"). The piece is in
 * eighteen level files. Written by hand from piece C2ACB4F64055B621. */
#include "stretch.h"

/* It starts by pushing nothing and what it carries, unless it is on the ground */
void begins_carrying(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    push2(0, (get(O_IS) & 0x20) ? 0 : get(O_CARRIED));
    GO(0x03C);
}

/* The picture of its animation moves on by one of 14, round; past a limit it takes the one it was given */
void picture_cycles(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (geti(0x160) < 0x6001) put(O_STEP_OF, (uint32_t)((geti(O_STEP_OF) + 0x100) % 0xE00));
    else put(O_STEP_OF, get(0x144));
    GO(0x090);
}

/* It turns with the clock at a steady rate */
void turns_with_the_clock(uint32_t at, uint32_t base)
{
    (void)base;
    IN_A_SCRIPT;
    (void)at;
    put(O_TURN + 4, in_a_picture(0x200) + get(O_TURN + 4));
    DONE;
}

/* Two of its speeds, for the picture, with what the script gives them to bring a value toward */
void speeds_for_the_picture(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w;
    switch (at) {
    case 0xF90:
        if (get(O_IS) & 0x20) DONE;
        v = in_a_picture(get(O_SPEED)); w = get(0x9C);
        push2(w, v);
        GO(0xFD8);
    case 0xFE0:
        v = r32(TOP);
        w = in_a_picture(get(O_SPEED + 4));
        w32(R[S6], w); w32(TOP, get(O_ASIDE));
        put(O_AT, v);
        stack_moves(1);
        GO(0x101C);
    }
}

/* Its size is held near a wanted one: too large by the margin and it shrinks, too small and it grows, a tenth each time */
void size_kept_near(uint32_t at, uint32_t base)
{
    (void)base;
    IN_A_SCRIPT;
    (void)at;
    const uint32_t wanted = get(0xA4), x = get(O_SIZE), v = r32(TOP);
    put(O_AT + 4, v);
    stack_moves(-1);
    if ((int32_t)wanted < (int32_t)x) {
        put(O_SIZE, sar(x * 0xE6, 8));
        put(O_SIZE + 4, sar(get(O_SIZE + 4) * 0xE6, 8));
    } else if ((int32_t)x < (int32_t)(wanted - 0x14)) {
        put(O_SIZE, sar(x * 0x119, 8));
        put(O_SIZE + 4, sar(get(O_SIZE + 4) * 0x119, 8));
    }
    DONE;
}
