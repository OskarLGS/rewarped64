/* Something that lifts the one it watches: when that one is within reach beside it (its third coordinate, from a long way
 * behind to a little ahead), and within a band of height, the watched one is put at a fixed height above this one
 * (docs/11, "The code of the level files"). The piece is in one level file. Written by hand from piece 7BDD0DFFC4129C6D. */
#include "stretch.h"

enum { L_WATCHED = 0x54, L_BESIDE = 0xA4, L_APART_IN_HEIGHT = 0xA0, L_AHEAD = 0x1F400, L_BEHIND = -0x64000,
       L_HIGH = 0x25800, L_LOW = -0x38400 };

void lifter_asks(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t watched = get(L_WATCHED);
    uint32_t beside, apart;
    int within;
    if (at == 0x0C4) DONE;
    beside = r32(watched + O_AT + 8) - get(O_AT + 8);
    put(L_BESIDE, beside);
    within = (int32_t)beside <= L_AHEAD && (int32_t)beside >= L_BEHIND;
    put(O_WAIT, within);
    if (!within) DONE;
    apart = r32(watched + O_AT + 4) - get(O_AT + 4);
    put(L_APART_IN_HEIGHT, apart);
    if (!((int32_t)apart > L_LOW && (int32_t)apart < L_HIGH)) DONE;
    w32(watched + O_AT + 4, get(O_AT + 4) + L_HIGH);
    GO(0xBC);
}
