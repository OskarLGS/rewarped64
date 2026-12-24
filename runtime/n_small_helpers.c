/* Three very small functions (USA 80015468, 8001549C, 8001CA60). */
#include "parts.h"

/* Clears the halfword at +0x30 of record number a1, 0x2C bytes each from a0, when it is not 0 (USA 80015468). */
int record_mark_cleared(void)
{
    uint32_t rec = R[A0] + R[A1] * 0x2Cu;
    if (mem_r16(rec + 0x30u) != 0) mem_w16(rec + 0x30u, 0);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* A byte of the game's variables, answered as it is (USA 8001549C). */
int byte_at_fixed_place(void)
{
    R[V0] = mem_r8(0x8005F408u);
    SPARE(COMPILED);
    return 1;
}

/* Clears the halfword at +0x24 of the object in a0 (USA 8001CA60; its only caller is 8001CC6C). */
int clear_object_halfword(void)
{
    mem_w16(R[A0] + 0x24u, 0);
    SPARE(COMPILED);
    return 1;
}
