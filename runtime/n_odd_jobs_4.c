/* The music player's track flags and voices, more of what no recorded game reaches (USA 80054E78, 80054F70, 800554A0,
 * 80055500, 80055E90, 80056648, 800573D0, 80057AB0, 80059190, 800591E0, 80059AC4, 8005AA14). A track is a record of
 * 0xB0 bytes (n_music_player.c) whose flag word is at +0x98. Names are guesses from what the functions read and write. */
#include "parts.h"
#include "n_object.h"

enum { PLAYERS = 0x8006D7F0 };

static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }
static int32_t quotient_signed(int32_t a, int32_t b)
{
    if (b == 0) return 0;
    if (b == -1) return (int32_t)(0u - (uint32_t)a);
    return a / b;
}

/* A track put back to the start of its tone levels (80054E78): the level pair (8005A190) is read into +0x5C and +0x5E,
 * flags 1 and 8 are cleared and 2 set. */
uint32_t track_levels_restored(uint32_t pc)
{
    uint32_t rec;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = PLAYERS + ((s16(R[A0]) << 2));
        R[S0] = s16(R[A1]) * 0xB0u;
        R[A0] = s16(R[A0] | (R[A1] << 8));
        R[A2] = r32(R[S1]) + R[S0];
        R[A1] = R[A2] + 0x5Cu;
        R[A2] += 0x5Eu;
        DEAD(NO_V0);
        CALL(8005A190, 3, 80054EDC);
        rec = R[S0] + r32(R[S1]);
        w32(rec + 0x98u, r32(rec + 0x98u) & 0xFFFFFFFEu);
        rec = R[S0] + r32(R[S1]);
        w32(rec + 0x98u, r32(rec + 0x98u) & 0xFFFFFFF7u);
        rec = R[S0] + r32(R[S1]);
        R[V0] = r32(rec + 0x98u) | 2u;
        w32(rec + 0x98u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* 80054E78 with a0 and a1 cut to 16 bits (80054F70). */
uint32_t track_levels_restored_cut(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = s16(R[A0]);
        R[A1] = s16(R[A1]);
        DEAD(NO_V0);
        CALL(80054E78, 2, 80054F8C);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* 80055218 asked about the player 0 (800554A0). */
uint32_t first_player_asked(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(80055218, 1, 800554B0);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A switch (0x800606D8) toggled: if it is set (read by the one in front, 80055500, into v0) it is cleared and the function
 * whose address is at 0x800606CC called; else it is set (80055500, which falls into 80055508). */
uint32_t switch_toggled(uint32_t pc)
{
    switch (pc) {
    case 0:
        R[V0] = r32(0x800606D8u);
        frame_in(0x18, 0x10, 0);
        if (R[V0] != 0) {
            R[V0] = r32(0x800606CCu);
            w32(0x800606D8u, 0);
            DEAD(NO_V0);
            CALL_AT(R[V0], 0, 80055540);
        } else {
            R[V0] = 1;
            w32(0x800606D8u, 1);
        }
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A track's second wait stopped (80055E90): 8005A284 told, +0x14 cleared, flag 2 taken away. */
uint32_t track_wait_stopped(uint32_t pc)
{
    uint32_t rec;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S2] = PLAYERS + (s16(R[A0]) << 2);
        R[S0] = s16(R[A1]) * 0xB0u;
        R[A0] = s16(R[A0] | (R[A1] << 8));
        R[S1] = r32(R[S2]) + R[S0];
        DEAD(NO_V0);
        CALL(8005A284, 1, 80055EF0);
        mem_w8(R[S1] + 0x14u, 0);
        rec = R[S0] + r32(R[S2]);
        R[V0] = r32(rec + 0x98u) & 0xFFFFFFFDu;
        w32(rec + 0x98u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* A track started again (80056648): +0x20 is 1, +0x21 0; flags 0x100, 8, 2, 4 and 0x200 are cleared; +0 is what +4 holds
 * (the start of its events); +0x14 is 1; flag 1 is set. Answers the flags. */
int track_started(void)
{
    uint32_t slot = PLAYERS + (s16(R[A0]) << 2), off = s16(R[A1]) * 0xB0u, rec, flags;
    static const uint32_t clear[5] = { 0x100, 8, 2, 4, 0x200 };
    int i;
    rec = r32(slot) + off;
    mem_w8(rec + 0x20u, 1);
    mem_w8(rec + 0x21u, 0);
    for (i = 0; i < 5; i++) {
        rec = off + r32(slot);
        w32(rec + 0x98u, r32(rec + 0x98u) & ~clear[i]);
    }
    rec = r32(slot) + off;
    mem_w8(rec + 0x14u, 1);
    w32(rec, r32(rec + 4u));
    rec = off + r32(slot);
    flags = r32(rec + 0x98u) | 1u;
    w32(rec + 0x98u, flags);
    R[V0] = flags;
    SPARE(COMPILED);
    return 1;
}

/* Two numbers, a0 and a1 (each cut to 16 bits), taken to about 258ths: a * 32767 / 127; they go to 0x8006E788 and 0x8006E78A,
 * a 6 is kept at 0x8006E780, and 800508C4 is asked for what is there (800573D0, which falls into 80057404). */
uint32_t two_levels_sent(uint32_t pc)
{
    int32_t a, b;
    switch (pc) {
    case 0:
        a = (int32_t)(s16(R[A0]) * 32767u) / 127;
        b = (int32_t)(s16(R[A1]) * 32767u) / 127;
        frame_in(0x18, 0x10, 0);
        w32(0x8006E780u, 6);
        mem_w16(0x8006E788u, (uint32_t)a);
        mem_w16(0x8006E78Au, (uint32_t)b);
        R[A0] = 0x8006E780u;
        DEAD(NO_V0);
        CALL(800508C4, 1, 80057458);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* 800512A4 asked with 0xCA and 0xCB as its last two arguments, the first two as they came (80057AB0). */
uint32_t library_asked_ca_cb(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A2] = 0xCA;
        R[A3] = 0xCB;
        DEAD(NO_V0);
        CALL(800512A4, 4, 80057AC4);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The level of the sound chip's master bits (0x8005FEBC's record, +0x1AA), a0 cut to 0..0x3F, put in bits 8 to 13 (80059190);
 * answers the cut number. */
int chip_level_set(void)
{
    int32_t n = (int32_t)R[A0];
    uint32_t rec, v;
    if (n < 0) n = 0;
    else if (n >= 0x40) n = 0x3F;
    rec = r32(0x8005FEBCu);
    v = (chip_r16(rec + 0x1AAu) & 0xC0FFu) | (((uint32_t)n & 0x3Fu) << 8);
    chip_w16(rec + 0x1AAu, v);
    R[V0] = (uint32_t)n;
    SPARE(COMPILED);
    return 1;
}

/* A voice (a0 low byte, 54 bytes a record from 0x8006E080) freed: its +4 halfword and +0x1D byte are cleared and 80057AB0
 * is asked with 0 (a1 = 0x00FFFFFF) (800591E0). */
uint32_t voice_freed(uint32_t pc)
{
    uint32_t off;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A1] = 0x00FFFFFFu;
        R[A0] &= 0xFFu;
        off = R[A0] * 54u;
        mem_w16(0x8006E084u + off, 0);
        mem_w8(0x8006E09Du + off, 0);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(80057AB0, 2, 80059228);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The instrument chosen (8005A950) for a0, a1; when it is chosen (answered 0) the byte a2 is kept at +1 of the chosen
 * instrument's entry (the table at 0x8006E864, 16 bytes each) and answered; else -1 (80059AC4). */
uint32_t instrument_byte_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A2];
        R[A0] = s16(R[A0]);
        R[S0] = s16(R[A1]);
        R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(8005A950, 2, 80059AF0);
        if (R[V0] != 0) {
            R[V0] = 0xFFFFFFFFu;
        } else {
            R[V1] = R[S0] << 4;
            mem_w8(r32(0x8006E864u) + R[V1] + 1u, R[S1]);
            R[V1] += r32(0x8006E864u);
            R[V0] = mem_r8(R[V1] + 1u);
        }
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* A halfword of the program's variables (0x8006E860) put to 1 (8005AA14). */
int switch_put_to_one(void)
{
    mem_w16(0x8006E860u, 1);
    R[V0] = 1;
    SPARE(COMPILED);
    return 1;
}

/* The music library's two BIOS set-ups called one after the other (8005B730; the callers are 80017C88 and the library's
 * own start). */
uint32_t library_bios_set_up(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        DEAD(NO_V0);
        CALL(8005BBC8, 0, 8005B740);
        DEAD(NO_V0);
        CALL(8005BBD8, 0, 8005B748);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A tone's fourteen bytes and four halfwords copied out of the bank's table (the place the table of tones is kept at
 * 0x8006E870, 32 bytes a tone) to the buffer a3, for the bank a0 (answered -1 if that bank is not in use) and the tone
 * (a2 plus the instrument chosen by 8005A950 for a0, a1, times 32) (80057194). Answers 0. */
uint32_t tone_copied_out(uint32_t pc)
{
    static const uint8_t order[14] = { 0, 1, 2, 3, 4, 5, 7, 6, 8, 9, 10, 11, 12, 13 };
    uint32_t v1, base, i;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A2];
        R[A0] = s16(R[A0]);
        R[S0] = R[A3];
        if (mem_r8(0x8006E898u + R[A0]) != 1) { R[V0] = 0xFFFFFFFFu; goto out; }
        R[A1] = s16(R[A1]);
        DEAD(NO_V0);
        CALL(8005A950, 2, 800571DC);
        v1 = s16(((R[S1] + (mem_r8(0x8006E87Fu) << 4)))) << 5;
        for (i = 0; i < 14; i++) {
            base = r32(0x8006E870u);
            mem_w8(R[S0] + order[i], mem_r8(v1 + base + order[i]));
        }
        base = r32(0x8006E870u);
        v1 += base;
        for (i = 0; i < 4; i++) mem_w16(R[S0] + 0x10u + 2u * i, mem_r16(v1 + 0x10u + 2u * i));
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* A tempo event (800546CC): the three bytes after the event, taken as a number of microseconds to the beat, give the beat
 * rate (60,000,000 over it, kept at +0x94); the track's +0x50 (pulses to a beat) times it is compared with the program's
 * clock (0x8006D7EC): a slow rate gives the same step of 600 clocks over it at +0x52 and +0x54, a fast one a whole step
 * (+0x54, rounded up when the rest is over twice 15 clocks) and -1 at +0x52. Then the next event is read. */
uint32_t track_tempo_set(uint32_t pc)
{
    uint32_t at, ev, clock, t0, t1, a3, rem, q;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = r32(PLAYERS + (s16(R[A0]) << 2)) + s16(R[A1]) * 0xB0u;
        at = r32(R[S0]);
        w32(R[S0], at + 3u);
        ev = (mem_r8(at) << 16) | (mem_r8(at + 1u) << 8) | mem_r8(at + 2u);
        t0 = (uint32_t)quotient_signed((int32_t)0x03938700, (int32_t)ev);
        t1 = (uint32_t)(int32_t)(int16_t)mem_r16(R[S0] + 0x50u) * t0;
        clock = r32(0x8006D7ECu);
        w32(R[S0] + 0x94u, t0);
        t0 = (clock << 4) - clock;
        a3 = t0 << 2;
        if (t1 * 10u < a3) {
            q = t1 == 0 ? 0 : (clock * 600u) / t1;
            mem_w16(R[S0] + 0x52u, q);
            mem_w16(R[S0] + 0x54u, q);
        } else {
            t1 = (uint32_t)(int32_t)(int16_t)mem_r16(R[S0] + 0x50u) * r32(R[S0] + 0x94u);
            q = a3 == 0 ? 0 : (t1 * 10u) / a3;
            rem = a3 == 0 ? 0 : (t1 * 10u) % a3;
            mem_w16(R[S0] + 0x52u, 0xFFFFFFFFu);
            mem_w16(R[S0] + 0x54u, q);
            if ((t0 << 1) < rem) mem_w16(R[S0] + 0x54u, q + 1u);
        }
        R[A0] = s16(R[A0]);
        R[A1] = s16(R[A1]);
        DEAD(NO_V0);
        CALL(800549E0, 2, 80054884);
        w32(R[S0] + 0x90u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* The other way: the buffer a3's fourteen bytes and four halfwords put into the tone's place in the bank's table
 * (80057488, as 80057194 above). Answers 0, or -1 for a bank not in use. */
uint32_t tone_taken_in(uint32_t pc)
{
    static const uint8_t order[14] = { 0, 1, 2, 3, 4, 5, 7, 6, 8, 9, 10, 11, 12, 13 };
    uint32_t v1, base, i, b;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A2];
        R[A0] = s16(R[A0]);
        R[S0] = R[A3];
        if (mem_r8(0x8006E898u + R[A0]) != 1) { R[V0] = 0xFFFFFFFFu; goto out; }
        R[A1] = s16(R[A1]);
        DEAD(NO_V0);
        CALL(8005A950, 2, 800574D0);
        v1 = s16(((R[S1] + (mem_r8(0x8006E87Fu) << 4)))) << 5;
        for (i = 0; i < 14; i++) {
            base = r32(0x8006E870u);
            b = mem_r8(R[S0] + order[i]);
            mem_w8(v1 + base + order[i], b);
        }
        base = r32(0x8006E870u);
        v1 += base;
        for (i = 0; i < 4; i++) mem_w16(v1 + 0x10u + 2u * i, mem_r16(R[S0] + 0x10u + 2u * i));
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* One step of a tempo change (80056E6C): the track's counter (+0xA8) goes down; when it runs out both "changing" flags
 * (0x40 and 0x80 of +0x98) are cleared. Else, every +0x4E counts (or every time when that is not above 0) the tempo
 * rate (+0x94) moves towards the aim (+0xAC): by one for a positive +0x4E, by its size otherwise, never past the aim; the
 * steps of the clock follow (+0x54: ten times pulses-to-a-beat times the rate over sixty times the program's clock, at
 * least 1). At the end (counter 0 or the aim reached) flags 0x40 and 0x80 are cleared. */
int tempo_ramp_stepped(void)
{
    uint32_t slot = PLAYERS + (s16(R[A0]) << 2), off = s16(R[A1]) * 0xB0u, rec = r32(slot) + off, rate, aim, step;
    int32_t left, every, q;
    uint32_t clock;

    SPARE(COMPILED | NO_V0);
    left = (int32_t)r32(rec + 0xA8u) - 1;
    w32(rec + 0xA8u, (uint32_t)left);
    if (left < 0) {
        rec = r32(slot) + off;
        w32(rec + 0x98u, r32(rec + 0x98u) & 0xFFFFFFBFu);
        rec = off + r32(slot);
        w32(rec + 0x98u, r32(rec + 0x98u) & 0xFFFFFF7Fu);
        return 1;
    }
    every = (int16_t)mem_r16(rec + 0x4Eu);
    if (every > 0) {
        if (left % every != 0) return 1;
        rate = r32(rec + 0x94u);
        aim = r32(rec + 0xACu);
        if (aim < rate) w32(rec + 0x94u, rate - 1u);
        else if (rate < aim) w32(rec + 0x94u, rate + 1u);
    } else {
        rate = r32(rec + 0x94u);
        aim = r32(rec + 0xACu);
        step = (uint32_t)every;
        if (aim < rate) {
            w32(rec + 0x94u, rate + step);
            if (!(rate + step < aim)) goto rate_done;
            w32(rec + 0x94u, aim);
        } else if (rate < aim) {
            w32(rec + 0x94u, rate - step);
            if (!(aim < rate - step)) goto rate_done;
            w32(rec + 0x94u, aim);
        }
    }
rate_done:
    clock = r32(0x8006D7ECu);
    {
        uint32_t t = (uint32_t)(int32_t)(int16_t)mem_r16(rec + 0x50u) * r32(rec + 0x94u), d = clock * 60u;
        q = d == 0 ? 0 : (int32_t)((t * 10u) / d);
    }
    mem_w16(rec + 0x54u, (uint32_t)q);
    if ((int32_t)((uint32_t)q << 16) <= 0) mem_w16(rec + 0x54u, 1);
    if (r32(rec + 0xA8u) != 0 && r32(rec + 0x94u) != r32(rec + 0xACu)) return 1;
    {
        uint32_t s2 = PLAYERS + (s16(R[A0]) << 2), r2 = r32(s2) + off;
        w32(r2 + 0x98u, r32(r2 + 0x98u) & 0xFFFFFFBFu);
        r2 = off + r32(s2);
        w32(r2 + 0x98u, r32(r2 + 0x98u) & 0xFFFFFF7Fu);
    }
    return 1;
}
