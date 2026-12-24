/* What an object stands on or bumps its head against as it moves up and down: the box it will occupy is made from
 * where it is, then the game's floor tests (8002B394, 8002B4E8) are asked, and the object's own height and flags are
 * set from their answers (USA 8002C230). Names are guesses from what the function reads and writes. */
#include "parts.h"
#include "n_object.h"

/* a0 the object, a1 the place it wants to go to (x, y, z), a2 the place it is (and where the new height goes at +4),
 * a3 a work area (boxes at +0x1008 and +0x1020, answers from +0x1038), the stack's fifth word where the new place
 * is told. Answers the height the object ends at (or NONE). */
uint32_t floor_step(uint32_t pc)
{
    enum { NONE = 0xC4653601u };
    uint32_t sp, v1;
    switch (pc) {
    case 0:
        frame_in(0x68, 0x40, 9);
        sp = R[SP];
        R[S2] = R[A0]; R[S7] = R[A1]; R[S6] = R[A2]; R[S3] = R[A3];
        R[S4] = R[S3] + 0x1020u;
        w32(R[S4], r32(R[S6]) + 0xFFFF6A00u);
        w32(R[S4] + 4, r32(R[S6] + 4));
        w32(R[S4] + 8, r32(R[S6] + 8) + 0xFFFF6A00u);
        w32(R[S4] + 0xC, r32(R[S6]) + 0x9600u);
        w32(R[S4] + 0x10, r32(R[S6] + 4) + r32(r32(R[S2] + 8) + 0x40));
        w32(R[S4] + 0x14, r32(R[S6] + 8) + 0x9600u);
        R[S8] = 0;
        R[S5] = 0x40001u;
        if (r32(R[S3] + 0x1000)) {
            R[A0] = R[S4]; R[A1] = R[S3] + 0x1008u;
            DEAD(NO_V0);
            CALL(800319B8, 2, 8002C2EC);
            if (R[V0]) goto asked;
        }
        R[A0] = R[S6]; R[A1] = R[S2]; R[A2] = R[S3];
        DEAD(NO_V0);
        CALL(8002A7A8, 3, 8002C304);
    asked:
        sp = R[SP];
        R[A0] = R[S2]; R[A1] = R[S7]; R[A2] = R[S6]; R[A3] = R[S3];
        w32(sp + 0x10, 8); w32(sp + 0x14, sp + 0x18u);
        DEAD(NO_V0);
        CALL(8002B394, 4, 8002C328);
        sp = R[SP];
        R[S1] = r32(sp + 0x1C);
        R[S0] = r32(sp + 0x20);
        if (r32(R[S2] + 0x100) >> 28 == 2) R[S1] = R[S0] = NONE;
        w32(R[S3] + 0x1044, R[S0] == NONE ? 0 : R[S0]);
        w32(R[S3] + 0x1048, R[S1] == NONE ? 0 : R[S1]);
        R[A0] = R[S2]; R[A1] = R[S7]; R[A2] = R[S6]; R[A3] = R[S3];
        DEAD(NO_V0);
        CALL(8002B4E8, 4, 8002C39C);
        v1 = R[V0];
        if (v1 == NONE) {
            w32(R[S3] + 0x104C, 0);
        } else if (R[S0] == NONE || (int32_t)v1 >= (int32_t)R[S0]) {
            uint32_t o;
            R[S0] = v1;
            w32(R[S3] + 0x104C, R[S0]);
            R[S5] &= 0xFFFBFFFFu;
            o = r32(R[S2] + 0x58);
            if (o) {
                if (r32(o + 0xAC) & 0x400000u) R[S8] = 0x19000u;
                if (r32(R[S2] + 0xDC) - r32(R[S2] + 0x110) >= 4) R[S5] = 0x4001u;
            }
            R[S5] |= 0x200000u;
        }
        if ((R[S0] == NONE && R[S1] == R[S0]) || i32(R[S2] + 0x88) > 0) {
            if (i32(R[S2] + 0x88) > 0) w32(R[S2] + 0xA8, r32(R[S2] + 0xA8) & 0xFFDBBFFEu);
            w32(R[S3] + 0x1038, 0);
            R[S1] = NONE;
            goto out;
        }
        v1 = R[S0];
        if (R[S0] == NONE) { v1 = R[S1]; R[S5] = 1; }
        w32(R[S3] + 0x1038, v1);
        R[S1] = v1 + 1u;
        if (R[S0] == NONE) v1 = r32(R[S2] + 0x64);
        else v1 = r32(R[S2] + 0x64) + r32(R[GP] + 0x148) + R[S8];
        w32(r32(R[SP] + 0x78), v1);
        if ((int32_t)v1 < (int32_t)R[S1]) {
            R[S1] = r32(R[S7] + 4);
        } else {
            uint32_t t = r32(R[S6] + 4), p;
            if ((int32_t)R[S1] < (int32_t)t) {
                R[S1] = t;
            } else if (R[S5] & 0x200000u) {
                p = r32(r32(R[S2] + 8) + 0x48);
                if (p) w32(p + 0xA8, r32(p + 0xA8) | 0x4000u);
            }
        }
        w32(R[S4] + 4, R[S1]);
        w32(R[S4] + 0x10, R[S1] + r32(r32(R[S2] + 8) + 0x40));
        w32(R[S6] + 4, R[S1]);
        if (r32(R[S3] + 0x1000)) {
            R[A0] = R[S4]; R[A1] = R[S3] + 0x1008u;
            DEAD(NO_V0);
            CALL(800319B8, 2, 8002C578);
            if (R[V0]) goto asked_again;
        }
        R[A0] = R[S6]; R[A1] = R[S2]; R[A2] = R[S3];
        DEAD(NO_V0);
        CALL(8002A7A8, 3, 8002C590);
    asked_again:
        v1 = i32(R[S2] + 0x88);
        if ((int32_t)v1 < 0 && (R[S5] & 1)) { w32(R[S2] + 0x114, v1); w32(R[S2] + 0x88, 0); }
        w32(R[S2] + 0xA8, r32(R[S2] + 0xA8) | R[S5]);
        w32(R[S2] + 0x110, r32(0x80068EECu));
    out:
        R[V0] = R[S1];
        SPARE(COMPILED);
        return frame_out(0x68, 0x40, 9);
    default:
        return leave_it(pc);
    }
}

/* The ground under an object that is about to be there: the boxes it will fill are made from where it is going (a1) and
 * its size, the game's list of objects at 0x80068E98 + 0x390 is walked for one that can be stood on (8002B9A4), then
 * the level's own ground (8003C04C) and, when the level says so, a floor of the scenery (80028D8C) are asked. When the
 * ground found is the one under the object it is set down on it (8001B328) and told (8001DB38).
 * a0 the object, a1 where it goes, a2 the work area, a3 where the farthest reach goes, the stack's fifth word whether
 * it may climb; answers the height of the ground or NONE (USA 8002C604). */
uint32_t ground_under(uint32_t pc)
{
    enum { NONE = 0xC4653601u, GAME_VARS = 0x80068E98u };
    uint32_t sp, v0, v1, size, t;
    switch (pc) {
    case 0:
        frame_in(0x68, 0x40, 9);
        sp = R[SP];
        R[S6] = R[A0]; R[S5] = R[A1]; R[T2] = R[A2];
        R[S8] = 0;
        w32(sp + 0x74, R[A3]);
        w32(sp + 0x34, NONE);
        R[S3] = R[T2] + 0x1020u;
        size = r32(r32(R[S6] + 8) + 0x40);
        if (r32(R[S6] + 0x100) >> 28 == 2) {
            w32(R[T2] + 0x1020, r32(R[S5]) - 0x4B00u);
            w32(R[S3] + 4, r32(R[S5] + 4) - (uint32_t)((int32_t)(size + ((int32_t)size < 0 ? 3u : 0)) >> 2));
            w32(R[S3] + 8, r32(R[S5] + 8) - 0x4B00u);
            w32(R[S3] + 0xC, r32(R[S5]) + 0x4B00u);
            w32(R[S3] + 0x10, r32(R[S5] + 4) + (r32(r32(R[S6] + 8) + 0x40) << 1));
        } else {
            w32(R[T2] + 0x1020, r32(R[S5]) - 0x4B00u);
            if (r32(sp + 0x78)) {
                int32_t s = (int32_t)r32(r32(R[S6] + 8) + 0x40);
                v1 = r32(R[S5] + 4) + (uint32_t)s;
                v0 = v1 - (uint32_t)((s + (s < 0 ? 7 : 0)) >> 3);
            } else {
                int32_t s = (int32_t)r32(r32(R[S6] + 8) + 0x40);
                int32_t half = (s + (int32_t)((uint32_t)s >> 31)) >> 1, quarter = (s + (s < 0 ? 3 : 0)) >> 2;
                uint32_t at = r32(R[S5] + 4) + (uint32_t)s;
                int32_t keep = half > 0x19000 ? 0x19000 : half;
                if (keep < quarter) keep = quarter;
                v0 = at - (uint32_t)keep;
            }
            w32(R[S3] + 4, v0);
            w32(R[S3] + 8, r32(R[S5] + 8) - 0x4B00u);
            w32(R[S3] + 0xC, r32(R[S5]) + 0x4B00u);
            v1 = r32(R[S5] + 4);
            w32(R[S3] + 0x10, v1 + r32(r32(R[S6] + 8) + 0x40));
        }
        w32(R[S3] + 0x14, r32(R[S5] + 8) + 0x4B00u);
        R[S1] = 0;
        if (i32(GAME_VARS + 0x5C) > 0) {
            R[S4] = NONE; R[S7] = GAME_VARS; R[S2] = R[S7];
            do {
                v1 = r32(R[S2] + 0x390);
                R[S0] = r32(v1 + 4);
                if ((r32(R[S0] + 0xAC) & 0x08000000u) && !(r32(R[S0] + 0xA8) & 0x4000u)) {
                    sp = R[SP];
                    R[A0] = v1; R[A1] = R[S3]; R[A2] = 0; R[A3] = 1;
                    w32(sp + 0x14, R[S4]); w32(sp + 0x18, 0);
                    w32(sp + 0x38, R[T2]);
                    w32(sp + 0x10, r32(sp + 0x34));
                    DEAD(NO_V0);
                    CALL(8002B9A4, 4, 8002C848);
                    sp = R[SP];
                    R[T2] = r32(sp + 0x38);
                    if (R[V0] != R[S4]) { w32(sp + 0x34, R[V0]); R[S8] = R[S0]; }
                }
                R[S1]++;
                R[S2] += 4;
            } while ((int32_t)R[S1] < i32(R[S7] + 0x5C));
        }
        w32(R[S3], r32(R[S5]) - 0x2580u);
        w32(R[S3] + 8, r32(R[S5] + 8) - 0x2580u);
        w32(R[S3] + 0xC, r32(R[S5]) + 0x2580u);
        w32(R[S3] + 0x14, r32(R[S5] + 8) + 0x2580u);
        size = r32(r32(R[S6] + 8) + 0x40);
        v1 = size * 5u;
        if ((int32_t)v1 < 0) v1 += 3;
        w32(R[S3] + 0x10, r32(R[S5] + 4) + (uint32_t)((int32_t)v1 >> 2));
        R[A0] = R[S6]; R[A1] = R[T2]; R[A2] = R[T2] + 0x1008u; R[A3] = R[S3];
        sp = R[SP];
        t = r32(sp + 0x74);
        w32(t, 0x7FFFFFFFu);
        w32(sp + 0x10, t); w32(sp + 0x14, NONE); w32(sp + 0x18, 1);
        DEAD(NO_V0);
        CALL(8003C04C, 4, 8002C91C);
        sp = R[SP];
        R[S0] = R[V0];
        if (r32(r32(r32(R[S6] + 0x18) + 0x10) + 0x2DC) & 0x20000u) {
            w32(sp + 0x20, r32(R[S5]));
            w32(sp + 0x24, r32(R[S3] + 0x10));
            R[A1] = sp + 0x20u;
            R[A0] = r32(0x80065D5Cu);
            w32(sp + 0x28, r32(R[S5] + 8));
            DEAD(NO_V0);
            CALL(80028D8C, 2, 8002C96C);
            sp = R[SP];
            if ((int32_t)R[V0] >= -0xFE) {
                v0 = r32(r32(R[S6] + 0x18) + 0x14);
                v1 = (r32(v0 + 4) + r32(v0 + 0x10)) << 8;
                if ((int32_t)v1 < i32(sp + 0x24)) R[S0] = v1;
            }
        }
        if (R[S0] != NONE) w32(R[S6] + 0xA8, r32(R[S6] + 0xA8) | 0x80u);
        v1 = r32(sp + 0x34);
        if (v1 != NONE && (R[S0] == NONE || (int32_t)v1 < (int32_t)R[S0])) {
            R[A0] = R[S6]; R[A1] = 0; R[A2] = R[S8]; R[A3] = 0;
            w32(R[S8] + 0xA8, r32(R[S8] + 0xA8) | 0x80u);
            w32(R[S6] + 0xA8, r32(R[S6] + 0xA8) | 0x80u);
            DEAD(NO_V0);
            CALL(8001B328, 4, 8002CA1C);
            sp = R[SP];
            if (i32(R[S6] + 0x88) >= 0 || i32(R[S8] + 0x88) < 0) {
                R[A0] = R[S6]; R[A1] = R[S8]; R[A2] = 0x1700; R[A3] = 1;
                w32(sp + 0x30, 0x6400); w32(sp + 0x10, sp + 0x30u);
                DEAD(NO_V0);
                CALL(8001DB38, 4, 8002CA5C);
                sp = R[SP];
            }
            if (!(r32(R[S6] + 0x100) & 0x80000u)) { R[V0] = r32(sp + 0x34); goto out; }
        }
        if (r32(R[S6] + 0x100) >> 28 == 2) { R[V0] = R[S0]; goto out; }
        R[V0] = (int32_t)(r32(R[S5] + 4) + r32(r32(R[S6] + 8) + 0x40)) < (int32_t)R[S0] ? NONE : R[S0];
    out:
        SPARE(COMPILED);
        return frame_out(0x68, 0x40, 9);
    default:
        return leave_it(pc);
    }
}

/* What the object does with the ground that ground_under found: the answer (a3 below) is kept at +0x103C of the work area
 * (a2... s1) with the ground's other height beside it, and when the object has sunk into it, it is lifted to rest on it
 * (the hero by the game's easing, 8001FD08), flagged 0x80, and its fall is stopped. When there is no ground under the
 * hero its height is pulled towards the one asked. a0 the object, a1 the place it is asked to be, a2 the place it is
 * (height at +4), a3 the work area (USA 8002CAE4). Leaves v0 as it happens to be. */
uint32_t ground_settled(uint32_t pc)
{
    enum { NONE = 0xC4653601u };
    uint32_t sp, a0, a1, a2, a3, v1, size, o;
    switch (pc) {
    case 0:
        frame_in(0x38, 0x20, 4);
        R[S0] = R[A0]; R[S3] = R[A1]; R[S2] = R[A2]; R[S1] = R[A3];
        a1 = 0;
        if (r32(R[S0] + 0xA8) & 0x100000u) {
            o = r32(R[S0] + 8);
            a1 = 1;
            for (a0 = 0x4C; a0 <= 0x68; a0 += 4) if (!(r32(o + a0) & 0x100000u)) { a1 = 0; break; }
        }
        sp = R[SP];
        w32(sp + 0x10, a1);
        R[A0] = R[S0]; R[A1] = R[S2]; R[A2] = R[S1]; R[A3] = sp + 0x18u;
        DEAD(NO_V0);
        CALL(8002C604, 4, 8002CBDC);
        a3 = R[V0];
        sp = R[SP];
        if (a3 == NONE) { w32(R[S1] + 0x103C, 0); w32(R[S1] + 0x1040, 0); }
        else { w32(R[S1] + 0x103C, a3); w32(R[S1] + 0x1040, r32(sp + 0x18)); }
        if (a3 != NONE) {
            size = r32(r32(R[S0] + 8) + 0x40);
            a2 = r32(R[S2] + 4);
            v1 = r32(sp + 0x18);
            if ((int32_t)a3 < (int32_t)v1) v1 = a3;
            if ((int32_t)(v1 - 1) < (int32_t)(a2 + size) && !(r32(R[S0] + 0xA8) & 1)) {
                a0 = a3 - size - 1;
                if (r32(R[S0] + 0x100) >> 28 == 2) {
                    a1 = a2;
                    if ((int32_t)a0 < (int32_t)a1) a1 = a0;
                    R[A0] = r32(R[S3] + 4); R[A1] = a1; R[A2] = 0x4E20;
                    DEAD(NO_V0);
                    CALL(8001FD08, 3, 8002CC90);
                    w32(R[S2] + 4, R[V0]);
                } else {
                    a1 = r32(R[S3] + 4);
                    if (!((int32_t)a1 < (int32_t)a2)) a1 = a2;
                    if ((int32_t)a1 < (int32_t)a0) a1 = a0;
                    w32(R[S2] + 4, a1);
                    a0 = r32(r32(R[S0] + 8) + 0x40);
                    v1 = r32(sp + 0x18);
                    if ((int32_t)v1 < (int32_t)(r32(R[S2] + 4) + a0)) w32(R[S2] + 4, v1 - a0 - 1);
                }
                w32(R[S0] + 0xA8, r32(R[S0] + 0xA8) | 0x80u);
                if (i32(R[S0] + 0x88) > 0) w32(R[S0] + 0x88, 0);
                goto out;
            }
        }
        if (r32(R[S0] + 0x100) >> 28 == 2) {
            if (a3 == NONE) {
                w32(R[S2] + 4, r32(R[S3] + 4));
            } else {
                size = r32(r32(R[S0] + 8) + 0x40);
                w32(sp + 0x1C, 0);
                R[A0] = r32(R[S3] + 4); R[A1] = a3 - size - 1; R[A2] = 0x4E20;
                DEAD(NO_V0);
                CALL(8001FD08, 3, 8002CD50);
                sp = R[SP];
                w32(R[S2] + 4, R[V0]);
                R[A0] = 0; R[A1] = R[S0]; R[A2] = 0x3300; R[A3] = 1;
                w32(sp + 0x10, sp + 0x1Cu);
                DEAD(NO_V0);
                CALL(8001DB38, 4, 8002CD70);
            }
        }
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x38, 0x20, 4);
    default:
        return leave_it(pc);
    }
}

/* The scenery's floor under a place (80028D8C, asked with a1 as it came in) is looked at: the object is told what is
 * under it (+0x18); when the floor is higher than the object's feet and the level lets the object land
 * (0x2 in the level's flags: except for a hero in mode 2, who is also told, 8001DB38 with 0x900), it is put on top of
 * the floor, its fall stopped and its landing marked. Answers -0xFF always (USA 8002CD8C). */
uint32_t floor_landed(uint32_t pc)
{
    uint32_t v1, a1, sp;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x20, 3);
        R[S0] = R[A0]; R[S2] = R[A1];
        R[A0] = r32(0x80065D5Cu);
        DEAD(NO_V0);
        CALL(80028D8C, 2, 8002CDB4);
        v1 = R[V0];
        if ((int32_t)v1 < -0xFE) { w32(R[S0] + 0x18, v1); goto out; }
        a1 = r32(R[S0] + 0x18);
        R[S1] = r32(a1 + 0x14);
        v1 = (r32(R[S1] + 4) << 8) - r32(r32(R[S0] + 8) + 0x34);
        if (!((int32_t)r32(R[S2] + 4) < (int32_t)v1)) goto out;
        if ((r32(r32(a1 + 0x10) + 0x2DC) & 2) && r32(R[S0] + 0x108) != 2) {
            sp = R[SP];
            R[A0] = 0; R[A1] = R[S0]; R[A2] = 0x900; R[A3] = 1;
            w32(sp + 0x18, 0x6400); w32(sp + 0x10, sp + 0x18u);
            DEAD(NO_V0);
            CALL(8001DB38, 4, 8002CE3C);
            goto out;
        }
        w32(R[S2] + 4, (r32(R[S1] + 4) << 8) - r32(r32(R[S0] + 8) + 0x34));
        v1 = r32(R[S0] + 0x88);
        a1 = r32(R[S0] + 0xA8);
        w32(R[S0] + 0x88, 0);
        w32(R[S0] + 0xA8, a1 | 1u);
        w32(R[S0] + 0x114, v1);
        w32(R[S0] + 0x110, r32(0x80068EECu));
    out:
        R[V0] = (uint32_t)-0xFF;
        SPARE(COMPILED);
        return frame_out(0x30, 0x20, 3);
    default:
        return leave_it(pc);
    }
}

/* One step of an object through the level: a0 the object, a1 the work area, a2 where it is (x, y, z), a3 how far it
 * wants to move (x, y, z), the stack's fifth word where the place it ends at is written. The wanted place is made
 * (floor_step), the walls round it are asked (8002EC2C) and, if the place found is another one, taken (8002F0F8, which
 * gives it in cells of 0x2000 round the old); then the ground is looked at (ground_settled, floor_landed). Answers 0
 * (USA 8002CEA8). */
uint32_t level_step(uint32_t pc)
{
    uint32_t sp, i, v0, v1, a0;
    switch (pc) {
    case 0:
        frame_in(0x78, 0x60, 5);
        sp = R[SP];
        R[S3] = R[A0]; R[S4] = R[A1]; R[S2] = R[A2];
        for (i = 0; i < 3; i++) w32(sp + 0x30 + 4 * i, r32(R[A3] + 4 * i));
        for (i = 0; i < 3; i++) w32(sp + 0x20 + 4 * i, r32(R[S2] + 4 * i) + r32(sp + 0x30 + 4 * i));
        R[A0] = R[S3]; R[A1] = R[S2]; R[A2] = sp + 0x20u; R[A3] = R[S4];
        w32(sp + 0x10, sp + 0x50u);
        DEAD(NO_V0);
        CALL(8002C230, 4, 8002CF48);
        sp = R[SP];
        R[A0] = R[S2]; R[A1] = sp + 0x20u; R[A2] = R[S3]; R[A3] = R[S4];
        DEAD(NO_V0);
        CALL(8002EC2C, 4, 8002CF5C);
        sp = R[SP];
        a0 = (r32(sp + 0x20) - r32(R[S2])) << 2;
        if ((int32_t)a0 < 0) a0 += 0x1FFF;
        v1 = (r32(sp + 0x28) - r32(R[S2] + 8)) << 2;
        R[S0] = (uint32_t)((int32_t)a0 >> 13) + 0x10;
        if ((int32_t)v1 < 0) v1 += 0x1FFF;
        R[S1] = (uint32_t)((int32_t)v1 >> 13) + 0x10;
        R[A0] = R[S2]; R[A1] = R[S0]; R[A2] = R[S1]; R[A3] = sp + 0x54u;
        w32(sp + 0x10, sp + 0x58u); w32(sp + 0x14, R[S3]); w32(sp + 0x18, 0);
        DEAD(NO_V0);
        CALL(8002F0F8, 4, 8002CFCC);
        sp = R[SP];
        if (R[V0]) {
            v1 = ((uint32_t)((int32_t)((r32(sp + 0x54) - 0x10u) << 13) >> 2)) + r32(R[S2]);
            v0 = ((uint32_t)((int32_t)((r32(sp + 0x58) - 0x10u) << 13) >> 2)) + r32(R[S2] + 8);
            w32(sp + 0x40, v1); w32(sp + 0x20, v1);
            w32(sp + 0x48, v0); w32(sp + 0x28, v0);
        } else {
            w32(sp + 0x20, r32(R[S2]));
            w32(sp + 0x28, r32(R[S2] + 8));
        }
        w32(R[S4] + 0x1050, r32(R[S4] + 0x1050) + 1);
        if (!((R[S0] == 0x10 && R[S1] == R[S0]) || (R[S0] == r32(sp + 0x54) && R[S1] == r32(sp + 0x58))))
            w32(R[S3] + 0xA8, r32(R[S3] + 0xA8) | 0x100u);
        R[A0] = R[S3]; R[A1] = R[S2]; R[A2] = sp + 0x20u; R[A3] = R[S4];
        DEAD(NO_V0);
        CALL(8002CAE4, 4, 8002D094);
        sp = R[SP];
        R[A0] = R[S3]; R[A1] = sp + 0x20u;
        DEAD(NO_V0);
        CALL(8002CD8C, 2, 8002D0A0);
        sp = R[SP];
        v1 = r32(sp + 0x88);
        for (i = 0; i < 3; i++) w32(v1 + 4 * i, r32(sp + 0x20 + 4 * i));
        R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x78, 0x60, 5);
    default:
        return leave_it(pc);
    }
}
