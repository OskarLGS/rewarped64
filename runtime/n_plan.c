/* Stamping a disc into the 32x32 collision plan in the scratchpad (USA 8003BBF0, 8003BBFC, 8002D944, 8002F678).
 *
 * The scratchpad holds three structures while building the wall plan around the hero:
 *   0x1F800100  PLAN:    32 rows of 32 bits (the occupied cells)
 *   0x1F800180  STAMPED: 64 rows of 2 words (tracks positions (x, y) in [-32, 31]^2 already stamped)
 *   0x1F800380  DISC:    32 rows of 32 bits (the hero-thickness disc mask)
 *
 * Because the stamp is idempotent, checking STAMPED avoids re-ORing the same disc twice. */
#include "parts.h"
#include "n_object.h"

enum {
    PLAN = 0x1F800100u, STAMPED = 0x1F800180u, DISC = 0x1F800380u, FAR_OUT = 32,
    CHARSET = 0x8005BC58u, LEVEL_ID = 0x80061034u, WALL_NAME = 0x800609C4u,
};

static inline void stamp_disc(int32_t x, int32_t y)
{
    uint32_t mark_at = STAMPED + ((uint32_t)(y + FAR_OUT) << 3) + (x < 0 ? 0u : 4u);
    uint32_t bit = 1u << ((x < 0 ? (uint32_t)(x + FAR_OUT) : (uint32_t)x) & 31u);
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

static inline void stamp_checked(int32_t x, int32_t y)
{
    if ((x < 0 ? -x : x) < FAR_OUT && (y < 0 ? -y : y) < FAR_OUT)
        stamp_disc(x, y);
}

static inline int32_t to_plan(int32_t d)
{
    int32_t v = (int32_t)((uint32_t)d << 2);
    if (v < 0) v += 0x1FFF;
    return (v >> 13) + 16;
}

static uint32_t entry_name_id(uint32_t addr)
{
    uint32_t h = 0, left = 5, i;
    while (left) {
        uint32_t ch = mem_r8(addr++);
        if (!ch) {
            while (left--) h = (h << 6) | 0x3Eu;
            break;
        }
        for (i = 0; i < 64u; i++)
            if (mem_r8(CHARSET + i) == ch) break;
        if (i == 64u) i = 0x3Eu;
        h = (h << 6) | i;
        left--;
    }
    return (h << 1) | 1u;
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

/* Bounds-checked wrapper (USA 8002D944). */
int plan_stamp_checked(void)
{
    stamp_checked((int32_t)R[A0], (int32_t)R[A1]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Stamps the corridor edges of the level's wall grid around a position (USA 8002F678).
 * Builds the level-specific entry name, asks find_entry (800142B4) for the grid table, then
 * walks the three rows spanning the position and stamps both slanted sides into the scratchpad plan. A grid whose cells
 * measure 0 stops the machine, as the original's division does. */
uint32_t grid_walls_on_plan(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, i;
        frame_in(0x60, 0x38, 9);
        sp = R[SP];
        w32(sp + 0x60, R[A0]);
        for (i = 0; i < 6u; i++) mem_w8(sp + 0x10 + i, mem_r8(WALL_NAME + i));
        mem_w8(sp + 0x16, 0);
        mem_w8(sp + 0x17, 0);
        mem_w8(sp + 0x13, mem_r8(CHARSET + r32(LEVEL_ID)));
        w32(sp + 0x18, entry_name_id(sp + 0x10));
        R[S2] = 1;
        R[A0] = sp + 0x18;
        R[A1] = 1;
        R[A2] = 0;
        DEAD(NO_V0);
        CALL(800142B4, 3, 8002F710);
    }
    {
        uint32_t pos = r32(R[SP] + 0x60), grid = r32(R[V0] + 0x10);
        int32_t origin_x = i32(grid), origin_z = i32(grid + 8), cell = i32(grid + 0xC);
        int32_t pos_x = i32(pos), pos_z = i32(pos + 8);
        int32_t row_center, col, r0, r1, pass, r, half_cell, row_off, next_off;
        uint32_t strip, p;

        if (!cell) fatal("a grid of walls with cells of no size (8002F710)");
        row_center = ((int32_t)((uint32_t)pos_z - (uint32_t)origin_z) >> 8) / cell;
        col = ((int32_t)((uint32_t)pos_x - (uint32_t)origin_x) >> 8) / cell;
        r0 = row_center - 1;
        r1 = row_center + 1;
        strip = grid + 0x1Cu;
        for (pass = 0; pass < 2; pass++) {
            for (r = r0; r <= r1; r++) {
                uint32_t w = r32(strip + (uint32_t)r * 12u);
                if ((w & 0x1FFFu) + 3u < (uint32_t)col) { strip += 4u; break; }
            }
        }
        half_cell = (cell + (int32_t)((uint32_t)cell >> 31)) >> 1;
        row_off = r0 * cell;
        next_off = row_off + cell;
        p = strip + (uint32_t)r0 * 12u;
        for (r = r0; r <= r1; r++, p += 12u, row_off += cell, next_off += cell) {
            uint32_t w = r32(p), hi;
            int32_t z0, z1, x0, x1, dx0, dx1, z;
            if (w == 0xFFFFFFFFu) continue;
            z0 = to_plan((int32_t)((uint32_t)row_off << 8) + origin_z - pos_z);
            z1 = to_plan((int32_t)((uint32_t)next_off << 8) + origin_z - pos_z);
            if (z1 < z0) continue;
            hi = w >> 16;
            x0 = to_plan((int32_t)((uint32_t)((int32_t)((hi & 0x1FFFu) + ((w >> 30) & 1u)) * cell) << 8) + origin_x - pos_x);
            x1 = to_plan((int32_t)((uint32_t)((int32_t)((w & 0x1FFFu) - ((w & 0xC000u) == 0u ? 1u : 0u)) * cell + half_cell) << 8) + origin_x - pos_x);
            dx0 = (hi & 0x4000u) ? -1 : (hi & 0x8000u) ? 0 : 1;
            dx1 = (w & 0x4000u) ? -1 : (w & 0x8000u) ? 0 : 1;
            for (z = z0; z <= z1; z++) {
                x0 += dx0;
                x1 += dx1;
                stamp_checked(x0, z);
                stamp_checked(x1, z);
            }
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x60, 0x38, 9);
    }
    default:
        return leave_it(pc);
    }
}
