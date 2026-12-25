/* The shadow that keeps its owner's size and only follows him over the ground (docs/11, "The code of the level files"): the
 * same walk as l_shadow.c, with its fields elsewhere and no size to work out. The piece is in two level files. Written by
 * hand from piece DCEDC5A21F92B6A0. */
#include "stretch.h"

enum { FLOOR_FOUND = 0xA0, AT_FIRST = 0x164, HIGHER = 0x15C, FOUND = 0x134, HIS_FLOOR = 0x13C };

void flat_shadow_each_picture(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t who = get(O_FROM);
    uint32_t v;
    switch (at) {
    case 0x000: /* first to his feet, to look for ground from there */
        put(0x118, r32(who + 0x118) + get(HIGHER));
        put(AT_FIRST, get(O_AT + 4));
        put(O_DOES, get(O_DOES) & ~0x100u);
        put(O_AT, r32(who + O_AT)); put(O_AT + 8, r32(who + O_AT + 8)); put(O_AT + 4, r32(who + O_AT + 4) + get(O_FLOOR));
        GO(0x064);
    case 0x070:
        v = get(O_WAIT);
        put(FOUND, v);
        if (!v || !(r32(who + O_DOES) & 0x04000000) || (r32(who + O_IS) & 0x800000)) { /* none, or he has none: not drawn */
            w32(who + HIS_FLOOR, 0x80000001);
            put(O_DOES, get(O_DOES) | 0x100);
            break;
        }
        v = get(FLOOR_FOUND);
        if ((int32_t)size_of(get(AT_FIRST) - v) <= 0xC800) { push2(v, 0x2800); GO(0x118); } /* near the last: step by step */
        put(O_AT + 4, v);
        w32(who + HIS_FLOOR, v);
        break;
    case 0x120:
        put(O_AT + 4, pop());
        w32(who + HIS_FLOOR, get(O_AT + 4));
        break;
    }
    if ((get(FOUND) >> 4 & 0x3F) == 4) w32(who + O_IS, r32(who + O_IS) & ~0x800000u);
    if (r32(who + O_IS) & 1) put(O_AT + 4, r32(who + O_AT + 4));
    put(O_AT, r32(who + O_AT)); put(O_AT + 8, r32(who + O_AT + 8)); put(O_TURN + 4, r32(who + O_TURN + 4));
    DONE;
}
