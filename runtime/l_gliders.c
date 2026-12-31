/* Things that glide towards a target place in a number of steps and then keep to what they follow, drawn in when it is far off
 * and eased back when it is near; a second script of them stays inside a box and lets its look follow what it did (docs/11,
 * "The code of the level files"). Written by hand from piece F350BCAA6FD08697, in two level files. */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    Q_STEP = 0x14C, Q_SPEED = 0x150, Q_PULL = 0x154, Q_STEPS = 0x158, Q_TARGET = 0x15C, Q_TARGET_2 = 0x160,
    Q_LOOSE = 0x164, Q_FLOOR = 0x168, Q_FAR = 0x16C, Q_LEFT_OVER = 0x170, Q_ARRIVED = 0x174,
    Q_ASKED = 0x140, Q_COUNT_DOWN = 0x144, Q_FOLLOWED = 0x50, Q_FOLLOWED_2 = 0x54, Q_ANSWER = 0xD8, Q_SPAN_1 = 0x9C, Q_SPAN_2 = 0xA0,
    Q_START = 0x130, Q_PACE_FROM = 0x134, Q_START_2 = 0x13C, Q_EASE = 0x148, Q_CEILING = 0xE4,
    Q_BOTTOM = 0x10C, Q_RIGHT = 0x110, Q_LEFT = 0x114,
    G_LOOK = 0x148, G_LOOK_2 = 0x14C, G_BUSY = 0xAC
};

static inline uint32_t is_less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
static inline void push_pair(uint32_t low, uint32_t high) { w32(R[S6] + 4, high); w32(R[S6], low); stack_moves(2); }
/* The shift the original's variable shifts do: left if the count is not negative, otherwise right by its size */
static inline uint32_t shifted(uint32_t v, uint32_t by) { return (int32_t)by >= 0 ? v << (by & 31) : sar(v, (0u - by) & 31); }
static inline uint32_t area_of(uint32_t a, uint32_t b) { return a * a + b * b; }
static inline uint32_t share_of(uint32_t pull, uint32_t pace) { return sar(pull * pace, 4); }
static inline void held_below(uint32_t o, uint32_t field, uint32_t limit) { if (is_less(limit, get(field))) put(field, limit); }
static inline void held_above(uint32_t o, uint32_t field, uint32_t limit) { if (is_less(get(field), limit)) put(field, limit); }

/* The way a glide begins: its length in steps, its speed, the target place and the pull. The first copy is told the pull by the
 * script, the second works it out; the glide then asks the script, a step at a time, for what is left to do */
void glider_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, step, steps, left, reach;
    switch (at) {
    case 0x000:
        v = r32(ARG(7));
        put(Q_STEP, v); put(Q_SPEED, r32(ARG(6))); put(Q_STEPS, r32(ARG(5))); put(Q_TARGET, r32(ARG(4)));
        put(Q_TARGET_2, r32(ARG(3))); put(Q_FLOOR, r32(ARG(2)));
        if (v) GO(0x040);
        v = sar(r32(ARG(6)), 8);
        put(Q_PULL, v); put(Q_LOOSE, v * v); put(0x118, get(0x118) - r32(ARG(5)));
        goto how_far;
    case 0x048: put(Q_PULL, pop()); GO(0x064);
    case 0x06C:
        v = pop();
        put(Q_LOOSE, v); put(0x118, get(0x118) + 1);
    how_far:
        steps = get(Q_STEPS); step = get(Q_STEP);
        reach = get(Q_PULL) * (steps - 1 - step) + sar(get(Q_PULL), 3);
        put(Q_FAR, reach * reach); put(Q_ANSWER, reach);
        if (is_less(step, r32(ARG(5)) - 1)) {
            w32(R[S6] + 0x18, r32(ARG(1))); w32(R[S6] + 0x14, get(Q_FLOOR)); w32(R[S6] + 0x10, get(Q_TARGET_2));
            w32(R[S6] + 0xC, get(Q_TARGET)); w32(R[S6] + 8, steps); w32(R[S6] + 4, get(Q_SPEED)); w32(R[S6], step + 1);
            stack_moves(7);
            GO(0x158);
        }
        /* fall through */
    case 0x160:
        step = get(Q_STEP); steps = get(Q_STEPS);
        left = step - steps;
        put(O_AT, get(O_AT) + divide((get(Q_TARGET) - get(O_AT)) * (step + 1), steps));
        put(O_AT + 4, get(O_AT + 4) + divide((get(Q_TARGET_2) - get(O_AT + 4)) * (step + 1), steps));
        put(Q_LEFT_OVER, left);
        if (is_less(left, 0xFFFFFFFDu)) put(Q_LEFT_OVER, 0xFFFFFFFDu);
        put(Q_ARRIVED, is_less(step, r32(ARG(1))) ? 0 : 1);
        put(0x80, 0x800); put(0x7C, 0x800); put(0x78, 0x800);
        GO(0x230);
    case 0x254: GO(0x25C);
    }
    DONE;
}

/* After the glide: it is drawn in towards what it follows, the harder the farther it is (the script's answers are the pull),
 * and the movement is eased back by one step in two or in four when the answer was yes */
void glider_pulls(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, who, y, d, easing, from_x, from_y, k;
    switch (at) {
    case 0x264:
        v = r32(TOP);
        a = get(Q_ARRIVED);
        put(Q_ASKED, v);
        stack_moves(-1);
        if (!((a == 0) | (v == 0) | (((get(Q_STEP) & 1) ^ (get(0xDC) & 1)) == 0))) DONE;
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0); w32(OWN(3), get(O_AT)); w32(OWN(4), get(O_AT + 4));
        stack_moves(5);
        y = get(O_AT + 4) - PAL(0xD55, 0x1000);
        put(O_AT + 4, y);
        if (is_less(y, get(Q_FLOOR))) put(O_AT + 4, get(Q_FLOOR));
        who = get(Q_FOLLOWED);
        {
            const uint32_t dx = sar(get(O_AT) - r32(who + 0x60), 8), dy = sar(get(O_AT + 4) - r32(who + 0x64), 8);
            d = area_of(dx, dy);
            put(Q_SPAN_1, dx); put(Q_SPAN_2, dy); w32(OWN(0), d);
            if (!is_less(get(Q_LOOSE), d)) goto close;
            push_pair(get(O_AT + 4) - r32(who + 0x64), get(O_AT) - r32(who + 0x60));
        }
        GO(0x39C);
    case 0x3A4: w32(OWN(1), pop()); GO(0x3C0);
    case 0x3C8:
        v = r32(TOP);
        put(O_AT, share_of(get(Q_PULL), v) + r32(get(Q_FOLLOWED) + 0x60));
        stack_moves(-1);
        GO(0x408);
    case 0x410:
        v = r32(TOP);
        a = share_of(get(Q_PULL), v) + r32(get(Q_FOLLOWED) + 0x64);
        stack_moves(-1);
        put(O_AT + 4, a);
    close:
        {
            const uint32_t dx = sar(get(O_AT) - get(Q_TARGET), 8), dy = sar(get(O_AT + 4) - get(Q_TARGET_2), 8);
            d = area_of(dx, dy);
            y = get(O_AT + 4);
            put(Q_SPAN_1, dx); put(Q_SPAN_2, dy); w32(OWN(0), d);
            if (!is_less(get(Q_FAR), d)) goto eases;
            who = get(Q_FOLLOWED);
            push_pair(get(Q_TARGET_2) - r32(who + 0x64), get(Q_TARGET) - r32(who + 0x60));
        }
        GO(0x4E4);
    case 0x4EC:
        v = r32(TOP);
        who = get(Q_FOLLOWED);
        a = get(O_AT + 4) - r32(who + 0x64);
        w32(R[S6], get(O_AT) - r32(who + 0x60)); w32(R[S6] - 4, a);
        w32(R[S7] + 0x14, v);
        stack_moves(1);
        GO(0x534);
    case 0x53C:
        v = r32(TOP);
        a = sar((r32(R[S7] + 0x14) << 20) - (v << 20), 20);
        w32(R[S7] + 0x10, shifted(a, get(Q_LEFT_OVER)) + v);
        stack_moves(-1);
        GO(0x588);
    case 0x590:
        v = r32(TOP);
        put(O_AT, share_of(get(Q_PULL), v) + r32(get(Q_FOLLOWED) + 0x60));
        stack_moves(-1);
        GO(0x5D0);
    case 0x5D8:
        v = r32(TOP);
        y = share_of(get(Q_PULL), v) + r32(get(Q_FOLLOWED) + 0x64);
        stack_moves(-1);
        goto eases_from;
    eases:
        y = get(O_AT + 4);
    eases_from:
        easing = get(Q_ARRIVED) ? get(Q_ASKED) : 0;
        put(O_AT + 4, y);
        k = easing ? 0xFFFFFFFEu : 0xFFFFFFFFu;
        put(Q_ANSWER, k);
        from_x = r32(R[S7] + 0x18);
        from_y = r32(R[S7] + 0x1C);
        a = shifted(get(O_AT) - from_x, k) + from_x;
        d = shifted(y - from_y, k) + from_y;
        stack_moves(-5);
        put(O_AT, a); put(O_AT + 4, d);
        DONE;
    }
    DONE;
}

/* The second script: a glide that starts from where it was and goes towards what it follows within a box, easing its own size
 * of step; at the end it tells the game's record where to look and how long the look lasts */
void glider_in_a_box(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, a1, a2, t, g, s1, s2, steps_in, who;
    switch (at) {
    case 0x708:
        {
            const uint32_t x = get(O_AT), y = get(O_AT + 4);
            put(Q_PACE_FROM, r32(ARG(12))); put(O_DOES, 0x10);
#ifdef R64_EUR /* a pace, a hurry and a number of steps of its own, if the script gives them */
            if ((int32_t)r32(ARG(3)) >= 0) put(Q_PACE_FROM, r32(ARG(3)));
#endif
            put(Q_START, x); put(Q_START_2, y);
            put(Q_LEFT, x - r32(ARG(11))); put(Q_RIGHT, x + r32(ARG(10)));
            put(Q_CEILING, y + r32(ARG(9))); put(Q_BOTTOM, y - r32(ARG(8)));
            put(Q_EASE, (uint32_t)((int32_t)PAL(r32(ARG(4)), (int32_t)r32(ARG(1)) >= 0 ? r32(ARG(1)) : r32(ARG(4))) / A_SECOND));
            put(O_AT + 8, r32(get(Q_FOLLOWED_2) + 0x68));
            put(0x80, 0x2000); put(0x7C, 0x2000); put(0x78, 0x2000);
        }
        GO(0x7A4);
    case 0x7AC:
        w32(R[S6], sar(get(Q_PACE_FROM), 8));
        stack_moves(1);
        GO(0x7E4);
    case 0x7EC:
        v = r32(TOP);
        a = get(O_AT) + sar(r32(R[S6] - 8) * v, 4);
        w32(R[S6] - 8, sar(get(Q_PACE_FROM), 8));
        put(O_AT, a);
        stack_moves(-1);
        GO(0x834);
    case 0x83C:
        v = r32(TOP);
        a = get(O_AT + 4) + sar(r32(R[S6] - 8) * v, 4);
        t = get(Q_CEILING);
        put(O_AT + 4, a);
        stack_moves(-2);
        if (is_less(t, a)) put(O_AT + 4, t);
        held_above(o, O_AT + 4, get(Q_BOTTOM));
        held_below(o, O_AT, get(Q_RIGHT));
        held_above(o, O_AT, get(Q_LEFT));
        put(Q_ASKED, 1); put(Q_COUNT_DOWN, 2);
#ifdef R64_EUR
        if ((int32_t)r32(ARG(2)) >= 0) w32(ARG(7), r32(ARG(2)));
#endif
        t = r32(ARG(7));
        if (is_less(t, 2)) GO(0x964);
        {
            const uint32_t share = divide(get(Q_PACE_FROM), t);
            w32(R[S6] + 0x18, r32(ARG(6))); w32(R[S6] + 0x14, get(Q_BOTTOM)); w32(R[S6] + 0x10, get(Q_START_2));
            w32(R[S6] + 0xC, get(Q_START)); w32(R[S6] + 8, t); w32(R[S6] + 4, share); put(Q_ANSWER, share); w32(R[S6], 0);
        }
        stack_moves(7);
        GO(0x954);
    case 0x95C: GO(0x964);
    case 0x9C8: push_pair(0, 0x6400); GO(0x9E8);
    case 0x9F4:
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0); w32(OWN(3), 0);
        stack_moves(4);
        w32(OWN(4), get(O_AT)); w32(OWN(5), get(O_AT + 4));
        stack_moves(2);
        put(O_AT, get(Q_START)); put(O_AT + 4, get(Q_START_2));
        GO(0xA50);
    case 0xA58:
        v = r32(TOP);
        who = get(Q_FOLLOWED_2);
        a = r32(who + 0x64) - get(Q_START_2);
        w32(R[S6], r32(who + 0x60) - get(Q_START)); w32(R[S6] - 4, a);
        w32(R[S7] + 0x18, v);
        stack_moves(1);
        GO(0xAA0);
    case 0xAA8:
        v = r32(TOP);
        a1 = r32(R[S6] - 8); a2 = r32(R[S6] - 12);
        w32(OWN(0), v); put(O_AT + 4, a1); put(O_AT, a2);
        stack_moves(-3);
        if (is_less(get(Q_PACE_FROM), r32(R[S7] + 0x18))) w32(R[S7] + 0x18, get(Q_PACE_FROM));
        put(Q_ANSWER, sar(r32(R[S7] + 0x18), 8));
        GO(0xAFC);
    case 0xB04:
        v = r32(TOP);
        w32(R[S7] + 0x10, sar(get(Q_ANSWER) * v, 4) + get(Q_START));
        stack_moves(-1);
        GO(0xB3C);
    case 0xB44:
        v = r32(TOP);
        a1 = sar(get(Q_ANSWER) * v, 4) + get(Q_START_2);
        g = r32(S_GAME);
        w32(g + G_LOOK, r32(R[S7] + 0x10));
        w32(g + G_LOOK_2, sar(r32(R[S7] + 0xC) * 0x168, 12));
        w32(R[S7] + 0x14, a1);
        stack_moves(-1);
        if (is_less(get(Q_RIGHT), r32(R[S7] + 0x10))) w32(R[S7] + 0x10, get(Q_RIGHT));
        if (is_less(r32(R[S7] + 0x10), get(Q_LEFT))) w32(R[S7] + 0x10, get(Q_LEFT));
        if (is_less(get(Q_CEILING), a1)) w32(R[S7] + 0x14, get(Q_CEILING));
        if (is_less(r32(R[S7] + 0x14), get(Q_BOTTOM))) w32(R[S7] + 0x14, get(Q_BOTTOM));
        steps_in = get(Q_EASE);
        s1 = sar(r32(R[S7] + 0x10) - get(O_AT), 1);
        put(Q_SPAN_1, s1);
        if (is_less(steps_in, s1)) put(Q_SPAN_1, steps_in);
        if (is_less(get(Q_SPAN_1), 0u - steps_in)) put(Q_SPAN_1, 0u - steps_in);
        s2 = sar(r32(R[S7] + 0x14) - get(O_AT + 4), 1);
        put(O_AT, get(O_AT) + get(Q_SPAN_1));
        put(Q_SPAN_2, s2);
        if (is_less(steps_in, s2)) put(Q_SPAN_2, steps_in);
        if (is_less(get(Q_SPAN_2), 0u - steps_in)) put(Q_SPAN_2, 0u - steps_in);
        t = get(O_AT + 4) + get(Q_SPAN_2);
        a = get(Q_COUNT_DOWN);
        stack_moves(-4);
        put(O_AT + 4, t);
        if (is_less(0, a)) {
            put(Q_COUNT_DOWN, a - 1);
            if (is_less(a - 1, 1)) put(Q_ASKED, 0);
        }
        if (!is_less(PAL(0x1C, 0x22), r32(g + G_BUSY))) DONE;
        put(Q_ASKED, 1);
        GO(0xD20);
    case 0xD28: put(Q_COUNT_DOWN, pop() + 2); DONE;
    }
    DONE;
}
