/* property_value (80032DF8): one value of a property, blended between keys like read_property's fourth way
 * (n_read_property.c), into a buffer of one element on the stack; then read back as the property's kind says
 * (a byte or a half, signed or not, or a word). Not found, it answers the default the caller passed (its
 * seventh argument). Compiled C: it lays out read_property's arguments on the stack as the original does,
 * below the caller's stack pointer, and calls ours as C. v1, hi and lo are what read_property leaves, the
 * kind in v1 when found. */
#include "r64.h"

int read_property(void);

static uint32_t ask(uint32_t sp, uint32_t s)
{
    cpu.r[SP] = s;
    read_property();
    cpu.r[SP] = sp;
    return cpu.r[V0];
}

int property_value(void)
{
    uint32_t sp = cpu.r[SP], s = sp - 0x48, at, kind;
    mem_w32(s + 0x10, mem_r32(sp + 0x10));
    mem_w32(s + 0x14, mem_r32(sp + 0x14));
    mem_w32(s + 0x18, s + 0x28);
    mem_w32(s + 0x1C, 1);
    mem_w32(s + 0x20, s + 0x38);
    if (!(at = ask(sp, s))) {
#ifndef R64_SMALL
        extern uint32_t native_spare;
        native_spare |= 1u << 3; /* v1: what the look-up leaves there when it finds nothing, and nobody reads */
#endif
        cpu.r[V0] = mem_r32(sp + 0x18);
        return 1;
    }
    kind = mem_r8(mem_r32(s + 0x38) + 4) & 0x1F;
    cpu.r[V1] = kind;
    cpu.r[V0] = kind == 1 ? mem_r8(at) : kind == 17 ? (uint32_t)(int8_t)mem_r8(at) : kind == 2 ? mem_r16(at) : kind == 18 ? (uint32_t)(int16_t)mem_r16(at) : mem_r32(at);
    return 1;
}
