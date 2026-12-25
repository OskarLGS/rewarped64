/* Things that follow another object round a cycle of pictures and, in two copies of the script, are brought along by it: the
 * count in the cycle picks one of up to four bands, each of which gives a share of a heading to turn through and a height,
 * and then, when it is let off, it keeps its look and place, turns towards where it was heading (by at most a limited step),
 * settles by a drop, and the game's record gives it the light of the scene. Finally, from the one it follows, it decides
 * which of two questions to ask the game. Angles are twelve bits, so differences are taken with the top bits cut off.
 * Written by hand from piece 027DB0367F7DEB34, in two level files (docs/11, "The code of the level files"). */
#include "stretch.h"
#include "stretch_divide.h"

enum {
    F_FOLLOWED = 0x54, F_CYCLE_FROM = 0x140, F_CYCLE = 0x144, F_FIRST = 0x148, F_SECOND = 0x15C, F_STEPS_BY = 0xF8,
    F_LIMIT = 0x134, F_RUNNING = 0x154, F_DROP = 0x158, F_LOW = 0xA0, F_KEEP = 0xF4, F_BEARING = 0x70,
    F_NEEDS = 0x58, F_SIDE = 0x94,
    Q_IS = O_IS, Q_FLAGS = 0x100, Q_HIGH_PACE = 0x88,
    SHIFT_OF_SECOND = 0x498
};

static inline uint32_t is_less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
static inline void push_one(uint32_t v) { w32(R[S6], v); stack_moves(1); }
static inline uint32_t twelve_bits_apart(uint32_t a, uint32_t b) { return sar((a << 20) - (b << 20), 20); }
/* The place in its cycle, kept in the first word of the frame with a second word cleared beside it */
static inline uint32_t place_in_cycle(uint32_t o)
{
    const uint32_t v = remainder_of(r32(S_PICTURE) + get(F_CYCLE_FROM), get(F_CYCLE));
    w32(OWN(0), v); w32(OWN(1), 0);
    stack_moves(2);
    return v;
}

/* What it does when the cycle's turn is over: let off (the turn is a small step round) or kept to what it was, by a limit */
static void settle(uint32_t o, uint32_t base, uint32_t shift)
{
    const uint32_t game_record = r32(S_GAME);
    put(0x64, get(0x64) + get(F_DROP));
    put(0x9C, r32(game_record + 0x94));
    put(0xA0, r32(game_record + 0x98));
    put(0xA4, r32(game_record + 0x9C));
    GO(0x5C8 + shift);
}

/* Which of two questions it asks, from the state of the one it follows */
static void ask(uint32_t o, uint32_t base, uint32_t shift)
{
    const uint32_t who = get(F_FOLLOWED);
    uint32_t first;
    if (get(F_NEEDS) == 0) DONE;
    if (shift == 0) {
        const uint32_t flags = r32(who + Q_FLAGS), mine = get(0x64), theirs = r32(who + 0x64);
        const uint32_t high = (flags & 0x10) != 0 && is_less(mine + 0xC800, theirs);
        const uint32_t low = (flags & 0x10) == 0 && is_less(mine, theirs);
        first = (r32(who + Q_IS) & 1) == 0 && (high || low);
        push_one(0x6400);
        GO(first ? 0x684 : 0x6AC);
    }
    first = is_less(r32(who + Q_HIGH_PACE), 0) && is_less(get(0x64) + 0xC800, r32(who + 0x64));
    push_one(0x6400);
    GO(first ? 0xAE4 : 0xB0C);
}

/* Once the bands are done: if it has a limit on how far it may turn, it saves its state, goes to the followed one's place
 * for a moment and turns a little (a second script is let to work with that); if not it goes straight to settling */
static void after_the_bands(uint32_t o, uint32_t base, uint32_t shift)
{
    uint32_t side, is, does, x, y, z, keep;
    const uint32_t limit = get(F_LIMIT);
    stack_moves(-2);
    if (limit == 0) { settle(o, base, shift); return; }
    side = get(F_SIDE);
    w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), side);
    stack_moves(3);
    is = get(O_IS); does = get(O_DOES); x = get(0x60); y = get(0x64); z = get(0x68); keep = get(F_KEEP);
    w32(OWN(3), side); w32(OWN(4), is); w32(OWN(5), does); w32(OWN(6), x); w32(OWN(7), y); w32(OWN(8), z); w32(OWN(9), keep);
    stack_moves(7);
    {
        const uint32_t who = get(F_FOLLOWED);
        put(O_DOES, 0x8004);
        put(0x60, r32(who + 0x60)); put(0x64, r32(who + 0x64)); put(0x68, r32(who + 0x68));
    }
    GO(0x3A0 + shift);
}

/* The first of the two scripts: the cycle falls into four bands */
void pursuer_first(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, first, second, side, share, from, gap;
    switch (at) {
    case 0x000:
        if (get(O_IS) & 0x20) { ask(o, base, 0); return; }
        v = place_in_cycle(o);
        first = get(F_FIRST); second = get(F_SECOND);
        if (!is_less(v, 0) && !is_less(first, v)) {
            side = get(F_SIDE);
            share = divide(v * twelve_bits_apart(side + 0x800, side), first);
            w32(OWN(1), v); w32(OWN(2), side + share);
            stack_moves(1);
            put(F_BEARING, r32(OWN(2)));
            GO(0xD8);
        }
        if (!is_less(v, first) && !is_less(first + second, v)) {
            gap = v - first;
            w32(OWN(1), gap); w32(OWN(2), divide(gap * (get(F_STEPS_BY) - 0x100), first + second - first));
            stack_moves(1);
            GO(0x168);
        }
        if (!is_less(v, first + second) && !is_less(first + first + second, v)) {
            from = v - (first + second);
            side = get(F_SIDE);
            share = divide(from * twelve_bits_apart(side + 0x800, side), first);
            w32(OWN(1), from); w32(OWN(2), side + share);
            stack_moves(1);
            put(F_BEARING, r32(OWN(2)));
            push_one(get(F_STEPS_BY) - 0x100);
            GO(0x234);
        }
        if (!is_less(v, first + first + second) && !is_less(get(F_CYCLE), v)) {
            gap = v - (first + first + second);
            w32(OWN(1), gap);
            w32(OWN(2), (get(F_STEPS_BY) - 0x100)
                        + divide(gap * (0u - (get(F_STEPS_BY) - 0x100)), get(F_CYCLE) - (first + first + second)));
            stack_moves(1);
            GO(0x2DC);
        }
        after_the_bands(o, base, 0);
        return;
    case 0x0E0: case 0x170: case 0x23C: case 0x2E4:
        stack_moves(-1);
        after_the_bands(o, base, 0);
        return;
    }
    DONE;
}

/* The second: one band only, over the whole cycle */
void pursuer_second(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x6C4:
        if (get(O_IS) & 0x20) { ask(o, base, SHIFT_OF_SECOND); return; }
        v = place_in_cycle(o);
        if (!is_less(v, 0) && !is_less(get(F_CYCLE), v)) {
            const uint32_t pace = divide(v * (get(F_STEPS_BY) - 0x100), get(F_CYCLE));
            w32(OWN(1), v); w32(OWN(2), pace);
            stack_moves(1);
            GO(0x780);
        }
        after_the_bands(o, base, SHIFT_OF_SECOND);
        return;
    case 0x788:
        stack_moves(-1);
        after_the_bands(o, base, SHIFT_OF_SECOND);
        return;
    }
    DONE;
}

/* What follows the call to the game in both copies (the second's places are the first's moved on by a fixed amount): it
 * puts back the state it saved, turns the side it faces by a step towards where it was bearing, and a pace of what it
 * must reach is worked out with what the call gave back */
void pursuer_goes_on(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t shift = at >= 0x800 ? SHIFT_OF_SECOND : 0;
    uint32_t v, side, d;
    switch (at - shift) {
    case 0x3A8:
        v = get(F_SIDE);
        w32(OWN(0), v);
        put(F_SIDE, v + 0x400);
        GO(0x3C4 + shift);
    case 0x3CC:
        {
            const uint32_t keep = r32(R[S6] - 4), y = r32(R[S6] - 8), p = r32(R[S6] - 12), a = r32(R[S6] - 16);
            const uint32_t does = r32(R[S6] - 20), is = r32(R[S6] - 24), side_was = r32(R[S6] - 28);
            const uint32_t x = a + get(0x84), z = y + get(0x8C);
            const int far_off = is_less(0x2800, size_of(get(F_RUNNING) - get(F_LOW)));
            put(F_KEEP, keep); put(0x64, p); put(O_DOES, does); put(O_IS, is); put(F_SIDE, side_was);
            put(0x60, x); put(0x68, z);
            stack_moves(-7);
            if (far_off) GO(0x458 + shift);
        }
        goto the_step;
    case 0x460:
        v = r32(R[S6] - 4);
        side = get(F_SIDE);
        d = twelve_bits_apart(v, side);
        w32(OWN(1), d);
        stack_moves(-1);
        if (is_less(size_of(d), 0x2AA)) {
            if (is_less(d, 0xFFFFFE00u)) w32(OWN(1), 0xFFFFFE00u);
            else if (is_less(0x200, d)) w32(OWN(1), 0x200);
            put(F_SIDE, side + r32(OWN(1)));
        }
    the_step:
        w32(R[S6] + 4, sar(0x4B000 * r32(S_STEP), 10)); w32(R[S6], get(F_LOW));
        stack_moves(2);
        GO(0x520 + shift);
    case 0x528:
        v = r32(R[S6] - 4);
        side = get(F_LIMIT);
        put(F_RUNNING, v);
        stack_moves(-1);
        if (is_less(v, 0u - side)) { put(F_SIDE, r32(OWN(2))); put(F_RUNNING, 0u - side); }
        else if (is_less(side, v)) { put(F_RUNNING, side); put(F_SIDE, r32(OWN(2))); }
        stack_moves(-3);
        settle(o, base, shift);
        return;
    case 0x5D0:
        put(F_BEARING, r32(R[S6] - 4));
        stack_moves(-1);
        ask(o, base, shift);
        return;
    }
    DONE;
}

/* The two ends that leave at once */
void pursuer_leaves(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at; (void)base;
    DONE;
}
