/* Things that go on moving at a pace of their own and slow down when they are near something, in thirty-eight level files
 * (docs/11, "The code of the level files"). The one piece is common to nearly every level. Written by hand from piece
 * E40A39D7D1F02CA3. */
#include "stretch.h"

enum { D_PACE = 0xD8, D_DRAG = 0x88, D_LIMIT_FROM = 0x1A0, D_MADE_AT = 0x74, D_OWN_KIND = 0xB4, G_OPTIONS = 0x10,
       IS_NEW = 0x20, THE_OPTION = 0x100000, NEAR_RANGE = 0x32000 };

/* The game's option word, kept to the bit that matters, is put on the stack for the script to ask about */
static uint32_t asks_the_option(uint32_t o, uint32_t goes_on_at)
{
    (void)o;
    push(r32(r32(S_GAME) + G_OPTIONS) & THE_OPTION);
    return goes_on_at;
}

/* Its pace is given a number to begin at when it is new; and each of three amounts is given with the pace beside it */
void drifter_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x00: {
        const uint32_t flag = get(O_IS) & IS_NEW;
        if (flag) { put(D_PACE, 0x4CC); GO(asks_the_option(o, 0x11C)); }
        push2(get(D_PACE), 0xF5);
        GO(0x48);
    }
    case 0x50: case 0x80: {
        const uint32_t v = r32(TOP), pace = get(D_PACE), s = R[S6];
        w32(s, 0xF5); w32(s - 4, pace);
        put(at == 0x50 ? 0x78 : 0x7C, v);
        stack_moves(1);
        GO(at + 0x28);
    }
    case 0xB0: {
        const uint32_t v = r32(TOP), since = get(O_SINCE) - get(0xE0);
        put(0x80, v);
        stack_moves(-1);
        if ((int32_t)since >= (int32_t)get(O_REACH)) put(D_PACE, 0);
        GO(asks_the_option(o, 0x11C));
    }
    }
    DONE;
}

/* A new one does nothing. Else its drag goes on by its pace, in the step of the clock, it rises a little, and while it is below
 * the height of what it holds less 0x32000 its three sizes shrink */
void drifter_moves(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t drag = sar(get(D_PACE) * r32(S_STEP), 10) + get(D_DRAG);
    (void)at; (void)base;
    if (get(O_IS) & IS_NEW) DONE;
    put(D_DRAG, drag); put(0x70, get(0x70) + 0x16);
    if ((int32_t)get(O_AT + 4) < (int32_t)(get(D_LIMIT_FROM) - NEAR_RANGE)) {
        put(0x78, get(0x78) - 0x333); put(0x7C, get(0x7C) - 0x333); put(0x80, get(0x80) - 0x333);
    }
    DONE;
}

/* Each picture it grows older and, when it has waited and is of the one kind, its three speeds are cut to a fraction (0xB3
 * of 0x100); then the script is asked about the option */
void drifter_slows(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t waited = (int32_t)(get(O_SINCE) - get(0xE0)) >= 1, same = get(D_OWN_KIND) == 0x50005;
    (void)at;
    put(D_MADE_AT, get(D_MADE_AT) + 0x71);
    if (waited && same) {
        put(O_SPEED, sar(get(O_SPEED) * 0xB3, 8)); put(O_SPEED + 4, sar(get(O_SPEED + 4) * 0xB3, 8));
        put(O_SPEED + 8, sar(get(O_SPEED + 8) * 0xB3, 8));
    }
    GO(asks_the_option(o, 0x4B4));
}
