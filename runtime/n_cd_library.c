/* The small calls of the disc library that are not about the drive's own registers (USA 800457E8, 80045838, 80045860,
 * 80045870, 80045890, 800458A0, 8004590C, 8004592C, 800459CC, 800459EC, 80045A04, 80045C80, 80045DE4, 80045E68,
 * 80045F6C): wrappers that ask the kernel or the next layer, the words where the library keeps its last status and
 * its callbacks, the retrying command call, and the two conversions between a count of frames and the minutes,
 * seconds and frames of a disc position (each a pair of decimal digits in a byte). Not here: what writes the drive's
 * registers or waits for it (80045FEC, 80046574, 800467F4, 80046AC0, 80046F64, 80047044 and the rest). Names and
 * meanings are guesses from what the functions touch. */
#include "parts.h"
#include "n_object.h"

enum {
    LAST_STATUS = 0x8005DE5C,  /* the drive's last status byte (a word) */
    LAST_MODE = 0x8005DE6C,    /* a byte of what was set last */
    SAVED_RESULT = 0x8005DE68, /* a word kept by the library: its address is handed out */
    READY_CALLBACK = 0x8005DE50, SYNC_CALLBACK = 0x8005DE4C, ERROR_CALLBACK = 0x8005DE58,
    NEEDS_ANSWER = 0x8005DDC4  /* a word for each command: whether it brings an answer */
};

/* The kernel's call at 80048BD8 with a0 0xF0000003 and the number of the event in a1 (0x20 and 0x40) (USA 800457E8,
 * 80045838). */
uint32_t event_20_asked(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = 0xF0000003u; R[A1] = 0x20;
        CALL(80048BD8, 2, 80045800);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
uint32_t event_40_asked(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = 0xF0000003u; R[A1] = 0x40;
        CALL(80048BD8, 2, 80045850);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Three words handed out as they are (USA 80045860, 80045870, 80045890). */
int cd_last_status(void) { R[V0] = mem_r8(LAST_STATUS); SPARE(COMPILED); return 1; }
int cd_last_mode(void) { R[V0] = mem_r8(LAST_MODE); SPARE(COMPILED); return 1; }
int cd_saved_result_at(void) { R[V0] = SAVED_RESULT; SPARE(COMPILED); return 1; }

/* The library's way in by mode (USA 800458A0): 2 starts it again and says yes; otherwise the library's sync call
 * must find nothing pending, and mode 1 asks as well that the next one (80047044) comes back with 0. Answers 1 or 0. */
uint32_t cd_mode_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        if (R[S0] == 2) {
            CALL(80047138, 0, 800458C0);
            R[V0] = 1;
            goto out;
        }
        CALL(80047188, 0, 800458D0);
        if (R[V0] != 0) { R[V0] = 0; goto out; }
        R[V0] = 1;
        if (R[S0] != 1) goto out;
        CALL(80047044, 0, 800458EC);
        R[V0] = R[V0] == 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Two that only ask the next function and answer what it does (USA 8004590C, 800459CC). */
uint32_t cd_reset_asked(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        CALL(80046F64, 0, 8004591C);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
uint32_t cd_ready_asked(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        CALL(800467F4, 2, 800459DC);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Three callbacks: each puts the address a0 in its word and answers what was there (USA 8004592C, 800459EC, 80045A04). */
static int callback_set(uint32_t at)
{
    R[V0] = r32(at);
    w32(at, R[A0]);
    SPARE(COMPILED);
    return 1;
}
int cd_error_callback_set(void) { return callback_set(ERROR_CALLBACK); }
int cd_sync_callback_set(void) { return callback_set(SYNC_CALLBACK); }
int cd_ready_callback_set(void) { return callback_set(READY_CALLBACK); }

/* A command a0 with its parameters at a1 (a2 a place for the answer): sent up to four times. Before it, a status that
 * says something is playing (bit 4) and a command other than 1 ask for a command 1 first; a command that brings an
 * answer asks for its parameters to be sent (command 2) first. When all that is accepted, its answer is waited for by
 * 80046574; answers 1 if that says 2, else 0 (USA 80045C80). The sync callback is off while this goes on. */
uint32_t cd_command_tried(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 7);
        R[S1] = R[A1]; R[S2] = R[A2]; R[S4] = R[A0]; R[S0] = 3; R[S3] = R[A0] & 0xFF;
        R[S5] = r32(SYNC_CALLBACK);
        R[S6] = NEEDS_ANSWER + R[S3] * 4;
        for (;;) {
            w32(SYNC_CALLBACK, 0);
            if (R[S3] != 1 && (mem_r8(LAST_STATUS) & 0x10)) {
                R[A0] = 1; R[A1] = 0; R[A2] = 0; R[A3] = 0;
                CALL(80046AC0, 4, 80045D0C);
            }
            if (R[S1] != 0 && r32(R[S6]) != 0) {
                R[A0] = 2; R[A1] = R[S1]; R[A2] = R[S2]; R[A3] = 0;
                CALL(80046AC0, 4, 80045D34);
                if (R[V0] != 0) goto failed;
            }
            w32(SYNC_CALLBACK, R[S5]);
            R[A0] = R[S4] & 0xFF; R[A1] = R[S1]; R[A2] = R[S2]; R[A3] = 0;
            CALL(80046AC0, 4, 80045D58);
            if (R[V0] == 0) break;
        failed:
            R[S0]--;
            R[V0] = 0xFFFFFFFFu;
            if (R[S0] == 0xFFFFFFFFu) { w32(SYNC_CALLBACK, R[S5]); break; }
        }
        if (R[V0] != 0) { R[V0] = 0; goto out; }
        R[A0] = 0; R[A1] = R[S2];
        CALL(80046574, 2, 80045D88);
        R[V0] = R[V0] == 2;
    out:
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 7);
    default:
        return leave_it(pc);
    }
}

/* Asks 800474E0 (a transfer of the drive's data) with the same two arguments; answers 1 when it answers 0 (USA 80045DE4). */
uint32_t cd_data_asked(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        CALL(800474E0, 2, 80045DF4);
        R[V0] = R[V0] == 0;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A position of a0 frames from the disc's start (150 frames of lead-in are added) as the three bytes at a1: minutes,
 * seconds and frames of 75 a second, each as two decimal digits one in each half of the byte. Answers a1 (USA 80045E68). */
int cd_position_made(void)
{
    int32_t n = (int32_t)R[A0] + 150, secs = n / 75, f = n - secs * 75, m = secs / 60, s = secs - m * 60;
    uint32_t at = R[A1];
    mem_w8(at + 2, (uint32_t)(f / 10 << 4) + (uint32_t)(f % 10));
    mem_w8(at + 1, (uint32_t)(s / 10 << 4) + (uint32_t)(s % 10));
    mem_w8(at, (uint32_t)(m / 10 << 4) + (uint32_t)(m % 10));
    R[V0] = at;
    SPARE(COMPILED);
    return 1;
}

/* The same the other way: the count of frames of the position whose three bytes are at a0, less the 150 (USA 80045F6C). */
int cd_position_read(void)
{
    uint32_t at = R[A0], m = mem_r8(at), s = mem_r8(at + 1), f = mem_r8(at + 2);
    m = (m >> 4) * 10 + (m & 15); s = (s >> 4) * 10 + (s & 15); f = (f >> 4) * 10 + (f & 15);
    R[V0] = (m * 60 + s) * 75 + f - 150;
    SPARE(COMPILED);
    return 1;
}

/* Two of the disc library's functions to call back changed for a0; each answers the one there was (USA 80048010, 80048028). */
static int word_swapped(uint32_t at) { R[V0] = r32(at); w32(at, R[A0]); SPARE(COMPILED); return 1; }
int ready_callback_set(void) { return word_swapped(0x8005E15Cu); }
int read_callback_set(void) { return word_swapped(0x8005E190u); }
