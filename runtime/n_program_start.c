/* Where the program begins (USA 800489F8, with 80048AA0) and its main function (80011628). The first is the beginning that the
 * makers' linker puts in front of any program, the second starts the game's systems and stays in the game's loop: it only
 * comes back if the game is left, which nobody can do on the console. */
#include "parts.h"
#include "n_object.h"

int arena_set(void);

enum {
    CLEARED = 0x80060A38, CLEARED_END = 0x8006EA78, /* the variables that begin at 0; free memory comes after them */
    STACK_ROOM = 0x80060880, STACK_TOP = 0x80060884,
    FREE_AT = 0x8005E1A8, FREE_SIZE = 0x8005E1AC, MAKERS_DONE = 0x8005E1A4, CAME_FROM = 0x80060B38, GP_VALUE = 0x80060878
};

/* The makers of the program's objects of C++, run once. This program has none: only the note that it is done. */
static void makers_run(void) { if (!r32(MAKERS_DONE)) w32(MAKERS_DONE, 1); }

uint32_t program_begun(uint32_t pc)
{
    uint32_t at, top;
    switch (pc) {
    case 0:
        for (at = CLEARED; at < CLEARED_END; at += 4) w32(at, 0);
        top = r32(STACK_TOP) - 8;
        w32(FREE_SIZE, top - r32(STACK_ROOM) - (CLEARED_END & 0x1FFFFFFF));
        w32(FREE_AT, CLEARED_END);
        w32(CAME_FROM, R[RA]);
        R[SP] = R[S8] = top | 0x80000000u;
        R[GP] = GP_VALUE;
        R[A0] = CLEARED_END + 4; R[A1] = r32(FREE_SIZE);
        arena_set();
        DEAD(NO_V0);
        CALL(80011628, 0, 80048A9C);
        fatal("the game's main function came back");
        return 0;
    default:
        return leave_it(pc);
    }
}

uint32_t program_main(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        makers_run();
        w32(0x800608A4u, 1);
        DEAD(NO_V0);
        CALL(800154AC, 0, 8001164C);
        R[A0] = 60;
        DEAD(NO_V0);
        CALL(8001166C, 1, 80011654);
        DEAD(NO_V0);
        CALL(80015658, 0, 8001165C);
        R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* What the compiler has a C++ program do before main: its list of functions, called one by one. This one's list has none, so
 * nothing is left to do (USA 80048B10, which falls into 80048B18; nobody calls it). */
int starters_called(void) { SPARE(COMPILED | NO_V0); return 1; }
