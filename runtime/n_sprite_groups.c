/* The records of a sprite sheet's picture groups, and the rectangle a picture takes in its sheet (USA 80018088, 800181E0,
 * 800182B4, 80018304, 8001832C). Names and meanings are guesses from what each reads and writes.
 *
 * Records of 12 bytes carry in the halfword at +6 a group number (bits 10 to 12) and a flag (0x200). Each of the
 * functions that walk them answers -255, whatever happens. */
#include "parts.h"
#include "n_object.h"

enum { NONE = 0x6396347Fu, PM = 0x80061030u };

/* Goes through the first `count` records from the end, for the group a key names (a key that is a word with its low bit set
 * is the group itself, otherwise the key is looked for in the word at +4 of what each cell of the table points to; no key
 * means every group): with a1 on, each record of the group goes to the picture finder (80019090, parts), with a1 off its
 * flag 0x200 is cleared. The seven arguments: a1 on or off, a2 the key, a3 how many records, then on the stack the
 * records, how many cells the table has, and the table (USA 80018088). */
uint32_t group_records_handled(uint32_t pc)
{
    uint32_t v, a0;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 5);
        R[S1] = 0xFFFFFFFFu;
        R[S2] = r32(R[SP] + 0x38u);
        R[S4] = r32(R[SP] + 0x40u);
        if (R[A2] != NONE) {
            R[S0] = r32(R[SP] + 0x3Cu) + R[S1];
            if ((int32_t)R[S0] < 0) goto fail;
            for (;;) {
                v = r32(R[S4] + R[S0] * 4u);
                if ((v & 1) ? R[A2] == v : R[A2] == r32(v + 4u)) { R[S1] = R[S0]; break; }
                if ((int32_t)--R[S0] < 0) goto fail;
            }
        }
        R[S0] = R[A3] - 1u;
        if (R[A1] != 0) {
            R[S3] = 0xFFFFFFFFu;
            if ((int32_t)R[S0] < 0) goto fail;
            do {
                if (R[S1] == R[S3] || R[S1] == (mem_r16(R[S2] + 6u) >> 10 & 7)) {
                    R[A0] = R[S2]; R[A1] = R[S4];
                    DEAD(NO_V0);
                    CALL(80019090, 2, 8001815C);
                }
                R[S0]--;
                R[S2] += 0xCu;
            } while ((int32_t)R[S0] >= 0);
        } else {
            if ((int32_t)R[S0] < 0) goto fail;
            a0 = R[S2] + 6u;
            do {
                if (R[S1] == 0xFFFFFFFFu || R[S1] == (mem_r16(a0) >> 10 & 7)) mem_w16(a0, mem_r16(a0) & 0xFDFFu);
                R[S0]--;
                a0 += 0xCu;
            } while ((int32_t)R[S0] >= 0);
        }
    fail:
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 5);
    default:
        return leave_it(pc);
    }
}

/* The same for every entry of the level's index that is a sheet of kind 2 (80018048) or 3 (80018008), from the last
 * entry to the first (USA 800181E0): a0 is the key, a1 on or off. */
uint32_t group_records_of_entries(uint32_t pc)
{
    uint32_t entry, kind;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 6);
        R[S3] = PM;
        R[S1] = R[A0];
        R[S0] = r32(r32(PM + 0x18u) + 0x404u) - 1u;
        R[S2] = R[A1];
        if ((int32_t)R[S0] >= 0) {
            R[S5] = 2;
            R[S4] = 3;
            do {
                entry = r32(r32(PM + 0x18u) + R[S0] * 8u + 0x520u);
                if (!(entry & 3)) {
                    kind = r32(entry + 8u);
                    if (kind == 2) {
                        R[A0] = entry; R[A1] = R[S2]; R[A2] = R[S1];
                        DEAD(NO_V0);
                        CALL(80018048, 3, 80018280);
                    } else if (kind == 3) {
                        R[A0] = entry; R[A1] = R[S2]; R[A2] = R[S1];
                        DEAD(NO_V0);
                        CALL(80018008, 3, 8001826C);
                    }
                }
                R[S0]--;
            } while ((int32_t)R[S0] >= 0);
        }
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 6);
    default:
        return leave_it(pc);
    }
}

/* The two doors into the first of the above's callees (80018008, 80018048) with "on" and no key (USA 800182B4, 80018304). */
uint32_t first_records_all_on(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A2] = NONE; R[A1] = 1;
        DEAD(NO_V0);
        CALL(80018008, 3, 800182CC);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

uint32_t second_records_all_on(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A2] = NONE; R[A1] = 1;
        DEAD(NO_V0);
        CALL(80018048, 3, 8001831C);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The rectangle of a sheet's picture, in the sheet's own units, written as four halfwords (x, y, width, height) at a3.
 * a0 says how: 2 the picture's place in its page, as a cell of 16 and 64 wide, 16 or 256 wide by its depth; 1 the
 * box round the three corners of a small triangle, bytes at +0/+1, +4/+5, +8/+9 of the record, moved by the depth
 * (bits 7 and 8 of the halfword at +6) and scaled down by 2 or 4 or not. a1 is the sheet (its first byte says whether
 * its records are 16 or 24 bytes), a2 the picture's number shifted left by 8. The picture finder (80019090) is asked
 * first, for the record (USA 8001832C). */
uint32_t sprite_rectangle(uint32_t pc)
{
    uint32_t kind, t2, t1, x, x_min, x_max, y_min, y_max, w, h, row, p[3], q[3];
    int i;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S3] = R[A0];
        R[S2] = R[A3];
        kind = mem_r8(R[A1]);
        row = (uint32_t)((int32_t)R[A2] >> 8);
        if (kind == 2) { R[S1] = R[A1] + (row << 4) + 8u; R[S0] = R[S1] + 4u; }
        else if (kind == 5) { R[S1] = R[A1] + row * 24u + 12u; R[S0] = R[S1] + 4u; }
        else R[S0] = R[S1] + 4u;
        R[A0] = R[S0];
        R[A1] += 4u;
        DEAD(NO_V0);
        CALL(80019090, 2, 800183A4);
        t2 = mem_r16(R[S0] + 6u);
        t1 = t2 >> 7 & 3;
        if (R[S3] == 2) {
            x = mem_r16(R[S0] + 2u);
            mem_w16(R[S2], (x & 0x3F) << 4);
            mem_w16(R[S2] + 2u, x >> 6 & 0x1FF);
            mem_w16(R[S2] + 4u, t1 != 0 ? 0x100 : 0x10);
            mem_w16(R[S2] + 6u, 1);
        } else if (R[S3] == 1) {
            for (i = 0; i < 3; i++) { p[i] = mem_r8(R[S0] + (uint32_t)i * 4u); q[i] = mem_r8(R[S0] + (uint32_t)i * 4u + 1u); }
            x_min = p[0] < p[1] ? p[0] : p[1]; if (p[2] < x_min) x_min = p[2];
            x_max = p[0] > p[1] ? p[0] : p[1]; if (p[2] > x_max) x_max = p[2];
            y_min = q[0] < q[1] ? q[0] : q[1]; if (q[2] < y_min) y_min = q[2];
            y_max = q[0] > q[1] ? q[0] : q[1]; if (q[2] > y_max) y_max = q[2];
            w = x_max - x_min + 1u;
            h = y_max - y_min + 1u;
            mem_w16(R[S2], (t2 & 0xF) << 6);
            mem_w16(R[S2] + 2u, ((t2 << 4) & 0x100u) + y_min);
            if (t1 == 1) {
                mem_w16(R[S2] + 4u, w >> 1);
                mem_w16(R[S2], mem_r16(R[S2]) + (x_min >> 1));
            } else if (t1 == 0) {
                mem_w16(R[S2], mem_r16(R[S2]) + (x_min >> 2));
                mem_w16(R[S2] + 4u, w >> 2);
            } else if (t1 == 2) {
                mem_w16(R[S2] + 4u, w);
                mem_w16(R[S2], mem_r16(R[S2]) + x_min);
            }
            mem_w16(R[S2] + 6u, h);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}
