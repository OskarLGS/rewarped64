/* The camera's change of square, or of the entry it works from (USA 800215E8; called with the object (a0), the level
 * entry (a1), a place along its rows (a2) and some flags (a3: 2 keep the marks, 8 force, 0x10 skip the drop)). It works
 * out what changed (bits in s5: 1 the object, 2 the entry, 4 the place, 8 the row, 0x10 the key row), shifts the pair of
 * row lists from the old row to the new one a step at a time, hands over and drops the records of the old object's
 * types, writes the new state into the camera's variables and asks for the angles and limits to be worked out again.
 * Names are guesses. Nothing is kept in C across a call: the values live in saved registers and on the stack. */
#include "parts.h"
#include "n_object.h"

int read_property(void), property_value(void), property_length(void);
int reference_release_refs(void), type_lists_object(void), type_mark_in_use(void), release_all_pins_everywhere(void);
uint32_t type_unmark(uint32_t pc), type_released(uint32_t pc), pair_rows_referenced(uint32_t pc), pair_rows_handed(uint32_t pc);
uint32_t pending_records_settle(uint32_t pc), list_record_unpacked(uint32_t pc), wait_until_loaded(uint32_t pc);
uint32_t camera_enter(uint32_t pc);

enum { V = 0x80065C90, SETUP = 0x80061030 };

#define SPV R[SP]

static void ask103(void)
{
    uint32_t sp = SPV;
    R[A0] = R[S6];
    R[A1] = 0x103;
    R[A2] = 0;
    R[A3] = 0;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, 2);
    w32(sp + 0x18u, 0);
    w32(sp + 0x1Cu, 0);
    w32(sp + 0x20u, 0);
    read_property();
}

static void ask176(uint32_t key)
{
    uint32_t sp = SPV;
    R[A0] = r32(V + 0xD4u);
    R[A1] = 0x176;
    R[A2] = key;
    R[A3] = 0;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, 1);
    w32(sp + 0x18u, 0);
    w32(sp + 0x1Cu, 0);
    w32(sp + 0x20u, 0);
    read_property();
}

/* the two words at gp+0x230 and gp+0x240 swap; a2 is left holding the old first, as the original leaves it */
static void swap_pair(void)
{
    uint32_t a = r32(R[GP] + 0x240u), b = r32(R[GP] + 0x230u);
    w32(R[GP] + 0x230u, a);
    w32(R[GP] + 0x240u, b);
    R[A2] = b;
}

uint32_t camera_enter(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, v, t;
        frame_in(0x70, 0x48, 9);
        sp = R[SP];
        R[S6] = R[A1];
        R[FP] = R[A2];
        R[S5] = 0;
        w32(sp + 0x7Cu, R[A3]);
        w32(sp + 0x70u, R[A0]);
        w32(sp + 0x40u, 1);
        if (R[A3] & 8u) R[S5] = 7;
        if (R[S6] == 0) goto begin_game;
        if (R[A0] == 0) goto begin_game_a;
        v = r32(V + 0xCCu);
        if (R[A0] != v) {
            R[S5] |= 1;
            if (v != 0) {
                uint32_t a3 = r32(sp + 0x7Cu);
                w32(sp + 0x40u, a3 & 2u);
                if (!(a3 & 0x10u)) {
                    R[S3] = r32(v + 0x10u);
                    w32(V + 0xD0u, R[A0]);
                    R[S1] = 0;
                    if ((int32_t)r32(R[S3] + 0x190u) > 0) {
                        R[S2] = 0x194;
                        do {
                            R[S0] = R[S3] + R[S2];
                            R[A0] = R[S0];
                            R[A1] = 0;
                            reference_release_refs();
                            if (R[V0] != 0) {
                                R[A0] = R[S0];
                                R[A1] = 1;
                                R[A2] = 0;
                                DEAD(NO_V0);
                                CALL(800142B4, 3, 800216C8);
                                R[S0] = R[V0];
                                R[A0] = r32(SPV + 0x70u);
                                R[A1] = R[S0];
                                type_lists_object();
                                if (R[V0] == 0) {
                                    R[A0] = R[S0];
                                    DEAD(NO_V0);
                                    CALL_OURS(type_unmark, 8002157C, 1, 800216E8);
                                }
                            }
                            R[S1]++;
                            R[S2] += 4;
                        } while ((int32_t)R[S1] < (int32_t)r32(R[S3] + 0x190u));
                    }
                }
            }
        }
        v = r32(V + 0xD4u);
        if (R[S6] != v || (r32(SPV + 0x7Cu) & 8u)) {
            R[S5] |= 2;
            R[A0] = R[S6];
            R[A1] = 0x27F;
            R[A2] = 0;
            R[A3] = 2;
            property_length();
            R[S7] = R[V0];
            sp = SPV;
            w32(sp + 0x3Cu, (R[S7] - 1u) << 8);
            R[A0] = R[S6];
            R[A1] = 0x29;
            R[A2] = 0;
            R[A3] = 0;
            w32(sp + 0x10u, 0);
            w32(sp + 0x14u, 2);
            w32(sp + 0x18u, 0);
            property_value();
            w32(sp + 0x34u, R[V0]);
        } else {
            sp = SPV;
            R[S7] = r32(V + 0xECu);
            w32(sp + 0x3Cu, r32(V + 0xE4u));
            w32(sp + 0x34u, r32(V + 0xF0u));
        }
        sp = SPV;
        v = r32(0x80065D80u);
        w32(sp + 0x38u, v);
        if (r32(sp + 0x34u) != v) R[S5] |= 0x10;
        if ((int32_t)R[FP] < 0) R[FP] = 0;
        else if ((int32_t)r32(sp + 0x3Cu) < (int32_t)R[FP]) R[FP] = r32(sp + 0x3Cu);
        if (R[FP] != r32(V + 0xE0u)) R[S5] |= 4;
        t = (uint32_t)((int32_t)R[FP] >> 8);
        w32(sp + 0x30u, t);
        if (t != r32(V + 0xE8u)) R[S5] |= 8;
        w32(V + 0x118u, r32(V + 0x6Cu));
        w32(V + 0x11Cu, r32(V + 0x70u));
        w32(V + 0x120u, r32(V + 0x74u));
        R[S4] = r32(r32(sp + 0x70u) + 0x10u);
        R[S4] = r32(R[S4]);
        R[S0] = V;
        if ((R[S5] & 7u) == 0) goto copy_vectors;
        if (R[S4] != 0) {
            ask103();
            R[A0] = R[V0];
            R[A1] = 1;
            R[A2] = 1;
            DEAD(NO_V0);
            CALL(800142B4, 3, 8002187C);
            w32(SPV + 0x44u, R[V0]);
        }
        if (R[S5] & 2u) {
            DEAD(NO_V0);
            CALL(8001AC74, 0, 80021894);
            release_all_pins_everywhere();
            swap_pair();
            sp = SPV;
            if ((int32_t)r32(sp + 0x30u) < ((int32_t)R[S7] >> 1)) {
                R[S1] = 0;
                if (R[S4] != 0) {
                    R[A0] = r32(r32(sp + 0x44u) + 0x10u);
                    R[A1] = r32(R[GP] + 0x22Cu);
                    R[A3] = 1;
                    DEAD(NO_V0);
                    CALL_OURS(list_record_unpacked, 8002AA14, 4, 800218DC);
                    w32(R[GP] + 0x22Cu, R[V0]);
                }
                R[S1] = 0;
                R[A0] = R[S6];
                R[A1] = R[S1];
                R[A2] = 2;
                DEAD(NO_V0);
                CALL_OURS(pair_rows_referenced, 80022C9C, 3, 800218F4);
                R[A0] = R[S6];
                R[A1] = R[S1];
                R[A2] = 2;
                DEAD(NO_V0);
                CALL_OURS(pair_rows_handed, 8001AD68, 3, 80021904);
            } else {
                if (R[S4] != 0) {
                    R[A0] = r32(r32(sp + 0x44u) + R[S7] * 4u + 0x10u);
                    R[A1] = r32(R[GP] + 0x22Cu);
                    R[A3] = 0;
                    DEAD(NO_V0);
                    CALL_OURS(list_record_unpacked, 8002AA14, 4, 8002192C);
                    w32(R[GP] + 0x22Cu, R[V0]);
                }
                R[S1] = R[S7] - 1u;
                R[S0] = R[S1] << 8;
                R[A0] = R[S6];
                R[A1] = R[S0];
                R[A2] = 1;
                DEAD(NO_V0);
                CALL_OURS(pair_rows_referenced, 80022C9C, 3, 80021948);
                R[A0] = R[S6];
                R[A1] = R[S0];
                R[A2] = 1;
                DEAD(NO_V0);
                CALL_OURS(pair_rows_handed, 8001AD68, 3, 80021958);
            }
        } else {
            R[S1] = r32(R[S0] + 0xE8u);
        }
        R[S2] = r32(SPV + 0x30u) - R[S1];
        if (R[S2] != 0) {
            R[S3] = r32(SPV + 0x44u) + R[S1] * 4u;
            do {
                swap_pair();
                if ((int32_t)R[S2] > 0) {
                    R[S3] += 4;
                    R[S1]++;
                    if (R[S4] != 0) {
                        R[A0] = r32(R[S3] + 0x10u);
                        R[A1] = r32(R[GP] + 0x22Cu);
                        R[A3] = 1;
                        DEAD(NO_V0);
                        CALL_OURS(list_record_unpacked, 8002AA14, 4, 800219B8);
                        w32(R[GP] + 0x22Cu, R[V0]);
                    }
                    R[S0] = R[S1] << 8;
                    R[A0] = R[S6];
                    R[A1] = R[S0];
                    R[A2] = 2;
                    DEAD(NO_V0);
                    CALL_OURS(pair_rows_referenced, 80022C9C, 3, 800219D0);
                    R[A0] = R[S6];
                    R[A1] = R[S0];
                    R[A2] = 2;
                    DEAD(NO_V0);
                    CALL_OURS(pair_rows_handed, 8001AD68, 3, 800219E0);
                    R[S2]--;
                } else {
                    if (R[S4] != 0) {
                        R[A0] = r32(R[S3] + 0x10u);
                        R[A1] = r32(R[GP] + 0x22Cu);
                        R[A3] = 0;
                        DEAD(NO_V0);
                        CALL_OURS(list_record_unpacked, 8002AA14, 4, 80021A00);
                        w32(R[GP] + 0x22Cu, R[V0]);
                    }
                    R[S3] -= 4;
                    R[S1]--;
                    R[S0] = R[S1] << 8;
                    R[A0] = R[S6];
                    R[A1] = R[S0];
                    R[A2] = 1;
                    DEAD(NO_V0);
                    CALL_OURS(pair_rows_referenced, 80022C9C, 3, 80021A20);
                    R[A0] = R[S6];
                    R[A1] = R[S0];
                    R[A2] = 1;
                    DEAD(NO_V0);
                    CALL_OURS(pair_rows_handed, 8001AD68, 3, 80021A30);
                    R[S2]++;
                }
            } while (R[S2] != 0);
        }
        if (R[S4] != 0) {
            ask103();
            R[A0] = R[V0];
            R[A1] = 1;
            reference_release_refs();
        }
        R[A0] = r32(R[S6] + 4u);
        R[A1] = 0x13B;
        DEAD(NO_V0);
        CALL_OURS(pending_records_settle, 8001AE64, 2, 80021A84);
        if ((R[S5] & 7u) == 0) goto copy_vectors;
        sp = SPV;
        if (R[S5] & 1u) {
            R[S4] = r32(r32(sp + 0x70u) + 0x10u);
            if (r32(GAME + 0xA4u) == 0x600 && !(r32(sp + 0x7Cu) & 2u)) w32(sp + 0x40u, 0);
            w32(V + 0xCCu, r32(sp + 0x70u));
            w32(V + 0xD4u, R[S6]);
            w32(V + 0xE0u, R[FP]);
            w32(V + 0xE8u, r32(sp + 0x30u));
            w32(V + 0xECu, R[S7]);
            w32(V + 0xE4u, r32(sp + 0x3Cu));
            w32(V + 0xF0u, r32(sp + 0x34u));
            R[A1] = r32(sp + 0x7Cu);
            R[A0] = R[S4] + 0x2C0u;
            DEAD(NO_V0);
            CALL_OURS(type_released, 80021E60, 2, 80021B10);
            if (r32(SPV + 0x40u) != 0) {
                DEAD(NO_V0);
                CALL_OURS(wait_until_loaded, 80012EAC, 0, 80021B28);
            }
            R[S1] = 0;
            if ((int32_t)r32(R[S4] + 0x190u) > 0) {
                R[S3] = 0x194;
                R[S2] = R[S4];
                do {
                    R[S0] = R[S4] + R[S3];
                    if (r32(R[S2] + 0x1D4u) & 0x10u) {
                        R[A0] = R[S0];
                        R[A1] = 0;
                        reference_release_refs();
                        if (R[V0] != 0) {
                            R[A0] = R[S0];
                            R[A1] = 1;
                            R[A2] = 0;
                            DEAD(NO_V0);
                            CALL(800142B4, 3, 80021B74);
                            R[A0] = R[V0];
                            if (!(r32(r32(R[A0] + 0x10u) + 0x2BCu) & 1u)) type_mark_in_use();
                        }
                    }
                    R[S3] += 4;
                    R[S1]++;
                    R[S2] += 4;
                } while ((int32_t)R[S1] < (int32_t)r32(R[S4] + 0x190u));
            }
        } else {
            w32(V + 0xCCu, r32(sp + 0x70u));
            w32(V + 0xD4u, R[S6]);
            w32(V + 0xE0u, R[FP]);
            w32(V + 0xE8u, r32(sp + 0x30u));
            w32(V + 0xECu, R[S7]);
            w32(V + 0xE4u, r32(sp + 0x3Cu));
            w32(V + 0xF0u, r32(sp + 0x34u));
        }
        if (R[S5] & 0x10u) {
            R[A0] = r32(SPV + 0x38u);
            DEAD(NO_V0);
            CALL(80024330, 1, 80021C14);
        }
        R[S0] = V;
        R[A0] = r32(V + 0xFCu);
        DEAD(NO_V0);
        CALL(8002437C, 1, 80021C28);
        sp = SPV;
        R[A2] = R[S0] + 0x84u;
        R[A0] = r32(R[S0] + 0xD4u);
        R[A1] = r32(R[S0] + 0xE0u);
        R[A3] = R[S0] + 0x124u;
        w32(sp + 0x10u, 0);
        DEAD(NO_V0);
        CALL(80028740, 4, 80021C40);
        sp = SPV;
        R[A1] = 0x1AA;
        R[A3] = 0;
        R[A0] = r32(R[S0] + 0xD4u);
        R[A2] = r32(R[S0] + 0xE0u);
        w32(sp + 0x10u, 0);
        w32(sp + 0x14u, 3);
        w32(sp + 0x18u, 0);
        property_value();
        w32(R[S0] + 0xC8u, R[V0]);
        R[S1] = 0xFFFFu;
        if (R[S5] & 3u) {
            R[S2] = 1;
            ask176(0);
            if (R[V0] != 0) R[S1] = (uint32_t)(int32_t)(int16_t)mem_r16(R[V0]);
            w32(R[S0] + 0x100u, R[S1]);
            R[S1] = 0xFFFFu;
            ask176(r32(R[S0] + 0xE4u));
            if (R[V0] != 0) R[S1] = (uint32_t)(int32_t)(int16_t)mem_r16(R[V0]);
            w32(R[S0] + 0x104u, R[S1]);
        }
        R[A0] = r32(0x80065D5Cu);
        R[A1] = 0xFFFFFFFFu;
        DEAD(NO_V0);
        CALL_OURS(pending_records_settle, 8001AE64, 2, 80021D04);
    copy_vectors:
        {
            uint32_t d = 0x80065CF0u, s = d + 0x24u;
            do {
                w32(d, r32(s));
                w32(d + 4u, r32(s + 4u));
                w32(d + 8u, r32(s + 8u));
                w32(d + 12u, r32(s + 12u));
                s += 16;
                d += 16;
            } while (s != 0x80065CF0u + 0x44u);
            w32(d, r32(s));
        }
        DEAD(NO_V0);
        CALL(80025C0C, 0, 80021D4C);
        if (r32(V + 0xC4u) != R[V0]) {
            w32(V + 0xC4u, R[V0]);
            R[A0] = R[V0];
            DEAD(NO_V0);
            CALL(8004F724, 1, 80021D70);
        }
    begin_game_a:
    begin_game:
        R[S1] = SETUP;
        w32(SETUP + 0xA40u, 0);
        if (r32(HERO) != 0) goto finish;
        if (r32(r32(SETUP + 0x14u) + 0x10u) == 0x6396347Fu) goto finish;
        R[S0] = 0x80068ED0u;
        R[A0] = R[S0];
        R[A1] = 0;
        R[A2] = 0;
        R[A3] = 0;
        w32(SPV + 0x10u, 0);
        w32(SPV + 0x14u, 1);
        DEAD(NO_V0);
        CALL(8001A42C, 4, 80021DC4);
        {
            uint32_t at = r32(SETUP + 0x14u) + r32(GAME + 0x26Cu) * 24u, h = r32(HERO);
            w32(h + 0x60u, r32(at + 0x2E8u));
            w32(h + 0x64u, r32(at + 0x2ECu));
            w32(h + 0x68u, r32(at + 0x2F0u));
            R[A1] = V + 0x148u;
            R[A2] = 1;
            R[S0] = GAME;
            w32(h + 0x18u, r32(V + 0xCCu));
            R[A0] = h;
            R[A3] = 0;
            w32(GAME + 0x174u, 0xFFFFFFFFu);
        }
        DEAD(NO_V0);
        CALL(8002FF3C, 4, 80021E30);
    finish:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x70, 0x48, 9);
    }
    default:
        return leave_it(pc);
    }
}
