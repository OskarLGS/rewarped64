/* script_operand_address (80038C24): where an operand of an object's script lives, for an instruction that
 * writes, from the top bits of the operand word (see script_operand for the registers the script interpreter
 * keeps). Top bit clear: one of the game's variables, s7 plus a signed distance. Then, by the next bit: a
 * field of one of the object's links (0 when there is none), or, for one code, the top of the object's
 * stack, pushed (s6 grows by a word), else one of the object's own fields. a0 ends as the original leaves it,
 * and is compared too. */
#include "r64.h"

int script_operand_address(void)
{
    uint32_t x = cpu.r[A0], a, v;

    native_also = 1 << A0;
    if (!(x & 0x80000000u)) {
        cpu.r[A0] = (uint32_t)((int32_t)(x << 4) >> 23);
        cpu.r[V0] = cpu.r[23] + cpu.r[A0];
        return 1;
    }
    a = (x << 1) >> 20;
    if (!(x & 0x40000000u)) {
        v = mem_r32(cpu.r[16] + ((a >> 6) & 0x1C) + 0x40);
        cpu.r[A0] = a & 0xFC;
        cpu.r[V0] = v ? v + (a & 0xFC) + 0x40 : 0;
        return 1;
    }
    if (a == 0x87C) { cpu.r[A0] = a; cpu.r[V0] = cpu.r[22]; cpu.r[22] += 4; }
    else { cpu.r[A0] = a - 0x7C0; cpu.r[V0] = cpu.r[16] + a - 0x7C0; }
    return 1;
}
