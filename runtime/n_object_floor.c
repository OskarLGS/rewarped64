/* What an object's feet meet in the level's list of touchable pieces (GAME + 0x5C of them, at GAME + 0x390): the highest one
 * it can stand on (USA 8002B4E8) and the ones its box touches (8002B838). Names are guesses. */
#include "parts.h"
#include "n_object.h"

uint32_t object_carry(uint32_t pc);
int boxes_touch(void);

enum { NOTHING = 0xC4653601u }; /* what the routine that finds a height answers when there is none */

/* Does the piece p (a record of the touchable list) count as the floor for the object o, by the long list of bits in their states? */
static int counts_for(uint32_t o, uint32_t p)
{
    uint32_t a0, v;
    if (!(r32(p + 0xACu) & 0x20000u)) return 0;
    if (r32(o + 0x100u) & 0x10u) goto b6bc;
    if (r32(o + 0x108u) != 5) goto b704;
b6bc:
    if (r32(r32(r32(p + 0xCu) + 0x10u) + 4u) != 0x300u) goto b6f0;
    if (!(r32(p + 0xB0u) & 0x412u)) goto b718;
b6f0:
    if (r32(p + 0x100u) & 0x20u) goto b718;
b704:
    if (!(r32(o + 0x100u) & 0x4000u)) goto b72c;
b718:
    if (!(r32(p + 0x100u) & 0x4000u)) return 0;
b72c:
    a0 = r32(o + 0x100u);
    v = a0 & 0x280000u;
    if (v != 0x80000u) return 1;
    if (r32(p + 0xB0u) & v) return 1;
    if (a0 & 8u) return (r32(p + 0x100u) & 0x04000000u) != 0;
    return (r32(p + 0x100u) & 0x80u) != 0;
}

/* a0 the object, a1 where its feet are asked to go, a2 where they are, a3 a record (+0x1020 a box of six numbers is made there,
 * +0x1050 counts something). A box 0x4B00 either side of the place, as high as the object (record +8, +0x40), is given to
 * each piece in turn (8002B9A4, with the top of the way up to 0xF424 over, and more if the move goes up). One that answers a
 * height and passes the tests above is the new best: it is marked (+0xA8 bit 0x4000, and the object remembers it at +8 +0x48),
 * the answer is its height, and the answer so far is kept to be given the next; every piece that answered at all adds 0x1000
 * to the counter. In the end the last that answered is handed to object_carry. Answers the best height, or what the lookup says
 * for nothing. */
uint32_t object_floor_found(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, at, to, buf, box, v;
        frame_in(0x58, 0x30, 9);
        sp = R[SP];
        R[S6] = buf = R[A3];
        R[S5] = R[A0];
        to = R[A1];
        at = R[A2];
        if (r32(GAME + 0x5C) == 0) {
            R[V0] = NOTHING;
            goto out;
        }
        R[FP] = NOTHING;
        w32(sp + 0x20u, NOTHING);
        R[S7] = r32(at + 4u) + 0xF424u;
        v = r32(to + 4u) - r32(at + 4u);
        if ((int32_t)v > 0) R[S7] += v;
        box = buf + 0x1020u;
        R[S4] = box;
        w32(box, r32(at) - 0x4B00u);
        w32(box + 4u, r32(at + 4u));
        w32(box + 8u, r32(at + 8u) - 0x4B00u);
        w32(box + 0xCu, r32(at) + 0x4B00u);
        w32(box + 0x10u, r32(at + 4u) + r32(r32(R[S5] + 8u) + 0x40u));
        w32(box + 0x14u, r32(at + 8u) + 0x4B00u);
        w32(buf + 0x1050u, r32(buf + 0x1050u) + 0x10u);
        R[S3] = 0;
        R[S1] = 0;
        if ((int32_t)r32(GAME + 0x5C) > 0) {
            do {
                R[S2] = r32(GAME + 0x390u + R[S3] * 4u);
                R[S0] = r32(R[S2] + 4u);
                sp = R[SP];
                w32(sp + 0x10u, R[FP]);
                w32(sp + 0x14u, R[S7]);
                w32(sp + 0x18u, r32(R[S0] + 0xACu) & 0x200u ? R[S0] + 0x9Cu : 0);
                R[A0] = R[S2];
                R[A1] = R[S4];
                R[A2] = 1;
                R[A3] = 1;
                w32(sp + 0x28u, GAME);
                DEAD(NO_V0);
                CALL(8002B9A4, 4, 8002B66C);
                if (R[V0] != NOTHING) {
                    sp = R[SP];
                    if (counts_for(R[S5], R[S0])) {
                        w32(R[S0] + 0xA8u, r32(R[S0] + 0xA8u) | 0x4000u);
                        w32(sp + 0x20u, R[V0] + 1u);
                        w32(r32(R[S5] + 8u) + 0x48u, R[S0]);
                        R[FP] = R[V0];
                    }
                    w32(R[S6] + 0x1050u, r32(R[S6] + 0x1050u) + 0x1000u);
                    R[S1] = R[S2];
                }
                R[S3] += 1u;
            } while ((int32_t)R[S3] < (int32_t)r32(GAME + 0x5C));
        }
        if (R[S1] != 0) {
            R[A3] = r32(R[S1]) & 7u ? 0 : R[S1] + 8u;
            R[A0] = R[S5];
            R[A2] = r32(R[S1] + 4u);
            R[A1] = R[S4];
            DEAD(NO_V0);
            CALL_OURS(object_carry, 8001B328, 4, 8002B804);
        }
        R[V0] = r32(R[SP] + 0x20u);
    out:
        SPARE(COMPILED);
        return frame_out(0x58, 0x30, 9);
    }
    default:
        return leave_it(pc);
    }
}

/* a0 the object, a1 where it is (three numbers), a2 a record (+0x1020 a box of six numbers is made there: the place with the
 * corners of the object's own box, record +8 +0x30 to +0x44). Every touchable piece whose box meets it (8003191C, on the piece's
 * +8) is given to object_carry with the piece's +4 and, when its first word has none of the low three bits, its box. Answers 0. */
uint32_t object_meets_pieces(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t o, at, buf, box, b;
        frame_in(0x38, 0x10, 8);
        R[S6] = o = R[A0];
        at = R[A1];
        buf = R[A2];
        R[S7] = GAME;
        R[S5] = box = buf + 0x1020u;
        if (r32(GAME + 0x5C) != 0) {
            b = r32(o + 8u);
            w32(box, r32(at) + r32(b + 0x30u));
            w32(box + 4u, r32(at + 4u));
            w32(box + 8u, r32(at + 8u) + r32(r32(o + 8u) + 0x38u));
            w32(box + 0xCu, r32(at) + r32(r32(o + 8u) + 0x3Cu));
            w32(box + 0x10u, r32(at + 4u) + r32(r32(o + 8u) + 0x40u));
            w32(box + 0x14u, r32(at + 8u) + r32(r32(o + 8u) + 0x44u));
            if ((int32_t)r32(GAME + 0x5C) > 0) {
                R[S2] = 0;
                R[S4] = R[S7];
                do {
                    R[S0] = r32(R[S4] + 0x390u);
                    R[S1] = R[S0] + 8u;
                    R[S3] = r32(R[S0] + 4u);
                    R[A0] = R[S5];
                    R[A1] = R[S1];
                    boxes_touch();
                    if (R[V0]) {
                        R[A3] = r32(R[S0]) & 7u ? 0 : R[S1];
                        R[A0] = R[S6];
                        R[A1] = R[S5];
                        R[A2] = R[S3];
                        DEAD(NO_V0);
                        CALL_OURS(object_carry, 8001B328, 4, 8002B960);
                    }
                    R[S2] += 1u;
                    R[S4] += 4u;
                } while ((int32_t)R[S2] < (int32_t)r32(R[S7] + 0x5C));
            }
        }
        R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x38, 0x10, 8);
    }
    default:
        return leave_it(pc);
    }
}
