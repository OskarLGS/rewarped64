/* The camera's step towards the point it looks at (USA 800233DC; names are guesses). From the vector between the
 * camera and the point it works out the angle and the distance (8004F794, 8003D9DC); two easing values (800255BC) are
 * moved; by how far the point is, a "near" mode is switched on and off and the camera's square is chosen (80023B68, 80024E80);
 * the camera's roll and distance blend with the state kept at 8005C634 (80031E10); the square is entered (800215E8) and
 * the camera's place is moved by the way the square's row says (800260B4, 80028484), by a share of the distance beyond what is
 * allowed, and last the angles are worked out again (80025188). Many of the constants are exact (the quotient by 0x64000
 * below was 0x51EB851F with a shift of 17, from the original's way of dividing). */
#include "parts.h"
#include "n_object.h"

int camera_ease(void), camera_pending_set(void);
uint32_t camera_step(uint32_t pc);
uint32_t camera_enter(uint32_t pc), camera_square_with_value(uint32_t pc), camera_walk_to(uint32_t pc);
uint32_t camera_goes_near(uint32_t pc), camera_way_clear(uint32_t pc), camera_angles(uint32_t pc);

enum { V = 0x80065C90, OUT = 0x80065CF0, STATE = 0x8005C634 };

static int32_t turn_between(int32_t d)
{
    if (d >= 0x801) return d - 0x1000;
    if (d < -0x800) return d + 0x1000;
    return d;
}

/* the angle is inside the range the original leaves alone: its remainder by 682 lies in 0xE4..0x1C6 */
static int in_gap(uint32_t angle)
{
    int32_t r = (int32_t)angle % 682;
    return (uint32_t)(r - 0xE4) < 0xE3u;
}

uint32_t camera_step(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, v, t, x, z;
        frame_in(0xB0, 0x90, 7);
        sp = R[SP];
        R[S6] = R[A0];
        if (R[A1] != 0) w32(STATE + 0x20u, 0x1001);
        R[S2] = STATE + 0x68u;
        R[A0] = R[S2];
        R[A1] = STATE + 0x160u;
        R[A2] = 0;
        camera_ease();
        R[A0] = R[S2] - 0x58u;
        R[A1] = STATE + 0x170u;
        R[A2] = 0;
        camera_ease();
        x = r32(R[S6]);
        w32(sp + 0x30u, x);
        w32(sp + 0x34u, r32(R[S6] + 4u));
        R[S1] = 0u - x;
        z = r32(R[S6] + 8u);
        R[S0] = 0u - z;
        w32(sp + 0x38u, z);
        R[A0] = R[S1];
        R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(8004F794, 2, 80023474);
        sp = R[SP];
        R[S5] = (uint32_t)((int32_t)R[S1] >> 8);
        R[S4] = R[V0] & 0xFFFu;
        R[S1] = R[S4];
        {
            int32_t a = (int32_t)R[S0] >> 8, b = (int32_t)R[S5];
            R[A0] = (uint32_t)(a * a) + (uint32_t)(b * b);
        }
        DEAD(NO_V0);
        CALL(8003D9DC, 1, 800234A0);
        sp = R[SP];
        R[S5] = R[V0] << 8;
        if (0x138800 < (int32_t)R[S5] && !in_gap(R[S4])) {
            R[A2] = 1;
            R[A1] = R[S2] + 0xD0u;
            if (!((int32_t)r32(V + 0xE0u) < ((int32_t)r32(V + 0xE4u) >> 1))) R[A2] = 2;
            R[A0] = 0x400;
            DEAD(NO_V0);
            CALL_OURS(camera_square_with_value, 80023B68, 3, 80023530);
            sp = R[SP];
            if (R[V0] != 0) {
                R[V0] = 1;
                mem_w8(R[S2] - 0x5Du, 1);
                R[A0] = R[S6];
                DEAD(NO_V0);
                CALL_OURS(camera_walk_to, 80024E80, 1, 80023544);
                camera_pending_set();
                R[A0] = R[S6];
                R[A1] = 1;
                DEAD(NO_V0);
                CALL_OURS(camera_goes_near, 80023A94, 2, 80023558);
                goto finish;
            }
        }
        if (mem_r8(STATE + 0xAu) != 0) {
            if (0x209E0 < (int32_t)R[S5]) {
                w32(STATE + 0x10u, 0x400);
                mem_w8(STATE + 0xAu, 0);
                w32(STATE + 0x14u, 0);
                w32(STATE + 0x18u, 0xFFFFFFFFu);
            }
        } else if (!(0x1404F < (int32_t)R[S5])) {
            mem_w8(STATE + 0xAu, 1);
            w32(STATE + 0x1Cu, R[S1]);
        }
        if (mem_r8(STATE + 0xAu) != 0) {
            R[S1] = r32(STATE + 0x1Cu);
            R[S0] = STATE;
        } else {
            R[A2] = r32(STATE + 0x10u);
            if (R[A2] != 0) {
                R[A0] = R[S1];
                R[S0] = STATE;
                R[A1] = r32(STATE + 0x1Cu);
                R[A2] = (uint32_t)((int32_t)R[A2] >> 2);
                DEAD(NO_V0);
                CALL(80031E10, 3, 80023614);
                R[S1] = R[V0];
                w32(R[S0] + 0x1Cu, R[S1]);
            }
            R[S0] = STATE;
        }
        R[A2] = r32(R[S0] + 0x68u);
        R[A0] = R[S1];
        if (R[A2] != 0) {
            R[A1] = r32(R[S0] + 0x60u);
            R[A2] = (uint32_t)((int32_t)R[A2] >> 2);
            DEAD(NO_V0);
            CALL(80031E10, 3, 80023640);
            R[S1] = R[V0];
        }
        R[S2] = V;
        w32(V + 0x114u, R[S1]);
        R[A0] = r32(R[S0] + 0x20u);
        R[A1] = R[S1];
        if (R[A0] != 0x1001) {
            R[A2] = 0x80;
            DEAD(NO_V0);
            CALL(80031E10, 3, 80023668);
            R[S1] = R[V0];
        }
        R[A0] = r32(V + 0x84u);
        R[A1] = r32(V + 0x8Cu);
        w32(R[S0] + 0x20u, R[S1]);
        DEAD(NO_V0);
        CALL(8004F794, 2, 8002367C);
        sp = R[SP];
        v = (uint32_t)turn_between((int32_t)(R[S1] - (R[V0] & 0xFFFu)));
        R[V1] = v;
        if (v + 2u < 5u) w32(V + 0xF8u, 0);
        else w32(V + 0xF8u, (int32_t)v >= 0 ? 2u : 1u);
        R[A2] = V;
        if (r32(V + 0xF8u) != 0) {
            uint32_t m = (int32_t)v < 0 ? 0u - v : v;
            R[A1] = (uint32_t)((int32_t)((m * 9u) << 9) >> 8);
            R[A0] = sp + 0x10u;
            R[S2] = V;
            R[S3] = sp + 0x88u;
            w32(sp + 0x10u, r32(V + 0xCCu));
            w32(sp + 0x14u, r32(V + 0xD4u));
            w32(sp + 0x18u, r32(V + 0xE0u));
            w32(sp + 0x1Cu, r32(V + 0xF8u));
            R[A2] = R[S3];
            DEAD(NO_V0);
            CALL(800260B4, 3, 80023740);
            sp = R[SP];
            R[S1] = R[V0];
            if (R[S1] != 0) {
                R[S0] = sp + 0x20u;
                R[A0] = sp + 0x10u;
                R[A1] = R[S0];
                DEAD(NO_V0);
                CALL(80028484, 2, 80023758);
                sp = R[SP];
                if (R[V0] != 0) {
                    R[A0] = R[S0];
                    R[A1] = R[S1];
                    R[A2] = R[S3];
                    w32(R[S2] + 0xF8u, r32(sp + 0x2Cu));
                    DEAD(NO_V0);
                    CALL(800260B4, 3, 80023774);
                    sp = R[SP];
                    R[A0] = r32(sp + 0x20u);
                    R[A1] = r32(sp + 0x24u);
                    R[A2] = r32(sp + 0x88u);
                    goto enter;
                }
            }
            R[A0] = r32(V + 0xCCu);
            R[A1] = r32(V + 0xD4u);
            R[A2] = r32(sp + 0x88u);
            goto enter;
        }
        R[A0] = r32(V + 0xCCu);
        R[A1] = r32(V + 0xD4u);
        R[A2] = r32(V + 0xE0u);
    enter:
        R[A3] = 0;
        DEAD(NO_V0);
        CALL_OURS(camera_enter, 800215E8, 4, 800237B8);
        sp = R[SP];
        R[A1] = STATE;
        R[A2] = r32(STATE + 0x68u);
        if (R[A2] != 0) {
            uint32_t k = R[A2], a = k * 7u, b = a + (a << 5), c = (b << 2) + k, d = (c << 3) - c;
            d <<= 4;
            w32(OUT + 4u, r32(OUT + 4u) - (uint32_t)((int32_t)d >> 10));
        }
        R[S1] = 0;
        if (0xC7FFF < (int32_t)R[S5] && !in_gap(R[S4])) {
            R[A2] = 1;
            R[S0] = STATE + 0x138u;
            if (!((int32_t)r32(V + 0xE0u) < ((int32_t)r32(V + 0xE4u) >> 1))) R[A2] = 2;
            R[A0] = 0x400;
            R[A1] = R[S0];
            DEAD(NO_V0);
            CALL_OURS(camera_square_with_value, 80023B68, 3, 80023898);
            sp = R[SP];
            if (R[V0] != 0) {
                R[A0] = R[S0];
                R[A1] = R[S6];
                R[A2] = sp + 0x60u;
                DEAD(NO_V0);
                CALL_OURS(camera_way_clear, 80023DBC, 3, 800238AC);
                sp = R[SP];
                if (R[V0] == 0) {
                    int32_t s1 = (int32_t)(R[S5] - 0xC8000u), q;
                    if (0x64000 < s1) s1 = 0x64000;
                    R[S1] = (uint32_t)s1;
                    t = R[S1] << 8;
                    q = (int32_t)(((int64_t)(int32_t)t * 0x51EB851FLL) >> 32) >> 17;
                    R[S1] = (uint32_t)(q - ((int32_t)t >> 31));
                }
            }
        }
        sp = R[SP];
        if (R[S1] != 0) {
            R[S0] = 0x80065D14u;
            R[A1] = r32(sp + 0x6Cu);
            R[A0] = r32(R[S0] + 0xCu);
            w32(sp + 0x50u, R[A0]);
            w32(sp + 0x54u, r32(R[S0] + 0x10u));
            R[A2] = R[S1];
            DEAD(NO_V0);
            CALL(80031E10, 3, 8002391C);
            sp = R[SP];
            R[A0] = r32(R[S0] + 0x10u);
            R[A1] = r32(sp + 0x70u);
            R[A2] = R[S1];
            w32(R[S0] + 0xCu, R[V0]);
            DEAD(NO_V0);
            CALL(80031E10, 3, 80023930);
            sp = R[SP];
            R[A0] = sp + 0x30u;
            w32(R[S0] + 0x10u, R[V0]);
            DEAD(NO_V0);
            CALL_OURS(camera_angles, 80025188, 1, 8002393C);
            sp = R[SP];
            w32(R[S0] + 0xCu, r32(sp + 0x50u));
            w32(R[S0] + 0x10u, r32(sp + 0x54u));
        } else {
            R[S0] = 0x80060000u;
            R[A0] = sp + 0x30u;
            DEAD(NO_V0);
            CALL_OURS(camera_angles, 80025188, 1, 80023958);
        }
        {
            int32_t d = (int32_t)R[S5];
            uint32_t a2, a0;
            v = (uint32_t)d;
            if (0xEB1B8 < d) v = 0xEB1B8;
            v += 0xFFFBE920u;
            if ((int32_t)v < 0) v = 0;
            a2 = r32(STATE + 0x68u);
            a0 = r32(STATE + 0x64u);
            if (a2 != 0 && (int32_t)a0 >= 0) v += (uint32_t)((int32_t)((a0 - v) * a2) >> 10);
        }
        R[S2] = 0x80060000u;
        R[S0] = OUT;
        sp = R[SP];
        R[A0] = sp + 0x40u;
        R[A1] = 0u - v;
        R[A2] = r32(OUT + 0xCu);
        R[A3] = r32(OUT + 0x10u);
        DEAD(NO_V0);
        CALL(80030A34, 4, 800239D4);
        sp = R[SP];
        {
            uint32_t a2 = r32(OUT) + r32(sp + 0x40u), a0 = r32(OUT + 4u) + r32(sp + 0x44u), a1 = r32(OUT + 8u) + r32(sp + 0x48u);
            w32(OUT, a2);
            w32(OUT + 4u, a0);
            w32(OUT + 8u, a1);
            if (R[S1] != 0) {
                uint32_t s1 = R[S1];
                uint32_t p0 = (r32(sp + 0x60u) - a2) * s1, p1 = (r32(sp + 0x64u) - a0) * s1, p2 = (r32(sp + 0x68u) - a1) * s1;
                w32(OUT, a2 + (uint32_t)((int32_t)p0 >> 8));
                w32(OUT + 4u, a0 + (uint32_t)((int32_t)p1 >> 8));
                w32(OUT + 8u, a1 + (uint32_t)((int32_t)p2 >> 8));
            }
        }
    finish:
        SPARE(COMPILED | NO_V0);
        return frame_out(0xB0, 0x90, 7);
    }
    default:
        return leave_it(pc);
    }
}
