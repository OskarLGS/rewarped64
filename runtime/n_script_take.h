/* How the script instructions that call the game take their operands, for the files that hold them (n_script_calls.c,
 * n_script_operands.c). An operand is 12 bits of the instruction. Of the sixteen thousand ways they could mean, the game
 * keeps three short ones in line in each handler: the top of the object's stack (0xE1F, taken off or put on), a slot of
 * its stack frame (the rest of 0xE00 to 0xFFF), and for anything else asks a function (80035410, ours, in
 * n_script_steps.c) where it is. */
#include "parts.h"

int operand_place(void);

enum { STACK_TOP = 0xBC, TOP_OPERAND = 0xE1F };

/* Where the operand x is, to read it: the top word of the stack is taken off. */
static inline uint32_t take_operand(uint32_t o, uint32_t x)
{
    uint32_t top;
    if ((x & 0xE00) != 0xE00) { R[A0] = o; R[A1] = x; operand_place(); return R[V0]; }
    if (x != TOP_OPERAND) return o + 0x40 + (x & 0x1FF) * 4;
    top = r32(o + STACK_TOP) - 4;
    w32(o + STACK_TOP, top);
    return top;
}

/* The same to write: the stack's next word is put on. */
static inline uint32_t put_operand(uint32_t o, uint32_t x)
{
    uint32_t top;
    if ((x & 0xE00) != 0xE00) { R[A0] = o; R[A1] = x; operand_place(); return R[V0]; }
    if (x != TOP_OPERAND) return o + 0x40 + (x & 0x1FF) * 4;
    top = r32(o + STACK_TOP);
    w32(o + STACK_TOP, top + 4);
    return top;
}
