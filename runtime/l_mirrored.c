/* Things that may be drawn the wrong way round: the script gives a size that may be negative, and the thing takes it on one
 * axis as it comes and on the next without its sign, the colour word's low byte becoming 3 (docs/11, "The code of the level
 * files"). The piece is in one level file. Written by hand from piece F06D2BAD1D62CA98. */
#include "disc.h"
#include "stretch.h"

enum { M_TIME = 0x118, M_COLOURS = 0x120, M_TURN_NOW = 0x400, M_SHOWN_TIME = 0x18, M_FULL = 0x1000 };

/* It is handed two numbers, the third argument and nothing, and takes the second argument as its heading */
static inline void begins(uint32_t o)
{
    const uint32_t heading = r32(ARG(2)), first = r32(ARG(3));
    push2(first, 0);
    put(O_HEADING, heading);
}

/* Its sizes are the argument (as given and whole), the third whole; it turns by 0x400, its third turn is made the second one, and it lives 0x18 */
static inline void takes_its_shape(uint32_t o)
{
    const uint32_t given = r32(ARG(1)), tilt = get(O_TURN + 4);
    put(O_SIZE, given); put(O_SIZE + 4, size_of(given));
    put(M_COLOURS, (get(M_COLOURS) & 0xFFFFFF00u) | 3);
    put(O_SIZE + 8, M_FULL); put(O_TURN, M_TURN_NOW); put(O_TURN + 8, tilt); put(M_TIME, M_SHOWN_TIME);
}

void mirrored_stretch(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x000: begins(o); GO(0x28);
    case 0x030: takes_its_shape(o); GO(0x8C);
    case 0x098: case 0x0A8: GO(0xA0);
    case 0x0BC: push3((uint32_t)i16(o + O_COLOUR), M_FULL, PAL(0x88, 0xA3)); GO(0xE4);
    case 0x0EC:
        mem_w16(o + O_COLOUR, r32(TOP));
        w32(TOP, i16(o + O_COLOUR) == M_FULL);
        GO(0x114);
    }
    DONE;
}
