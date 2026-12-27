/* Starting values of the game's own variables, the buffers of a module, and a read from the disc (USA 8002FBD0,
 * 8002FC50, 80030780, 80030794, 80032144, 8002A97C, 80032268). Names are guesses from what the
 * functions do; the three small ones that are tied to a module (80030780, 80030794 and the buffers) are the entries
 * the game keeps in its table of module kinds. */
#include "parts.h"
#include "n_object.h"

/* The options as a new game has them: effects 0x100, music 0xC0, and some other numbers (sticks and the like) at their
 * starting values. Compiled leaf. */
int options_defaults(void)
{
    w32(GAME + 0xE8, 0x100);
    w32(GAME + 0xEC, 0xC0);
    w32(GAME + 0xDC, 0x400);
    w32(GAME + 0x2C0, 0x80);
    w32(GAME + 0x2C4, 0x80);
    w32(GAME + 0xE0, 0);
    w32(GAME + 0xE4, 0);
    w32(GAME + 0xB4, 0);
    w32(GAME + 0x2C8, 0);
    w32(GAME + 0x2CC, 0);
    w32(GAME + 0x2D0, 0xFF);
    w32(GAME + 0x2D4, 0xFF);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* The game's variables for a new game: some numbers set, a block of 720 bytes at 8006B0E8 cleared, and the longer
 * setting of the rest (8002FCA0) asked for with 1. */
uint32_t game_variables_started(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = GAME;
        w32(GAME + 0xB0, 0x63);
        w32(GAME + 0xA8, 7);
        w32(GAME + 0xAC, ~0u);
        w32(GAME + 0x170, 0);
        w32(GAME + 0x214, 0);
        w32(GAME + 0x1DC, 0x2A);
        w32(GAME + 0x1E0, 0);
        w32(GAME + 0x2D8, 0);
        w32(GAME + 0x354, 0);
        w32(GAME + 0x35C, ~0u);
#ifdef R64_JPN
        w32(GAME + 0x2BC, 0x500);
#else
        w32(GAME + 0x2BC, 0);
#endif
        R[A0] = 0x8006B0E8; R[A1] = 0; R[A2] = 0x2D0;
        DEAD(NO_V0);
        CALL(80048100, 3, 8002FC34);
        R[A0] = 1;
        w32(GAME + 0xA4, 0);
        DEAD(NO_V0);
        CALL(8002FCA0, 1, 8002FC40);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Two variables back to 0 (the entry of a module kind that has nothing else to start). */
int two_variables_cleared(void)
{
    w32(0x80060A88, 0);
    w32(0x8006909C, 0);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Nothing: the entry of a module kind that has nothing to do. */
int nothing_to_do(void) { return 1; }

/* The random number's seed back to 12345 (a guess: 0x3039 is that). */
int seed_reset(void)
{
    w32(R[GP] + 0x15C, 0x3039);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Two buffers of 3,044 bytes for a module, their pointers kept (the first twice); a half of each, at +2, is cleared.
 * Answers -255, or -15 when there is no memory. The first buffer's half is cleared in the delay slot of the second
 * call, before that call takes anything. */
uint32_t buffers_made(uint32_t pc)
{
    uint32_t first;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = 0xBE4;
        DEAD(NO_V0);
        CALL(800112F8, 1, 8002A98C);
        first = R[V0];
        w32(0x80060AA4, first);
        w32(0x80060AB8, first);
        if (!first) { R[V0] = (uint32_t)-0xF; goto out; }
        R[A0] = 0xBE4;
        mem_w16(first + 2, 0);
        DEAD(NO_V0);
        CALL(800112F8, 1, 8002A9AC);
        w32(0x80060AA8, R[V0]);
        if (!R[V0]) { R[V0] = (uint32_t)-0xF; goto out; }
        mem_w16(R[V0] + 2, 0);
        R[V0] = (uint32_t)-0xFF;
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Reads a number of sectors (a0: where to, a2: how many) from the disc, from the sector number a1: the position is made
 * (80045E68), the drive is told to look for it (80045A1C with 2), the read is asked for with mode 0x80 (80047E40) and waited
 * for (80047F44). Answers 1 when the wait answered 0. */
uint32_t sectors_read(uint32_t pc)
{
    uint32_t sp;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x18, 2);
        sp = R[SP];
        R[S1] = R[A0];
        R[A0] = R[A1];
        R[A1] = sp + 0x10;
        R[S0] = R[A2];
        DEAD(NO_V0);
        CALL(80045E68, 2, 8003228C);
        R[A0] = 2; R[A1] = R[SP] + 0x10; R[A2] = 0;
        DEAD(NO_V0);
        CALL(80045A1C, 3, 8003229C);
        R[A0] = R[S1]; R[A1] = R[S0]; R[A2] = 0x80;
        DEAD(NO_V0);
        CALL(80047E40, 3, 800322AC);
        R[A0] = 0; R[A1] = 0;
        DEAD(NO_V0);
        CALL(80047F44, 2, 800322B8);
        R[V0] = R[V0] == 0;
        SPARE(COMPILED);
        return frame_out(0x28, 0x18, 2);
    default:
        return leave_it(pc);
    }
}

/* Gives the two buffers back (the library's own call marks a block free: 8001152C), the one whose pointer was kept twice first, and
 * answers -255. The instruction in front (USA 8002A9DC) takes that first pointer and falls into the function, so one covers both. */
uint32_t buffers_freed(uint32_t pc)
{
    switch (pc) {
    case 0:
        R[A0] = r32(0x80060AB8);
        frame_in(0x18, 0x10, 0);
        DEAD(NO_V0);
        CALL(8001152C, 1, 8002A9F4);
        R[A0] = r32(0x80060AA8);
        DEAD(NO_V0);
        CALL(8001152C, 1, 8002AA04);
        R[V0] = (uint32_t)-0xFF;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
