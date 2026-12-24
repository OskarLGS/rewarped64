/* The camera's messages: a small queue of orders that other parts of the game post (a code and up to three words) and a
 * function that runs them one by one at the end of the picture (USA 80027D6C, 80027EC0, 800280A4). Names are guesses. */
#include "parts.h"
#include "n_object.h"

int read_property(void);
int property_length(void);
int camera_pending_set(void);
uint32_t camera_neighbours_set(uint32_t pc);
uint32_t setting_applied(uint32_t pc);
uint32_t level_state_updated(uint32_t pc); /* 80028A78, below */
uint32_t camera_range_checked(uint32_t pc);
uint32_t camera_walk_step(uint32_t pc), camera_walk_to(uint32_t pc), camera_walk_settle(uint32_t pc), camera_move_again(uint32_t pc),
    camera_next_square(uint32_t pc), camera_step(uint32_t pc), camera_move_toward(uint32_t pc), camera_move_only(uint32_t pc),
    camera_follow_object(uint32_t pc), camera_square_update(uint32_t pc), camera_settle(uint32_t pc), camera_goes_near(uint32_t pc),
    camera_enter(uint32_t pc), camera_tilts(uint32_t pc), queue_run(uint32_t pc), walk_lists_for_object(uint32_t pc);
int sine(void), cosine(void);
uint32_t settings_for_mask(uint32_t pc);
uint32_t message_queue_add(uint32_t pc);

enum { QUEUE_COUNT = 0x8005C688, QUEUE = 0x8005C6EC, STATE = 0x8005C634, VIEW = 0x80065C90 };

/* Puts an order in the queue of eight: a0 the code, a1 where its words are (three of them for 0x500 and 0x600, one for all
 * the others). The order 0xB00 is not queued: it is done now (the game's 80028A78, then 80018A54) when the table of the
 * level is small. A full queue drops the order. Answers the count after, or what it left. */
uint32_t message_queue_add(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t code, words, n, idx, slot, i;
        frame_in(0x18, 0x10, 0);
        code = R[A0];
        if (!((int32_t)r32(QUEUE_COUNT) < 8)) {
            R[V0] = 0;
            goto done;
        }
        if (code == 0xB00u) {
            R[V0] = r32(0x80068F3Cu) < 0x101u;
            if (!R[V0]) goto done;
            DEAD(NO_V0);
            CALL_OURS(level_state_updated, 80028A78, 0, 80027DEC);
            CALL(80018A54, 0, 80027DF4);
            goto done;
        }
        words = R[A1];
        n = code == 0x500u || code == 0x600u ? 3u : 1u;
        idx = r32(QUEUE_COUNT);
        slot = QUEUE + idx * 16u;
        w32(slot, code);
        for (i = 0; i < n; i++) w32(slot + 4u + i * 4u, r32(words + i * 4u));
        R[V0] = idx + 1u;
        w32(QUEUE_COUNT, R[V0]);
    done:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    }
    default:
        return leave_it(pc);
    }
}

/* Runs one order of the queue (a0 where it is): 0 settings for the bits in the first word (the function below); 0x100 the
 * camera's new square number, if it is not the one it is in; 0x200 and 0x300 switch bits on and off in a word of the camera's
 * state (+0x58); 0x400 a flag; 0x500 and 0x600 set the two words or the on/off pair of one of the numbered records of twelve
 * bytes; 0xA00 a number; 0x900 nothing. Any other code is printed by the game's own message call. */
uint32_t message_run(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t m, w, bits, slot;
        frame_in(0x18, 0x10, 0);
        m = R[A0];
        R[A1] = m;
        w = r32(m);
        bits = (uint32_t)((int32_t)r32(m + 4u) >> 8);
        if (w == 0) {
            R[A0] = bits;
            DEAD(NO_V0);
            CALL_OURS(settings_for_mask, 800280A4, 1, 80027F68);
        } else if (w == 0x100u) {
            R[A0] = bits;
            if (r32(0x80065D8Cu) != bits) {
                DEAD(NO_V0);
                CALL_OURS(camera_neighbours_set, 8002437C, 1, 80027F90);
                camera_pending_set();
            }
        } else if (w == 0x200u) {
            w32(STATE + 0x58u, r32(STATE + 0x58u) | bits);
        } else if (w == 0x300u) {
            w32(STATE + 0x58u, r32(STATE + 0x58u) & ~bits);
        } else if (w == 0x400u) {
            mem_w8(0x8005C63Fu, 1);
        } else if (w == 0x500u) {
            slot = 0x8005C690u + r32(m + 4u) * 12u;
            w32(slot, r32(m + 8u));
            w32(slot + 4u, r32(m + 0xCu));
        } else if (w == 0x600u) {
            slot = 0x8005C69Cu + r32(m + 4u) * 12u;
            if (r32(m + 8u) != 0) {
                w32(slot + 8u, 1);
                w32(slot - 4u, r32(m + 0xCu));
            } else
                w32(slot + 8u, (uint32_t)-1);
            w32(slot + 4u, 0);
        } else if (w == 0x900u) {
        } else if (w == 0xA00u) {
            w32(0x8005C640u, r32(m + 4u));
        } else {
            R[A1] = w;
            R[A0] = 0x800103F8u;
            DEAD(NO_V0);
            CALL(80048110, 2, 80028094);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    }
    default:
        return leave_it(pc);
    }
}

/* The settings that a bit of a0 (not already taken: the camera's state word at +0x58 holds the bits that are) asks for: in the
 * list of property 0x1A8 of the camera's entry, taken at the last row, and in the list of another entry (80065D64), every
 * item (they are chained by the signed byte at +3, which ends with 0) whose word at +4 is the bits is handed to
 * `setting_applied` (a1 = 2 for the first list, 1 for the second). */
uint32_t settings_for_mask(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp;
        frame_in(0x38, 0x28, 2);
        R[S1] = R[A0] & ~r32(STATE + 0x58u);
        if (R[S1] == 0) goto done;
        sp = R[SP];
        R[A0] = r32(VIEW + 0xD4u);
        R[A1] = 0x27F;
        R[A2] = 0;
        R[A3] = 2;
        property_length();
        R[A0] = r32(VIEW + 0xD4u);
        R[A1] = 0x1A8;
        R[A2] = (R[V0] - 1u) << 8;
        R[A3] = 0;
        w32(sp + 0x10u, 0);
        w32(sp + 0x14u, 1);
        w32(sp + 0x18u, 0);
        w32(sp + 0x1Cu, 0);
        w32(sp + 0x20u, 0);
        read_property();
        R[S0] = R[V0];
        if (R[S0] != 0 && (int8_t)mem_r8(R[S0] + 3u) != 0) {
            do {
                if (r32(R[S0] + 4u) == R[S1]) {
                    R[A0] = R[S0];
                    R[A1] = 2;
                    DEAD(NO_V0);
                    CALL_OURS(setting_applied, 800281F8, 2, 80028148);
                }
                R[S0] += (uint32_t)(int32_t)(int8_t)mem_r8(R[S0] + 3u);
            } while ((int8_t)mem_r8(R[S0] + 3u) != 0);
        }
        sp = R[SP];
        R[A0] = r32(0x80065D64u);
        R[A1] = 0x1A8;
        R[A2] = 0;
        R[A3] = 0;
        w32(sp + 0x10u, 0);
        w32(sp + 0x14u, 1);
        w32(sp + 0x18u, 0);
        w32(sp + 0x1Cu, 0);
        w32(sp + 0x20u, 0);
        read_property();
        R[S0] = R[V0];
        if (R[S0] != 0 && (int8_t)mem_r8(R[S0] + 3u) != 0) {
            do {
                if (r32(R[S0] + 4u) == R[S1]) {
                    R[A0] = R[S0];
                    R[A1] = 1;
                    DEAD(NO_V0);
                    CALL_OURS(setting_applied, 800281F8, 2, 800281C8);
                }
                R[S0] += (uint32_t)(int32_t)(int8_t)mem_r8(R[S0] + 3u);
            } while ((int8_t)mem_r8(R[S0] + 3u) != 0);
        }
    done:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x38, 0x28, 2);
    }
    default:
        return leave_it(pc);
    }
}

/* Whether the object a0 points at (its place: x, y, z) is out of the ranges that the camera's square allows (rows 0x1E3, 0x1E2
 * and 0x1E4 of its entry: two shorts of limits and a third that is the reply, in 256ths). The first is over the height above the
 * camera; the other two over the place turned by the camera's own angle (8005CF0's 0x34 away), across and along. Out of range
 * posts the order 0 (settings) with the reply (USA 80027AB8; names are guesses). */
static uint32_t row_of(uint32_t key, uint32_t sp)
{
    R[A0] = r32(VIEW + 0xD8u);
    R[A1] = key;
    R[A2] = r32(VIEW + 0xE0u);
    R[A3] = 0;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, 0);
    w32(sp + 0x18u, 0);
    w32(sp + 0x1Cu, 0);
    w32(sp + 0x20u, 0);
    read_property();
    return R[V0];
}

uint32_t camera_range_checked(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, row;
        frame_in(0x58, 0x30, 9);
        sp = R[SP];
        R[S4] = R[A0];
        R[S0] = VIEW;
        row = row_of(0x1E3, sp);
        if (row != 0) {
            R[S5] = (uint32_t)i16(row);
            R[S6] = (uint32_t)i16(row + 2u);
            if (!((int32_t)R[S6] < (int32_t)R[S5])) {
                uint32_t v1 = r32(R[S4] + 4u) - r32(R[S0] + 0x64u);
                if ((int32_t)v1 < (int32_t)(R[S5] << 8) || (int32_t)(R[S6] << 8) < (int32_t)v1) {
                    w32(sp + 0x28u, (uint32_t)i16(row + 4u) << 8);
                    R[A0] = 0;
                    R[A1] = sp + 0x28u;
                    DEAD(NO_V0);
                    CALL_OURS(message_queue_add, 80027D6C, 2, 80027B80);
                }
            }
        }
        sp = R[SP];
        R[S3] = row_of(0x1E2, sp);
        if (R[S3] != 0) {
            R[S5] = (uint32_t)i16(R[S3]);
            R[S6] = (uint32_t)i16(R[S3] + 2u);
            if ((int32_t)R[S6] < (int32_t)R[S5]) R[S3] = 0;
        }
        R[S1] = row_of(0x1E4, sp);
        if (R[S1] != 0) {
            R[S7] = (uint32_t)i16(R[S1]);
            R[FP] = (uint32_t)i16(R[S1] + 2u);
            if ((int32_t)R[FP] < (int32_t)R[S7]) R[S1] = 0;
        }
        if (R[S3] == 0 && R[S1] == 0) goto done;
        {
            uint32_t o = R[S4], b = 0x80065CF0u, angle, c, sn, x, z;
            angle = 0u - r32(b + 0x34u);
            R[S0] = angle;
            R[S2] = r32(o) - r32(b);
            R[S4] = r32(o + 8u) - r32(b + 8u);
            R[A0] = angle;
            cosine();
            R[S0] = c = R[V0];
            R[A0] = angle;
            sine();
            sn = R[V0];
            x = (uint32_t)((int32_t)R[S2] >> 8);
            z = (uint32_t)((int32_t)R[S4] >> 8);
            R[S2] = (uint32_t)((int32_t)(z * sn) >> 4) + (uint32_t)((int32_t)(x * c) >> 4);
            R[S4] = (uint32_t)((int32_t)(x * sn) >> 4) - (uint32_t)((int32_t)(z * c) >> 4);
        }
        if (R[S3] != 0) {
            if ((int32_t)R[S2] < (int32_t)(R[S5] << 8) || (int32_t)(R[S6] << 8) < (int32_t)R[S2]) {
                sp = R[SP];
                w32(sp + 0x28u, (uint32_t)i16(R[S3] + 4u) << 8);
                R[A0] = 0;
                R[A1] = sp + 0x28u;
                DEAD(NO_V0);
                CALL_OURS(message_queue_add, 80027D6C, 2, 80027D04);
            }
        }
        if (R[S1] != 0) {
            if ((int32_t)R[S4] < (int32_t)(R[S7] << 8) || (int32_t)(R[FP] << 8) < (int32_t)R[S4]) {
                sp = R[SP];
                w32(sp + 0x28u, (uint32_t)i16(R[S1] + 4u) << 8);
                R[A0] = 0;
                R[A1] = sp + 0x28u;
                DEAD(NO_V0);
                CALL_OURS(message_queue_add, 80027D6C, 2, 80027D3C);
            }
        }
    done:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x58, 0x30, 9);
    }
    default:
        return leave_it(pc);
    }
}

/* The camera's turn each picture (USA 80028A78; names are guesses). With the hero in the level and the game's
 * flags allowing it, and nothing else holding, an order is posted (0 with 0x8000) and the lists for the hero's object
 * walked; the object the camera follows (the hero's place, or the second object's when a bit of the flags says so) is
 * checked against the square's ranges, the tilts and the queue of orders run, and by the camera's mode word (8005C634:
 * 0x10, 0x20, 0x40, 0x100) the walks of the camera are done; then, by the word at 80065D80 (which kind of camera), one of its
 * movements, or the camera's own square entered again. Answers 1 when the hero is there and the flag is on, else 0. */
uint32_t level_state_updated(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, hero, g, mode, sel;
        frame_in(0x30, 0x20, 2);
        sp = R[SP];
        if (r32(r32(0x80061044u) + 8u) < 8u && r32(0x800690A0u) == 0 && (r32(0x80065BF4u) & 0x10u) && (r32(0x80067A28u) & 0x400u)) {
            w32(sp + 0x18u, 0x8000u);
            R[A0] = 0;
            R[A1] = sp + 0x18u;
            DEAD(NO_V0);
            CALL_OURS(message_queue_add, 80027D6C, 2, 80028AEC);
            sp = R[SP];
            R[A0] = 0;
            R[A1] = 0x4300;
            R[A2] = 0;
            R[A3] = 0;
            w32(sp + 0x10u, 0);
            DEAD(NO_V0);
            CALL_OURS(walk_lists_for_object, 8001E34C, 4, 80028B04);
        }
        hero = r32(0x80060A90u);
        R[A0] = hero;
        if (hero == 0) {
            R[V0] = 0;
            goto done;
        }
        g = r32(0x80068E98u + 0x84u);
        R[A1] = 0x80068E98u;
        if (!(g & 2u)) {
            R[V0] = 0;
            goto done;
        }
        mem_w8(0x8005C63Fu, 0);
        R[S1] = 0;
        R[S0] = g & 0x20000u ? 0x80068E98u + 0x260u : hero + 0x60u;
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL_OURS(camera_range_checked, 80027AB8, 1, 80028B64);
        DEAD(NO_V0);
        CALL_OURS(camera_tilts, 800256D4, 0, 80028B6C);
        DEAD(NO_V0);
        CALL_OURS(queue_run, 80027E68, 0, 80028B74);
        w32(0x80068F3Cu, (r32(0x80067A28u) & 0x400u) == 0 ? 0x100u : 0u);
        mode = r32(0x8005C634u);
        if (mode != 0x10u) {
            R[A0] = R[S0];
            if (mode == 0x40u) {
                DEAD(NO_V0);
                CALL_OURS(camera_walk_to, 80024E80, 1, 80028BF0);
                R[S1] = 1;
            } else if (mode == 0x100u) {
                DEAD(NO_V0);
                CALL_OURS(camera_walk_settle, 80024F54, 1, 80028C00);
                R[S1] = 1;
            } else if (mode == 0x20u) {
                DEAD(NO_V0);
                CALL_OURS(camera_walk_step, 80024AD4, 1, 80028BE0);
            }
            if (r32(0x8005C634u) != 0x10u) {
                R[V0] = 1;
                goto done;
            }
        }
        sel = r32(0x80065D80u);
        R[A0] = R[S0];
        R[A1] = R[S1];
        if (sel == 0x80u) {
            DEAD(NO_V0);
            CALL_OURS(camera_move_only, 800246A0, 2, 80028D08);
        } else if (sel == 2u) {
            DEAD(NO_V0);
            CALL_OURS(camera_next_square, 80024918, 1, 80028CCC);
        } else if (sel == 8u) {
            DEAD(NO_V0);
            CALL_OURS(camera_step, 800233DC, 2, 80028CE0);
        } else if (sel == 4u) {
            DEAD(NO_V0);
            CALL_OURS(camera_move_toward, 8002444C, 2, 80028CF4);
        } else if (sel == 0x200u) {
            DEAD(NO_V0);
            CALL_OURS(camera_follow_object, 80023EBC, 2, 80028D1C);
        } else if (sel == 0x1000u) {
            DEAD(NO_V0);
            CALL_OURS(camera_square_update, 80022EB4, 2, 80028D30);
        } else if (sel == 0x800u) {
            DEAD(NO_V0);
            CALL_OURS(camera_settle, 80024124, 2, 80028D44);
        } else if (sel == 0x400u) {
            DEAD(NO_V0);
            CALL_OURS(camera_goes_near, 80023A94, 2, 80028D58);
        } else if (sel == 1u) {
            DEAD(NO_V0);
            CALL_OURS(camera_move_again, 800247DC, 2, 80028CBC);
        } else {
            R[A0] = r32(VIEW + 0xCCu);
            R[A1] = r32(VIEW + 0xD4u);
            R[A2] = r32(VIEW + 0xE0u);
            R[A3] = 0;
            DEAD(NO_V0);
            CALL_OURS(camera_enter, 800215E8, 4, 80028D74);
        }
        R[V0] = 1;
    done:
        SPARE(COMPILED);
        return frame_out(0x30, 0x20, 2);
    }
    default:
        return leave_it(pc);
    }
}

/* The boxes the walls of the camera's square put in a list (USA 8002A7A8; names are guesses). a0 is a place (x, y, z), a1 an
 * object (its record at +8 has a height at +0x40), a2 where the answer goes: from 0x1000 a flag and the count, from 0x1008 a
 * box (six words) around the place, offset by fixed amounts and by half the height. Then, for each of the camera's entry's
 * pieces (those with bit 4 set in their word at +0x1D4) whose box meets that box, the tree of boxes is searched and what it
 * finds added to the list at the start of a2 (eight bytes each); a last item of 0xFFFF ends the list. */
int box_meets_small_box(void), tree_searched(void);

uint32_t wall_boxes_listed(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t half, at, out;
        frame_in(0x48, 0x28, 7);
        R[S4] = out = R[A2];
        at = R[A0];
        w32(out + 0x1004u, 0);
        w32(out + 0x1000u, 1);
        w32(out + 0x1008u, r32(at) + 0xFFFED400u);
        half = (uint32_t)((int32_t)r32(r32(R[A1] + 8u) + 0x40u) / 2);
        w32(out + 0x100Cu, r32(at + 4u) + half + 0xFFFDA800u);
        w32(out + 0x1010u, r32(at + 8u) + 0xFFFED400u);
        w32(out + 0x1014u, r32(at) + 0x12C00u);
        w32(out + 0x1018u, r32(at + 4u) + half + 0x25800u);
        w32(out + 0x101Cu, r32(at + 8u) + 0x12C00u);
        R[S5] = r32(r32(0x80065D5Cu) + 0x10u);
        R[S1] = 0;
        if ((int32_t)r32(R[S5] + 0x190u) > 0) {
            R[S6] = R[S4] + 0x1008u;
            R[S3] = 0x194;
            R[S2] = R[S5];
            for (;;) {
                if (r32(R[S2] + 0x1D4u) & 4u) {
                    R[A0] = R[S5] + R[S3];
                    R[A1] = 1;
                    R[A2] = 0;
                    DEAD(NO_V0);
                    CALL(800142B4, 3, 8002A8C8);
                    R[S0] = r32(R[V0] + 0x14u);
                    R[A0] = R[S6];
                    R[A1] = R[S0];
                    box_meets_small_box();
                    if (R[V0]) {
                        R[A0] = R[S0];
                        R[A1] = R[S6];
                        R[A3] = r32(R[S4] + 0x1004u);
                        R[A2] = R[S4] + (R[A3] << 3);
                        R[RA] = 0x8002A8F4u; /* the search keeps it in the scratchpad */
                        tree_searched();
                        w32(R[S4] + 0x1004u, R[V0]);
                    }
                }
                R[S3] += 4u;
                R[S1] += 1u;
                R[V0] = (int32_t)R[S1] < (int32_t)r32(R[S5] + 0x190u);
                R[S2] += 4u;
                if (!R[V0]) break;
            }
        }
        out = R[S4];
        mem_w16(out + (r32(out + 0x1004u) << 3), 0xFFFFu);
        R[V0] = r32(out + 0x1004u);
        SPARE(COMPILED);
        return frame_out(0x48, 0x28, 7);
    }
    default:
        return leave_it(pc);
    }
}

/* Which of an entry's pieces touches a place (USA 80028D8C; names are guesses). a0 a square's record (its entry at +0x10:
 * its count of pieces at +0x190, their words at +0x1D4, their names from +0x194), a1 a place. The pieces with bit 4 set are
 * tried from the last to the first, in that entry and then in the entry that the game keeps at 80065D5C (unless it is the
 * same); the first one that `box_touched` says the place is in is the answer (its entry); -0x17 when none. */
int box_touched(void);

uint32_t piece_touching(uint32_t pc)
{
    switch (pc) {
    case 0: {
        frame_in(0x30, 0x10, 7);
        R[S6] = R[A0];
        R[S5] = R[A1];
        R[S4] = r32(R[S6] + 0x10u);
        R[S1] = r32(R[S4] + 0x190u) - 1u;
        if ((int32_t)R[S1] >= 0) {
            R[S3] = (R[S1] << 2) + 0x194u;
            R[S2] = (R[S1] << 2) + R[S4];
            do {
                if (r32(R[S2] + 0x1D4u) & 4u) {
                    R[A0] = R[S4] + R[S3];
                    R[A1] = 1;
                    R[A2] = 0;
                    DEAD(NO_V0);
                    CALL(800142B4, 3, 80028DFC);
                    R[S0] = R[V0];
                    R[A0] = R[S0];
                    R[A1] = R[S5];
                    box_touched();
                    if (R[V0] != 0) {
                        R[V0] = R[S0];
                        goto done;
                    }
                }
                R[S3] -= 4u;
                R[S1] -= 1u;
                R[S2] -= 4u;
            } while ((int32_t)R[S1] >= 0);
        }
        R[A0] = r32(0x80065D5Cu);
        R[V0] = (uint32_t)-0x17;
        if (R[S6] == R[A0]) goto done;
        R[S4] = r32(R[A0] + 0x10u);
        R[S1] = r32(R[S4] + 0x190u) - 1u;
        if ((int32_t)R[S1] >= 0) {
            R[S3] = (R[S1] << 2) + 0x194u;
            R[S2] = (R[S1] << 2) + R[S4];
            do {
                if (r32(R[S2] + 0x1D4u) & 4u) {
                    R[A0] = R[S4] + R[S3];
                    R[A1] = 1;
                    R[A2] = 0;
                    DEAD(NO_V0);
                    CALL(800142B4, 3, 80028E7C);
                    R[S0] = R[V0];
                    R[A0] = R[S0];
                    R[A1] = R[S5];
                    box_touched();
                    if (R[V0] != 0) {
                        R[V0] = R[S0];
                        goto done;
                    }
                }
                R[S3] -= 4u;
                R[S1] -= 1u;
                R[S2] -= 4u;
            } while ((int32_t)R[S1] >= 0);
        }
        R[V0] = (uint32_t)-0x17;
    done:
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 7);
    }
    default:
        return leave_it(pc);
    }
}
