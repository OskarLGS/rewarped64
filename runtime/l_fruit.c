/* The fruit that lies about to be picked up (docs/11, "The code of the level files"). The same code is in three pieces, the
 * rest of which is not the same; in two of them the last part is a few words farther on. Written by hand from
 * CA97828C857AB33D, AEC6912C2DF3C6E6 and C5B00D5A5A5A7E84. */
#include "disc.h"
#include "stretch.h"

/* It turns at each picture, all of them alike, until something asks for more */
void fruit_turns(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w;
    switch (at) {
    case 0x000: push2(o, get(O_IS) & 0x20); GO(0x028);
    case 0x034: put(0xD8, pop()); GO(0x050);
    case 0x058: w32(TOP, !(get(0xD8) == r32(TOP) || get(0xB4) == 0x40016)); GO(0x098);
    case 0x0A0: v = pop(); w = pop(); if (!(v | w | get(0x174))) DONE; push2(0x20, 0u - 0xC00); push2(0x1000 - get(0xA4), 0x2800); GO(0x104);
    case 0x110: DONE;
    }
}

/* It bounces up from where it lies, slower each time, and is pulled down by the clock */
void fruit_bounces(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w;
    switch (at) {
    case 0x66C: push2(get(O_SPEED + 4), 0xA00); GO(0x68C);
    case 0x694: v = pop(); put(O_AT + 4, v); if (v == get(O_SPEED + 4)) GO(0x6C4); break;
    case 0x6D0:
        v = pop(); w = pop();
        if ((int32_t)v >= (int32_t)w) GO(0x784);
        if (i32(S_PICTURE) % PAL(4, 3)) break;
        if (get(0xB4) == 0x4000D) GO(0x730);
        GO(0x74C);
    case 0x744: GO(0x74C);
    case 0x754: w32(TOP, r32(TOP) + 0x100); GO(0x76C);
    case 0x774: case 0x790: break;
    }
    if (get(0xB4) == 0x4000F) put(O_TURN + 4, get(O_TURN + 4) + in_a_picture(0x800));
    DONE;
}

/* One that another object carries about with it, at a distance: it follows it, and is lit by which way it goes */
static void carried(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t who = get(O_FROM);
    uint32_t v, w;
    static const uint16_t from_behind[4][3] = { { 0x1FF, 0x190, 0 }, { 0x1FF, 0x190, 0 }, { 0x1FF, 0, 0 }, { 0x1FF, 0, 0 } };
    static const uint16_t from_ahead[4][3] = { { 0xA0, 0x8B, 0x60 }, { 0xA0, 0x8B, 0x60 }, { 0xA0, 0x60, 6 }, { 0xA0, 0x60, 6 } };
    const uint16_t (*light)[3];
    switch (at) {
    case 0x3850:
        put(O_AT, r32(who + O_AT) + get(0x198));
        if (get(0x1A0) == 1) GO(0x3890);
        put(O_AT + 4, r32(who + O_AT + 4) + get(0x19C));
        __attribute__((fallthrough));
    case 0x389C:
        v = get(0x18C);
        if (r32(who + 0xE4) == v) {
            w = get(0x1A0);
            if (w) { v = get(O_AT + 4); put(0x5C, w); w32(w + O_AT + 4, v); }
            GO(0x3900);
        }
        light = (int32_t)v < 0 ? from_behind : from_ahead;
        for (v = 0; v < 12; v++) mem_w16(o + 0x28 + v * 2, light[0][v]);
        __attribute__((fallthrough));
    case 0x3908: DONE;
    }
}
/* Its places in each of the three */
void fruit_carried(uint32_t at, uint32_t base) { carried(at, base); }
void fruit_carried_2(uint32_t at, uint32_t base) { carried(at + 0x78, base - 0x78); }
void fruit_carried_3(uint32_t at, uint32_t base) { carried(at + 0xC, base - 0xC); }
