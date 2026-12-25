/* What the game does when a level (or a part of one) starts, once the position of the start is known (USA 80021084).
 * It clears some counters, picks which start square to use (by a small table of pairs: a key and a square, ended by a
 * negative key; or the one kept from before), clears the work areas, finds the square's entry and gives it to the
 * function that sets up the camera there. If the first record already holds the sentinel it only clears one word. A level made
 * for another version of the program (its number is not the program's) stops the game there for good, as in the original:
 * the pictures and the music would go on, and no more. Names are guesses. */
#include "parts.h"
#include "n_object.h"

int entries_marked(void), reference_release_refs(void);
uint32_t level_begin(uint32_t pc);

enum { SETUP = 0x80061030, SENTINEL = 0x6396347F };

uint32_t level_begin(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t s0, a0, sq;
        frame_in(0x30, 0x10, 6);
        w32(GAME + 0x204u, 0);
        if (r32(r32(SETUP + 0x10u)) == SENTINEL) {
            w32(r32(SETUP + 0x14u) + 4u, 0);
            goto finish;
        }
        w32(R[GP] + 0x238u, 0);
        w32(R[GP] + 0x23Cu, 0);
        w32(GAME + 0x70u, 0x0C01FFFFu);
        w32(GAME + 0x84u, 0x0C01FFFFu);
        s0 = r32(GAME + 0x26Cu);
        R[S5] = 0;
        if (r32(r32(SETUP + 0x14u) + 8u) != r32(R[GP] + 0x244u)) {
            R[S0] = s0;
            R[V0] = r32(R[GP] + 0x244u);
            R[V1] = r32(r32(SETUP + 0x14u) + 8u);
            R[A1] = SETUP;
            R[A2] = GAME;
            __attribute__((fallthrough));
    case 0x800210FC:
            SPARE(COMPILED);
            return 0x800210FCu; /* the same place, a turn later */
        }
        if (r32(r32(SETUP + 0x14u) + 8u) == 2) {
            s0 = 2;
            if ((r32(GAME + 0x1C8u) & 1u) == 0) {
                a0 = r32(GAME + 0x1C4u);
                if (a0 == 0x63) a0 = r32(GAME + 0xB0u);
                if (a0 != 0x63) a0 = (uint32_t)((int32_t)a0 >> 8);
                sq = 0x8005C5E8u;
                for (;;) {
                    int32_t key = (int8_t)mem_r8(sq);
                    sq++;
                    s0 = (uint32_t)(int32_t)(int8_t)mem_r8(sq);
                    if (key < 0) { s0 = 1; break; }
                    sq++;
                    if ((uint32_t)key == a0) break;
                }
            }
        }
        R[S1] = SETUP;
        R[S4] = GAME;
        w32(GAME + 0x26Cu, s0);
        if (!((int32_t)s0 < (int32_t)r32(r32(SETUP + 0x14u)))) {
            s0 = 0;
            w32(GAME + 0x26Cu, 0);
        }
        R[S0] = s0;
        R[A0] = 0x8006B688u;
        R[A1] = 0;
        R[A2] = 0xC00;
        DEAD(NO_V0);
        CALL(80048100, 3, 800211C8);
        R[A0] = r32(r32(SETUP + 0x14u) + 8u);
        entries_marked();
        DEAD(NO_V0);
        CALL(800188EC, 0, 800211E4);
        R[S5] = 0;
        R[A1] = 1;
        if (r32(R[GP] + 0xB0u) == 1) {
            uint32_t at = r32(SETUP + 0x14u) + R[S0] * 24u;
            w32(R[GP] + 0xB0u, 0);
            w32(at + 0x2DCu, r32(0x80065DD8u + 0x24u));
            w32(at + 0x2E0u, r32(0x80065DD8u + 0x28u));
            R[S5] = r32(0x80065DD8u + 0x2Cu);
        }
        w32(0x80065C90u + 0xCCu, 0);
        w32(0x80065C90u + 0xD4u, 0);
        w32(0x80065C90u + 0xE0u, 0);
        R[S2] = R[S0] * 24u;
        R[S3] = R[S2] + 0x2DCu;
        R[A0] = r32(SETUP + 0x14u) + R[S3];
        R[A1] = 1;
        R[A2] = 1;
        DEAD(NO_V0);
        CALL(800142B4, 3, 80021268);
        R[S0] = R[V0];
        w32(0x80060A64u, SENTINEL);
        if (r32(R[S4] + 0xA4u) == 0x600) {
            R[A0] = 0x80060A64u;
            DEAD(NO_V0);
            CALL(80030940, 1, 8002129C);
        }
        {
            uint32_t a = R[S0], t = r32(SETUP + 0x14u) + R[S2], k = r32(t + 0x2E0u), tab = r32(r32(a + 0x10u) + 0x184u);
            R[A0] = a;
            R[A2] = R[S5];
            R[A1] = r32(a + ((k * 3u + tab) << 2) + 0x10u);
            R[A3] = 0;
        }
        DEAD(NO_V0);
        CALL(800215E8, 4, 800212D8);
        R[A0] = r32(SETUP + 0x14u) + R[S3];
        R[A1] = 1;
        reference_release_refs();
    finish:
        R[V0] = 0xFFFFFF01u;
        w32(R[GP] + 0xB4u, 0);
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 6);
    }
    default:
        return leave_it(pc);
    }
}
