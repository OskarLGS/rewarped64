/* The controller library's records, one for each of the two ports (0x8006D270, 0xF0 bytes each), and the small pieces
 * that work on one: how a frame of its answer is read, which of the six button bytes are wanted, and what is done when
 * the answer ends or is lost (USA 8004A500, 8004A898, 8004A9D8, 8004AA94, 8004AD48, 8004AD68, 8004AD8C, 8004AE54,
 * 8004B0B8, 8004B190). Names and meanings are guesses from what the functions touch. Fields (bytes unless said):
 * +14 and +18 two callbacks, +24 a six-byte buffer, +28 and +2C pointers to answers, +30 and +3C where the bytes go and
 * come from, +34 and +35 how many, +36 the command, +44/+45 how far a frame is, +46 the state of the exchange, +49
 * a restart flag, +4A a count of tries, +4C a word counting passes, +50, +57..5C wanted-byte flags, +5D..62 their numbers,
 * +E3.., +E6 (a half) the mode asked for, +E8 the kind of pad answering, +E9 how many buttons are asked. */
#include "parts.h"
#include "n_object.h"

enum { RECORDS = 0x8006D270, CALL_HOOK = 0x8006D1C8, TRIES = 0x8005E204, STATE_HOOK = 0x8006D1A4, BLOCK_HOOK = 0x8006D1BC };

static uint32_t b8(uint32_t a) { return mem_r8(a); }

/* Sets up for sending command a1 as the only byte: the command becomes 0x43 and the buffer at +24 holds a1 (USA 8004A500). */
static void command_set(uint32_t p, uint32_t byte)
{
    mem_w8(p + 0x36, 0x43);
    w32(p + 0x2C, p + 0x24);
    mem_w8(p + 0x24, byte);
    mem_w8(p + 0x35, 1);
}
int pad_command_set(void)
{
    command_set(R[A0], R[A1]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Starts the record over, if it was in the middle of something: both callbacks off, counts and flags zero, the six
 * wanted numbers 0xFF (USA 8004A898). */
int pad_record_cleared(void)
{
    uint32_t p = R[A0], i;
    if (b8(p + 0x49)) {
        mem_w8(p + 0x49, 0); mem_w8(p + 0x46, 0); mem_w16(p + 0xE6, 0);
        w32(p + 0x14, 0); w32(p + 0x18, 0);
        mem_w8(p + 0xE3, 0); mem_w8(p + 0xE4, 0); mem_w16(p + 0xE6, 0); mem_w8(p + 0xE9, 0); mem_w8(p + 0xEA, 0);
        w32(p, 0); w32(p + 4, 0); w32(p + 8, 0);
        for (i = 0; i < 6; i++) mem_w8(p + 0x5D + i, 0xFF);
    }
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* The byte number a0 - 3 of the answer in the record, by what the command says: for 0 the bytes of +28 (up to +34 of them, and
 * only where the flag in +57.. says so); for 0x4D those of +2C (0xFF past +35); for the rest those of +2C too (USA 8004A9D8). */
int pad_answer_byte(void)
{
    uint32_t p = R[A0], cmd = b8(p + 0x36);
    int32_t k = (int32_t)b8(p + 0x45) - 3;
    if (cmd == 0) {
        if (k < 6 && !b8(p + 0x57 + (uint32_t)k)) R[V0] = 0;
        else if (k < (int32_t)b8(p + 0x34)) R[V0] = b8(r32(p + 0x28) + (uint32_t)k);
        else R[V0] = 0;
    } else if (cmd == 0x4D) {
        R[V0] = k < (int32_t)b8(p + 0x35) ? b8(r32(p + 0x2C) + (uint32_t)k) : 0xFF;
    } else {
        R[V0] = k < (int32_t)b8(p + 0x35) ? b8(r32(p + 0x2C) + (uint32_t)k) : 0;
    }
    SPARE(COMPILED);
    return 1;
}

/* The six wanted-byte flags (+57) cleared, and then set again for the bytes the answer has to bring: from the list of
 * buttons asked for (+E9 entries of five bytes at the word +4), the ones that have something in the answer; or, when
 * nothing is asked and the pad is of the kind 4, 5 or 7, a small test of the answer for a motor byte (USA 8004AA94). */
uint32_t pad_bytes_wanted(uint32_t pc)
{
    uint32_t p, t0, t1, t2, v, a, b, i, found, a3;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        R[A0] = R[S0] + 0x57; R[A1] = 6;
        CALL(800480E0, 2, 8004AAB0);
        p = R[S0];
        if (mem_r16(p + 0xE6) != 0 && r32(p + 0x28) != 0) {
            t1 = b8(p + 0x34) < 7 ? b8(p + 0x34) : 6;
            if (b8(p + 0xE9) == 0) goto out;
            t2 = 0;
            for (t0 = 0; t0 < b8(p + 0xE9); t0++, t2 += 5) {
                a3 = b8(r32(p + 4) + t2 + 2) == 0 ? 1 : 0xFFFFFFFFu;
                found = 0;
                for (i = 0; i < t1; i++)
                    if (b8(p + 0x5D + i) == t0 && (b8(r32(p + 0x28) + i) & a3)) { found = 1; break; }
                if (found) {
                    v = b8(r32(p + 4) + t2 + 3) + r32(TRIES);
                    if ((int32_t)v < 0x3D) w32(TRIES, v); else found = 0;
                    if (found)
                        for (i = 0; i < t1; i++) if (b8(p + 0x5D + i) == t0) mem_w8(p + 0x57 + i, 1);
                }
            }
            goto out;
        }
        v = b8(p + 0xE8);
        if (v == 4 || v == 5 || v == 7) {
            if (mem_r16(p + 0xE6) == 0 && b8(p + 0x34) >= 2) {
                a = r32(p + 0x28);
                if ((b8(a) & 0xC0) != 0x40 || !(b8(a + 1) & 1)) goto out;
                if ((int32_t)(r32(TRIES) + 10) < 0x3D) {
                    mem_w8(p + 0x58, 1); mem_w8(p + 0x57, 1);
                    w32(TRIES, r32(TRIES) + 10);
                }
                goto out;
            }
        }
        b = b8(p + 0xE8);
        if (b == 3) { mem_w8(p + 0x57, 1); goto out; }
        if (mem_r16(p + 0xE6) != 0) goto out;
        for (i = 0; i < 6; i++) mem_w8(p + 0x57 + i, 1);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* The record of port a0: the second when any of the top four bits is set (USA 8004AD48). */
int pad_record_of(void)
{
    R[V0] = RECORDS + ((R[A0] & 0xF0) ? 0xF0 : 0);
    SPARE(COMPILED);
    return 1;
}

/* Puts the library's two hooks in the words the handler looks them up in (USA 8004AD68). */
int pad_hooks_set(void)
{
    w32(STATE_HOOK, 0x8004AD8C);
    w32(BLOCK_HOOK, 0x8004B190);
    R[V0] = 0x8004B190;
    SPARE(COMPILED);
    return 1;
}

/* 1 unless the mode is set and the exchange has been lost (USA 8004B190). */
int pad_exchange_alive(void)
{
    uint32_t p = R[A0];
    R[V0] = !(mem_r16(p + 0xE6) != 0 && b8(p + 0x46) == 0xFF);
    SPARE(COMPILED);
    return 1;
}

/* The answer to a byte that was meant for the command 0xF3 or for the state 0 or 0xFE: what to send next, by the exchange's
 * state (+46): 1 sends 1, 0 and 0xFE send 0 (the command byte of 8004A500), 0xFF nothing; anything else asks the hook at
 * +14, or when it is not set the library's own 80049C64 (USA 8004AD8C). */
uint32_t pad_next_asked(uint32_t pc)
{
    uint32_t p, v, s, h;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        p = R[A0];
        v = b8(r32(p + 0x3C));
        s = b8(p + 0x46);
        if (v == 0xF3 && b8(p + 0xE8) == 0) goto zero;
        if (s == 1) { R[A1] = 1; CALL(8004A500, 2, 8004AE04); goto out; }
        if (s == 0 || s == 0xFF) goto out;
        if (s == 0xFE) goto zero;
        h = r32(p + 0x14);
        if (h) { CALL_AT(h, 1, 8004AE34); }
        else { CALL(80049C64, 1, 8004AE44); }
        goto out;
    zero:
        R[A1] = 0; CALL(8004A500, 2, 8004AE14);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* An answer's first byte taken in: its high half the kind of pad that answered (+E8, kept as it was when it says 15), and the
 * answer's bytes copied to where they are kept (+30). Then, unless there is nothing to ask for, the library's hook is
 * asked (the word at 0x8006D1C8) and the state of the exchange (+46) moves on by what the state asks for (USA 8004AE54). */
uint32_t pad_answer_taken(uint32_t pc)
{
    uint32_t p, hook, q, i, v;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0];
        p = R[S0];
        R[S1] = b8(p + 0xE8);
        v = b8(r32(p + 0x3C)) >> 4;
        mem_w8(p + 0xE8, v);
        if (v == 0xF) mem_w8(p + 0xE8, R[S1]);
        else {
            q = r32(p + 0x30);
            mem_w8(q, 0);
            mem_w8(q + 1, b8(r32(p + 0x3C)));
            for (i = 2; (int32_t)i < (int32_t)b8(p + 0x44); i++) mem_w8(r32(p + 0x30) + i, b8(r32(p + 0x3C) + i));
        }
        if (b8(r32(p + 0x3C) + 1) == 0) {
            if (b8(p + 0x46) == 1 && r32(p + 0x14) == 0) goto asked;
            if (b8(p + 0x50) == 0) goto hook_called;
        }
    asked:
        R[A0] = R[S0];
        CALL(8004B190, 1, 8004AF3C);
        if (R[V0] != 0) goto settled;
        p = R[S0];
        if (b8(p + 0x37) || b8(p + 0x4A) || b8(p + 0xE8) == R[S1]) goto settled;
    hook_called:
        R[A0] = R[S0];
        hook = r32(CALL_HOOK);
        R[V0] = hook;
        CALL_AT(hook, 1, 8004AF88);
    settled:
        p = R[S0];
        v = b8(p + 0x46);
        mem_w8(p + 0x4A, 0);
        if ((uint8_t)(v - 2) < 0xFC && b8(r32(p + 0x3C)) != 0xF3) {
            R[A0] = R[S0];
            hook = r32(CALL_HOOK);
            R[V0] = hook;
            CALL_AT(hook, 1, 8004AFD0);
        }
        p = R[S0];
        v = b8(p + 0x46);
        if (!(v == 0 || v == 0xFF) && b8(p + 0x36) == 0) goto out;
        R[A0] = 1;
        if (v == 1) { mem_w8(p + 0x47, 0); mem_w8(p + 0x46, b8(p + 0x46) + 1); goto out; }
        if (v == 0) {
            if (b8(p + 0xE8) == 0) goto out;
            mem_w8(p + 0x49, 1);
            mem_w8(p + 0x46, b8(p + 0x46) + 1);
            goto out;
        }
        if (v == 0xFE) { mem_w8(p + 0x46, 0xFF); goto out; }
        if (v == 0xFF) goto out;
        R[A0] = R[S0];
        if (r32(p + 0x18)) { R[V0] = r32(p + 0x18); CALL_AT(r32(R[S0] + 0x18), 1, 8004B084); }
        else { CALL(80049CE8, 1, 8004B094); }
        p = R[S0];
        mem_w8(p + 0x46, b8(p + 0x46) + R[V0]);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* One more pass of the exchange waiting (a word counts them at +4C): in the first state a byte of the answer may still come
 * for a time (+4A counts it, up to 2 tries or, in the other states, 4), after which the exchange is lost (the state 0xFF,
 * the restart flag +49 at 2) or the hook is asked; in state 0 the answer's first byte, if it is not 0xF3, is set to the
 * byte a1 and the kind of pad forgotten (USA 8004B0B8). */
uint32_t pad_waited_for(uint32_t pc)
{
    uint32_t p, v, q;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0]; R[S1] = R[A1];
        p = R[S0];
        w32(p + 0x4C, r32(p + 0x4C) + 1);
        v = b8(p + 0x46);
        if (v != 0) {
            uint32_t tries = b8(p + 0x4A);
            if (v == 1 ? tries < 2 : tries < 4) { mem_w8(p + 0x4A, tries + 1); goto out; }
            if (v == 1) { mem_w8(p + 0x49, 2); mem_w8(p + 0x46, 0xFF); goto out; }
            R[A0] = R[S0];
            R[V0] = r32(CALL_HOOK);
            CALL_AT(r32(CALL_HOOK), 1, 8004B148);
        }
        p = R[S0];
        if (b8(r32(p + 0x3C)) != 0xF3) {
            q = r32(p + 0x30);
            mem_w8(q, R[S1]);
            mem_w8(q + 1, 0);
            mem_w8(p + 0xE8, 0);
        }
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}
