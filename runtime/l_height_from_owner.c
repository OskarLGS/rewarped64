/* Something that keeps its height from the one that made it: unless it stands on the ground, its height is the owner's less
 * the offset it holds in its own speed, and the script is told whether that is above a limit (docs/11, "The code of the
 * level files"). The piece is in two level files. Written by hand from piece C40934788171902B. */
#include "stretch.h"

enum { O_ON_THE_GROUND = 0x20, O_OFFSET = 0x88, O_HEIGHT = 0x64, O_NOT_NOW = 0x100 };

/* The stretch at 0x7C only ends the run; the other works the height out, and ends the run too if it is far below */
void height_from_owner(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t height;
    if (at == 0x7C || (get(O_IS) & O_ON_THE_GROUND)) DONE;
    height = r32(get(O_FROM) + O_HEIGHT) - get(O_OFFSET);
    put(O_HEIGHT, height);
    if ((int32_t)height <= -0x8C00) DONE;
    put(O_DOES, get(O_DOES) & ~O_NOT_NOW);
    push((int32_t)height > 0x8C00);
    GO(0x74);
}
