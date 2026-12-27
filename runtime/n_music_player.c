/* The console maker's music player, as the sound library links it into the program (USA 8005321C to 80054A90): the
 * set-up and tear-down of its timer and of the chip's voice registers, and the handlers it calls for each kind of event
 * in a track of a song (note, program, controller, ...).
 *
 * A song is up to 32 (a word each, 0x8006D7F0) players; a player has tracks, each a record of 0xB0 bytes. A track's
 * record, as far as these functions use it: +0 where the next event is (a byte pointer), +8 where a loop goes back to,
 * +0x15 whether it is going, +0x17 the channel it plays on, +0x1B the last controller, +0x1C/+0x1D/+0x1E/+0x1F small
 * counters of the loop markers, +0x26 the instrument, +0x27/+0x37 + channel the volume and note-ish bytes of each
 * channel, +0x60 + 2*channel a half, +0x80 a half of one bit per channel, +0x88 the time so far, +0x90 how long to wait
 * for the next event. The handlers are told in a table of words (0x8006D750): note, aftertouch, program, pitch, controller,
 * and one for each controller that has its own. Names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"

enum {
    PLAYERS = 0x8006D7F0,       /* a word for each: the address of its tracks' records */
    HANDLERS = 0x8006D750,      /* the event handlers, a word each (0x8006D794 on: the 20 ones of the voices) */
    PLAYERS_USED = 0x8006D7E8,  /* a bit for each player in use */
    TRACK_SIZE = 0xB0,
    LATER = 0x90                /* a track's wait for its next event */
};

static uint32_t h16(uint32_t a) { return mem_r16(a); }
static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }
static uint32_t track(uint32_t player, uint32_t t) { return r32(PLAYERS + s16(player) * 4) + s16(t) * TRACK_SIZE; }
static uint32_t byte_at(uint32_t a) { return mem_r8(a); }

/* Reads the time to the next event, as the music files write it (a byte, or several of 7 bits each with the top bit
 * meaning more); adds ten times it to the track's time; answers it so (0 for a 0 byte: nothing added) (USA 800549E0). */
static uint32_t delay_read_at(uint32_t rec)
{
    uint32_t p = r32(rec), a, b, v;
    w32(rec, p + 1);
    a = byte_at(p);
    if (a == 0) return 0;
    v = a * 10;
    if (a & 0x80) {
        a &= 0x7F;
        do {
            p = r32(rec);
            w32(rec, p + 1);
            b = byte_at(p);
            a = (a << 7) + (b & 0x7F);
        } while (b & 0x80);
        v = a * 10;
    }
    w32(rec + 0x88, r32(rec + 0x88) + v);
    return v;
}
int delay_read(void)
{
    R[V0] = delay_read_at(track(R[A0], R[A1]));
    SPARE(COMPILED);
    return 1;
}

/* The wait for the next event read and kept in the track (the first thing every handler's end does). */
static uint32_t waits(uint32_t rec) { uint32_t v = delay_read_at(rec); w32(rec + LATER, v); return v; }

/* The instrument's value for the track's channel set to a2 (a byte), then the wait read (USA 80054970). */
int channel_byte_set(void)
{
    uint32_t rec = track(R[A0], R[A1]);
    mem_w8(rec + byte_at(rec + 0x17) + 0x37, R[A2]);
    R[V0] = waits(rec);
    SPARE(COMPILED);
    return 1;
}

/* The marker controller (99) that loops: the number a2 says what it is (USA 80054114). 0x14: the start of a loop, where
 * the track goes back to (+8), and flagged (+0x1C); 0x1E: its end: the count at +0x1D runs down (0: the track stops;
 * 0x7F or more: for ever) and the track goes back to +8; any other: a count at +0x1F goes up. */
int loop_marker(void)
{
    uint32_t rec = track(R[A0], R[A1]), what = R[A2] & 0xFF, c;
    if (what == 0x14) {
        mem_w8(rec + 0x1B, R[A2]); mem_w8(rec + 0x1C, 1);
        R[V0] = delay_read_at(rec);
        w32(rec + 8, r32(rec));
        w32(rec + LATER, R[V0]);
    } else if (what == 0x1E) {
        c = byte_at(rec + 0x1D);
        mem_w8(rec + 0x1B, R[A2]);
        if (c == 0) { mem_w8(rec + 0x15, 0); R[V0] = waits(rec); }
        else if (c < 0x7F) {
            mem_w8(rec + 0x1D, c - 1);
            R[V0] = waits(rec);
            if (byte_at(rec + 0x1D) == 0) mem_w8(rec + 0x15, 0);
            else { R[V0] = r32(rec + 8); w32(rec, R[V0]); }
        } else {
            delay_read_at(rec);
            w32(rec + LATER, 0);
            R[V0] = r32(rec + 8);
            w32(rec, R[V0]);
        }
    } else {
        mem_w8(rec + 0x1B, R[A2]);
        mem_w8(rec + 0x1F, byte_at(rec + 0x1F) + 1);
        R[V0] = waits(rec);
    }
    SPARE(COMPILED);
    return 1;
}

/* The player's timer given back: when the library is not busy (the word at 0x800606C8 is 0) and has one (the byte at
 * 0x800606D6 is not 0x7F), the interrupt is switched off (80048C38), the timer's callback taken away by the call that
 * matches what was set (8004B52C when the byte at 0x800606D4 says so, else 8004B4CC with 0 and the saved word at
 * 0x800606D0, or with 6 when the timer was one of the other kind), and the interrupt put back (80048C48). The byte is
 * then 0x7F (USA 8005321C). */
uint32_t player_timer_stopped(uint32_t pc)
{
    uint32_t state;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[V0] = r32(0x800606C8u);
        if (R[V0]) goto out;
        state = byte_at(0x800606D6u);
        mem_w8(0x800606D5u, 0);
        R[V0] = 0x7F;
        if (state == 0x7F) goto out;
        DEAD(NO_V0);
        CALL(80048C38, 0, 80053254);
        if (byte_at(0x800606D4u)) {
            R[A0] = 0;
            DEAD(NO_V0);
            CALL(8004B52C, 1, 80053270);
            mem_w8(0x800606D4u, 0);
        } else if (byte_at(0x800606D6u) == 0) {
            R[A0] = 0; R[A1] = r32(0x800606D0u);
            DEAD(NO_V0);
            CALL(8004B4CC, 2, 800532A4);
            w32(0x800606D0u, 0);
        } else {
            R[A0] = 6; R[A1] = 0;
            DEAD(NO_V0);
            CALL(8004B4CC, 2, 800532BC);
        }
        DEAD(NO_V0);
        CALL(80048C48, 0, 800532C4);
        R[V0] = 0x7F;
        mem_w8(0x800606D6u, 0x7F);
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The sound chip's 24 voices given the library's usual first 8 registers (the 8 halves at 0x80060694, each), its
 * 16 main registers (from 0x800606A4) set, the players' table cleared (the call to 80057B00 with 0x18), the 32 records
 * of 16 words at 0x8006D870 zeroed, and three words set: 0x8006D7EC to 0x3C, the players in use and 0x8006D7E4 to 0
 * (USA 800532E0). */
uint32_t player_chip_reset(uint32_t pc)
{
    uint32_t i, j;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        for (i = 0; i < 24; i++)
            for (j = 0; j < 8; j++) chip_w16(0x1F801C00u + i * 16 + j * 2, h16(0x80060694u + j * 2));
        for (i = 0; i < 16; i++) chip_w16(0x1F801D80u + i * 2, h16(0x800606A4u + i * 2));
        R[A0] = 0x18;
        DEAD(NO_V0);
        CALL(80057B00, 1, 80053368);
        for (i = 0; i < 32; i++)
            for (j = 0; j < 16; j++) w32(0x8006D870u + i * 0x40 + j * 4, 0);
        w32(0x8006D7ECu, 0x3C);
        w32(PLAYERS_USED, 0);
        w32(0x8006D7E4u, 0);
        R[V0] = 0x3C;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Asks the kernel for something (8004B49C), puts the library's timer to rights (800533F8's call with 0) and the chip's
 * registers (800532E0) (USA 800533C8). */
uint32_t player_started(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        DEAD(NO_V0);
        CALL(8004B49C, 0, 800533D8);
        DEAD(NO_V0);
        CALL(800533F8, 0, 800533E0);
        DEAD(NO_V0);
        CALL(800532E0, 0, 800533E8);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* One call of 80050624 with 0 (USA 800533F8). */
uint32_t player_timer_asked(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(80050624, 1, 80053408);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A song brought in: a0 points at its data (the tracks one after the other), a1 is passed on to every track's set-up
 * (80054A90, with the track's number, a1 and where its data is), a2 how many tracks. Installs the table of event
 * handlers, takes the first player that is free (a bit clear in the word at 0x8006D7E8) and answers its number, or -1 when
 * all 32 are in use or a track's set-up says -1 (USA 80053418; the error is printed by 80048110 with a string). */
uint32_t player_opened(uint32_t pc)
{
    static const uint16_t first[17] = { LOW(8005489C), LOW(80054970), LOW(800543E4), LOW(800546CC), LOW(80054494), LOW(80053794), LOW(8005380C), LOW(80053C34), LOW(80053D04), LOW(80053DCC), LOW(80053EB4),
                                        LOW(80053FE4), LOW(80054114), LOW(80054248), LOW(800542B8), LOW(80053F5C), LOW(80054328) };
    uint32_t used, n, i;
    switch (pc) {
    case 0:
        frame_in(0x38, 0x18, 6);
        R[S4] = R[A0]; R[S5] = 0;
        used = r32(PLAYERS_USED);
        if (used == 0xFFFFFFFFu) {
            R[A0] = 0x80010FC8u;
            DEAD(NO_V0);
            CALL(80048110, 1, 80053460);
            R[V0] = 0xFFFFFFFFu;
            goto out;
        }
        for (i = 0; i < 17; i++) w32(HANDLERS + i * 4, 0x80050000u + first[i]);
        for (i = 0; i < 20; i++) w32(0x8006D794u + i * 4, 0x80032F28u + i * 8);
        for (i = 0; used >> (i & 31) & 1; i++) ;
        R[S5] = i;
        w32(PLAYERS_USED, used | 1u << (i & 31));
        R[S1] = s16(R[A2]);
        R[S2] = R[A1] << 16;
        R[S3] = i << 16;
        R[S0] = 0;
        if ((int32_t)R[S1] > 0) {
            do {
                R[A0] = (uint32_t)((int32_t)R[S3] >> 16); R[A1] = s16(R[S0]); R[A2] = (uint32_t)((int32_t)R[S2] >> 16); R[A3] = R[S4];
                DEAD(NO_V0);
                CALL(80054A90, 4, 8005373C);
                if (R[V0] == 0xFFFFFFFFu) goto fail;
                R[S0] = R[S0] + 1;
                n = (int32_t)s16(R[S0]) < (int32_t)R[S1];
                R[S4] += R[V0];
            } while (n);
        }
        R[V0] = s16(R[S5]);
        goto out;
    fail:
        R[V0] = 0xFFFFFFFFu;
    out:
        SPARE(COMPILED);
        return frame_out(0x38, 0x18, 6);
    default:
        return leave_it(pc);
    }
}

/* The controller for volume (7): the track's channel is given what the data byte a2 says, after the volume code
 * (8005A3D4) was asked with the player, track, instrument, channel and the byte; the half kept for the channel is
 * the byte, and the wait for the next event read (USA 80053C34). */
uint32_t volume_controller(uint32_t pc)
{
    uint32_t rec, ch;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x18, 5);
        R[S4] = s16(R[A0]); R[S3] = s16(R[A1]);
        R[S0] = R[A2];
        rec = r32(PLAYERS + R[S4] * 4) + R[S3] * TRACK_SIZE;
        R[S1] = rec;
        R[S2] = ch = byte_at(rec + 0x17);
        w32(R[SP] + 0x10, byte_at(rec + ch + 0x27));
        R[A3] = R[A2] & 0xFF;
        R[A0] = s16(R[A0] | R[A1] << 8);
        R[A1] = byte_at(rec + 0x26);
        R[A2] = byte_at(rec + ch + 0x37);
        DEAD(NO_V0);
        CALL(8005A3D4, 4, 80053CC0);
        rec = R[S1];
        R[S2] = R[S2] << 1;
        mem_w16(rec + R[S2] + 0x60, R[S0] & 0xFF);
        R[V0] = waits(rec);
        SPARE(COMPILED);
        return frame_out(0x30, 0x18, 5);
    default:
        return leave_it(pc);
    }
}

/* A program change: the byte at the track's pointer (taken, the pointer moved on) is passed with the track's
 * instrument and its channel's value to the instrument code (800599D4), then the wait for the next event is read
 * (USA 800543E4). */
uint32_t program_selected(uint32_t pc)
{
    uint32_t rec, p;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S2] = s16(R[A0]); R[S1] = s16(R[A1]);
        R[S0] = rec = r32(PLAYERS + R[S2] * 4) + R[S1] * TRACK_SIZE;
        p = r32(rec);
        w32(rec, p + 1);
        R[A0] = s16(R[A0] | R[A1] << 8); /* the player and the track side by side */
        R[A3] = byte_at(p);
        R[A1] = byte_at(rec + 0x26);
        R[A2] = byte_at(rec + byte_at(rec + 0x17) + 0x37);
        DEAD(NO_V0);
        CALL(800599D4, 4, 80054468);
        rec = R[S0];
        R[V0] = waits(rec);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* A note, on (a3 not 0) or off: the note is left out when the channel's bit in the track's half at +0x80 is set (it
 * is muted: answers 1), else the library's note-on (80057E60: player and track side by side, the track's instrument, the
 * channel's value, the note, and on the stack the velocity and the channel's second byte) or note-off (800583E4)
 * (USA 8005489C). */
uint32_t note_event(uint32_t pc)
{
    uint32_t rec, ch, v, velocity = R[A3] & 0xFF, note = R[A2] & 0xFF, both = s16(R[A0] | R[A1] << 8);
    switch (pc) {
    case 0:
        frame_in(0x20, 0x18, 0);
        rec = track(R[A0], R[A1]);
        ch = byte_at(rec + 0x17);
        v = byte_at(rec + ch + 0x27);
        if (velocity) {
            R[V0] = (uint32_t)((int32_t)(int16_t)h16(rec + 0x80) >> (ch & 31)) & 1;
            if (R[V0]) goto out;
            R[A0] = both; R[A1] = byte_at(rec + 0x26); R[A2] = byte_at(rec + ch + 0x37); R[A3] = note;
            w32(R[SP] + 0x10, velocity);
            w32(R[SP] + 0x14, v);
            DEAD(NO_V0);
            CALL(80057E60, 4, 80054938);
        } else {
            R[A0] = both; R[A1] = byte_at(rec + 0x26); R[A2] = byte_at(rec + ch + 0x37); R[A3] = note;
            DEAD(NO_V0);
            CALL(800583E4, 4, 80054960);
        }
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x18, 0);
    default:
        return leave_it(pc);
    }
}

/* A controller change: its number a2 and the byte that follows it (taken from the track). The ones with a handler of
 * their own in the table at 0x8006D750 pass it (player, track, byte): 6, 7, 10, 11 (the data entry, the volume, the
 * pan, the expression), 0x40 (the sustain), 0x5B (the reverb), 0x62 and 0x63 and 0x64 and 0x65 (the markers and
 * parameters), and 0x79 (reset; only the player and the track are passed). 0: the instrument byte of the track is set.
 * Any other is skipped. Where the handler does not read the wait for the next event, this reads it (USA 80054494). */
uint32_t controller_event(uint32_t pc)
{
    uint32_t rec, p, a2 = R[A2] & 0xFF, entry = 0;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = rec = track(R[A0], R[A1]);
        p = r32(rec);
        w32(rec, p + 1);
        R[V1] = byte_at(p);
        switch (a2) {
        case 6: entry = 6; break;
        case 7: entry = 7; break;
        case 10: entry = 8; break;
        case 11: entry = 9; break;
        case 0x40: entry = 10; break;
        case 0x5B: entry = 15; break;
        case 0x62: entry = 11; break;
        case 0x63: entry = 12; break;
        case 0x64: entry = 13; break;
        case 0x65: entry = 14; break;
        case 0x79: entry = 16; break;
        case 0: mem_w8(rec + 0x26, R[V1]); break;
        default: break;
        }
        if (!entry) {
            R[V0] = waits(rec);
            goto out;
        }
        R[A0] = s16(R[A0]); R[A1] = s16(R[A1]); R[A2] = R[V1];
        if (entry == 16) {
            DEAD(NO_V0);
            CALL_AT(r32(HANDLERS + entry * 4), 2, 80054698);
        } else {
            DEAD(NO_V0);
            CALL_AT(r32(HANDLERS + entry * 4), 3, 80054678);
        }
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Sets up a call to one of the voices' handlers (the words from 0x8006D794) the way 8005380C does: the track's
 * instrument and the channel's byte as a0 and a1, the half at sp+0x48 and the one after it as a3 (low, high), and on the stack
 * the 28 bytes of the instrument's copy (from sp+0x4C), the handler's number and the byte a2 of the event. Answers the
 * handler's address. */
static uint32_t handler_staged(uint32_t sp, uint32_t rec, uint32_t chan_rec, uint32_t event_byte)
{
    uint32_t v = byte_at(rec + 0x1A), i;
    R[A0] = byte_at(rec + 0x26);
    R[A1] = byte_at(chan_rec + 0x37);
    w32(sp + 0x30, event_byte & 0xFF);
    w32(sp + 0x2C, v);
    for (i = 0; i < 7; i++) w32(sp + 0x10 + i * 4, r32(sp + 0x4C + i * 4));
    R[A3] = h16(sp + 0x48) | (h16(sp + 0x4A) << 16);
    return r32(0x8006D794u + v * 4);
}

/* The controller that takes a tone's numbers from the byte a2 (USA 8005380C, in the table for the markers): a0 the player,
 * a1 the track, a2 the byte. The track's instrument is copied to the stack (8005708C). A marker flagged at +0x1C
 * on a track that is not going makes it go with +0x1D the byte and the wait read. Otherwise by the state at +0x1E (2: the
 * track's tones each given the byte through 80057194 and 80057488 by the kind at +0x18, unless +0x19 is set) or at +0x1F
 * (2: the voices' handler at 0x8006D794 + 4 * the number at +0x1A is called with the instrument's copy, once, or for each tone when
 * the last controller, +0x1B, is 0x10); the state is then cleared. The wait for the next event is read last (800549E0) and kept
 * at +0x90. */
uint32_t data_entry_event(uint32_t pc)
{
    uint32_t sp, rec, v, handler;
    switch (pc) {
    case 0:
        frame_in(0xD8, 0xB0, 9);
        sp = R[SP];
        R[S3] = s16(R[A0]); R[S1] = s16(R[A1]); R[S4] = R[A2]; R[S7] = R[A0]; R[S8] = R[A1];
        R[S0] = rec = r32(PLAYERS + R[S3] * 4) + R[S1] * TRACK_SIZE;
        R[S2] = byte_at(rec + 0x17);
        R[A0] = byte_at(rec + 0x26);
        R[A1] = byte_at(rec + R[S2] + 0x37);
        R[A2] = sp + 0x38;
        DEAD(NO_V0);
        CALL(8005708C, 3, 8005389C);
        sp = R[SP]; rec = R[S0];
        if (byte_at(rec + 0x1C) == 1 && byte_at(rec + 0x15) == 0) {
            mem_w8(rec + 0x1D, R[S4]);
            mem_w8(rec + 0x1C, 0);
            mem_w8(rec + 0x15, 1);
            R[A0] = R[S3]; R[A1] = R[S1];
            goto delay_final;
        }
        if (byte_at(rec + 0x1E) == 2) {
            if (byte_at(rec + 0x19) == 0) {
                if ((int32_t)byte_at(sp + 0x38) <= 0) { R[S1] = 0; goto state_e; }
                R[S1] = 0;
                R[S6] = R[S2] + R[S0];
                R[S3] = R[S4] & 0xFF;
                R[S5] = R[S3] * 25;
                w32(sp + 0x68, R[S5] << 8);
                R[S2] = 0;
                for (;;) {
                    sp = R[SP]; rec = R[S0];
                    R[A0] = byte_at(rec + 0x26);
                    R[A1] = byte_at(R[S6] + 0x37);
                    R[A2] = (uint32_t)((int32_t)R[S2] >> 16);
                    R[A3] = sp + 0x48;
                    DEAD(NO_V0);
                    CALL(80057194, 4, 8005393C);
                    sp = R[SP]; rec = R[S0];
                    v = byte_at(rec + 0x18);
                    if (v == 0) {
                        mem_w8(sp + 0x55, R[S4] & 0x7F);
                        mem_w8(sp + 0x54, R[S4] & 0x7F);
                    }
                    R[A2] = (uint32_t)((int32_t)R[S2] >> 16);
                    R[A3] = sp + 0x48;
                    R[A0] = byte_at(rec + 0x26);
                    R[A1] = byte_at(R[S6] + 0x37);
                    R[S1] += 1;
                    DEAD(NO_V0);
                    CALL(80057488, 4, 800539E0);
                    sp = R[SP];
                    R[S2] += 0x10000;
                    if (!((int32_t)R[S1] < (int32_t)byte_at(sp + 0x38))) break;
                }
            }
        state_e:
            sp = R[SP]; rec = R[S0];
            R[A0] = s16(R[S7]); R[A1] = s16(R[S8]);
            DEAD(NO_V0);
            CALL(800549E0, 2, 80053A0C);
            rec = R[S0];
            w32(rec + 0x90, R[V0]);
            mem_w8(rec + 0x1E, 0);
            goto out;
        }
        if (byte_at(rec + 0x1F) == 2) {
            R[A2] = byte_at(rec + 0x1B);
            if (R[A2] == 0x10) {
                R[S1] = 0;
                if ((int32_t)byte_at(sp + 0x38) > 0) {
                    R[S3] = 0x8006D794u;
                    R[S2] = R[S2] + R[S0];
                    for (;;) {
                        sp = R[SP]; rec = R[S0];
                        R[A2] = R[S1];
                        handler = handler_staged(sp, rec, R[S2], R[S4]);
                        DEAD(NO_V0);
                        CALL_AT(handler, 4, 80053B00);
                        sp = R[SP];
                        R[S1] += 1;
                        if (!((int32_t)R[S1] < (int32_t)byte_at(sp + 0x38))) break;
                    }
                }
            } else {
                handler = handler_staged(sp, rec, R[S2] + R[S0], R[S4]);
                DEAD(NO_V0);
                CALL_AT(handler, 4, 80053BC8);
            }
            R[A0] = s16(R[S7]); R[A1] = s16(R[S8]);
            DEAD(NO_V0);
            CALL(800549E0, 2, 80053BDC);
            rec = R[S0];
            w32(rec + 0x90, R[V0]);
            mem_w8(rec + 0x1F, 0);
            goto out;
        }
        R[A0] = s16(R[S7]); R[A1] = s16(R[S8]);
    delay_final:
        DEAD(NO_V0);
        CALL(800549E0, 2, 80053BFC);
        rec = R[S0];
        w32(rec + 0x90, R[V0]);
    out:
        SPARE(COMPILED);
        return frame_out(0xD8, 0xB0, 9);
    default:
        return leave_it(pc);
    }
}
