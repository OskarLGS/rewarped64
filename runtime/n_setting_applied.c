/* A setting the level's script asks for (USA 800281F8). a0 is a small record: a byte at +1 (the value), one at +2 saying
 * which of six settings it is, one at +0 (a switch, for the third). a1 is 1 or 2, which of two things it is for.
 *
 * The settings (byte at +2):
 *   1 and 3  a mode kept at 0x8005C634 (0x40 for 1, 0x20 for 3), unless it is that already. What goes with it is read out
 *            of the level's own table (property 0x109 of the record at 0x80065C90, the row the value picks) and kept in
 *            the words after the mode (+0x138 to +0x144). With 3 and the switch on, three of the game's numbers are copied
 *            in as well; with 1, the library is told (80025070) what a variable holds.
 *   2        the value is kept at 0x80065D90 (a1 = 1) or 0x80065D94;
 *   4        the game is changed to what the value says, by two of its own calls, unless it is there already;
 *   5        the mode is 0x100, and a1 is kept;
 *   6        a byte at 0x8005C63F is set.
 * It calls the game's own functions, so it is in parts (parts.h); the places they return to are in natives.txt. */
#include "parts.h"
#include "n_object.h"

enum { MODE = 0x8005C634, MODE_RECORD = 0x80065C90, KEPT = 0x80065D8C, FIRST = 0x80065D90, SECOND = 0x80065D94, ASKED = 0x80065D88,
       FLAG = 0x8005C63F, NUMBERS = 0x80065CF0, VARIABLE = 0x8005C774 };

uint32_t setting_applied(uint32_t pc)
{
    uint32_t rec, kind, change;
    switch (pc) {
    case 0:
        frame_in(0x48, 0x28, 6);
        R[S2] = rec = R[A0];
        R[S5] = R[A1];
        kind = (uint32_t)(int32_t)(int8_t)(mem_r8(rec + 2) - 1);
        if (kind >= 6) goto out;
        if (kind == 3) { /* the one the level is told to go into: the library changes it */
            R[A0] = (uint32_t)(int32_t)(int8_t)mem_r8(rec + 1);
            if (r32(KEPT) == R[A0]) goto out;
            DEAD(NO_V0);
            CALL(8002437C, 1, 8002827C);
            DEAD(NO_V0);
            CALL(8002513C, 0, 80028284);
            goto out;
        }
        if (kind == 1) {
            if (R[S5] != 1) w32(SECOND, mem_r8(rec + 1)); else w32(FIRST, mem_r8(rec + 1));
            goto out;
        }
        if (kind == 4) {
            if (r32(MODE) != 0x100) { w32(MODE, 0x100); w32(ASKED, R[S5]); }
            goto out;
        }
        if (kind == 5) { mem_w8(FLAG, 1); goto out; }
        change = kind == 0 ? 0x40 : 0x20;
        if (r32(MODE) == change) goto out;
        w32(MODE, change);
        R[S3] = 1;
        R[S0] = MODE_RECORD;
        R[A2] = R[S5] == 1 ? 0 : r32(R[S0] + 0xE4);
        R[A1] = 0x109;
        R[A0] = r32(R[S0] + 0xD4);
        R[A3] = 0;
        w32(R[SP] + 0x10, 0); w32(R[SP] + 0x14, R[S3]); w32(R[SP] + 0x18, 0); w32(R[SP] + 0x1C, 0); w32(R[SP] + 0x20, 0);
        DEAD(NO_V0);
        CALL(80032710, 4, 80028320);
        R[A1] = 1;
        R[S1] = R[V0] + (uint32_t)((int32_t)(int8_t)mem_r8(R[S2] + 1) * 4);
        R[A2] = 0;
        R[S0] = r32(r32(r32(R[S0] + 0xD4) + 4) + 0x10) + mem_r8(R[S1] + 2) * 4 + 0x194;
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(800142B4, 3, 80028358);
        R[S4] = r32(R[V0] + (mem_r8(R[S1] + 1) * 3 + r32(r32(R[V0] + 0x10) + 0x184)) * 4 + 0x10);
        w32(MODE + 0x138, r32(R[S0]));
        R[S0] = MODE;
        w32(R[S0] + 0x13C, mem_r8(R[S1] + 1));
        R[A0] = R[S4];
        if (mem_r8(R[S1]) == R[S3]) {
            w32(R[S0] + 0x140, 0);
        } else {
            R[A1] = 0x27F; R[A2] = 0; R[A3] = 2;
            DEAD(NO_V0);
            CALL(80032EDC, 4, 800283C0);
            w32(R[S0] + 0x140, (R[V0] - 1) << 8);
        }
        w32(R[S0] + 0x144, R[S5]);
        rec = R[S2];
        if ((int8_t)mem_r8(rec + 2) == 3 && (int8_t)mem_r8(rec)) {
            w32(R[S0] + 0x78, 0x10); w32(R[S0] + 0x74, 0x10);
            w32(R[S0] + 0x7C, r32(NUMBERS)); w32(R[S0] + 0x80, r32(NUMBERS + 4)); w32(R[S0] + 0x84, r32(NUMBERS + 8));
        } else if ((int8_t)mem_r8(rec + 2) == 1) {
            R[A1] = r32(VARIABLE);
            R[A0] = R[S4];
            DEAD(NO_V0);
            CALL(80025070, 2, 8002843C);
        }
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x48, 0x28, 6);
    default:
        return leave_it(pc);
    }
}
