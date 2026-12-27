/* What the players do, read once a picture (USA 80015798): each controller's bytes, as its library left them, made the
 * game's own record of 0x50 bytes at 0x80065BCC, one after the other (the word before is how many there are):
 *   +0x00  0 if it answered       +0x01  its kind             +0x02  its buttons, a bit clear for each pressed
 *   +0x06  a stick, x and y       +0x24  buttons just pressed +0x28  buttons down now, a bit set for each; and at +0x2C,
 *   +0x30, +0x34 those of the pictures before
 *   +0x38  the way asked for      +0x3C  how much             +0x40  the same by eighths of a turn, 8 for none
 *   +0x44  2 if its motors turn   +0x48  1 while it is to be told about its stick        +0x4C  what its two motors do
 * The stick, if there is one, says the way; the cross, if pressed, says it in its place; and a way with no cross pressed
 * is written among the buttons as if it were. While the game shows a recorded game (the word at GAME+0x204: 2 playing, 4
 * its end, 3 waiting for the player) the buttons come from the recording. In parts (parts.h). Names are guesses. */
#include "parts.h"
#include "n_object.h"

enum {
    PAUSED = 0x8006087C, SQUARE = 0x80065D5C, CROSS_WAYS = 0x8005BF00, SHOWN_TIME = 0x80061A7C,
    P_KIND = 1, P_BUTTONS = 2, P_X = 6, P_Y = 7, P_NEW = 0x24, P_DOWN = 0x28, P_WAY = 0x38, P_HOW_MUCH = 0x3C, P_EIGHTH = 0x40,
    P_MOTORS = 0x44, P_TELL = 0x48, P_MOTOR = 0x4C,
    ONLY_BUTTONS = 0x12, STICK = 0x53, TWO_STICKS = 0x73, NO_WAY = 8,
    G_RECORDED = GAME + 0x204, G_KEYS = GAME + 0x70, G_NEAR = GAME + 0x190, /* the last: the object told that the recording ended */
    RECORDING = 0x210, NEXT_STEP = 0x1E8, /* from gp: the recorded game, how many steps in its first word, 8 bytes each from STEPS on */
    STEPS = PAST_HELD + 0xC9C
};

/* Where a stick is, -128 to 127, from its byte, the middle and how far it goes to each side. The two axes do not
 * multiply by the same. (In the original a side of no length stops the game.) */
static uint32_t stick(uint32_t byte, uint32_t middle, uint32_t low, uint32_t high, int32_t by)
{
    int32_t v = (int32_t)(byte - middle), side = (int32_t)(v < 0 ? middle - low : high - middle);
    v = side ? (int32_t)((int64_t)(int32_t)((uint32_t)v * (uint32_t)by) / side) : 0;
    return (uint32_t)(v >= 0x7F ? 0x7F : v < -0x80 ? -0x80 : v);
}

/* The sixteen buttons with a bit set for each one down. */
static uint32_t buttons(uint32_t pad)
{
    uint32_t v = mem_r16(pad + P_BUTTONS);
    return ~(v >> 8 | v << 8) & 0xFFFF;
}

/* The one with a single stick has them elsewhere. */
static uint32_t as_the_usual(uint32_t v)
{
    return (v & 0xF961) | (v & 2) << 1 | (v & 4) << 5 | (v & 8) << 1 | (v & 0x10) >> 1 | (v & 0x80) >> 6;
}

static void one_less(uint32_t a) { uint32_t v = r32(a); if (v) w32(a, v - 1); }

/* The two motors: the small one on some of the pictures it has left, by the bits of a word, the big one as hard as the
 * first of two that is under way says. */
static void motors(uint32_t pad)
{
    uint32_t small = 0, big = 0, n;
    if (!(r32(GAME + 0xE0) & 2) && !r32(PAUSED) && !r32(G_RECORDED) && r32(GAME + 0xA4) == 0x100) {
        n = r32(GAME + 0x18C);
        if (n && r32(GAME + 0x164) >> ((n - 1) & 31) & 1) small = 0xFF;
        if (r32(GAME + 0x1F4)) big = mem_r8(GAME + 0x1F0);
        else if (r32(GAME + 0x220)) big = mem_r8(GAME + 0x224);
    }
    mem_w8(pad + P_MOTOR, small);
    mem_w8(pad + P_MOTOR + 1, big);
    if (!r32(PAUSED)) { one_less(GAME + 0x18C); one_less(GAME + 0x1F4); one_less(GAME + 0x220); }
}

static uint32_t recording_end(void) { uint32_t from = r32(R[GP] + RECORDING); return from + r32(from) * 8 + STEPS; }

/* One step of a recorded game: how long its picture took and its buttons. A button pressed by the player, or its end, ends it. */
static void recorded_step(uint32_t pad)
{
    uint32_t from = r32(R[GP] + RECORDING), pressed = r32(pad + P_DOWN), at;
    w32(pad + P_EIGHTH, NO_WAY); w32(pad + P_HOW_MUCH, 0);
    if (r32(R[GP] + NEXT_STEP) == from + STEPS) w32(r32(SHOWN_TIME) + 0x18, r32(from + STEPS - 4));
    at = r32(R[GP] + NEXT_STEP);
    w32(R[GP] + NEXT_STEP, at + 8);
    w32(pad + P_DOWN, r32(at + 4));
    if (!(pressed & 0x9F0 && !mem_r8(pad)) && at + 8 < recording_end()) return;
    if (r32(G_NEAR)) { w32(G_RECORDED, 4); w32(G_KEYS, r32(G_KEYS) & 0xFFFF6FF5); }
    else w32(G_RECORDED, 0);
}

uint32_t pads_read(uint32_t pc) /* s0 the pad's record, s4 which one, s5 its port, s6 its place; s2, s3 the stick, kept from pad to pad */
{
    static const uint16_t as_buttons[8] = { 0x1000, 0x3000, 0x2000, 0x6000, 0x4000, 0xC000, 0x8000, 0x9000 };
    uint32_t pad, v, w;
    switch (pc) {
    case 0:
        frame_in(0x48, 0x20, 9);
        R[S4] = 0;
        if (i32(PAD) <= 0) goto out;
        R[S7] = 1; R[S1] = GAME; R[S8] = 3; R[S6] = 0; R[S5] = 0;
    next:
        pad = R[S0] = PAD + 4 + R[S6];
        w32(pad + 0x34, r32(pad + 0x2C)); w32(pad + 0x2C, r32(pad + 0x28)); w32(pad + 0x30, r32(pad + 0x24));
        R[A0] = R[S5];
        CALL(80048F00, 1, 80015818);
        if (R[V0] == 6) {
            R[A0] = R[S5]; R[A1] = 1; R[A2] = 0;
            CALL(80048FC0, 3, 80015830);
            if (R[V0] != 7 && r32(R[S0] + P_TELL) == 1) {
                R[A0] = R[S5]; R[A1] = 1; R[A2] = 0;
                CALL(8004926C, 3, 80015858);
                w32(R[S0] + P_TELL, 0);
            }
            R[A0] = R[S5]; R[A1] = 0x800608EC;
            CALL(80049234, 2, 8001586C);
            w32(R[S0] + P_MOTORS, 2);
        } else w32(R[S0] + P_MOTORS, 0);
        pad = R[S0];
        if (mem_r8(pad)) { w32(pad + P_TELL, 1); goto read; }
        v = mem_r8(pad + P_KIND);
        if (v == ONLY_BUTTONS) {
            w32(pad + P_TELL, 1);
            mem_w8(pad, 1);
        } else if (v == STICK || v == TWO_STICKS) {
            R[S3] = stick(mem_r8(pad + P_X), r32(GAME + 0x2C0), r32(GAME + 0x2C8), r32(GAME + 0x2D0), 128);
            R[S2] = stick(mem_r8(pad + P_Y), r32(GAME + 0x2C4), r32(GAME + 0x2CC), r32(GAME + 0x2D4), 127);
            v = r32(SQUARE);
            R[A0] = R[S3]; R[A1] = R[S2];
            if (v && r32(r32(v + 0x10) + 0x2DC) & 0x200000) { /* a square where the way is helped */
                CALL(8004F794, 2, 80015A1C);
                R[A0] = R[V0] & 0xFFF; R[A1] = 0x200; R[A2] = 0x5000;
                CALL(8001FD58, 3, 80015A2C);
                w32(R[S0] + P_WAY, R[V0]);
            } else {
                CALL(8004F794, 2, 80015A40);
                w32(R[S0] + P_WAY, R[V0] & 0xFFF);
            }
            w32(R[S0] + P_EIGHTH, ((0x8FA - r32(R[S0] + P_WAY)) & 0xFFF) >> 9);
            R[A0] = R[S3] * R[S3] + R[S2] * R[S2];
            CALL(8003D9DC, 1, 80015A88);
            pad = R[S0];
            v = (uint32_t)((int32_t)(R[V0] << 8) >> 7);
            w32(pad + P_HOW_MUCH, v);
            if ((int32_t)v < 0x66) { w32(pad + P_HOW_MUCH, 0); w32(pad + P_EIGHTH, NO_WAY); }
            v = buttons(pad);
            w32(pad + P_DOWN, mem_r8(pad + P_KIND) == STICK ? as_the_usual(v) : v);
        } else {
            R[S2] = R[S3] = 0;
            w32(pad + P_HOW_MUCH, 0); w32(pad + P_EIGHTH, NO_WAY);
            w32(pad + P_DOWN, buttons(pad));
        }
        if (r32(pad + P_MOTORS) && !R[S4]) {
            motors(pad);
            R[A0] = R[S5]; R[A1] = pad + P_MOTOR; R[A2] = 2;
            CALL(800492B4, 3, 80015C84);
        }
    read:
        if (!R[S4]) {
            pad = R[S0];
            v = r32(G_RECORDED);
            if (v == 3) w32(pad + P_DOWN, 0);
            else if (v == 2) recorded_step(pad);
            else if (v == 4 && r32(GAME + 0x208) + 1 < 2) {
                w32(R[SP] + 0x18, r32(R[GP] + NEXT_STEP) >= recording_end()); /* seen to its end, or stopped */
                if (r32(G_NEAR)) {
                    R[A0] = 0; R[A1] = r32(G_NEAR); R[A2] = 0xE00; R[A3] = 1;
                    w32(R[SP] + 0x10, R[SP] + 0x18);
                    CALL(8001DB38, 4, 80015D38);
                    w32(G_KEYS, 0x108);
                    w32(G_RECORDED, 3);
                } else w32(G_RECORDED, 0);
            }
        }
        pad = R[S0];
        if ((!(r32(GAME + 0x84) & 0x10000) && !r32(PAUSED)) || (mem_r8(pad) && !r32(G_RECORDED))) { /* nobody to listen, or nobody there: only what is for the menus */
            w32(pad + P_HOW_MUCH, 0); w32(pad + P_EIGHTH, NO_WAY);
            w32(pad + P_DOWN, r32(pad + P_DOWN) & 0xFFFF0F13);
        }
        v = r32(pad + P_DOWN); /* up and down at once, left and right: the first of each */
        if (v & 0x1000) v &= ~0x4000u;
        if (v & 0x8000) v &= ~0x2000u;
        w32(pad + P_DOWN, v);
        w = v >> 12 & 15;
        if (w) {
            w = CROSS_WAYS + w * 16;
            w32(pad + P_EIGHTH, r32(w)); w32(pad + P_WAY, r32(w + 4)); w32(pad + P_HOW_MUCH, r32(w + 8));
            R[S3] = (uint32_t)(int32_t)(int8_t)mem_r8(w + 0xC);
            R[S2] = 0 - (uint32_t)(int32_t)(int8_t)mem_r8(w + 0xD);
        } else if (r32(pad + P_EIGHTH) < 8) w32(pad + P_DOWN, v | as_buttons[r32(pad + P_EIGHTH)]);
        if (!R[S4]) { /* for the scripts */
            w32(GAME + 0x250, r32(pad + P_HOW_MUCH)); w32(GAME + 0x254, r32(pad + P_WAY));
            w32(GAME + 0x2E4, R[S3]); w32(GAME + 0x2E8, 0 - R[S2]);
        } else if (R[S4] == 1) {
            w32(GAME + 0x300, R[S3]); w32(GAME + 0x304, 0 - R[S2]);
            w32(GAME + 0x25C, r32(pad + P_DOWN));
        }
        w32(pad + P_NEW, r32(pad + P_DOWN) & ~r32(pad + 0x2C) & 0xFFFF);
        R[S6] += 0x50; R[S4]++; R[S5] += 0x10;
        if ((int32_t)R[S4] < i32(PAD)) goto next;
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x48, 0x20, 9);
    default:
        return leave_it(pc);
    }
}
