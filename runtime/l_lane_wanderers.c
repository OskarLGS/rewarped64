/* Things that wander along a lane: they pace to one side or the other inside a box (a centre and two half-widths that the
 * script gives, or the place of the one that made them), turn about at the box's edge, keep their height near what they
 * follow, and ask the script a question each step that gives their turn (docs/11, "The code of the level files"). Four
 * copies of the script that keep the pace differently: one with a count of steps in between. Written by hand from piece
 * 49A22E8BF0D165F8, in one level file. */
#include "disc.h"
#include "stretch.h"

enum {
    W_MAKER = 0x50, W_OWNER = 0x54, W_PACE = O_SPEED, W_HEADING_WISH = O_HEADING, W_TURN_ABOUT = O_TURN + 4,
    W_HALF_WIDE = 0x140, W_HALF_DEEP = 0x144, W_CENTRE_WIDE = 0x148, W_CENTRE_DEEP = 0x14C,
    W_LEFT = 0x150, W_RIGHT = 0x154, W_NEAR = 0x158, W_FAR = 0x15C,    /* the edges of the box, from its centre and half-widths */
    W_NEAR_ENOUGH = 0x160, W_STEPS_LEFT = 0x164, W_RISE = 0x168,
    W_TRY = 0x9C, W_TRY_DEEP = 0xA0,
    IS_AT_START = 0x20
};

static inline void push_pair(uint32_t low, uint32_t high)
{
    w32(R[S6] + 4, high); w32(R[S6], low);
    stack_moves(2);
}
static inline void push_one(uint32_t v) { w32(R[S6], v); stack_moves(1); }
static inline uint32_t is_less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }

/* The script's number is taken within a window: it must be no farther than the half-width from the centre, or it is asked again */
void lane_starts(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, off, who;
    switch (at) {
    case 0x000:
        if (!get(W_MAKER)) GO(0x220);
        GO(0x018);
    case 0x020: put(W_HALF_WIDE, pop()); GO(0x03C);
    case 0x044: put(W_HALF_DEEP, pop()); GO(0x060);
    case 0x068: put(W_CENTRE_WIDE, pop()); GO(0x084);
    case 0x08C:
        /* it takes the place, pace and turn of what made it, and the number on the stack is its second centre */
        v = r32(TOP);
        who = get(W_MAKER);
        put(W_CENTRE_DEEP, v);
        put(W_HEADING_WISH, r32(who + 0x70)); put(W_TURN_ABOUT, r32(who + 0x70));
        put(O_AT, r32(who + 0x60)); put(O_AT + 4, r32(who + 0x64)); put(O_AT + 8, r32(who + 0x68));
        put(W_PACE, r32(who + 0x84)); put(W_PACE + 4, r32(who + 0x88)); put(W_PACE + 8, r32(who + 0x8C));
        stack_moves(-1);
        GO(0x0E8);
    case 0x0F0:
        off = 0x32000 - r32(TOP) + get(O_AT) - get(W_CENTRE_WIDE);
        put(W_TRY, off);
        stack_moves(-1);
        if (!is_less(get(W_HALF_WIDE), size_of(off))) { put(O_AT, get(W_CENTRE_WIDE) + off); GO(0x174); }
        GO(0x0E8);
    case 0x17C:
        off = 0x32000 - r32(TOP) + get(O_AT + 4) - get(W_CENTRE_DEEP);
        put(W_TRY_DEEP, off);
        stack_moves(-1);
        if (!is_less(get(W_HALF_DEEP), size_of(off))) {
            const uint32_t place = get(W_CENTRE_DEEP) + off;
            put(O_AT + 4, place);
            put(W_RISE, place - r32(get(W_MAKER) + 0x64));
            GO(0x330);
        }
        GO(0x174);
    }
    DONE;
}

/* With no maker: it faces one way or the other by the script's number, and its place in the box is made from two numbers */
void lane_free_starts(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w, c, d;
    switch (at) {
    case 0x228:
        v = pop();
        w = (int32_t)v >= 0 ? 0x3F4 : 0xFFFFFC0Cu;
        put(W_HEADING_WISH, w);
        w32(R[S6], get(W_HALF_WIDE) << 1);
        put(W_TURN_ABOUT, w);
        stack_moves(1);
        GO(0x284);
    case 0x28C:
        v = r32(TOP);
        put(W_TRY, get(W_HALF_WIDE) - v);
        w32(TOP, get(W_HALF_DEEP) << 1);
        GO(0x2B8);
    case 0x2C0:
        v = get(W_HALF_DEEP) - r32(TOP);
        put(W_TRY_DEEP, v);
        put(O_AT, get(W_CENTRE_WIDE) + get(W_TRY)); put(O_AT + 4, get(W_CENTRE_DEEP) + v);
        stack_moves(-1);
        GO(0x308);
    case 0x310: v = pop(); put(W_RISE, 0xC800 - v); GO(0x330);
    case 0x338:
        /* the third coordinate comes from the script; the box's four edges are worked out; the stack's top is let go */
        v = r32(TOP);
        w = get(W_HALF_WIDE); c = get(W_CENTRE_WIDE); d = get(W_HALF_DEEP);
        put(O_AT + 8, get(O_AT + 8) - v);
        put(W_LEFT, c - w); put(W_RIGHT, c + w); put(W_NEAR, get(W_CENTRE_DEEP) + d); put(W_FAR, get(W_CENTRE_DEEP) - d);
        stack_moves(-1);
        GO(0x394);
    case 0x39C:
        v = r32(TOP);
        put(O_DOES, 0); put(O_STEP_OF, v << 8); put(W_PACE, PAL(0x2155, 0x2800));
        stack_moves(-1);
        GO(0x3CC);
    case 0x3D4: put(W_NEAR_ENOUGH, pop()); GO(0x3F0);
    }
    DONE;
}

/* A step: its pace is turned about when it reaches the box's edge or the one it follows is behind it; the pace then eases
 * into the number the script gives, within two limits, and its height is brought towards its maker's, within the box */
void lane_steps(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, high;
    switch (at) {
    case 0x448: {
        const uint32_t who = get(W_OWNER);
        uint32_t reach = get(W_NEAR_ENOUGH), side, gap;
        w32(OWN(0), reach);
        stack_moves(1);
        side = sar((r32(who + 0x70) << 20) - (get(W_TURN_ABOUT) << 20), 20);
        if (0x400 < (int32_t)size_of(side)) w32(OWN(0), r32(OWN(0)) + 0x32000);
        gap = r32(who + 0x60) - get(O_AT);
        w32(R[S6], (gap ^ get(W_PACE)) & 0x80000000u);
        put(W_TRY, gap);
        stack_moves(1);
        GO(0x4F0);
    }
    case 0x4F8:
        if (is_less(size_of(get(W_TRY)), r32(OWN(0)))) GO(0x528);
        goto the_pace;
    case 0x530:
        v = pop();
        if (v) {
            if ((int32_t)get(W_PACE) >= 0) { put(W_HEADING_WISH, 0xC00); put(W_PACE, PAL(0xFFFFCAABu, 0xFFFFC000u)); }
            else { put(W_HEADING_WISH, 0x400); put(W_PACE, PAL(0x3555, 0x4000)); }
        }
        GO(0x590);
    case 0x598:
    the_pace:
        if ((int32_t)get(W_PACE) >= 0) { push_one(!is_less(get(O_AT), get(W_RIGHT))); GO(0x5D8); }
        push_one(!is_less(get(W_LEFT), get(O_AT)));
        GO(0x65C);
    case 0x5E0:
        a = sar(get(W_TRY) - r32(OWN(0)), 5);
        put(W_TRY, a);
        if (is_less(PAL(0x2800, 0x3000), a)) put(W_TRY, PAL(0x2800, 0x3000));
        if (is_less(get(W_TRY), PAL(0xD55, 0x1000))) put(W_TRY, PAL(0xD55, 0x1000));
        goto asks_for_speed;
    case 0x664:
        a = sar(get(W_TRY) + r32(OWN(0)), 5);
        put(W_TRY, a);
        if (is_less(a, PAL(0xFFFFD800u, 0xFFFFD000u))) put(W_TRY, PAL(0xFFFFD800u, 0xFFFFD000u));
        if (is_less(PAL(0xFFFFF2ABu, 0xFFFFF000u), get(W_TRY))) put(W_TRY, PAL(0xFFFFF2ABu, 0xFFFFF000u));
    asks_for_speed:
        push_pair(get(W_TRY), PAL(0x355, 0x400));
        GO(0x6D0);
    case 0x6D8:
        v = r32(TOP);
        a = get(O_AT) + v;
        put(W_PACE, v); put(O_AT, a);
        stack_moves(-1);
        /* the height it aims at: its maker's (or its owner's) plus its rise, held between the near and far edges */
        high = r32((get(W_MAKER) ? get(O_FROM) : get(W_OWNER)) + 0x64) + get(W_RISE);
        put(W_TRY_DEEP, high);
        if (is_less(get(W_NEAR), high)) put(W_TRY_DEEP, get(W_NEAR));
        if (is_less(get(W_TRY_DEEP), get(W_FAR))) put(W_TRY_DEEP, get(W_FAR));
        a = get(O_AT + 4);
        v = sar(get(W_TRY_DEEP) - a, 4);
        put(W_TRY_DEEP, v);
        if (is_less(PAL(0x1400, 0x1800), v)) put(W_TRY_DEEP, PAL(0x1400, 0x1800));
        if (is_less(get(W_TRY_DEEP), PAL(0xFFFFEC00u, 0xFFFFE800u))) put(W_TRY_DEEP, PAL(0xFFFFEC00u, 0xFFFFE800u));
        high = a + get(W_TRY_DEEP);
        push_pair(get(W_HEADING_WISH), 0x2C71);
        put(O_AT + 4, high);
        GO(0x7F4);
    case 0x7FC:
        put(W_TURN_ABOUT, r32(TOP));
        stack_moves(-2);
        DONE;
    }
    DONE;
}

/* A step of the pace, asked of the script: this is its answer, to be taken for the turn */
static inline void goes_and_asks(uint32_t o)
{
    const uint32_t x = get(O_AT) + get(W_PACE), wish = get(W_HEADING_WISH);
    w32(R[S6] + 4, 0x2C71); w32(R[S6], wish);
    put(O_AT, x);
    stack_moves(2);
}
static inline void turns_by_the_answer(uint32_t o)
{
    put(W_TURN_ABOUT, r32(TOP));
    stack_moves(-1);
}
/* At its start it goes the other way if it was going out of the box; each time it asks what to do at an end */
static inline void asks_at_the_end(uint32_t going_up)
{
    w32(R[S6] + 4, PAL(0x355, 0x400)); w32(R[S6], going_up ? PAL(0x2155, 0x2800) : 0u - PAL(0x2155, 0x2800));
    stack_moves(2);
}

/* The first copy: a count of steps starts when it is made, and what it asks of the script is whether it is time */
void lane_timed_a(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x868:
        if (get(O_IS) & IS_AT_START) GO(0x884);
        goto the_end;
    case 0x88C:
        v = pop();
        put(W_STEPS_LEFT, v + PAL(6, 5));
    the_end:
        if ((int32_t)get(W_PACE) >= 0) { push_one(!is_less(get(O_AT), get(W_RIGHT))); GO(0x8E4); }
        push_one(!is_less(get(W_LEFT), get(O_AT)));
        GO(0x91C);
    case 0x8EC: case 0x924:
        v = get(W_STEPS_LEFT) - 1;
        w32(R[S6], is_less(v, 1));
        put(W_STEPS_LEFT, v);
        stack_moves(1);
        GO(0x94C);
    case 0x954: goes_and_asks(o); GO(0x988);
    case 0x990: turns_by_the_answer(o); DONE;
    }
    DONE;
}

/* The second copy: it counts steps down by 0x1E and 9 at an end, and goes on while it is no farther than a distance of its
 * owner; the pace it asks for goes through the answer */
void lane_timed_b(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, gap;
    switch (at) {
    case 0x9FC:
        if (get(O_IS) & IS_AT_START) GO(0xA18);
        goto the_edges;
    case 0xA20: v = pop(); put(W_STEPS_LEFT, v + PAL(0x1E, 0x19)); GO(0xA40);
    case 0xA48:
        v = r32(TOP);
        put(W_NEAR_ENOUGH, v);
        stack_moves(-1);
        put(W_PACE, (int32_t)get(W_PACE) >= 0 ? PAL(0x3555, 0x4000) : PAL(0xFFFFCAABu, 0xFFFFC000u));
    the_edges:
        if ((int32_t)get(W_PACE) >= 0) {
            if (!is_less(get(O_AT), get(W_RIGHT))) { put(W_HEADING_WISH, 0xC00); put(W_PACE, PAL(0xFFFFCAABu, 0xFFFFC000u)); put(W_STEPS_LEFT, get(W_STEPS_LEFT) + PAL(9, 7)); }
        } else if (!is_less(get(W_LEFT), get(O_AT))) {
            put(W_HEADING_WISH, 0x400); put(W_PACE, PAL(0x3555, 0x4000)); put(W_STEPS_LEFT, get(W_STEPS_LEFT) + PAL(9, 7));
        }
        goto the_count;
    case 0xB9C:
    the_pace_asked:
        if ((int32_t)get(W_PACE) >= 0) { asks_at_the_end(1); GO(0xBD4); }
        asks_at_the_end(0);
        GO(0xC18);
    case 0xBDC: case 0xC20:
        v = r32(TOP);
        stack_moves(-1);
        put(W_PACE, v);
        goes_and_asks(o);
        GO(0xC60);
    case 0xC68: turns_by_the_answer(o); DONE;
    the_count:
        v = get(W_STEPS_LEFT);
        if ((int32_t)v >= 0) { put(W_STEPS_LEFT, v - 1); goto the_pace_asked; }
        gap = size_of(r32(get(W_OWNER) + 0x60) - get(O_AT));
        push_one(is_less(get(W_NEAR_ENOUGH), gap));
        GO(0xB94);
    }
    DONE;
}

/* The third copy: like the second, with the answer to the pace's question taken for what it is, and a count of seven */
void lane_timed_c(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0xCD4:
        if (get(O_IS) & IS_AT_START) {
            if ((int32_t)get(W_PACE) >= 0) { put(W_HEADING_WISH, 0xC00); put(W_PACE, PAL(0xFFFFCAABu, 0xFFFFC000u)); }
            else { put(W_HEADING_WISH, 0x400); put(W_PACE, PAL(0x3555, 0x4000)); }
            GO(0xD30);
        }
        goto the_question;
    case 0xD38:
        v = pop();
        put(W_STEPS_LEFT, v + PAL(7, 6));
    the_question:
        if ((int32_t)get(W_PACE) >= 0) { asks_at_the_end(1); GO(0xD88); }
        asks_at_the_end(0);
        GO(0xDE8);
    case 0xD90:
        v = r32(TOP);
        w32(TOP, !is_less(get(O_AT), get(W_RIGHT)));
        put(W_PACE, v);
        GO(0xDB8);
    case 0xDC0: goto the_steps;
    case 0xDF0:
        v = r32(TOP);
        w32(TOP, !is_less(get(W_LEFT), get(O_AT)));
        put(W_PACE, v);
        GO(0xE18);
    case 0xE20:
    the_steps:
        v = get(W_STEPS_LEFT);
        if (is_less(0, v)) { put(W_STEPS_LEFT, v - 1); goes_and_asks(o); GO(0xE88); }
        GO(0xE4C);
    case 0xE54: goes_and_asks(o); GO(0xE88);
    case 0xE90: turns_by_the_answer(o); DONE;
    }
    DONE;
}
