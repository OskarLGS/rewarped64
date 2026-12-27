/* The script instruction that stands for fifteen others (USA 80035D08): the kind is in bits 20 to 23 of the word, a
 * small signed number in bits 15 to 19 says which of its ways, and the operand (bits 0 to 11) is found as in the
 * other instructions (n_script_take.h). The game's name for none of it is known; what each kind does:
 *   1, 6  two vectors through one of six sums (the vector library's functions), the answer pushed
 *   2     the same with one vector from the object's own fields, or from a fixed one
 *   3, 4  fetch from, and store into, a table of words that one of the object's fields points to
 *   5     bring a vector (x and z, or all three) to the length that is popped
 *   7     look a name up among the game's list of entries; push where it is, or 0
 *   8, 10, 11  set, clear and ask the four flags that the game keeps for each entry (0x8006B688)
 *   9     ask the level's own function for a number, and keep it if it is a node
 *   12    twenty-four small commands of the level (sound, camera, the clock, the pad's name, ...)
 *   13, 14, 15  looking things up in the entry lists, placing, and one more call into the game
 * Every operand and result the original leaves in its frame is left there too (it is compared). It spoils v0 and the rest
 * as it likes: the caller (the interpreter's door) reads nothing of them. */
#include "parts.h"
#include "n_object.h"
#include "n_script_take.h"

enum { TOP = 0xBC, ENTRY_FLAGS = 0x8006B688, FIXED_VECTOR = 0x8005C1A4, BIG_RECORD = 0x80065DD8, BIG_RECORD_SIZE = 3180 };

static int32_t quotient(int32_t a, int32_t b) { return b == 0 ? 0 : b == -1 ? (int32_t)(0u - (uint32_t)a) : a / b; }
static uint32_t flags_of(uint32_t operand) { return ENTRY_FLAGS + (r32(operand) >> 8) * 4; }
/* the word of the object that a field (the instruction's bits 10 to 12, times four) of the object points to, plus 0x40 */
#define FIELD(o, w) r32((o) + ((w) >> 10 & 0x1C) + 0x40)

int script_question(void); /* n_script_steps.c: the questions asked most, in one go */

uint32_t script_kind_commands(uint32_t pc)
{
    uint32_t w, o, type, top, p, len, a, b;
    int32_t sel;
    switch (pc) {
    case 0:
#ifndef R64_SMALL /* on the N64 the script interpreter has asked it already (n_script.c); here, so that it is checked too */
        if (script_question()) return R[RA];
#endif
        frame_in(0x70, 0x50, 6);
        R[S3] = R[A0]; R[S2] = R[A1];
        R[S1] = take_operand(R[S3], R[S2] & 0xFFF);
        type = R[S2] >> 20 & 0xF;
        if (type == 0) goto leave;
        if (type == 1 || type == 6) goto vectors;
        switch (type) { /* no call inside this one */
        case 2: goto vector_object;
        case 3: goto table_fetch;
        case 4: goto table_store;
        case 5: goto vector_length;
        case 7: goto entry_by_name;
        case 8: goto entry_flag_set;
        case 9: goto level_number;
        case 10: goto entry_flag_change;
        case 11: goto entry_flag_ask;
        case 12: goto commands;
        case 13: goto lookup_pair;
        case 14: goto placed;
        default: goto one_more_call;
        }

    vectors:
        w = R[S2]; o = R[S3]; sel = (int32_t)(w << 12) >> 27;
        R[A0] = (w >> 20 & 0xF) == 6 ? R[S1] : o + 0x60;
        R[A1] = sel & 8 ? FIXED_VECTOR : FIELD(o, w) + 0x60;
        if ((sel & 7) == 5) goto leave;
        if ((sel & 7) == 0 || (sel & 7) == 4) { DEAD(NO_V0); CALL(80031A54, 2, 80035E38); }
        else if ((sel & 7) == 1) { DEAD(NO_V0); CALL(80031C74, 2, 80035E4C); }
        else if ((sel & 7) == 2 || (sel & 7) == 6) { DEAD(NO_V0); CALL(80031B50, 2, 80035E60); }
        else if ((sel & 7) == 3) { DEAD(NO_V0); CALL(80031CF0, 2, 80035E74); }
        else { DEAD(NO_V0); CALL(80031D4C, 2, 80035E88); }
        goto push_result;

    vector_object:
        w = R[S2]; o = R[S3]; sel = (int32_t)(w << 12) >> 27;
        if (mem_r8(o + 0x120) - 6u < 2u) {
            R[A0] = FIELD(o, w) + 0x60; R[A1] = R[S1];
            DEAD(NO_V0);
            CALL(80031DDC, 2, 800361F4);
        } else {
            R[A0] = sel & 1 ? FIXED_VECTOR : FIELD(o, w) + 0x60;
            R[A1] = R[S1];
            DEAD(NO_V0);
            CALL(80031DA8, 2, 800361D0);
        }
        goto push_result;

    table_fetch:
        o = R[S3]; top = r32(o + TOP);
        w32(top, r32(FIELD(o, R[S2]) + (r32(R[S1]) >> 8) * 4 + 0x40));
        w32(o + TOP, top + 4);
        goto leave;

    table_store:
        o = R[S3]; top = r32(o + TOP);
        w32(o + TOP, top - 4);
        w32(FIELD(o, R[S2]) + (r32(R[S1]) >> 8) * 4 + 0x40, r32(top - 4));
        goto leave;

    vector_length: /* the vector at s1 brought to the length on top of the stack (both in 1/256ths) */
        o = R[S3]; top = r32(o + TOP);
        w32(o + TOP, top - 4);
        sel = (int32_t)(R[S2] << 12) >> 27;
        R[S3] = R[S1];
        R[S2] = (uint32_t)((int32_t)r32(top - 4) >> 8);
        R[S4] = (uint32_t)((int32_t)r32(R[S1]) >> 8);
        R[S5] = (uint32_t)((int32_t)r32(R[S1] + 8) >> 8);
        if (sel & 1) { /* along the ground only */
            R[A0] = R[S4] * R[S4] + R[S5] * R[S5];
            DEAD(NO_V0);
            CALL(8003D9DC, 1, 80035EEC);
            len = R[V0];
        } else {
            R[S0] = (uint32_t)((int32_t)r32(R[S1] + 4) >> 8);
            R[A0] = R[S4] * R[S4] + R[S0] * R[S0] + R[S5] * R[S5];
            DEAD(NO_V0);
            CALL(8003D9DC, 1, 80035F2C);
            len = R[V0];
            if (len == 0) w32(R[S1] + 4, 0);
            else w32(R[S1] + 4, (uint32_t)quotient((int32_t)(R[S0] * R[S2]), (int32_t)len) << 8);
        }
        if ((int32_t)R[S2] >= 0x11) { /* a long way: in sixteenths, so as not to overflow */
            int32_t sixteenth = (int32_t)len, v;
            sixteenth = (sixteenth < 0 ? sixteenth + 15 : sixteenth) >> 4;
            if (sixteenth == 0) goto vector_zero;
            v = (int32_t)(R[S4] * R[S2]);
            w32(R[S3], (uint32_t)quotient((v < 0 ? v + 15 : v) >> 4, sixteenth) << 8);
            v = (int32_t)(R[S5] * R[S2]);
            w32(R[S3] + 8, (uint32_t)quotient((v < 0 ? v + 15 : v) >> 4, sixteenth) << 8);
        } else if (len == 0) goto vector_zero;
        else { /* (a length over 0x1000 with a size of 0x11 or less is not possible: the original's way for it is left out) */
            a = r32(R[S3]) * R[S2]; b = r32(R[S3] + 8) * R[S2];
            w32(R[S3], (uint32_t)quotient((int32_t)a, (int32_t)len));
            w32(R[S3] + 8, (uint32_t)quotient((int32_t)b, (int32_t)len));
        }
        goto leave;
    vector_zero:
        w32(R[S3] + 8, 0); w32(R[S3], 0);
        goto leave;

    entry_by_name:
        if (!R[S1]) goto leave;
        if (!r32(R[S1])) goto push_zero;
        if (!(r32(flags_of(R[S1])) & 1)) goto push_zero;
        R[S2] = 3; R[S4] = 0x80020000u; R[S0] = 0x80068EB8u;
        do {
            R[A0] = R[S0]; R[S0] += 8; R[S2]++;
            R[A2] = r32(R[S1]); R[A1] = 0x80019AACu;
            DEAD(NO_V0);
            CALL(80019844, 3, 800362D8);
            if (R[V0]) break;
        } while ((int32_t)R[S2] < 5);
        goto push_result;

    entry_flag_set:
        if (!R[S1]) goto leave;
        p = flags_of(R[S1]);
        if ((int32_t)((int32_t)(R[S2] << 12) >> 27) != 0) w32(p, r32(p) & ~2u);
        else w32(p, r32(p) | 2u);
        goto leave;

    level_number:
        if (R[S1]) {
            R[A0] = r32(0x80065D5C); R[A1] = R[S1];
            DEAD(NO_V0);
            CALL(80028D8C, 2, 800365A8);
            a = R[V0];
        } else a = r32(0x80065D5C);
        if ((int32_t)a < -0xFE) w32(FIELD(R[S3], R[S2]) + 0x18, a);
        goto leave;

    entry_flag_change:
        sel = (int32_t)(R[S2] << 12) >> 27;
        if (!R[S1] || (uint32_t)sel >= 10) goto leave;
        if (sel == 6 || sel == 7) goto leave;
        if (sel == 4) {
            R[A0] = r32(R[S1]);
            DEAD(NO_V0);
            CALL(80021008, 1, 800363DC);
        } else if (sel == 5) {
            R[A0] = r32(R[S1]);
            DEAD(NO_V0);
            CALL(80020F68, 1, 8003640C);
        }
        p = flags_of(R[S1]);
        sel = (int32_t)(R[S2] << 12) >> 27; /* read again: a call may have come back here */
        switch (sel) {
        case 0: w32(p, r32(p) & ~4u); break;
        case 1: w32(p, r32(p) | 4u); break;
        case 2: case 4: w32(p, r32(p) & ~8u); break;
        case 3: case 5: w32(p, r32(p) | 8u); break;
        case 8: w32(p, r32(p) & ~1u); break;
        default: w32(p, r32(p) | 1u); break;
        }
        goto leave;

    entry_flag_ask:
        sel = (int32_t)(R[S2] << 12) >> 27;
        if (sel < 1 || sel > 3) goto leave;
        o = R[S3]; top = r32(o + TOP);
        w32(o + TOP, top + 4);
        if (!R[S1]) a = 0;
        else if (sel == 1) a = ((r32(flags_of(R[S1])) >> 1) ^ 1) & 1;
        else a = r32(flags_of(R[S1])) & (sel == 2 ? 4u : 8u);
        w32(top, a);
        goto leave;

    commands:
        w = R[S2]; o = R[S3];
        sel = (int32_t)(w >> 15 & 0x1F);
        if (sel >= 0x18) goto leave;
        if (sel == 0) {
            R[A0] = o; R[A2] = 0;
            R[A1] = BIG_RECORD + mem_r8(R[S1] + 1) * BIG_RECORD_SIZE; R[A3] = mem_r16(R[S1] + 2);
            DEAD(NO_V0);
            CALL(8002FF3C, 4, 80036640);
        } else if (sel == 1) {
            R[A0] = BIG_RECORD + (r32(R[S1]) >> 8) * BIG_RECORD_SIZE;
            DEAD(NO_V0);
            CALL(80030388, 1, 80036688);
        } else if (sel == 2) {
            if ((w >> 12 & 7) == 0) {
                R[A0] = o; R[A1] = 0x80068EA0u + ((r32(R[S1]) >> 8) << 3);
                DEAD(NO_V0);
                CALL(8001962C, 2, 800366D0);
            } else if ((w >> 12 & 7) == 1) {
                R[A1] = r32(R[S1]); R[A0] = o;
                DEAD(NO_V0);
                CALL(8001962C, 2, 800366E4);
            }
        } else if (sel == 3) {
            R[A0] = r32(R[S1]);
            DEAD(NO_V0);
            CALL(80033154, 1, 800366F8);
        } else if (sel == 4) {
            w32(r32(R[S1]) + 0x18, r32(0x80065D60));
        } else if (sel == 5) {
            DEAD(NO_V0);
            CALL(80034C0C, 0, 8003671C);
        } else if (sel == 6) {
            R[A0] = r32(R[S1]);
            DEAD(NO_V0);
            CALL(80034C1C, 1, 80036730);
        } else if (sel == 7) {
            DEAD(NO_V0);
            CALL(8001AAC8, 0, 80036740);
        } else if (sel == 8) { /* the angle from one place to another: the second's own height gap, over the distance */
            R[S0] = FIELD(o, w) + 0x60;
            R[A0] = R[S0]; R[A1] = R[S1];
            DEAD(NO_V0);
            CALL(80031CF0, 2, 80036768);
            R[A1] = R[V0]; R[A0] = r32(R[S0] + 4) - r32(R[S1] + 4);
            DEAD(NO_V0);
            CALL(8004F794, 2, 8003677C);
            goto push_result;
        } else if (sel == 9) {
            w32(0x80060AC0u, r32(R[S1]) >> 8);
        } else if (sel == 10) {
            R[A0] = r32(R[S1]) >> 8;
            DEAD(NO_V0);
            CALL(80012F7C, 1, 800367B0);
        } else if (sel == 11) {
            if ((w >> 12 & 7) == 0) {
                R[A0] = 1;
                DEAD(NO_V0);
                CALL(8002FCA0, 1, 800367E0);
            } else if ((w >> 12 & 7) == 1) {
                R[A0] = 0;
                DEAD(NO_V0);
                CALL(8002FCA0, 1, 800367F0);
            }
        } else if (sel == 12) {
            w32(R[S1], r32(0x8003AE8Cu));
        } else if (sel == 13) {
            w32(0x8003AE8Cu, r32(R[S1]));
        } else if (sel == 14) {
            w32(FIELD(o, w) + 0x14, r32(R[S1]));
        } else if (sel == 15) {
            R[V0] = r32(r32(R[S1]) + 0x14);
            goto push_result;
        } else if (sel == 16) {
            w32(FIELD(o, w) + 0x10, r32(R[S1]));
        } else if (sel == 17) {
            R[V0] = r32(r32(R[S1]) + 0x10);
            goto push_result;
        } else if (sel == 18) { /* every thing the property list names that the game has marked, told something */
            R[A1] = 0x287; R[A2] = 0;
            w32(R[SP] + 0x4C, 1); w32(R[SP] + 0x10, R[SP] + 0x48); w32(R[SP] + 0x14, 2);
            w32(R[SP] + 0x18, 0); w32(R[SP] + 0x1C, 0); w32(R[SP] + 0x20, 0);
            R[A0] = r32(o + 0xF0); R[A3] = 0;
            DEAD(NO_V0);
            CALL(80032710, 4, 8003691C);
            if (!R[V0] || (int32_t)r32(R[SP] + 0x48) <= 0) goto leave;
            R[S1] = 0; R[S4] = ENTRY_FLAGS; R[S2] = R[V0];
            for (;;) {
                a = (uint32_t)(int32_t)(int16_t)mem_r16(R[S2]);
                R[S0] = a * 4 + R[S4];
                p = r32(R[S0]);
                if (p & 1) {
                    R[A0] = a << 8;
                    DEAD(NO_V0);
                    CALL(8001ABF8, 1, 80036970);
                    if (R[V0]) {
                        w32(R[SP] + 0x10, R[SP] + 0x4C);
                        R[A1] = R[V0]; R[A0] = R[S3]; R[A2] = 0x300; R[A3] = 1;
                        DEAD(NO_V0);
                        CALL(8001DB38, 5, 80036990);
                    }
                } else if (!(p & 2)) {
                    R[A0] = R[S3]; R[A2] = 0x4800; R[A1] = r32(0x80060A90u); R[A3] = 0;
                    w32(R[SP] + 0x10, 0);
                    DEAD(NO_V0);
                    CALL(8001DB38, 5, 800369B8);
                    w32(R[S0], r32(R[S0]) | 2);
                }
                R[S2] += 2;
                R[S1]++;
                if (!((int32_t)R[S1] < i32(R[SP] + 0x48))) goto leave;
            }
#ifdef R64_JPN
        } else if (sel == 19) { /* the page of recordings that is held is let go, for its room; or asked for again */
            if (r32(R[S1]) == 0) {
                DEAD(NO_V0);
                CALL(THERE(8001405C), 0, THERE(80036C0C));
            } else if (r32(R[S1]) == 0x100) {
                R[A0] = r32(THERE(0x80060E58)); R[A1] = 4; R[A2] = r32(THERE(0x80060E5C)); R[A3] = 0x6396347F;
                DEAD(NO_V0);
                CALL(80014024, 4, THERE(80036C30));
            }
#endif
        } else if (sel == 20) { /* two numbers of the pad's name for the controller, when it has the right kind of name */
            a = 0;
            if ((int8_t)mem_r8(0x80065BCCu) == 0) {
                a = (uint32_t)(int32_t)(int8_t)mem_r8(0x80065BCDu);
                if ((a == 0x53 || a == 0x73) && R[S1]) { w32(R[S1], mem_r8(0x80065BD2u)); w32(R[S1] + 4, mem_r8(0x80065BD3u)); }
            }
            R[V0] = a;
            goto push_result;
        } else if (sel == 21) {
            R[A0] = R[S3]; R[A1] = R[S3] + 0x78;
            DEAD(NO_V0);
            CALL(8001B0BC, 2, 800369F4);
            R[A0] = R[S3]; R[A1] = R[SP] + 0x28;
            DEAD(NO_V0);
            CALL(8001B630, 2, 80036A00);
        } else if (sel == 22) {
            DEAD(NO_V0);
#if LATER_DISC
            R[A0] = r32(R[S1]);
#endif
            CALL_AT(0x80072194u, LATER_DISC, 80036A10);
        } else if (sel == 23) {
            R[A1] = r32(GAME + 0x2A4); R[A3] = r32(GAME + 0x314); R[A0] = r32(r32(0x80061044u) + 8); R[A2] = 0;
            DEAD(NO_V0);
            CALL(800302AC, 4, 80036A3C);
        }
        goto leave;

    lookup_pair:
        w = R[S2]; o = R[S3];
        w32(R[SP] + 0x30, w >> 15 & 0x1F);
        w32(R[SP] + 0x34, FIELD(o, w));
        w32(R[SP] + 0x38, 0);
        w32(R[SP] + 0x3C, 0x7FFFFFFFu);
        w32(R[SP] + 0x40, r32(R[S1]));
        R[S5] = 0x80068EC0u; R[S0] = w >> 15; R[S4] = 0x80019ACCu; R[S2] = R[SP] + 0x30;
        R[A0] = R[S5]; R[A1] = R[S4]; R[A2] = R[S2];
        DEAD(NO_V0);
        CALL(80019844, 3, 80036AA0);
        R[S0] &= 0x17;
        if (R[S0]) {
            R[A0] = R[S5] - 8; R[A1] = R[S4]; R[A2] = R[S2];
            DEAD(NO_V0);
            CALL(80019844, 3, 80036AB8);
        }
        a = r32(R[SP] + 0x38);
        if (!a) goto push_zero;
        R[V0] = a;
        goto push_result;

    placed:
        a = FIELD(R[S3], R[S2]);
        if ((a & 0xFF800003u) != 0x80000000u) goto push_zero;
        R[A0] = a; R[A1] = 0; R[A2] = 0xFFFFFFFEu;
        DEAD(NO_V0);
        CALL(8002D0E8, 3, 80036B04);
        if (!R[V0]) goto push_zero;
        R[A0] = R[S1]; R[A1] = R[V0] + 8;
        DEAD(NO_V0);
        CALL(8003188C, 2, 80036B2C);
        top = r32(R[S3] + TOP);
        w32(top, R[V0]);
        w32(R[S3] + TOP, top + 4);
        DEAD(NO_V0);
        CALL(8002D85C, 0, 80036B44);
        goto leave;

    one_more_call:
        R[A0] = R[S3]; R[A1] = R[S2] >> 15 & 0x1F; R[A2] = r32(R[S1]);
        DEAD(NO_V0);
        CALL(80017CA8, 3, 80036B60);
        w32(R[S3] + 0xD4, R[V0]);
        goto leave;

    push_zero:
        R[V0] = 0;
    push_result:
        top = r32(R[S3] + TOP);
        w32(top, R[V0]);
        w32(R[S3] + TOP, top + 4);
    leave:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x70, 0x50, 6);
    default:
        return leave_it(pc);
    }
}
