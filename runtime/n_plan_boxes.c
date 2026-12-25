/* A box that is turned, put on the plan round the hero (USA 8002DA74, called by n_plan_things.c for the things whose record is
 * of kind 1). No run of ours has ever met one: made-up situations only.
 *
 * Arguments: a0 the thing's record (its box at 8, its angles at 0x20, the box round it all at 0x2C), a1 the box where things
 * count, a2 where he is, a3 whether to stamp the outline with his thickness (8002D944) or only to fill the inside.
 *
 * The eight corners are turned (8003F520), and then the box is cut by up to three level planes (80030AD8 gives the sides of
 * the cut, two points each): at the lowest height they share, at the middle and at the highest. Each cut is drawn on the plan
 * like any filled polygon: every side is walked cell by cell, noting in each of the 32 rows the furthest left and right it
 * gets to; then the rows are filled. With a3, the disc of his thickness is also stamped every 8 cells of each side, and at
 * its last one.
 *
 * In its frame, as in the original: the corners at 0x18, the cut at 0x78, the rows at 0x108 (two bytes each), the heights at
 * 0x148 (highest), 0x14C (middle), 0x150 (the one being done), the row of the last cell not stamped at 0x154, and what the
 * registers that a call may use had before it at 0x160. */
#include "parts.h"
#include "n_object.h"

#define AT(o) (R[SP] + (o))
enum {
    CORNERS = 0x18, CUT = 0x78, ROWS = 0x108, HIGHEST = 0x148, MIDDLE = 0x14C, HEIGHT = 0x150, LAST_ROW = 0x154, ROWS_AT = 0x158,
    KEPT_POINT = 0x160, KEPT_LEFT = 0x164, KEPT_FLAT = 0x168, KEPT_WAY = 0x16C, KEPT_STEEP = 0x170, KEPT_FIRST_ROW = 0x174,
    KEPT_END = 0x178, KEPT_LAST_ROW = 0x17C, HERO_AT = 0x1B0, STAMPS = 0x1B4, /* these two are his caller's: a2 and a3 */
    NOTHING_LEFT = 0x3039,
};

/* A distance of the world in cells of the plan, he being in the middle of it. */
static int32_t cell(uint32_t d)
{
    d <<= 2;
    if ((int32_t)d < 0) d += 0x1FFF;
    return ((int32_t)d >> 13) + 16;
}

/* The side gets to this column in this row. */
static void widen(uint32_t row, uint32_t column)
{
    int32_t x = (int32_t)column;
    if (x < -1) x = -1;
    if (x > 32) x = 32;
    if (x < (int8_t)mem_r8(row)) mem_w8(row, (uint32_t)x);
    if ((int8_t)mem_r8(row + 1) < x) mem_w8(row + 1, (uint32_t)x);
}

static void keep(int32_t first, int32_t last, uint32_t point, int32_t left)
{
    w32(AT(KEPT_POINT), point); w32(AT(KEPT_LEFT), (uint32_t)left);
    w32(AT(KEPT_FIRST_ROW), (uint32_t)first); w32(AT(KEPT_LAST_ROW), (uint32_t)last);
}

uint32_t turned_box_on_plan(uint32_t pc)
{
    uint32_t rec, box, p, v, x, z, flat, steep, end, pending;
    int32_t i, n, a, b, low, high, top, bottom, first, last, left, way, dx, dz;
    switch (pc) {
    case 0:
        frame_in(0x1A8, 0x180, 9);
        R[S0] = R[A0]; R[S1] = R[A1];
        w32(AT(HERO_AT), R[A2]); w32(AT(STAMPS), R[A3]);
        R[A0] = R[S1]; R[A1] = R[S0] + 0x2C;
        DEAD(NO_V0);
        CALL(8003191C, 2, 8002DABC);
        if (!R[V0]) goto leave;
        for (i = 0; i < 8; i++) {
            p = AT(CORNERS) + (uint32_t)i * 12;
            w32(p, r32(R[S0] + (i & 2 ? 0x14 : 8)));
            w32(p + 4, r32(R[S0] + ((i + 1) & 2 ? 0x18 : 0xC)));
            w32(p + 8, r32(R[S0] + (i & 4 ? 0x1C : 0x10)));
        }
        w32(AT(0x10), 8); w32(AT(0x14), 7);
        R[A0] = R[A1] = AT(CORNERS);
        R[A2] = r32(r32(R[S0] + 4) + 8);
        R[A3] = R[S0] + 0x20;
        DEAD(NO_V0);
        CALL(8003F520, 6, 8002DB74);
        rec = R[S0]; box = R[S1];
        bottom = i32(rec + 0x30); top = i32(rec + 0x3C);
        high = i32(box + 0x10); low = i32(box + 4);
        n = (int32_t)((uint32_t)high + (uint32_t)low) >> 1;
        if (top < high) high = top;
        if (low < bottom) low = bottom;
        if (top < n) n = top;
        if (n < bottom) n = bottom;
        w32(AT(HIGHEST), (uint32_t)high); w32(AT(MIDDLE), (uint32_t)n); w32(AT(HEIGHT), (uint32_t)low);
        w32(AT(ROWS_AT), AT(ROWS));
    next_cut:
        R[A0] = r32(AT(HEIGHT)); R[A1] = AT(CORNERS); R[S0] = R[A2] = AT(CUT);
        DEAD(NO_V0);
        CALL(80030AD8, 3, 8002DC0C);
        n = (int32_t)R[V0];
        if (n < 3) goto cut_done;
        /* does any of it fall on the plan? */
        low = high = i32(R[S0]); bottom = top = i32(R[S0] + 8);
        for (i = 2 * n - 2, p = R[S0] + 12; i >= 0; i--, p += 12) {
            a = i32(p); b = i32(p + 8);
            if (a < low) low = a;
            if (high < a) high = a;
            if (b < bottom) bottom = b;
            if (top < b) top = b;
        }
        p = r32(AT(HERO_AT));
        x = r32(p); z = r32(p + 8);
        R[S7] = (uint32_t)cell((uint32_t)high - x); last = cell((uint32_t)top - z);
        R[S8] = (uint32_t)cell((uint32_t)low - x); first = cell((uint32_t)bottom - z);
        if (r32(AT(STAMPS))) { /* his thickness reaches 16 cells further on each side */
            if ((int32_t)R[S7] < -16 || last < -16 || (int32_t)R[S8] >= 48) goto cut_done;
            R[S8] = (uint32_t)-16;
            if (first >= 48) goto cut_done;
            first = -16;
            R[S7] = 47;
        } else {
            if ((int32_t)R[S7] < 0 || last < 0 || (int32_t)R[S8] >= 32) goto cut_done;
            R[S7] = 31;
            if (first >= 32) goto cut_done;
            first = 0;
            R[S8] = 0;
        }
        last = (int32_t)R[S7];
        for (R[S1] = AT(ROWS); R[S1] != AT(ROWS + 0x40); R[S1] += 4) w32(R[S1], 0xFE21FE21u); /* from 33 to -2: nothing */
        p = AT(CUT);
        left = n - 1;
    next_side:
        v = r32(AT(HERO_AT));
        x = r32(v); z = r32(v + 8);
        R[S0] = (uint32_t)cell(r32(p) - x); R[S2] = (uint32_t)cell(r32(p + 8) - z);
        R[S4] = (uint32_t)cell(r32(p + 12) - x); R[S6] = (uint32_t)cell(r32(p + 20) - z);
        p += 24;
        if ((int32_t)R[S6] < (int32_t)R[S2]) {
            v = R[S2]; R[S2] = R[S6]; R[S6] = v;
            v = R[S0]; R[S0] = R[S4]; R[S4] = v;
        }
        if (last < (int32_t)R[S2] || (int32_t)R[S6] < first) goto side_done;
        dz = (int32_t)(R[S6] - R[S2]);
        if (dz == 0) { /* along a row */
            if (R[S2] < 32) {
                R[S1] = r32(AT(ROWS_AT)) + R[S2] * 2;
                widen(R[S1], R[S0]);
                widen(R[S1], R[S4]);
            }
            if (!r32(AT(STAMPS))) goto side_done;
            if ((int32_t)R[S4] < (int32_t)R[S0]) { v = R[S0]; R[S0] = R[S4]; R[S4] = v; }
            if ((int32_t)R[S7] < (int32_t)R[S0] || (int32_t)R[S4] < (int32_t)R[S8]) goto side_done;
            if ((int32_t)R[S0] < (int32_t)R[S8]) R[S0] = R[S8];
            if ((int32_t)R[S7] < (int32_t)R[S4]) R[S4] = R[S7];
            keep(first, last, p, left);
            do {
                R[A0] = R[S0] - 16; R[A1] = R[S2] - 16;
                DEAD(NO_V0);
                CALL(8002D944, 2, 8002DF98);
                R[S0] += 8;
            } while ((int32_t)R[S0] <= (int32_t)R[S4]);
            R[A0] = R[S4] - 16; R[A1] = R[S2] - 16;
            DEAD(NO_V0);
            CALL(8002D944, 2, 8002DFCC);
            goto side_back;
        }
        dx = (int32_t)(R[S4] - R[S0]);
        way = 1;
        if (dx < 0) { dx = -dx; way = -1; }
        if (last < (int32_t)R[S6]) R[S6] = (uint32_t)last;
        pending = NOTHING_LEFT;
        if (dz < dx) { /* more across than down: a step is a column, and now and then a row */
            flat = (uint32_t)dz * 2; steep = (uint32_t)(dz - dx) * 2;
            R[S3] = flat - (uint32_t)dx;
            while ((int32_t)R[S2] < first) {
                if ((int32_t)R[S3] > 0) { R[S3] += steep; R[S2]++; } else R[S3] += flat;
                R[S0] += (uint32_t)way;
            }
            R[S1] = r32(AT(ROWS_AT)) + ((int32_t)R[S2] < 0 ? 0 : R[S2] * 2);
            if (R[S2] < 32) widen(R[S1], R[S0]);
            R[S5] = 0;
            end = R[S4] + (uint32_t)way;
            R[S4] = R[S1] + 1;
            for (;;) {
                if (r32(AT(STAMPS)) && (int32_t)R[S0] >= (int32_t)R[S8] && (int32_t)R[S0] <= (int32_t)R[S7]) {
                    if ((int32_t)--R[S5] > 0) {
                        pending = R[S0]; w32(AT(LAST_ROW), R[S2]);
                    } else {
                        R[S5] = 8;
                        keep(first, last, p, left);
                        w32(AT(KEPT_FLAT), flat); w32(AT(KEPT_STEEP), steep); w32(AT(KEPT_WAY), (uint32_t)way); w32(AT(KEPT_END), end);
                        R[A0] = R[S0] - 16; R[A1] = R[S2] - 16;
                        DEAD(NO_V0);
                        CALL(8002D944, 2, 8002E11C);
                        p = r32(AT(KEPT_POINT)); left = i32(AT(KEPT_LEFT)); first = i32(AT(KEPT_FIRST_ROW)); last = i32(AT(KEPT_LAST_ROW));
                        flat = r32(AT(KEPT_FLAT)); steep = r32(AT(KEPT_STEEP)); way = i32(AT(KEPT_WAY)); end = r32(AT(KEPT_END));
                        pending = NOTHING_LEFT;
                    }
                }
                if ((int32_t)R[S3] <= 0) {
                    R[S3] += flat;
                    R[S0] += (uint32_t)way;
                    if (R[S0] == end) break;
                    continue;
                }
                R[S3] += steep;
                if (R[S2] < 32) { widen(R[S1], R[S0]); R[S4] += 2; R[S1] += 2; }
                R[S0] += (uint32_t)way;
                if (R[S0] == end) break;
                R[S2]++;
                if ((int32_t)R[S6] < (int32_t)R[S2]) break;
                if (R[S2] < 32) widen(R[S1], R[S0]);
            }
        } else { /* a step is a row, and now and then a column */
            flat = (uint32_t)dx * 2; steep = (uint32_t)(dx - dz) * 2;
            R[S3] = flat - (uint32_t)dz;
            for (; (int32_t)R[S2] < first; R[S2]++) {
                if ((int32_t)R[S3] > 0) { R[S3] += steep; R[S0] += (uint32_t)way; } else R[S3] += flat;
            }
            R[S1] = r32(AT(ROWS_AT)) + ((int32_t)R[S2] < 0 ? 0 : R[S2] * 2);
            R[S5] = 0;
            R[S4] = R[S1] + 1;
            do {
                if (R[S2] < 32) { widen(R[S1], R[S0]); R[S4] += 2; R[S1] += 2; }
                if (r32(AT(STAMPS)) && (int32_t)R[S0] >= (int32_t)R[S8] && (int32_t)R[S0] <= (int32_t)R[S7]) {
                    if ((int32_t)--R[S5] > 0) {
                        pending = R[S0]; w32(AT(LAST_ROW), R[S2]);
                    } else {
                        R[S5] = 8;
                        keep(first, last, p, left);
                        w32(AT(KEPT_FLAT), flat); w32(AT(KEPT_STEEP), steep); w32(AT(KEPT_WAY), (uint32_t)way);
                        R[A0] = R[S0] - 16; R[A1] = R[S2] - 16;
                        DEAD(NO_V0);
                        CALL(8002D944, 2, 8002E354);
                        p = r32(AT(KEPT_POINT)); left = i32(AT(KEPT_LEFT)); first = i32(AT(KEPT_FIRST_ROW)); last = i32(AT(KEPT_LAST_ROW));
                        flat = r32(AT(KEPT_FLAT)); steep = r32(AT(KEPT_STEEP)); way = i32(AT(KEPT_WAY));
                        pending = NOTHING_LEFT;
                    }
                }
                if ((int32_t)R[S3] > 0) { R[S3] += steep; R[S0] += (uint32_t)way; } else R[S3] += flat;
                R[S2]++;
            } while ((int32_t)R[S2] <= (int32_t)R[S6]);
        }
        if (!r32(AT(STAMPS)) || pending == NOTHING_LEFT) goto side_done;
        keep(first, last, p, left);
        R[A0] = pending - 16; R[A1] = r32(AT(LAST_ROW)) - 16;
        DEAD(NO_V0);
        CALL(8002D944, 2, 8002E3DC);
    side_back:
        p = r32(AT(KEPT_POINT)); left = i32(AT(KEPT_LEFT)); first = i32(AT(KEPT_FIRST_ROW)); last = i32(AT(KEPT_LAST_ROW));
    side_done:
        if (--left >= 0) goto next_side;
        p = r32(R[GP] + 0x264);
        for (R[S1] = AT(ROWS), i = 0; i < 32; i++, p += 4, R[S1] += 2) {
            a = (int8_t)mem_r8(R[S1]); b = (int8_t)mem_r8(R[S1] + 1);
            if (b >= -1) {
                if (a < 0 && b >= 0) a = 0;
                if (b >= 32 && a < 32) b = 31;
                if ((uint32_t)a < 32 && (uint32_t)b < 32) w32(p, r32(p) | (0xFFFFFFFFu >> a & 0xFFFFFFFFu << (31 - b)));
            }
            R[S8] = (uint32_t)a; R[S7] = (uint32_t)b;
        }
    cut_done:
        v = r32(AT(HEIGHT));
        if (v != r32(AT(HIGHEST))) {
            w32(AT(HEIGHT), r32(AT(v == r32(AT(MIDDLE)) ? HIGHEST : MIDDLE)));
            goto next_cut;
        }
    leave:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x1A8, 0x180, 9);
    default:
        return leave_it(pc);
    }
}
