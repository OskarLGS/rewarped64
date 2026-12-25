/* The music player's calls that change a track as a whole (USA 80054FD4 to 80057E48): start, pause, rewind, advance by
 * a number of ticks, reset, and the small switches of the library. The layout of players and tracks is in
 * n_music_player.c; the track's flag word at +0x98 has the bits 0 (playing), 1 (stopped), 2 (rewound), 3 (paused), 8, 9
 * (finished, or to be left alone) and 10. Names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"

enum { PLAYERS = 0x8006D7F0, FLAGS = 0x98, TRACK_SIZE = 0xB0, CHIP = 0x8005FEBC, TRANSFER_FLAG = 0x8005FEF0 };

static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }
static uint32_t track(uint32_t player, uint32_t t) { return r32(PLAYERS + s16(player) * 4) + s16(t) * TRACK_SIZE; }

/* A track let go on again: unless it is finished (bits 9 or 2) or stopped for good (bit 8), the stopped bit goes, and
 * the paused and playing ones come on (USA 8005500C; 800550D0 is the same with its two numbers made 16-bit). */
static uint32_t resume(uint32_t rec)
{
    uint32_t f = r32(rec + FLAGS);
    if (f & 0x204) return f & 0x100;
    if (f & 0x100) return 0xFFFFFFFDu;
    w32(rec + FLAGS, f & ~2u);
    w32(rec + FLAGS, r32(rec + FLAGS) | 8);
    f = r32(rec + FLAGS) | 1;
    w32(rec + FLAGS, f);
    return f;
}
int track_resumed(void) { R[V0] = resume(track(R[A0], R[A1])); SPARE(COMPILED); return 1; }
int track_resumed_signed(void) { R[V0] = resume(track(R[A0], R[A1])); SPARE(COMPILED); return 1; }

/* A track taken back to its start (the three places it keeps in +0, +8 and +0xC set to its first, +4), its flag bits
 * 9 and 2 cleared, how many turns it makes (a3) kept at +0x20. a2 1: it plays (bit 0 on, its marker bytes set, and
 * the library's start of the track, 80059C54, with its two halves from +0x58 and +0x5A); a2 0: it is stopped (bit 1);
 * anything else only that (USA 800550FC; 80054FD4 makes its numbers 16-bit first). */
uint32_t track_rewound(uint32_t pc)
{
    uint32_t rec, a2, f, both;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        rec = track(R[A0], R[A1]);
        a2 = R[A2] & 0xFF;
        both = s16(R[A0] | R[A1] << 8);
        w32(rec, r32(rec + 4)); w32(rec + 8, r32(rec + 4)); w32(rec + 0xC, r32(rec + 4));
        f = r32(rec + FLAGS) & ~0x204u;
        w32(rec + FLAGS, f);
        mem_w8(rec + 0x20, R[A3]);
        R[V0] = 1;
        if (a2 == 1) {
            w32(rec + FLAGS, f | 1);
            R[A0] = both; R[A1] = mem_r16(rec + 0x58); R[A2] = mem_r16(rec + 0x5A); R[A3] = 1;
            mem_w8(rec + 0x21, 0); mem_w8(rec + 0x14, 1);
            DEAD(NO_V0);
            CALL(80059C54, 4, 800551DC);
        } else if (a2 == 0) {
            w32(rec + FLAGS, f | 2);
            R[V0] = f | 2;
        }
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
uint32_t track_rewound_signed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = s16(R[A0]); R[A1] = s16(R[A1]); R[A2] &= 0xFF; R[A3] = s16(R[A3]);
        DEAD(NO_V0);
        CALL(800550FC, 4, 80054FFC);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The timer's set-up (80055218) asked for with 1 (USA 80055480). */
uint32_t timer_set_up_asked(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = 1;
        DEAD(NO_V0);
        CALL(80055218, 1, 80055490);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Moves a track on: its time to the next event (+0x90) is compared with the length of a step (the half at +0x54): longer,
 * and it only runs down (by the step, or, with the half at +0x52 counting down, a step at a time: at 0 it is set
 * again from +0x54 and the wait loses 1); else events are taken (800562A4) until they have used up the step, and what is
 * over is kept (USA 80055F58; 80055F2C is the same with 16-bit numbers). */
uint32_t track_advanced(uint32_t pc)
{
    uint32_t rec, step, wait, left, c, v;
    switch (pc) {
    case 0:
        frame_in(0x38, 0x20, 4);
        R[S3] = R[A0] << 16; R[S2] = R[A1] << 16;
        R[S1] = rec = track(R[A0], R[A1]);
        step = s16(mem_r16(rec + 0x54));
        wait = r32(rec + 0x90);
        left = wait - step;
        if ((int32_t)left > 0) {
            c = s16(mem_r16(rec + 0x52));
            R[V0] = c;
            if ((int32_t)c > 0) { mem_w16(rec + 0x52, c - 1); R[V0] = c - 1; }
            else if (c == 0) { mem_w16(rec + 0x52, step); R[V0] = r32(rec + 0x90) - 1; w32(rec + 0x90, R[V0]); }
            else w32(rec + 0x90, left);
            goto out;
        }
        R[S0] = wait;
        for (;;) {
            R[A0] = (uint32_t)((int32_t)R[S3] >> 16); R[A1] = (uint32_t)((int32_t)R[S2] >> 16);
            DEAD(NO_V0);
            CALL(800562A4, 2, 80056018);
            rec = R[S1];
            v = r32(rec + 0x90);
            if (v == 0) continue;
            step = s16(mem_r16(rec + 0x54));
            R[S0] += v;
            if ((int32_t)R[S0] < (int32_t)step) continue;
            R[V0] = R[S0] - step;
            w32(rec + 0x90, R[V0]);
            break;
        }
    out:
        SPARE(COMPILED);
        return frame_out(0x38, 0x20, 4);
    default:
        return leave_it(pc);
    }
}
uint32_t track_advanced_signed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = s16(R[A0]); R[A1] = s16(R[A1]);
        DEAD(NO_V0);
        CALL(80055F58, 2, 80055F48);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A track marked as ready: a byte at +0x14 set, and the paused bit (3) taken off (USA 80056744). */
int track_unpaused(void)
{
    uint32_t rec = track(R[A0], R[A1]);
    mem_w8(rec + 0x14, 1);
    w32(rec + FLAGS, r32(rec + FLAGS) & ~8u);
    R[V0] = rec;
    SPARE(COMPILED);
    return 1;
}

/* A track brought back to how it is at the start: its flag bits 0, 1, 3 and 10 off and bit 2 on, the library told to
 * (8005A284, with the player and track side by side), the half at 0x8006E818 cleared, then the fields: the wait (+0x90,
 * +0x94) from +0x84 and +0x8C, the step from +0x56, the places from +4, every byte of the channels' tables
 * (+0x37 + channel its number, +0x27 + channel 0x40, +0x60 + 2 * channel 0x7F), and +0x5C, +0x5E 0x7F
 * (USA 800567A4; 80056950 makes the two numbers 16-bit first). */
uint32_t track_reset(uint32_t pc)
{
    uint32_t rec, i;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = rec = track(R[A0], R[A1]);
        w32(rec + FLAGS, (r32(rec + FLAGS) & ~0x40Bu) | 4);
        R[A0] = s16(R[A0] | R[A1] << 8);
        DEAD(NO_V0);
        CALL(8005A284, 1, 8005686C);
        rec = R[S0];
        mem_w16(0x8006E818u, 0); /* 80057650 */
        w32(rec + 0x90, r32(rec + 0x84));
        w32(rec + 0x94, r32(rec + 0x8C));
        mem_w16(rec + 0x54, mem_r16(rec + 0x56));
        w32(rec, r32(rec + 4)); w32(rec + 8, r32(rec + 4));
        for (i = 0x14; i <= 0x21; i++) if (i != 0x20) mem_w8(rec + i, 0);
        w32(rec + 0x88, 0);
        for (i = 0; i < 16; i++) {
            mem_w8(rec + 0x37 + i, i);
            mem_w8(rec + 0x27 + i, 0x40);
            mem_w16(rec + 0x60 + i * 2, 0x7F);
        }
        mem_w16(rec + 0x5C, 0x7F); mem_w16(rec + 0x5E, 0x7F);
        R[V0] = 0x7F;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}
uint32_t track_reset_signed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = s16(R[A0]); R[A1] = s16(R[A1]);
        DEAD(NO_V0);
        CALL(800567A4, 2, 8005696C);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The range of a track (two halves, kept at +0x58 and +0x5A), or, while it is playing (the flag word is exactly 1),
 * the library's start (80059C54) with them (USA 80056DAC). */
uint32_t track_range_set(uint32_t pc)
{
    uint32_t rec;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        rec = track(R[A0], R[A1]);
        R[V0] = 1;
        if (r32(rec + FLAGS) == 1) {
            R[A0] = s16(R[A0] | R[A1] << 8); R[A1] = R[A2] & 0xFFFF; R[A2] = R[A3] & 0xFFFF; R[A3] = 1;
            DEAD(NO_V0);
            CALL(80059C54, 4, 80056E28);
        } else {
            mem_w16(rec + 0x58, R[A2]); mem_w16(rec + 0x5A, R[A3]);
        }
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The half at 0x8006E818 cleared (USA 80057650). */
int counter_cleared(void) { mem_w16(0x8006E818u, 0); SPARE(COMPILED | NO_V0); return 1; }

/* A voice's envelope level, read from the chip (the register at +0xC of the voice's 16) and written to the half at a1
 * (USA 80057AE0). */
int voice_level_read(void)
{
    uint32_t v = chip_r16(r32(CHIP) + (R[A0] << 4) + 0xC);
    mem_w16(R[A1], v);
    R[V0] = v;
    SPARE(COMPILED);
    return 1;
}

/* A flag of the library: 0 when a0 is 1, else 1 (USA 80057E20); and asked whether it is not 1 (USA 80057E48). */
int transfer_flag_set(void) { w32(TRANSFER_FLAG, R[A0] == 1 ? 0 : 1); R[V0] = 1; SPARE(COMPILED); return 1; }
int transfer_flag_asked(void) { R[V0] = (r32(TRANSFER_FLAG) ^ 1) != 0; SPARE(COMPILED); return 1; }
