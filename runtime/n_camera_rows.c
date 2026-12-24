/* The game's camera works from a table of rows (property 0x309 of the level's entries: one for each square of a grid,
 * which says where its record is) and a list of neighbours (property 0x109) for the square it is in (USA 80022EB4,
 * 80023170). Names are guesses. */
#include "parts.h"
#include "n_object.h"

int read_property(void);
int property_length(void);
uint32_t camera_neighbour(uint32_t pc);
uint32_t camera_square_update(uint32_t pc);
uint32_t camera_square_with_value(uint32_t pc);
uint32_t camera_follow_object(uint32_t pc);
int property_value(void), square_root(void), sine(void), cosine(void);

enum { VIEW = 0x80065C90 /* the camera's variables: +0xCC the record it is in, +0xD4 its level entry, +0xE0 the place */ };

static void ask(uint32_t o, uint32_t key, uint32_t at, uint32_t mode)
{
    uint32_t sp = R[SP];
    R[A0] = o;
    R[A1] = key;
    R[A2] = at;
    R[A3] = 0;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, mode);
    w32(sp + 0x18u, 0);
    w32(sp + 0x1Cu, 0);
    w32(sp + 0x20u, 0);
    read_property();
}

static uint32_t row_count(uint32_t o, uint32_t key, uint32_t at, uint32_t mode)
{
    R[A0] = o;
    R[A1] = key;
    R[A2] = at;
    R[A3] = mode;
    property_length();
    return R[V0];
}

/* Looks for the square a0 (record) a1 (number) among the neighbours listed for the level's entry (two lists: the first row
 * of 0x109 and its last one; elements of four bytes, the first two of which are an index of the kind's record and one of
 * the entry's own). The square is found when its row 0x309 says the same two numbers; the answer is then 1 or 2 (which list)
 * and a2 gets the record's address, the element's second byte, and where along the way it lies; 0 when it is in neither. */
uint32_t camera_neighbour(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp;
        frame_in(0x50, 0x28, 9);
        sp = R[SP];
        w32(sp + 0x50u, R[A0]);
        w32(sp + 0x54u, R[A1]);
        R[FP] = R[A2];
        R[S6] = 0;
        R[S7] = VIEW;
        for (;;) {
            uint32_t at = 0;
            if (R[S6] != 0) at = (row_count(r32(R[S7] + 0xD4u), 0x27F, 0, 2) - 1u) << 8;
            ask(r32(R[S7] + 0xD4u), 0x109, at, 1);
            R[S2] = R[V0];
            if (R[S2] == 0) goto next;
            at = 0;
            if (R[S6] != 0) at = (row_count(r32(R[S7] + 0xD4u), 0x27F, 0, 2) - 1u) << 8;
            R[S3] = row_count(r32(R[S7] + 0xD4u), 0x109, at, 1);
            if ((int32_t)R[S3] <= 0) goto next;
            R[S1] = 0;
            R[S0] = R[S2] + 1u;
            do {
                uint32_t rec, found;
                R[A0] = r32(r32(r32(R[S7] + 0xD4u) + 4u) + 0x10u) + mem_r8(R[S0] + 1u) * 4u + 0x194u;
                R[S5] = R[A0];
                R[A1] = 1;
                R[A2] = 0;
                DEAD(NO_V0);
                CALL(800142B4, 3, 80023290);
                rec = r32(R[V0] + 0x10u);
                R[S4] = r32(R[V0] + (mem_r8(R[S0]) * 3u + r32(rec + 0x184u)) * 4u + 0x10u);
                ask(R[S4], 0x309, 0, 2);
                found = R[V0];
                if (found != 0 && r32(found + 0x14u) == r32(R[SP] + 0x54u)) {
                    uint32_t slot = R[S6];
                    R[S0] += 4u;
                    if (r32(found + 0x10u) == r32(R[SP] + 0x50u)) {
                        R[S0] = slot == 0 ? 1u : 2u;
                        w32(R[FP], r32(R[S5]));
                        w32(R[FP] + 4u, mem_r8(R[S2] + 1u));
                        if (mem_r8(R[S2]) == 1u) {
                            w32(R[FP] + 0xCu, 2u);
                            w32(R[FP] + 8u, 0);
                        } else {
                            w32(R[FP] + 0xCu, 1u);
                            w32(R[FP] + 8u, (row_count(R[S4], 0x27F, 0, 2) - 1u) << 8);
                        }
                        R[V0] = R[S0];
                        SPARE(COMPILED);
                        return frame_out(0x50, 0x28, 9);
                    }
                } else R[S0] += 4u;
                R[S1] += 1u;
                R[S2] += 4u;
            } while ((int32_t)R[S1] < (int32_t)R[S3]);
        next:
            R[S6] += 1u;
            if (!((int32_t)R[S6] < 2)) break;
        }
        R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x50, 0x28, 9);
    }
    default:
        return leave_it(pc);
    }
}

static int32_t divided(int32_t a, int32_t b) { return b ? (int32_t)((int64_t)a / b) : 0; } /* the original stops the program on 0: never seen */

/* The camera's square follows the object whose address is at 8005C640 (its place at +0x60, the turn at +0x6C): from the level
 * entry's row 0x309 (a grid: the sizes of a square at +0, +4, its origin at +0x18, +0x1C, the number of squares across and
 * down at +8, +0xC, which one the camera is in at +0x14 and +0x10) the square the object is over is worked out and kept inside
 * the grid; if it is not the one the camera is in, the camera's square is moved one nearer to it (camera_neighbour) and its
 * record asked for. The game's 800215E8 is then told which. Last, the camera's own place and turn (80065CF0) are the object's
 * (the second turn is half a turn round). With no such object only the call. */
uint32_t camera_square_update(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t o;
        frame_in(0x58, 0x38, 7);
        R[S4] = o = r32(0x8005C640u);
        if (o == 0) {
            R[A0] = r32(VIEW + 0xCCu);
            R[A1] = r32(VIEW + 0xD4u);
            R[A2] = r32(VIEW + 0xE0u);
            R[A3] = 0;
            DEAD(NO_V0);
            CALL(800215E8, 4, 80023148);
            SPARE(COMPILED);
            return frame_out(0x58, 0x38, 7);
        }
        R[S5] = r32(VIEW + 0xCCu);
        R[S6] = r32(VIEW + 0xD4u);
        ask(R[S6], 0x309, 0, 2);
        R[S1] = R[V0];
        {
            uint32_t g = R[S1];
            int32_t row = divided(((int32_t)r32(o + 0x68u) >> 8) - i32(g + 0x1Cu), i32(g + 4u));
            int32_t col, len, quotient;
            if (row < 0) row = 0;
            if (!(row < i32(g + 0xCu))) row = i32(g + 0xCu) - 1;
            R[S2] = (uint32_t)row;
            col = divided(((int32_t)r32(o + 0x60u) >> 8) - i32(g + 0x18u), i32(g));
            if (col < 0) col = 0;
            if (!(col < i32(g + 8u))) col = i32(g + 8u) - 1;
            R[S0] = (uint32_t)col;
            R[S3] = r32(g + 0x14u);
            len = (int32_t)row_count(R[S6], 0x27F, 0, 2);
            quotient = divided(col, len);
            R[S0] = len ? (uint32_t)((int64_t)col % len) : (uint32_t)col;
            if (!((int32_t)R[S2] == (int32_t)R[S3] && quotient == i32(g + 0x10u))) {
                int32_t want = i32(g + 0x10u);
                if ((int32_t)R[S3] < (int32_t)R[S2]) R[S2] = R[S3] + 1u;
                else if ((int32_t)R[S2] < (int32_t)R[S3]) R[S2] = R[S3] - 1u;
                if (want < quotient) quotient = want + 1;
                else if (quotient < want) quotient = want - 1;
                R[A0] = (uint32_t)quotient;
                R[A1] = R[S2];
                R[A2] = R[SP] + 0x28u;
                DEAD(NO_V0);
                CALL_OURS(camera_neighbour, 80023170, 3, 80023084);
                R[A0] = R[SP] + 0x28u;
                R[A1] = 1;
                R[A2] = 0;
                DEAD(NO_V0);
                CALL(800142B4, 3, 80023094);
                R[S5] = R[V0];
                R[S6] = r32(R[S5] + (r32(R[SP] + 0x2Cu) * 3u + r32(r32(R[S5] + 0x10u) + 0x184u)) * 4u + 0x10u);
            }
        }
        R[A0] = R[S5];
        R[A1] = R[S6];
        R[A2] = R[S0] << 8;
        R[A3] = 0;
        DEAD(NO_V0);
        CALL(800215E8, 4, 800230D0);
        o = R[S4];
        w32(0x80065CF0u, r32(o + 0x60u));
        w32(0x80065CF4u, r32(o + 0x64u));
        w32(0x80065CF8u, r32(o + 0x68u));
        w32(0x80065CFCu, r32(o + 0x6Cu) & 0xFFFu);
        R[V0] = (r32(o + 0x70u) + 0x800u) & 0xFFFu;
        w32(0x80065D00u, R[V0]);
        w32(0x80065DA4u, R[V0]);
        w32(0x80065D04u, r32(o + 0x74u) & 0xFFFu);
        SPARE(COMPILED);
        return frame_out(0x58, 0x38, 7);
    }
    default:
        return leave_it(pc);
    }
}

/* The same search as camera_neighbour, but for the square whose record's property 0x29 has the value a0, among the lists that bits
 * of a2 (1: the first row, 2: the last) ask for. The answer block a1 is filled in the same way; v0 is the bit that found it, or 0. */
uint32_t camera_square_with_value(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, at;
        frame_in(0x50, 0x28, 9);
        sp = R[SP];
        R[FP] = 1;
        R[S6] = 0;
        R[S7] = VIEW;
        w32(sp + 0x50u, R[A0]);
        w32(sp + 0x54u, R[A1]);
        w32(sp + 0x58u, R[A2]);
        for (;;) {
            if (r32(sp + 0x58u) & R[FP]) {
                at = R[S6] ? (row_count(r32(R[S7] + 0xD4u), 0x27F, 0, 2) - 1u) << 8 : 0;
                ask(r32(R[S7] + 0xD4u), 0x109, at, 1);
                R[S2] = R[V0];
                if (R[S2] != 0) {
                    at = R[S6] ? (row_count(r32(R[S7] + 0xD4u), 0x27F, 0, 2) - 1u) << 8 : 0;
                    R[S4] = row_count(r32(R[S7] + 0xD4u), 0x109, at, 1);
                    if ((int32_t)R[S4] > 0) {
                        R[S1] = 0;
                        R[S0] = R[S2] + 1u;
                        do {
                            R[S5] = r32(r32(r32(R[S7] + 0xD4u) + 4u) + 0x10u) + mem_r8(R[S0] + 1u) * 4u + 0x194u;
                            R[A0] = R[S5];
                            R[A1] = 1;
                            R[A2] = 0;
                            DEAD(NO_V0);
                            CALL(800142B4, 3, 80023CA0);
                            sp = R[SP];
                            R[S3] = r32(R[V0] + (mem_r8(R[S0]) * 3u + r32(r32(R[V0] + 0x10u) + 0x184u)) * 4u + 0x10u);
                            R[A0] = R[S3];
                            R[A1] = 0x29;
                            R[A2] = 0;
                            R[A3] = 0;
                            w32(sp + 0x10u, 0);
                            w32(sp + 0x14u, 2u);
                            w32(sp + 0x18u, 0);
                            property_value();
                            if (R[V0] == r32(sp + 0x50u)) {
                                uint32_t out = r32(sp + 0x54u);
                                w32(out, r32(R[S5]));
                                w32(out + 4u, mem_r8(R[S2] + 1u));
                                if (mem_r8(R[S2]) == 1u) {
                                    w32(out + 0xCu, 2u);
                                    w32(out + 8u, 0);
                                } else {
                                    w32(r32(sp + 0x54u) + 0xCu, 1u);
                                    w32(r32(sp + 0x54u) + 8u, (row_count(R[S3], 0x27F, 0, 2) - 1u) << 8);
                                }
                                R[V0] = R[FP];
                                SPARE(COMPILED);
                                return frame_out(0x50, 0x28, 9);
                            }
                            R[S0] += 4u;
                            R[S1] += 1u;
                            R[S2] += 4u;
                        } while ((int32_t)R[S1] < (int32_t)R[S4]);
                    }
                }
            }
            R[S6] += 1u;
            R[FP] = 2;
            if (!((int32_t)R[S6] < 2)) break;
        }
        R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x50, 0x28, 9);
    }
    default:
        return leave_it(pc);
    }
}

/* Whether a thing at a1/a0 is near enough (the distance over the ground, in 256ths, under 0x12C000) to be taken to a square at
 * once: if it is, the square with value 8 is looked for in all three ways (a2 = 3), the game is told with its own 80024E80,
 * 8002513C and 800233DC; otherwise (or when none is found) 800247DC does what the far case does. */
uint32_t camera_goes_near(uint32_t pc)
{
    switch (pc) {
    case 0: {
        int32_t x, z;
        frame_in(0x20, 0x10, 3);
        R[S1] = R[A0];
        R[S2] = R[A1];
        x = -(int32_t)r32(R[S1] + 8u) >> 8;
        z = -(int32_t)r32(R[S1]) >> 8;
        R[A0] = (uint32_t)x * (uint32_t)x + (uint32_t)z * (uint32_t)z;
        square_root();
        if (!((int32_t)0x12C000 < (int32_t)(R[V0] << 8))) {
            R[S0] = 0x8005C76Cu;
            R[A0] = 8;
            R[A1] = R[S0];
            R[A2] = 3;
            DEAD(NO_V0);
            CALL_OURS(camera_square_with_value, 80023B68, 3, 80023B14);
            if (R[V0] != 0) {
                mem_w8(R[S0] - 0x12Du, 1u);
                R[A0] = R[S1];
                DEAD(NO_V0);
                CALL(80024E80, 1, 80023B28);
                DEAD(NO_V0);
                CALL(8002513C, 0, 80023B30);
                R[A0] = R[S1];
                R[A1] = 1;
                DEAD(NO_V0);
                CALL(800233DC, 2, 80023B3C);
                goto out;
            }
        }
        R[A0] = R[S1];
        R[A1] = R[S2];
        DEAD(NO_V0);
        CALL(800247DC, 2, 80023B50);
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    }
    default:
        return leave_it(pc);
    }
}

/* Is the way clear to the thing a0 (three numbers after a record's number: its place) from the place a1? The entry's record is
 * found (800142B4), the game's 8002616C works out an angle from the two, and 8002697C, given its sine and cosine, says
 * whether the way is clear (answer 1); when it is not, 80028740 is called with where it came to (a2 as it was given). Answer 0 then. */
uint32_t camera_way_clear(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, rec, entry;
        frame_in(0x50, 0x40, 3);
        R[S0] = R[A0];
        R[S1] = R[A1];
        R[S2] = R[A2];
        R[A1] = 1;
        R[A2] = 0;
        DEAD(NO_V0);
        CALL(800142B4, 3, 80023DE8);
        sp = R[SP];
        entry = R[V0];
        w32(sp + 0x20u, entry);
        rec = r32(entry + 0x10u);
        w32(sp + 0x24u, r32(entry + (r32(R[S0] + 4u) * 3u + r32(rec + 0x184u)) * 4u + 0x10u));
        w32(sp + 0x28u, r32(R[S0] + 8u));
        w32(sp + 0x2Cu, r32(R[S0] + 0xCu));
        R[A0] = sp + 0x20u;
        R[A1] = R[S1];
        R[A2] = sp + 0x30u;
        R[A3] = sp + 0x34u;
        w32(sp + 0x10u, sp + 0x38u);
        DEAD(NO_V0);
        CALL(8002616C, 4, 80023E40);
        sp = R[SP];
        R[A0] = r32(sp + 0x38u);
        cosine();
        R[S0] = R[V0];
        R[A0] = r32(sp + 0x38u);
        sine();
        R[A0] = sp + 0x20u;
        R[A1] = R[S1];
        R[A2] = r32(sp + 0x30u);
        R[A3] = R[S0];
        w32(sp + 0x10u, R[V0]);
        w32(sp + 0x14u, 4u);
        w32(sp + 0x18u, sp + 0x3Cu);
        DEAD(NO_V0);
        CALL(8002697C, 4, 80023E80);
        if (R[V0] != 0) {
            R[V0] = 1;
            SPARE(COMPILED);
            return frame_out(0x50, 0x40, 3);
        }
        sp = R[SP];
        R[A0] = r32(sp + 0x24u);
        R[A1] = r32(sp + 0x3Cu);
        R[A2] = R[S2];
        R[A3] = 0;
        w32(sp + 0x10u, 0);
        DEAD(NO_V0);
        CALL(80028740, 4, 80023EA0);
        R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x50, 0x40, 3);
    }
    default:
        return leave_it(pc);
    }
}

/* The camera's square and the hero: the object the camera follows (8005C640) is compared with the way the hero faces (what 80028740
 * says is the angle at +0x28) and, by how far to one side (the difference of the products of the offset and sine and
 * cosine, over 16) it is: past 0xE5E20 the square on one side is moved to (80026464, 80025CE8), under 0xE1000 the one on the other,
 * between those the square stays; then 800215E8 is told and the camera's place and turn are the object's, as in
 * camera_square_update. With no object, only the call. */
uint32_t camera_follow_object(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, hero, o, toward;
        frame_in(0x98, 0x80, 5);
        sp = R[SP];
        R[S2] = o = r32(0x8005C640u);
        if (o == 0) {
            R[A0] = r32(VIEW + 0xCCu);
            R[A1] = r32(VIEW + 0xD4u);
            R[A2] = r32(VIEW + 0xE0u);
            R[A3] = 0;
            DEAD(NO_V0);
            CALL(800215E8, 4, 80023F00);
            SPARE(COMPILED);
            return frame_out(0x98, 0x80, 5);
        }
        hero = r32(HERO);
        w32(sp + 0x70u, r32(hero + 0x60u));
        w32(sp + 0x74u, r32(hero + 0x64u));
        w32(sp + 0x40u, r32(VIEW + 0xCCu));
        w32(sp + 0x44u, r32(VIEW + 0xD4u));
        w32(sp + 0x48u, r32(VIEW + 0xE0u));
        w32(sp + 0x78u, r32(hero + 0x68u));
        R[A0] = r32(VIEW + 0xD4u);
        R[A1] = r32(VIEW + 0xE0u);
        R[A2] = sp + 0x18u;
        R[A3] = 0;
        w32(sp + 0x10u, 0);
        DEAD(NO_V0);
        CALL(80028740, 4, 80023F64);
        sp = R[SP];
        R[S1] = 0u - r32(sp + 0x28u);
        R[A0] = R[S1];
        sine();
        R[S0] = R[V0];
        R[A0] = R[S1];
        cosine();
        {
            int32_t across = (int32_t)(((int32_t)(r32(sp + 0x70u) - r32(sp + 0x18u)) >> 8) * (int32_t)R[S0]);
            int32_t along = (int32_t)(((int32_t)(r32(sp + 0x78u) - r32(sp + 0x20u)) >> 8) * (int32_t)R[V0]);
            int32_t v = (across >> 4) - (along >> 4);
            R[S4] = 0xE1000u;
            R[S3] = 0xE5E20u;
            toward = v > (int32_t)R[S3] ? 1u : v < (int32_t)R[S4] ? 0xFFFFFFFFu : 0u;
        }
        if ((int32_t)toward > 0) {
            R[S0] = sp + 0x40u;
            R[A0] = R[S0];
            R[A1] = sp + 0x70u;
            R[A2] = R[S3];
            R[A3] = 0;
            w32(sp + 0x10u, R[S1]);
            w32(sp + 0x14u, 1u);
            DEAD(NO_V0);
            CALL(80026464, 4, 80024018);
            sp = R[SP];
            R[A0] = R[S0];
            R[A1] = R[V0];
            R[A2] = sp + 0x60u;
            R[A3] = 0x100u;
            DEAD(NO_V0);
            CALL(80025CE8, 4, 8002402C);
            sp = R[SP];
            R[A0] = r32(sp + 0x60u);
            R[A1] = r32(sp + 0x64u);
            R[A2] = r32(sp + 0x68u);
        } else if ((int32_t)toward < 0) {
            R[S0] = sp + 0x40u;
            R[A0] = R[S0];
            R[A1] = sp + 0x70u;
            R[A2] = R[S4];
            R[A3] = 1;
            w32(sp + 0x10u, R[S1]);
            w32(sp + 0x14u, 1u);
            DEAD(NO_V0);
            CALL(80026464, 4, 8002406C);
            sp = R[SP];
            R[A0] = R[S0];
            R[A1] = R[V0];
            R[A2] = sp + 0x60u;
            R[A3] = 0x100u;
            DEAD(NO_V0);
            CALL(80025CE8, 4, 80024080);
            sp = R[SP];
            R[A0] = r32(sp + 0x60u);
            R[A1] = r32(sp + 0x64u);
            R[A2] = r32(sp + 0x68u);
        } else {
            R[A0] = r32(VIEW + 0xCCu);
            R[A1] = r32(VIEW + 0xD4u);
            R[A2] = r32(VIEW + 0xE0u);
        }
        R[A3] = 0;
        DEAD(NO_V0);
        CALL(800215E8, 4, 800240AC);
        o = R[S2];
        w32(0x80065CF0u, r32(o + 0x60u));
        w32(0x80065CF4u, r32(o + 0x64u));
        w32(0x80065CF8u, r32(o + 0x68u));
        w32(0x80065CFCu, r32(o + 0x6Cu) & 0xFFFu);
        w32(0x80065D00u, (r32(o + 0x70u) + 0x800u) & 0xFFFu);
        R[V0] = r32(o + 0x74u) & 0xFFFu;
        w32(0x80065D04u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x98, 0x80, 5);
    }
    default:
        return leave_it(pc);
    }
}
