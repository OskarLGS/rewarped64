/* A point that moves through the level's boxes (USA 80029700, with the load in front of it at 800296F8, and 80028ED8, which
 * it calls). The moving thing is a point (three numbers) and the way it goes (three more); the boxes of the level are
 * tried in the order the level lists them and the point is brought to the face it meets. Names are guesses. */
#include "parts.h"
#include "n_object.h"

int boxes_touch(void);
int box_touched(void);
uint32_t box_swept(uint32_t pc);

enum { THE_LEVEL = 0x80065D5C };

static int less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
/* The processor's division, without the trap for a divisor of 0 or -1 (the game's own stops there; ours never meets them). */
static uint32_t divided(uint32_t a, uint32_t b) { return b == 0 ? 0 : b == 0xFFFFFFFFu ? 0u - a : (uint32_t)((int32_t)a / (int32_t)b); }
static uint32_t halved(uint32_t v) { return (uint32_t)((int32_t)(v + (v >> 31)) >> 1); }

/* a0 the point (x, y, z), a1 the way it goes. Answers 0 if it did not move at all, the record of the first thing in the list of
 * touchable objects whose bit 0x10 is set and which the box round the point touches, 5 after too many steps, or, when it has
 * reached a face of a box of the level (80028ED8 answers what it hit), that answer. The point is moved by the way as long
 * as nothing is hit, and a number of steps is counted for each stretch (41 the most, 81 when it is on its way up in the
 * state 8 of the hero). */
uint32_t point_moved_in_level(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, i;
        R[V0] = r32(0x80060A90u);
        frame_in(0x88, 0x60, 9);
        sp = R[SP];
        R[S4] = R[A0];
        R[S7] = R[A1];
        R[FP] = 0;
        w32(sp + 0x58u, 0);
        w32(sp + 0x5Cu, r32(R[V0] + 0x64u));
        R[S6] = r32(r32(THE_LEVEL) + 0x10u);
        R[S5] = 0;
        if (r32(R[S7]) == 0 && r32(R[S7] + 4u) == 0 && r32(R[S7] + 8u) == 0) {
            R[V0] = 0;
            goto out;
        }
        if ((r32(r32(0x80060A90u) + 0x100u) >> 28) == 8) {
            w32(sp + 0x58u, 1);
            if (r32(r32(r32(THE_LEVEL) + 0x10u) + 0x2DCu) & 0x800u) w32(sp + 0x5Cu, r32(sp + 0x5Cu) + 0xFFD12000u);
        }
        for (;;) {
            uint32_t x, y, z;
            sp = R[SP];
            x = r32(R[S4]);
            y = r32(R[S4] + 4u);
            z = r32(R[S4] + 8u);
            w32(sp + 0x18u, x);
            w32(sp + 0x1Cu, y);
            w32(sp + 0x20u, z);
            if ((int32_t)r32(GAME + 0x5C) > 0) {
                w32(sp + 0x28u, x - 0x4E20u);
                w32(sp + 0x34u, x + 0x4E20u);
                w32(sp + 0x30u, z - 0x4E20u);
                w32(sp + 0x3Cu, z + 0x4E20u);
                w32(sp + 0x2Cu, y - 0x4E20u);
                w32(sp + 0x38u, y + 0x4E20u);
                R[S3] = 0;
                R[S1] = GAME;
                do {
                    uint32_t piece = r32(R[S1] + 0x390u);
                    if ((r32(piece) & 7u) == 0) {
                        R[S0] = r32(piece + 4u);
                        if ((r32(R[S0] + 0xACu) & 0x10u) && !(r32(R[S0] + 0x100u) & 0x800000u)) {
                            R[A0] = sp + 0x28u;
                            R[A1] = piece + 8u;
                            boxes_touch();
                            if (R[V0]) {
                                R[V0] = R[S0];
                                goto out;
                            }
                        }
                    }
                    R[S3] += 1u;
                    R[S1] += 4u;
                } while ((int32_t)R[S3] < (int32_t)r32(GAME + 0x5C));
            }
            if (r32(sp + 0x58u) != 0 && less(r32(r32(0x80060A90u) + 0x68u), r32(R[S4] + 8u)) && less(r32(sp + 0x5Cu), r32(R[S4] + 4u))) {
                R[S5] += 1u;
                if (!less(R[S5], 0x51)) {
                    R[V0] = 5;
                    goto out;
                }
                goto step;
            }
            R[S3] = 0;
            if ((int32_t)r32(R[S6] + 0x190u) > 0) {
                R[S2] = 0x194;
                R[S1] = R[S6];
                do {
                    if (r32(R[S1] + 0x1D4u) & 4u) {
                        R[A0] = R[S6] + R[S2];
                        R[A1] = 1;
                        R[A2] = 0;
                        DEAD(NO_V0);
                        CALL(800142B4, 3, 80029988);
                        R[S0] = R[V0];
                        R[A0] = R[S0];
                        R[A1] = R[S4];
                        box_touched();
                        if (R[V0]) {
                            uint32_t a0 = r32(R[S0] + 0x14u);
                            sp = R[SP];
                            for (i = 0; i < 6; i++) w32(sp + 0x40u + i * 4u, r32(a0 + i * 4u) << 8);
                            R[A0] = a0;
                            R[A1] = mem_r16(a0 + 0x1Cu);
                            R[A2] = sp + 0x40u;
                            R[A3] = R[S4];
                            w32(sp + 0x10u, R[S7]);
                            w32(sp + 0x14u, 0);
                            DEAD(NO_V0);
                            CALL_OURS(box_swept, 80028ED8, 4, 80029A1C);
                            sp = R[SP];
                            R[FP] = R[V0];
                            if (r32(R[S4]) == r32(sp + 0x18u) && r32(R[S4] + 4u) == r32(sp + 0x1Cu) && r32(R[S4] + 8u) == r32(sp + 0x20u)) {
                                R[V0] = 0;
                                goto out;
                            }
                            R[S5] = 0;
                            goto after;
                        }
                    }
                    R[S2] += 4u;
                    R[S3] += 1u;
                    R[S1] += 4u;
                } while ((int32_t)R[S3] < (int32_t)r32(R[S6] + 0x190u));
            }
        after:
            if (R[S3] == r32(R[S6] + 0x190u)) {
                R[S5] += 1u;
                if (!less(R[S5], 0x29)) {
                    R[V0] = 5;
                    goto out;
                }
            step:
                sp = R[SP];
                w32(R[S4], r32(R[S4]) + r32(R[S7]));
                w32(R[S4] + 4u, r32(R[S4] + 4u) + r32(R[S7] + 4u));
                w32(R[S4] + 8u, r32(R[S4] + 8u) + r32(R[S7] + 8u));
            }
            if (R[FP] != 0) {
                R[V0] = R[FP];
                goto out;
            }
        }
    out:
        SPARE(COMPILED);
        return frame_out(0x88, 0x60, 9);
    }
    default:
        return leave_it(pc);
    }
}

/* One box of the level against the point (a3), going the way a velocity (the fifth argument) says. a0 is the box's node, a1
 * what it holds (the low 16 bits an offset in the node, or a number when bit 0 is set, which also says that this is a leaf),
 * a2 the box (origin then size, in 256ths), the sixth argument the depth. A leaf with nothing in it (0) lets the point
 * through to the far face and leaves it there a little further along: answers 0. A leaf with a number is a solid: the point is
 * taken back to the face it came through (the one it crossed last of the three), the velocity of that axis turned round, and the
 * number answered. A node with an offset is cut in halves along each axis that its depths (at +0x1E, +0x20, +0x22) still allow, and each
 * half the point is in is tried the same way down to the first that answers anything. */
uint32_t box_swept(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, flags, low, t1;
        frame_in(0x70, 0x48, 9);
        sp = R[SP];
        R[S7] = R[A0];
        R[S2] = R[A2];
        R[S5] = R[A3];
        R[S6] = r32(sp + 0x80u);
        R[FP] = r32(sp + 0x84u);
        flags = R[A1];
        low = flags & 0xFFFFu;
        if (!(flags & 1u) && low != 0) {
            t1 = R[S7] + low;
            goto split;
        }
        t1 = low;
        if (t1 == 0) { /* a leaf with nothing in it: the point goes on to the far face */
            uint32_t face[3], t = 0x7FFFFFFFu, k;
            for (k = 0; k < 3; k++) {
                uint32_t v = r32(R[S6] + k * 4u), at = r32(R[S2] + k * 4u);
                face[k] = (int32_t)v > 0 ? at + r32(R[S2] + 12u + k * 4u) : at;
                w32(sp + 0x18u + k * 4u, face[k]);
            }
            for (k = 0; k < 3; k++) {
                uint32_t v = r32(R[S6] + k * 4u);
                if (v != 0) {
                    uint32_t q = divided((face[k] - r32(R[S5] + k * 4u)) << 8, v);
                    if (less(q, t)) t = q;
                }
            }
            t += 0x100u;
            for (k = 0; k < 3; k++) w32(R[S5] + k * 4u, r32(R[S5] + k * 4u) + (uint32_t)((int32_t)(t * r32(R[S6] + k * 4u)) >> 8));
            R[V0] = 0;
            goto out;
        } else { /* a solid: back to the face it entered by */
            uint32_t face[3], t = 0x80000000u, axis = R[T0], k, vx, vy, vz;
            for (k = 0; k < 3; k++) {
                uint32_t v = r32(R[S6] + k * 4u), at = r32(R[S2] + k * 4u);
                face[k] = (int32_t)v >= 0 ? at : at + r32(R[S2] + 12u + k * 4u);
                w32(sp + 0x18u + k * 4u, face[k]);
            }
            vx = r32(R[S6]);
            vy = r32(R[S6] + 4u);
            vz = r32(R[S6] + 8u);
            if (vx != 0) {
                uint32_t q = divided((face[0] - (r32(R[S5]) - vx)) << 8, vx);
                if (less(t, q)) { t = q; axis = 0; }
            }
            if (vz != 0) {
                uint32_t q = divided((face[2] - (r32(R[S5] + 8u) - vz)) << 8, vz), avx = (int32_t)vx < 0 ? 0u - vx : vx, avz = (int32_t)vz < 0 ? 0u - vz : vz;
                if (less(t, q) || less(avx, avz)) { t = q; axis = 2; }
            }
            if (vy != 0) {
                uint32_t q = divided((face[1] - (r32(R[S5] + 4u) - vy)) << 8, vy), avx = (int32_t)vx < 0 ? 0u - vx : vx, avy = (int32_t)vy < 0 ? 0u - vy : vy,
                         avz = (int32_t)vz < 0 ? 0u - vz : vz;
                int take = less(t, q) || (axis == 0 && less(avx, avy)) || (axis == 2 && less(avz, avy));
                if (take) axis = 1;
            }
            /* the axis starts as whatever the caller left in t0, as in the original */
            if (axis <= 2) {
                w32(R[S6] + axis * 4u, 0u - r32(R[S6] + axis * 4u));
                w32(R[S5] + axis * 4u, face[axis]);
            }
            R[V0] = t1;
            goto out;
        }
    split: {
            uint32_t flag[3], k, size[3];
            for (k = 0; k < 3; k++) {
                flag[k] = less(R[FP], (uint32_t)(int32_t)(int16_t)mem_r16(R[S7] + 0x1Eu + k * 2u));
                w32(sp + 0x18u + k * 4u, flag[k]);
                size[k] = flag[k] ? halved(r32(R[S2] + 12u + k * 4u)) : r32(R[S2] + 12u + k * 4u);
                w32(sp + 0x34u + k * 4u, size[k]);
            }
            R[S3] = 0;
            R[S4] = 0;
            for (;;) {
                R[S1] = 0;
                for (;;) {
                    R[S0] = 0;
                    for (;;) {
                        uint32_t a1, a0, v1, a2, a3, t0;
                        sp = R[SP];
                        a1 = r32(R[S2]) + (R[S4] ? r32(sp + 0x34u) : 0);
                        a0 = r32(R[S2] + 4u) + (R[S1] ? r32(sp + 0x38u) : 0);
                        v1 = r32(R[S2] + 8u) + (R[S0] ? r32(sp + 0x3Cu) : 0);
                        w32(sp + 0x28u, a1);
                        w32(sp + 0x2Cu, a0);
                        w32(sp + 0x30u, v1);
                        a2 = r32(R[S5]);
                        a3 = r32(R[S5] + 4u);
                        t0 = r32(R[S5] + 8u);
                        if (less(a1, a2) && less(a0, a3) && less(v1, t0) && !less(a1 + r32(sp + 0x34u), a2) && !less(a0 + r32(sp + 0x38u), a3) &&
                            !less(v1 + r32(sp + 0x3Cu), t0)) {
                            R[A1] = mem_r16(t1 + R[S3] * 2u);
                            R[A0] = R[S7];
                            R[A2] = sp + 0x28u;
                            R[A3] = R[S5];
                            w32(sp + 0x10u, R[S6]);
                            w32(sp + 0x14u, R[FP] + 1u);
                            w32(sp + 0x40u, t1);
                            DEAD(NO_V0);
                            CALL_OURS(box_swept, 80028ED8, 4, 80029660);
                            sp = R[SP];
                            t1 = r32(sp + 0x40u);
                            if (R[V0] != 0) goto out;
                        }
                        R[S0] += 1u;
                        R[S3] += 1u;
                        if (!r32(sp + 0x20u) || !less(R[S0], 2)) break;
                    }
                    sp = R[SP];
                    R[S1] += 1u;
                    if (!r32(sp + 0x1Cu) || !less(R[S1], 2)) break;
                }
                sp = R[SP];
                R[S4] += 1u;
                if (!r32(sp + 0x18u) || !less(R[S4], 2)) break;
            }
            R[V0] = 0;
        }
    out:
        SPARE(COMPILED);
        return frame_out(0x70, 0x48, 9);
    }
    default:
        return leave_it(pc);
    }
}
