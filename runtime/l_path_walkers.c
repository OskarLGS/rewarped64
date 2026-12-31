/* Things that walk along a path of waypoints kept in a table: they step from one to the next as their height crosses the
 * next one's, keep their place on the way by what share of the leg they have covered, ease their side to what they are asked
 * and turn to a heading in twelve-bit angles. Written by hand from piece D772A70915B52164, in two level files (docs/11,
 * "The code of the level files"). */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    F_FOLLOWED = 0x54, F_TABLE = 0x140, F_FALLBACK = 0x144, F_SHARE = 0xD8, F_ANSWER = 0xD4,
    F_ON_THE_LEG = 0xF4, F_LIMIT = 0xF8, F_PAST_LEG = 0x160, F_AT_LEG = 0x170, F_HERE_Y = 0x16C, F_NEXT_Y = 0x17C,
    F_HERE_A = 0x168, F_NEXT_A = 0x178, F_HERE_B = 0x164, F_NEXT_B = 0x174,
    F_BEARING = 0x70, F_FACING = 0x94, Q_FLAGS = 0x100
};

static inline uint32_t is_less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
static inline void push_one(uint32_t v) { w32(R[S6], v); stack_moves(1); }
static inline uint32_t twelve_bits_apart(uint32_t a, uint32_t b) { return sar((a << 20) - (b << 20), 20); }
static inline uint32_t keep_between(uint32_t v, uint32_t low, uint32_t high)
{
    if (is_less(high, v)) v = high;
    return is_less(v, low) ? low : v;
}
/* The heading is eased a quarter of the way towards a new one, which is kept */
static inline void ease_heading(uint32_t o, uint32_t to)
{
    const uint32_t from = get(F_BEARING);
    put(F_FACING, to);
    put(F_BEARING, (from + sar(twelve_bits_apart(to, from), 2)) & 0xFFF);
}

/* The steps along the path: where the next waypoint is crossed it takes the next leg, and between them it works out how far
 * along the leg it is */
void walker_steps(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, y, limit, leg, a1, t1, share, x, reach, ahead;
    switch (at) {
    case 0x000:
    next_leg:
        v = get(F_NEXT_Y); y = get(0x68);
        if (is_less(v, y)) {
            limit = get(F_LIMIT); leg = get(F_AT_LEG);
            if (!is_less(leg, sar(limit, 8))) { put(0x68, v); goto along; }
            a1 = get(F_NEXT_A); t1 = get(F_NEXT_B);
            {
                const uint32_t next = leg + 1, high = next << 8;
                put(F_HERE_Y, v); put(F_HERE_A, a1); put(F_PAST_LEG, leg); put(F_HERE_B, t1);
                put(F_AT_LEG, next); put(F_SHARE, high);
                if (!is_less(high, limit)) put(F_SHARE, limit - 1);
            }
            GO(0x94);
        }
        a1 = get(F_HERE_Y);
        if (!is_less(y, a1)) goto along;
        leg = get(F_PAST_LEG);
        if (is_less(leg, 1)) { put(0x68, a1); goto along; }
        {
            const uint32_t held_a = get(F_HERE_A), held_b = get(F_HERE_B);
            w32(R[S6], (leg - 1) << 8);
            put(F_NEXT_B, held_b); put(F_NEXT_Y, a1); put(F_AT_LEG, leg); put(F_NEXT_A, held_a); put(F_PAST_LEG, leg - 1);
            stack_moves(1);
        }
        GO(0x160);
    case 0x09C:
        put(F_NEXT_A, get(0x9C)); put(F_NEXT_Y, get(0xA4));
        put(F_NEXT_B, get(F_TABLE) ? r32(sar(get(F_AT_LEG) << 8, 6) + get(F_TABLE)) : get(F_FALLBACK));
        goto next_leg;
    case 0x168:
        put(F_HERE_A, get(0x9C)); put(F_HERE_Y, get(0xA4));
        put(F_HERE_B, get(F_TABLE) ? r32(sar(get(F_PAST_LEG) << 8, 6) + get(F_TABLE)) : get(F_FALLBACK));
        goto next_leg;
    along:
        w32(OWN(0), 0); w32(OWN(1), 0);
        stack_moves(2);
        {
            const uint32_t here = get(F_HERE_Y);
            share = divide((get(0x68) - here) << 8, get(F_NEXT_Y) - here);
            v = (get(F_PAST_LEG) << 8) + share;
            w32(OWN(0), share);
            put(F_ON_THE_LEG, v);
            if (!is_less(v, get(F_LIMIT))) put(F_ON_THE_LEG, get(F_LIMIT) - 1);
        }
        GO(0x258);
    case 0x260:
        {
            const uint32_t y_now = get(0xA4), b = get(F_HERE_B);
            x = b + sar((get(F_NEXT_B) - b) * r32(OWN(0)), 8);
            reach = get(0x9C);
            ahead = get(0x60) - reach;
            put(0x68, y_now);
            w32(OWN(1), x);
            put(F_SHARE, ahead);
            put(F_SHARE, keep_between(ahead, 0u - x, x));
            put(0x60, reach + get(F_SHARE));
            stack_moves(-2);
        }
        DONE;
    }
    DONE;
}

/* The leg of the heading, eased, with the answer put on the stack: whether it has reached and is not held */
void walker_heads(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x33C: GO(0x344);
    case 0x34C:
        v = get(0x14C);
        w32(R[S6] - 4, !is_less(v, r32(R[S6] - 4)) && (r32(get(F_FOLLOWED) + Q_FLAGS) & 0x20) == 0);
        GO(0x390);
    case 0x39C:
        v = r32(R[S6] - 4);
        ease_heading(o, v);
        stack_moves(-1);
        DONE;
    }
    DONE;
}

/* Brought into step with something it chases: the asks of it, and the pace to its side kept to what the pace of its own
 * allows */
void walker_chases(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, who, a, b, d, x, z;
    switch (at) {
    case 0x440: push_one(PAL(0x69, 0x57)); GO(0x458);
    case 0x460:
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0); w32(OWN(3), 0); w32(OWN(4), 0);
        stack_moves(5);
        GO(0x49C);
    case 0x4A4:
        v = r32(R[S6] - 4);
        w32(R[S6] - 4, !is_less(0x23000, v) && (r32(get(F_FOLLOWED) + Q_FLAGS) & 0x20) == 0);
        w32(OWN(2), v);
        GO(0x4EC);
    case 0x4F4:
        who = get(F_FOLLOWED);
        if (!is_less(r32(OWN(2)), get(0x150)) || (r32(who + Q_FLAGS) & 0x20)) {
            a = get(0x158); b = get(0x15C);
            x = a - get(0x60); z = b - get(0x68);
            w32(OWN(3), a); w32(OWN(4), b);
            put(0x9C, x); put(0xA4, z);
            put(F_ANSWER, !is_less(0xC800, size_of(x)));
            if (get(F_ANSWER)) put(F_ANSWER, !is_less(0xC800, size_of(z)));
            if (!get(F_ANSWER)) put(F_ANSWER, 0);
            GO(0x5AC);
        }
        w32(OWN(3), r32(who + 0x60)); w32(OWN(4), r32(who + 0x68));
        GO(0x5EC);
    case 0x5B8:
        v = r32(R[S6] - 4);
        put(F_FACING, v);
        stack_moves(-1);
        goto turns;
    case 0x5F4:
        v = r32(R[S6] - 4);
        stack_moves(-1);
    turns:
        put(F_SHARE, sar(get(0x148), 8));
        ease_heading(o, v);
        GO(0x640);
    case 0x648:
        v = r32(R[S6] - 4);
        w32(OWN(1), sar(get(F_SHARE) * v, 4));
        stack_moves(-1);
        GO(0x674);
    case 0x67C:
        v = sar(get(F_SHARE) * r32(R[S6] - 4), 4);
        x = get(0x60); z = get(0x68);
        a = r32(OWN(3)) - x; b = r32(OWN(4)) - z;
        d = is_less(size_of(v), size_of(a)) || is_less(size_of(r32(OWN(1))), size_of(b));
        w32(OWN(0), v); put(0x84, a); put(0x8C, b);
        stack_moves(-1);
        if (d) { put(0x84, v); put(0x8C, r32(OWN(1))); }
        put(0x60, x + get(0x84)); put(0x68, z + get(0x8C));
        GO(0x744);
    }
    DONE;
}
