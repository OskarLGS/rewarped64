/* property_length (80032EDC): the length of a row of a property, asked of read_property (n_read_property.c)
 * in the way given by the fourth argument, from the first element; 0 when there is none. Laid out on the
 * stack as the original does; v1, hi and lo are what read_property leaves. */
#include "r64.h"

int read_property(void);

int property_length(void)
{
    uint32_t sp = cpu.r[SP], s = sp - 0x48;
    mem_w32(s + 0x10, s + 0x38);
    mem_w32(s + 0x14, cpu.r[A3]);
    mem_w32(s + 0x18, s + 0x28);
    mem_w32(s + 0x1C, 1);
    mem_w32(s + 0x20, 0);
    cpu.r[A3] = 0;
    cpu.r[SP] = s;
    read_property();
    cpu.r[SP] = sp;
    cpu.r[V0] = cpu.r[V0] ? mem_r32(s + 0x38) : 0;
    return 1;
}
