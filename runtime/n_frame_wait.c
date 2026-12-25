/* The library's wait for the next picture (USA 8004B2A8, 8004B3F0): a counter that only the frame's interrupt moves, looked at
 * until it gets to a number, or until a time-out runs down. It is the one thing written by hand in which time has to
 * pass: every turn is charged as the original's blocks are, the clock is asked at the head of the loop, and the turns in
 * which nothing can happen are taken at once (interp_wait_turns, interp.c), as in translated code. */
#include "parts.h"
#include "n_object.h"

enum {
    PICTURES = 0x8005F384,     /* the counter */
    SCREEN = 0x8005E260,       /* where the graphics chip's status is */
    LINES = 0x8005E264,        /* where the counter of screen lines is */
    LINES_THEN = 0x8005E268, PICTURE_THEN = 0x8005E26C, /* both as the last wait left them */
    FAR_OFF = 1 << 28, GPU_STATUS = 0x1F801814, INTERLACED = 0x00400000, ODD = 0x80000000
};

/* A register of the machine that goes with the clock. */
static uint32_t clock_r32(uint32_t a)
{
    uint32_t v;
#ifdef N64
    interp_until_tick = kept_countdown;
#endif
#ifndef R64_SMALL
    if (native_check) interp_until_tick += FAR_OFF; /* where the comparison has it for the original: what was skipped and not used is given back at the look */
#endif
    v = mem_r32_slow(a);
#ifndef R64_SMALL
    if (native_check) interp_until_tick -= FAR_OFF;
    if (native_check && a == GPU_STATUS) mem_r32_slow(a); /* its field changes at every look: let the original see the same */
#endif
#ifdef N64
    kept_countdown = interp_until_tick;
#endif
    return v;
}

static void charge(int n)
{
#ifdef N64
    kept_countdown -= n;
#else
    interp_until_tick -= n;
#endif
}

/* A turn of a loop begins at "at", a block of n instructions: charged, and the clock asked. 1: the game goes on at
 * interp_leave (an interrupt, or the picture's end). "skips": it is the loop that interp_wait_turns knows. */
static int turn_begins(uint32_t at, int n, int skips)
{
    int leaves;
#ifdef N64
    interp_until_tick = kept_countdown;
#endif
    if (skips) interp_wait_turns(~0ull);
    interp_until_tick -= n;
    leaves = interp_until_tick <= 0 && block_slow(at);
#ifdef N64
    kept_countdown = interp_until_tick;
#endif
    return leaves;
}
#ifndef R64_SMALL /* while checking no time passes: each turn is compared by itself, as if it were a call */
#define TURN(at, n, skips) do { if (native_check) return native_stopped = 0, (at); if (turn_begins(at, n, skips)) return interp_leave; } while (0)
#else
#define TURN(at, n, skips) do { if (turn_begins(at, n, skips)) return interp_leave; } while (0)
#endif

/* Until the counter gets to a0, or a1 * 32,768 turns: then it complains, and has the interrupts asked for again (USA 8004B3F0). */
uint32_t picture_awaited(uint32_t pc)
{
    uint32_t left;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x18, 0);
        w32(R[SP] + 0x10, R[A1] << 15);
        if (i32(PICTURES) >= (int32_t)R[A0]) goto out;
        R[V1] = 0xFFFFFFFFu; /* where interp_wait_turns looks for it */
        do {
            TURN(0x8004B418u, 8, 1);
            __attribute__((fallthrough));
    case 0x8004B418:
            left = r32(R[SP] + 0x10) - 1;
            w32(R[SP] + 0x10, left);
            if (left == 0xFFFFFFFFu) {
                R[A0] = 0x80010C30u;
                DEAD(NO_V0);
                CALL(80048058, 1, 8004B448);
                R[A0] = 0;
                DEAD(NO_V0);
                CALL(8004B48C, 1, 8004B450);
                R[A0] = 3; R[A1] = 0;
                DEAD(NO_V0);
                CALL(80049C38, 2, 8004B45C);
                goto out;
            }
            charge(6);
        } while (i32(PICTURES) < (int32_t)R[A0]);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x18, 0);
    default:
        return leave_it(pc);
    }
}

/* Waits for a picture: a0 = 0 the next one; 2 or more, that many since the last wait; 1 does not wait, and neither does
 * a number below 0, which answers the counter. The others answer the screen lines gone by since the last wait. On a
 * screen of two fields it also waits for the other field (USA 8004B2A8). */
uint32_t screen_awaited(uint32_t pc)
{
    int32_t n;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        n = (int32_t)R[A0];
        R[S0] = clock_r32(r32(SCREEN));
        R[S1] = (clock_r32(r32(LINES)) - r32(LINES_THEN)) & 0xFFFF;
        if (n < 0) { R[V0] = r32(PICTURES); goto out; }
        if (n == 1) { R[V0] = R[S1]; goto out; }
        R[A0] = r32(PICTURE_THEN); R[A1] = 0;
        if (n > 0) { R[A0] += (uint32_t)n - 1; R[A1] = (uint32_t)n - 1; }
        DEAD(NO_V0);
        CALL(8004B3F0, 2, 8004B340);
        R[S0] = clock_r32(r32(SCREEN));
        R[A0] = r32(PICTURES) + 1; R[A1] = 1;
        DEAD(NO_V0);
        CALL(8004B3F0, 2, 8004B364);
        if ((R[S0] & INTERLACED) && !((R[S0] ^ clock_r32(r32(SCREEN))) & ODD)) {
            R[V1] = r32(SCREEN); R[A0] = ODD;
            do {
                TURN(0x8004B398u, 6, 0);
                __attribute__((fallthrough));
    case 0x8004B398: ;
            } while (!((R[S0] ^ clock_r32(R[V1])) & R[A0]));
        }
        w32(PICTURE_THEN, r32(PICTURES));
        w32(LINES_THEN, clock_r32(r32(LINES)));
        R[V0] = R[S1];
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}
