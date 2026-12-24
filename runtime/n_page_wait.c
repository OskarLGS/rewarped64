/* Waiting for the level's pages to arrive and a few calls into the disc and sound libraries around it (USA 80012EAC,
 * 80012F7C with 80012F80, 80013000, 80013158). They call the game's own code, so they are written in parts (parts.h).
 * Names are guesses from what the functions read and do. */
#include "parts.h"
#include "n_object.h"

enum { PAGE_MGR = 0x80061030u, DISC_BUSY = 0x80061A58u, MORE_TO_READ = 0x800691FCu };

/* Runs the game's loader until nothing is left to load: the loop asks the library to go on with what it has under way
 * when there is a load in flight (80035078, at +0x2E4 of the record that the word at 0x80065D5C points to), lets the
 * pager make room (80012CBC with -1), and, when the clock's mark at +0x1C differs from the one kept at 0x800608E8, runs
 * 80016634 with 1. It ends when neither the disc is busy nor more is waiting (USA 80012EAC). */
uint32_t wait_until_loaded(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        w32(PAGE_MGR + 0xA40u, 1);
        if (r32(PAGE_MGR + 0xA28u) == 0) goto last;
        for (;;) {
            v = r32(0x80065D5Cu);
            if (v && (int16_t)mem_r16(0x80060B1Cu) != -1) {
                R[A0] = r32(v + 0x10u) + 0x2E4u;
                DEAD(NO_V0);
                CALL(80035078, 1, 80012F00);
            }
            R[A0] = 0xFFFFFFFFu;
            DEAD(NO_V0);
            CALL(80012CBC, 1, 80012F08);
            if ((int32_t)r32(MORE_TO_READ) >= 0 && r32(0x800608E8u) != r32(r32(0x80061A7Cu) + 0x1Cu)) {
                R[A0] = 1;
                DEAD(NO_V0);
                CALL(80016634, 1, 80012F44);
            }
            if (r32(DISC_BUSY) != 0) continue;
        last:
            if ((int32_t)r32(MORE_TO_READ) < 0) break;
        }
        R[V0] = r32(MORE_TO_READ);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Asks the sound library for something about sound a0 when a flag of the game's (gp+0x2C, which arrives in v0: it is
 * the one instruction in front, 80012F7C) is set, nothing is under way (0x80061A5C) and the library says it is idle
 * (800459AC): its record (12 bytes each from 0x8006C4D8), masked to 23 bits, is turned into a message on the stack
 * (80045E68) and sent (80045B54 with 0x15) (USA 80012F80). */
uint32_t sound_message_send(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x18, 1);
        R[S0] = R[A0];
        if (R[V0] == 0 || r32(0x80061A5Cu) != 0) goto out;
        R[A0] = 1; R[A1] = 0;
        DEAD(NO_V0);
        CALL(800459AC, 2, 80012FB0);
        if (R[V0] != 0) goto out;
        R[A0] = r32(0x8006C4D8u + R[S0] * 12u) & 0x7FFFFFu;
        R[A1] = R[SP] + 0x10u;
        DEAD(NO_V0);
        CALL(80045E68, 2, 80012FE4);
        R[A0] = 0x15;
        R[A1] = R[SP] + 0x10u;
        DEAD(NO_V0);
        CALL(80045B54, 2, 80012FF0);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x18, 1);
    default:
        return leave_it(pc);
    }
}

/* A question to the disc library (80047F44 with a0 == 0 as 1, and 0 otherwise, and 0), then, when it answers 0, a second
 * (80045E48): -16 for an error from either, 0 when the first answers more than 0, otherwise 1 when the second answers 0
 * (USA 80013000). */
uint32_t disc_idle_question(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0] == 0;
        R[A0] = R[S0]; R[A1] = 0;
        DEAD(NO_V0);
        CALL(80047F44, 2, 8001301C);
        v = R[V0];
        if ((int32_t)v < 0) { R[V0] = 0xFFFFFFF0u; goto out; }
        if (v != 0) { R[V0] = 0; goto out; }
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(80045E48, 1, 80013034);
        v = R[V0];
        R[V0] = (int32_t)v >= 0 ? v == 0 : 0xFFFFFFF0u;
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Whether position a1 (a number kept doubled, -1 for "any") lies in the window of a record: ending at the word reached
 * through a0+0x24 and +0x14 (halved) and as long as the word at a0+0x1C (USA 80013158). */
int position_in_window(void)
{
    int32_t pos = (int32_t)R[A1] >> 1, end;
    uint32_t window;

    if ((int32_t)R[A1] == -1) {
        R[V0] = 1;
    } else {
        end = (int32_t)r32(r32(R[A0] + 0x24u) + 0x14u) >> 1;
        window = r32(R[A0] + 0x1Cu);
        R[V0] = end >= pos && (int32_t)((uint32_t)end - window) < pos;
    }
    SPARE(COMPILED);
    return 1;
}
