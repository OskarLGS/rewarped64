/* How high a piece of the level is where a box is (USA 8002B9A4). A piece is a record whose first word's low three bits say what
 * it is: 0 a flat slab (two heights and a box of ground), 1 a box with six sides each four corners of a face with a slope
 * (the lookups are the game's: 8003F520 turns its eight corners, 8003116C asks whether a point is inside a four-cornered plan,
 * 80030F88 the height of the face there), any other nothing. Names are guesses. */
#include "parts.h"
#include "n_object.h"

enum { NOTHING = 0xC4653601u, FACES = 0x8005C824u };

static int less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }

/* a0 the piece, a1 the box asked about (six numbers), a2 whether the top is wanted (else the bottom), a3 whether the box's own
 * height has to be kept, and three more on the stack: the least and the most allowed (NOTHING for no limit) and a place for
 * where the lowest corner of the face is. Answers a height, or NOTHING. */
uint32_t piece_top_found(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, t0, s7, top, keep, t4, t5, t6, kind, margin, v, i;
        frame_in(0x120, 0xF8, 9);
        sp = R[SP];
        t0 = R[A0];
        top = R[A2];
        keep = R[A3];
        w32(sp + 0x128u, top);
        w32(sp + 0x12Cu, keep);
        t5 = r32(sp + 0x130u);
        t6 = r32(sp + 0x134u);
        t4 = r32(sp + 0x138u);
        kind = r32(t0) & 7u;
        R[S7] = s7 = R[A1];
        if (kind == 0) {
            margin = r32(r32(r32(0x80060A90u) + 8u) + 0x4Cu) & 1u ? r32(r32(t0 + 4u) + 0x128u) : 0;
            if (keep && (less(r32(t0 + 0x18u), r32(s7 + 4u)) || less(r32(s7 + 0x10u), r32(t0 + 0xCu)))) goto fail;
            if (top) {
                if (t5 != NOTHING && less(r32(t0 + 0x18u), t5)) goto fail;
                if (t6 != NOTHING && less(t6, r32(t0 + 0x18u))) goto fail;
            } else {
                if (t5 != NOTHING && less(t5, r32(t0 + 0xCu))) goto fail;
                if (t6 != NOTHING && less(r32(t0 + 0xCu), t6)) goto fail;
            }
            if (less(r32(s7 + 0xCu) - margin, r32(t0 + 8u))) goto fail;
            if (less(r32(t0 + 0x14u), r32(s7) + margin)) goto fail;
            if (less(r32(s7 + 0x14u) - margin, r32(t0 + 0x10u))) goto fail;
            if (less(r32(t0 + 0x1Cu), r32(s7 + 8u) + margin)) goto fail;
            R[V0] = top ? r32(t0 + 0x18u) : r32(t0 + 0xCu);
            goto out;
        }
        if (kind != 1) goto fail;
        if (keep && (less(r32(t0 + 0x3Cu), r32(s7 + 4u)) || less(r32(s7 + 0x10u), r32(t0 + 0x30u)))) goto fail;
        if (top) {
            if (t5 != NOTHING && less(r32(t0 + 0x3Cu), t5)) goto fail;
            if (t6 != NOTHING && less(t6, r32(t0 + 0x30u))) goto fail;
        } else {
            if (t5 != NOTHING && less(t5, r32(t0 + 0x30u))) goto fail;
            if (t6 != NOTHING && less(r32(t0 + 0x3Cu), t6)) goto fail;
        }
        if (less(r32(s7 + 0xCu), r32(t0 + 0x2Cu)) || less(r32(t0 + 0x38u), r32(s7)) || less(r32(s7 + 0x14u), r32(t0 + 0x34u)) ||
            less(r32(t0 + 0x40u), r32(s7 + 8u)))
            goto fail;
        {   /* the eight corners of the piece's box */
            uint32_t x0 = r32(t0 + 8u), y0 = r32(t0 + 0xCu), z0 = r32(t0 + 0x10u), x1 = r32(t0 + 0x14u), y1 = r32(t0 + 0x18u), z1 = r32(t0 + 0x1Cu);
            w32(sp + 0x18u, x0); w32(sp + 0x1Cu, y0); w32(sp + 0x20u, z0);
            w32(sp + 0x24u, x0); w32(sp + 0x28u, y1); w32(sp + 0x2Cu, z0);
            w32(sp + 0x30u, x1); w32(sp + 0x34u, y1); w32(sp + 0x38u, z0);
            w32(sp + 0x3Cu, x1); w32(sp + 0x40u, y0); w32(sp + 0x44u, z0);
            w32(sp + 0x48u, x0); w32(sp + 0x4Cu, y0); w32(sp + 0x50u, z1);
            w32(sp + 0x54u, x0); w32(sp + 0x58u, y1); w32(sp + 0x5Cu, z1);
            w32(sp + 0x60u, x1); w32(sp + 0x64u, y1); w32(sp + 0x68u, z1);
            w32(sp + 0x6Cu, x1); w32(sp + 0x70u, y0); w32(sp + 0x74u, z1);
        }
        R[S2] = 0;
        R[FP] = sp + 0x18u;
        R[S6] = sp + 0x78u;
        w32(sp + 0xE0u, sp + 0xB8u);
        R[S5] = NOTHING;
        w32(sp + 0x10u, 8);
        w32(sp + 0x14u, 7);
        R[A0] = sp + 0x18u;
        R[A1] = sp + 0x18u;
        R[A2] = r32(r32(t0 + 4u) + 8u);
        R[A3] = t0 + 0x20u;
        w32(sp + 0xE8u, t4);
        w32(sp + 0xECu, t5);
        w32(sp + 0xF0u, t6);
        DEAD(NO_V0);
        CALL(8003F520, 4, 8002BD70);
        R[S0] = FACES;
        for (;;) {
            uint32_t p[4], area, mid_x, mid_z;
            sp = R[SP];
            s7 = R[S7];
            top = r32(sp + 0x128u);
            keep = r32(sp + 0x12Cu);
            t4 = r32(sp + 0xE8u);
            t5 = r32(sp + 0xECu);
            t6 = r32(sp + 0xF0u);
            for (i = 0; i < 4; i++) {
                p[i] = R[FP] + r32(R[S0]) * 12u;
                R[S0] += 4u;
                w32(sp + 0x78u + i * 4u, p[i]);
            }
            area = (uint32_t)(((int32_t)(r32(p[1] + 8u) - r32(p[0] + 8u)) >> 7) * ((int32_t)(r32(p[2]) - r32(p[0])) >> 7)) -
                   (uint32_t)(((int32_t)(r32(p[1]) - r32(p[0])) >> 7) * ((int32_t)(r32(p[2] + 8u) - r32(p[0] + 8u)) >> 7));
            if (top ? (int32_t)area >= 0 : (int32_t)area <= 0) goto next;
            R[S3] = (uint32_t)((int32_t)(r32(p[0]) + r32(p[1]) + r32(p[2]) + r32(p[3])) >> 2);
            R[S4] = (uint32_t)((int32_t)(r32(p[0] + 8u) + r32(p[1] + 8u) + r32(p[2] + 8u) + r32(p[3] + 8u)) >> 2);
            for (i = 0; i < 4; i++) {
                w32(sp + 0xB8u + i * 8u, (uint32_t)((int32_t)(r32(p[i]) - R[S3]) >> 7));
                w32(sp + 0xBCu + i * 8u, (uint32_t)((int32_t)(r32(p[i] + 8u) - R[S4]) >> 7));
            }
            w32(sp + 0xD8u, (uint32_t)((int32_t)(((uint32_t)((int32_t)(r32(s7) + r32(s7 + 0xCu)) >> 1)) - R[S3]) >> 7));
            w32(sp + 0xDCu, (uint32_t)((int32_t)(((uint32_t)((int32_t)(r32(s7 + 8u) + r32(s7 + 0x14u)) >> 1)) - R[S4]) >> 7));
            R[A0] = sp + 0xD8u;
            R[A1] = r32(sp + 0xE0u);
            w32(sp + 0xE8u, t4);
            w32(sp + 0xECu, t5);
            w32(sp + 0xF0u, t6);
            DEAD(NO_V0);
            CALL(8003116C, 2, 8002BF48);
            if (R[V0] == 0) goto next;
            sp = R[SP];
            t4 = r32(sp + 0xE8u);
            t5 = r32(sp + 0xECu);
            t6 = r32(sp + 0xF0u);
            R[S1] = (uint32_t)((int32_t)(r32(r32(sp + 0x78u) + 4u) + r32(r32(sp + 0x7Cu) + 4u) + r32(r32(sp + 0x80u) + 4u) + r32(r32(sp + 0x84u) + 4u)) >> 2);
            for (i = 0; i < 4; i++) {
                w32(sp + 0x88u + i * 12u, r32(sp + 0xB8u + i * 8u));
                w32(sp + 0x90u + i * 12u, r32(sp + 0xBCu + i * 8u));
                w32(sp + 0x8Cu + i * 12u, (uint32_t)((int32_t)(r32(r32(sp + 0x78u + i * 4u) + 4u) - R[S1]) >> 7));
            }
            R[A0] = r32(sp + 0xD8u);
            R[A1] = r32(sp + 0xDCu);
            R[A2] = sp + 0x88u;
            w32(sp + 0xE8u, t4);
            w32(sp + 0xECu, t5);
            w32(sp + 0xF0u, t6);
            DEAD(NO_V0);
            CALL(80030F88, 3, 8002BFF8);
            sp = R[SP];
            s7 = R[S7];
            keep = r32(sp + 0x12Cu);
            top = r32(sp + 0x128u);
            t4 = r32(sp + 0xE8u);
            t5 = r32(sp + 0xECu);
            t6 = r32(sp + 0xF0u);
            v = R[V0];
            if (v == NOTHING) goto next;
            v = (v << 7) + R[S1];
            if (keep && (less(r32(s7 + 0x10u), v) || less(v, r32(s7 + 4u)))) goto fail;
            if (top) {
                uint32_t lowest, who, y, a, b, c, k;
                if (t5 != NOTHING && less(v, t5)) goto fail;
                if (t6 != NOTHING && less(t6, v)) goto fail;
                if (t4 != 0) {
                    p[0] = r32(sp + 0x78u); p[1] = r32(sp + 0x7Cu); p[2] = r32(sp + 0x80u); p[3] = r32(sp + 0x84u);
                    lowest = r32(p[0] + 4u);
                    who = 0;
                    for (k = 1; k < 4; k++) {
                        y = r32(p[k] + 4u);
                        if (less(y, lowest)) { lowest = y; who = k; }
                    }
                    w32(t4 + 4u, lowest - R[S1]);
                    a = p[who];
                    b = p[(who + 1) & 3u];
                    c = p[(who - 1) & 3u];
                    if (r32(b + 4u) == lowest) {
                        if (r32(c + 4u) == lowest) { w32(t4, 0); w32(t4 + 8u, 0); goto done; }
                        mid_x = (uint32_t)((int32_t)(r32(a) + r32(b)) >> 1);
                        mid_z = (uint32_t)((int32_t)(r32(a + 8u) + r32(b + 8u)) >> 1);
                    } else if (r32(c + 4u) == lowest) {
                        mid_x = (uint32_t)((int32_t)(r32(a) + r32(c)) >> 1);
                        mid_z = (uint32_t)((int32_t)(r32(a + 8u) + r32(c + 8u)) >> 1);
                    } else {
                        mid_x = r32(a);
                        mid_z = r32(a + 8u);
                    }
                    w32(t4, mid_x - R[S3]);
                    w32(t4 + 8u, mid_z - R[S4]);
                }
            } else {
                if (t5 != NOTHING && less(t5, v)) goto fail;
                if (t6 != NOTHING && less(v, t6)) goto fail;
            }
        done:
            R[V0] = v;
            goto out;
        next:
            R[S2] += 1u;
            if (!less(R[S2], 6)) break;
        }
    fail:
        R[V0] = NOTHING;
    out:
        SPARE(COMPILED);
        return frame_out(0x120, 0xF8, 9);
    }
    default:
        return leave_it(pc);
    }
}
