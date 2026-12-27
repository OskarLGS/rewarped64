/* The camera's three angles at 80065CFC.. worked out from where it is and where the point to look at is (USA 80025188; names
 * are guesses). The vector from the camera to the point is turned into angles (80031E84), the first one given the camera's
 * own roll; then, by the state kept at 8005C634 (0: eased by the properties of the square, 1: the game's own numbers, other:
 * the angles as they came), the angles are smoothed towards the numbers kept (80031E10, with a share), kept inside the
 * limits the camera's row says (the angle may go no further than the first two numbers from what it was) and written out. */
#include "parts.h"
#include "n_object.h"

int read_property(void);
uint32_t camera_angles(uint32_t pc);

enum { V = 0x80065C90, OUT = 0x80065CF0, STATE = 0x8005C634 };

/* the distance round a circle of 0x1000, brought into -0x800..0x800 */
static int32_t turn_between(int32_t d)
{
    if (d >= 0x801) return d - 0x1000;
    if (d < -0x800) return d + 0x1000;
    return d;
}

static void ask183(uint32_t at)
{
    uint32_t sp = R[SP];
    R[A0] = r32(at);
    R[A1] = 0x183;
    R[A2] = r32(V + 0xE0u);
    R[A3] = 0;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, 3);
    w32(sp + 0x18u, sp + 0x50u);
    w32(sp + 0x1Cu, 0);
    w32(sp + 0x20u, 0);
    read_property();
}

uint32_t camera_angles(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, to, t;
        frame_in(0x70, 0x58, 5);
        sp = R[SP];
        to = R[A0];
        R[S0] = OUT;
        w32(sp + 0x38u, r32(to) - r32(OUT));
        w32(sp + 0x3Cu, r32(to + 4u) - r32(OUT + 4u));
        w32(sp + 0x40u, r32(to + 8u) - r32(OUT + 8u));
        R[S1] = OUT + 0x24u;
        R[A0] = sp + 0x28u;
        R[A1] = sp + 0x38u;
        R[A2] = r32(R[S1] + 0x10u);
        DEAD(NO_V0);
        CALL(80031E84, 3, 800251F4);
        sp = R[SP];
        R[S2] = V;
        t = (r32(sp + 0x28u) + r32(V + 0xC8u)) & 0xFFFu;
        w32(sp + 0x28u, t);
        t = mem_r8(STATE + 7u);
        if (t == 0) {
            R[S4] = 3;
            R[S3] = sp + 0x50u;
            ask183(V + 0xDCu);
            R[S0] = R[V0];
            if (R[S0] == 0) {
                ask183(V + 0xD8u);
                R[S0] = R[V0];
            }
            if (R[S0] != 0) {
                R[A0] = r32(sp + 0x28u);
                R[A1] = r32(R[S1] + 0xCu);
                R[A2] = (uint32_t)(int32_t)(int16_t)mem_r16(R[S0]);
                DEAD(NO_V0);
                CALL(80031E10, 3, 800252CC);
                sp = R[SP];
                R[S2] = R[V0];
                R[A0] = r32(sp + 0x2Cu);
                R[A1] = r32(R[S1] + 0x10u);
                R[A2] = (uint32_t)(int32_t)(int16_t)mem_r16(R[S0] + 2u);
                DEAD(NO_V0);
                CALL(80031E10, 3, 800252E0);
                sp = R[SP];
                R[S3] = R[V0];
                R[A0] = r32(sp + 0x30u);
                R[A1] = r32(R[S1] + 0x14u);
                R[A2] = (uint32_t)(int32_t)(int16_t)mem_r16(R[S0] + 4u);
                DEAD(NO_V0);
                CALL(80031E10, 3, 800252F4);
                R[S4] = R[V0];
            } else {
                R[A0] = r32(sp + 0x28u);
                R[A1] = r32(R[S1] + 0xCu);
                DEAD(NO_V0);
                CALL(80031F9C, 2, 8002530C);
                sp = R[SP];
                R[S2] = R[V0];
                R[A0] = r32(sp + 0x2Cu);
                R[A1] = r32(R[S1] + 0x10u);
                DEAD(NO_V0);
                CALL(80031F9C, 2, 8002531C);
                sp = R[SP];
                R[S3] = R[V0];
                R[A0] = r32(sp + 0x30u);
                R[A1] = r32(R[S1] + 0x14u);
                DEAD(NO_V0);
                CALL(80031F9C, 2, 8002532C);
                R[S4] = R[V0];
            }
            R[S1] = STATE;
            R[A2] = r32(STATE + 0x68u);
            R[A0] = R[S2];
            if (R[A2] != 0) {
                R[A1] = r32(STATE + 0x5Cu);
                R[A2] = (uint32_t)((int32_t)R[A2] >> 2);
                DEAD(NO_V0);
                CALL(80031E10, 3, 80025354);
                R[S2] = R[V0];
            }
            DEAD(NO_V0);
            CALL(80025C54, 0, 80025360);
            R[V0] = R[S2] + R[V0];
            R[S2] = R[V0] & 0xFFFu;
            if (r32(STATE + 0x38u) != 0) {
                uint32_t left = r32(0x8003AE8Cu) - r32(STATE + 0x3Cu), count = r32(STATE + 0x40u);
                R[S0] = left;
                if (!(left < count)) w32(STATE + 0x38u, 0);
                else {
                    R[S0] = (left << 8) / count;
                    R[A1] = R[S2];
                    R[A0] = r32(STATE + 0x44u);
                    R[A2] = R[S0];
                    DEAD(NO_V0);
                    CALL(80031E10, 3, 800253C0);
                    R[S2] = R[V0];
                    R[A1] = R[S3];
                    R[A0] = r32(STATE + 0x48u);
                    R[A2] = R[S0];
                    DEAD(NO_V0);
                    CALL(80031E10, 3, 800253D4);
                    R[S3] = R[V0];
                    R[A1] = R[S4];
                    R[A0] = r32(STATE + 0x4Cu);
                    R[A2] = R[S0];
                    DEAD(NO_V0);
                    CALL(80031E10, 3, 800253E8);
                    R[S4] = R[V0];
                }
            }
            if (mem_r8(STATE + 0xBu) == 0 && r32(V + 0x118u) != 0x1001 && r32(V + 0xF0u) != 2) {
                R[S0] = V;
                R[A1] = R[S2];
                R[A2] = 0x80;
                R[A3] = PAL(0x2D, 0x36);
                R[A0] = r32(V + 0x118u);
                DEAD(NO_V0);
                CALL(80031E34, 4, 80025434);
                R[S2] = R[V0];
                R[A1] = R[S3];
                R[A2] = 0x80;
                R[A0] = r32(V + 0x11Cu);
                R[A3] = PAL(0x2D, 0x36);
                DEAD(NO_V0);
                CALL(80031E34, 4, 8002544C);
                R[S3] = R[V0];
                R[A1] = R[S4];
                R[A2] = 0x80;
                R[A0] = r32(V + 0x120u);
                R[A3] = PAL(0x2D, 0x36);
                DEAD(NO_V0);
                CALL(80031E34, 4, 80025464);
                R[S4] = R[V0];
            }
        } else if (t != 1) {
            R[S2] = r32(sp + 0x28u);
            R[S3] = r32(sp + 0x2Cu);
            R[S4] = r32(sp + 0x30u);
            R[S1] = OUT + 0x24u;
        } else {
            R[S2] = r32(R[S1] + 0xCu);
            R[S3] = r32(R[S1] + 0x10u);
            R[S4] = r32(R[S1] + 0x14u);
            R[S1] = OUT + 0x24u;
            goto limits;
        }
    limits:
        R[S1] = V;
        sp = R[SP];
        R[A3] = 0;
        R[A1] = 0x119;
        R[A0] = r32(V + 0xD8u);
        R[A2] = r32(V + 0xE0u);
        w32(sp + 0x14u, 3);
        w32(sp + 0x10u, 0);
        w32(sp + 0x18u, sp + 0x48u);
        w32(sp + 0x1Cu, 0);
        w32(sp + 0x20u, 0);
        read_property();
        R[A2] = R[V0];
        if (R[A2] != 0) {
            uint32_t old = r32(V + 0x90u) & 0xFFFu, d, lim;
            int32_t a0 = turn_between((int32_t)((R[S2] & 0xFFFu) - old));
            int32_t a1 = (int16_t)mem_r16(R[A2] + 4u);
            if (a1 < a0) a0 = a1;
            lim = 0u - (uint32_t)(int32_t)(int16_t)mem_r16(R[A2] + 6u);
            if (a0 < (int32_t)lim) a0 = (int32_t)lim;
            R[S2] = (old + (uint32_t)a0) & 0xFFFu;
            old = r32(V + 0x94u) & 0xFFFu;
            a0 = turn_between((int32_t)((R[S3] & 0xFFFu) - old));
            a1 = (int16_t)mem_r16(R[A2]);
            lim = 0u - (uint32_t)(int32_t)(int16_t)mem_r16(R[A2] + 2u);
            if (a1 < a0) a0 = a1;
            if (a0 < (int32_t)lim) a0 = (int32_t)lim;
            d = old + (uint32_t)a0;
            R[S3] = d & 0xFFFu;
            R[S4] &= 0xFFFu;
        }
        w32(OUT + 0xCu, R[S2]);
        w32(OUT + 0x10u, R[S3]);
        w32(OUT + 0x14u, R[S4]);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x70, 0x58, 5);
    }
    default:
        return leave_it(pc);
    }
}

int property_value(void);
int camera_ease(void);

/* A value that moves between 0 and 0x400 at a speed that speeds up and slows down (USA 800255BC, a leaf; names are guesses):
 * a0 points at the place (+0), the speed (+4) and a pause count (+8); a1 at the limits (nearest distance that starts to slow
 * it, the greatest speed, the acceleration, the slowing shift); a2 says which end to go to (negative: 0, else 0x400; zero:
 * the pause count at +8, and none means nothing to do). Answers the place. */
int camera_ease(void)
{
    uint32_t p = R[A0], lim = R[A1], flag = R[A2], place = r32(p), target, v1, speed, a2;
    if (flag == 0) {
        flag = r32(p + 8u);
        if (flag == 0) {
            R[V0] = place;
            R[A2] = 0;
            SPARE(COMPILED);
            return 1;
        }
    }
    target = ((int32_t)~flag >> 31) & 0x400u;
    if (place == target) {
        w32(p + 4u, 0);
        R[V0] = place;
        R[A2] = target - place;
        SPARE(COMPILED);
        return 1;
    }
    a2 = target - place;
    v1 = (int32_t)a2 < 0 ? 0u - a2 : a2;
    speed = r32(p + 4u);
    if (!((int32_t)r32(lim) < (int32_t)v1)) {
        v1 = (uint32_t)((int32_t)v1 >> (r32(lim + 0xCu) & 31u));
        if (v1 == 0) v1 = 1;
        a2 = (int32_t)a2 < 0 ? 0u - v1 : v1;
    }
    if ((int32_t)r32(lim + 4u) < (int32_t)v1) a2 = (int32_t)a2 < 0 ? 0u - r32(lim + 4u) : r32(lim + 4u);
    if ((int32_t)speed < (int32_t)a2) {
        speed += r32(lim + 8u);
        if ((int32_t)a2 < (int32_t)speed) speed = a2;
    } else if ((int32_t)a2 < (int32_t)speed) {
        speed -= r32(lim + 8u);
        if ((int32_t)speed < (int32_t)a2) speed = a2;
    }
    place += speed;
    if ((int32_t)place < 0) place = 0;
    else if (!((int32_t)place < 0x401)) place = 0x400;
    w32(p + 4u, speed);
    w32(p, place);
    R[V0] = place;
    SPARE(COMPILED);
    return 1;
}

/* The camera's property 0x130 (USA 80025C0C): the value the row of the entry gives (a plain call of the lookup). */
uint32_t camera_row_value(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp;
        frame_in(0x28, 0x20, 0);
        sp = R[SP];
        w32(sp + 0x14u, 3);
        w32(sp + 0x18u, 0x120);
        w32(sp + 0x10u, 0);
        R[A1] = 0x130;
        R[A0] = r32(V + 0xD4u);
        R[A2] = r32(V + 0xE0u);
        R[A3] = 0;
        property_value();
        SPARE(COMPILED);
        return frame_out(0x28, 0x20, 0);
    }
    default:
        return leave_it(pc);
    }
}

/* A turn of the camera's roll from the property 0x16E (USA 80025C54): its two halves, blended by the share at 8005C6E0
 * (nothing: the first; 0x400: the second), 0 when there is no such row. */
uint32_t camera_roll_share(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, row;
        frame_in(0x38, 0x30, 0);
        sp = R[SP];
        R[A1] = 0x16E;
        R[A0] = r32(V + 0xDCu);
        R[A2] = r32(V + 0xE0u);
        R[A3] = 0;
        w32(sp + 0x14u, 3);
        w32(sp + 0x10u, 0);
        w32(sp + 0x18u, sp + 0x28u);
        w32(sp + 0x1Cu, 0);
        w32(sp + 0x20u, 0);
        read_property();
        row = R[V0];
        R[V0] = 0;
        if (row == 0) goto finish;
        R[A2] = r32(0x8005C6E0u);
        R[A0] = (uint32_t)(int32_t)(int16_t)mem_r16(row);
        R[V0] = R[A0];
        if (R[A2] == 0) goto finish;
        R[A1] = (uint32_t)(int32_t)(int16_t)mem_r16(row + 2u);
        if (R[A2] == 0x400) {
            R[A0] = R[A1];
            R[V0] = R[A0];
            goto finish;
        }
        R[A2] = (uint32_t)((int32_t)R[A2] >> 2);
        DEAD(NO_V0);
        CALL(80031E10, 3, 80025CD0);
        R[A0] = R[V0];
    finish:
        SPARE(COMPILED);
        return frame_out(0x38, 0x30, 0);
    }
    default:
        return leave_it(pc);
    }
}


/* The camera's two tilts from what the pad and the hero's heading say (USA 800256D4; names are guesses). Unless bit 0x80 of the hero's +0xAC is clear
 * or his word at +0x100 has 8 or 1 in its top four bits, four bits are made: from
 * how far his heading is from the one kept at 80065DA4 (held for 16 pictures before it counts) and from the pad's direction
 * buttons. Each of two tilts (records of 0x18 bytes at 8005C6BC, easing limits 16 bytes apart at 8005C7B4) is switched
 * on by one bit and off by the opposite (its pause count cleared), and eased by 800255BC towards 0 or the end it points to. */
uint32_t camera_tilts(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t hero, s1 = 0, s6 = 0, i, rec, lim;
        frame_in(0x30, 0x10, 7);
        hero = r32(HERO);
        if (!(r32(hero + 0xACu) & 0x80u)) s6 = 1;
        else {
            uint32_t k = r32(hero + 0x100u) >> 28;
            if (k == 8 || k == 1) s6 = 1;
        }
        R[S6] = s6;
        R[S1] = 0;
        if (s6 == 0) {
            int32_t d = (int32_t)((r32(hero + 0x70u) - r32(0x80065DA4u)) << 20) >> 20;
            uint32_t u = (uint32_t)d, v1;
            if (u - 0x71u < 0x71Eu) s1 = 2;
            else if (u + 0x78Eu < 0x71Eu) s1 = 8;
            if (u + 0x38Du < 0x71Bu) s1 |= 4;
            else if (!(u + 0x471u < 0x8E3u)) s1 |= 1;
            if (r32(STATE + 0x30u) != s1) {
                w32(STATE + 0x30u, s1);
                s1 = 0;
                w32(STATE + 0x34u, 0);
            } else {
                v1 = r32(STATE + 0x34u) + 1u;
                w32(STATE + 0x34u, v1);
                if ((int32_t)v1 < 0x10) s1 = 0;
                else w32(STATE + 0x34u, 0xF);
            }
            v1 = r32(0x80065BF4u);
            if (v1 & 0x1000u) s1 |= 1;
            else if (v1 & 0x4000u) s1 |= 4;
            v1 = r32(0x80065BF4u);
            if (v1 & 0x2000u) s1 |= 2;
            else if (v1 & 0x8000u) s1 |= 8;
        }
        R[S1] = s1;
        R[S3] = STATE + 0x88u;
        R[S4] = STATE + 0x180u;
        R[S5] = 1;
        for (i = 0; i < 2; i++) {
            uint32_t clear = i ? 1u : 2u, on = i ? 4u : 8u, v0;
            R[S2] = i;
            rec = R[S3] + 0xCu;
            R[S0] = rec;
            if (s6 == 0) {
                if (s1 & clear) {
                    if (r32(rec - 8u) == 1) {
                        w32(rec - 8u, 0);
                        w32(rec - 4u, 0);
                    }
                } else if (s1 & on) {
                    if (r32(rec - 8u) == 0) {
                        w32(rec - 8u, 1);
                        w32(rec - 4u, 0);
                    }
                }
            }
            {
                uint32_t want = r32(rec - 8u), have = r32(R[S3]);
                if (want != have) {
                    v0 = r32(rec - 4u) + 1u;
                    w32(rec - 4u, v0);
                    if ((int32_t)v0 > 0) {
                        w32(R[S3], want);
                        w32(rec + 4u, 0);
                    }
                }
            }
            R[A2] = r32(R[S3]) != 0 ? 1u : 0xFFFFFFFFu;
            R[A0] = rec;
            lim = R[S4];
            R[A1] = lim;
            camera_ease();
            R[S0] = rec + 0x18u;
            R[S3] += 0x18u;
            R[S4] += 0x10u;
        }
        R[S2] = 2;
        R[S0] = rec + 0x18u;
        SPARE(COMPILED | NO_V0);
        return frame_out(0x30, 0x10, 7);
    }
    default:
        return leave_it(pc);
    }
}
