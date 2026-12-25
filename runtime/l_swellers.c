/* Something that swells each picture by a little more than a hundredth while it tilts, one way or the other, by a fixed
 * pace (docs/11, "The code of the level files"). The piece is in one level file. Written by hand from piece
 * C80C085EC1C6B3EE. */
#include "stretch.h"

void sweller_each_picture(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t tilt = get(O_TURN + 8) + in_a_picture(get(0x14C) ? 0u - 0x400 : 0x400);
    (void)at; (void)base;
    put(O_TURN + 8, tilt);
    put(O_SIZE, sar(get(O_SIZE) * 0x102, 8));
    put(O_SIZE + 4, sar(get(O_SIZE + 4) * 0x102, 8));
    put(O_SIZE + 8, sar(get(O_SIZE + 8) * 0x102, 8));
    DONE;
}
