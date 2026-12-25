/* The music player's clock: which timer drives it and how fast (USA 80055218), and what that timer calls when the picture's
 * interrupt had a callback already (800554C0). Names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"

int timer_stopped(void);
int timer_set(void);

enum {
    SPEED = 0x800606C4,        /* what the game asked for: 0 to 5 a way of its own, else ticks a second */
    HELD = 0x800606C8,         /* not 0: the timer is not touched */
    TICK = 0x800606CC, CALLED_BEFORE = 0x800606D0, /* the player's function for each tick, and the callback that was there */
    ON_PICTURES = 0x800606D4, HALVED = 0x800606D5, TIMER = 0x800606D6, /* bytes: the picture's interrupt drives it; every other tick; the timer's interrupt, 0x7F none */
    SCREEN_LINES = 0xF2000002u, PICTURE = 0xF2000003u  /* two of the kernel's names for a timer */
};

/* a0 = 0: at the speed 5, once a picture, by the picture's own callback; else by the timer. */
uint32_t player_clock_set(uint32_t pc)
{
    int32_t speed;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = SCREEN_LINES; R[S0] = 0x44E8;
        mem_w8(ON_PICTURES, 0); mem_w8(TIMER, 6); mem_w8(HALVED, 0); w32(CALLED_BEFORE, 0);
        speed = i32(SPEED);
        if (speed == 0) { mem_w8(TIMER, 0x7F); goto out; }
        if (speed == 3) R[S0] = 0x89D0;
        else if (speed == 5) {
            mem_w8(TIMER, 0);
            if (R[A0] == 0) mem_w8(ON_PICTURES, 1);
            else { R[S1] = PICTURE; R[S0] = 1; }
        } else if (speed != 2) {
            if (r32(HELD)) goto out;
            if (speed < 0x46) { /* too slow for the timer's sixteen bits: twice as fast, and every other tick */
                R[S0] = (uint32_t)(0x204CC0 / speed);
                mem_w8(HALVED, mem_r8(HALVED) + 1);
            } else R[S0] = (uint32_t)(0x409980 / speed);
        }
        if (mem_r8(ON_PICTURES)) {
            DEAD(NO_V0);
            CALL(80048C38, 0, 800553C0);
            R[A0] = r32(TICK);
            DEAD(NO_V0);
            CALL(8004B52C, 1, 800553D0);
        } else {
            DEAD(NO_V0);
            CALL(80048C38, 0, 800553E0);
            R[A0] = R[S1];
            timer_stopped();
            R[A0] = R[S1]; R[A1] = R[S0] & 0xFFFF; R[A2] = 0x1000;
            timer_set();
            R[A0] = mem_r8(TIMER);
            if (R[A0] == 0) {
                R[A1] = 0;
                DEAD(NO_V0);
                CALL(8004B4CC, 2, 80055418);
                w32(CALLED_BEFORE, R[V0]);
                R[A0] = mem_r8(TIMER);
                R[A1] = 0x800554C0u;
            } else R[A1] = mem_r8(HALVED) ? 0x80055500u : r32(TICK);
            DEAD(NO_V0);
            CALL(8004B4CC, 2, 80055460);
        }
        DEAD(NO_V0);
        CALL(80048C48, 0, 80055468);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The callback that was there, if any, and the player's tick. */
uint32_t tick_after_the_other(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        if (r32(CALLED_BEFORE)) {
            DEAD(NO_V0);
            CALL_AT(r32(CALLED_BEFORE), 0, 800554DC);
        }
        DEAD(NO_V0);
        CALL_AT(r32(TICK), 0, 800554F0);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
