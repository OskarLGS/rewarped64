/* The collision plan's cells and the grid the hero's path is noted in (USA 8002D8C8, 8002D8E0, 8002D93C, 8002D990,
 * 8002EDA8, 800302AC). The plan is 32 rows of 32 bits in the scratchpad (n_plan.c has the stamping of a disc into it);
 * the game's variables at gp + 0x260, 0x264 and 0x268 say where its three parts are. Names are guesses from what the
 * functions do. All of them are small compiled leaves: v1, hi and lo are not compared. */
#include "parts.h"
#include "n_object.h"

enum { STAMPED = 0x1F800180u, PLAN = 0x1F800100u, DISC = 0x1F800380u, DISC_SOURCE = 0x8005C884u, GRID = 0x8006C2D8u };

/* The list of boxes things are touched by starts empty (n_object_turn.c does the same inline). */
int touch_list_cleared(void)
{
    w32(GAME + 0x58, GAME + 0x4B0);
    w32(GAME + 0x5C, 0);
    R[V0] = GAME;
    SPARE(COMPILED);
    return 1;
}

/* The plan is made ready when its module opens: where the three parts are, and the hero's disc (32 rows) copied from
 * the game's data to its place; answers the "all well" code -255 that such modules answer. */
int plan_opened(void)
{
    uint32_t gp = R[GP], i;
    w32(gp + 0x264, PLAN);
    w32(gp + 0x260, STAMPED);
    w32(gp + 0x268, DISC);
    for (i = 0; i < 32; i++) w32(DISC + i * 4, r32(DISC_SOURCE + i * 4));
    R[V0] = (uint32_t)-0xFF;
    SPARE(COMPILED);
    return 1;
}

/* What the plan's module does when it closes: nothing but the same answer. */
int plan_closed(void)
{
    R[V0] = (uint32_t)-0xFF;
    SPARE(COMPILED);
    return 1;
}

/* Fills (stack argument: 1) or empties (0) a rectangle of the plan: columns from x0 + 16 to x1 + 15, rows from y0 + 16
 * up to y1 + 16, cut to the plan. The columns are one mask for all rows, bit 31 being column 0. */
int plan_rectangle(void)
{
    int32_t x0 = (int32_t)R[A0], y0 = (int32_t)R[A1], x1 = (int32_t)R[A2], y1 = (int32_t)R[A3];
    uint32_t set = r32(R[SP] + 0x10), mask = ~0u, at;
    int32_t from, to;

    SPARE(COMPILED | NO_V0);
    x1 += 16;
    if (x1 < 32) {
        if (x1 <= 0) return 1;
        mask <<= 32 - x1;
    }
    x0 += 15;
    if (x0 >= 32) return 1;
    if (x0 >= 0) mask &= ~((uint32_t)((int32_t)0x80000000 >> x0));
    if (!mask) return 1;
    from = y0 + 16;
    if (from < 0) from = 0;
    to = y1 + 16;
    if (to > 32) to = 32;
    if (from >= 32) return 1;
    at = r32(R[GP] + 0x264) + (uint32_t)from * 4;
    for (; from < to; from++, at += 4) w32(at, set ? r32(at) | mask : r32(at) & ~mask);
    return 1;
}

/* Is the cell (x, y) of the plan inside it and free? 1 if so, else 0 (out of the plan counts as not free). */
int plan_cell_free(void)
{
    uint32_t x = R[A0], y = R[A1];
    SPARE(COMPILED);
    R[V0] = 0;
    if (x < 32 && y < 32 && !(r32(r32(R[GP] + 0x264) + y * 4) & (0x80000000u >> x))) R[V0] = 1;
    return 1;
}

/* Notes that the hero was in cell (column a1, row a0) of a grid of 16 columns by some rows, four bits a cell, eight cells a
 * word: unless a2 is set (then the last cell is forgotten) or a3 is (then it is only looked at), the cell's count goes
 * up by one, to 15; and the game's variables at +0x2A4 and +0x2A8 get the cell and its count times 256. */
int grid_cell_visited(void)
{
    int32_t column = (int32_t)R[A1];
    uint32_t row = R[A0], at, shift, word;

    SPARE(COMPILED);
    if (column < 0 || R[A2]) {
        w32(GAME + 0x2A8, 0);
        w32(GAME + 0x2A4, 0);
        R[V0] = GAME;
        return 1;
    }
    at = GRID + ((uint32_t)(column >> 3) << 2) + (row << 3);
    shift = ((uint32_t)column & 7u) << 2;
    word = r32(at);
    if (((word >> shift) & 0xF) < 0xF && !R[A3]) w32(at, word + (1u << shift));
    R[V0] = ((r32(at) >> shift) & 0xF) << 8;
    w32(GAME + 0x2A8, R[V0]);
    w32(GAME + 0x2A4, (uint32_t)column);
    return 1;
}
