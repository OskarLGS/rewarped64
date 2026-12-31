/* Things that live on a cycle of pictures shared with others (a length and an offset in the object, the game's picture count
 * in between): from where they are in the cycle they work out a half-word that eases up and down between nothing and 0x1000
 * (what it drives is the game's own business), and, in some scripts, keep a flag that says whether the one they follow is
 * near and free. A few stretches move them by their pace, clamp them to a floor, or fling out puffs, or measure how far
 * the followed one has gone. Written by hand from piece 0E92C4BD05C1422B, in two level files (docs/11, "The code of the
 * level files"). */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    F_FOLLOWED = 0x54, F_EASE = 0x20, F_ANSWER = 0xD4, F_SHARE = 0xD8, F_COUNT = 0xEC, F_NEAR = 0x168,
    F_OFFSET = 0x148, F_LENGTH = 0x14C, F_SPAN = 0x140, F_REACH = 0x150, F_NEAR_X = 0x16C, F_NEAR_Z = 0x170,
    F_FLOOR = 0xFC, F_FIRST = 0xE0, F_LAST = 0xDC, F_GAP = 0xA0,
    Q_FLAGS = 0x100, Q_MORE_FLAGS = 0x108
};

static inline uint32_t is_less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
static inline void push_one(uint32_t v) { w32(R[S6], v); stack_moves(1); }
static inline void ease(uint32_t o, uint32_t v) { mem_w16(o + F_EASE, v); }
static inline int within(uint32_t v, uint32_t from, uint32_t before) { return !is_less(v, from) && is_less(v, before); }

/* Where this one is in its cycle, from the picture count and its own offset */
static inline uint32_t place_in_cycle(uint32_t o)
{
    return remainder_of(r32(S_PICTURE) + get(F_OFFSET), get(F_LENGTH));
}

/* Whether the one it follows is within reach (a box about it) and free of what keeps it from being reached: the answer is
 * kept twice, in a word of its own and as the flag */
static inline void note_if_near(uint32_t o)
{
    const uint32_t who = get(F_FOLLOWED);
    uint32_t answer = 0;
    if (!is_less(get(F_NEAR_X), size_of(get(0x60) - r32(who + 0x60)))
        && !is_less(get(F_NEAR_Z), size_of(get(0x68) - r32(who + 0x68)))) {
        answer = (r32(who + Q_FLAGS) & 0x20) == 0 && r32(who + Q_MORE_FLAGS) == 0;
    }
    put(F_ANSWER, answer);
    put(F_NEAR, answer ? 1 : 0);
}

/* The first script: the easing follows the count, in four bands, once the flag is set */
void easer_first(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a;
    switch (at) {
    case 0x000: put(O_DOES, 0x10); GO(0x010);
    case 0x018:
    from_the_cycle:
        v = place_in_cycle(o);
        push_one(!is_less(v, PAL(0x1C, 0x17)));
        put(F_COUNT, v);
        GO(0x050);
    case 0x058:
        if (get(F_NEAR) == 0) { put(F_COUNT, PAL(0x1B00, 0x1600)); GO(0x1C0); }
        v = get(F_COUNT) << 8;
        put(F_COUNT, v);
        if (v == 0) {
            w32(R[S6] + 0x18, get(0x174)); w32(R[S6] + 0x14, get(0x164)); w32(R[S6] + 0x10, get(0x15C));
            w32(R[S6] + 0x0C, get(0x160)); w32(R[S6] + 0x08, get(0x158)); w32(R[S6] + 0x04, get(0x154));
            w32(R[S6] + 0x00, get(0x150));
            stack_moves(7);
            GO(0x0CC);
        }
        /* fall through */
    case 0x0D4:
        v = get(F_COUNT);
        if (v == 0 || within(v, PAL(0x1900, 0x1500), PAL(0x1B01, 0x1601))) {
            ease(o, 0x1000);
        } else if (within(v, 0x100, PAL(0x601, 0x501))) {
            a = divide(v << 12, PAL(0x700, 0x600));
            ease(o, 0x1000 - a);
            put(F_SHARE, a);
        } else if (within(v, PAL(0x1400, 0x1000), PAL(0x1801, 0x1401))) {
            ease(o, divide((v - PAL(0x1300, 0x1000)) << 12, PAL(0x600, 0x500)));
        } else {
            ease(o, 0);
        }
        GO(0x1C0);
    case 0x1C8: goto from_the_cycle;
    }
    DONE;
}

/* The second script: the count is kept against the span, and the flag is worked out from what it follows */
void easer_second(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x208: put(O_DOES, 0); GO(0x218);
    case 0x220: put(F_COUNT, PAL(0x1B00, 0x1600)); /* fall through */
    counting:
        v = place_in_cycle(o) - PAL(0x1C, 0x17);
        push_one(is_less(v, 0));
        put(F_SHARE, v);
        GO(0x260);
    case 0x268:
        push_one(!is_less(get(F_SHARE), get(F_SPAN)));
        GO(0x290);
    case 0x298: note_if_near(o); GO(0x37C);
    case 0x384: goto counting;
    }
    DONE;
}

/* The third script: the count is kept against the span in a different way and the half-word eases over three bands */
void easer_third(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x398: put(O_DOES, 0x10); GO(0x3A8);
    case 0x3B0:
    counting:
        v = place_in_cycle(o) - (get(F_SPAN) + PAL(0x1C, 0x17));
        push_one(is_less(v, 0));
        put(F_COUNT, v);
        GO(0x3F4);
    case 0x3FC:
        push_one(!is_less(get(F_COUNT), PAL(0x48, 0x3C)));
        GO(0x420);
    case 0x428:
        v = get(F_COUNT) << 8;
        put(F_COUNT, v);
        if (!is_less(v, 0) && is_less(v, PAL(0x701, 0x601))) {
            const uint32_t a = PAL(sar(v << 12, 11), divide(v << 12, 0x700));
            ease(o, 0x1000 - a);
            put(F_SHARE, a);
        } else if (within(v, PAL(0x3F00, 0x3400), PAL(0x4201, 0x3701))) {
            ease(o, PAL(divide((v - 0x3E00) << 12, 0x500), sar((v - 0x3400) << 12, 10)));
        } else if (within(v, PAL(0x4300, 0x3800), PAL(0x4701, 0x3B01))) {
            ease(o, 0x1000);
        } else {
            ease(o, 0);
        }
        note_if_near(o);
        GO(0x5D8);
    case 0x5E0: goto counting;
    }
    DONE;
}

/* The fourth script: a count that starts high, and the flag */
void easer_fourth(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x620: put(O_DOES, 0); GO(0x630);
    case 0x638: put(F_COUNT, PAL(0x4700, 0x3B00)); /* fall through */
    counting:
        v = place_in_cycle(o) - (get(F_SPAN) + PAL(0x64, 0x53));
        push_one(is_less(v, 0));
        put(F_SHARE, v);
        GO(0x684);
    case 0x68C: note_if_near(o); GO(0x770);
    case 0x778: goto counting;
    }
    DONE;
}

/* Put in place by the pace, with the clock's step: the first keeps to a floor, the second changes the pace itself */
void easer_paces(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t a, b, c, lowest;
    switch (at) {
    case 0x940:
        a = get(0x60) + in_a_picture(get(0x84));
        b = get(0x64) + in_a_picture(get(0x88));
        c = get(0x68) + in_a_picture(get(0x8C));
        lowest = get(F_FLOOR);
        put(0x60, a); put(0x64, b); put(0x68, c);
        if (is_less(lowest, b)) goto speeds_up;
        put(0x64, lowest);
        GO(0x9C0);
    case 0x9C8:
    speeds_up:
        a = get(0x88) + in_a_picture(get(F_SPAN));
        b = get(O_TURN) + in_a_picture(0x155);
        put(0x88, a); put(O_TURN, b);
        DONE;
    }
    DONE;
}

/* Puffs of two things flung out beside it, which side depending on whether it has a length, when something has happened to it */
void easer_puffs(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0xA3C:
        if ((get(O_IS) & 0x20) == 0) GO(0xB8C);
        if (get(F_LENGTH) == 0) {
            w32(R[S6] + 0x0C, 0); w32(R[S6] + 0x08, 0); w32(R[S6] + 0x04, get(0x68));
            w32(R[S6] + 0x00, get(0x60) + 0xFFFEC000u);
            stack_moves(4);
            GO(0xA9C);
        }
        w32(R[S6] + 0x0C, get(F_LENGTH)); w32(R[S6] + 0x08, 0); w32(R[S6] + 0x04, get(0x68) + 0xFFFEC000u);
        w32(R[S6] + 0x00, get(0x60));
        stack_moves(4);
        GO(0xB30);
    case 0xAA4:
        w32(R[S6] + 0x0C, get(F_LENGTH)); w32(R[S6] + 0x08, 1); w32(R[S6] + 0x04, get(0x68));
        w32(R[S6] + 0x00, get(0x60) + 0x14000);
        stack_moves(4);
        GO(0xAE4);
    case 0xAEC: GO(0xB8C);
    case 0xB38:
        w32(R[S6] + 0x0C, get(F_LENGTH)); w32(R[S6] + 0x08, 1); w32(R[S6] + 0x04, get(0x68) + 0x14000);
        w32(R[S6] + 0x00, get(0x60));
        stack_moves(4);
        GO(0xB78);
    case 0xB80: GO(0xB8C);
    }
    DONE;
}

/* How far the one it follows has gone in height since it was set, and whether it is in reach: asks a question of another
 * script with the answer put on the stack */
void easer_measures(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t who, gap, dx, dz, answer;
    switch (at) {
    case 0xB94:
        if (!is_less(get(F_LAST) - get(F_FIRST), PAL(0x36, 0x39))) DONE;
        who = get(F_FOLLOWED);
        gap = r32(who + 0x64) - get(0x64);
        put(F_GAP, gap);
        if (!(!is_less(0x64000, gap) && !is_less(gap, 0xFFFE7000u))) DONE;
        dx = size_of(r32(who + 0x60) - get(0x60));
        dz = size_of(r32(who + 0x68) - get(0x68));
        if (get(F_LENGTH) != 0) {
            answer = !is_less(get(F_REACH), dx) && !is_less(0x32000, dz);
            w32(R[S6] + 4, answer); w32(R[S6], 0x6400); stack_moves(2);
            GO(0xC94);
        }
        answer = !is_less(0x32000, dx) && !is_less(get(F_REACH), dz);
        w32(R[S6] + 4, answer); w32(R[S6], 0x6400); stack_moves(2);
        GO(0xD24);
    case 0xC9C: case 0xD2C: DONE;
    }
    DONE;
}
