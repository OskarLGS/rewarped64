/* The music player's banks of instruments and its voices, as the sound library links them into the program (USA
 * 80057E20 to 8005B6F8): choosing an instrument of a bank, the tones of it that a note falls in, giving voices back,
 * and the small calls around the kernel. A bank is up to 16 (a byte of state at 0x8006E898 each: 1 loaded, 2 on hold),
 * its tables' addresses in three words each (0x8006E798, 0x8006E7D8, 0x8006E820), the instruments 16 bytes each from the
 * first. A voice is a record of 54 bytes from 0x8006E080. Names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"

enum {
    BANK_STATE = 0x8006E898, VOICE_COUNT = 0x8006E874, VOICE_LIST = 0x8006E090, /* a half each, 54 bytes apart */
    CHOSEN_BANK = 0x8006E879, CHOSEN_PROGRAM = 0x8006E87E, CHOSEN_TABLE = 0x8006E864, CHOSEN_TONES = 0x8006E870,
    LIST_LEFT = 0x8005FF1C, LIST = 0x8005FF24
};

static uint32_t h16(uint32_t a) { return mem_r16(a); }
static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }
static uint32_t byte_at(uint32_t a) { return mem_r8(a); }

/* Picks instrument a1 of bank a0 as the one the next calls work on: the bank must be loaded (state 1) and the instrument
 * under the number the bank has (the half at 0x8006E862). What is kept: the bank and instrument numbers (bytes), the
 * bank's three tables and the instrument's byte at +8. Answers 0, or -1 when it could not (USA 8005A950). */
static uint32_t instrument_choose(uint32_t a0, uint32_t a1)
{
    uint32_t bank = s16(a0), prog = s16(a1), table, tones, other, v;
    if ((a0 & 0xFFFF) >= 0x10 || byte_at(BANK_STATE + bank) != 1 || !((int32_t)prog < (int32_t)s16(h16(0x8006E862u)))) return 0xFFFFFFFFu;
    other = r32(0x8006E7D8u + bank * 4);
    table = r32(0x8006E798u + bank * 4);
    tones = r32(0x8006E820u + bank * 4);
    mem_w8(CHOSEN_BANK, a0);
    mem_w8(CHOSEN_PROGRAM, a1);
    v = r32(table + (prog << 4) + 8);
    w32(0x8006E86Cu, other);
    w32(CHOSEN_TABLE, table);
    w32(CHOSEN_TONES, tones);
    mem_w8(0x8006E87Fu, v);
    return 0;
}
int instrument_chosen(void) { R[V0] = instrument_choose(R[A0], R[A1]); SPARE(COMPILED); return 1; }

/* Instrument a1 of bank a0 chosen, and its first five bytes and the half at +6 copied to the record at a2
 * (USA 8005708C). Answers 0, or -1 when the bank is not loaded. */
int instrument_copied(void)
{
    uint32_t bank = s16(R[A0]), prog = s16(R[A1]), at, to = R[A2];
    if (byte_at(BANK_STATE + bank) != 1) { R[V0] = 0xFFFFFFFFu; SPARE(COMPILED); return 1; }
    instrument_choose(R[A0], R[A1]);
    at = (prog << 4) + r32(CHOSEN_TABLE);
    mem_w8(to, byte_at(at));
    mem_w8(to + 1, byte_at(at + 1));
    mem_w8(to + 2, byte_at(at + 2));
    mem_w8(to + 3, byte_at(at + 3));
    mem_w8(to + 4, byte_at(at + 4));
    mem_w16(to + 6, h16(r32(CHOSEN_TABLE) + (prog << 4) + 6));
    R[V0] = 0;
    SPARE(COMPILED);
    return 1;
}

/* How many tones a bank had: the half at 0x8006E860 cleared (USA 8005AA28). */
int tone_count_cleared(void) { mem_w16(0x8006E860u, 0); SPARE(COMPILED); return 1; }

/* How many voices the player may use, from 1 to 24 (USA 8005AA38). Answers the number, or 0xFF when it is not one. */
int voice_count_set(void)
{
    uint32_t n = R[A0] & 0xFF;
    if (n < 0x19 && n != 0) { mem_w8(VOICE_COUNT, R[A0]); R[V0] = n; }
    else R[V0] = 0xFF;
    SPARE(COMPILED);
    return 1;
}

/* A voice given back: the record's byte at +0x1D and halves at +4, 0 cleared, and its bit (of the 32, in two halves at
 * 0x8006E778 and 0x8006E77A) put in the list of the free and taken out of the one of those in use (0x8006E078 and
 * 0x8006E07A) (USA 80059238, for the voice the half at 0x8006E892 names). */
static uint32_t voice_released_at(void)
{
    uint32_t v = h16(0x8006E892u), lo = 0, hi = 0, at, a, b;
    if (v < 16) lo = 1u << (v & 31); else hi = 1u << ((v - 16) & 31);
    at = v * 54;
    mem_w8(0x8006E09Du + at, 0);
    a = h16(0x8006E778u); b = h16(0x8006E77Au);
    mem_w16(0x8006E084u + at, 0);
    mem_w16(0x8006E080u + at, 0);
    a |= lo;
    mem_w16(0x8006E778u, a);
    mem_w16(0x8006E078u, h16(0x8006E078u) & ~a);
    b |= hi;
    mem_w16(0x8006E77Au, b);
    b = h16(0x8006E07Au) & ~b;
    mem_w16(0x8006E07Au, b);
    return b;
}
int voice_released(void)
{
    R[V0] = voice_released_at();
    SPARE(COMPILED);
    return 1;
}

/* Every voice whose half (the first of its record) is a0 given back (USA 8005A284). Answers how many voices there are. */
int voices_of_player_released(void)
{
    uint32_t n = byte_at(VOICE_COUNT), i;
    for (i = 0; i < n; i++)
        if (s16(h16(VOICE_LIST + i * 54)) == s16(R[A0])) {
            mem_w16(0x8006E892u, i);
            voice_released_at();
        }
    R[V0] = n;
    SPARE(COMPILED);
    return 1;
}

/* The tones of the chosen instrument that note a... byte 0x8006E87A falls in (between the tone's bytes +6 and +7): the
 * number of each is written to the bytes at a0, and the low byte of its half at +0x16 to those at a1. Answers how many
 * (USA 8005A320). */
int tones_matching_note(void)
{
    uint32_t n = byte_at(0x8006E878u), i, k = 0, at, note = byte_at(0x8006E87Au);
    for (i = 0; (i & 0xFF) < n; i++) {
        at = ((byte_at(0x8006E87Fu) << 4) + (i & 0xFF)) * 32 + r32(CHOSEN_TONES);
        if (note < byte_at(at + 6) || byte_at(at + 7) < note) continue;
        mem_w8(R[A1] + (k & 0xFF), h16(at + 0x16));
        mem_w8(R[A0] + (k & 0xFF), i);
        k++;
    }
    R[V0] = k & 0xFF;
    SPARE(COMPILED);
    return 1;
}

/* A bank made ready again: when it is on hold (state 2) the library's flag is cleared (80057E20 with 0) and the state
 * is 1. Answers the bank's number, or -1 (USA 8005AE6C). */
int bank_activated(void)
{
    uint32_t bank = s16(R[A0]);
    if ((R[A0] & 0xFFFF) >= 0x11 || byte_at(BANK_STATE + bank) != 2) { R[V0] = 0xFFFFFFFFu; SPARE(COMPILED); return 1; }
    w32(0x8005FEF0u, 1);
    mem_w8(BANK_STATE + bank, 1);
    R[V0] = bank;
    SPARE(COMPILED);
    return 1;
}

/* What 80060868 holds (USA 8005B764). */
int kernel_word_read(void) { R[V0] = r32(0x80060868u); SPARE(COMPILED); return 1; }

/* A note started on every voice: instrument a2 of bank a1 chosen, then, for each of the voices, the library's start of a
 * note (800597D4, with the voice, a0, the bank, the instrument, and on the stack a3 as a half); what each answers
 * (a half) is added up and answered (USA 800599D4). */
uint32_t notes_started(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x40, 0x20, 6);
        R[S2] = R[A0]; R[S5] = R[A1]; R[S4] = R[A2]; R[S3] = R[A3];
        instrument_choose(R[A1], R[A2]);
        R[S0] = 0;
        mem_w16(0x8006E88Eu, R[S2]);
        R[S1] = 0;
        if (byte_at(VOICE_COUNT) != 0) {
            R[S2] <<= 16;
            for (;;) {
                R[A0] = s16(R[S0]); R[A1] = (uint32_t)((int32_t)R[S2] >> 16);
                R[A2] = s16(R[S5]); R[A3] = s16(R[S4]);
                w32(R[SP] + 0x10, R[S3] & 0xFFFF);
                DEAD(NO_V0);
                CALL(800597D4, 4, 80059A68);
                R[S1] += s16(R[V0]);
                R[S0] = R[S0] + 1;
                if (!((int32_t)s16(R[S0]) < (int32_t)byte_at(VOICE_COUNT))) break;
            }
        }
        R[V0] = R[S1];
        SPARE(COMPILED);
        return frame_out(0x40, 0x20, 6);
    default:
        return leave_it(pc);
    }
}

/* A bank of instruments let go: a0 (under 16) a loaded bank: the entry of the sound memory's list it took (kept at
 * 0x8006E8F8 + 4 * bank) is freed, the bank's state cleared and the number of banks lowered. Answers 0 for no such
 * bank, 1 for one not loaded, else the new number (USA 8005AA68). */
uint32_t bank_released(uint32_t pc)
{
    uint32_t bank;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[V0] = 0;
        if ((R[A0] & 0xFFFF) >= 0x10) goto out;
        R[S0] = bank = s16(R[A0]);
        R[V0] = 1;
        if (byte_at(BANK_STATE + bank) != 1) goto out;
        R[A0] = r32(0x8006E8F8u + bank * 4);
        DEAD(NO_V0);
        CALL(8005AAEC, 1, 8005AAB4);
        mem_w8(BANK_STATE + R[S0], 0);
        R[V0] = h16(0x8006E8F0u) - 1;
        mem_w16(0x8006E8F0u, R[V0]);
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* An entry of the sound memory's list (n_spu_library.c) looked for by its start word a0, and marked as free (the top
 * bit), then the list tidied (8005AB6C) (USA 8005AAEC). */
uint32_t memory_entry_freed(uint32_t pc)
{
    uint32_t count, p, k, v, key;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        key = R[A0];
        count = r32(LIST_LEFT);
        if ((int32_t)count > 0) {
            p = r32(LIST);
            for (k = 0;;) {
                v = r32(p);
                if (v & 0x40000000u) break;
                k++;
                if (v == key) { w32(p, key | 0x80000000u); break; }
                if (!((int32_t)k < (int32_t)count)) break;
                p += 8;
            }
        }
        DEAD(NO_V0);
        CALL(8005AB6C, 0, 8005AB58);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* 8005AF6C asked with a2 = 1 and a1 as a half, its answer made a half (USA 8005AF3C). */
uint32_t bank_loaded_wrapper(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A3] = R[A2]; R[A1] = s16(R[A1]); R[A2] = 1;
        DEAD(NO_V0);
        CALL(8005AF6C, 4, 8005AF58);
        R[V0] = s16(R[V0]);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Two calls through the kernel's stubs: one with a0 as it is (8005B658), then 8005B638 with a0, 0x3F and 0
 * (USA 8005B668). */
uint32_t kernel_pair_called(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        DEAD(NO_V0);
        CALL(8005B658, 1, 8005B67C);
        R[A0] = R[S0]; R[A1] = 0x3F; R[A2] = 0;
        DEAD(NO_V0);
        CALL(8005B638, 3, 8005B68C);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Inside the library's critical section (80048C38 to 80048C48): 8004B48C asked with 0 first, and a0 passed to the
 * kernel stub 8005BBA8, or 0 when 80060868 is 0 (USA 8005B6A0). */
uint32_t kernel_value_passed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(8004B48C, 1, 8005B6B8);
        DEAD(NO_V0);
        CALL(80048C38, 0, 8005B6C0);
        R[V0] = r32(0x80060868u);
        if (R[V0] == 0) R[S0] = 0;
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(8005BBA8, 1, 8005B6DC);
        DEAD(NO_V0);
        CALL(80048C48, 0, 8005B6E4);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* The same critical section around the kernel stub 8005BBB8, then 8004B48C asked with 0 (USA 8005B6F8). */
uint32_t kernel_pair_ended(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        DEAD(NO_V0);
        CALL(80048C38, 0, 8005B708);
        DEAD(NO_V0);
        CALL(8005BBB8, 0, 8005B710);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(8004B48C, 1, 8005B718);
        DEAD(NO_V0);
        CALL(80048C48, 0, 8005B720);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
