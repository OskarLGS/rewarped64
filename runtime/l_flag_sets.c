/* Sets of forty flags, kept as two words (the low thirty-two and the rest), that a script goes through bit by bit asking the
 * game to do something for each one that is set, splits into eight groups of five and tells apart, and a flag's name that
 * picks the place and the light of a thing beside the one that made it. Written by hand from piece D62551D016E0424E, in one
 * level file (docs/11, "The code of the level files"). */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    F_ANSWER = 0xD4, F_SET_LOW = 0x9C, F_SET_HIGH = 0xA0, F_COUNT = 0xEC, F_NAME = 0xE4, F_DONE = 0xE8, F_FLAGS = 0x120,
    Q_LOW = 0x9C, Q_HIGH = 0xA0
};

static inline uint32_t is_less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
/* The bit for a number: shifted left by it, or, for a negative one, down by its size (so only the number's last bit may
 * make one) */
static inline uint32_t bit_of(uint32_t n)
{
    return (int32_t)n >= 0 ? 1u << (n & 31) : 1u >> ((0u - n) & 31);
}
/* The flag with this number in a pair of words: the first thirty-two are in the low word, the others in the high one */
static inline uint32_t flag_in(uint32_t low, uint32_t high, uint32_t n)
{
    return is_less(n, 0x20) ? low & bit_of(n) : high & bit_of(n - 0x20);
}

/* The walk over the flags of a set given as arguments: for each set one it calls out to the game with the flag's number and
 * the third argument; the call comes back to 0xF4 */
void flags_walk(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t i, hit;
    switch (at) {
    case 0x000: GO(0x008);
    case 0x010: put(F_DONE, 0); GO(0x020);
    case 0x028:
        w32(R[S6], 0); stack_moves(1);
    next_flag:
        i = r32(OWN(0));
        w32(OWN(1), i);
        stack_moves(1);
        hit = flag_in(r32(ARG(3)), r32(ARG(2)), i);
        put(F_ANSWER, hit);
        stack_moves(-1);
        if (hit) {
            w32(R[S6] + 4, r32(ARG(1))); w32(R[S6], r32(OWN(0)));
            stack_moves(2);
            GO(0x0EC);
        }
        /* fall through */
    case 0x0F4:
        i = r32(OWN(0)) + 1;
        w32(OWN(0), i);
        if (is_less(i, 0x28)) goto next_flag;
        stack_moves(-1);
        GO(0x120);
    case 0x12C:
        w32(R[S6] + 4, ~r32(ARG(1))); w32(R[S6], ~r32(ARG(2)));
        stack_moves(2);
        GO(0x15C);
    }
    DONE;
}

/* The same walk over the flags that are not in the set but are in a group of five, one group after another: first the group's
 * own flags are taken out of the ones asked for by the game's own sets, then each that is left is handed over with a one */
void flags_by_groups(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t j, k, hit, low, high, mine, theirs;
    switch (at) {
    case 0x168:
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0); w32(OWN(3), 0);
        stack_moves(4);
        w32(R[S6], 0); stack_moves(1);
    next_group:
        j = r32(OWN(4));
        w32(OWN(5), j);
        stack_moves(1);
        switch (j) {
        case 0: w32(OWN(2), 0x1F); w32(OWN(3), 0); break;
        case 1: w32(OWN(2), 0x3E0); w32(OWN(3), 0); break;
        case 2: w32(OWN(2), 0x7C00); w32(OWN(3), 0); break;
        case 3: w32(OWN(2), 0xF8000); w32(OWN(3), 0); break;
        case 4: w32(OWN(2), 0x1F00000); w32(OWN(3), 0); break;
        case 5: w32(OWN(2), 0x3E000000); w32(OWN(3), 0); break;
        case 6: w32(OWN(2), 0xC0000000u); w32(OWN(3), 7); break;
        case 7: w32(OWN(2), 0); w32(OWN(3), 0xF8); break;
        default: break;
        }
        low = r32(OWN(2)); high = r32(OWN(3));
        mine = r32(ARG(2)); theirs = r32(ARG(1));
        w32(R[S6], ~theirs & high); w32(R[S6] - 4, ~mine & low);
        w32(OWN(0), mine & low); w32(OWN(1), theirs & high);
        stack_moves(1);
        GO(0x364);
    case 0x36C:
        low = r32(OWN(0)) & ~get(Q_LOW);
        high = r32(OWN(1)) & ~get(Q_HIGH);
        w32(R[S6], 0); w32(OWN(0), low); w32(OWN(1), high);
        stack_moves(1);
    next_flag:
        k = r32(OWN(5));
        w32(OWN(6), k);
        stack_moves(1);
        hit = flag_in(r32(OWN(0)), r32(OWN(1)), k);
        put(F_ANSWER, hit);
        stack_moves(-1);
        if (hit) {
            w32(R[S6] + 4, 1); w32(R[S6], r32(OWN(5)));
            stack_moves(2);
            GO(0x468);
        }
        /* fall through */
    case 0x470:
        k = r32(OWN(5)) + 1;
        w32(OWN(5), k);
        if (is_less(k, 0x28)) goto next_flag;
        put(F_DONE, 0);
        stack_moves(-1);
        GO(0x4A4);
    case 0x4AC:
        j = r32(OWN(4)) + 1;
        w32(OWN(4), j);
        if (is_less(j, 8)) goto next_group;
        stack_moves(-5);
        GO(0x4D8);
    }
    DONE;
}

/* The flag's number picks the place of the thing it makes, beside the one that made it: a column and a row of five wide
 * and as far apart as the game's units say, and puts its flag among those of the maker */
void flags_name(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t n, a1, who, place_x, place_z;
    switch (at) {
    case 0x4E4:
        n = r32(ARG(2));
        put(F_NAME, n);
        if (divide(n, 5) == 7) GO(0x510);
        GO(0x528);
    case 0x518:
    case 0x530:
        put(F_COUNT, PAL(0x900, 0x700));
        n = get(F_NAME);
        a1 = 0;
        if (is_less(n, 0x20)) { a1 = bit_of(n); put(F_SET_LOW, a1); put(F_SET_HIGH, 0); }
        else put(F_SET_HIGH, bit_of(n - 0x20));
        who = get(O_FROM);
        place_x = r32(who + 0x60) + remainder_of(n, 5) * 0x32000;
        place_z = r32(who + 0x68) + divide(n, 5) * 0x32000;
        {
            const uint32_t theirs_low = r32(who + Q_LOW) | a1, theirs_high = r32(who + Q_HIGH) | get(F_SET_HIGH);
            const uint32_t shown = r32(ARG(1));
            put(F_SET_LOW, a1); put(0x60, place_x); put(0x68, place_z);
            w32(who + Q_LOW, theirs_low); w32(who + Q_HIGH, theirs_high);
            if (shown == 0) { put(O_DOES, 0x20010); put(F_COUNT, 0); GO(0x700); }
        }
        put(F_FLAGS, (get(F_FLAGS) & 0xFF00FFFFu) | 0x70000);
        w32(R[S6], 0x1000);
        stack_moves(1);
        put(O_DOES, 0x20010);
        mem_w16(o + 0x20, r32(OWN(0)));
        GO(0x674);
    }
    DONE;
}

/* The glow fades by a step a picture; when it is gone the flag of the picture is taken off and it stops asking */
void flags_fade(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t count, left;
    switch (at) {
    case 0x67C:
        count = get(F_COUNT) - 0x100;
        put(F_COUNT, count);
        if (is_less(count, 0)) count = 0;
        left = r32(OWN(0)) - PAL(0x199, 0x200);
        put(F_COUNT, count);
        w32(OWN(0), left);
        if (!is_less(left, 0)) { mem_w16(o + 0x20, left); GO(0x674); }
        mem_w16(o + 0x20, 0);
        put(F_FLAGS, get(F_FLAGS) & 0xFF00FFFFu);
        stack_moves(-1);
        put(O_DOES, 0x20010); put(F_COUNT, 0);
        GO(0x700);
    case 0x708: GO(0x700);
    }
    DONE;
}
