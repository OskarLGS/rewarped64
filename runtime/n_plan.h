/* The collision plan, for the functions that draw on it and look at it (n_plan.c, n_plan_cells.c, n_plan_lines.c, n_plan_things.c,
 * n_walls.c): 32 rows of 32 bits in the scratchpad, bit 31 being column 0. In the heaviest places the game makes it three
 * times a picture, with a hundred discs and some 500 questions each time, so these are not calls (docs/06, "The heaviest moments"). */
#ifndef N_PLAN_H
#define N_PLAN_H
#include "parts.h"

enum { PLAN = 0x1F800100u, STAMPED = 0x1F800180u /* a bit for each place where a disc has been stamped, two words a row since they can be outside */,
       DISC = 0x1F800380u /* the hero's thickness, 32 rows too */, FAR_OUT = 32 };

/* His disc, its middle x and y places away from the plan's: -31 to 31. Once for each place. */
static inline void disc_stamped(int32_t x, int32_t y)
{
    const uint32_t at = STAMPED + (uint32_t)(y + FAR_OUT) * 8 + (x >= 0 ? 4 : 0), bit = 1u << (x & 31), done = r32(at);
    uint32_t from = DISC, to = PLAN, left = 32;
    if (done & bit) return;
    w32(at, done | bit);
    if (y < 0) { from += (uint32_t)-y * 4; left -= (uint32_t)-y; } else { to += (uint32_t)y * 4; left -= (uint32_t)y; }
#define ROWS(move) \
    for (; left & 3; left--, from += 4, to += 4) w32(to, r32(to) | (r32(from) move)); \
    for (; left; left -= 4, from += 16, to += 16) { \
        const uint32_t a = r32(from) move, b = r32(from + 4) move, c = r32(from + 8) move, d = r32(from + 12) move; \
        w32(to, r32(to) | a); w32(to + 4, r32(to + 4) | b); w32(to + 8, r32(to + 8) | c); w32(to + 12, r32(to + 12) | d); \
    }
    if (x < 0) { x = -x; ROWS(<< x) } else { ROWS(>> x) }
#undef ROWS
}

/* The first of from, from + 8, from + 16... that is over -FAR_OUT, and the same going down: an outline may begin far away. */
static inline int32_t in_reach_up(int32_t from) { return from > -FAR_OUT ? from : from + ((-FAR_OUT - from) / 8 + 1) * 8; }
static inline int32_t in_reach_down(int32_t from) { return from < FAR_OUT ? from : from - ((from - FAR_OUT) / 8 + 1) * 8; }

/* One side of an outline, from one corner up to the other and without it: a disc every 8 places. across: along x. */
static inline void side_stamped(int32_t fixed, int32_t from, int32_t to, int across)
{
    if (fixed <= -FAR_OUT || fixed >= FAR_OUT || from == to) return;
    if (from < to) {
        if (to > FAR_OUT) to = FAR_OUT;
        for (from = in_reach_up(from); from < to; from += 8) if (across) disc_stamped(from, fixed); else disc_stamped(fixed, from);
    } else {
        if (to < -FAR_OUT) to = -FAR_OUT;
        for (from = in_reach_down(from); from > to; from -= 8) if (across) disc_stamped(from, fixed); else disc_stamped(fixed, from);
    }
}

/* Fills (set) or empties a rectangle: columns from x0 + 16 to x1 + 15, rows from y0 + 16 up to y1 + 16, cut to the plan. */
static inline void rectangle_drawn(uint32_t plan, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t set)
{
    uint32_t mask = ~0u;
    x1 += 16;
    if (x1 < 32) {
        if (x1 <= 0) return;
        mask <<= 32 - x1;
    }
    x0 += 15;
    if (x0 >= 32) return;
    if (x0 >= 0) mask &= ~((uint32_t)((int32_t)0x80000000 >> x0));
    if (!mask) return;
    y0 += 16; if (y0 < 0) y0 = 0;
    y1 += 16; if (y1 > 32) y1 = 32;
    for (plan += (uint32_t)y0 * 4; y0 < y1; y0++, plan += 4) w32(plan, set ? r32(plan) | mask : r32(plan) & ~mask);
}

/* Is that cell inside the plan and free? */
static inline int cell_is_free(uint32_t plan, uint32_t x, uint32_t y) { return x < 32 && y < 32 && (int32_t)(r32(plan + y * 4) << x) >= 0; }
#endif
