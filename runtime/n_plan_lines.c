/* The level's list of wall pieces, drawn as lines on the collision plan (USA 8002EDF0). Names are guesses. */
#include "parts.h"
#include "n_object.h"

/* The level's table at 0x80067E40: at +0x1004 how many records, at +0x1008 / +0x100C / +0x1010 where its numbers are
 * measured from; the records are four halves each: a kind (the low three bits the shift that the numbers get, bits 1 to 3
 * above the second two, which of seven pieces it is), then three numbers. A record whose first half is 0 sets the three
 * scales (a 3-vector at sp + 0x30) from its numbers and the next record's, and the next record is then skipped.
 * a0 the object, a1 which pieces count (0: only kinds 2 and 6; 1: all but those; else all), a2 the place the plan is
 * round. Each piece that is near enough is drawn as a line by 8002D990, in cells of 0x2000; answers how many were
 * drawn. (s1 is the caller's, not set here: the original reads it before it is written.) */
uint32_t plan_segments(uint32_t pc)
{
    enum { TABLE = 0x80067E40u };
    uint32_t sp, a3, h0, kind, a2, a1, a0, v0, v1, x0, z0, x1, z1;
    switch (pc) {
    case 0:
        frame_in(0x68, 0x40, 9);
        sp = R[SP];
        R[S4] = R[A1]; R[S8] = R[A2];
        R[S0] = 0;
        R[S2] = TABLE;
        w32(sp + 0x68, R[A0]);
        R[S3] = 0;
        if (i32(R[S2] + 0x1004) <= 0) goto out;
        for (;;) {
            a3 = R[S2] + (R[S0] << 3);
            h0 = mem_r16(a3);
            if (h0 == 0) {
                R[S0]++;
                w32(sp + 0x30, (uint32_t)mem_r16(a3 + 2) << 8);
                w32(sp + 0x34, (uint32_t)mem_r16(a3 + 4) << 8);
                w32(sp + 0x38, (uint32_t)mem_r16(a3 + 6) << 8);
                a3 = R[S2] + (R[S0] << 3);
                R[S7] = mem_r16(a3 + 2); R[S6] = mem_r16(a3 + 4); R[S5] = mem_r16(a3 + 6);
                goto next;
            }
            kind = (((h0 >> 2) | 1u) & 0xE) >> 1;
            kind += 1;
            if (kind == 5) goto next;
            if (R[S4] == 0) { if (kind != 2 && kind != 6) goto next; }
            else if (R[S4] == 1) { if (kind == 2 || kind == 6) goto next; }
            a2 = R[S6] & 0xFFFF;
            w32(sp + 0x1C, r32(R[S2] + 0x100C) + ((uint32_t)i16(a3 + 4) << 4) - r32(R[S8] + 4));
            a0 = R[S1] & 0xFFFF;
            v1 = r32(sp + 0x34);
            w32(sp + 0x28, r32(sp + 0x1C) + (uint32_t)((int32_t)v1 >> (a2 < a0 ? a2 : a0)));
            if (R[S4] == 0) {
                if (!((int32_t)r32(sp + 0x1C) < 0x6401)) goto next;
                if ((int32_t)r32(sp + 0x28) < (int32_t)0xFFFE7000u) goto next;
            } else if (R[S4] == 1) {
                if ((int32_t)r32(sp + 0x28) < 0) goto next;
            }
            a1 = R[S7] & 0xFFFF;
            a2 = r32(R[S2] + 0x1008) + ((uint32_t)i16(a3 + 2) << 4) - r32(R[S8]);
            w32(sp + 0x18, a2);
            v0 = r32(R[S2] + 0x1010) + ((uint32_t)i16(a3 + 6) << 4) - r32(R[S8] + 8);
            w32(sp + 0x20, v0);
            R[S1] = mem_r16(a3) & 7;
            a0 = R[S1] & 0xFFFF;
            v1 = r32(sp + 0x30);
            w32(sp + 0x24, a2 + (uint32_t)((int32_t)v1 >> (a1 < a0 ? a1 : a0)));
            a2 = R[S5] & 0xFFFF; a1 = R[S1] & 0xFFFF;
            v1 = r32(sp + 0x38);
            a0 = r32(sp + 0x20);
            w32(sp + 0x2C, a0 + (uint32_t)((int32_t)v1 >> (a2 < a1 ? a2 : a1)));
            x0 = r32(sp + 0x18) << 2; if ((int32_t)x0 < 0) x0 += 0x1FFF;
            x1 = r32(sp + 0x24) << 2; if ((int32_t)x1 < 0) x1 += 0x1FFF;
            z0 = r32(sp + 0x20) << 2; if ((int32_t)z0 < 0) z0 += 0x1FFF;
            z1 = r32(sp + 0x2C) << 2; if ((int32_t)z1 < 0) z1 += 0x1FFF;
            R[A0] = (uint32_t)((int32_t)x0 >> 13); R[A1] = (uint32_t)((int32_t)z0 >> 13);
            R[A2] = (uint32_t)((int32_t)x1 >> 13); R[A3] = (uint32_t)((int32_t)z1 >> 13);
            w32(sp + 0x10, r32(sp + 0x68));
            DEAD(NO_V0);
            CALL(8002D990, 4, 8002F0AC);
            sp = R[SP];
            R[S3]++;
        next:
            R[S0]++;
            if (!((int32_t)R[S0] < i32(R[S2] + 0x1004))) break;
        }
    out:
        R[V0] = R[S3];
        SPARE(COMPILED);
        return frame_out(0x68, 0x40, 9);
    default:
        return leave_it(pc);
    }
}

/* Looks for a cell of the plan that is free, as near as can be to the one asked (a1, a2: x and z in cells, 16 and 16 being the
 * middle): the cell itself (8002EDA8), then rings of cells round it by the table of offsets at 0x8005C074 (two signed bytes each,
 * 0x98 of them, each offset tried in all of its eight places: the table is a diamond; the places of one ring are mirrored). A
 * cell that is free goes to *a3 (x) and the stack's first word (z); a0 and the stack's third and fourth words are the
 * caller's (the object at +0x14, a count that starts at +0x18). When no cell is free the plan is redone from the level's
 * wall pieces (plan_segments twice, 8002E4F0) and the search goes round again from the middle; after 0x100 tries
 * the object is flagged 0x100000 and (16, 16) is given. Answers the count plus 2, or 0 when it gave up (USA 8002F0F8). */
uint32_t cell_found_near(uint32_t pc)
{
    uint32_t sp, t0, v0, v1;
#define FREE(x, z, ret) R[A0] = (x); R[A1] = (z); DEAD(NO_V0); CALL(8002EDA8, 2, ret); sp = R[SP]
    switch (pc) {
    case 0:
        frame_in(0x40, 0x18, 9);
        sp = R[SP];
        R[S7] = r32(sp + 0x58);
        R[S8] = R[A1];
        w32(sp + 0x40, R[A0]); w32(sp + 0x48, R[A2]); w32(sp + 0x4C, R[A3]);
    again:
        R[S6] = 0x8005C074u;
        FREE(R[S8], r32(sp + 0x48), 8002F14C);
        if (!R[V0] && !(r32(r32(r32(0x80065D5Cu) + 0x10) + 0x2DC) & 0x100000u)) goto spiral;
        w32(r32(sp + 0x4C), R[S8]);
        w32(r32(sp + 0x50), r32(sp + 0x48));
        R[V0] = R[S7] + 2;
        goto out;
    spiral:
        R[S5] = 0;
        for (;;) {
            R[S3] = (uint32_t)(int32_t)(int8_t)mem_r8(R[S6]);
            R[S4] = (uint32_t)(int32_t)(int8_t)mem_r8(R[S6] + 1);
            R[S6] += 2;
            R[S0] = R[S8] + R[S3];
            R[S2] = r32(sp + 0x48) + R[S4];
            FREE(R[S0], R[S2], 8002F1D0);
            if (R[V0]) goto at_s0_s2;
            R[S1] = r32(sp + 0x48) - R[S4];
            FREE(R[S0], R[S1], 8002F1EC);
            if (R[V0]) goto at_s0_s1;
            R[S0] = R[S8] - R[S3];
            FREE(R[S0], R[S2], 8002F204);
            if (R[V0]) goto at_s0_s2;
            FREE(R[S0], R[S1], 8002F214);
            if (R[V0]) goto at_s0_s1;
            if (R[S3] != R[S4]) {
                R[S0] = R[S8] + R[S4];
                R[S2] = r32(sp + 0x48) + R[S3];
                FREE(R[S0], R[S2], 8002F23C);
                if (R[V0]) goto at_s0_s2;
                R[S1] = r32(sp + 0x48) - R[S3];
                FREE(R[S0], R[S1], 8002F258);
                if (R[V0]) goto at_s0_s1;
                R[S0] = R[S8] - R[S4];
                FREE(R[S0], R[S2], 8002F270);
                if (R[V0]) goto at_s0_s2;
                FREE(R[S0], R[S1], 8002F280);
                if (R[V0]) goto at_s0_s1;
            }
            R[S5]++;
            if (!((int32_t)R[S5] < 0x98)) break;
        }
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
        goto out;
    at_s0_s2:
        w32(r32(sp + 0x4C), R[S0]);
        w32(r32(sp + 0x50), R[S2]);
        R[V0] = R[S7] + 2;
        goto out;
    at_s0_s1:
        w32(r32(sp + 0x4C), R[S0]);
        w32(r32(sp + 0x50), R[S1]);
        R[V0] = R[S7] + 2;
    out:
        SPARE(COMPILED);
        return frame_out(0x40, 0x18, 9);
    default:
        return leave_it(pc);
    }
#undef FREE
}
