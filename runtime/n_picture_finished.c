/* The end of a picture (USA 80016634): the last things put over it (the fade to black, the shake, the plain colour of the
 * sky, the pictures' whirl), the sounds moved on, and then, when what is being drawn has been drawn and its time on the
 * screen has passed, the two pictures change places and the drawing of the one just made begins. a0: 1 for a picture of
 * waiting, with no sky and no sounds. In parts (parts.h). Names are guesses.
 *
 * The record at 0x80061A78 has three pictures' addresses: at +4 the one the clock was last read for, at +8 the one shown or
 * being drawn, at +0xC the one being made. In each: +0xC, 1 when its order table was emptied; +0x10 when it was handed
 * over, by the finest clock; +0x14 when the wait for it began; +0x18 how long it lasts; +0x1C the frame it was handed over. */
#include "parts.h"
#include "n_object.h"

enum {
    PICTURES = 0x80061A78, TIMED = PICTURES + 4, SHOWN = PICTURES + 8, MADE = PICTURES + 0xC,
    PAUSED = 0x8006087C, FINE_CLOCK = 0x8003AE8C, FADE = 0x800690A0, WHIRL = 0x800691FC, CAMERA = 0x80065C90, LOADING = 0x80061054,
    G_SHAKE = GAME + 0x184, G_WAITS = GAME + 0x204,
    FRAME = 0x70, SHAKE_BEFORE = 0x88, CLOCK_OFF = 0x8C, NEXT_STEP = 0x1E8 /* from gp */
};
#define TIMER 0xF2000002u

/* A rectangle's colour, for rectangle_command: three numbers in the stack. */
static void colour(uint32_t c)
{
    uint32_t sp = R[SP];
    w32(sp + 0x10, c & 0xFF); w32(sp + 0x14, c >> 8 & 0xFF); w32(sp + 0x18, c >> 16 & 0xFF);
}

/* The rest of what a question for rows (80032710) takes, in the stack. */
static void rows_asked(uint32_t what, uint32_t how, uint32_t to)
{
    uint32_t sp = R[SP];
    R[A0] = r32(CAMERA + 0xD8); R[A1] = what; R[A2] = r32(CAMERA + 0xE0); R[A3] = 0;
    w32(sp + 0x10, 0); w32(sp + 0x14, how); w32(sp + 0x18, to); w32(sp + 0x1C, 0); w32(sp + 0x20, 0);
}

uint32_t picture_finished(uint32_t pc)
{
    uint32_t v, p;
    int32_t left;
    switch (pc) {
    case 0:
        frame_in(0x50, 0x30, 6);
        R[S5] = R[A0];
        R[S0] = PICTURES;
        p = r32(MADE);
        if (!r32(p + 0xC)) {
            R[A0] = p + 0x20; R[A1] = 0x800;
            CALL(8003AC44, 2, 80016680);
            w32(r32(MADE) + 0xC, 1);
        }
        if (!r32(PAUSED) && r32(GAME + 0x84) & 0x1000) w32(GAME + 0x19C, r32(GAME + 0x19C) + 1);

        /* The fade: from 256 down to 0 the picture comes back, from -256 up to 0 it goes; then -2 and at last -1, all
         * black, unless what is switched on says it is not to stay so. */
        R[S0] = 0x80070000;
        R[S1] = FADE;
        left = i32(FADE);
        if (left) {
            if (r32(PAUSED) == 1) ;
            else if (left > 0) {
                if (!r32(PAUSED)) { left = (int32_t)((uint32_t)left - r32(FADE + 4)); w32(FADE, left < 0 ? 0 : left); }
                R[A0] = r32(FADE);
                CALL(800176A0, 1, 80016728);
            } else if (left >= -2) {
                R[A0] = 0x100;
                CALL(800176A0, 1, 80016740);
                if (!r32(PAUSED)) w32(FADE, 0xFFFFFFFF);
            } else {
                if (!r32(PAUSED)) w32(FADE, (uint32_t)left + r32(FADE + 4));
                R[A0] = r32(FADE) + 0x100;
                CALL(800176A0, 1, 80016780);
                if (!r32(FADE) && !(r32(GAME + 0x84) & 0x400000)) w32(FADE, (uint32_t)-2);
            }
        }

        R[S0] = GAME;
        R[A0] = r32(G_SHAKE); R[A1] = r32(R[GP] + SHAKE_BEFORE);
        CALL(80017834, 2, 800167C4);
        w32(R[GP] + SHAKE_BEFORE, r32(G_SHAKE));

        /* The sky: one colour (s1 = 1, s2), or two (2, s2 above and s4 below) that meet at line s3, which goes up and down
         * with where the camera looks. */
        if (!R[S5] && r32(GAME + 0x84) & 0x2000) {
            R[S1] = 1; R[S2] = 0;
            R[S0] = CAMERA;
            if (r32(CAMERA + 0xCC)) {
                rows_asked(0x1FA, 0, 0);
                CALL(80032710, 4, 8001682C);
                p = R[V0];
                if (p) {
                    R[S1] = r32(p); R[S2] = r32(p + 4);
                    if (R[S1] == 2) {
                        R[S4] = r32(p + 8);
                        rows_asked(0x1F9, 3, R[SP] + 0x28);
                        CALL(80032710, 4, 8001687C);
                        R[S3] = R[V0] ? (uint32_t)i16(R[V0]) : 0;
                    }
                }
            }
            if (R[S1] == 2) {
                R[S0] = CAMERA + 0x60;
                R[A0] = r32(CAMERA + 0x6C);
                CALL(8003C2F0, 1, 800168A8);
                v = r32(R[S0] + 0x64) * (R[V0] * 170);
                R[S3] = (uint32_t)((int32_t)v >> 20) - (R[S3] - MIDDLE_LINE);
                v = r32(G_SHAKE);
                if (v) R[S3] -= (uint32_t)((int32_t)(v * 120) >> 3);
                if ((int32_t)R[S3] < 0) { R[S2] = R[S4]; R[S1] = 1; }
                else if ((int32_t)R[S3] >= TALL - 1) R[S1] = 1;
            }
            if (R[S1] == 1) {
                R[A0] = 0; R[A1] = 0; R[A2] = 0x200; R[A3] = TALL;
                colour(R[S2]);
                goto one_colour;
            }
            if (R[S1] == 2) {
                R[S0] = R[S3] + 1;
                R[A0] = 0; R[A1] = 0; R[A2] = 0x200; R[A3] = R[S0];
                colour(R[S2]);
                CALL(80016CE4, 4, 80016994);
                R[A0] = 0; R[A1] = R[S0]; R[A2] = 0x200; R[A3] = TALL - 1 - R[S3];
                colour(R[S4]);
            one_colour:
                CALL(80016CE4, 4, 800169CC);
            }
        }

        v = r32(WHIRL);
        R[S1] = WHIRL;
        if ((int32_t)v >= 0) {
            w32(WHIRL, v + 1);
            R[A0] = v;
            CALL(8001742C, 1, 800169EC);
        }
        if (!R[S5]) {
            CALL(80034310, 0, 800169FC);
        }

        /* Until the drawing of the one before has ended; then they change places. */
        R[S0] = PICTURES;
        w32(r32(SHOWN) + 0x14, r32(FINE_CLOCK));
        R[A0] = 0;
        CALL(8004C600, 1, 80016A1C);
        w32(GAME + 0x10C, r32(G_WAITS) ? PAL(0x11, 0x14) : r32(FINE_CLOCK) - r32(r32(SHOWN) + 0x10));
        if (!r32(LOADING)) {
            v = r32(SHOWN);
            w32(TIMED, v); w32(SHOWN, r32(MADE)); w32(MADE, v);
        }
        R[S0] = PICTURES;
        if (r32(R[GP] + FRAME) - r32(r32(TIMED) + 0x1C) < 2) { /* two frames for each picture at least */
            R[A0] = 0;
            CALL(8004B2A8, 1, 80016AB0);
            if (r32(FINE_CLOCK) - r32(r32(TIMED) + 0x10) < PAL(0x19, 0x1E)) {
                R[A0] = 0;
                CALL(8004B2A8, 1, 80016ADC);
            }
        }

        /* The finest clock comes from a timer's interrupt; while a film plays there is none, and each picture counts the same. */
        if (r32(GAME + 0x84) & 0x200000) {
            if (!r32(R[GP] + CLOCK_OFF)) {
                CALL(80048C38, 0, 80016B0C);
                R[A0] = TIMER;
                CALL(80048DDC, 1, 80016B18);
                CALL(80048C48, 0, 80016B20);
            }
            w32(R[GP] + CLOCK_OFF, 1);
            CALL_AT(0x8006F9B8u, 0, 80016B30);
            w32(FINE_CLOCK, r32(FINE_CLOCK) + PICTURE_TIME);
        } else {
            if (r32(R[GP] + CLOCK_OFF)) {
                CALL(80048C38, 0, 80016B68);
                R[A0] = TIMER;
                CALL(80048DAC, 1, 80016B74);
                CALL(80048C48, 0, 80016B7C);
            }
            w32(R[GP] + CLOCK_OFF, 0);
        }
        CALL(80048C38, 0, 80016B88);
        R[S1] = GAME; R[S0] = PICTURES;
        if (r32(G_WAITS) == 2) w32(FINE_CLOCK, r32(r32(R[GP] + NEXT_STEP))); /* a recorded game brings its own */
        w32(r32(SHOWN) + 0x10, r32(FINE_CLOCK));
        w32(r32(SHOWN) + 0x1C, r32(R[GP] + FRAME));
        CALL(80048C48, 0, 80016BE0);
        p = r32(TIMED);
        w32(p + 0x18, r32(r32(SHOWN) + 0x10) - r32(p + 0x10));
        p = r32(TIMED);
        if (r32(p + 0x18) - (PICTURE_TIME - 1) < 3) w32(p + 0x18, PICTURE_TIME); /* near enough to two frames is two frames */
        mem_w16(r32(TIMED) + 0x2028, mem_r16(GAME + 0x1CC));
        R[A0] = r32(TIMED) + 0x2020;
        CALL(8004CE30, 1, 80016C3C);
        R[A0] = r32(SHOWN) + 0x2034;
        CALL(8004CC64, 1, 80016C48);

        /* A picture made just after a level was entered is not drawn: its textures may not be there. */
        if (i32(LOADING) > 0) w32(LOADING, r32(LOADING) - 1);
        if (!r32(LOADING)) {
            if (r32(GAME + 0x84) & 0x40000) { CALL_AT(0x8006EC9Cu, 0, 80016C90); }
            R[A0] = r32(SHOWN) + 0x20;
            CALL(8004CBF4, 1, 80016C9C);
        }
        R[A0] = r32(MADE);
        CALL(8001660C, 1, 80016CAC);
        w32(GAME + 0x84, r32(GAME + 0x70)); /* what is asked to be on is on from the next one */
        SPARE(COMPILED | NO_V0);
        return frame_out(0x50, 0x30, 6);
    default:
        return leave_it(pc);
    }
}
