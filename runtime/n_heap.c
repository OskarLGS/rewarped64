/* The game's memory pool and the calls around it (USA 800112B8, 8001152C, 80011540, 800115D0 with 800115D4,
 * 80011F68, 80011FB8, 80011FC0), and the pool's own functions: making the chain longer (8001101C), growing a block in
 * place (80011110) and handing a block out (800112F8). Names are guesses from what the functions do. */
#include "parts.h"
#include "n_object.h"

enum { ARENA = 0x80060A38u };

/* Sets the pool up on the memory from a0, a1 bytes long: its first word is cleared, the end is kept at the last whole
 * word and the size left is four less (USA 800112B8). */
int arena_set(void)
{
    uint32_t start = R[A0], size = R[A1], whole = (size >> 2) << 2;

#ifdef R64_POOL
    guest_emptied(start, size);
#endif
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
    uint32_t block = R[A0], v = r32(block - 4u) | 1u; /* the answer is what was written, not what is read back (at a place with no memory it differs) */
    w32(block - 4u, v);
    R[V0] = v;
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

/* Its first instruction, which the compiler moved up: the multiply (USA 800115D0, the way everybody comes in). */
uint32_t block_new_counted(uint32_t pc)
{
    if (pc) return leave_it(pc);
    cpu.lo = R[A0] * R[A1];
    return block_new_cleared(0);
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

/* The pool is a chain of blocks. Each has a header word in front of its address: the size in bytes (a multiple of 4)
 * with the low bit set when the block is free, and the chain ends with a header of -2. The pool's record (ARENA) keeps
 * the address after the end mark (+0x00, "top"), how much was left when it was set up (+0x08), where the memory ends
 * (+0x10), whether the chain has been started (+0x18), where the search for a free block goes on (+0x128) and where the
 * chain starts (+0x130). */
enum {
    POOL_TOP = ARENA, POOL_LEFT = ARENA + 8u, POOL_END = ARENA + 0x10u, POOL_STARTED = ARENA + 0x18u,
    POOL_CURSOR = 0x80060B60u, POOL_FIRST = 0x80060B68u, /* whole: on the Japanese disc they are 8 bytes farther from the others */
    END_MARK = 0xFFFFFFFEu,
};

/* Rounds a number towards zero to a multiple of 4, the way the original does for numbers that may be negative. */
static inline uint32_t round_to_4(uint32_t n)
{
    return (uint32_t)(((int32_t)n + ((int32_t)n < 0 ? 3 : 0)) >> 2) << 2;
}

/* Makes a free block at the end of the chain, as long as asked (0: an empty one) or, when that does not fit, as long as
 * the smaller of the size asked and what was left at set-up, whichever fits; a new end mark follows it. 0 for done,
 * -1 when there is no room (USA 8001101C). */
static int32_t extend_chain(uint32_t want)
{
    uint32_t left = r32(POOL_LEFT), size, top, step;
    int32_t room;

    if (want != 0) {
        uint32_t lo = want < left ? want : left, hi = want < left ? left : want;
        room = ((int32_t)(r32(POOL_END) - r32(POOL_TOP)) >> 2 << 2) - 8;
        if (room >= (int32_t)hi) size = hi;
        else if (room >= (int32_t)lo) size = lo;
        else return -1;
    } else {
        if (!(r32(POOL_TOP) < r32(POOL_END))) return -1;
        size = 0;
    }
    top = r32(POOL_TOP);
    w32(top + round_to_4(size), END_MARK);
    w32(top - 4u, size | 1u);
    step = round_to_4(size + 4u);
    w32(POOL_TOP, top + step);
    return 0;
}

int pool_extend(void)
{
    R[V0] = (uint32_t)extend_chain(R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* Tries to make the block at a0 at least a1 bytes long without moving it: swallows the free blocks that follow it (and
 * the end of the chain, which is then pushed on by the missing bytes when the memory allows it), then gives back what
 * is left over as a free block of its own. Answers the block, or 0 when it cannot (USA 80011110). The sums are the
 * original's: a swallowed block adds its size without the word of its header. */
static uint32_t grow_block(uint32_t block, uint32_t want)
{
    uint32_t head = block - 4u, w = r32(head), run, at, next, size, rest;

    want = (want + 3u) & ~3u;
    if (w == END_MARK) return 0;
    run = w & ~1u;
    if (run < want) {
        at = head;
        do {
            next = at + (r32(at) & ~3u) + 4u;
            w = r32(next);
            at = next;
            if (w == END_MARK) {
                uint32_t need = want - run, top;
                if ((uint32_t)(((int32_t)(r32(POOL_END) - at) >> 2) - 4) < need) break;
                w32(next, need | 1u);
                top = at + (need >> 2 << 2);
                w32(POOL_TOP, top);
                w32(top, END_MARK);
                w32(POOL_TOP, r32(POOL_TOP) + 4u);
            } else if (!(w & 1u)) {
                break;
            }
            w32(head, (r32(at) & ~1u) + r32(head));
            run += r32(at) & ~1u;
        } while (run < want);
    }
    w = r32(head);
    size = w & ~3u;
    if (want < size) {
        rest = head + round_to_4(want);
        w32(rest + 4u, (w & ~1u) - want - 4u);
        w32(rest + 4u, r32(rest + 4u) | 1u);
        w32(head, want | (r32(head) & 1u));
        return block;
    }
    return (w & ~1u) < want ? 0u : block;
}

int block_grow(void)
{
    R[V0] = grow_block(R[A0], R[A1]);
    SPARE(COMPILED);
    return 1;
}

/* malloc: a block of at least a0 bytes (rounded up to 4), or 0. The search goes round the chain from where it left off
 * last time: a free block of exactly the size is taken; a bigger one is cut in two; a smaller one swallows the free
 * block after it, and is left when the next is in use (an end mark in its place turns it into the end). Reaching the end
 * mark twice, the chain is made longer (USA 800112F8). The first call starts the chain. */
static uint32_t new_block(uint32_t size)
{
    uint32_t want = (size + 3u) & ~3u, cur, w, next;
    int32_t passes = 2;

    if (r32(POOL_STARTED) == 0) {
        uint32_t top = r32(POOL_TOP);
        if (!(top < r32(POOL_END))) return 0;
        w32(top, END_MARK);
        w32(POOL_CURSOR, r32(POOL_TOP));
        w32(POOL_TOP, r32(POOL_TOP) + 4u);
        if (extend_chain(want) != 0) return 0;
        w32(POOL_STARTED, 1);
        w32(POOL_FIRST, r32(POOL_CURSOR));
    }
    w32(POOL_CURSOR, r32(POOL_FIRST));
    for (;;) {
        cur = r32(POOL_CURSOR);
        w = r32(cur);
        if (!(w & 1u)) { /* in use, or the end mark */
            if (w != END_MARK) {
                w32(POOL_CURSOR, cur + (w & ~3u) + 4u);
            } else if (--passes > 0) {
                w32(POOL_CURSOR, r32(POOL_FIRST));
            } else if (extend_chain(want) != 0) {
                return 0;
            }
            continue;
        }
        if (w == (want | 1u)) {
            w32(cur, w & ~1u);
            return r32(POOL_CURSOR) + 4u;
        }
        if ((want | 1u) < w) {
            w32(cur + round_to_4(want) + 4u, w - want - 4u);
            w32(cur, want);
            return r32(POOL_CURSOR) + 4u;
        }
        if (w < want) {
            next = r32(cur + (w >> 2 << 2) + 4u);
            if (next == END_MARK) {
                w32(cur, next);
                w32(POOL_TOP, r32(POOL_CURSOR) + 4u);
            } else if (next & 1u) {
                w32(cur, w + 4u + (next & ~1u));
            } else {
                w32(POOL_CURSOR, cur + (w >> 2 << 2) + 4u);
            }
        }
    }
}

int block_new(void)
{
    R[V0] = new_block(R[A0]);
    SPARE(COMPILED);
    return 1;
}
