/* script_operand (80038C94): the value of one operand of an object's script instruction, from its low 12
 * bits. Hand-written helper of the script interpreter, which keeps its state in saved registers: s0 the object,
 * s3 and s4 two tables of the script's constants, s6 the top of the object's stack, s7 the base of a block
 * of the game's variables. The kinds, by the top bits of the 12:
 *   0 then 0 or 1   a word of the table in s4 or s3 (the other ten bits are its number)
 *   100             a signed number written in the operand, times 256;  1010 the same, times 16
 *   10110           one of the game's variables;  10111 a flag, 0 or 1, from bit 4
 *   110             a field of one of the object's links (its parent, a child...), 0 when there is none
 *   111             the top of the object's stack, popped (one code), or one of the object's own fields
 * a0 ends as the original leaves it (the code after may look), so it is compared too (native_also). */
#include "r64.h"

int script_operand(void)
{
    uint32_t x = cpu.r[A0], a, v;

    native_also = 1 << A0;
    if (!(x & 0x800)) {
        a = (x << 21) >> 19;
        cpu.r[A0] = a & 0xFFC;
        cpu.r[V0] = mem_r32(cpu.r[x & 0x400 ? 19 : 20] + (a & 0xFFC));
        return 1;
    }
    if (!(x & 0x400)) {
        if (!(x & 0x200)) { cpu.r[A0] = x << 23; cpu.r[V0] = (uint32_t)((int32_t)(x << 23) >> 15); return 1; }
        if (!(x & 0x100)) { cpu.r[A0] = x << 24; cpu.r[V0] = (uint32_t)((int32_t)(x << 24) >> 20); return 1; }
        if (!(x & 0x80)) { cpu.r[A0] = (uint32_t)((int32_t)(x << 25) >> 23); cpu.r[V0] = mem_r32(cpu.r[23] + cpu.r[A0]); return 1; }
        cpu.r[A0] = x << 27;
        cpu.r[V0] = (x >> 4) & 1;
        return 1;
    }
    a = (x & 0x3FF) << 2;
    if (!(x & 0x200)) {
        v = mem_r32(cpu.r[16] + ((a >> 6) & 0x1C) + 0x40);
        cpu.r[A0] = a & 0xFC;
        cpu.r[V0] = v ? mem_r32(v + (a & 0xFC) + 0x40) : 0;
        return 1;
    }
    cpu.r[A0] = a;
    if (a == 0x87C) { cpu.r[22] -= 4; cpu.r[V0] = mem_r32(cpu.r[22]); }
    else cpu.r[V0] = mem_r32(cpu.r[16] + a - 0x7C0);
    return 1;
}
