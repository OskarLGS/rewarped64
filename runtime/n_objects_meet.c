/* Whether something that happens to one object is told to another (USA 8001DDF4). The game walks its lists of objects with
 * this function (n_script_entries.c) and a small record of what is being told:
 *   +0x00  the object it comes from      +0x04  what is told        +0x08  how many numbers go with it
 *   +0x0C  who is to hear it (below)     +0x10  how many were told  +0x14  how many of them answered
 *   +0x18  where those numbers are
 * Who hears it, by the word at +0x0C; the kinds marked * only things of class 0x300 or 0x400 (a word of the record of the
 * object's type), the sixth only 0x300:
 *   1, 4*  one whose box touches the box of the first; for 1 it must also be willing (0x10 of what it does), and what
 *          stands on the first hears it without any touching;
 *   2, 3*  one with the first's place inside its box;
 *   5*     one whose box touches a box round the first's place, as large as the first's own numbers at +0x90; after the
 *          third, only one of every five;
 *   6*     one within some distance that the first is going to run into: its place is moved sixteen steps ahead, a
 *          sixteenth of its speed each, and looked for in every box of the other.
 * The answer is always -255. The cases are a jump table in the original. In parts (parts.h). */
#include "parts.h"
#include "n_object.h"

enum { FROM = 0, WHAT = 4, NUMBERS = 8, WHO = 0xC, TOLD = 0x10, ANSWERED = 0x14, THEY_ARE = 0x18, /* the record */
       WILLING = 0x10, ANY_BOX = 0xFFFFFFFE };

static uint32_t class_of(uint32_t object) { return r32(r32(r32(object + 0xC) + 0x10) + 4); }

uint32_t told_if_met(uint32_t pc) /* s6 the object asked, s2 the record */
{
    uint32_t from, sp, v, i;
    switch (pc) {
    case 0:
        frame_in(0x70, 0x50, 7);
        R[S2] = R[A1];
        R[S6] = R[A0];
        switch (r32(R[S2] + WHO)) {
        case 1: goto touching;
        case 2: goto holds_place;
        case 3: v = class_of(R[S6]); if (v == 0x300 || v == 0x400) goto holds_place; goto out;
        case 4: v = class_of(R[S6]); if (v == 0x300 || v == 0x400) goto touching; goto out;
        case 5: v = class_of(R[S6]); if (v == 0x300 || v == 0x400) goto near; goto out;
        case 6: if (class_of(R[S6]) == 0x300) goto run_into; goto out;
        default: goto tell;
        }

    touching:
        from = r32(R[S2] + FROM);
        if (R[S6] == from) goto out;
        if (r32(R[S2] + WHO) == 1) {
            if (!(r32(R[S6] + O_DOES) & WILLING)) goto out;
            if (r32(from + O_CARRIED) == R[S6]) goto tell;
        }
        R[A0] = R[S6]; R[A1] = 0; R[A2] = ANY_BOX;
        CALL(8002D0E8, 3, 8001DED4);
        R[S0] = R[V0];
        if (!R[S0]) goto out;
        R[A0] = r32(R[S2] + FROM); R[A1] = 0; R[A2] = ANY_BOX;
        CALL(8002D0E8, 3, 8001DEF0);
        if (!R[V0]) {
            CALL(8002D85C, 0, 8001DF00);
            goto out;
        }
        R[A0] = R[S0] + 8; R[A1] = R[V0] + 8;
        CALL(8003191C, 2, 8001DF10);
        R[S0] = R[V0];
        CALL(8002D85C, 0, 8001DF18);
    first_box_dropped:
        CALL(8002D85C, 0, 8001DF20);
        if (R[S0]) goto tell;
        goto out;

    holds_place:
        R[A0] = r32(R[S2] + FROM); R[A1] = 0; R[A2] = ANY_BOX;
        CALL(8002D0E8, 3, 8001DF68);
        if (!R[V0]) goto out;
        R[A0] = R[S6] + O_AT; R[A1] = R[V0] + 8;
        CALL(8003188C, 2, 8001DF78);
        R[S0] = R[V0];
        goto first_box_dropped;

    run_into:
        R[A0] = 0; R[A1] = R[S6] + O_AT; R[A2] = r32(R[S2] + FROM) + O_AT; R[A3] = 0xC8000;
        w32(R[SP] + 0x10, 0x12C000); w32(R[SP] + 0x14, 0xC8000);
        CALL(80031BD0, 4, 8001DFD4);
        if (R[V0]) goto out;
        v = r32(R[S6] + O_ANIM);
        R[S4] = 0; /* any of the sixteen places in any of the boxes */
        R[S5] = v && mem_r8(v) == 1 ? r32(r32(r32(R[S6] + O_RECORD) + 0x20) + 0x14) : 1; /* a model has as many boxes as its frame says */
        for (i = 0; i < 12; i += 4) w32(R[SP] + 0x28 + i, i32(r32(R[S2] + FROM) + O_SPEED + i) / 16);
        for (R[S1] = 0; (int32_t)R[S1] < (int32_t)R[S5]; ) {
            R[A0] = R[S6]; R[A1] = 0; R[A2] = R[S1];
            CALL(8002D0E8, 3, 8001E0A0);
            R[S3] = R[V0]; R[S0] = 0;
            if (!R[S3]) goto out;
            for (i = 0; i < 12; i += 4) w32(R[SP] + 0x18 + i, r32(r32(R[S2] + FROM) + O_AT + i));
            do {
                R[A0] = R[SP] + 0x18; R[A1] = R[S3] + 8;
                CALL(8003188C, 2, 8001E0F4);
                R[S4] |= R[V0];
                R[S0]++;
                for (sp = R[SP], i = 0; i < 12; i += 4) w32(sp + 0x18 + i, r32(sp + 0x18 + i) + r32(sp + 0x28 + i));
            } while ((int32_t)R[S0] < 16);
            R[S1]++;
            CALL(8002D85C, 0, 8001E13C);
        }
        if (R[S4]) goto tell;
        goto out;

    near:
        R[A0] = R[S6]; R[A1] = 0; R[A2] = ANY_BOX;
        CALL(8002D0E8, 3, 8001E190);
        if (!R[V0]) goto out;
        from = r32(R[S2] + FROM); sp = R[SP];
        for (i = 0; i < 12; i += 4) {
            w32(sp + 0x38 + i, r32(from + O_AT + i) - r32(from + 0x90 + i));
            w32(sp + 0x44 + i, r32(from + O_AT + i) + r32(from + 0x90 + i));
        }
        R[A0] = R[V0] + 8; R[A1] = sp + 0x38;
        CALL(8003191C, 2, 8001E248);
        R[S0] = R[V0];
        CALL(8002D85C, 0, 8001E250);
        if (!R[S0]) goto out;
        v = r32(R[S2] + TOLD);
        if ((int32_t)v >= 3 && (int32_t)v % 5) { w32(R[S2] + TOLD, v + 1); goto out; }

    tell:
        w32(R[S2] + TOLD, r32(R[S2] + TOLD) + 1);
        w32(R[SP] + 0x10, r32(R[S2] + THEY_ARE));
        R[A0] = r32(R[S2] + FROM); R[A1] = R[S6]; R[A2] = r32(R[S2] + WHAT); R[A3] = r32(R[S2] + NUMBERS);
        CALL(8001DB38, 4, 8001E2C4);
        from = r32(R[S2] + FROM);
        if (!from || !r32(from + 0xD4)) goto out;
        w32(R[S2] + ANSWERED, r32(R[S2] + ANSWERED) + 1);
        if (from == r32(HERO) && r32(R[S2] + WHAT) == 0x2E00) w32(R[S6] + O_DOES, r32(R[S6] + O_DOES) & ~(uint32_t)WILLING);
    out:
        R[V0] = (uint32_t)-0xFF;
        SPARE(COMPILED);
        return frame_out(0x70, 0x50, 7);
    default:
        return leave_it(pc);
    }
}
