/* The music player's notes and voices (USA 80057E60 to 80059C54): starting a note on the chip's voices. The layout of
 * players, tracks and banks is in n_music_player.c and n_music_banks.c. A voice is a record of 54 bytes from 0x8006E080;
 * what the "chosen instrument" bytes at 0x8006E878 to 0x8006E892 hold is a work area the calls below fill in one after the
 * other: the note, the volume, the tone's bytes, the voice picked. Names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"

enum { PLAYERS = 0x8006D7F0, VOICE_RECORD = 0x8006E080, WORK = 0x8006E878, VOICE_COUNT = 0x8006E874 };

static uint32_t h16(uint32_t a) { return mem_r16(a); }
static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }
static uint32_t byte_at(uint32_t a) { return mem_r8(a); }

/* A note started (USA 80057E60): a0 holds the player (low byte) and the track (the next), a1 the bank, a2 the
 * instrument, a3 the note, and on the stack the velocity (0 sends it to the note-off call 800583E4) and the channel's
 * volume. The instrument is chosen (8005A950), the work area filled in (note, the volume scaled by the track's
 * channel half over 127, the instrument's bytes), then every tone the note falls in (8005A320) gets a voice (80058658)
 * with a record of the note's numbers, and the voice is set going (800588E4, then 80058CB4 or 80058AF4 and
 * 80059308). Answers a bit for each voice used, -1 when one could not be had, or -1 when the instrument could not
 * be chosen. */
uint32_t note_started(uint32_t pc)
{
    uint32_t sp, i, at, tone, v;
    switch (pc) {
    case 0:
        frame_in(0x150, 0x128, 9);
        sp = R[SP];
        R[S3] = 0;
        R[S5] = R[A0];
        R[S1] = R[A1];
        R[S8] = R[A3];
        mem_w16(sp + 0x110, R[A2]);
        R[S0] = s16(R[A0]);
        R[S7] = r32(PLAYERS + (R[A0] & 0xFF) * 4) + ((R[A0] >> 8) & 0xFF) * 0xB0;
        R[S6] = h16(sp + 0x160);
        mem_w16(sp + 0x118, h16(sp + 0x164));
        R[A0] = s16(R[A1]);
        R[A1] = s16(R[A2]);
        DEAD(NO_V0);
        CALL(8005A950, 2, 80057F00);
        sp = R[SP];
        if (R[V0]) { R[V0] = 0xFFFFFFFFu; goto out; }
        mem_w16(WORK + 0x16, R[S5]);
        mem_w8(WORK + 2, R[S8]);
        mem_w8(WORK + 3, 0);
        if (R[S0] == 0x21) mem_w8(WORK + 4, R[S6]);
        else {
            v = (uint32_t)((int32_t)R[S6] * (int32_t)s16(h16(R[S7] + byte_at(R[S7] + 0x17) * 2 + 0x60)));
            mem_w8(WORK + 4, (uint32_t)((int32_t)v / 127));
        }
        R[S2] = WORK + 5;
        mem_w8(WORK + 5, byte_at(sp + 0x118));
        at = r32(0x8006E864u) + (s16(h16(sp + 0x110)) << 4);
        mem_w8(WORK + 0xA, byte_at(at + 1));
        mem_w8(WORK + 0xB, byte_at(at + 4));
        mem_w8(WORK, byte_at(at));
        if (!(byte_at(WORK + 7) < h16(r32(0x8006E86Cu) + 0x12))) { R[V0] = 0xFFFFFFFFu; goto out; }
        if (R[S6] == 0) {
            R[A0] = s16(R[S5]); R[A1] = s16(R[S1]); R[A2] = s16(h16(sp + 0x110)); R[A3] = R[S8] & 0xFFFF;
            DEAD(NO_V0);
            CALL(800583E4, 4, 8005801C);
            R[S3] = R[V0];
            goto done;
        }
        R[A0] = sp + 0x90; R[A1] = sp + 0x10;
        DEAD(NO_V0);
        CALL(8005A320, 2, 8005802C);
        R[S4] = R[V0];
        R[S1] = 0;
        if ((R[S4] & 0xFF) == 0) goto done;
        R[S0] = R[S2] + 0x13;
        R[S2] += 0x15;
        for (;;) {
            sp = R[SP];
            i = R[S1] & 0xFF;
            mem_w16(R[S0], byte_at(sp + 0x10 + i));
            v = byte_at(sp + 0x90 + i);
            mem_w8(R[S0] - 0xC, v);
            tone = ((v + (byte_at(R[S0] - 0x11) << 4)) << 5) + r32(0x8006E870u);
            mem_w8(R[S0] - 9, byte_at(tone));
            mem_w8(R[S0] - 0xB, byte_at(tone + 2));
            mem_w8(R[S0] - 0xA, byte_at(tone + 3));
            mem_w8(R[S0] - 8, byte_at(tone + 4));
            mem_w8(R[S0] - 7, byte_at(tone + 5));
            mem_w8(R[S0] - 4, byte_at(tone + 1));
            mem_w8(R[S0] - 6, byte_at(tone + 6));
            mem_w8(R[S0] - 5, byte_at(tone + 7));
            R[A0] = 0;
            DEAD(NO_V0);
            CALL(80058658, 1, 800580E8);
            sp = R[SP];
            v = R[V0] & 0xFF;
            mem_w16(R[S0] + 2, v);
            if (!((int32_t)v < (int32_t)byte_at(VOICE_COUNT))) { R[S3] = 0xFFFFFFFFu; goto next; }
            at = v * 54;
            mem_w8(VOICE_RECORD + 0x1D + at, 1);
            mem_w16(VOICE_RECORD + 2 + at, 0);
            mem_w16(VOICE_RECORD + 0x10 + at, R[S5]);
            mem_w16(VOICE_RECORD + 0x18 + at, byte_at(R[S0] - 0x17));
            mem_w16(VOICE_RECORD + 0x12 + at, byte_at(R[S0] - 0x11));
            mem_w16(VOICE_RECORD + 0x14 + at, h16(sp + 0x110));
            if (s16(R[S5]) != 0x21) {
                mem_w16(VOICE_RECORD + 8 + at, R[S6]);
                mem_w16(VOICE_RECORD + 0xC + at, byte_at(R[S7] + 0x17));
            }
            mem_w8(VOICE_RECORD + 0xA + at, byte_at(sp + 0x118));
            mem_w16(VOICE_RECORD + 0x16 + at, byte_at(R[S0] - 0xC));
            mem_w16(VOICE_RECORD + 0xE + at, R[S8]);
            mem_w16(VOICE_RECORD + 0x1A + at, byte_at(R[S0] - 9));
            mem_w16(VOICE_RECORD + at, h16(R[S0]));
            DEAD(NO_V0);
            CALL(800588E4, 0, 80058340);
            if (s16(h16(R[S0])) == 0xFF) {
                R[A0] = byte_at(R[S2]);
                DEAD(NO_V0);
                CALL(80058CB4, 1, 8005835C);
                goto joined;
            }
            DEAD(NO_V0);
            CALL(80058AF4, 0, 8005836C);
            R[A0] = R[S4] & 0xFF;
            R[A1] = R[V0] & 0xFFFF;
            DEAD(NO_V0);
            CALL(80059308, 2, 80058378);
        joined:
            R[S3] |= 1u << (s16(h16(0x8006E892u)) & 31);
        next:
            R[S1] += 1;
            if (!((R[S1] & 0xFF) < (R[S4] & 0xFF))) break;
        }
    done:
        R[V0] = R[S3];
    out:
        SPARE(COMPILED);
        return frame_out(0x150, 0x128, 9);
    default:
        return leave_it(pc);
    }
}

/* A voice picked for a note (USA 80058658): the first of the voices (their count is at 0x8006E874) that is not in use and
 * is not winding down (its byte at +0x1D and half at +6 are 0). With none free, the one with the lowest priority (the
 * half at +0x1A; what is in the work area's byte at 0x8006E887 is the note's own) among those that qualify: of equal
 * priority the one with the smaller half at +6, then the one that has waited longest (the half at +2). With none that
 * qualifies, the number just past the last voice. Every voice then gets one more in its +2 (its age), the picked one's
 * is cleared, its priority is the note's, its +6 is 0x7FFF; and a voice found held (byte 2) makes the library's
 * 80057AB0 be called with 0 and 0xFFFFFF. The shadow of the voice's chip registers has its +0x2A half cleared.
 * Answers the voice's number. */
uint32_t voice_picked(uint32_t pc)
{
    uint32_t count, best = 99, found = 0, low_t3 = 0xFFFF, age = 0, from = 99, prio, i, rec, a, s, v, idx;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x20, 1);
        R[S0] = 99;
        prio = byte_at(0x8006E887u);
        count = byte_at(VOICE_COUNT);
        for (i = 0; i < count; i++) {
            rec = VOICE_RECORD + i * 54;
            if (byte_at(rec + 0x1D) == 0 && h16(rec + 6) == 0) { best = i; goto picked; }
            a = s16(h16(rec + 0x1A));
            if ((int32_t)a < (int32_t)(prio & 0xFFFF)) {
                prio = a; from = i; low_t3 = h16(rec + 6); age = h16(rec + 2); found = 1;
            } else if (a == (prio & 0xFFFF)) {
                s = h16(rec + 6);
                found++;
                if (s < (low_t3 & 0xFFFF)) { age = h16(rec + 2); low_t3 = s; from = i; }
                else if (s == (low_t3 & 0xFFFF)) {
                    v = s16(h16(rec + 2));
                    if ((int32_t)age < (int32_t)v) { age = v; from = i; }
                }
            }
        }
        if (best == 99) best = (found & 0xFF) ? from : count;
    picked:
        idx = best & 0xFF;
        R[S0] = best;
        if ((int32_t)idx < (int32_t)byte_at(VOICE_COUNT)) {
            for (i = 0; i < byte_at(VOICE_COUNT); i++) {
                rec = VOICE_RECORD + i * 54;
                mem_w16(rec + 2, h16(rec + 2) + 1);
            }
            rec = VOICE_RECORD + idx * 54;
            mem_w16(rec + 2, 0);
            mem_w16(rec + 0x1A, byte_at(0x8006E887u));
            if (byte_at(rec + 0x1D) == 2) {
                R[A0] = 0; R[A1] = 0x00FFFFFFu;
                DEAD(NO_V0);
                CALL(80057AB0, 2, 800588AC);
            }
        }
        R[V0] = R[S0] & 0xFF;
        mem_w16(VOICE_RECORD + 0x2A + R[V0] * 54, 0);
        SPARE(COMPILED);
        return frame_out(0x28, 0x20, 1);
    default:
        return leave_it(pc);
    }
}

/* The chosen voice's record and shadow of the chip's registers set for the note in the work area (USA 800588E4): its
 * half at +6 is 0x7FFF, its bit is cleared in each of the sixteen words from 0x8006E738, the half at 0x8006E896
 * is the tone's number, and the shadow (16 bytes a voice from 0x8006E5A0, flags a byte a voice from 0x8006E590)
 * is given the two halves the tone's record holds (at +0x10 and +0x12 plus the half 0x8006E818) and the flag
 * bits 8 and 0x30. The half at +0xC or +0xE of the instrument's record, by whether the note's number (the half at
 * 0x8006E890) is odd, goes to the shadow's +0x16. */
int voice_registers_loaded(void)
{
    uint32_t voice = s16(h16(0x8006E892u)), i, n, tone, v, flags;
    mem_w16(0x8006E894u, voice * 8);
    mem_w16(0x8006E896u, byte_at(0x8006E884u) + (byte_at(0x8006E87Fu) << 4));
    mem_w16(VOICE_RECORD + 6 + voice * 54, 0x7FFF);
    for (i = 0; i < 16; i++) w32(0x8006E738u + i * 4, r32(0x8006E738u + i * 4) & ~(1u << (voice & 31)));
    n = s16(h16(0x8006E890u));
    v = (n & 1) ? 0xC : 0xE;
    n = (uint32_t)(((int32_t)n - 1) / 2);
    mem_w16(0x8006E5B6u + s16(h16(0x8006E894u)) * 2, h16(r32(0x8006E864u) + (n << 4) + v));
    flags = byte_at(0x8006E590u + voice) | 8;
    mem_w8(0x8006E590u + voice, flags);
    tone = (((byte_at(0x8006E87Fu) << 4) + byte_at(0x8006E884u)) << 5) + r32(0x8006E870u);
    mem_w16(0x8006E5B8u + s16(h16(0x8006E894u)) * 2, h16(tone + 0x10));
    tone = (((byte_at(0x8006E87Fu) << 4) + byte_at(0x8006E884u)) << 5) + r32(0x8006E870u);
    mem_w16(0x8006E5BAu + s16(h16(0x8006E894u)) * 2, h16(tone + 0x12) + h16(0x8006E818u));
    voice = s16(h16(0x8006E892u));
    flags = byte_at(0x8006E590u + voice) | 0x30;
    mem_w8(0x8006E590u + voice, flags);
    R[V0] = flags;
    SPARE(COMPILED);
    return 1;
}

/* The pitch table's value for a note (USA 80058AF4 and 80058BB8): the table of 16 steps for each of the 12 notes of an
 * octave, at 0x800606DC, read at the note's place in the octave and the step (the eighth of the fine value, 15 at most)
 * and shifted by the octaves from the fifth up or down. */
static uint32_t pitch_of(int32_t note, uint32_t step)
{
    int32_t octave = note / 12, rest = note - octave * 12, shift = (int16_t)(octave - 5);
    uint32_t v = h16(0x800606DCu + (uint32_t)((rest * 16 + (int32_t)(step & 0xFFFF)) * 2));
    if (shift > 0) v <<= shift & 31;
    else if (shift < 0) v = (v & 0xFFFF) >> (-shift & 31);
    return v & 0xFFFF;
}

/* The pitch of the note in the work area (its number at 0x8006E87A plus 60 less the tone's base byte at 0x8006E888, the
 * fine byte at 0x8006E889 over 8) (USA 80058AF4). */
int note_pitch(void)
{
    uint32_t step = byte_at(0x8006E889u) >> 3;
    int32_t note = (int32_t)(int16_t)(byte_at(0x8006E87Au) + 0x3C - byte_at(0x8006E888u));
    R[V0] = pitch_of(note, step > 15 ? 15 : step);
    SPARE(COMPILED);
    return 1;
}

/* The same for the chosen tone's own base note (its byte at +4) and fine byte (+5): a0 the note, a1 the fine value of
 * 16 bits (USA 80058BB8). */
int tone_pitch(void)
{
    uint32_t tone = r32(0x8006E870u) + (((byte_at(0x8006E884u) + (byte_at(0x8006E87Fu) << 4))) << 5);
    uint32_t sum = (R[A1] & 0xFFFF) + byte_at(tone + 5), step = (uint32_t)((int32_t)sum >> 3), octave_up = 0;
    int32_t note;
    if ((int32_t)step >= 16) { octave_up = 1; step -= 16; }
    note = (int32_t)(int16_t)(R[A0] + 0x3C - byte_at(tone + 4) + octave_up);
    R[V0] = pitch_of(note, (uint32_t)(int32_t)(int16_t)step);
    SPARE(COMPILED);
    return 1;
}

/* A voice's volumes and its chip registers set going (USA 80059308, falling into 80059380): a1 is the pitch (the half
 * the shadow of the chip's registers gets at +4, 0x8006E5B4 + 16 a voice). The two volumes are the instrument's own,
 * the note's, the tone's and the voice's, each a share of 127 (or of 16129 for the first two); the player's and the
 * track's volumes (halves at +0x58 and +0x5A of the track's record) and the pan (bytes 0x8006E886, 0x8006E883 and
 * 0x8006E87D, each moving the volume of one side down from the middle); with the half at 0x8006E860 equal 1 both are
 * the louder; and unless the voice is on the 0x21 channel they are squared over 16383. Then the voice's bit in the
 * four lists (the record's +0x7C or 0x7E or the two of 0x8006E078 and 0x8006E778) is set or cleared. */
int voice_started(void)
{
    uint32_t voice = s16(h16(0x8006E892u)), both = h16(0x8006E88Eu), rec, v, a, left, right, vol, bits_lo, bits_hi, w;
    int32_t t;
    t = (int32_t)(byte_at(0x8006E87Cu) * (byte_at(r32(0x8006E86Cu) + 0x18) * 16383u)) / 16129;
    vol = ((uint32_t)t * byte_at(0x8006E882u) * byte_at(0x8006E885u)) / 16129;
    rec = r32(PLAYERS + (both & 0xFF) * 4) + ((both >> 8) & 0xFF) * 0xB0;
    right = vol;
    if (s16(both) != 0x21) {
        left = (vol * h16(rec + 0x58)) / 127;
        right = (vol * h16(rec + 0x5A)) / 127;
    } else left = vol;
    a = left;   /* a3 */
    vol = right; /* a2 */
    v = byte_at(0x8006E886u);
    if (v < 0x40) { left = (vol * v) / 63; vol = a; }
    else { left = vol; vol = (a * (0x7F - v)) / 63; }
    v = byte_at(0x8006E883u);
    if (v < 0x40) left = (left * v) / 63; else vol = (vol * (0x7F - v)) / 63;
    v = byte_at(0x8006E87Du);
    if (v < 0x40) left = (left * v) / 63; else vol = (vol * (0x7F - v)) / 63;
    if (s16(h16(0x8006E860u)) == 1) { if (vol < left) vol = left; else left = vol; }
    if (s16(h16(0x8006E88Eu)) != 0x21) { vol = (vol * vol) / 16383; left = (left * left) / 16383; }
    mem_w16(0x8006E5B4u + (voice * 8 & 0xFFFF) * 2, R[A1]);
    mem_w16(0x8006E5B0u + (voice * 8 & 0xFFFF) * 2, vol);
    mem_w16(0x8006E5B2u + (voice * 8 & 0xFFFF) * 2, left);
    mem_w8(0x8006E590u + voice, byte_at(0x8006E590u + voice) | 7);
    mem_w16(VOICE_RECORD + 4 + voice * 54, R[A1]);
    voice = s16(h16(0x8006E892u));
    if ((int32_t)voice < 16) { bits_lo = 1u << (voice & 31); bits_hi = 0; }
    else { bits_lo = 0; bits_hi = 1u << ((voice - 16) & 31); }
    if (byte_at(0x8006E88Cu) & 4) {
        mem_w16(0x8006E07Cu, h16(0x8006E07Cu) | bits_lo);
        mem_w16(0x8006E07Eu, h16(0x8006E07Eu) | bits_hi);
    } else {
        mem_w16(0x8006E07Cu, h16(0x8006E07Cu) & ~bits_lo);
        mem_w16(0x8006E07Eu, h16(0x8006E07Eu) & ~bits_hi);
    }
    w = h16(0x8006E078u) | bits_lo;
    mem_w16(0x8006E078u, w);
    mem_w16(0x8006E778u, h16(0x8006E778u) & ~w);
    w = h16(0x8006E07Au) | bits_hi;
    mem_w16(0x8006E07Au, w);
    R[V0] = h16(0x8006E77Au) & ~w;
    mem_w16(0x8006E77Au, R[V0]);
    SPARE(COMPILED);
    return 1;
}

/* The track's two volume halves set (a1 and a2, 127 at most) and every voice of the player's channel a0 (player in the
 * low byte, track in the next) given its volumes again (USA 80059C54). Each of its voices has the instrument chosen
 * again (8005A950) and the volume taken from the voice's own volume, the channel's value kept in the track at
 * +0x60 + 2 a channel, the instrument's, the tone's, and the two pans, as voice_started (80059308) does; the two are
 * written to the shadow of the chip's registers (0x8006E5B0 and 0x8006E5B2 + 16 a voice) and the voice's flags get 3.
 * Answers a0 as a signed half. */
uint32_t voices_volumes_set(uint32_t pc)
{
    uint32_t rec, v, a0, a1, a3, tone, vc;
    switch (pc) {
    case 0:
        frame_in(0x48, 0x28, 6);
        R[S2] = r32(PLAYERS + (R[A0] & 0xFF) * 4) + ((int32_t)(R[A0] & 0xFF00) >> 8) * 0xB0;
        mem_w16(R[S2] + 0x58, R[A1]);
        R[S5] = R[A0];
        mem_w16(R[S2] + 0x5A, R[A2]);
        if (h16(R[S2] + 0x58) >= 0x7F) mem_w16(R[S2] + 0x58, 0x7F);
        if (h16(R[S2] + 0x5A) >= 0x7F) mem_w16(R[S2] + 0x5A, 0x7F);
        R[S1] = 0;
        if (byte_at(VOICE_COUNT) == 0) goto out;
        R[S4] = 0x02040811u;
        R[S3] = 0x82082083u;
        for (;;) {
            R[S0] = s16(R[S1]) * 54;
            rec = VOICE_RECORD + R[S0];
            if (s16(h16(rec + 0x10)) != s16(R[S5])) { R[S1] += 1; goto next; }
            R[A0] = s16(h16(rec + 0x18));
            R[A1] = s16(h16(rec + 0x12));
            DEAD(NO_V0);
            CALL(8005A950, 2, 80059D5C);
            rec = VOICE_RECORD + R[S0];
            v = (uint32_t)((int32_t)s16(h16(rec + 8)) * (int32_t)s16(h16(R[S2] + s16(h16(rec + 0xC)) * 2 + 0x60)));
            a0 = (uint32_t)((int32_t)v / 127);
            v = byte_at(r32(0x8006E86Cu) + 0x18) * (a0 * 16383u);
            a0 = (uint32_t)((int32_t)v / 16129);
            v = a0 * byte_at(r32(0x8006E864u) + (s16(h16(rec + 0x14)) << 4) + 1);
            tone = r32(0x8006E870u) + (((s16(h16(rec + 0x12)) << 4) + s16(h16(rec + 0x16))) << 5);
            a1 = (v * byte_at(tone + 2)) / 16129;
            a0 = (a1 * h16(R[S2] + 0x58)) / 127;
            a1 = (a1 * h16(R[S2] + 0x5A)) / 127;
            v = byte_at(tone + 3);
            if (v < 0x40) a3 = (a1 * v) / 63;
            else { a3 = a1; a0 = (a0 * (0x7F - v)) / 63; }
            v = byte_at(r32(0x8006E864u) + (s16(h16(rec + 0x14)) << 4) + 4);
            if (v < 0x40) a3 = (uint32_t)((int32_t)((a3 & 0xFFFF) * v) / 63);
            else a0 = (uint32_t)((int32_t)((a0 & 0xFFFF) * (0x7F - v)) / 63);
            v = byte_at(rec + 0xA);
            if (v < 0x40) a3 = (uint32_t)((int32_t)((a3 & 0xFFFF) * v) / 63);
            else a0 = (uint32_t)((int32_t)((a0 & 0xFFFF) * (0x7F - v)) / 63);
            if (s16(h16(0x8006E860u)) == 1) { if ((a0 & 0xFFFF) < (a3 & 0xFFFF)) a0 = a3; else a3 = a0; }
            a0 &= 0xFFFF;
            a0 = a0 * a0;
            vc = (a3 & 0xFFFF) * (a3 & 0xFFFF);
            a3 = (uint32_t)((int32_t)vc / 16383);
            mem_w16(0x8006E5B2u + s16(R[S1]) * 16, a3);
            mem_w8(0x8006E590u + s16(R[S1]), byte_at(0x8006E590u + s16(R[S1])) | 3);
            a0 = (uint32_t)((int32_t)a0 / 16383);
            mem_w16(0x8006E5B0u + s16(R[S1]) * 16, a0);
            R[S1] += 1;
        next:
            if (!((int32_t)s16(R[S1]) < (int32_t)byte_at(VOICE_COUNT))) break;
        }
    out:
        R[V0] = s16(R[S5]);
        SPARE(COMPILED);
        return frame_out(0x48, 0x28, 6);
    default:
        return leave_it(pc);
    }
}

/* The same volumes for the voices of one note only (USA 8005A3D4): a0 the player and track, a1 the bank, a2 the
 * instrument, a3 the channel's value, and on the stack a last share (0 counts as 1; the byte over 63 moves one side
 * down). Voices that match all three have their volumes set (there is no call in the loop), and the channel's own value
 * kept in the track when it was 0. Answers how many it was. */
uint32_t note_volumes_set(uint32_t pc)
{
    uint32_t rec, v, a1, a2, tone, idx, prog;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 7);
        R[S3] = R[A3];
        R[S4] = 0;
        R[S5] = R[A0];
        R[S6] = R[A1];
        R[S0] = s16(R[A2]);
        R[S1] = r32(PLAYERS + (R[A0] & 0xFF) * 4) + ((int32_t)(R[A0] & 0xFF00) >> 8) * 0xB0;
        R[S2] = h16(R[SP] + 0x40);
        R[A0] = s16(R[A1]);
        R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(8005A950, 2, 8005A458);
        mem_w16(0x8006E88Eu, R[S5]);
        if (R[S2] == 0) R[S2] = 1;
        if ((R[S3] & 0xFFFF) == 0) R[S3] = 1;
        if (!((int32_t)R[S4] < (int32_t)byte_at(VOICE_COUNT))) goto out;
        prog = R[S0];
        R[S0] = prog << 4;
        for (idx = 0; (int32_t)s16(idx) < (int32_t)byte_at(VOICE_COUNT); idx++) {
            rec = VOICE_RECORD + s16(idx) * 54;
            if (s16(h16(rec + 0x10)) != s16(R[S5]) || s16(h16(rec + 0x14)) != prog || s16(h16(rec + 0x18)) != s16(R[S6])) continue;
            {
                uint32_t chan = R[S1] + byte_at(R[S1] + 0x17) * 2, cv = s16(h16(chan + 0x60));
                if (cv != (R[S3] & 0xFFFF) && cv == 0) mem_w16(chan + 0x60, 1);
            }
            v = (uint32_t)((int32_t)s16(h16(rec + 8)) * (int32_t)(R[S3] & 0xFFFF));
            v = (uint32_t)((int32_t)v / 127);
            v = byte_at(r32(0x8006E86Cu) + 0x18) * (v * 16383u);
            v = (uint32_t)((int32_t)v / 16129);
            v = v * byte_at(R[S0] + r32(0x8006E864u) + 1);
            tone = r32(0x8006E870u) + (((s16(h16(rec + 0x12)) << 4) + s16(h16(rec + 0x16))) << 5);
            v = (v * byte_at(tone + 2)) / 16129;
            a2 = (v * h16(R[S1] + 0x58)) / 127;       /* one side */
            a1 = (v * h16(R[S1] + 0x5A)) / 127;       /* the other */
            v = byte_at(tone + 3);
            if (v < 0x40) a1 = (a1 * v) / 63;
            else a2 = (a2 * (0x7F - v)) / 63;
            v = byte_at(r32(0x8006E864u) + (s16(h16(rec + 0x14)) << 4) + 4);
            if (v < 0x40) a1 = (a1 * v) / 63; else a2 = (a2 * (0x7F - v)) / 63;
            v = R[S2] & 0xFF;
            if (v < 0x40) a1 = (a1 * v) / 63; else a2 = (a2 * (0x7F - v)) / 63;
            if (s16(h16(0x8006E860u)) == 1) { if (a2 < a1) a2 = a1; else a1 = a2; }
            mem_w16(0x8006E5B0u + s16(idx) * 16, (a2 * a2) / 16383);
            mem_w16(0x8006E5B2u + s16(idx) * 16, (a1 * a1) / 16383);
            mem_w8(0x8006E590u + s16(idx), byte_at(0x8006E590u + s16(idx)) | 3);
            R[S4] += 1;
        }
    out:
        R[V0] = R[S4];
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 7);
    default:
        return leave_it(pc);
    }
}

/* The player's voices made ready for a0 voices (24 at most; USA 80057B00): the library's transfer flag cleared
 * (80057E20 with 0), 0x20 bytes of the chip's side set (8004F9B4 with 0x20 and 0x8006E940), the shadow of the chip's registers
 * and flags cleared, the count kept in the byte at 0x8006E874, and for each voice a record set to its start and its bit sent to the chip's
 * library (80051F54, with the record's description on the stack: the voice's bit, the volumes 0x1000, the pitch...)
 * and the voice given back (80059238 with the number in the half at 0x8006E892). Then the main
 * volumes (0x3FFF), the lists of voices cleared, and 80057674 asked. Answers what it did. */
uint32_t voices_prepared(uint32_t pc)
{
    uint32_t i, sp, at, count;
    switch (pc) {
    case 0:
        frame_in(0x60, 0x50, 2);
        R[S1] = R[A0];
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(80057E20, 1, 80057B1C);
        mem_w16(0x8006E818u, 0);
        R[A0] = 0x20; R[A1] = 0x8006E940u;
        DEAD(NO_V0);
        CALL(8004F9B4, 2, 80057B34);
        for (i = 0; i < 0xC0; i++) mem_w16(0x8006E5B0u + i * 2, 0);
        for (i = 0; i < 0x18; i++) mem_w8(0x8006E590u + i, 0);
        mem_w16(0x8006E8F0u, 0);
        for (i = 0; i < 16; i++) mem_w8(0x8006E898u + i, 0);
        mem_w8(0x8006E874u, (R[S1] & 0xFF) < 0x18 ? R[S1] : 0x18);
        sp = R[SP];
        count = byte_at(0x8006E874u);
        w32(sp + 0x14, 0x60093);
        R[S0] = 0;
        mem_w16(sp + 0x24, 0x1000);
        w32(sp + 0x2C, 0x1000);
        mem_w16(sp + 0x4A, 0x80FF);
        mem_w16(sp + 0x18, 0);
        mem_w16(sp + 0x1A, 0);
        mem_w16(sp + 0x4C, 0x4000);
        if (count == 0) goto tail;
        R[S1] = 0xFF;
        for (;;) {
            sp = R[SP];
            at = (R[S0] & 0xFFFF) * 54;
            mem_w16(0x8006E082u + at, 0x18);
            mem_w16(0x8006E090u + at, 0xFFFF);
            mem_w16(0x8006E080u + at, R[S1]);
            mem_w8(0x8006E09Du + at, 0);
            mem_w16(0x8006E084u + at, 0);
            mem_w16(0x8006E086u + at, 0);
            mem_w16(0x8006E092u + at, 0);
            mem_w16(0x8006E094u + at, 0);
            mem_w16(0x8006E096u + at, R[S1]);
            mem_w16(0x8006E088u + at, 0);
            mem_w16(0x8006E08Cu + at, 0);
            mem_w8(0x8006E08Au + at, 0x40);
            mem_w16(0x8006E09Eu + at, 0);
            mem_w16(0x8006E0A0u + at, 0);
            mem_w16(0x8006E0A2u + at, 0);
            mem_w16(0x8006E0A4u + at, 0);
            mem_w16(0x8006E0AAu + at, 0);
            mem_w16(0x8006E0ACu + at, 0);
            mem_w16(0x8006E0AEu + at, 0);
            mem_w16(0x8006E0B0u + at, 0);
            mem_w16(0x8006E0B2u + at, 0);
            mem_w16(0x8006E0A6u + at, 0);
            w32(sp + 0x10, 1u << ((R[S0] & 0xFFFF) & 31));
            R[A0] = sp + 0x10;
            R[A1] = R[S0] & 0xFFFF;
            DEAD(NO_V0);
            CALL(80051F54, 1, 80057D6C);
            mem_w16(0x8006E892u, R[S0]);
            R[A0] = 1;
            DEAD(NO_V0);
            CALL(80059238, 1, 80057D7C);
            R[S0] += 1;
            if (!((R[S0] & 0xFFFF) < byte_at(0x8006E874u))) break;
        }
    tail:
        mem_w16(0x8006E788u, 0x3FFF);
        mem_w16(0x8006E78Au, 0x3FFF);
        mem_w16(0x8006E078u, 0);
        mem_w16(0x8006E07Au, 0);
        mem_w16(0x8006E778u, 0);
        mem_w16(0x8006E07Cu, 0);
        mem_w16(0x8006E07Eu, 0);
        w32(0x8006E780u, 0);
        w32(0x8006E784u, 0);
        mem_w8(0x8006E8A8u, 0);
        mem_w16(0x8006E860u, 0);
        mem_w16(0x8006E862u, 0x80);
        DEAD(NO_V0);
        CALL(80057674, 0, 80057E08);
        SPARE(COMPILED);
        return frame_out(0x60, 0x50, 2);
    default:
        return leave_it(pc);
    }
}

/* A note ended (USA 800583E4): a0 the player and track, a1 the bank, a2 the instrument, a3 the note. Every voice whose
 * note (+0xE), instrument (+0x14), player (+0x10) and bank (+0x18) are those: when its half at +0 is 0xFF it is
 * handed to 800591E0 with its number, otherwise it is given back (80059238, after its number is written to the half
 * at 0x8006E892). Answers how many voices were taken up. */
uint32_t note_stopped(uint32_t pc)
{
    uint32_t at;
    switch (pc) {
    case 0:
        frame_in(0x38, 0x18, 6);
        R[S0] = 0;
        R[S1] = 0;
        R[S5] = R[A3];
        if (byte_at(VOICE_COUNT) == 0) goto out;
        R[S4] = s16(R[A2]);
        R[S3] = s16(R[A0]);
        R[S2] = s16(R[A1]);
        for (;;) {
            at = (R[S0] & 0xFF) * 54;
            if (h16(0x8006E08Eu + at) == (R[S5] & 0xFFFF) && s16(h16(0x8006E094u + at)) == R[S4] &&
                s16(h16(0x8006E090u + at)) == R[S3] && s16(h16(0x8006E098u + at)) == R[S2]) {
                if (s16(h16(0x8006E080u + at)) == 0xFF) {
                    R[A0] = R[S0] & 0xFF;
                    R[S1] += 1;
                    DEAD(NO_V0);
                    CALL(800591E0, 1, 800584CC);
                    R[S0] += 1;
                    goto next;
                }
                mem_w16(0x8006E892u, R[S0] & 0xFF);
                R[A0] = 0;
                DEAD(NO_V0);
                CALL(80059238, 1, 800584E4);
                R[S1] += 1;
            }
            R[S0] += 1;
        next:
            if (!((R[S0] & 0xFF) < byte_at(VOICE_COUNT))) break;
        }
    out:
        R[V0] = R[S1];
        SPARE(COMPILED);
        return frame_out(0x38, 0x18, 6);
    default:
        return leave_it(pc);
    }
}

/* A voice's pitch bent (USA 800597D4): a0 the voice, a1 the player and track, a2 the bank, a3 the instrument, and on the
 * stack the bend (64 is none). Answers 0 when the voice is not of that player, bank and instrument. The note is moved by
 * the bend over 63 of the tone's range for up (byte at +0xD) or by 64 of the one for down (+0xC), the rest becoming
 * the fine value (twice the remainder, from 0 or from 127 for down); the tone's pitch table is asked (80058BB8) and
 * its answer kept in the shadow of the chip's registers at +4 with the flag bit 2 on. Answers 1. */
uint32_t voice_pitch_bent(uint32_t pc)
{
    uint32_t sp, off, bend, note, fine, tone, x, q, v;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        sp = R[SP];
        off = s16(R[A0]) * 54;
        bend = s16(r32(sp + 0x28) - 0x40);
        if (s16(h16(0x8006E090u + off)) != s16(R[A1]) || s16(h16(0x8006E098u + off)) != s16(R[A2]) ||
            s16(h16(0x8006E094u + off)) != s16(R[A3])) { R[V0] = 0; goto out; }
        note = h16(0x8006E08Eu + off);
        tone = r32(0x8006E870u) + (((h16(0x8006E096u + off) + (byte_at(0x8006E87Fu) << 4)) & 0xFFFF) << 5);
        if ((int32_t)bend > 0) {
            x = bend * byte_at(tone + 0xD);
            q = (uint32_t)((int32_t)x / 63);
            note += q;
            fine = (x - q * 63) * 2;
        } else if ((int32_t)bend < 0) {
            x = bend * byte_at(tone + 0xC);
            q = (uint32_t)((int32_t)x / 64);
            note = note + q - 1;
            fine = (x - (q << 6)) * 2 + 0x7F;
        } else fine = 0;
        R[S0] = s16(R[A0]);
        mem_w16(0x8006E892u, R[A0]);
        mem_w8(0x8006E884u, h16(0x8006E096u + R[S0] * 54));
        R[A0] = note & 0xFFFF;
        R[A1] = fine & 0xFFFF;
        DEAD(NO_V0);
        CALL(80058BB8, 2, 8005998C);
        mem_w16(0x8006E5B4u + R[S0] * 16, R[V0]);
        mem_w8(0x8006E590u + R[S0], byte_at(0x8006E590u + R[S0]) | 4);
        R[V0] = 1;
    out:
        v = 0; (void)v;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* A note whose instrument is not a recording but the chip's noise: voice a0 (low byte) set going with it (USA 80058CB4,
 * which falls into 80058CBC). How loud in each ear: the track's two volumes by the note's and by the instrument's, then moved to
 * one side three times: by the tone, by the instrument and by the note. In mono both are as the louder. No tune of the
 * game's was seen to use it. The words of bits at 0x8006E078 and 0x8006E778 are voices to start and to stop, a half for the
 * first sixteen and another for the rest; those at 0x8006E07C, which have the reverb. */
static void to_one_side(uint32_t *left, uint32_t *right, uint32_t pan) /* 0x3F or 0x40 is the middle */
{
    if (pan < 0x40) *right = *right * pan / 63;
    else *left = *left * (0x7F - pan) / 63;
}
static void bits_put(uint32_t at, uint32_t bits, int on) { mem_w16(at, on ? h16(at) | bits : h16(at) & ~bits); }
int chip_level_set(void);
uint32_t noise_note_started(uint32_t pc)
{
    uint32_t track, voice, left, right, low, high, i;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x18, 4);
        R[S3] = R[A0];
        track = h16(WORK + 0x16);
        track = r32(PLAYERS + (track & 0xFF) * 4) + (track >> 8) * 0xB0;
        left = h16(track + 0x58) * 129 * byte_at(WORK + 0xA) / 127 * byte_at(WORK + 0xD) / 127;
        right = h16(track + 0x5A) * 129 * byte_at(WORK + 0xA) / 127 * byte_at(WORK + 0xD) / 127;
        to_one_side(&left, &right, byte_at(WORK + 0xE));
        to_one_side(&left, &right, byte_at(WORK + 0xB));
        to_one_side(&left, &right, byte_at(WORK + 5));
        if (h16(0x8006E860u) == 1) left = right = left < right ? right : left;
        R[S1] = right; R[S2] = left;
        R[A0] = (byte_at(WORK + 2) - byte_at(WORK + 0x10)) & 0x3F;
        chip_level_set();
        voice = R[S0] = R[S3] & 0xFF;
        mem_w16(0x8006E5B2u + voice * 16, right);
        mem_w16(0x8006E5B0u + voice * 16, left);
        mem_w8(0x8006E590u + voice, byte_at(0x8006E590u + voice) | 3);
        low = voice < 16 ? 1u << voice : 0;
        high = voice < 16 ? 0 : 1u << ((voice - 16) & 31);
        mem_w16(VOICE_RECORD + 4 + voice * 54, 10);
        for (i = 0; i < byte_at(VOICE_COUNT); i++) mem_w8(VOICE_RECORD + 0x1D + i * 54, byte_at(VOICE_RECORD + 0x1D + i * 54) & 1);
        mem_w8(VOICE_RECORD + 0x1D + voice * 54, 2);
        bits_put(0x8006E078u, low, 1); bits_put(0x8006E07Au, high, 1);
        bits_put(0x8006E778u, h16(0x8006E078u), 0); bits_put(0x8006E77Au, h16(0x8006E07Au), 0);
        bits_put(0x8006E07Cu, low, byte_at(WORK + 0x14) & 4); bits_put(0x8006E07Eu, high, byte_at(WORK + 0x14) & 4);
        R[A0] = 1; R[A1] = (high & 0xFF) << 16 | s16(low);
        DEAD(NO_V0);
        CALL(80057AB0, 2, 80059170);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x30, 0x18, 4);
    default:
        return leave_it(pc);
    }
}
