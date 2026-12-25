/* The dark patch on the ground under an object (docs/11, "The code of the level files"): where who throws it is, on
 * the ground that is under him, and smaller the higher he is. Written by hand from piece 1E05AD9BF2584824. */
#include "stretch.h"

enum { FLOOR_FOUND = 0xA0, AT_FIRST = 0x19C, HIGHER = 0x1A8, LARGEST = 0x1B0, FOUND = 0x134, HIS_FLOOR = 0x13C };

void shadow_each_picture(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t who = get(O_FROM);
    uint32_t v, does;
    switch (at) {
    case 0x000: /* first to his feet, to look for ground from there */
        put(0x118, r32(who + 0x118) + get(HIGHER));
        put(AT_FIRST, get(O_AT + 4));
        put(O_DOES, get(O_DOES) & ~0x100u);
        put(O_AT, r32(who + O_AT)); put(O_AT + 8, r32(who + O_AT + 8)); put(O_AT + 4, r32(who + O_AT + 4) + get(O_FLOOR));
        GO(0x064);
    case 0x070:
        v = get(O_WAIT); does = r32(who + O_DOES);
        put(FOUND, v);
        if (!v || !(does & 0x04000000) || (r32(who + O_IS) & 0x800000) || (does & 0x100)) { /* none, or he has none: not drawn */
            w32(who + HIS_FLOOR, 0x80000001);
            put(O_DOES, get(O_DOES) | 0x100);
            goto size;
        }
        v = get(FLOOR_FOUND);
        if ((int32_t)size_of(get(AT_FIRST) - v) <= 0xC800) { push2(v, 0x2800); GO(0x12C); } /* near the last: it goes there step by step */
        put(O_AT + 4, v);
        goto on_the_floor;
    case 0x134: put(O_AT + 4, pop());
on_the_floor:
        w32(who + HIS_FLOOR, get(O_AT + 4));
size:
        if ((get(FOUND) >> 4 & 0x3F) == 4) w32(who + O_IS, r32(who + O_IS) & ~0x800000u);
        if (r32(who + O_IS) & 1) put(O_AT + 4, r32(who + O_AT + 4));
        put(O_AT, r32(who + O_AT)); put(O_AT + 8, r32(who + O_AT + 8)); put(O_TURN + 4, r32(who + O_TURN + 4));
        v = get(LARGEST) - sar(size_of(get(O_AT + 4) - r32(who + O_AT + 4)), 8);
        if ((int32_t)v < 0x800) v = 0x800;
        put(O_SIZE + 4, v); put(O_SIZE + 8, v); put(O_SIZE, v);
        DONE;
    }
}
