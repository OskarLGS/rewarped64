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

/* A bank of instruments taken in from its data (USA 8005AF6C): a0 the data, a1 the bank's number (or -1 for the first
 * free), a2 and a3 (when a2 is not 0, a3 is the bank's size; with 0 the size is asked of 8005B348 from the sum of
 * the sample lengths). The library's transfer flag is asked (80057E48: 1 answers -1) and set (80057E20 with 1); the
 * state byte of the bank (0x8006E898, 1 taken, 2 loaded) and the count at 0x8006E8F0 are given its slot. The data must
 * begin with a three-byte mark and a byte, 'p' with a version of 5 or more (the instruments' table then has 0x80 entries
 * of 16 bytes, else 0x40; half at 0x8006E862). The tables (instruments, their tones, 32 bytes each, 16 to an instrument, and the list
 * of lengths, a half for each sample) are noted in the bank's three words at 0x8006E798, 0x8006E820 and 0x8006E7D8 (the
 * data itself); each instrument is given the number of the ones before it with tones (word at +8), the
 * lengths are added up on the stack, and at +0xC / +0xE of the instrument the address (eighths) where each sample goes in
 * the sound memory. A bank too big (0x80000) or with no free slot gives the slot back and answers -1. Answers the bank. */
uint32_t bank_loaded(uint32_t pc)
{
    uint32_t sp, bank, ptr, a1, a2, a3, v, v1, p, k, version;
    switch (pc) {
    case 0:
        frame_in(0x438, 0x418, 6);
        R[S3] = R[A0]; R[S0] = R[A1]; R[S1] = 0x10; R[S5] = R[A3]; R[S4] = R[A2];
        DEAD(NO_V0);
        CALL(80057E48, 0, 8005AFA4);
        R[S2] = R[S0];
        if (R[V0] == 1) { R[V0] = 0xFFFFFFFFu; goto out; }
        R[A0] = 1;
        DEAD(NO_V0);
        CALL(80057E20, 1, 8005AFC0);
        v1 = s16(R[S0]);
        if (!((int32_t)v1 < 0x10)) goto flag_off_early;
        if (v1 == 0xFFFFFFFFu) {
            for (a1 = 0; a1 < 16; a1++)
                if (byte_at(BANK_STATE + a1) == 0) {
                    mem_w8(BANK_STATE + a1, 1);
                    mem_w16(0x8006E8F0u, h16(0x8006E8F0u) + 1);
                    R[S1] = a1;
                    break;
                }
        } else if (byte_at(BANK_STATE + v1) == 0) {
            mem_w8(BANK_STATE + v1, 1);
            mem_w16(0x8006E8F0u, h16(0x8006E8F0u) + 1);
            R[S1] = R[S2];
        }
        a3 = s16(R[S1]);
        if (!((int32_t)a3 < 0x10)) {
        flag_off_early:
            R[A0] = 0;
            DEAD(NO_V0);
            CALL(80057E20, 1, 8005B084);
            R[V0] = 0xFFFFFFFFu;
            goto out;
        }
        ptr = R[S3];
        w32(0x8006E7D8u + a3 * 4, ptr);
        a1 = r32(ptr);
        a2 = ptr + 0x20;
        if ((a1 >> 8) != 0x564142) { mem_w8(BANK_STATE + a3, 0); goto failed; }
        version = r32(ptr + 4);
        v = ((a1 & 0xFF) == 0x70 && !((int32_t)version < 5)) ? 0x80 : 0x40;
        mem_w16(0x8006E862u, v);
        v1 = s16(h16(0x8006E862u));
        R[S2] = a2;
        if ((int32_t)v1 < (int32_t)h16(ptr + 0x12)) goto failed_with_slot;
        w32(0x8006E798u + s16(R[S1]) * 4, a2);
        a2 = R[S2] + (v1 << 4);
        R[S0] = 0;
        if ((int32_t)v1 > 0)
            for (a1 = 0, p = R[S2]; (int32_t)a1 < (int32_t)v1; a1++, p += 16) {
                v = byte_at(p);
                w32(p + 8, R[S0]);
                if (v) R[S0] += 1;
            }
        R[S0] = 0;
        w32(0x8006E820u + s16(R[S1]) * 4, a2);
        R[S3] = byte_at(ptr + 0x16);
        a2 += h16(ptr + 0x12) << 9;
        sp = R[SP];
        for (k = 0; k < 256; k++, a2 += 2)
            if (R[S3] * 4 + sp + 0x10 >= sp + 0x10 + k * 4) {
                v = ((int32_t)r32(ptr + 4) < 5) ? h16(a2) << 2 : h16(a2) << 3;
                w32(sp + 0x10 + k * 4, v);
                R[S0] += r32(sp + 0x10 + k * 4);
            }
        if ((R[S4] << 16) == 0) {
            R[A0] = R[S0];
            DEAD(NO_V0);
            CALL(8005B348, 1, 8005B1FC);
            a3 = R[V0];
            if (a3 == 0xFFFFFFFFu) goto failed_with_slot;
            v1 = a3 + R[S0];
        } else {
            a3 = R[S5];
            v1 = a3 + R[S0];
        }
        R[S0] = 0;
        if (!(0x80000 < v1)) {
            sp = R[SP];
            w32(0x8006E8F8u + s16(R[S1]) * 4, a3);
            v = R[S3] & 0xFF;
            for (a1 = 0; a1 <= v; a1++) {
                R[S0] += r32(sp + 0x10 + a1 * 4);
                p = ((a1 >> 1) << 4) + R[S2];
                mem_w16(p + ((a1 & 1) ? 0xE : 0xC), (a3 + R[S0]) >> 3);
            }
            bank = s16(R[S1]);
            w32(0x8006E8B0u + bank * 4, R[S0]);
            mem_w8(BANK_STATE + bank, 2);
            R[V0] = bank;
            goto out;
        }
    failed_with_slot:
        mem_w8(BANK_STATE + s16(R[S1]), 0);
    failed:
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(80057E20, 1, 8005B248);
        mem_w16(0x8006E8F0u, h16(0x8006E8F0u) - 1);
        R[V0] = 0xFFFFFFFFu;
    out:
        SPARE(COMPILED);
        return frame_out(0x438, 0x418, 6);
    default:
        return leave_it(pc);
    }
}

/* The sound memory's list of areas tidied (USA 8005AB6C; the word at 0x8005FF20 is the number of the last entry, the one at
 * 0x8005FF24 where the entries are, 8 bytes each: a word with bit 31 for taken, bit 30 for fixed and 28 bits for where it
 * starts, then its size). (1) A taken entry takes in the taken ones that follow it and begin where it ends (skipping the dead ones, word
 * 0x2FFFFFFF); (2) entries of size 0 die; (3) the entries are sorted by where they start, up to the first fixed one;
 * (4) the first dead entry is replaced by the last and the count is that entry's number; (5) going back from the end,
 * the taken ones are made fixed and each takes in the size of the last entry. Answers nothing. */
int memory_list_tidied(void)
{
    uint32_t list = r32(0x8005FF24u), a, b, t1, t, v, last, swap;
    int32_t n = (int32_t)r32(0x8005FF20u), i;
    if (n >= 0) {
        a = list; t1 = 0;
        for (;;) {
            if (r32(a) & 0x80000000u) {
                uint32_t k = t1 + 1;
                while (r32(list + k * 8) == 0x2FFFFFFFu) k++;
                b = list + k * 8;
                v = r32(b);
                if ((v & 0x80000000u) && (v & 0x0FFFFFFFu) == (r32(a) & 0x0FFFFFFFu) + r32(a + 4)) {
                    w32(b, 0x2FFFFFFFu);
                    w32(a + 4, r32(a + 4) + r32(b + 4));
                    goto checked;
                }
            }
            a += 8; t1++;
        checked:
            if (n < (int32_t)t1) break;
        }
    }
    n = (int32_t)r32(0x8005FF20u);
    if (n >= 0) {
        t = list;
        i = 0;
        do {
            if (r32(t + 4) == 0) w32(t, 0x2FFFFFFFu);
            i++; t += 8;
        } while (!(n < i));
    }
    n = (int32_t)r32(0x8005FF20u);
    if (n >= 0) {
        uint32_t outer = list;
        for (t1 = 0;;) {
            uint32_t k;
            if (r32(outer) & 0x40000000u) goto sorted;
            k = t1 + 1;
            if (!(n < (int32_t)k)) {
                int32_t last_i = (int32_t)r32(0x8005FF20u);
                b = list + k * 8;
                do {
                    v = r32(b);
                    if (v & 0x40000000u) break;
                    swap = r32(outer);
                    if ((v & 0x0FFFFFFFu) < (swap & 0x0FFFFFFFu)) {
                        uint32_t sz = r32(b + 4), osz = r32(outer + 4);
                        w32(outer, v);
                        w32(outer + 4, sz);
                        w32(b, swap);
                        w32(b + 4, osz);
                    }
                    k++; b += 8;
                } while (!(last_i < (int32_t)k));
            }
            n = (int32_t)r32(0x8005FF20u);
            t1++;
            if (n < (int32_t)t1) break;
            outer += 8;
        }
    }
sorted:
    n = (int32_t)r32(0x8005FF20u);
    if (n >= 0) {
        a = list; t1 = 0;
        for (;;) {
            v = r32(a);
            if (v & 0x40000000u) break;
            if (v == 0x2FFFFFFFu) {
                last = list + (uint32_t)n * 8;
                w32(a, r32(last));
                w32(a + 4, r32(last + 4));
                w32(0x8005FF20u, t1);
                break;
            }
            n = (int32_t)r32(0x8005FF20u);
            t1++;
            if (n < (int32_t)t1) break;
            a += 8;
        }
    }
    {
        int32_t k = (int32_t)r32(0x8005FF20u) - 1;
        if (k >= 0) {
            a = list + (uint32_t)k * 8;
            for (;;) {
                uint32_t old_n;
                v = r32(a);
                if (!(v & 0x80000000u)) break;
                old_n = r32(0x8005FF20u);
                w32(a, (v & 0x0FFFFFFFu) | 0x40000000u);
                t = r32(a + 4);
                w32(0x8005FF20u, (uint32_t)k);
                w32(a + 4, t + r32(list + old_n * 8 + 4));
                k--;
                if (k < 0) break;
                a -= 8;
            }
        }
    }
    SPARE(COMPILED | NO_V0);
    return 1;
}
