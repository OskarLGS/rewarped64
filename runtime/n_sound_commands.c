/* The sound library's commands (USA 80033C54, 800352FC, 80034C1C). All three call the game's own library, so they are
 * written in parts (parts.h): the game's stack frame, the saved registers, and one `case` at each place where a call
 * returns. Their jump tables made every case a function of its own in the analysis; natives.txt lists the places where
 * the calls come back wherever they lie.
 *
 * Names are guesses from what they do. A level has up to 24 sounds going at once, one for each voice of the chip
 * (n_sound_voices.c): a record of 0x50 bytes, its first word the number the game knows it by, its flags at +4. One more
 * record, the "usual" (0x8006CF78), is what the next sounds start from. */
#include "parts.h"
#include "n_object.h"

enum {
    SOUNDS = 0x8006C7D8, USUAL = 0x8006CF78, MUSIC = 0x8006CFDC, TRACKS = 0x8006CFC8, /* the music's tracks: 0x14 bytes each */
    RAMP = 0x188, EFFECTS_VOLUME = 0x278, TRACKS_PLAYING = 0x284, LIBRARY = 0x2A6, /* relative to gp */
    SILENT = 0x6396347F
};

/* What the game does with a signed division, which stops the program when it cannot (never seen: the divisor is the
 * number of pictures a change takes, which is never 0). */
static int32_t quotient(int32_t a, int32_t b) { return b == 0 ? 0 : b == -1 ? (int32_t)(0u - (uint32_t)a) : a / b; }

/* A word anywhere, as the original reads it with its two halves of an unaligned load. */
static uint32_t word_at(uint32_t a) { return mem_r8(a) | mem_r8(a + 1) << 8 | mem_r8(a + 2) << 16 | (uint32_t)mem_r8(a + 3) << 24; }

/* A change to a sound, or to what sounds start from, or a question about one.
 *   a0: which sound: its number; 0 the usual record; -1 all of an owner's; -2 all that are playing (down to -0x62);
 *   a1: the property (the low 28 bits: 0 to 14, below), and in the top bits three flags put into the sound's own flags (the
 *       sign, 0x40000000, 0x20000000);
 *   a2: where its value is;   a3: the owner, when a0 is -1.
 * The sounds checked are those from the first one the music leaves free (gp + 0x28C) on. Answers 0 when done, -1 when a
 * sound that was named is not there, and for two properties what is asked.
 *
 * The properties (+ the sound's record): 0 volume (times the effects' volume, and set slowly when flag 4 of the record is
 * on: then +0x38 with +0x3C pictures to go and the step at +0x40), 1 pitch (+0x1E, slowly: +0x3A, +0x44, +0x48), 2 where
 * it is (as 3, after the game turns it by the camera), 3 where it is, 4 a byte at +0x18, 5 the object it comes from (+8),
 * 6 how many pictures a slow change takes (gp + 0x188, never 0), 7 a half at +0x1C, 8 four bits (9 to 12) of the flags,
 * from the value or the library, 9 nothing, 10 and 11 one bit each of the flags (14 and 13), 12 a byte at +0x19, 13 a key
 * (+0x10: set, or asked whether it is), 14 a nibble of the table the sound has (asked). What was changed and has to go to
 * the chip is told in the end (80051F54), a voice at a time. */
uint32_t sound_command(uint32_t pc)
{
    uint32_t sp;
#define REC R[S0]
#define PROP R[S7]
    switch (pc) {
    case 0:
        frame_in(0xC8, 0xA0, 9);
        sp = R[SP];
        R[S2] = R[A0]; R[S6] = R[A1]; R[S1] = R[A2]; R[S8] = R[A3];
        if (!(r32(G_FLAGS) & 0x1000) && !(r32(R[S8] + 0x100) & 0x40000)) { R[V0] = 0; goto out; } /* the owner must be one that is on */
        if ((int32_t)R[S2] < -0x62) { R[V0] = 0; goto out; }
        R[S3] = r32(R[GP] + 0x28C);
        R[S5] = SOUNDS + R[S3] * 0x50;
        if ((int32_t)R[S3] >= 0x18) goto none;
        PROP = R[S6] & 0x0FFFFFFF;
        w32(sp + 0x98, PROP << 2);
        R[S4] = R[S5] + 0x10;
        for (;;) {
            /* is this one of the sounds asked for, and where is its record */
            if ((int32_t)R[S2] > 0 || (int32_t)R[S2] < -2) { if (r32(R[S5]) != R[S2]) goto next; }
            if (R[S2] == (uint32_t)-1 && r32(R[S5] + 0xC) != R[S8]) goto next;
            REC = R[S2] ? R[S5] + 4 : USUAL;
            if (R[S2] && !(r32(REC) >> 3 & 1)) goto next; /* not playing */

#ifdef R64_JPN /* a sound that matters more than this is left alone */
            if ((int32_t)R[S6] < 0 && r32(R[S1]) && (int32_t)r32(R[S1]) < (int32_t)mem_r8(REC + 0x19)) goto next;
#endif
            if ((int32_t)R[S6] < 0) w32(REC, r32(REC) | 1);
            if (R[S6] & 0x40000000) w32(REC, r32(REC) | 2);
            if (R[S6] & 0x20000000) w32(REC, r32(REC) | 4);
            w32(R[SP] + 0x14, 0); /* what the chip is to be told: bits of 80051F54's second word */
            if (PROP >= 15) goto tell;

            if (PROP == 0) {
                if (r32(REC) >> 2 & 1) {
                    w32(REC + 0x3C, r32(R[GP] + RAMP));
                    mem_w16(REC + 0x38, r32(R[S1]) * (uint32_t)i16(R[GP] + EFFECTS_VOLUME) >> 14);
                    if (R[S2]) w32(REC + 0x40, (uint32_t)quotient(i16(REC + 0x38) - i16(REC + 0x1A), (int32_t)r32(R[GP] + RAMP)));
                    w32(REC, r32(REC) | 0x40);
                    goto tell;
                }
                mem_w16(REC + 0x1A, r32(R[S1]) * (uint32_t)i16(R[GP] + EFFECTS_VOLUME) >> 14);
                if (!R[S2]) goto tell;
                w32(R[SP] + 0x14, r32(R[SP] + 0x14) | 3);
                R[A0] = REC; R[A1] = REC + 0x20; R[A2] = (uint32_t)i16(REC + 0x1A);
                DEAD(NO_V0);
                CALL(8003328C, 3, 80033EF4);
                w32(R[SP] + 0x18, word_at(R[V0]));
                goto tell;
            }
            if (PROP == 1) {
                if (r32(REC) >> 2 & 1) {
                    uint32_t v = mem_r16(R[S1]), ramp = r32(R[GP] + RAMP);
                    mem_w16(REC + 0x3A, v);
                    w32(REC + 0x44, ramp);
                    w32(REC, r32(REC) | 0x80);
                    w32(REC + 0x48, (uint32_t)quotient((int32_t)(v - mem_r16(REC + 0x1E)), (int32_t)ramp));
                    goto tell;
                }
                mem_w16(REC + 0x1E, mem_r16(R[S1]));
                if (!R[S2]) goto tell;
                w32(R[SP] + 0x14, 0x10);
                {
                    int32_t scaled = (int32_t)(mem_r16(REC + 0x1E) * r32(GAME + 0x21C));
                    mem_w16(R[SP] + 0x24, (uint32_t)((scaled < 0 ? scaled + 0xFFF : scaled) >> 12));
                }
                goto tell;
            }
            if (PROP == 2) {
                sp = R[SP];
                w32(sp + 0x78, r32(R[S1])); w32(sp + 0x7C, r32(R[S1] + 4)); w32(sp + 0x80, r32(R[S1] + 8));
                R[A0] = sp + 0x78; R[A1] = R[S1]; R[A2] = 1;
                DEAD(NO_V0);
                CALL(800202CC, 3, 80033FF4);
            }
            if (PROP == 2 || PROP == 3) {
                sp = R[SP];
                w32(sp + 0x88, r32(R[S1])); w32(sp + 0x8C, r32(R[S1] + 4)); w32(sp + 0x90, r32(R[S1] + 8));
                if (r32(REC) >> 2 & 1) goto tell;
                w32(REC + 0x20, r32(R[S1])); w32(REC + 0x24, r32(R[S1] + 4)); w32(REC + 0x28, r32(R[S1] + 8));
                if (!R[S2]) goto tell;
                w32(R[S4] + 0x14, r32(R[S1])); w32(R[S4] + 0x18, r32(R[S1] + 4)); w32(R[S4] + 0x1C, r32(R[S1] + 8));
                w32(sp + 0x14, 3);
                R[A0] = REC; R[A1] = REC + 0x20; R[A2] = (uint32_t)i16(REC + 0x1A);
                DEAD(NO_V0);
                CALL(8003328C, 3, 80034074);
                w32(R[SP] + 0x18, word_at(R[V0]));
                goto tell;
            }
            if (PROP == 4) mem_w8(REC + 0x18, mem_r8(R[S1]));
            else if (PROP == 5) w32(REC + 8, r32(R[S1]));
            else if (PROP == 6) { w32(R[GP] + RAMP, r32(R[S1])); if (!r32(R[S1])) w32(R[GP] + RAMP, 1); }
            else if (PROP == 7) { mem_w16(REC + 0x1C, mem_r16(R[S1])); w32(REC, r32(REC) | 0x10); }
            else if (PROP == 8) {
                uint32_t value = r32(R[S1]), four;
                if (value == 1) {
                    R[A0] = 1;
                    DEAD(NO_V0);
                    CALL(80033000, 1, 800341BC);
                    four = R[V0] & 0xF;
                } else four = value & 0xF;
                w32(REC, (r32(REC) & ~0x1E00u) | four << 9);
            }
            else if (PROP == 10) w32(REC, (r32(REC) & ~0x4000u) | (r32(R[S1]) << 6 & 0x4000));
            else if (PROP == 11) w32(REC, (r32(REC) & ~0x2000u) | (r32(R[S1]) << 5 & 0x2000));
            else if (PROP == 12) mem_w8(REC + 0x19, mem_r8(R[S1]));
            else if (PROP == 13) {
                if (!R[S1]) { R[V0] = r32(REC + 0x10) != SILENT; goto out; }
                w32(REC + 0x10, r32(R[S1]));
            }
            else if (PROP == 14) {
                uint32_t value = r32(R[S1]), place, list, at;
                int32_t n;
                if (value == 0x100) { R[V0] = !(r32(REC) & 0x40010); goto out; }
                R[A0] = R[S4]; R[A1] = 1; R[A2] = 0;
                DEAD(NO_V0);
                CALL(800142B4, 3, 800340C4);
                place = R[V0];
                if ((int32_t)place >= -0xFE || (int32_t)r32(place + 0xC) < 2) { R[V0] = 0; goto out; }
                n = (int32_t)(r32(r32(REC + 8) + 0xDC) - r32(r32(REC + 8) + 0xE0)) + 2;
                list = r32(place + 0x14);
                if (n < 0 || n >= (int32_t)r32(list)) { R[V0] = 0; goto out; }
                at = mem_r8(list + (uint32_t)((n + (int32_t)((uint32_t)n >> 31)) >> 1) + 4);
                R[V0] = n & 1 ? at >> 4 : at & 0xF;
                goto out;
            }
        tell:
            if (r32(R[SP] + 0x14)) {
                w32(R[SP] + 0x10, 1u << R[S3]);
                R[A0] = R[SP] + 0x10;
                DEAD(NO_V0);
                CALL(80051F54, 1, 80034260);
            }
            if ((int32_t)R[S2] >= 0) { R[V0] = 0; goto out; }
        next:
            R[S3]++; R[S4] += 0x50; R[S5] += 0x50;
            if ((int32_t)R[S3] >= 0x18) break;
        }
    none:
        R[V0] = (int32_t)R[S2] >= 0 ? (uint32_t)-1 : 0;
    out:
        SPARE(COMPILED);
        return frame_out(0xC8, 0xA0, 9);
    default:
        return leave_it(pc);
    }
#undef REC
#undef PROP
}

/* One of the music's tracks (a0: its record, a half at +0 the number the library gave it, a word at +4 what it is doing) told
 * to do something (a1), each by its own call of the library: 0 and 3 mark it 1 (the first is given a2 as a volume; probably
 * start, and go on after a hold), 1 marks it 2 (hold), 2 marks it 0 (stop), 4 sets its two volumes (the halves of a2, kept at +0x10 and +0x12) for each of the tracks playing
 * (gp + 0x284, the same call each time). Nothing is done for no track, and 0 is answered for a number after these. */
uint32_t track_command(uint32_t pc)
{
    uint32_t track, what;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        track = R[S1] = R[A0];
        what = R[A1];
        R[A3] = R[A2];
        if (!track) goto out;
        if (what >= 5) { R[V0] = 0; goto out; }
        R[A0] = (uint32_t)i16(R[GP] + LIBRARY);
        R[A1] = (uint32_t)i16(track);
        if (what == 0) {
            R[A2] = 1;
            R[A3] = (uint32_t)(int32_t)(int16_t)R[A3];
            R[V0] = 1; w32(track + 4, 1);
            DEAD(NO_V0);
            CALL(80054FD4, 4, 80035360);
        } else if (what == 1) {
            R[V0] = 2; w32(track + 4, 2);
            DEAD(NO_V0);
            CALL(80056950, 2, 8003537C);
        } else if (what == 2) {
            w32(track + 4, 0);
            DEAD(NO_V0);
            CALL(80054F70, 2, 80035394);
        } else if (what == 3) {
            R[V0] = 1; w32(track + 4, 1);
            DEAD(NO_V0);
            CALL(800550D0, 2, 800353B0);
        } else {
            R[S0] = 0;
            R[V0] = (uint32_t)((int32_t)R[A3] >> 16);
            mem_w16(track + 0x10, R[V0]);
            mem_w16(track + 0x12, R[A3]);
            if (i16(R[GP] + TRACKS_PLAYING) > 0) {
                do {
                    R[A0] = (uint32_t)i16(R[GP] + LIBRARY);
                    R[A1] = (uint32_t)i16(R[S1]);
                    R[A2] = (uint32_t)i16(R[S1] + 0x10);
                    R[A3] = (uint32_t)i16(R[S1] + 0x12);
                    R[S0]++;
                    DEAD(NO_V0);
                    CALL(80056DAC, 4, 800353E8);
                } while ((int32_t)R[S0] < i16(R[GP] + TRACKS_PLAYING));
                R[V0] = 0;
            }
        }
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The two music tracks put into one of two mixes by a0 (its number after 8 bits down: 3 for the second mix, anything else
 * for the first), and the loudness told to the library. Nothing when fewer than two tracks play (gp + 0x284, which also
 * falls in from the instruction before the function, so this starts there) or the library is not in its state 3.
 * The first mix is track 2 told 1 and track 1 told 3, and a loudness of 0; the second is track 1 told 2 and track 2 told 0
 * (with 1 for a volume), and a loudness of 0x3FFF if either of the options screen's two music numbers is not 0. The
 * library is told the loudness for track 2 (what track_command does with 4 would set it, but this calls it directly). */
uint32_t music_tracks_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        R[V0] = (uint32_t)i16(R[GP] + TRACKS_PLAYING);
        frame_in(0x18, 0x10, 1);
        if ((int32_t)R[V0] < 2) { R[V0] = 1; goto out; }
        if (r32(R[GP] + 0x2A0) != 3) { R[V0] = 3; goto out; }
        if ((int32_t)R[A0] >> 8 != 3) {
            R[S0] = MUSIC;
            R[A0] = R[S0]; R[A1] = 1; R[A2] = 0;
            DEAD(NO_V0);
            CALL(800352FC, 3, 80034C74);
            R[A0] = R[S0] - 0x14; R[A1] = 3; R[A2] = 0;
            DEAD(NO_V0);
            CALL(800352FC, 3, 80034C84);
            w32(R[GP] + 0x290, 0);
        } else {
            w32(R[GP] + 0x290, r32(GAME + 0xEC) || r32(GAME + 0xE8) ? 0x3FFF : 0);
            R[S0] = TRACKS;
            R[A0] = R[S0]; R[A1] = 2; R[A2] = 0;
            DEAD(NO_V0);
            CALL(800352FC, 3, 80034CDC);
            R[A0] = R[S0] + 0x14; R[A1] = 0; R[A2] = 1;
            DEAD(NO_V0);
            CALL(800352FC, 3, 80034CEC);
        }
        R[A0] = (uint32_t)i16(R[GP] + LIBRARY);
        R[A2] = (uint32_t)i16(R[GP] + 0x290);
        R[A1] = (uint32_t)i16(MUSIC);
        R[A3] = R[A2];
        DEAD(NO_V0);
        CALL(80056DAC, 4, 80034D04);
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}
