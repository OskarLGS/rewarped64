/* The game's memory pool and the calls around it (USA 800112B8, 8001152C, 80011540, 800115D0 with 800115D4,
 * 80011F68, 80011FB8, 80011FC0). The pool's own functions (the one that hands out a block, the one that tries to grow
 * one in place) are the game's and are called as they are. Names are guesses from what the functions do. */
#include "parts.h"
#include "n_object.h"

enum { ARENA = 0x80060A38u };

/* Sets the pool up on the memory from a0, a1 bytes long: its first word is cleared, the end is kept at the last whole
 * word and the size left is four less (USA 800112B8). */
int arena_set(void)
{
    uint32_t start = R[A0], size = R[A1], whole = (size >> 2) << 2;

    w32(ARENA, start);
    w32(start, 0);
    R[V0] = whole;
    w32(ARENA + 0x10u, start + whole + 4u);
    w32(ARENA + 8u, size - 4u);
    w32(ARENA + 0x18u, 0);
    SPARE(COMPILED);
    return 1;
}

/* Gives a block back by setting the low bit of the word in front of it (USA 8001152C). */
static void block_release(uint32_t block)
{
    w32(block - 4u, r32(block - 4u) | 1u);
}

int block_give_back(void)
{
    uint32_t block = R[A0];
    block_release(block);
    R[V0] = r32(block - 4u);
    SPARE(COMPILED);
    return 1;
}

/* realloc: a0 the block (or 0), a1 the size wanted (USA 80011540). No block: a new one. No size: the block is given back
 * and the answer is whatever the caller had in s1 (as in the original, nobody reads it). Otherwise the game's own
 * attempt to grow it in place (80011110); failing that a new block (800112F8), the old contents copied over (800480D0)
 * and the old block given back; 0 when there is no room. */
uint32_t block_resize(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S2] = R[A0];
        R[S0] = R[A1];
        if (R[S2] == 0) {
            R[A0] = R[S0];
            DEAD(NO_V0);
            CALL(800112F8, 1, 80011568);
            R[S1] = R[V0];
            goto answer;
        }
        if (R[S0] == 0) {
            block_release(R[S2]);
            goto answer;
        }
        R[A0] = R[S2]; R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(80011110, 2, 80011580);
        R[S1] = R[V0];
        if (R[S1] != 0) goto answer;
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(800112F8, 1, 80011594);
        R[S1] = R[V0];
        if (R[S1] == 0) goto answer;
        R[A1] = R[S1]; R[A0] = R[S2]; R[A2] = R[S0];
        DEAD(NO_V0);
        CALL(800480D0, 3, 800115AC);
        block_release(R[S2]);
    answer:
        R[V0] = R[S1];
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* calloc: a1 times a0 bytes (the 3D-free multiply the original leaves in `lo` is taken from there: the first instruction
 * of the function belongs to the one in front of it), from the game's own allocator (800112F8), and the new block
 * cleared by the game's own fill (800480E0). 0 when there is no room (USA 800115D4, entered through 800115D0). */
uint32_t block_new_cleared(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = cpu.lo;
        R[A0] = R[S1];
        DEAD(NO_V0);
        CALL(800112F8, 1, 800115F4);
        R[S0] = R[V0];
        if (R[S0] != 0) {
            R[A0] = R[S0]; R[A1] = R[S1];
            DEAD(NO_V0);
            CALL(800480E0, 2, 80011608);
            R[V0] = R[S0];
        } else {
            R[V0] = 0;
        }
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Fills in four function pointers of a table (at 0x800676B0 +0x18..+0x24) with the game's own functions, once: only when
 * the word at 0x80060878 is still 0 (USA 80011F68). */
int function_table_fill(void)
{
    if (r32(0x80060878u) == 0) {
        w32(0x800676B0u + 0x18u, 0x80041648u);
        w32(0x800676B0u + 0x1Cu, 0x800418CCu);
        w32(0x800676B0u + 0x20u, 0x80041768u);
        w32(0x800676B0u + 0x24u, 0x80041A3Cu);
    }
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Two functions that do nothing at all (USA 80011FB8, 80011FC0). */
int do_nothing_a(void)
{
    SPARE(COMPILED);
    return 1;
}

int do_nothing_b(void)
{
    SPARE(COMPILED);
    return 1;
}
