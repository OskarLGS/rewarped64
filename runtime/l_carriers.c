/* Things that carry another object, or ride with it, and keep it in check: a picture counter that runs backwards round a
 * cycle, a wait for what they carry to be gone, and a limit on how fast the carried one may go, by what it wears or does
 * (docs/11, "The code of the level files"). The piece is in two level files. Written by hand from piece FE626E0A13E0971E. */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum { C_COUNTER = O_STEP_OF, C_ROUND = PAL(0x4000, 0x3500), C_BACK_ONE = PAL(0x3F00, 0x3400), C_WANTED = 0xE8,
       CARRIED_FLAGS = 0x100, CARRIED_MODE = 0x108 };

/* The picture counter goes back by 0x100, round a cycle of 0x4000 */
static inline void counter_goes_back(uint32_t o) { put(C_COUNTER, PAL((get(C_COUNTER) + C_BACK_ONE) & (C_ROUND - 1), remainder_of(get(C_COUNTER) + C_BACK_ONE, C_ROUND))); }

/* The counter steps back once: when the script's answer is the one wanted, or from "nothing" at 0x44, or at once at 0x78;
 * any other answer leaves it as it is */
void carrier_counts(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x00: GO(0x08);
    case 0x10: {
        const uint32_t same = get(C_WANTED) == r32(TOP);
        stack_moves(-1);
        if (!same) GO(0x3C);
        break;
    }
    case 0x44: put(C_COUNTER, 0u - O_NEVER); break;
    case 0x78: break;
    case 0x8C: GO(0x94);
    }
    counter_goes_back(o);
    GO(0x6C);
}

/* What it carries: asked about until the counter is nothing and nothing is carried (the places 0xC8 and 0xE4 first look) */
void carrier_waits(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at != 0xA4 && get(C_COUNTER) == 0 && get(O_CARRIED) == 0) GO(0x118);
    if (!get(O_CARRIED)) GO(0xD8);
    GO(0xBC);
}

/* The carried one's pace is cut to a limit that depends on what it wears or does: one thing at 0x10 in its state, one at
 * 0x80000, the mode 5, one at 0x2000000, or none of them; the limit is kept in its own pace word too */
void carrier_limits(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t carried = get(O_CARRIED);
    uint32_t flags, limit;
    (void)at; (void)base;
    if (!carried) DONE;
    flags = r32(carried + CARRIED_FLAGS);
    if (flags & 0x10) limit = 0x89800;
    else if (flags & 0x80000) limit = 0xBB800;
    else if (r32(carried + CARRIED_MODE) == 5) limit = 0xC8000;
    else if (flags & 0x2000000) limit = 0x12C000;
    else limit = 0x32000;
    put(O_PACE, limit);
    if ((int32_t)limit < (int32_t)r32(carried + O_PACE)) w32(carried + O_PACE, limit);
    DONE;
}
