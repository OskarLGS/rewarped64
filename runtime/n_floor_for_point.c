/* What an object stands on at a point (USA 80029E40): the same search as the one that answers the piece under a point
 * (n_object_helpers.c, surface_under) but for an object that can be put down on things (bit 0x04000000 of its record's +0xAC),
 * and with the answer handed to 80029B10 for the object's own record. Names are guesses. */
#include "parts.h"
#include "n_object.h"

int box_touched(void);

enum { THE_LEVEL = 0x80065D5C, NOTHING = 0xC4653601u };

static int less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
static uint32_t halved_of(uint32_t v) { return (uint32_t)((int32_t)(v + (v >> 31)) >> 1); }

/* a0 the object, a1 the point (x, y, z: the second is lowered or raised to the height found). The level's boxes (its entries from
 * +0x194, those with bit 4 set at +0x1D4) are asked in turn whether the point is in one, and the first that has it is asked for
 * the piece of its tree (8003C990, with the box's own six numbers in 256ths on the stack) the point is in; if there is none, the
 * boxes are asked again. Then the touchable things (GAME + 0x5C of them) whose record has 0x20000 and not 0x40000000 in +0xAC, and
 * whose box (the piece's own, or at +0x2C for kind 1) is within 0x88B8 of the point along x and z, are tried: one whose top is
 * not below the point and bottom not above it, and which the point started at or above the middle of, is taken at once; others
 * are kept when higher than the best so far and the point did not start above their middle. The best is taken when there is
 * no piece, or when it is no lower than the point is now. Answers the piece or the object found, or 0 (and tells 80029B10
 * which). */
uint32_t floor_for_point(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, obj, a0, a1, a2, a3, x, y, z, i, n;
        frame_in(0x68, 0x40, 9);
        sp = R[SP];
        obj = R[A0];
        R[S6] = R[A1];
        R[S7] = NOTHING;
        R[S5] = 0;
        w32(sp + 0x68u, obj);
        w32(sp + 0x38u, 0);
        R[FP] = 0;
        if (!(r32(obj + 0xACu) & 0x04000000u)) {
            R[V0] = 0;
            goto out;
        }
        R[S4] = r32(r32(THE_LEVEL) + 0x10u);
        w32(sp + 0x28u, r32(R[S6]));
        w32(sp + 0x2Cu, r32(R[S6] + 4u));
        w32(sp + 0x30u, r32(R[S6] + 8u));
    again:
        R[S3] = 0;
        if ((int32_t)r32(R[S4] + 0x190u) > 0) {
            R[S2] = 0x194;
            R[S1] = R[S4];
            do {
                if (r32(R[S1] + 0x1D4u) & 4u) {
                    R[A0] = R[S4] + R[S2];
                    R[A1] = 1;
                    R[A2] = 0;
                    DEAD(NO_V0);
                    CALL(800142B4, 3, 80029F14);
                    R[S0] = R[V0];
                    R[A0] = R[S0];
                    R[A1] = R[S6];
                    box_touched();
                    R[A2] = 1;
                    if (R[V0]) {
                        sp = R[SP];
                        a0 = r32(R[S0] + 0x14u);
                        for (i = 0; i < 6; i++) w32(sp + 0x10u + i * 4u, r32(a0 + i * 4u) << 8);
                        R[A0] = a0;
                        R[A1] = R[S6];
                        DEAD(NO_V0);
                        CALL(8003C990, 3, 80029FC8);
                        R[S5] = R[V0];
                        goto searched;
                    }
                }
                R[S2] += 4u;
                R[S3] += 1u;
                R[S1] += 4u;
            } while ((int32_t)R[S3] < (int32_t)r32(R[S4] + 0x190u));
        }
    searched:
        if (R[S3] != r32(R[S4] + 0x190u)) {
            if (R[S5] == 0) goto again;
        } else
            R[S5] = 0;
        sp = R[SP];
        n = r32(GAME + 0x5C);
        if ((int32_t)n > 0) {
            R[S3] = 0;
            x = r32(sp + 0x28u);
            y = r32(sp + 0x2Cu);
            z = r32(sp + 0x30u);
            for (;;) {
                uint32_t piece = r32(GAME + 0x390u + R[S3] * 4u), lowest, mid, nearer;
                a3 = r32(piece + 4u);
                if ((r32(a3 + 0xACu) & 0x40020000u) != 0x00020000u) goto next;
                a1 = piece + ((r32(piece) & 7u) == 1 ? 0x2Cu : 8u);
                a2 = r32(a1 + 0x10u);
                if (less(x, r32(a1) - 0x88B8u) || less(r32(a1 + 0xCu) + 0x88B8u, x) || less(z, r32(a1 + 8u) - 0x88B8u) || less(r32(a1 + 0x14u) + 0x88B8u, z))
                    goto next;
                a0 = r32(R[S6] + 4u);
                nearer = less(R[S7], a2);
                if (!less(a2, a0)) {
                    lowest = r32(a1 + 4u);
                    if (!less(a0, lowest)) {
                        mid = halved_of(a2 + lowest);
                        if (!less(y, mid)) { /* the point is in it, from above: that one */
                            R[S5] = a3;
                            w32(R[S6] + 4u, a2);
                            w32(sp + 0x38u, 1);
                            goto settled;
                        }
                    }
                }
                if (!nearer) goto next;
                if (less(y, halved_of(a2 + r32(a1 + 4u)))) goto next;
                R[FP] = a3;
                R[S7] = a2;
            next:
                R[S3] += 1u;
                if (!less(R[S3], n)) break;
            }
            if (R[FP] != 0 && (R[S5] == 0 || !less(R[S7], r32(R[S6] + 4u)))) {
                w32(R[S6] + 4u, R[S7]);
                R[S5] = R[FP];
                w32(sp + 0x38u, 1);
            }
        }
    settled:
        sp = R[SP];
        obj = r32(sp + 0x68u);
        if (R[S5] != 0) {
            if (r32(sp + 0x38u) != 0) {
                R[A1] = 0xFFFFFFFFu;
                R[A0] = r32(obj + 0x44u);
                R[A2] = r32(R[S5] + 0x118u);
            } else {
                R[A1] = (R[S5] & 0x3C00u) >> 10;
                R[A0] = r32(obj + 0x44u);
                R[A2] = 0xFFFFFFFFu;
            }
        } else {
            R[A0] = r32(obj + 0x44u);
            R[A2] = r32(r32(r32(R[A0] + 0x18u) + 0x10u) + 0x2CCu);
            R[A1] = 0xFFFFFFFFu;
            if (R[A2] == 0) {
                R[A1] = 0;
                R[A2] = 0xFFFFFFFFu;
            }
        }
        DEAD(NO_V0);
        CALL(80029B10, 3, 8002A1F8);
        R[V0] = R[S5];
    out:
        SPARE(COMPILED);
        return frame_out(0x68, 0x40, 9);
    }
    default:
        return leave_it(pc);
    }
}

uint32_t scale_from_digit_set(uint32_t pc);

/* An object put down along one axis (USA 8002A22C): a0 the object, a1 the point (x, y, z) taken as it is, raised by 0x61A8 in y, a2
 * which way (bit 1 along y, bit 2 along z, bit 4 the same for the object's own parent at +0x44 too; the low two bits also go
 * to the piece lookup) and a3 a number the answer takes along. The same search as `floor_for_point` finds the piece of the level
 * under the point; then every touchable thing but the object itself (and those whose +0x138 is 0xFFFF) is tried, its box (at
 * +8 or, for kind 1, +0x2C) along the other two axes round the point: one the point is inside is taken at once, and the point is
 * moved to its near face; of the others the one nearest above (below) is kept. The answer is the piece, the object found or 0
 * and 80029BBC is told the number made of it. */
uint32_t put_down_on_piece(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, obj, mode, a0, a1, i, n, x, y, z, top;
        frame_in(0x78, 0x50, 9);
        sp = R[SP];
        obj = R[A0];
        w32(sp + 0x78u, obj);
        w32(sp + 0x80u, R[A2]);
        w32(sp + 0x84u, R[A3]);
        w32(sp + 0x48u, 0);
        R[S7] = NOTHING;
        R[S6] = 0;
        mode = R[A2];
        R[FP] = 0;
        if (!(r32(obj + 0xACu) & 0x04000000u) || ((mode & 4u) && !(r32(r32(obj + 0x44u) + 0xACu) & 0x04000000u))) {
            R[V0] = 0;
            goto out;
        }
        R[S5] = sp + 0x38u;
        w32(sp + 0x38u, r32(R[A1]));
        w32(sp + 0x3Cu, r32(R[A1] + 4u));
        w32(sp + 0x40u, r32(R[A1] + 8u));
        w32(sp + 0x3Cu, r32(sp + 0x3Cu) + 0x61A8u);
        R[S3] = r32(r32(THE_LEVEL) + 0x10u);
        w32(sp + 0x28u, r32(sp + 0x38u));
        w32(sp + 0x2Cu, r32(sp + 0x3Cu));
        w32(sp + 0x30u, r32(sp + 0x40u));
    again:
        R[S4] = 0;
        if ((int32_t)r32(R[S3] + 0x190u) > 0) {
            R[S2] = 0x194;
            R[S1] = R[S3];
            do {
                if (r32(R[S1] + 0x1D4u) & 4u) {
                    R[A0] = R[S3] + R[S2];
                    R[A1] = 1;
                    R[A2] = 0;
                    DEAD(NO_V0);
                    CALL(800142B4, 3, 8002A340);
                    R[S0] = R[V0];
                    R[A0] = R[S0];
                    R[A1] = R[S5];
                    box_touched();
                    if (R[V0]) {
                        sp = R[SP];
                        a0 = r32(R[S0] + 0x14u);
                        for (i = 0; i < 6; i++) w32(sp + 0x10u + i * 4u, r32(a0 + i * 4u) << 8);
                        R[A0] = a0;
                        R[A1] = R[S5];
                        R[A2] = r32(sp + 0x80u) & 3u;
                        DEAD(NO_V0);
                        CALL(8003C990, 3, 8002A3F4);
                        R[S6] = R[V0];
                        goto searched;
                    }
                }
                R[S2] += 4u;
                R[S4] += 1u;
                R[S1] += 4u;
            } while ((int32_t)R[S4] < (int32_t)r32(R[S3] + 0x190u));
        }
    searched:
        if (R[S4] != r32(R[S3] + 0x190u)) {
            if (R[S6] == 0) goto again;
        } else
            R[S6] = 0;
        sp = R[SP];
        n = r32(GAME + 0x5C);
        if ((int32_t)n > 0) {
            x = r32(sp + 0x28u);
            z = r32(sp + 0x30u);
            y = r32(sp + 0x2Cu);
            mode = r32(sp + 0x80u);
            R[S4] = 0;
            for (;;) {
                uint32_t piece = r32(GAME + 0x390u + R[S4] * 4u), rec, box, nearer;
                rec = r32(piece + 4u);
                if (rec == r32(sp + 0x78u) || r32(rec + 0x138u) == 0xFFFFu) goto next;
                box = piece + ((r32(piece) & 7u) == 1 ? 0x2Cu : 8u);
                if (mode & 1u) {
                    top = r32(box + 0x10u);
                    if (less(x, r32(box)) || less(r32(box + 0xCu), x) || less(z, r32(box + 8u)) || less(r32(box + 0x14u), z)) goto next;
                    a0 = r32(R[S5] + 4u);
                    nearer = less(R[S7], top);
                    if (!less(top, a0)) {
                        a1 = r32(box + 4u);
                        if (!less(a0, a1)) {
                            R[S6] = rec;
                            w32(R[S5] + 4u, a1);
                            w32(sp + 0x48u, 1);
                            goto settled;
                        }
                    }
                    if (!nearer || less(y, top)) goto next;
                    R[FP] = rec;
                    R[S7] = top;
                } else {
                    if (!(mode & 2u)) goto next;
                    top = r32(box + 0x14u);
                    if (less(x, r32(box)) || less(r32(box + 0xCu), x) || less(y, r32(box + 4u)) || less(r32(box + 0x10u), y)) goto next;
                    a0 = r32(R[S5] + 8u);
                    nearer = less(R[S7], top);
                    if (!less(top, a0)) {
                        a1 = r32(box + 8u);
                        if (!less(a0, a1)) {
                            R[S6] = rec;
                            w32(R[S5] + 8u, a1);
                            w32(sp + 0x48u, 1);
                            goto settled;
                        }
                    }
                    if (!nearer || less(z, top)) goto next;
                    R[FP] = rec;
                    R[S7] = top;
                }
            next:
                R[S4] += 1u;
                if (!less(R[S4], n)) break;
            }
            if (R[FP] != 0) {
                if (mode & 1u) {
                    if (R[S6] == 0 || !less(R[S7], r32(R[S5] + 4u))) {
                        R[S6] = R[FP];
                        w32(R[S5] + 4u, R[S7]);
                        w32(sp + 0x48u, 1);
                    }
                } else if (mode & 2u) {
                    if (R[S6] == 0 || !less(R[S7], r32(R[S5] + 8u))) {
                        w32(R[S5] + 8u, R[S7]);
                        R[S6] = R[FP];
                        w32(sp + 0x48u, 1);
                    }
                }
            }
        }
    settled:
        sp = R[SP];
        R[S0] = 0xFFFFFFFFu;
        if (R[S6] != 0) {
            if (r32(sp + 0x48u) != 0) {
                R[S0] = r32(R[S6] + 0x138u);
                if ((int32_t)R[S0] < 0) {
                    R[S0] = 0u - R[S0];
                    w32(sp + 0x84u, 0);
                }
            } else {
                R[S0] = (R[S6] & 0x3F0u) >> 4;
                if (!(R[S0] - 0x30u < 0x10u)) R[S0] = 0xFFFFFFFFu;
            }
        }
        sp = R[SP];
        R[A0] = r32(sp + 0x78u);
        R[A2] = r32(sp + 0x84u);
        R[A1] = R[S0];
        DEAD(NO_V0);
        CALL_OURS(scale_from_digit_set, 80029BBC, 3, 8002A6C8);
        sp = R[SP];
        if (r32(sp + 0x80u) & 4u) {
            R[A0] = r32(r32(sp + 0x78u) + 0x44u);
            R[A2] = r32(sp + 0x84u);
            R[A1] = R[S0];
            DEAD(NO_V0);
            CALL_OURS(scale_from_digit_set, 80029BBC, 3, 8002A6F4);
        }
        R[V0] = R[S6];
    out:
        SPARE(COMPILED);
        return frame_out(0x78, 0x50, 9);
    }
    default:
        return leave_it(pc);
    }
}
