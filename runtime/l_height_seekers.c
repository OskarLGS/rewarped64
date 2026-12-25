/* Things that follow another object and are cued by what happens to it: a tally of whether the followed one is level with it,
 * a height that climbs towards a target in steps that grow, a turn about the vertical that eases towards the direction it
 * should face (angles are twelve bits, so differences are taken with the top bits cut off), a drift by a pace and a catch-up
 * with the one it follows. Written by hand from piece CC5592414C0AD34F, in three level files (docs/11, "The code of the
 * level files"). */
#include "stretch.h"
#include "stretch_divide.h"

enum {
    F_FOLLOWED = 0x54, F_ANSWER = 0xD4, F_SHARE = 0xD8, F_TARGET_HEIGHT = 0x150, F_RISE = 0x154, F_PLAIN = 0x15C,
    F_REACH = 0x148, F_SPIN = 0x140, F_FREEZE = 0x158, F_SPIN_REACH = 0x144, F_SPIN_TARGET = 0x160, F_BEARING = 0x70,
    F_BEARING_GOAL = 0x74, F_AGE = 0xDC, F_SINCE = 0xE0, F_KEEPS = 0xCC, F_LOW = 0xA0,
    Q_FLAGS = 0x100, Q_MORE_FLAGS = 0x108, Q_IS = O_IS, Q_AGE_AT = 0x110,
    G_SPECIAL = 0x1F8, SP_KIND = 0xB4, SP_SEEN = 0x50, KIND_NEAR = 0x110000
};

static inline uint32_t is_less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
static inline void push_one(uint32_t v) { w32(R[S6], v); stack_moves(1); }
static inline void push_pair(uint32_t low, uint32_t high) { w32(R[S6] + 4, high); w32(R[S6], low); stack_moves(2); }
/* A twelve-bit angle from the low bits of a word, taken as signed */
static inline uint32_t twelve_bits(uint32_t v) { return sar(v << 20, 20); }
static inline uint32_t keep_between(uint32_t v, uint32_t low, uint32_t high)
{
    if (is_less(high, v)) v = high;
    return is_less(v, low) ? low : v;
}

/* The followed one is out of what lifts it, and where the tally goes on: asked whether it is as high as this one is long */
static inline void ask_if_level(uint32_t o)
{
    const uint32_t who = get(F_FOLLOWED);
    push_pair(0, is_less(size_of(get(0x68) - r32(who + 0x68)), get(F_REACH)));
}

/* The first cue: after one of its two sets of pushes the answer comes back and it is told what to be doing */
void seeker_cues(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x000:
        if (r32(get(F_FOLLOWED) + Q_IS) & 1) goto level_with_it;
        if (get(F_PLAIN)) { push_one(0); GO(0x44); }
        push_one(0x6400);
        GO(0xA4);
    case 0x04C:
        if (get(F_ANSWER) == 0) goto level_with_it;
        w32(R[S6], 0xFFFFD800u); put(O_DOES, 0); stack_moves(1);
        GO(0x7C);
    case 0x084: goto level_with_it;
    case 0x0AC:
        if (get(F_ANSWER) == 0) goto level_with_it;
        w32(R[S6], 0xFFFFD800u); put(O_DOES, 0); stack_moves(1);
        GO(0xDC);
    case 0x0E4:
    level_with_it:
        ask_if_level(o);
        GO(0x138);
    }
    DONE;
}

/* Whether the thing it has been told to look at is of the near kind, and how far in front of it that is: if it is closer than
 * the wanted gap it is pushed back a quarter of the shortfall */
static inline void keep_gap_from_special(uint32_t o)
{
    const uint32_t special = game(G_SPECIAL);
    if (special == 0) return;
    put(SP_SEEN, special);
    if (r32(special + SP_KIND) != KIND_NEAR) return;
    const uint32_t gap = get(0x68) - r32(special + 0x68);
    put(F_SHARE, gap);
    if (is_less(gap, 0x32000)) put(0x68, get(0x68) + sar(0x32000 - gap, 2));
}

/* What it does when the followed one is plain and free: it settles, and where it is told so, climbs */
void seeker_settles(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t who, clear, a, climb, high;
    switch (at) {
    case 0x23C:
        if (get(O_IS) & 0x20) GO(0x25C);
        goto the_followed;
    case 0x264:
        put(F_RISE, get(F_SPIN_TARGET));
    the_followed:
        who = get(F_FOLLOWED);
        clear = (r32(who + Q_FLAGS) & 0x20) == 0 && r32(who + Q_MORE_FLAGS) == 0;
        if (clear && (r32(who + Q_IS) & 1) == 0) {
            if (get(F_PLAIN)) { push_one(0); GO(0x2EC); }
            push_one(0x6400);
            GO(0x358);
        }
        goto climbing;
    case 0x2F4:
        if (get(F_ANSWER) != 0) GO(0x30C);
        goto climbing;
    case 0x360:
        if (get(F_ANSWER) != 0) GO(0x378);
        goto climbing;
    case 0x320:
    case 0x38C:
        put(F_RISE, 0xFFFFD800u); put(O_DOES, 0); put(F_KEEPS, 0);
    climbing:
        a = get(0x64);
        if (get(F_TARGET_HEIGHT) == a) { keep_gap_from_special(o); GO(0x4BC); }
        climb = get(F_RISE) + 0x355;
        high = a + climb;
        push_one(is_less(get(F_TARGET_HEIGHT), high));
        put(0x64, high); put(F_RISE, climb);
        GO(0x3F8);
    }
    DONE;
}

/* The eased turn, from a bearing it is given on the stack: it first moves round by a half turn at times, then follows the
 * wanted bearing by a share that is kept small */
void seeker_turns(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, spin, a, share, bearing, near_it;
    switch (at) {
    case 0x400: w32(R[S6] + 4, 0x200); w32(R[S6], 0x2AA); stack_moves(2); GO(0x420);
    case 0x428:
        put(O_TURN, r32(R[S6] - 4));
        stack_moves(-1);
        keep_gap_from_special(o);
        GO(0x4BC);
    case 0x4C4:
        v = r32(R[S6] - 4);
        put(F_LOW, v);
        stack_moves(-1);
        if (get(F_FREEZE) == 0) {
            spin = get(F_SPIN);
            a = sar((v << 20) - (spin << 20), 20);
            put(F_SHARE, a);
            near_it = !is_less(size_of(a), 0x400);
            if (near_it) near_it = !is_less(size_of(get(0x68) - r32(get(F_FOLLOWED) + 0x68)), get(F_SPIN_REACH));
            put(F_ANSWER, near_it);
            if (near_it) put(F_SPIN, (spin + 0x800) & 0xFFF);
        }
        spin = get(F_SPIN);
        a = sar((v << 20) - (spin << 20), 20);
        share = keep_between(a, 0xFFFFFF56u, 0xAA);
        bearing = get(F_BEARING);
        share = keep_between(sar(sar(((share + spin) << 20) - (bearing << 20), 20), 2), 0xFFFFFF78u, 0x88);
        put(F_SHARE, share);
        put(F_BEARING_GOAL, (bearing + share) & 0xFFF);
        put(F_BEARING, (bearing + share) & 0xFFF);
        DONE;
    }
    DONE;
}

/* Left to drift by a pace; and the one set to what the caller says */
void seeker_drifts(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t a, b, held;
    switch (at) {
    case 0xA38:
        a = get(F_BEARING_GOAL) + get(0x98);
        b = get(0x78) + get(0x9C);
        held = !is_less(get(F_AGE) - get(F_SINCE), 0x3C);
        put(F_BEARING_GOAL, a); put(0x7C, b); put(0x78, b);
        if (!held) DONE;
        w32(R[S6] + 8, 0x199); w32(R[S6] + 4, 0x1000); w32(R[S6], (uint32_t)(int32_t)(int16_t)mem_r16(o + 0x20));
        stack_moves(3);
        GO(0xAAC);
    case 0xAB4: mem_w16(o + 0x20, r32(R[S6] - 4)); stack_moves(-1); DONE;
    case 0xAD4: put(0x134, r32(R[S7] - 4)); put(O_DOES, 0x8044); GO(0xAEC);
    }
    DONE;
}

/* While the conditions for it hold, it carries the one it follows along by its own pace, and then it takes its place and look */
void seeker_carries(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t who, y, step, carry;
    switch (at) {
    case 0xB08:
    again:
        who = get(F_FOLLOWED);
        y = get(0x64);
        carry = get(F_ANSWER) != get(0xF8) - 0x100 && is_less(get(F_AGE) - r32(who + Q_AGE_AT), 6)
                && (get(O_IS) & 0x200) == 0 && is_less(get(0xFC) + 0xFFFE7000u, y) && is_less(y, get(0xFC) + 0x19000);
        if (carry) GO(0xBCC);
        goto takes_its_place;
    case 0xBD4:
        who = get(F_FOLLOWED);
        step = r32(S_STEP);
        w32(who + 0x60, r32(who + 0x60) + sar(get(0x84) * step, 10));
        w32(who + 0x64, r32(who + 0x64) + sar(get(0x88) * step, 10));
        w32(who + 0x68, r32(who + 0x68) + sar(get(0x8C) * step, 10));
    takes_its_place:
        who = get(F_FOLLOWED);
        put(0x60, r32(who + 0x60)); put(0x64, r32(who + 0x64)); put(0x68, r32(who + 0x68));
        put(0xE8, 0);
        GO(0xC68);
    case 0xC70: goto again;
    }
    DONE;
}
