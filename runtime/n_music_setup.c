/* The music player's track set-up and its big event code (USA 80054A90 on). Layout of the players and tracks:
 * n_music_player.c. Names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"

enum { PLAYERS = 0x8006D7F0 };

static uint32_t h16(uint32_t a) { return mem_r16(a); }
static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }
static uint32_t byte_at(uint32_t a) { return mem_r8(a); }

/* A track made ready from its data (USA 80054A90): a0 the player, a1 the track, a2 the instrument, a3 where its data is.
 * The record is cleared (the counters, the flags at +0x14 to +0x1F, the times, the 16 channels' bytes: volume 0x40, their own
 * number, and the half at +0x60 + 2 a channel 0x7F) and the data read: for the first track its header (an 'S' or 'p'
 * mark with a byte at +5 that must be 0, else an error is printed (80048110) and -1 comes back; the data starts 8
 * bytes later), for the others 2 bytes on. Then a half (the ticks to a beat), a 24-bit tempo (kept at +0x8C as 60 million over it, rounded, and
 * at +0x94), two bytes (+0x24, +0x25), a 32-bit word, and the wait for the first event (800549E0). The speed at which
 * the player's clock (the word at 0x8006D7EC) goes round, as how many ticks fit, is made into the halves at +0x52 (the
 * whole number of beats when it is the quicker, or -1) and +0x54 and +0x56. Answers the bytes of the header read plus
 * that word. (The original stops with a trap for a tempo of 0; ours takes it as 1.) */
uint32_t track_set_up(uint32_t pc)
{
    uint32_t rec, i, v, tempo, a0, a1, a2, a3, v1;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S1] = 0;
        a0 = R[A0]; a1 = R[A1];
        R[S0] = rec = r32(PLAYERS + (int32_t)(int16_t)a0 * 4) + s16(a1) * 0xB0;
        mem_w8(rec + 0x20, 1);
        for (i = 0x15; i < 0x20; i++) mem_w8(rec + i, 0);
        mem_w8(rec + 0x14, 0);
        mem_w8(rec + 0x21, 0);
        mem_w16(rec + 0x52, 1);
        mem_w16(rec + 0x50, 0);
        mem_w8(rec + 0x26, R[A2]);
        mem_w16(rec + 0x56, 0);
        w32(rec + 0x84, 0); w32(rec + 0x88, 0); w32(rec + 0x8C, 0); w32(rec + 0x90, 0);
        mem_w16(rec + 0x80, 0);
        mem_w8(rec + 0x24, 0);
        mem_w8(rec + 0x25, 0);
        for (i = 0; i < 16; i++) {
            mem_w8(rec + i + 0x27, 0x40);
            mem_w8(rec + i + 0x37, i);
            mem_w16(rec + 0x60 + i * 2, 0x7F);
        }
        a3 = R[A3];
        w32(rec, a3);
        if ((a1 & 0xFFFF) != 0) {
            w32(rec, a3 + 2);
            R[S1] += 2;
        } else {
            v = byte_at(a3);
            if (v == 0x53 || v == 0x70) {
                w32(rec, a3 + 6);
                if (byte_at(a3 + 5) != 0) {
                    R[A0] = 0x80010FECu;
                    DEAD(NO_V0);
                    CALL(80048110, 1, 80054BCC);
                    R[V0] = 0xFFFFFFFFu;
                    goto out;
                }
                w32(rec, a3 + 8);
                R[S1] += 8;
            }
        }
        v1 = r32(rec);
        w32(rec, v1 + 2);
        mem_w16(rec + 0x50, (byte_at(v1) << 8) | byte_at(v1 + 1));
        v1 = r32(rec);
        w32(rec, v1 + 3);
        tempo = (byte_at(v1) << 16) | (byte_at(v1 + 1) << 8) | byte_at(v1 + 2);
        if (tempo == 0) tempo = 1;
        w32(rec + 0x8C, tempo);
        R[S1] += 5;
        w32(rec + 0x8C, (tempo >> 1) < (uint32_t)(60000000 % (int32_t)tempo) ? 60000000 / (int32_t)tempo + 1 : 60000000 / (int32_t)tempo);
        w32(rec + 0x94, r32(rec + 0x8C));
        v1 = r32(rec);
        w32(rec, v1 + 1);
        mem_w8(rec + 0x24, byte_at(v1));
        v1 = r32(rec);
        w32(rec, v1 + 1);
        mem_w8(rec + 0x25, byte_at(v1));
        v1 = r32(rec);
        w32(rec, v1 + 4);
        R[S2] = (byte_at(v1) << 24) + (byte_at(v1 + 1) << 16) + (byte_at(v1 + 2) << 8) + byte_at(v1 + 3);
        R[A0] = s16(a0);
        R[A1] = s16(a1);
        DEAD(NO_V0);
        CALL(800549E0, 2, 80054D38);
        rec = R[S0];
        v = R[V0];
        a2 = (uint32_t)((int32_t)s16(h16(rec + 0x50)) * (int32_t)r32(rec + 0x8C));
        w32(rec + 8, r32(rec));
        w32(rec + 0x84, v);
        w32(rec + 0x90, v);
        w32(rec + 0x10, 0);
        w32(rec + 0xC, r32(rec));
        w32(rec + 4, r32(rec));
        a0 = r32(0x8006D7ECu);
        a3 = a0 * 15;
        a1 = a3 * 4;
        R[S1] += 6;
        if (a2 * 10 < a1) {
            v = a2 ? (a0 * 600) / a2 : 0;
            mem_w16(rec + 0x52, v);
            mem_w16(rec + 0x54, v);
        } else {
            v1 = a2 * 10;
            a0 = a1 ? v1 / a1 : 0;
            mem_w16(rec + 0x52, 0xFFFF);
            mem_w16(rec + 0x54, a0);
            if (a1 && a3 * 2 < v1 % a1) mem_w16(rec + 0x54, a0 + 1);
        }
        mem_w16(rec + 0x56, h16(rec + 0x54));
        R[V0] = R[S1] + R[S2];
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}
