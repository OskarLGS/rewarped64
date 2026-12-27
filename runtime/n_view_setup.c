/* Setting the view up each picture, and the small functions it uses (USA 800188EC, 80018988, 80018A54, 80018DA8).
 * Names and meanings are guesses from what each reads and writes.
 *
 * The game keeps the view in two records: 0x80065C90, a matrix of 3x3 halfwords at +0 with the translation as three
 * words at +0x14, and its angles, scales and position in the record at 0x80065CF0 (position at +4, +8, +0xC? in
 * 4096ths... see below), the angle about the vertical at +0x14. */
#include "parts.h"
#include "n_object.h"

enum { VIEW = 0x80065C90u, ANGLES = 0x80065CF0u, LIGHT = 0x80065C70u, GAME_ = 0x80068E98u };

/* Clears a record of nine words: three words of zeros, three more, then three of 0x1000 (USA 80018DA8). */
int view_record_cleared(void)
{
    uint32_t a = R[A0];
    R[V0] = 0x1000;
    w32(a + 0xC, 0); w32(a + 0x10, 0); w32(a + 0x14, 0);
    w32(a, 0); w32(a + 4, 0); w32(a + 8, 0);
    w32(a + 0x18, 0x1000); w32(a + 0x1C, 0x1000); w32(a + 0x20, 0x1000);
    SPARE(COMPILED);
    return 1;
}

/* Turns a view matrix (a1) into the one the lights are given (a0): the first three halfwords as they are, the next
 * three and the three after those multiplied by -5/8 (Europe: -3/4), rounded down, and the next three negated, then the three
 * words of the translation as they are (USA 80018988). */
int view_matrix_for_lights(void)
{
    uint32_t to = R[A0], from = R[A1];
    int32_t v;
    mem_w16(to, mem_r16(from));
    mem_w16(to + 2, mem_r16(from + 2));
    mem_w16(to + 4, mem_r16(from + 4));
    v = i16(from + 6); mem_w16(to + 6, (uint32_t)(PAL(-(v * 5) >> 3, -(v * 3) >> 2)));
    v = i16(from + 8); mem_w16(to + 8, (uint32_t)(PAL(-(v * 5) >> 3, -(v * 3) >> 2)));
    v = i16(from + 0xA); mem_w16(to + 0xA, (uint32_t)(PAL(-(v * 5) >> 3, -(v * 3) >> 2)));
    mem_w16(to + 0xC, 0u - mem_r16(from + 0xC));
    mem_w16(to + 0xE, 0u - mem_r16(from + 0xE));
    mem_w16(to + 0x10, 0u - mem_r16(from + 0x10));
    w32(to + 0x14, r32(from + 0x14));
    w32(to + 0x18, r32(from + 0x18));
    R[V0] = r32(from + 0x1C);
    w32(to + 0x1C, R[V0]);
    SPARE(COMPILED);
    return 1;
}

/* Starts the view: two small records cleared, a number of lines (0x120) given to two of the game's library calls, a third
 * record cleared and filled in, and two of the game's variables set to 0 (USA 800188EC). */
uint32_t view_started(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        w32(LIGHT + 0x1C, 0); w32(LIGHT + 0x18, 0); w32(LIGHT + 0x14, 0);
        R[S1] = VIEW;
        w32(VIEW + 0xC4, 0x120);
        R[A0] = 0x120;
        DEAD(NO_V0);
        CALL(8004F724, 1, 80018928);
        R[A0] = 0; R[A1] = 0;
        DEAD(NO_V0);
        CALL(8004F704, 2, 80018934);
        R[S0] = VIEW + 0x60;
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(80018DA8, 1, 80018940);
        w32(VIEW + 0x60, 0);
        w32(R[S0] + 8, 0x1F400);
        w32(R[S0] + 4, 0); w32(R[S0] + 0xC, 0); w32(R[S0] + 0x10, 0); w32(R[S0] + 0x14, 0);
        w32(VIEW + 0xA8, 0);
        R[V0] = GAME_;
        w32(GAME_ + 0x110, 0); w32(GAME_ + 0x114, 0);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The view for this picture. The three angles (+0xC, +0x10, +0x14 of 0x80065CF0) become three turns about the axes,
 * multiplied into the matrix at 0x80065C90 (the original's matrix routine, 8004F404); the position goes to the 3D
 * coprocessor (8004F514); the lights' matrix is made from it and copied; the game's two library calls (8004F704)
 * are given the camera's place; and, when the flag at 0x8006087C is 0, the fade at +0x68 of the game's variables is
 * stepped one picture, with the sound's number at +0x224 set from how far it is. Then the object kinds are asked
 * (80032DF8: property 0x29 of the entry at +0xD4) and, unless it is one of three, the camera's heading at +0x114 is
 * the low 12 bits of what is at +0x34; the sine and cosine of it go to three words; and the entry at +0xCC is
 * set up (80018EBC) (USA 80018A54). */
uint32_t view_made(uint32_t pc)
{
    uint32_t sp, v, a;
    switch (pc) {
    case 0:
        frame_in(0x68, 0x50, 5);
        DEAD(NO_V0);
        CALL(80021E94, 0, 80018A74);
        R[S4] = 0x80060000u;
        R[S2] = ANGLES;
        R[A0] = 0u - r32(R[S2] + 0x14);
        DEAD(NO_V0);
        CALL(8003C2F0, 1, 80018A88);
        R[A0] = 0u - r32(R[S2] + 0x14);
        R[S0] = R[V0];
        DEAD(NO_V0);
        CALL(8003C364, 1, 80018A98);
        R[S1] = R[S2] - 0x60u;
        mem_w16(R[S1], R[V0]);
        mem_w16(R[S1] + 2, 0u - R[S0]);
        mem_w16(R[S1] + 4, 0);
        mem_w16(R[S1] + 6, R[S0]);
        mem_w16(R[S1] + 8, R[V0]);
        mem_w16(R[S1] + 0xA, 0); mem_w16(R[S1] + 0xC, 0); mem_w16(R[S1] + 0xE, 0);
        R[S3] = 0x1000;
        mem_w16(R[S1] + 0x10, R[S3]);
        R[A0] = 0u - r32(R[S2] + 0xC);
        DEAD(NO_V0);
        CALL(8003C2F0, 1, 80018AD4);
        R[A0] = 0u - r32(R[S2] + 0xC);
        R[S0] = R[V0];
        DEAD(NO_V0);
        CALL(8003C364, 1, 80018AE4);
        sp = R[SP];
        mem_w16(sp + 0x20, R[S3]); mem_w16(sp + 0x22, 0); mem_w16(sp + 0x24, 0); mem_w16(sp + 0x26, 0);
        mem_w16(sp + 0x28, R[V0]); mem_w16(sp + 0x2A, 0u - R[S0]); mem_w16(sp + 0x2C, 0); mem_w16(sp + 0x2E, R[S0]);
        mem_w16(sp + 0x30, R[V0]);
        R[A0] = R[S1]; R[A1] = sp + 0x20;
        DEAD(NO_V0);
        CALL(8004F404, 2, 80018B18);
        R[A0] = 0u - r32(R[S2] + 0x10);
        DEAD(NO_V0);
        CALL(8003C2F0, 1, 80018B24);
        R[A0] = 0u - r32(R[S2] + 0x10);
        R[S0] = R[V0];
        DEAD(NO_V0);
        CALL(8003C364, 1, 80018B34);
        sp = R[SP];
        mem_w16(sp + 0x24, R[S0]);
        R[S0] = 0u - R[S0];
        mem_w16(sp + 0x20, R[V0]); mem_w16(sp + 0x22, 0); mem_w16(sp + 0x26, 0);
        mem_w16(sp + 0x28, R[S3]); mem_w16(sp + 0x2A, 0); mem_w16(sp + 0x2C, R[S0]); mem_w16(sp + 0x2E, 0);
        mem_w16(sp + 0x30, R[V0]);
        R[A0] = R[S1]; R[A1] = sp + 0x20;
        DEAD(NO_V0);
        CALL(8004F404, 2, 80018B68);
        sp = R[SP];
        w32(sp + 0x40, (uint32_t)((int32_t)r32(ANGLES) >> 8));
        w32(sp + 0x44, (uint32_t)((int32_t)r32(R[S2] + 4) >> 8));
        w32(sp + 0x48, (uint32_t)((int32_t)r32(R[S2] + 8) >> 8));
        R[A0] = R[S1]; R[A1] = sp + 0x40;
        DEAD(NO_V0);
        CALL(8004F514, 2, 80018B98);
        R[A0] = R[S2] - 0x40u; R[A1] = R[S1];
        DEAD(NO_V0);
        CALL(80018988, 2, 80018BA4);
        R[S0] = GAME_;
        for (a = 0; a < 8; a++) w32(R[S2] - 0x20u + a * 4u, r32(R[S1] + 0x20u + a * 4u));
        R[A0] = r32(R[S0] + 0x110) + 0x100;
        R[A1] = r32(R[S0] + 0x114) + (uint32_t)((int32_t)r32(R[S0] + 0x68) >> 8) + MIDDLE_LINE;
        DEAD(NO_V0);
        CALL(8004F704, 2, 80018C0C);
        R[V1] = 0x80060000u;
        if (r32(0x8006087Cu) == 0) {
            v = (uint32_t)((int32_t)r32(R[S0] + 0x68) >> 8);
            if (v == 0) w32(R[S0] + 0x68, 0);
            else {
                w32(R[S0] + 0x68, ((int32_t)v > 0 ? 1u - v : ~v) << 8);
                if (r32(GAME_ + 0x220) == 0) {
                    w32(GAME_ + 0x220, 1);
                    a = (int32_t)v >= 0 ? v : 0u - v;
                    a <<= 5;
                    w32(GAME_ + 0x224, (int32_t)a < 0xFF ? ((int32_t)a < 0xC8 ? 0xC8u : a) : 0xFFu);
                }
            }
        }
        R[S0] = ANGLES;
        R[S1] = R[S0] - 0x60u;
        R[A1] = 0x29;
        R[A0] = r32(R[S1] + 0xD4);
        R[V1] = r32(ANGLES);
        sp = R[SP];
        w32(sp + 0x14, 2); w32(sp + 0x10, 0); w32(sp + 0x18, 0);
        R[V0] = GAME_;
        w32(GAME_ + 0xF8, r32(R[S0] + 4)); w32(GAME_ + 0xFC, r32(R[S0] + 8));
        R[A2] = 0; R[A3] = 0;
        w32(GAME_ + 0xF4, R[V1]); w32(GAME_ + 0x100, r32(R[S0] + 0xC)); w32(GAME_ + 0x104, r32(R[S0] + 0x10));
        w32(GAME_ + 0x108, r32(R[S0] + 0x14));
        DEAD(NO_V0);
        CALL(80032DF8, 4, 80018D10);
        if (R[V0] != 8 && R[V0] != 0x800 && R[V0] != 0x1000) w32(R[S1] + 0x114, r32(R[S0] + 0x34) & 0xFFF);
        R[S0] = VIEW;
        R[A0] = r32(R[S0] + 0x114);
        w32(0x80068F34u, R[A0]);
        DEAD(NO_V0);
        CALL(8003C2F0, 1, 80018D58);
        R[A0] = r32(R[S0] + 0x114);
        R[S1] = R[S0] + 0x130u;
        w32(R[S0] + 0x130, (uint32_t)((int32_t)R[V0] >> 4));
        w32(R[S1] + 4, 0);
        DEAD(NO_V0);
        CALL(8003C364, 1, 80018D70);
        R[V1] = r32(R[S0] + 0xCC);
        w32(R[S1] + 8, (uint32_t)((int32_t)R[V0] >> 4));
        R[A0] = r32(R[V1] + 0x10);
        DEAD(NO_V0);
        CALL(80018EBC, 1, 80018D88);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x68, 0x50, 5);
    default:
        return leave_it(pc);
    }
}

/* Fills a list of 0x30-byte records from the entries it names (USA 80018EBC; a0 is the list: a count at +0, then the
 * records from +4, the first word of each an entry's name). Which of the entries are wanted is a bit each in the
 * answer of 80032DF8 for the view's own record (its property 0x27F; the low byte is kept at 0x80065C90 + 0x144).
 * For each wanted record the entry is looked up and loaded (find_entry) and the record gets: the place (the entry's first three
 * words over 4, and when the entry's word at +0xC is not 1 less the camera's own, over 1024), the entry's address, and
 * six more words copied from the entry's header. */
uint32_t view_entries_placed(uint32_t pc)
{
    uint32_t a1, a2, sp, x, y, z;
    switch (pc) {
    case 0:
        frame_in(0x50, 0x30, 6);
        R[S4] = R[A0];
        R[S0] = VIEW;
        sp = R[SP];
        R[A0] = r32(R[S0] + 0xD4); R[A1] = 0x27F; R[A2] = 0xFFFFFFFFu; R[A3] = r32(R[S0] + 0xE8);
        w32(sp + 0x10, 0); w32(sp + 0x14, 2); w32(sp + 0x18, 0);
        DEAD(NO_V0);
        CALL(80032DF8, 4, 80018F0C);
        R[S3] = R[V0];
        w32(R[S0] + 0x144, R[S3] & 0xFF);
        R[S1] = 0;
        if ((int32_t)r32(R[S4]) <= 0) goto out;
        R[S5] = R[S0] + 0x60u;
        R[S0] = R[S4];
        R[S2] = 4;
        do {
            if (((R[S3] & 0xFF) >> (R[S1] & 31)) & 1) {
                R[A0] = R[S4] + R[S2]; R[A1] = 1; R[A2] = 0;
                DEAD(NO_V0);
                CALL(800142B4, 3, 80018F54);
                a2 = R[V0];
                a1 = r32(a2 + 0x10);
                if (r32(a1 + 0xC) == 1) {
                    x = (uint32_t)((int32_t)r32(a1) >> 2);
                    y = (uint32_t)((int32_t)r32(a1 + 4) >> 2);
                    z = (uint32_t)((int32_t)r32(a1 + 8) >> 2);
                } else {
                    x = ((uint32_t)((int32_t)r32(a1) >> 2)) - (uint32_t)((int32_t)r32(ANGLES) >> 10);
                    y = ((uint32_t)((int32_t)r32(a1 + 4) >> 2)) - (uint32_t)((int32_t)r32(R[S5] + 4) >> 10);
                    z = ((uint32_t)((int32_t)r32(a1 + 8) >> 2)) - (uint32_t)((int32_t)r32(R[S5] + 8) >> 10);
                    sp = R[SP];
                    w32(sp + 0x20, x); w32(sp + 0x24, y); w32(sp + 0x28, z);
                }
                w32(R[S0] + 8, x); w32(R[S0] + 0xC, y); w32(R[S0] + 0x10, z);
                w32(R[S0] + 0x14, a1);
                w32(R[S0] + 0x20, r32(a2 + 0x14));
                w32(R[S0] + 0x18, r32(a2 + 0x18));
                w32(R[S0] + 0x1C, r32(a2 + 0x1C));
                w32(R[S0] + 0x2C, r32(a2 + 0x20));
                w32(R[S0] + 0x24, r32(a2 + 0x24));
                w32(R[S0] + 0x30, a1 + 0x2C);
                w32(R[S0] + 0x28, r32(a2 + 0x28));
            }
            R[S0] += 0x30u;
            R[S1]++;
            R[S2] += 0x30u;
        } while ((int32_t)R[S1] < (int32_t)r32(R[S4]));
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x50, 0x30, 6);
    default:
        return leave_it(pc);
    }
}
