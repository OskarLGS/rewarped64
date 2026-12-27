/* One of twenty-one services an object's script can ask for (USA 80017CA8). Names are guesses.
 * a0 is the object (its script stack's top is the word at +0xBC), a1 the service, a2 its argument. Most services only call a
 * routine that a level file brings to memory (above the program: CALL_AT), with the argument or none; the answer is the
 * routine's. Two of them (19 and 20) save and restore a nine-byte record of a table at 0x8006B0E8 (36 bytes a group of
 * four, nine a record: group = argument >> 8, record = its low byte; 40 groups) by way of the script's stack, as three
 * words; a group out of range pushes three zeros and pops three words, and either way the last word pushed is the answer
 * when pushing. Service 15 needs a record of a table kept at gp+0x90 (1,420 bytes a record, from 0x6F4 on): without that
 * table the answer is 1. The services 0, 1, 4, 6 to 9, 11 and anything past 20 do nothing and answer 1.
 * It is in parts because of the calls and its jump table's cases, each a function of its own for the analysis. */
#include "parts.h"
#include "n_object.h"

enum { RECORDS = 0x8006B0E8u, STACK = 0xBC, GROUPS = 0x28 };

uint32_t script_service(uint32_t pc)
{
    uint32_t obj, arg, rec, top, a, b, c, k;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        obj = R[A0];
        arg = R[A2];
        R[A3] = arg;
        R[T0] = obj;
        k = R[A1] < 0x15 ? R[A1] : 0xFF;
        if (k == 2) {
            R[A0] = 0x80;
            DEAD(NO_V0);
            CALL_AT(0x80071590u, 1, 80017CE8);
            R[V0] = 1;
            goto out;
        }
        if (k == 3) {
            R[A0] = arg;
            DEAD(NO_V0);
            CALL_AT(0x800717D8u, 1, 80017CF8);
            goto out;
        }
        if (k == 5) {
            DEAD(NO_V0);
            CALL_AT(0x800718D0u, 0, 80017D08);
            goto out;
        }
        if (k == 10) {
            DEAD(NO_V0);
            CALL_AT(0x80071930u, 0, 80017D18);
            goto out;
        }
        if (k == 12) {
            DEAD(NO_V0);
            CALL_AT(0x80071974u, 0, 80017D28);
            goto out;
        }
        if (k == 13) {
            R[A0] = arg;
            DEAD(NO_V0);
            CALL_AT(0x80071C8Cu, 1, 80017D38);
            goto out;
        }
        if (k == 14) {
            R[A0] = arg;
            DEAD(NO_V0);
            CALL_AT(0x80072094u, 1, 80017D48);
            goto out;
        }
        if (k == 15) {
            R[V1] = r32(R[GP] + 0x90u);
            if (R[V1] == 0) { R[V0] = 1; goto out; }
            R[A0] = R[V1] + arg * (LATER_DISC ? 1424u : 1420u) + 0x6F4u;
            R[A1] = 0;
            DEAD(NO_V0);
            CALL_AT(0x80071ABCu, 2, 80017D88);
            DEAD(NO_V0);
            CALL_AT(0x800719D8u, 0, 80017D90);
            R[V0] = 0;
            goto out;
        }
        if (k == 16) {
            R[A0] = arg;
            DEAD(NO_V0);
            CALL_AT(0x80071D38u, 1, 80017DA0);
            goto out;
        }
        if (k == 17) {
            R[A0] = arg;
            DEAD(NO_V0);
            CALL_AT(0x80071DA8u, 1, 80017DB0);
            goto out;
        }
        if (k == 18) {
            R[A0] = arg;
            DEAD(NO_V0);
            CALL_AT(0x80071880u, 1, 80017DC0);
            goto out;
        }
        if (k == 19) {
            top = r32(obj + STACK);
            if ((uint32_t)((int32_t)arg >> 8) < GROUPS) {
                rec = RECORDS + ((uint32_t)((int32_t)arg >> 8) * 36u) + (arg & 0xFF) * 9u;
                a = mem_r8(rec + 7) | mem_r8(rec + 8) << 8;
                w32(top, a);
                b = mem_r8(rec + 3) | mem_r8(rec + 4) << 8 | mem_r8(rec + 5) << 16 | (uint32_t)mem_r8(rec + 6) << 24;
                w32(top + 4, b);
                c = mem_r8(rec) | mem_r8(rec + 1) << 8 | mem_r8(rec + 2) << 16;
                w32(top + 8, c);
            } else {
                w32(top, 0); w32(top + 4, 0); w32(top + 8, 0);
            }
            w32(obj + STACK, top + 12);
            R[V0] = r32(top + 8);
            goto out;
        }
        if (k == 20) {
            if ((uint32_t)((int32_t)arg >> 8) < GROUPS) {
                rec = RECORDS + ((uint32_t)((int32_t)arg >> 8) * 36u) + (arg & 0xFF) * 9u;
                top = r32(obj + STACK) - 4;
                a = r32(top);
                mem_w8(rec, a); mem_w8(rec + 1, a >> 8); mem_w8(rec + 2, a >> 16);
                top -= 4;
                a = r32(top);
                mem_w8(rec + 3, a); mem_w8(rec + 4, a >> 8); mem_w8(rec + 5, a >> 16); mem_w8(rec + 6, a >> 24);
                top -= 4;
                a = r32(top);
                mem_w8(rec + 7, a); mem_w8(rec + 8, a >> 8);
                w32(obj + STACK, top);
            } else {
                w32(obj + STACK, r32(obj + STACK) - 12);
            }
            R[V0] = 0;
            goto out;
        }
        R[V0] = 1;
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
