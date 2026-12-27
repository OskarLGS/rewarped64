/* The camera nudged towards a point (USA 8002444C, 80024590). Names are guesses.
 * camera_move_toward: works out which way, along its rows, the camera has to go to reach a point (8002616C), moves its square
 * on a step that way (80026464, 80025CE8), enters it, and then lets the limits pull the point in (80024590) and
 * works out the rest (80025188).
 * camera_limit_pull: for the camera's row, reads two properties (a distance range and three half-extents) and
 * moves the camera's depth towards the point by the share of the distance outside the range, scaled by a factor kept
 * at 80069120 (0x100 = none). */
#include "parts.h"
#include "n_object.h"

int read_property(void), property_value(void);
uint32_t camera_enter(uint32_t pc);
uint32_t camera_move_toward(uint32_t pc), camera_limit_pull(uint32_t pc), camera_move_only(uint32_t pc), camera_move_again(uint32_t pc), camera_next_square(uint32_t pc), camera_walk_step(uint32_t pc), camera_walk_to(uint32_t pc), camera_walk_settle(uint32_t pc), camera_rows_applied(uint32_t pc);
uint32_t wait_until_loaded(uint32_t pc);
int property_length(void), camera_pending_set(void);

enum { V = 0x80065C90 };

#define NUDGE_CORE(R1, R2, R3, R4, R5, R6) \
        frame_in(0x68, 0x58, 3); \
        sp = R[SP]; \
        R[S1] = R[A0]; \
        R[S2] = R[A1]; \
        R[S0] = V; \
        w32(sp + 0x18u, r32(V + 0xCCu)); \
        w32(sp + 0x1Cu, r32(V + 0xD4u)); \
        w32(sp + 0x20u, r32(V + 0xE0u)); \
        R[A0] = sp + 0x18u; \
        R[A1] = R[S1]; \
        R[A2] = sp + 0x48u; \
        R[A3] = sp + 0x4Cu; \
        w32(sp + 0x10u, sp + 0x50u); \
        DEAD(NO_V0); \
        CALL(8002616C, 4, R1); \
        sp = R[SP]; \
        if ((int32_t)R[V0] > 0) { \
            R[A0] = sp + 0x18u; \
            R[A1] = R[S1]; \
            R[A3] = 0; \
            R[A2] = r32(sp + 0x4Cu); \
            w32(sp + 0x14u, 1); \
            w32(sp + 0x10u, r32(sp + 0x50u)); \
            DEAD(NO_V0); \
            CALL(80026464, 4, R2); \
            sp = R[SP]; \
            R[A3] = 0xFFFFFFFFu; \
            R[A2] = sp + 0x38u; \
            if (R[S2] != 0) R[A3] = 0x100; \
            R[A0] = sp + 0x18u; \
            R[A1] = R[V0]; \
            DEAD(NO_V0); \
            CALL(80025CE8, 4, R3); \
            sp = R[SP]; \
            R[A0] = r32(sp + 0x38u); \
            R[A1] = r32(sp + 0x3Cu); \
            R[A2] = r32(sp + 0x40u); \
        } else if ((int32_t)R[V0] < 0) { \
            R[A1] = R[S1]; \
            R[A0] = sp + 0x18u; \
            R[A3] = 1; \
            R[A2] = r32(sp + 0x48u); \
            w32(sp + 0x14u, 1); \
            w32(sp + 0x10u, r32(sp + 0x50u)); \
            DEAD(NO_V0); \
            CALL(80026464, 4, R4); \
            sp = R[SP]; \
            R[A3] = 0xFFFFFFFFu; \
            R[A2] = sp + 0x38u; \
            if (R[S2] != 0) R[A3] = 0x100; \
            R[A0] = sp + 0x18u; \
            R[A1] = R[V0]; \
            DEAD(NO_V0); \
            CALL(80025CE8, 4, R5); \
            sp = R[SP]; \
            R[A0] = r32(sp + 0x38u); \
            R[A1] = r32(sp + 0x3Cu); \
            R[A2] = r32(sp + 0x40u); \
        } else { \
            R[A1] = R[S1]; \
            R[A0] = r32(R[S0] + 0xCCu); \
            R[A1] = r32(R[S0] + 0xD4u); \
            R[A2] = r32(R[S0] + 0xE0u); \
        } \
        R[A3] = 0; \
        DEAD(NO_V0); \
        CALL_OURS(camera_enter, 800215E8, 4, R6);

uint32_t camera_move_toward(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp;
        NUDGE_CORE(800244A4, 800244CC, 800244E8, 80024524, 80024540, 80024568)
        R[A0] = R[S1];
        DEAD(NO_V0);
        CALL_OURS(camera_limit_pull, 80024590, 1, 80024570);
        R[A0] = R[S1];
        DEAD(NO_V0);
        CALL(80025188, 1, 80024578);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x68, 0x58, 3);
    }
    default:
        return leave_it(pc);
    }
}

uint32_t camera_move_only(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp;
        NUDGE_CORE(800246F8, 80024720, 8002473C, 80024778, 80024794, 800247BC)
        R[A0] = R[S1];
        DEAD(NO_V0);
        CALL(80025188, 1, 800247C4);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x68, 0x58, 3);
    }
    default:
        return leave_it(pc);
    }
}

uint32_t camera_move_again(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp;
        NUDGE_CORE(80024834, 8002485C, 80024878, 800248B4, 800248D0, 800248F8)
        R[A0] = R[S1];
        DEAD(NO_V0);
        CALL(80025188, 1, 80024900);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x68, 0x58, 3);
    }
    default:
        return leave_it(pc);
    }
}

uint32_t camera_limit_pull(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, p, at;
        int32_t lo, hi, shape, dist, a0;
        frame_in(0x40, 0x30, 2);
        sp = R[SP];
        R[S1] = R[A0];
        R[S0] = V;
        R[A0] = r32(V + 0xD8u);
        R[A1] = 0x252;
        R[A2] = r32(V + 0xE0u);
        R[A3] = 0;
        w32(sp + 0x10u, 0);
        w32(sp + 0x14u, 0);
        w32(sp + 0x18u, 0);
        w32(sp + 0x1Cu, 0);
        w32(sp + 0x20u, 0);
        read_property();
        if (R[V0] == 0) goto finish;
        R[A0] = r32(V + 0xD8u);
        R[A1] = 0x254;
        R[A2] = r32(V + 0xE0u);
        R[A3] = 0;
        w32(sp + 0x14u, 3);
        w32(sp + 0x10u, 0);
        w32(sp + 0x18u, sp + 0x28u);
        w32(sp + 0x1Cu, 0);
        w32(sp + 0x20u, 0);
        read_property();
        p = R[V0];
        if (p == 0) goto finish;
        shape = (int16_t)mem_r16(p + 4u);
        lo = (int16_t)mem_r16(p);
        hi = (int16_t)mem_r16(p + 2u);
        R[A3] = (uint32_t)lo << 8;
        R[A0] = r32(0x80069120u);
        if (R[A0] != 0x100) shape = (int32_t)((uint32_t)shape * R[A0]) >> 8;
        hi = (int32_t)((uint32_t)hi << 8);
        at = V + 0x60u;
        R[A2] = r32(at + 8u);
        dist = (int32_t)(R[A2] - r32(R[S1] + 8u));
        if (hi < dist) dist = hi;
        a0 = dist - (int32_t)R[A3];
        if (a0 < 0) a0 = 0;
        w32(at + 8u, R[A2] - (uint32_t)((int32_t)((uint32_t)a0 * (uint32_t)shape) >> 8));
    finish:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x40, 0x30, 2);
    }
    default:
        return leave_it(pc);
    }
}

/* The camera told to go to the next or previous square of the row the object's property points at (USA 80024918): the
 * direction is kept at +0xF8 (1 backwards, 2 forwards, chosen from where in the row it is when none is set), turned over when
 * the row's property is negative; the square is looked up (800260B4, 80028484), and the way on from it taken (800260B4 or
 * 80025070) before entering it. */
uint32_t camera_next_square(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, a1;
        frame_in(0x68, 0x48, 6);
        sp = R[SP];
        R[S5] = R[A0];
        if (r32(V + 0xF8u) == 0) w32(V + 0xF8u, (int32_t)r32(V + 0xECu) < (int32_t)(r32(V + 0xE8u) << 1) ? 1u : 2u);
        R[S0] = V;
        R[A0] = r32(V + 0xDCu);
        R[A1] = 0x160;
        R[A2] = r32(V + 0xE0u);
        R[A3] = 0;
        w32(sp + 0x14u, 3);
        w32(sp + 0x10u, 0);
        w32(sp + 0x18u, 0x100);
        property_value();
        a1 = PAL(R[V0], (uint32_t)((int32_t)(R[V0] * 307u) >> 8)); /* 30 pictures' worth in 25 */
        if ((int32_t)a1 < 0) {
            w32(V + 0xF8u, r32(V + 0xF8u) == 1 ? 2u : 1u);
            a1 = 0u - a1;
        }
        R[A1] = a1;
        R[S1] = V;
        R[S4] = sp + 0x40u;
        w32(sp + 0x20u, r32(V + 0xCCu));
        w32(sp + 0x24u, r32(V + 0xD4u));
        w32(sp + 0x28u, r32(V + 0xE0u));
        w32(sp + 0x2Cu, r32(V + 0xF8u));
        R[A0] = sp + 0x20u;
        R[A2] = R[S4];
        DEAD(NO_V0);
        CALL(800260B4, 3, 80024A00);
        sp = R[SP];
        R[S3] = R[V0];
        R[S2] = sp + 0x30u;
        if (R[S3] == 0) goto short_way;
        R[A0] = sp + 0x20u;
        R[A1] = R[S2];
        DEAD(NO_V0);
        CALL(80028484, 2, 80024A18);
        if (R[V0] == 0) goto short_way;
        sp = R[SP];
        w32(sp + 0x40u, r32(sp + 0x38u));
        R[S0] = 2;
        w32(V + 0xF8u, r32(sp + 0x3Cu));
        R[A0] = r32(sp + 0x34u);
        R[A1] = 0x29;
        R[A2] = 0;
        R[A3] = 0;
        w32(sp + 0x10u, 0);
        w32(sp + 0x14u, 2);
        w32(sp + 0x18u, 0);
        property_value();
        sp = R[SP];
        if (R[V0] != 2) {
            R[A0] = r32(sp + 0x34u);
            R[A1] = r32(sp + 0x38u);
            DEAD(NO_V0);
            CALL(80025070, 2, 80024A7C);
        } else {
            R[A1] = R[S3];
            R[A0] = R[S2];
            R[A2] = R[S4];
            DEAD(NO_V0);
            CALL(800260B4, 3, 80024A64);
        }
        sp = R[SP];
        R[A0] = r32(sp + 0x30u);
        R[A1] = r32(sp + 0x34u);
        goto enter;
    short_way:
        R[A0] = r32(R[S1] + 0xCCu);
        R[A1] = r32(R[S1] + 0xD4u);
    enter:
        R[A2] = r32(R[SP] + 0x40u);
        R[A3] = 0;
        DEAD(NO_V0);
        CALL_OURS(camera_enter, 800215E8, 4, 80024AA0);
        R[A0] = R[S5];
        DEAD(NO_V0);
        CALL_OURS(camera_limit_pull, 80024590, 1, 80024AA8);
        R[A0] = R[S5];
        DEAD(NO_V0);
        CALL(80025188, 1, 80024AB0);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x68, 0x48, 6);
    }
    default:
        return leave_it(pc);
    }
}

static int32_t divided(int32_t a, int32_t b) { return b ? (int32_t)((int64_t)a / b) : 0; } /* the original stops the program on 0: never seen */

enum { STATE = 0x8005C634 };

/* The camera walking from its square to the one the object's rows lead to, over several pictures (USA 80024AD4): looks up the
 * entry and the square a step on, works out the way (8002616C) and whether to move the square (80026464, 80025CE8), enters it
 * (800215E8) and, while a count at STATE+0x74 of pictures is left, slides the camera's place from where it was to the target in
 * steps of 1/count (the quotient with the number of pictures, in tenths of bits: 1024), counting down; at the end the state
 * is set to 0x10 and the follow-up (80025070) asked. Without a count it enters at once and does the same ending when the camera is in
 * the square wanted. */
uint32_t camera_walk_step(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, v;
        frame_in(0xA0, 0x90, 3);
        sp = R[SP];
        R[S2] = R[A0];
        R[S1] = STATE;
        R[S0] = V;
        w32(sp + 0x18u, r32(V + 0xCCu));
        w32(sp + 0x1Cu, r32(V + 0xD4u));
        w32(sp + 0x20u, r32(V + 0xE0u));
        w32(sp + 0x24u, r32(STATE + 0x144u));
        R[A0] = STATE + 0x138u;
        R[A1] = 1;
        R[A2] = 0;
        DEAD(NO_V0);
        CALL(800142B4, 3, 80024B2C);
        sp = R[SP];
        w32(sp + 0x28u, R[V0]);
        {
            uint32_t o = R[V0], row = r32(o + (r32(STATE + 0x13Cu) * 3u + r32(r32(o + 0x10u) + 0x184u)) * 4u + 0x10u);
            w32(sp + 0x2Cu, row);
            R[A0] = (r32(V + 0xD4u) == row) ? r32(V + 0xE0u) : r32(STATE + 0x140u);
        }
        R[S0] = STATE;
        R[V1] = r32(STATE + 0x140u) == 0 ? 2u : 1u;
        w32(sp + 0x30u, R[A0]);
        R[A0] = sp + 0x28u;
        R[A1] = R[S2];
        R[A2] = sp + 0x80u;
        R[A3] = sp + 0x84u;
        w32(sp + 0x34u, R[V1]);
        w32(sp + 0x10u, sp + 0x88u);
        DEAD(NO_V0);
        CALL(8002616C, 4, 80024BB0);
        sp = R[SP];
        R[S1] = R[V0];
        if (r32(R[S0] + 0x74u) == 0) {
            R[S0] = 2;
            if ((int32_t)R[S1] > 0) {
                R[A0] = sp + 0x18u;
                R[A1] = R[S2];
                R[A2] = r32(sp + 0x84u);
                R[A3] = 0;
                goto go_on;
            } else if ((int32_t)R[S1] < 0) {
                R[A0] = sp + 0x18u;
                R[A1] = R[S2];
                R[A2] = r32(sp + 0x80u);
                R[A3] = 1;
            go_on:
                w32(sp + 0x14u, R[S0]);
                w32(sp + 0x10u, r32(sp + 0x88u));
                DEAD(NO_V0);
                CALL(80026464, 4, 80024DFC);
                R[S0] = R[V0];
            }
            sp = R[SP];
            R[A0] = sp + 0x18u;
            R[A1] = R[S0];
            R[A2] = sp + 0x48u;
            R[A3] = 0xFFFFFFFFu;
            DEAD(NO_V0);
            CALL(80025CE8, 4, 80024E14);
            sp = R[SP];
            R[A0] = r32(sp + 0x48u);
            R[A1] = r32(sp + 0x4Cu);
            R[A2] = r32(sp + 0x50u);
            R[A3] = 0;
            DEAD(NO_V0);
            CALL_OURS(camera_enter, 800215E8, 4, 80024E28);
            R[A0] = R[S2];
            DEAD(NO_V0);
            CALL(80025188, 1, 80024E30);
            if (r32(0x80065D64u) != r32(R[SP] + 0x2Cu)) goto finish;
            goto settle;
        }
        v = r32(0x80065D64u);
        R[S0] = (v == r32(sp + 0x2Cu)) ? 1u : 2u;
        if (R[S1] != 0) {
            R[A0] = sp + 0x18u;
            R[A1] = R[S2];
            R[A2] = r32(sp + ((int32_t)R[S1] > 0 ? 0x84u : 0x80u));
            R[A3] = (int32_t)R[S1] > 0 ? 0u : 1u;
            w32(sp + 0x14u, R[S0]);
            w32(sp + 0x10u, r32(sp + 0x88u));
            DEAD(NO_V0);
            CALL(80026464, 4, 80024C18);
            R[S0] = R[V0];
        } else {
            uint32_t i;
            for (i = 0; i < 4; i++) w32(sp + 0x28u + i * 4u, r32(sp + 0x18u + i * 4u));
        }
        sp = R[SP];
        R[A2] = sp + 0x58u;
        w32(sp + 0x10u, 0);
        R[A0] = r32(sp + 0x2Cu);
        R[A1] = r32(sp + 0x30u);
        R[A3] = 0;
        DEAD(NO_V0);
        CALL(80028740, 4, 80024C58);
        sp = R[SP];
        R[V1] = (uint32_t)divided(0x100, i32(STATE + 0x74u));
        if (R[S1] != 0) {
            R[A0] = sp + 0x18u;
            R[A1] = R[S0];
            R[A2] = sp + 0x48u;
            R[A3] = R[V1];
            DEAD(NO_V0);
            CALL(80025CE8, 4, 80024CA8);
            sp = R[SP];
            R[A0] = r32(sp + 0x48u);
            R[A1] = r32(sp + 0x4Cu);
            R[A2] = r32(sp + 0x50u);
        } else {
            R[A0] = r32(V + 0xCCu);
            R[A1] = r32(V + 0xD4u);
            R[A2] = r32(V + 0xE0u);
        }
        R[A3] = 0;
        DEAD(NO_V0);
        CALL_OURS(camera_enter, 800215E8, 4, 80024CD8);
        sp = R[SP];
        R[S0] = STATE;
        {
            int32_t count = i32(STATE + 0x74u), len = i32(STATE + 0x78u);
            uint32_t q = (uint32_t)divided((int32_t)((uint32_t)(len - (count - 1)) << 10), len);
            uint32_t a2 = r32(STATE + 0x7Cu), a3 = r32(STATE + 0x80u), a1 = r32(STATE + 0x84u);
            uint32_t t0 = (r32(sp + 0x58u) - a2) * q, t1 = (r32(sp + 0x5Cu) - a3) * q, t2 = (r32(sp + 0x60u) - a1) * q;
            R[A0] = R[S2];
            w32(0x80065CF0u, (uint32_t)((int32_t)t0 >> 10) + a2);
            w32(0x80065CF0u + 4u, (uint32_t)((int32_t)t1 >> 10) + a3);
            w32(0x80065CF0u + 8u, (uint32_t)((int32_t)t2 >> 10) + a1);
        }
        DEAD(NO_V0);
        CALL(80025188, 1, 80024D9C);
        v = r32(STATE + 0x74u) - 1u;
        w32(STATE + 0x74u, v);
        if (v == 0) {
        settle:
            R[A0] = r32(0x80065D64u);
            R[A1] = r32(STATE + 0x140u);
            w32(STATE, 0x10);
            DEAD(NO_V0);
            CALL(80025070, 2, 80024E68);
        }
    finish:
        SPARE(COMPILED | NO_V0);
        return frame_out(0xA0, 0x90, 3);
    }
    default:
        return leave_it(pc);
    }
}

/* The camera told to go straight to the square the follow-up asked for (USA 80024E80): when a walk is pending (STATE+0xB) enters
 * the square it names (the entry and row kept at STATE+0x138 to +0x140), clears the state to 0x10 and the direction, and gives
 * the hero's record the camera's square; without one enters where it is and works the rest out (80025188). */
uint32_t camera_walk_to(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S2] = 0x80060000u;
        R[S0] = STATE;
        R[S1] = R[A0];
        if (mem_r8(STATE + 0xBu) != 0) {
            R[A0] = STATE + 0x138u;
            R[A1] = 1;
            R[A2] = 0;
            DEAD(NO_V0);
            CALL(800142B4, 3, 80024EBC);
            {
                uint32_t o = R[V0], row = r32(o + (r32(STATE + 0x13Cu) * 3u + r32(r32(o + 0x10u) + 0x184u)) * 4u + 0x10u);
                R[A0] = o;
                R[A2] = r32(STATE + 0x140u);
                R[A1] = row;
            }
            R[A3] = 0;
            DEAD(NO_V0);
            CALL_OURS(camera_enter, 800215E8, 4, 80024EF0);
            w32(STATE, 0x10);
            w32(V + 0xF8u, 0);
            w32(r32(HERO) + 0x18u, r32(V + 0xCCu));
        } else {
            R[A0] = r32(V + 0xCCu);
            R[A1] = r32(V + 0xD4u);
            R[A2] = r32(V + 0xE0u);
            R[A3] = 0;
            DEAD(NO_V0);
            CALL_OURS(camera_enter, 800215E8, 4, 80024F34);
            R[A0] = R[S1];
            DEAD(NO_V0);
            CALL(80025188, 1, 80024F3C);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* The camera's own moves, again and again until the state says it has left the walk (USA 80024F54): asks (800284E8) whether
 * the camera's square is the one wanted; if so enters it (and, when the key of its row is not the one kept at +0xF0, resets the
 * state to 0x10), if not enters the last square of the row. Each time 80025188 works the rest out. */
uint32_t camera_walk_settle(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0xA8, 0x90, 4);
        R[S3] = R[A0];
        R[S0] = V;
        R[S2] = 0x80060000u;
        R[S1] = 0x10;
        for (;;) {
            uint32_t sp = R[SP];
            w32(sp + 0x80u, r32(V + 0xCCu));
            w32(sp + 0x84u, r32(V + 0xD4u));
            w32(sp + 0x88u, r32(V + 0xE0u));
            w32(sp + 0x8Cu, r32(V + 0xF8u));
            R[A0] = sp + 0x20u;
            R[A1] = sp + 0x80u;
            R[A2] = 1;
            DEAD(NO_V0);
            CALL(800284E8, 3, 80024FB0);
            sp = R[SP];
            if (R[V0] == 1) {
                R[A1] = 0x29;
                R[A2] = 0;
                R[A3] = 0;
                w32(sp + 0x10u, 0);
                w32(sp + 0x14u, 2);
                w32(sp + 0x18u, 0);
                R[A0] = r32(sp + 0x24u);
                property_value();
                if (R[V0] != r32(V + 0xF0u)) w32(STATE, R[S1]);
                sp = R[SP];
                R[A0] = r32(sp + 0x20u);
                R[A1] = r32(sp + 0x24u);
                R[A2] = r32(sp + 0x28u);
                R[A3] = 0;
                DEAD(NO_V0);
                CALL_OURS(camera_enter, 800215E8, 4, 80025008);
            } else {
                R[A1] = 0x27F;
                R[A2] = 0;
                R[A0] = r32(V + 0xD4u);
                R[A3] = 2;
                property_length();
                R[A2] = (R[V0] - 1u) << 8;
                R[A0] = r32(V + 0xCCu);
                R[A1] = r32(V + 0xD4u);
                R[A3] = 0;
                DEAD(NO_V0);
                CALL_OURS(camera_enter, 800215E8, 4, 80025038);
                w32(STATE, R[S1]);
            }
            R[A0] = R[S3];
            DEAD(NO_V0);
            CALL(80025188, 1, 80025044);
            if (r32(STATE) == R[S1]) break;
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0xA8, 0x90, 4);
    default:
        return leave_it(pc);
    }
}

/* Runs through a property's rows (the key at 0x198 of an entry) that give a count and a list: for each, hands the list to
 * the game's 8001DB38 with the hero, or waits for loading to finish when the count is negative (USA 80025070). */
uint32_t camera_rows_applied(uint32_t pc)
{
    switch (pc) {
    case 0: {
        frame_in(0x38, 0x28, 3);
        R[S0] = R[A0];
        R[S2] = R[A1];
        R[A1] = 0x198;
        R[A2] = R[S2];
        R[A3] = 0;
        {
            uint32_t sp = R[SP];
            w32(sp + 0x10u, 0);
            w32(sp + 0x14u, 1);
            w32(sp + 0x18u, 0);
            w32(sp + 0x1Cu, 0);
            w32(sp + 0x20u, 0);
        }
        read_property();
        R[S1] = R[V0];
        if (R[S1] == 0) goto finish;
        R[A0] = R[S0];
        R[A1] = 0x198;
        R[A2] = R[S2];
        R[A3] = 1;
        property_length();
        R[S2] = R[V0];
        if (R[S2] == 0) goto finish;
        do {
            R[A2] = r32(R[S1] + 4u);
            R[S0] = r32(R[S1]);
            if ((int32_t)R[A2] >= 0) {
                R[A0] = 0;
                R[A3] = R[S0] - 2u;
                R[A1] = r32(HERO);
                w32(R[SP] + 0x10u, R[S1] + 8u);
                DEAD(NO_V0);
                CALL(8001DB38, 4, 80025104);
            } else {
                DEAD(NO_V0);
                CALL_OURS(wait_until_loaded, 80012EAC, 0, 80025114);
            }
            R[S2] -= R[S0];
            R[S1] += R[S0] << 2;
        } while (R[S2] != 0);
    finish:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x38, 0x28, 3);
    }
    default:
        return leave_it(pc);
    }
}

/* What the follow-up leaves for the camera (USA 8002513C): the state kept as 1 with the picture count 0x154, the game's
 * number at 8003AE8C and the camera's three numbers at +0x118 copied to STATE+0x44. */
int camera_pending_set(void)
{
    uint32_t a1 = r32(V + 0x118u), a2 = r32(V + 0x11Cu), a3 = r32(V + 0x120u), a0 = r32(0x8003AE8Cu);
    w32(STATE + 0x38u, 1);
    w32(STATE + 0x40u, PAL(0x154, 0x155));
    w32(STATE + 0x3Cu, a0);
    w32(STATE + 0x44u, a1);
    w32(STATE + 0x48u, a2);
    w32(STATE + 0x4Cu, a3);
    R[V0] = V;
    R[V1] = STATE;
    R[A0] = a0;
    R[A1] = a1;
    R[A2] = a2;
    R[A3] = a3;
    return 1;
}
