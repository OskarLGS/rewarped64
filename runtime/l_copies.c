/* Things that copy the look of the one that made them (its flags, colour word, picture counter and time less one), take a
 * fixed size, and are put where it is, moved aside by how far the counter has gone; they count their pictures on in steps
 * of 0x100 up to what the script says (docs/11, "The code of the level files"). The piece is in one level file. Written by
 * hand from piece A5AB2D7EACBAB8B3. */
#include "stretch.h"

enum { C_MAKER = 0x50, C_COUNTER = 0xE4, C_WAY = 0xE8, C_STEP = 0x100, C_COPY_OF_FLAGS = 0xAC, C_COLOURS = 0x120, C_TIME = 0x118,
       C_MOVE_X = 0x9C, C_MOVE_Y = 0xA0, C_AHEAD = 0x1F00, C_LIMIT = 0x600 };

/* Takes what the one that made it has, and its own sizes */
void copy_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t maker = get(C_MAKER);
    (void)at;
    put(C_COPY_OF_FLAGS, r32(maker + C_COPY_OF_FLAGS)); put(C_COLOURS, r32(maker + C_COLOURS));
    put(C_COUNTER, r32(maker + C_COUNTER)); put(C_TIME, r32(maker + C_TIME) - 1);
    put(O_SIZE, 0x146); put(O_SIZE + 4, 0x103); put(O_SIZE + 8, 0x1000);
    GO(0x50);
}

/* Where it is, from where the maker is and how far the counter says (its high bytes, times 0x1F00) and the maker's own
 * moves; then, if the counter the script gave is behind the one it has, the one it has is the maker's, and the script is
 * given the counter's next step; else the script is given nothing, and the way is cleared */
void copy_follows(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t maker = get(C_MAKER);
    if (at == 0x58) {
        put(O_AT, r32(maker + O_AT) + C_AHEAD * sar(r32(ARG(1)), 8) + r32(maker + C_MOVE_X));
        put(O_AT + 4, r32(maker + O_AT + 4) + r32(maker + C_MOVE_Y));
    }
    if ((int32_t)r32(ARG(1)) < (int32_t)get(C_COUNTER)) {
        push(r32(ARG(1)) + C_STEP);
        put(C_COUNTER, r32(maker + C_COUNTER));
        GO(0xE0);
    }
    push(0);
    put(C_WAY, 0);
    GO(0x120);
}

/* The counter the script gave goes up by a step and is handed back */
void copy_steps(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    push(r32(ARG(1)) + C_STEP);
    GO(0x14C);
}

/* A variable of the run goes up by a step; while it is short of 0x600 the run goes on and clears the way, else it is over */
void copy_counts(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t n = r32(OWN(0)) + C_STEP;
    (void)at;
    w32(OWN(0), n);
    if ((int32_t)n < C_LIMIT) { put(C_WAY, 0); GO(0x120); }
    stack_moves(-1);
    DONE;
}
