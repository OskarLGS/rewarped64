/* Short loops and sums written by hand in the original, most of them unrolled there for speed. Ours say the same in a few
 * lines: the compiler and the N64's caches prefer them so.
 *
 *   half_words_copied (8003A928)  copies a run of 16-bit numbers, whole words when both ends allow it. The original has
 *                                 a road for each way the two ends can lie, and a table of small tails to jump into.
 *   order_table_cleared (8003AC44)  makes a drawing order table empty: every place points at the next, the last at none.
 *   clock_counted (8003AE70)      one more step of the game's own clock, kept among the code; timer 2 calls it.
 *   half_of_two_squares (8003AE90), three_squares (8003AEEC)  sums of squares in 64 bits, for distances. */
#include "parts.h"

enum { T6 = 14, CLOCK_STEPS = 0x8003AE8C, NO_MORE = 0x00FFFFFF };

int half_words_copied(void)
{
    uint32_t from = R[A0], to = R[A1];
    int32_t n = (int32_t)R[A2];

    SPARE(COMPILED | NO_V0);
    if (n > 0 && !((from ^ to) & 2)) {
        if (from & 2) { mem_w16(to, mem_r16(from)); from += 2; to += 2; n--; }
        for (; n >= 2; n -= 2, from += 4, to += 4) w32(to, r32(from));
    }
    for (; n > 0; n--, from += 2, to += 2) mem_w16(to, mem_r16(from));
    return 1;
}

/* a0: the table; a1: how many places, in 64s. */
int order_table_cleared(void)
{
    uint32_t at = R[A0], next = at & NO_MORE, blocks = R[A1] >> 6, i;

    do {
        about_to_fill(MEM_AT(at), 256);
#pragma GCC unroll 8
        for (i = 0; i < 64; i++, at += 4) w32(at, next += 4);
    } while (--blocks);
    w32(at - 4, NO_MORE);
    R[A0] = at; /* the scenery's caller is written by hand too */
    return 1;
}

int clock_counted(void)
{
    SPARE(COMPILED);
    w32(CLOCK_STEPS, R[V0] = r32(CLOCK_STEPS) + 1);
    return 1;
}

static uint64_t squared(uint32_t v) { int64_t x = (int32_t)v; return (uint64_t)(x * x); }

int half_of_two_squares(void)
{
    SPARE(COMPILED);
    R[V0] = (uint32_t)((squared(R[A0]) + squared(R[A1])) >> 1);
    return 1;
}

int three_squares(void)
{
    SPARE(COMPILED);
    R[V0] = (uint32_t)((squared(R[A0]) + squared(R[A1]) + squared(R[A2])) >> 20);
    return 1;
}

/* Two plain copies of half-words, never seen running: the second half of a row of little pieces that lengthen a list of
 * polygons (8003A904: at how many, t6 from, s1 to, and all three go on), and a loop like half_words_copied without its
 * roads (8003AC1C: a2 how many). */
int list_lengthened(void)
{
    uint32_t n = R[1];
    do { R[A3] = mem_r16(R[T6]); mem_w16(R[S1], R[A3]); R[T6] += 2; R[S1] += 2; } while (--n);
    R[1] = 0xFFFFFFFFu;
#ifndef R64_SMALL
    native_also = 1u << 1 | 1u << A3 | 1u << T6;
#endif
    return 1;
}
int half_words_copied_plainly(void)
{
    uint32_t from = R[A0], to = R[A1], n = R[A2];
    SPARE(COMPILED | NO_V0);
    for (; n; n--, from += 2, to += 2) mem_w16(to, mem_r16(from));
    return 1;
}
