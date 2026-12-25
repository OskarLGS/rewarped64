/* Signed division and remainder as the processor does them, so that nonsense in the registers cannot stop the program:
 * by zero the quotient is 1 or -1 (by the dividend's sign) and the remainder the dividend; the one overflow gives the
 * dividend and no remainder. For the functions of the level files' code (stretch.h) that divide by what the object holds. */
#ifndef STRETCH_DIVIDE_H
#define STRETCH_DIVIDE_H
#include <stdint.h>
static inline uint32_t divide(uint32_t a, uint32_t b)
{
    if (!b) return (int32_t)a < 0 ? 1u : 0xFFFFFFFFu;
    if (a == 0x80000000u && b == 0xFFFFFFFFu) return a;
    return (uint32_t)((int32_t)a / (int32_t)b);
}
static inline uint32_t remainder_of(uint32_t a, uint32_t b)
{
    if (!b) return a;
    if (a == 0x80000000u && b == 0xFFFFFFFFu) return 0;
    return (uint32_t)((int32_t)a % (int32_t)b);
}
#endif
