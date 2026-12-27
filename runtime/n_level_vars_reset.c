/* What the game's variables are set to when a level begins, and the first nodes it makes (USA 8002FA1C, 8002FCA0, 8002FDC4).
 * The variables are the block at 0x80068E98 (n_object.h's GAME); names are guesses from what each function touches. */
#include "parts.h"
#include "n_object.h"

/* Clears the variables the level's first pictures read (the camera's, the lighting's, five counters), then, unless the
 * mode word (0x80060ABC) is one of two kinds of menu (0x28-0x2A, 0x3A-0x3C), makes four nodes of kind 4 and looks up
 * seven entries of the level's name table (800142B4, one by one, the answers not kept), and always clears the rest
 * (8002FDC4 with 1) and gives the scratchpad's word at 0x5C an address (USA 8002FA1C). */
uint32_t level_start_set(uint32_t pc)
{
    uint32_t m, i;
    static const uint8_t names[7] = { 0x10, 0x24, 0x84, 0x98, 0x1C, 0x20, 0x34 };
    switch (pc) {
    case 0:
        frame_in(0x28, 0x18, 2);
        R[S0] = GAME;
        w32(R[S0] + 0x164, 0); w32(R[S0] + 0x18C, 0); w32(R[S0] + 0x1F0, 0); w32(R[S0] + 0x1F4, 0);
        w32(R[S0] + 0x224, 0);
        w32(R[S0] + 0x220, 0);
        DEAD(NO_V0);
        CALL(80015798, 0, 8002FA50);
        m = r32(0x80060ABCu);
        w32(R[S0] + 0x90, 0);
        if ((int32_t)m >= 0x28 && ((int32_t)m < 0x2B || ((int32_t)m < 0x3D && (int32_t)m >= 0x3A))) goto last;
        R[S0] = 0x80068EA8u;
        R[A0] = R[S0]; R[A1] = 4; R[A2] = 0; R[A3] = 0;
        w32(R[SP] + 0x10, 0); w32(R[SP] + 0x14, 0);
        DEAD(NO_V0);
        CALL(8001A42C, 4, 8002FAA8);
        R[S1] = R[S0] - 0x10;
        R[A0] = R[S0]; R[A1] = 4; R[A2] = 1; R[A3] = 0;
        w32(R[S1] + 0x7C, R[V0]);
        w32(R[SP] + 0x10, 0); w32(R[SP] + 0x14, 0);
        DEAD(NO_V0);
        CALL(8001A42C, 4, 8002FACC);
        R[A0] = R[S0]; R[A1] = 4; R[A2] = 5; R[A3] = 0;
        w32(R[S1] + 0x78, R[V0]);
        w32(R[SP] + 0x10, 0); w32(R[SP] + 0x14, 0);
        DEAD(NO_V0);
        CALL(8001A42C, 4, 8002FAEC);
        R[A0] = R[S0]; R[A1] = 4; R[A2] = 0x16; R[A3] = 0;
        w32(R[S1] + 0x98, R[V0]);
        w32(R[SP] + 0x10, 0); w32(R[SP] + 0x14, 0);
        DEAD(NO_V0);
        CALL(8001A42C, 4, 8002FB0C);
        R[S0] = 0x80061030u;
        w32(R[S1] + 0xD4, R[V0]);
        R[A1] = 0; R[A2] = 1; R[A0] = r32(R[S0] + 0x14) + names[0];
        DEAD(NO_V0);
        CALL(800142B4, 3, 8002FB2C);
        R[A1] = 0; R[A2] = 1; R[A0] = r32(R[S0] + 0x14) + names[1];
        DEAD(NO_V0);
        CALL(800142B4, 3, 8002FB40);
        R[A1] = 0; R[A2] = 1; R[A0] = r32(R[S0] + 0x14) + names[2];
        DEAD(NO_V0);
        CALL(800142B4, 3, 8002FB54);
        R[A1] = 0; R[A2] = 1; R[A0] = r32(R[S0] + 0x14) + names[3];
        DEAD(NO_V0);
        CALL(800142B4, 3, 8002FB68);
        R[A1] = 0; R[A2] = 1; R[A0] = r32(R[S0] + 0x14) + names[4];
        DEAD(NO_V0);
        CALL(800142B4, 3, 8002FB7C);
        R[A1] = 0; R[A2] = 1; R[A0] = r32(R[S0] + 0x14) + names[5];
        DEAD(NO_V0);
        CALL(800142B4, 3, 8002FB90);
        R[A1] = 0; R[A2] = 1; R[A0] = r32(R[S0] + 0x14) + names[6];
        DEAD(NO_V0);
        CALL(800142B4, 3, 8002FBA4);
    last:
        (void)i;
        R[A0] = 1;
        DEAD(NO_V0);
        CALL(8002FDC4, 1, 8002FBAC);
        R[V0] = 0x8005D120u;
        w32(0x1F80005Cu, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x28, 0x18, 2);
    default:
        return leave_it(pc);
    }
}

/* Clears the variables of a game or level that begins (a0 0: only the second block, at 0x8006AEE8; 1 or 2: all;
 * 2 leaves the block at 0x8006C2D8 as it is). The options are first put back (8002FC50) and the clock's value kept
 * at +0xC0 (USA 8002FCA0). Leaves v0 as the memory clear leaves it. */
uint32_t level_vars_cleared(uint32_t pc)
{
    static const uint16_t zeros[] = { 0x26C, 0x210, 0x74, 0xF0, 0x230, 0xC4, 0xC8, 0xCC, 0xD0, 0x118, 0x11C, 0x294, 0x298,
                                      0x31C, 0x320, 0x324, 0x328, 0x2B8, 0x2E0, 0x140, 0x144, 0x120, 0x124, 0x32C, 0x330,
                                      0x334, 0x338 };
    static const uint16_t zeros_2[] = { 0x1C8, 0x88, 0x15C, 0x160, 0x178, 0x17C };
    uint32_t i, v1;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A0];
        if (R[S1] == 0) goto second;
        DEAD(NO_V0);
        CALL(8002FC50, 1, 8002FCC0);
        R[S0] = GAME;
        v1 = r32(R[S0] + 0xDC);
        w32(R[S0] + 0xB0, 0x63); w32(R[S0] + 0x1C4, 0x63);
        for (i = 0; i < sizeof zeros / sizeof zeros[0]; i++) w32(R[S0] + zeros[i], 0);
        w32(R[S0] + 0x174, 0xFFFFFFFFu);
        w32(R[S0] + zeros_2[0], 0);
        w32(R[S0] + 0xC0, v1);
        for (i = 1; i < sizeof zeros_2 / sizeof zeros_2[0]; i++) w32(R[S0] + zeros_2[i], 0);
        w32(R[S0] + 0x2A4, 0xFFFFFFFFu);
        w32(R[S0] + 0x2A8, 0);
        if (R[S1] != 2) {
            R[A0] = 0x8006C2D8u; R[A1] = 0; R[A2] = 0x200;
            DEAD(NO_V0);
            CALL(80048100, 3, 8002FD8C);
        }
        w32(R[S0] + 0x244, 0); w32(R[S0] + 0x248, 0); w32(R[S0] + 0x24C, 0); w32(R[S0] + 0xBC, 0);
    second:
        R[A0] = 0x8006AEE8u; R[A1] = 0; R[A2] = 0x200;
        DEAD(NO_V0);
        CALL(80048100, 3, 8002FDB0);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The variables a level's pictures start from, cleared (a0 0: only the first part). With a0 set, also the camera's and the
 * level's; then the scene machinery is started again (8002AA94 with zeros), a few more words are set and the 64 words
 * of a table at 0x800677EC are cleared when the level's flags ask and it is not level 0xE or 0x1C (USA 8002FDC4). */
uint32_t level_pictures_reset(uint32_t pc)
{
    uint32_t v, i;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A1] = GAME;
        v = r32(R[A1] + 0x204);
        w32(R[A1] + 0x184, 0);
        w32(R[A1] + 0x158, 0);
        if (v != 2) w32(R[A1] + 0x190, 0);
        w32(R[A1] + 0x188, 1);
        w32(R[A1] + 0x258, 0);
        w32(R[A1] + 0x280, 0);
        w32(R[A1] + 0x314, 0);
        if (R[A0]) {
            w32(R[A1] + 0x174, 0xFFFFFFFFu);
            w32(R[A1] + 0x28C, 0); w32(R[A1] + 0x290, 0); w32(R[A1] + 0x74, 0); w32(R[A1] + 0xF0, 0);
            w32(R[A1] + 0xA0, 0); w32(R[A1] + 0x230, 0); w32(R[A1] + 0x210, 0);
            v = (r32(r32(0x80061044u) + 8) << 3) + 0x8006C2D8u;
            v = ((r32(v) & 0xF) - PAL(0, 3)) << 8;
            w32(R[A1] + 0x2A8, v);
            if ((int32_t)v < 0) w32(R[A1] + 0x2A8, 0);
            w32(R[A1] + 0x2A4, 0); w32(R[A1] + 0x308, 0); w32(R[A1] + 0x1E4, 0); w32(R[A1] + 0x218, 0);
            w32(R[A1] + 0x22C, 0); w32(R[A1] + 0x348, 0);
#if LATER_DISC
            w32(R[A1] + 0x18C, 0); w32(R[A1] + 0x1F4, 0);
#endif
        }
        R[A0] = 0; R[A1] = 0; R[A2] = 0;
        DEAD(NO_V0);
        CALL(8002AA94, 3, 8002FE88);
        w32(0x80068E40u, 0);
        w32(0x800690A4u, 0x20);
        if (r32(GAME + 0xA4) != 0x600) w32(GAME + 0x208, 0x120);
        w32(0x80060920u, 0);
        if ((r32(GAME + 0x84) & 0x20000001u) && (r32(0x80067A28u) & 0x01000000u)) {
            v = r32(r32(0x80061044u) + 8);
            if (v != 0xE && v != 0x1C) {
                for (i = 0; i < 0x40; i++) w32(0x800678ECu - 4 * i, 0);
                w32(0x800677E8u, 0);
            }
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A place the hero can be brought back to (a checkpoint's record, a1; a0 the hero's object, a2 and a3 below): unless
 * the level says no (0x2000 of its flags) the record is filled from the hero's place, the camera's and what the level
 * holds, and its table of 0x300 words of marks (from +0x48) is joined with, or set to, the level's own (0x8006B688).
 * a3 0: the whole record (and the game told, 8001DB38 with 0x4400); 2: only the marks of the level are added to those
 * of the record kept at +0xC6C; else: the marks are set as the level has them (USA 8002FF3C). */
uint32_t checkpoint_taken(uint32_t pc)
{
    enum { THE_LEVEL = 0x80065C90u, MARKS = 0x8006B688u, HERO_RECORD = 0x80060A90u };
    uint32_t sp, i, v, t1, t2, t3, t4, h, p, q;
    switch (pc) {
    case 0:
        frame_in(0x40, 0x20, 6);
        R[S3] = R[A0]; R[S0] = R[A1]; R[S1] = R[A2]; R[S5] = R[A3];
        if (r32(r32(r32(THE_LEVEL + 0xCC) + 0x10) + 0x2DC) & 0x2000u) goto out;
        R[S4] = R[S0] == THE_LEVEL + PAST_HELD + 0xDB4u;
        if (R[S5] != 0) goto join;
        sp = R[SP];
        R[A2] = 0x4400; R[A1] = r32(HERO_RECORD); R[A3] = 0;
        w32(sp + 0x10, 0);
        DEAD(NO_V0);
        CALL(8001DB38, 4, 8002FFB4);
        sp = R[SP];
        if (R[S1]) { w32(GAME + 0xF0, 0); w32(GAME + 0x158, 0); }
        else w32(GAME + 0xF0, r32(GAME + 0xF0) + 0x100);
        h = r32(HERO_RECORD);
        w32(R[S0] + 0x34, R[S1]);
        p = h + 0x60; q = R[S0];
        do {
            t1 = r32(p); t2 = r32(p + 4); t3 = r32(p + 8); t4 = r32(p + 12);
            w32(q, t1); w32(q + 4, t2); w32(q + 8, t3); w32(q + 12, t4);
            p += 16; q += 16;
        } while (p != h + 0x80);
        w32(q, r32(p));
        if (mem_r8(R[S3] + 0x120) - 6u >= 2u) {
            t1 = r32(R[S3] + 0x60); t2 = r32(R[S3] + 0x64); t3 = r32(R[S3] + 0x68);
            w32(R[S0], t1); w32(R[S0] + 4, t2); w32(R[S0] + 8, t3);
        }
        v = r32(GAME + 0x174);
        if ((int32_t)v > 0) {
            t1 = r32(GAME + 0x1F8); t2 = r32(GAME + 0x1FC); t3 = r32(GAME + 0x200);
            w32(R[S0], t1); w32(R[S0] + 4, t2); w32(R[S0] + 8, t3);
        }
        w32(R[S0] + 0xC, 0); w32(R[S0] + 0x10, 0); w32(R[S0] + 0x14, 0);
        w32(R[S0] + 0x24, r32(r32(THE_LEVEL + 0xCC) + 4));
        w32(R[S0] + 0x2C, r32(THE_LEVEL + 0xE0));
        w32(R[S0] + 0x30, r32(r32(0x80061044u) + 8));
        R[A0] = r32(THE_LEVEL + 0xD4); R[A1] = 0x173; R[A2] = 0; R[A3] = 0;
        R[S2] = 2;
        w32(sp + 0x10, 0); w32(sp + 0x14, R[S2]); w32(sp + 0x18, 0);
        DEAD(NO_V0);
        CALL(80032DF8, 4, 800300FC);
        sp = R[SP];
        w32(R[S0] + 0x28, R[V0]);
        R[S1] = GAME;
        if ((int32_t)i32(R[S1] + 0x174) < -1 || r32(R[S3] + 0xF0) == 0 || R[S4]) {
            w32(R[S0] + 0x38, 0xFFFFFFFFu);
        } else {
            R[A1] = 0x288; R[A2] = 0; R[A3] = 0;
            w32(sp + 0x10, 0); w32(sp + 0x14, R[S2]); w32(sp + 0x18, 0);
            R[A0] = r32(R[S3] + 0xF0);
            DEAD(NO_V0);
            CALL(80032DF8, 4, 80030150);
            R[A1] = R[V0];
            w32(R[S0] + 0x38, R[A1]);
            if (R[A1]) {
                v = R[A1] + ((int32_t)R[A1] < 0 ? 7u : 0u);
                v = (uint32_t)((int32_t)v >> 3);
                p = (v << 2) + (r32(R[S0] + 0x30) << 3) + 0x8006C2D8u;
                v = (R[A1] - (v << 3)) << 2;
                v = ((r32(p) >> (v & 31)) & 0xF) - PAL(0, 3);
                v <<= 8;
                w32(R[S1] + 0x2A8, v);
                if ((int32_t)v < 0) w32(R[S1] + 0x2A8, 0);
                w32(R[S1] + 0x2A4, r32(R[S0] + 0x38));
            }
        }
        R[A0] = R[S0] + 0xC4Cu;
        DEAD(NO_V0);
        CALL(80014650, 1, 800301C8);
    join:
        if (R[S5] == 2) {
            w32(R[S0] + 0xC48, r32(R[S0] + 0xC48) + r32(0x80068FF0u));
            for (i = 0; i < 0x300; i++) {
                t1 = r32(MARKS + 4 * i);
                v = r32(R[S0] + PAST_HELD + 0xC6C + 0x48 + 4 * i);
                w32(R[S0] + 0x48 + 4 * i, r32(R[S0] + 0x48 + 4 * i) | (~v & t1));
            }
            goto out;
        }
        w32(R[S0] + 0xC48, r32(GAME + 0x158));
        w32(R[S0] + 0x3C, r32(GAME + 0x308));
        for (i = 0; i < 0x300; i++) w32(R[S0] + 0x48 + 4 * i, r32(MARKS + 4 * i));
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x40, 0x20, 6);
    default:
        return leave_it(pc);
    }
}

/* The other way: the hero is brought back to a checkpoint's record (a0; see checkpoint_taken): what the level held is put
 * back (800302AC with the record's +0x30 and +0x38), the level's list of entries asked again (8001AC74, 8001AE64, then
 * each entry of the level's table at +0x194 looked up and put in the page list: 8001440C, 800142B4, 8002157C), the level's
 * marks (0x8006B688, 0x300 words) are those of the record with bit 0 cleared, and the hero's node is made when it is not
 * there (8001A42C) and given the record's place; his speeds and some flags are cleared. Answers 0x80068E98 as it
 * happens (USA 80030388). */
uint32_t checkpoint_restored(uint32_t pc)
{
    enum { THE_LEVEL = 0x80065C90u, MARKS = 0x8006B688u, HERO_RECORD = 0x80060A90u };
    uint32_t sp, i, v, h, p, q, t1, t2, t3, t4;
    switch (pc) {
    case 0:
        frame_in(0x40, 0x20, 6);
        R[S4] = R[A0];
        R[S0] = THE_LEVEL + PAST_HELD + 0xDB4u;
        R[A3] = r32(0x800691ACu);
        R[S5] = R[S4] == R[S0];
        R[A0] = r32(R[S4] + 0x30); R[A1] = r32(R[S4] + 0x38); R[A2] = R[S5];
        DEAD(NO_V0);
        CALL(800302AC, 4, 800303D4);
        sp = R[SP];
        R[A0] = 0; R[A1] = 0x1300; R[A2] = 0; R[A3] = 0;
        w32(sp + 0x10, 0);
        DEAD(NO_V0);
        CALL(8001E34C, 4, 800303EC);
        R[S0] = THE_LEVEL;
        if (r32(R[S0] + 0xCC)) {
            R[S1] = 0;
            DEAD(NO_V0);
            CALL(8001AC74, 0, 80030408);
            R[A0] = r32(R[S0] + 0xCC); R[A1] = 0xFFFFFFFFu;
            DEAD(NO_V0);
            CALL(8001AE64, 2, 80030414);
            R[S3] = r32(r32(R[S0] + 0xCC) + 0x10);
            w32(R[S0] + 0xD0, 0xFFFFFFFFu);
            if (i32(R[S3] + 0x190) > 0) {
                R[S2] = 0x194;
                do {
                    R[S0] = R[S3] + R[S2];
                    R[A0] = R[S0]; R[A1] = 0;
                    DEAD(NO_V0);
                    CALL(8001440C, 2, 8003044C);
                    R[A1] = 1;
                    if (R[V0]) {
                        R[A0] = R[S0]; R[A2] = 0;
                        DEAD(NO_V0);
                        CALL(800142B4, 3, 80030460);
                        R[A0] = R[V0];
                        DEAD(NO_V0);
                        CALL(8002157C, 1, 80030468);
                    }
                    R[S1]++;
                    R[S2] += 4;
                } while ((int32_t)R[S1] < i32(R[S3] + 0x190));
            }
            R[A0] = R[S4] + 0xC4Cu;
            DEAD(NO_V0);
            CALL(80014788, 1, 80030484);
            R[A0] = r32(0x80061A84u);
            DEAD(NO_V0);
            CALL(800165F8, 1, 80030494);
        }
        v = THE_LEVEL;
        R[A0] = r32(v + 0xC4);
        R[S1] = 0;
        w32(v + 0xCC, 0);
        w32(v + 0xD4, 0);
        DEAD(NO_V0);
        CALL(8004F724, 1, 800304B0);
        DEAD(NO_V0);
        CALL(80026038, 0, 800304B8);
        for (i = 0; i < 0x300; i++) w32(MARKS + 4 * i, r32(R[S4] + 0x48 + 4 * i));
        R[S1] = 0x300;
        if (R[S5] == 0 && i32(GAME + 0x174) > 0) {
            p = MARKS + ((r32(GAME + 0x174) >> 8) << 2);
            w32(p, r32(p) & 0xFFFFFFFDu);
            p = MARKS + ((r32(GAME + 0x174) >> 8) << 2);
            w32(p, r32(p) | 8u);
            R[S1] = 0;
        } else {
            R[S1] = 0;
        }
        for (i = 0; i < 0x300; i++) w32(MARKS + 4 * i, r32(MARKS + 4 * i) & 0xFFFFFFFEu);
        R[S1] = 0x300;
        R[A0] = r32(r32(0x80061044u) + 8);
        DEAD(NO_V0);
        CALL(80020F04, 1, 80030588);
        sp = R[SP];
        R[S0] = sp + 0x18u;
        R[A0] = R[S0]; R[A1] = 1;
        w32(sp + 0x18, r32(R[S4] + 0x24));
        R[A2] = 1;
        DEAD(NO_V0);
        CALL(800142B4, 3, 800305A4);
        sp = R[SP];
        R[A2] = R[V0];
        v = r32(R[S4] + 0x28);
        R[A1] = r32(R[A2] + (((v << 1) + v + r32(r32(R[A2] + 0x10) + 0x184)) << 2) + 0x10);
        R[A3] = R[S5] ? 0x1A : 0x1B;
        R[A0] = R[A2]; R[A2] = r32(R[S4] + 0x2C);
        DEAD(NO_V0);
        CALL(800215E8, 4, 800305E8);
        R[A0] = R[S0]; R[A1] = 1;
        DEAD(NO_V0);
        CALL(8001440C, 2, 800305F4);
        sp = R[SP];
        if (r32(HERO_RECORD) == 0) {
            R[A0] = 0x80068ED0u; R[A1] = 0; R[A2] = 0; R[A3] = 0;
            w32(sp + 0x10, 0); w32(sp + 0x14, 1);
            DEAD(NO_V0);
            CALL(8001A42C, 4, 8003062C);
        }
        h = r32(HERO_RECORD);
        p = R[S4]; q = h + 0x60;
        do {
            t1 = r32(p); t2 = r32(p + 4); t3 = r32(p + 8); t4 = r32(p + 12);
            w32(q, t1); w32(q + 4, t2); w32(q + 8, t3); w32(q + 12, t4);
            p += 16; q += 16;
        } while (p != R[S4] + 0x20);
        w32(q, r32(p));
        h = r32(HERO_RECORD);
        v = r32(0x80065D5Cu);
        t1 = r32(h + 0xA8); t2 = r32(h + 0x70); t3 = r32(h + 0x58);
        w32(h + 0x18, v);
        w32(h + 0x110, 0); w32(h + 0x84, 0); w32(h + 0x88, 0); w32(h + 0x8C, 0); w32(h + 0x104, 0);
        w32(h + 0x94, t2);
        if (t3) { w32(t3 + 0x58, 0); w32(h + 0x58, 0); }
        w32(0x80069034u, 0);
        w32(GAME + 0x68, 0);
        w32(0x80060AB4u, 0);
        w32(GAME + 0x70, 0x0C01FFFFu);
        if (R[S5] == 0) {
            w32(GAME + 0x74, r32(GAME + 0x74) + 0x100);
            if (r32(R[S4] + 0x34)) w32(GAME + 0x210, 0);
            else w32(GAME + 0x210, r32(GAME + 0x210) + 0x100);
        } else if (r32(GAME + 0x74) == 0) {
            w32(GAME + 0x74, 0x100);
        }
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(8002FDC4, 1, 80030740);
        w32(GAME + 0x158, r32(R[S4] + 0xC48));
        w32(GAME + 0x308, r32(R[S4] + 0x3C));
        R[V0] = GAME;
        SPARE(COMPILED);
        return frame_out(0x40, 0x20, 6);
    default:
        return leave_it(pc);
    }
}
