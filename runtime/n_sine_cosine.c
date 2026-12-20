/* Sine and cosine of an angle of 4,096 to the turn, out of a table of a quarter of a turn: the sine comes
 * back in v0 and the cosine in a1 (hand-written: two results, and no stack). The other three quarters are
 * the same table read backwards, or with the sign changed, and a changed sign is cut to 16 bits while an
 * unchanged one is not: copied as it is. a0 and a2 are left as the original leaves them too. */
#include "r64.h"

enum { TABLE = 0x8005C91C };
static int32_t at(uint32_t a) { return (int16_t)mem_r16(a); }

int sine_cosine(void)
{
    uint32_t angle = cpu.r[A0], i = (angle & 0x7FF) * 2, back = angle & 0x800;

    native_also = 1 << A0 | 1 << A1 | 1 << A2;
    if (!(angle & 0x400)) {
        int32_t sine = at(TABLE + 0x800 - i), cosine = at(TABLE + i);
        cpu.r[V0] = back ? (uint32_t)-sine & 0xFFFF : (uint32_t)sine;
        cpu.r[A1] = back ? (uint32_t)-cosine & 0xFFFF : (uint32_t)cosine;
        cpu.r[A0] = angle << 20;
        cpu.r[A2] = TABLE;
    } else {
        int32_t sine = at(TABLE + i - 0x800), cosine = at(TABLE - i + 0x1000);
        cpu.r[V0] = back ? (uint32_t)sine : (uint32_t)-sine & 0xFFFF;
        cpu.r[A1] = back ? (uint32_t)-cosine & 0xFFFF : (uint32_t)cosine;
        cpu.r[A0] = TABLE - i;
        cpu.r[A2] = TABLE + i;
    }
    return 1;
}
