/* The music player's reader of a track's events and what goes round it (USA 80056060 to 80056B54): the end of a track or
 * of a loop, the event byte and the handler it asks for, the players laid out in memory and the speed the player's
 * clock goes at. Layout of players and tracks: n_music_player.c. Names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"

enum { PLAYERS = 0x8006D7F0, HANDLERS = 0x8006D750, FLAGS = 0x98 };

static uint32_t h16(uint32_t a) { return mem_r16(a); }
static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }
static uint32_t byte_at(uint32_t a) { return mem_r8(a); }

/* A track's end reached (USA 80056060: a0 the player, a1 the track; the event that came is in a2 but not used). The byte at
 * +0x21 counts the turns made; the one at +0x20 is how many are wanted (0 for ever). A turn to make goes back (the place at
 * +4, or +0xC when the track's flag 10 is on), clearing its time, wait and marker; for a track with a turn count it also
 * remembers the place as the loop's (+8). When the turns are done the flags 0, 3 and 1 are cleared and 9 and 2 set,
 * +8 gets the place, and when the track names (+0x22, +0x23) something to start (80056648) that is, then the player's voices
 * given back (8005A284, twice when something was started: once in the start's own way and once after), and the wait is
 * the half at +0x54. */
uint32_t track_looped(uint32_t pc)
{
    uint32_t rec, f, place;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S2] = R[A0];
        R[S1] = R[A1];
        R[S0] = rec = r32(PLAYERS + (int32_t)(int16_t)R[A0] * 4) + s16(R[A1]) * 0xB0;
        mem_w8(rec + 0x21, byte_at(rec + 0x21) + 1);
        if (byte_at(rec + 0x20) == 0 || (byte_at(rec + 0x21) & 0xFF) < byte_at(rec + 0x20)) {
            w32(rec + 0x88, 0);
            mem_w8(rec + 0x1C, 0);
            w32(rec + 0x90, 0);
            place = (r32(rec + FLAGS) & 0x400) ? r32(rec + 0xC) : r32(rec + 4);
            w32(rec, place);
            if (byte_at(rec + 0x20) != 0) w32(rec + 8, place);
            R[V0] = place;
            goto out;
        }
        f = r32(rec + FLAGS) & ~1u;
        f &= ~8u;
        f &= ~2u;
        f |= 0x200;
        f |= 4;
        w32(rec + FLAGS, f);
        mem_w8(rec + 0x14, 0);
        w32(rec + 8, (f & 0x400) ? r32(rec + 0xC) : r32(rec + 4));
        if (byte_at(rec + 0x22) != 0xFF) {
            R[A0] = byte_at(rec + 0x22);
            R[A1] = byte_at(rec + 0x23);
            mem_w8(rec + 0x14, 0);
            DEAD(NO_V0);
            CALL(80056648, 2, 80056254);
            R[A0] = s16(R[S2] | R[S1] << 8);
            DEAD(NO_V0);
            CALL(8005A284, 1, 80056268);
        }
        R[A0] = s16(R[S2] | R[S1] << 8);
        DEAD(NO_V0);
        CALL(8005A284, 1, 8005627C);
        R[V0] = s16(h16(R[S0] + 0x54));
        w32(R[S0] + 0x90, R[V0]);
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* The next event of a track read and given to its handler (USA 800562A4): a0 the player, a1 the track. The byte at the
 * track's pointer is taken. A track with flags 0 and 10 both on that has come to the byte after the place at +0x10 ends
 * (track_looped with the event number that follows, answer -1). A byte with its top bit set starts a new event (the low four bits are
 * the channel, kept at +0x17; the top four the kind, kept at +0x16: 0x90 a note, with the pointer moved on over its two bytes and the
 * wait for the next event read first; 0xB0 a controller; 0xC0 a program; 0xE0 a pitch change; 0xF0 a mark, which at 0x2F
 * ends the track (track_looped) and answers 1; other kinds, 0x80, 0xA0 and 0xD0, are not taken up and answer 0); one without it repeats the
 * kind kept (the running status) with this byte as the first of its data. The handlers are the words of the table at
 * 0x8006D750 (note 0, 0xC0 1, 0xE0 2, 0xF0 3, 0xB0 4). Answers 1 when the track ended, else 0. */
uint32_t event_read(uint32_t pc)
{
    uint32_t rec, a3, t1, kind, handler;
    uint32_t t2, t0;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 6);
        t2 = s16(R[A0]);
        t0 = s16(R[A1]);
        rec = r32(PLAYERS + t2 * 4) + t0 * 0xB0;
        R[S3] = rec;
        a3 = r32(rec);
        t1 = a3 + 1;
        w32(rec, t1);
        R[S2] = byte_at(a3);
        R[S5] = 0;
        if ((r32(rec + FLAGS) & 0x401) == 0x401 && t1 == r32(rec + 0x10) + 1) {
            R[A0] = t2;
            R[A1] = t0;
            R[A2] = byte_at(r32(rec + 0x10) + 1);
            DEAD(NO_V0);
            CALL(80056060, 3, 80056358);
            R[V0] = 0xFFFFFFFFu;
            goto out;
        }
        if (R[S2] & 0x80) {
            mem_w8(rec + 0x17, R[S2] & 0xF);
            kind = R[S2] & 0xF0;
            if (kind == 0x90) {
                R[S1] = t2; R[A0] = t2; R[S0] = t0;
                a3 = r32(rec);
                mem_w8(rec + 0x16, 0x90);
                w32(rec, a3 + 1);
                R[S2] = byte_at(a3);
                w32(rec, a3 + 2);
                R[S4] = byte_at(a3 + 1);
                R[A1] = R[S0];
                DEAD(NO_V0);
                CALL(800549E0, 2, 800563FC);
                rec = R[S3];
                goto note_on;
            }
            if (kind == 0xB0 || kind == 0xC0) {
                a3 = r32(rec);
                mem_w8(rec + 0x16, kind);
                w32(rec, a3 + 1);
                R[A0] = t2; R[A1] = t0; R[A2] = byte_at(a3);
                handler = r32(HANDLERS + (kind == 0xB0 ? 0x10 : 4));
                goto handle3;
            }
            if (kind == 0xE0) {
                a3 = r32(rec);
                mem_w8(rec + 0x16, 0xE0);
                w32(rec, a3 + 1);
                R[A0] = t2; R[A1] = t0;
                goto pitch;
            }
            if (kind == 0xF0) {
                a3 = r32(rec);
                mem_w8(rec + 0x16, 0xFF);
                w32(rec, a3 + 1);
                R[A2] = byte_at(a3);
                R[A0] = t2; R[A1] = t0;
                if (R[A2] == 0x2F) goto track_end;
                handler = r32(HANDLERS + 0xC);
                goto handle3;
            }
            R[V0] = 0;
            goto out;
        }
        /* a byte of data: the kind of the last event goes on */
        kind = byte_at(rec + 0x16);
        R[A0] = t2; R[A1] = t0;
        if (kind == 0x90) {
            R[S1] = t2; R[S0] = t0;
            a3 = r32(rec);
            w32(rec, a3 + 1);
            R[S4] = byte_at(a3);
            R[A0] = R[S1]; R[A1] = R[S0];
            DEAD(NO_V0);
            CALL(800549E0, 2, 8005653C);
            rec = R[S3];
            goto note_on;
        }
        if (kind == 0xC0 || kind == 0xB0) {
            R[A2] = R[S2];
            handler = r32(HANDLERS + (kind == 0xB0 ? 0x10 : 4));
            goto handle3;
        }
        if (kind == 0xE0) goto pitch;
        if (kind == 0xFF) {
            R[A2] = R[S2] & 0xFF;
            if (R[A2] == 0x2F) goto track_end;
            handler = r32(HANDLERS + 0xC);
            goto handle3;
        }
        R[V0] = R[S5];
        goto out;
    note_on:
        w32(rec + 0x90, R[V0]);
        R[A0] = R[S1]; R[A1] = R[S0]; R[A2] = R[S2]; R[A3] = R[S4];
        handler = r32(HANDLERS);
        DEAD(NO_V0);
        CALL_AT(handler, 4, 80056560);
        R[V0] = R[S5];
        goto out;
    pitch:
        handler = r32(HANDLERS + 8);
        DEAD(NO_V0);
        CALL_AT(handler, 2, 800565C4);
        R[V0] = R[S5];
        goto out;
    track_end:
        R[S5] = 1;
        R[A2] = 0x2F;
        DEAD(NO_V0);
        CALL(80056060, 3, 800565F4);
        R[V0] = R[S5];
        goto out;
    handle3:
        DEAD(NO_V0);
        CALL_AT(handler, 3, 8005661C);
        R[V0] = R[S5];
    out:
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 6);
    default:
        return leave_it(pc);
    }
}

/* The players laid out in the memory a0 points at (USA 8005697C): a1 players, a2 tracks each (the two kept as halves at
 * 0x8006E070 and 0x8006E072), each player's word in the table at 0x8006D7F0 the address of its tracks, 0xB0 bytes each; and
 * every track's flags, pending start, counters and volumes (+0x58 to +0x5E: 0x7F) cleared. */
int players_laid_out(void)
{
    uint32_t p, t, players = (uint32_t)(int32_t)(int16_t)R[A1], per = s16(R[A2]), base = R[A0];
    mem_w16(0x8006E070u, R[A1]);
    mem_w16(0x8006E072u, R[A2]);
    for (p = 0; (int32_t)p < (int32_t)players; p++) w32(PLAYERS + p * 4, base + (p * per) * 0xB0);
    for (p = 0; (int32_t)p < (int32_t)s16(h16(0x8006E070u)); p++)
        for (t = 0; (int32_t)t < (int32_t)s16(h16(0x8006E072u)); t++) {
            uint32_t at = t * 0xB0;
#define TRACK(o) (r32(PLAYERS + p * 4) + at + (o)) /* read again for each store: with nonsense the table lies on the tracks */
            w32(TRACK(0x98), 0);
            mem_w8(TRACK(0x22), 0xFF);
            mem_w8(TRACK(0x23), 0);
            mem_w16(TRACK(0x48), 0);
            mem_w16(TRACK(0x4A), 0);
            w32(TRACK(0x9C), 0);
            w32(TRACK(0xA0), 0);
            mem_w16(TRACK(0x4C), 0);
            w32(TRACK(0xAC), 0);
            w32(TRACK(0xA8), 0);
            w32(TRACK(0xA4), 0);
            mem_w16(TRACK(0x4E), 0);
            mem_w16(TRACK(0x58), 0x7F);
            mem_w16(TRACK(0x5A), 0x7F);
            mem_w16(TRACK(0x5C), 0x7F);
            mem_w16(TRACK(0x5E), 0x7F);
#undef TRACK
        }
    R[V0] = (int32_t)s16(h16(0x8006E070u)) > 0 ? 0 : s16(h16(0x8006E070u));
    SPARE(COMPILED);
    return 1;
}

/* The speed of the player's clock chosen from a mode a0 (USA 80056B54): the library is asked what kind of video it has
 * (8004BFD4: 0 or 1), bit 12 of the mode is kept apart (the word at 0x800606C8 is 1 when it was set) and the mode itself
 * (0x800606C4) is a number from 0 to 5, or a speed already. The word at 0x8006D7EC (the clock) is then 0x3C or 0x32 by the
 * kind for modes 0 and 5, 0x32 for 4 (which the mode is made 5 or 0x32 by the kind), 0x3C for 1 (the mode is 5 for kind 0),
 * 0x78 for 3, 0xF0 for 2, the number itself when it is 6 or more and 0x3C when it is less than 0. */
uint32_t clock_speed_chosen(uint32_t pc)
{
    uint32_t v0, v1, kind;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        DEAD(NO_V0);
        CALL(8004BFD4, 0, 80056B68);
        kind = R[V0];
        if (R[S0] & 0x1000) {
            w32(0x800606C8u, 1);
            w32(0x800606C4u, R[S0] & 0xFFF);
        } else {
            w32(0x800606C8u, 0);
            w32(0x800606C4u, R[S0]);
        }
        v1 = r32(0x800606C4u);
        if ((int32_t)v1 >= 6) { v0 = 0; w32(0x8006D7ECu, v1); goto out; }
        if ((int32_t)v1 < 0) { v0 = 0x3C; w32(0x8006D7ECu, v0); goto out; }
        switch (v1) {
        case 0: case 5:
            v0 = kind == 1 ? 0x32 : 0x3C;
            w32(0x8006D7ECu, v0);
            break;
        case 1:
            v0 = 0x3C;
            w32(0x8006D7ECu, v0);
            if (kind == 0) v0 = 5;
            w32(0x800606C4u, v0);
            break;
        case 2: v0 = 0xF0; w32(0x8006D7ECu, v0); break;
        case 3: v0 = 0x78; w32(0x8006D7ECu, v0); break;
        default:
            v0 = 5;
            w32(0x8006D7ECu, 0x32);
            w32(0x800606C4u, kind == 1 ? 5 : 0x32);
            break;
        }
    out:
        R[V0] = v0;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* The player's turn each tick (USA 80055550): unless the word at 0x8006D7E4 says one is under way, it is set, 80057674 is
 * asked, and every track of every player in use (the bits of the word at 0x8006D7E8, tracks and players as halves at
 * 0x8006E072 and 0x8006E070) is looked at by its flag word at +0x98: bit 0 (going) has it advanced (80055F2C), then bits 4, 5, 6
 * and 7 each a call of their own (800557C4, 80055AE4, 80056E6C twice); bit 1 (80055E90), bit 3 (80056744) and bit 2 (the
 * track reset, 800567A4, and the flags cleared) after that. The word is then cleared. */
uint32_t players_ticked(uint32_t pc)
{
    uint32_t rec;
    switch (pc) {
    case 0:
        frame_in(0x48, 0x20, 9);
        if (r32(0x8006D7E4u) == 1) { R[V0] = 1; goto out; }
        w32(0x8006D7E4u, 1);
        R[S7] = 0;
        DEAD(NO_V0);
        CALL(80057674, 0, 8005559C);
        R[V0] = s16(h16(0x8006E070u));
        if ((int32_t)R[V0] <= 0) goto done;
        R[S8] = PLAYERS;
        for (;;) {
            if ((r32(0x8006D7E8u) & (1u << (R[S7] & 31))) && (int32_t)s16(h16(0x8006E072u)) > 0) {
                R[S6] = 0;
                R[S2] = R[S8];
                R[S5] = R[S7] << 16;
                R[S4] = (uint32_t)((int32_t)R[S5] >> 16);
                R[S3] = 0;
                R[S0] = 0;
                for (;;) {
                    rec = r32(R[S2]) + R[S0];
                    if (r32(rec + FLAGS) & 1) {
                        R[A0] = R[S4];
                        R[S1] = (uint32_t)((int32_t)R[S3] >> 16);
                        R[A1] = R[S1];
                        DEAD(NO_V0);
                        CALL(80055F2C, 2, 80055628);
                        if (r32(r32(R[S2]) + R[S0] + FLAGS) & 0x10) {
                            R[A0] = R[S4]; R[A1] = R[S1];
                            DEAD(NO_V0);
                            CALL(800557C4, 2, 80055650);
                        }
                        if (r32(r32(R[S2]) + R[S0] + FLAGS) & 0x20) {
                            R[A0] = R[S4]; R[A1] = R[S1];
                            DEAD(NO_V0);
                            CALL(80055AE4, 2, 80055678);
                        }
                        if (r32(r32(R[S2]) + R[S0] + FLAGS) & 0x40) {
                            R[A0] = R[S4]; R[A1] = R[S1];
                            DEAD(NO_V0);
                            CALL(80056E6C, 2, 800556A0);
                        }
                        if (r32(r32(R[S2]) + R[S0] + FLAGS) & 0x80) {
                            R[A0] = R[S4]; R[A1] = R[S1];
                            DEAD(NO_V0);
                            CALL(80056E6C, 2, 800556C8);
                        }
                    }
                    if (r32(r32(R[S2]) + R[S0] + FLAGS) & 2) {
                        R[A0] = (uint32_t)((int32_t)R[S5] >> 16);
                        R[A1] = (uint32_t)((int32_t)R[S3] >> 16);
                        DEAD(NO_V0);
                        CALL(80055E90, 2, 800556F0);
                    }
                    if (r32(r32(R[S2]) + R[S0] + FLAGS) & 8) {
                        R[A0] = (uint32_t)((int32_t)R[S5] >> 16);
                        R[A1] = (uint32_t)((int32_t)R[S3] >> 16);
                        DEAD(NO_V0);
                        CALL(80056744, 2, 80055718);
                    }
                    if (r32(r32(R[S2]) + R[S0] + FLAGS) & 4) {
                        R[A0] = (uint32_t)((int32_t)R[S5] >> 16);
                        R[A1] = (uint32_t)((int32_t)R[S3] >> 16);
                        DEAD(NO_V0);
                        CALL(800567A4, 2, 80055740);
                        w32(r32(R[S2]) + R[S0] + FLAGS, 0);
                    }
                    R[S3] += 0x10000;
                    R[S6] += 1;
                    R[S0] += 0xB0;
                    if (!((int32_t)R[S6] < (int32_t)s16(h16(0x8006E072u)))) break;
                }
            }
            R[S7] += 1;
            R[S8] += 4;
            if (!((int32_t)R[S7] < (int32_t)s16(h16(0x8006E070u)))) break;
        }
        R[V0] = 0;
    done:
        w32(0x8006D7E4u, 0);
    out:
        SPARE(COMPILED);
        return frame_out(0x48, 0x20, 9);
    default:
        return leave_it(pc);
    }
}
