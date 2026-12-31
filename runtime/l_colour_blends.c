/* Something that brings its colour towards a number of its own, by the script's own step (docs/11, "The code of the level
 * files"): the colour word is handed over with the whole it is taken from and the share to bring it to, and what comes
 * back is its new colour. The piece is in two level files. Written by hand from piece A0F065AE8142D682. */
#include "disc.h"
#include "stretch.h"

void colour_blend(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0x000) {
        push3((uint32_t)i16(o + O_COLOUR), 0x1000, PAL(0x2AA, 0x333));
        GO(0x28);
    }
    mem_w16(o + O_COLOUR, pop());
    DONE;
}
