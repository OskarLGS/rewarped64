/* Stamping a disc into the 32x32 collision plan in the scratchpad (USA 8003BBF0, 8003BBFC).
 *
 * The scratchpad holds three structures while building the wall plan around the hero:
 *   0x1F800100  PLAN:    32 rows of 32 bits (the occupied cells)
 *   0x1F800180  STAMPED: 64 rows of 2 words (tracks positions (x, y) in [-32, 31]^2 already stamped)
 *   0x1F800380  DISC:    32 rows of 32 bits (the hero-thickness disc mask)
 *
 * Because the stamp is idempotent, checking STAMPED avoids re-ORing the same disc twice. */
#include "parts.h"

enum { PLAN = 0x1F800100u, STAMPED = 0x1F800180u, DISC = 0x1F800380u, FAR_OUT = 32 };

static inline void stamp_disc(int32_t x, int32_t y)
{
    uint32_t mark_at = STAMPED + ((uint32_t)(y + FAR_OUT) << 3) + (x < 0 ? 0u : 4u);
    uint32_t bit = 1u << ((uint32_t)(x < 0 ? x + FAR_OUT : x) & 31u);
    uint32_t marked = r32(mark_at);
    uint32_t row, end, to, shift;

    if (marked & bit) return;
    w32(mark_at, marked | bit);

    if (y < 0) { row = (uint32_t)(-y); end = 32u; to = PLAN; }
    else { row = 0u; end = 32u - (uint32_t)y; to = PLAN + ((uint32_t)y << 2); }

    if (x < 0) {
        shift = (uint32_t)(-x) & 31u;
        for (; row < end; row++, to += 4u)
            w32(to, r32(to) | (r32(DISC + (row << 2)) << shift));
    } else {
        shift = (uint32_t)x & 31u;
        for (; row < end; row++, to += 4u)
            w32(to, r32(to) | (r32(DISC + (row << 2)) >> shift));
    }
}

int plan_stamp(void)
{
    stamp_disc((int32_t)R[A0], (int32_t)R[A1]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Middle entry 8003BBFC used by 8003B874, which passes x in v1 and y in a3. */
int plan_stamp_regs(void)
{
    stamp_disc((int32_t)R[V1], (int32_t)R[A3]);
    SPARE(COMPILED | NO_V0);
    return 1;
}
