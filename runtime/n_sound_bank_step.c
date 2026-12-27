/* The step that brings a music or sound bank in, one call for each picture while it goes (USA 80034D14). A state in the
 * word at gp + 0x2A0 (0: nothing; 1: the bank asked for is waiting for a few pictures; 2: its parts are being loaded,
 * page by page; 3: loaded and set up). Names are guesses. */
#include "parts.h"
#include "n_object.h"

/* a0 the bank's name (a word, 0x6396347F when there is none). Answers -1 while something else is being done (gp + 0x290
 * set), 0 when it is not done yet or is, and leaves s5 as the caller had it (USA 80034D14). */
uint32_t sound_bank_step(uint32_t pc)
{
    enum { NONE = 0x6396347Fu };
    uint32_t state, v;
    switch (pc) {
    case 0:
        frame_in(0x38, 0x18, 7);
        R[S4] = R[A0];
        R[S6] = (int16_t)mem_r16(R[GP] + 0x2A4u) == -1;
        if (r32(R[GP] + 0x290u)) { R[V0] = 0xFFFFFFFFu; goto out; }
        state = r32(R[GP] + 0x2A0u);
        if (state == 1) {
            v = r32(R[GP] + 0x1A4u);
            w32(R[GP] + 0x1A4u, v + 1);
            if ((int32_t)v < 3) { R[V0] = 0; goto out; }
            R[S0] = NONE;
            w32(R[GP] + 0x1A4u, 0);
            if (r32(R[GP] + 0x280u) != R[S0]) {
                R[A0] = (uint32_t)i16(R[GP] + 0x2A6u);
                DEAD(NO_V0);
                CALL(80052DD4, 1, 80034DAC);
                R[A0] = R[SP] + 0x10u; R[A1] = 1;
                w32(R[SP] + 0x10, r32(R[GP] + 0x280u));
                DEAD(NO_V0);
                CALL(8001440C, 2, 80034DC0);
            }
            if (r32(R[S4]) == R[S0]) {
                w32(R[GP] + 0x280u, R[S0]);
                R[V0] = 0;
                goto out;
            }
            R[A0] = R[S4]; R[A1] = 1; R[A2] = 1;
            DEAD(NO_V0);
            CALL(800142B4, 3, 80034DDC);
            R[S2] = R[V0];
            R[S0] = 0;
            R[S3] = NONE;
            R[S1] = 8;
            w32(R[GP] + 0x280u, r32(R[S2] + 4));
            for (;;) {
                R[A0] = r32(R[S2] + 0x10);
                if (r32(R[A0] + (R[S0] << 2) + 8) != R[S3]) {
                    R[A0] += R[S1]; R[A1] = 0; R[A2] = 1;
                    DEAD(NO_V0);
                    CALL(800142B4, 3, 80034E20);
                }
                R[S0]++;
                R[S1] += 4;
                if (!((int32_t)R[S0] < 7)) break;
            }
        }
        v = r32(R[S4]);
        if (v == NONE) {
            w32(R[GP] + 0x280u, v);
            w32(R[GP] + 0x2A0u, 0);
            R[V0] = 0;
            goto out;
        }
        R[A0] = R[S4]; R[A1] = 1; R[A2] = 0;
        w32(R[GP] + 0x2A0u, 2);
        DEAD(NO_V0);
        CALL(800142B4, 3, 80034E78);
        R[S2] = R[V0];
        R[S0] = 0;
        R[S3] = NONE;
        R[S1] = 8;
        w32(R[GP] + 0x198u, 0);
        for (;;) {
            R[A0] = r32(R[S2] + 0x10);
            if (r32(R[A0] + (R[S0] << 2) + 8) != R[S3]) {
                R[A0] += R[S1]; R[A1] = 0;
                DEAD(NO_V0);
                CALL(8001440C, 2, 80034EB4);
                if (R[V0] == 0) { R[V0] = 0; goto out; }
            }
            R[S0]++;
            R[S1] += 4;
            if (!((int32_t)R[S0] < 7)) break;
        }
        R[S0] = (uint32_t)i16(R[GP] + 0x2A4u);
        w32(R[GP] + 0x2A0u, 3);
        mem_w16(R[GP] + 0x284u, mem_r16(r32(R[S2] + 0x10)));
        R[A1] = 1;
        if (R[S0] == 0xFFFFFFFFu) {
            R[A0] = r32(R[S2] + 0x10) + 4u; R[A2] = 1;
            DEAD(NO_V0);
            CALL(800142B4, 3, 80034F00);
            R[A0] = r32(R[V0] + 0x14); R[A1] = 0xFFFFFFFFu; R[A2] = r32(0x80061A60u);
            DEAD(NO_V0);
            CALL(8005AF3C, 3, 80034F14);
            mem_w16(R[GP] + 0x2A4u, R[V0] & 0xFFFF);
            R[A0] = (uint32_t)(int32_t)(int16_t)R[V0];
            if (R[A0] == R[S0]) {
                DEAD(NO_V0);
                CALL(80048040, 1, 80034F30);
            }
            DEAD(NO_V0);
            CALL(8005AE6C, 1, 80034F38);
            mem_w16(R[GP] + 0x2A4u, R[V0] & 0xFFFF);
            R[V0] = (uint32_t)(int32_t)(int16_t)R[V0];
            if (R[V0] == R[S0]) {
                R[A0] = 0xFFFFFFFFu;
                DEAD(NO_V0);
                CALL(80048040, 1, 80034F54);
            }
            DEAD(NO_V0);
            CALL(80055480, 0, 80034F5C);
        }
        R[A0] = r32(R[S2] + 0x18); R[A1] = (uint32_t)i16(R[GP] + 0x2A4u); R[A2] = (uint32_t)i16(R[GP] + 0x284u);
        DEAD(NO_V0);
        CALL(80053418, 3, 80034F70);
        mem_w16(R[GP] + 0x2A6u, R[V0] & 0xFFFF);
        if ((int16_t)R[V0] == -1) {
            R[A0] = 0xFFFFFFFFu;
            DEAD(NO_V0);
            CALL(80048040, 1, 80034F90);
        }
        R[S0] = 0;
        if (i16(R[GP] + 0x284u) > 0) {
            R[S1] = 0x8006CFC8u;
            do {
                R[A0] = R[S1];
                if (R[S6]) {
                    R[A2] = R[S0];
                    R[A1] = (uint32_t)((int32_t)(mem_r16(R[GP] + 0x27Au) << 16) >> 23);
                    R[A3] = R[S5];
                    R[A1] |= R[A1] << 16;
                    DEAD(NO_V0);
                    CALL(80035224, 4, 80034FD0);
                } else {
                    R[A1] = 0; R[A2] = R[S0]; R[A3] = R[S5];
                    DEAD(NO_V0);
                    CALL(80035224, 4, 80034FE8);
                    R[A3] = A_SECOND;
                    R[A0] = (uint32_t)i16(R[GP] + 0x2A6u);
                    R[A2] = (uint32_t)((int32_t)(mem_r16(R[GP] + 0x27Au) << 16) >> 23);
                    R[A1] = (uint32_t)i16(R[S1]);
                    DEAD(NO_V0);
                    CALL(80052F60, 4, 80035004);
                }
                R[S1] += 0x14;
                R[S0]++;
            } while ((int32_t)R[S0] < i16(R[GP] + 0x284u));
        }
        R[A0] = 0x8006CFC8u; R[A1] = 0; R[A2] = 0;
        DEAD(NO_V0);
        CALL(800352FC, 3, 80035030);
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x38, 0x18, 7);
    default:
        return leave_it(pc);
    }
}

/* Once a picture: where the bank loading is (gp + 0x2A0) decides what is done. State 4 counts (gp + 0x194) a second of pictures
 * down, then back to state 1; state 3 sees whether the bank asked for (a0, a word or a pointer to one) is still the one
 * held at gp + 0x280, and if not and nothing blocks it, tells the library to fade the old (800531E8) and goes to state
 * 4 with the bank kept at gp + 0x198; states 1 and 2 go on loading (sound_bank_step); state 3 asks the library to go on
 * playing (8005AA14, or 8005AA28 when the word at 0x80068F7C is 0) (USA 80035078). */
uint32_t sound_bank_driver(uint32_t pc)
{
    uint32_t a0, state, h;
    switch (pc) {
    case 0:
#if LATER_DISC /* keeps nothing: a0 is still what it was at each place that asks for it */
#define ASKED R[A0]
        frame_in(0x18, 0x10, 0);
#else
#define ASKED R[S0]
        frame_in(0x18, 0x10, 1);
#endif
        state = r32(R[GP] + 0x2A0u);
        ASKED = R[A0];
        if (state == 0) goto out;
        if (state == 4) {
            h = mem_r16(R[GP] + 0x194u);
            if (h != 0) {
                mem_w16(R[GP] + 0x194u, (h - 1) & 0xFFFF);
                if ((((h - 1) & 0xFFFF)) != 0) goto not_four;
            }
            w32(R[GP] + 0x2A0u, 1);
        }
    not_four:
        state = r32(R[GP] + 0x2A0u);
        if (state == 3) {
            a0 = r32(ASKED);
            if (a0 & 1) { if (r32(R[GP] + 0x280u) == a0) goto again; }
            else if (r32(R[GP] + 0x280u) == r32(a0 + 4)) goto again_reload;
            if (!r32(R[GP] + 0x290u) && (int16_t)mem_r16(R[GP] + 0x2A4u) != -1 && !r32(R[GP] + 0x198u)) {
#if LATER_DISC
                w32(R[GP] + 0x198u, ASKED);
                if (r32(r32(0x80061044u) + 8u) == 0x3C) { w32(R[GP] + 0x2A0u, 1); goto out; } /* in that level, at once */
#endif
                R[A3] = A_SECOND;
                R[A0] = (uint32_t)i16(R[GP] + 0x2A6u);
                R[A2] = (uint32_t)((int32_t)(mem_r16(R[GP] + 0x27Au) << 16) >> 23);
                R[A1] = (uint32_t)i16(0x8006CFC8u);
                DEAD(NO_V0);
                CALL(800531E8, 4, 80035160);
                mem_w16(R[GP] + 0x194u, A_SECOND);
#if !LATER_DISC
                w32(R[GP] + 0x198u, R[S0]);
#endif
                w32(R[GP] + 0x2A0u, 4);
                goto out;
            }
        again_reload:
            state = r32(R[GP] + 0x2A0u);
            goto have_state;
        }
    again:
        state = r32(R[GP] + 0x2A0u);
    have_state:
        if ((int32_t)state <= 0) goto out;
        if ((int32_t)state < 3) {
            R[A0] = ASKED;
            DEAD(NO_V0);
            CALL(80034D14, 1, 800351AC);
            goto out;
        }
        if (state != 3) goto out;
        if (r32(0x80068F7Cu)) {
            DEAD(NO_V0);
            CALL(8005AA14, 0, 800351CC);
        } else {
            DEAD(NO_V0);
            CALL(8005AA28, 0, 800351DC);
        }
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, LATER_DISC ? 0 : 1);
    default:
        return leave_it(pc);
    }
}
