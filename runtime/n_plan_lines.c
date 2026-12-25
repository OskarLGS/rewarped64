/* The level's list of wall pieces, drawn as lines on the collision plan (USA 8002EDF0). Names are guesses. */
#include "n_plan.h"
#include "n_object.h"

/* The level's table at 0x80067E40: at +0x1004 how many records, at +0x1008 / +0x100C / +0x1010 where its numbers are
 * measured from; the records are four halves each: a kind (the low three bits the shift that the numbers get, bits 1 to 3
 * above the second two, which of seven pieces it is), then three numbers. A record whose first half is 0 sets the three
 * scales (a 3-vector at sp + 0x30) from its numbers and the next record's, and the next record is then skipped.
 * a0 the object, a1 which pieces count (0: only kinds 2 and 6; 1: all but those; else all), a2 the place the plan is
 * round. Each piece that is near enough is drawn as a rectangle (8002D990), in cells of 0x2000; answers how many were
 * drawn. (What a record's numbers mean before the first scales came is whatever the caller had in s1, s5 to s7 and under
 * its stack: the original reads them so.) */
static int32_t cells_of(uint32_t d) { d <<= 2; if ((int32_t)d < 0) d += 0x1FFF; return (int32_t)d >> 13; }

int plan_segments(void)
{
    enum { TABLE = 0x80067E40u };
    const uint32_t set = R[A0], which = R[A1], round = R[A2], plan = r32(R[GP] + 0x264), sp = R[SP] - 0x68;
    const uint32_t zone_x = r32(TABLE + 0x1008) - r32(round), zone_y = r32(TABLE + 0x100C) - r32(round + 4), zone_z = r32(TABLE + 0x1010) - r32(round + 8);
    int32_t size_x = i32(sp + 0x30), size_y = i32(sp + 0x34), size_z = i32(sp + 0x38);
    uint32_t cuts_x = R[S7] & 0xFFFF, cuts_y = R[S6] & 0xFFFF, cuts_z = R[S5] & 0xFFFF, last = R[S1] & 0xFFFF, drawn = 0, at = TABLE;
    int32_t left = i32(TABLE + 0x1004);

    w32(R[SP], set); /* where the caller leaves room for it: the original keeps it there */
#define CUT(size, cuts, by) (uint32_t)((size) >> ((cuts) < (by) ? (cuts) : (by)))
    for (; left > 0; left--, at += 8) {
        const uint32_t w = r32(at), h0 = w & 0xFFFF;
        uint32_t kind, more, y, end, deep, x, z;
        if (!h0) {
            more = r32(at + 4);
            size_x = (int32_t)(w >> 16 << 8); size_y = (int32_t)((more & 0xFFFF) << 8); size_z = (int32_t)(more >> 16 << 8);
            at += 8; left--;
            more = r32(at + 4);
            cuts_x = r32(at) >> 16; cuts_y = more & 0xFFFF; cuts_z = more >> 16;
            continue;
        }
        kind = h0 >> 3 & 7; /* less one than the count above */
        if (kind == 4) continue;
        if (which == 0) { if (kind != 1 && kind != 5) continue; }
        else if (which == 1) { if (kind == 1 || kind == 5) continue; }
        more = r32(at + 4);
        y = zone_y + ((uint32_t)(int32_t)(int16_t)more << 4);
        end = y + CUT(size_y, cuts_y, last); /* sic: cut as the piece before it was */
        if (which == 0) { if ((int32_t)y >= 0x6401 || (int32_t)end < (int32_t)0xFFFE7000u) continue; }
        else if (which == 1) { if ((int32_t)end < 0) continue; }
        last = deep = h0 & 7;
        x = zone_x + ((uint32_t)((int32_t)w >> 16) << 4);
        z = zone_z + ((uint32_t)((int32_t)more >> 16) << 4);
        rectangle_drawn(plan, cells_of(x), cells_of(z), cells_of(x + CUT(size_x, cuts_x, deep)), cells_of(z + CUT(size_z, cuts_z, deep)), set);
        drawn++;
    }
#undef CUT
    R[V0] = drawn;
    SPARE(COMPILED);
    return 1;
}

/* Looks for a cell of the plan that is free, as near as can be to the one asked (a1, a2: x and z in cells, 16 and 16 being the
 * middle): the cell itself (8002EDA8), then rings of cells round it by the table of offsets at 0x8005C074 (two signed bytes each,
 * 0x98 of them, each offset tried in all of its eight places: the table is a diamond; the places of one ring are mirrored). A
 * cell that is free goes to *a3 (x) and the stack's first word (z); a0 and the stack's third and fourth words are the
 * caller's (the object at +0x14, a count that starts at +0x18). When no cell is free the plan is redone from the level's
 * wall pieces (plan_segments twice, 8002E4F0) and the search goes round again from the middle; after 0x100 tries
 * the object is flagged 0x100000 and (16, 16) is given. Answers the count plus 2, or 0 when it gave up (USA 8002F0F8). */
static void swapped(uint32_t *a, uint32_t *b) { uint32_t was = *a; *a = *b; *b = was; }

uint32_t cell_found_near(uint32_t pc)
{
    uint32_t sp, t0, v0, v1;
    switch (pc) {
    case 0:
        frame_in(0x40, 0x18, 9);
        sp = R[SP];
        R[S7] = r32(sp + 0x58);
        R[S8] = R[A1];
        w32(sp + 0x40, R[A0]); w32(sp + 0x48, R[A2]); w32(sp + 0x4C, R[A3]);
    again: {
        const uint32_t plan = r32(R[GP] + 0x264), x = R[S8], z = r32(sp + 0x48);
        uint32_t offsets = 0x8005C074u, i, dx, dz, at_x, at_z;
        int another;

        if (cell_is_free(plan, x, z) || (r32(r32(r32(0x80065D5Cu) + 0x10) + 0x2DC) & 0x100000u)) { at_x = x; at_z = z; goto found; }
        for (i = 0; i < 32 && r32(plan + i * 4) == 0xFFFFFFFFu; i++) {}
        if (i < 32) for (i = 0x98; i; i--, offsets += 2) {
            dx = (uint32_t)(int32_t)(int8_t)mem_r8(offsets); dz = (uint32_t)(int32_t)(int8_t)mem_r8(offsets + 1);
            for (another = 0;; another = 1) {
                at_x = x + dx;
                at_z = z + dz; if (cell_is_free(plan, at_x, at_z)) goto found;
                at_z = z - dz; if (cell_is_free(plan, at_x, at_z)) goto found;
                at_x = x - dx;
                at_z = z + dz; if (cell_is_free(plan, at_x, at_z)) goto found;
                at_z = z - dz; if (cell_is_free(plan, at_x, at_z)) goto found;
                if (another || dx == dz) break;
                swapped(&dx, &dz);
            }
        }
        /* none: the registers as the original's last turn leaves them */
        offsets = 0x8005C074u + 0x97 * 2;
        dx = (uint32_t)(int32_t)(int8_t)mem_r8(offsets); dz = (uint32_t)(int32_t)(int8_t)mem_r8(offsets + 1);
        R[S3] = dx; R[S4] = dz; R[S6] = offsets + 2; R[S5] = 0x98;
        if (dx != dz) swapped(&dx, &dz);
        R[S0] = x - dx; R[S2] = z + dz; R[S1] = z - dz;
        goto none;
    found:
        w32(r32(sp + 0x4C), at_x);
        w32(r32(sp + 0x50), at_z);
        R[V0] = R[S7] + 2;
        goto out;
    }
    none:
        if (!(R[S8] == 0x10 && r32(sp + 0x48) == R[S8])) {
            v0 = r32(r32(sp + 0x54) + 0x58);
            if (!(v0 && mem_r16(v0 + 0xB6) == 0x22)) {
                R[S5] = 0;
                v1 = r32(R[GP] + 0x264);
                for (;;) {
                    v0 = r32(v1);
                    R[S5]++;
                    if (v0 != 0xFFFFFFFFu) {
                        R[S8] = 0x10; w32(sp + 0x48, 0x10); R[S7]++;
                        goto again;
                    }
                    if (!((int32_t)R[S5] < 0x20)) break;
                    v1 += 4;
                }
            }
        }
        if ((int32_t)R[S7] < 0x100) {
            t0 = r32(sp + 0x54);
            v0 = r32(t0 + 0x58);
            if (!(v0 && mem_r16(v0 + 0xB6) == 0x22)) {
                R[A0] = 0; R[A1] = 0; R[A2] = r32(sp + 0x40); R[A3] = t0;
                w32(t0 + 0xA8, r32(t0 + 0xA8) | 0x8000u);
                DEAD(NO_V0);
                CALL(8002EDF0, 4, 8002F358);
                sp = R[SP];
                if (R[V0]) {
                    R[A0] = 1; R[A1] = 1; R[A2] = r32(sp + 0x40); R[A3] = r32(sp + 0x54);
                    DEAD(NO_V0);
                    CALL(8002EDF0, 4, 8002F370);
                    sp = R[SP];
                    R[A0] = r32(sp + 0x40); R[A1] = R[A0]; R[A2] = r32(sp + 0x54); R[A3] = 0x80067E40u;
                    w32(sp + 0x10, 0);
                    DEAD(NO_V0);
                    CALL(8002E4F0, 4, 8002F38C);
                    sp = R[SP];
                }
                R[S7] = 0x100;
                goto again;
            }
        }
        t0 = r32(sp + 0x54);
        w32(t0 + 0xA8, r32(t0 + 0xA8) | 0x100000u);
        w32(r32(sp + 0x4C), 0x10);
        w32(r32(sp + 0x50), 0x10);
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x40, 0x18, 9);
    default:
        return leave_it(pc);
    }
}
