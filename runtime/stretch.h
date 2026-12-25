/* For the machine code of the objects' scripts, rewritten by hand (docs/11, "The code of the level files"). In place of
 * parts.h, which it brings.
 *
 * The game's authors had a compiler of scripts that wrote what it could as MIPS code, between instructions of the
 * script. So that code comes in stretches: the script's interpreter jumps to one, it does some sums on the object
 * and leaves in s5 the place where the script goes on, or 0 if this run of the script is over. A question that only
 * the interpreter can answer ("a random number", "show this frame") ends one stretch and its answer, on top of the
 * script's stack, begins the next. A function of ours does all the stretches of one piece of script:
 *
 *     void some_function(uint32_t at, uint32_t base)      at: where the stretch begins in the level file's piece of code,
 *     {                                                   base: where that piece is now (level pages move)
 *         IN_A_SCRIPT;
 *         switch (at) {
 *         case 0x40: put(O_TURN, pop()); GO(0x5C);        the script goes on at 0x5C of the piece
 *         case 0x64: ... DONE;
 *         }
 *     }
 *
 * and its places go in runtime/level_natives.txt. It calls nothing, so C variables last as long as the function. */
#ifndef STRETCH_H
#define STRETCH_H
#include "parts.h"
#include "n_object.h"

/* The interpreter, after a stretch, reads the saved registers only: whatever else the original leaves is chance. */
#define IN_A_SCRIPT const uint32_t o = R[S0]; (void)o; SPARE(COMPILED | NO_V0)
#define GO(place) do { R[S5] = base + (place); return; } while (0)
#define DONE do { R[S5] = 0; return; } while (0)
#define get(field) r32(o + (field))
#define geti(field) i32(o + (field))
#define put(field, v) w32(o + (field), v)

/* The script's stack grows up from s6, which the object keeps a copy of: these are the places where the original writes it. */
static inline void stack_moves(int32_t words) { uint32_t to = R[S6] + 4 * words; R[S6] = to; w32(R[S0] + O_TOP, to); }
#define TOP (R[S6] - 4)
static inline uint32_t pop(void) { stack_moves(-1); return r32(R[S6]); }
static inline void push(uint32_t v) { w32(R[S6], v); stack_moves(1); }
static inline void push2(uint32_t a, uint32_t b) { uint32_t s = R[S6]; w32(s, a); w32(s + 4, b); stack_moves(2); }
/* What the script's instruction "bring a value towards another by a step" takes. */
static inline void push3(uint32_t a, uint32_t b, uint32_t c) { uint32_t s = R[S6]; w32(s, a); w32(s + 4, b); w32(s + 8, c); stack_moves(3); }
/* The run's frame: what it was called with, the last first, and its own variables, which are in the stack. */
#define ARG(n) (R[S7] - 4 * (n))
#define OWN(n) (R[S7] + 12 + 4 * (n))

enum {
    S_PICTURE = 0x1F800050, /* pictures so far */
    S_STEP = 0x1F800054,    /* how much of the clock the last one took */
    S_GAME = 0x1F800058,    /* points at the game's record: which level this is, in its first word, and much more */
    O_COLOUR = 0x20,        /* half-words: how much of its own colour it has; 0x28, three more that make its light */
    O_FROM = 0x44,          /* the object that made it */
    O_STEP_OF = 0xEC,       /* which picture of its animation, by 256 */
    O_NEVER = 0x100,        /* minus this: "nothing", said with a number */
};
static inline uint32_t sar(uint32_t v, int by) { return (uint32_t)((int32_t)v >> by); }
static inline uint32_t size_of(uint32_t v) { return (int32_t)v < 0 ? 0u - v : v; } /* without its sign */
static inline uint32_t in_a_picture(uint32_t speed) { return sar(speed * r32(S_STEP), 10); }
static inline uint32_t game(uint32_t field) { return r32(r32(S_GAME) + field); }
#endif
