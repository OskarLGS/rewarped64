/* Small functions of the object code that sit between the big ones (USA 80026140, 800260B4, 80027E68, 80028484,
 * 80029B10, 80029B5C, 80029BBC, 8002A728, 8002AA14). What each is for is guessed from what it reads and writes; the
 * names say what it does. The ones that call the game's own functions are in parts (parts.h). */
#include "parts.h"
#include "n_object.h"

/* Which of three groups the pad buttons in a0 are in: 4 if any of the ones in 0x3E01, else 1 if the one at 4, else 2 or
 * 0 by the bit at 0x80. */
int button_group(void)
{
    uint32_t b = R[A0];
    SPARE(COMPILED);
    R[V0] = b & 0x3E01 ? 4 : b & 4 ? 1 : (b >> 6) & 2;
    return 1;
}

/* A position along a track (a record: its list at +4, the position at +8, how it goes at +0xC) moved by a1: when it goes
 * forwards (2) the end is the number of keys of the list less one, in 256ths, otherwise 0. The new position goes to *a2;
 * the answer is what could not be moved, or 0. */
uint32_t position_moved(uint32_t pc)
{
    uint32_t s;
    int32_t pos, over;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        s = R[A0];
        R[S1] = R[A2];
        R[S0] = r32(s + 8);
        if (r32(s + 0xC) == 2) {
            R[S0] += R[A1];
            R[A0] = r32(s + 4);
            R[A1] = 0x27F; R[A2] = 0; R[A3] = 2;
            DEAD(NO_V0);
            CALL(80032EDC, 4, 800260F0);
            R[V0] = (R[V0] - 1) << 8;
            over = (int32_t)(R[S0] - R[V0]);
            if (over > 0) { w32(R[S1], R[V0]); R[V0] = (uint32_t)over; goto out; }
            w32(R[S1], R[S0]);
            R[V0] = 0;
        } else {
            pos = (int32_t)(R[S0] - R[A1]);
            if (pos >= 0) { w32(R[S1], (uint32_t)pos); R[V0] = 0; }
            else { w32(R[S1], 0); R[V0] = (uint32_t)-pos; }
        }
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Each of the items queued (a count at 8005C688, items of 16 bytes after it) is run (80027EC0), and the queue is emptied. */
uint32_t queue_run(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = 0x8005C6EC;
        R[S0] = r32(R[S1] - 0x64);
        if ((int32_t)R[S0] > 0)
            do {
                R[A0] = R[S1];
                DEAD(NO_V0);
                CALL(80027EC0, 1, 80027E98);
                R[S0]--;
                R[S1] += 0x10;
            } while ((int32_t)R[S0] > 0);
        w32(0x8005C688, 0);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Asks a function (800284E8, with a0 as its first argument and 0) for four words; if it has them, copies them to a1. */
uint32_t four_words_fetched(uint32_t pc)
{
    uint32_t sp, i;
    switch (pc) {
    case 0:
        frame_in(0x78, 0x70, 1);
        sp = R[SP];
        R[S0] = R[A1];
        R[A1] = R[A0];
        R[A0] = sp + 0x10;
        R[A2] = 0;
        DEAD(NO_V0);
        CALL(800284E8, 3, 800284A8);
        sp = R[SP];
        if (R[V0]) {
            for (i = 0; i < 4; i++) w32(R[S0] + i * 4, r32(sp + 0x10 + i * 4));
            R[V0] = 1;
        } else R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x78, 0x70, 1);
    default:
        return leave_it(pc);
    }
}

/* Sets an object's number at +0x118 (a guess: how far it reaches) when it has the bit 0x04000000 in its flags: a2 + 0x20,
 * or, from a table of the game's, the entry a1 + 0x20. */
int object_reach_set(void)
{
    uint32_t o = R[A0], v;
    SPARE(COMPILED);
    if (!(r32(o + 0xAC) & 0x04000000)) { R[V0] = 0; return 1; }
    v = (int32_t)R[A1] < 0 ? R[A2] + 0x20 : r32(0x8005C7D4 + R[A1] * 4) + 0x20;
    w32(o + 0x118, v);
    R[V0] = v;
    return 1;
}

/* A digit's character (0x30 to 0x3F) as a scale: 4,096 less 20 times a byte of a table of the game's; 0 for any other. */
int scale_of_digit(void)
{
    uint32_t c = R[A0], out = R[A1];
    SPARE(COMPILED | NO_V0);
    w32(out, 0);
    if (c - 0x30 < 0x10) w32(out, 0x1000 - mem_r8(0x8005C814 + c - 0x30) * 20);
    return 1;
}

/* The scale the object a0's name asks for (digit a1) put in its half at +0x22, at once (a2 = 0) or moved towards by the
 * game's function 8001FD08 at the rate 0x100 (a2 set). */
uint32_t scale_from_digit_set(uint32_t pc)
{
    uint32_t sp;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x18, 2);
        sp = R[SP];
        R[S0] = R[A2];
        R[S1] = R[A0] + 0x20;
        R[A0] = R[A1];
        R[A1] = sp + 0x10;
        DEAD(NO_V0);
        CALL(80029B5C, 2, 80029BE0);
        sp = R[SP];
        if (!R[S0]) mem_w16(R[S1] + 2, mem_r16(sp + 0x10));
        else {
            R[A0] = (uint32_t)i16(R[S1] + 2);
            R[A1] = r32(sp + 0x10);
            R[A2] = 0x100;
            DEAD(NO_V0);
            CALL(8001FD08, 3, 80029C04);
            mem_w16(R[S1] + 2, R[V0]);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x28, 0x18, 2);
    default:
        return leave_it(pc);
    }
}

/* An object whose path (+0xF0) has a property 0xF2 that is not 0xFFFF in its low half: that number's digit (bits 4 to 9)
 * is the scale asked for, or none if it is not a digit, and is set at once. */
uint32_t path_scale_applied(uint32_t pc)
{
    uint32_t sp, v;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x20, 1);
        sp = R[SP];
        R[S0] = R[A0];
        R[A0] = r32(R[S0] + 0xF0);
        if (!R[A0]) goto out;
        R[A1] = 0xF2; R[A2] = 0; R[A3] = 0;
        w32(sp + 0x10, 0); w32(sp + 0x14, 2); w32(sp + 0x18, 0);
        DEAD(NO_V0);
        CALL(80032DF8, 4, 8002A764);
        v = R[V0];
        if ((v & 0xFFFF) == 0xFFFF) goto out;
        R[A1] = (v & 0x3F0) >> 4;
        if (R[A1] - 0x30 >= 0x10) R[A1] = ~0u;
        R[A0] = R[S0]; R[A2] = 0;
        DEAD(NO_V0);
        CALL(80029BBC, 3, 8002A798);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x28, 0x20, 1);
    default:
        return leave_it(pc);
    }
}

/* A record of a level's list of changes, unpacked into a2: the half at +2 says whether it is a plain one (bit 0 clear: its
 * entries, from +4, are copied by 8003A928 with their count, the first half) or one of the two kinds of change lists, which
 * a3 chooses between (forwards 80039E3C, or backwards 8003A234). Answers a2. */
uint32_t list_record_unpacked(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0];
        R[S1] = R[A2];
        if (!(mem_r16(R[S0] + 2) & 1)) {
            R[A0] = R[S0] + 4;
            R[A2] = mem_r16(R[S0]);
            R[A1] = R[S1] + 4;
            DEAD(NO_V0);
            CALL(8003A928, 3, 8002AA4C);
            mem_w16(R[S1], mem_r16(R[S0]));
        } else if (R[A3]) {
            R[A0] = R[S0]; R[A2] = R[S1];
            DEAD(NO_V0);
            CALL(80039E3C, 3, 8002AA6C);
        } else {
            R[A0] = R[S0]; R[A2] = R[S1];
            DEAD(NO_V0);
            CALL(8003A234, 3, 8002AA7C);
        }
        R[V0] = R[S1];
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* What a point stands on (USA 80029C1C: the instruction in front of it, which takes the level's record from 0x80065D5C, falls
 * into 80029C24, so one function does both). a1: the point, three words, the second of which is moved to the height found.
 * First the level's boxes (its entries from +0x194, a count at +0x190, those with bit 4 set at +0x1D4) are asked in turn
 * whether the point is in one (80031868); the first that has it is asked for the piece of its tree the point is in
 * (8003C990), and if there is none, the boxes are asked again from the first. Then the things in the list of the boxes that touch (GAME + 0x5C
 * and + 0x390, n_touch_box.c) whose record (+4) says they can be stood on (bit 0x20000 of its +0xAC) are asked for the height of their top
 * inside a box of 0x4E20 around the point (8002B9A4); the highest wins, and replaces the piece when there was none, or
 * when it is no lower than the point. Answers the piece or the object's record, or 0. */
uint32_t surface_under(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, x, y, z;
        R[V0] = r32(0x80065D5C);
        frame_in(0x70, 0x48, 8);
        sp = R[SP];
        R[S7] = R[A1];
        R[S5] = 0;
        w32(sp + 0x20, r32(R[S7])); w32(sp + 0x24, r32(R[S7] + 4)); w32(sp + 0x28, r32(R[S7] + 8));
        R[S4] = r32(R[V0] + 0x10);
    again:
        R[S3] = 0;
        if (i32(R[S4] + 0x190) > 0) {
            R[S2] = 0x194;
            R[S1] = R[S4];
            do {
                if (r32(R[S1] + 0x1D4) & 4) {
                    R[A0] = R[S4] + R[S2]; R[A1] = 1; R[A2] = 0;
                    DEAD(NO_V0);
                    CALL(800142B4, 3, 80029CAC);
                    R[S0] = R[V0];
                    R[A0] = R[S0]; R[A1] = R[S7];
                    DEAD(NO_V0);
                    CALL(80031868, 2, 80029CBC);
                    if (R[V0]) {
                        R[A0] = r32(R[S0] + 0x14); R[A1] = R[S7]; R[A2] = 9;
                        DEAD(NO_V0);
                        CALL(8003C990, 3, 80029D04);
                        R[S5] = R[V0];
                        goto searched;
                    }
                }
                R[S2] += 4; R[S3]++; R[S1] += 4;
            } while ((int32_t)R[S3] < i32(R[S4] + 0x190));
        }
    searched:
        if (R[S3] != r32(R[S4] + 0x190)) { if (!R[S5]) goto again; } /* a box had the point, but no piece: the same boxes again */
        else R[S5] = 0;

        R[A2] = GAME;
        R[A1] = r32(GAME + 0x5C);
        if ((int32_t)R[A1] > 0) {
            sp = R[SP];
            R[S2] = 0xC4653601; /* nothing found: what the height routine answers */
            R[S3] = 0;
            R[S4] = 0;
            x = r32(sp + 0x20); y = r32(sp + 0x24); z = r32(sp + 0x28);
            w32(sp + 0x30, x - 0x4E20); w32(sp + 0x38, z - 0x4E20); w32(sp + 0x3C, x + 0x4E20); w32(sp + 0x44, z + 0x4E20);
            w32(sp + 0x40, y); w32(sp + 0x34, y);
            R[S6] = GAME;
            R[S1] = R[S6];
            do {
                R[A0] = r32(R[S1] + 0x390);
                R[S0] = r32(R[A0] + 4);
                if (r32(R[S0] + 0xAC) & 0x20000) {
                    sp = R[SP];
                    R[A1] = sp + 0x30; R[A2] = 1; R[A3] = 0;
                    w32(sp + 0x10, R[S2]); w32(sp + 0x14, r32(sp + 0x24)); w32(sp + 0x18, 0);
                    DEAD(NO_V0);
                    CALL(8002B9A4, 4, 80029DB8);
                    if (R[V0] != 0xC4653601u) { R[S4] = R[S0]; R[S2] = R[V0]; }
                }
                R[S3]++; R[S1] += 4;
            } while ((int32_t)R[S3] < i32(R[S6] + 0x5C));
            if (R[S4] && (!R[S5] || !((int32_t)R[S2] < i32(R[S7] + 4)))) {
                w32(R[S7] + 4, R[S2]);
                R[S5] = R[S4];
            }
        }
        R[V0] = R[S5];
        SPARE(COMPILED);
        return frame_out(0x70, 0x48, 8);
    }
    default:
        return leave_it(pc);
    }
}
