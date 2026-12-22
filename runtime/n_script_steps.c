/* The functions of the game that objects' scripts call most often. An object's script (n_script.c) is a list of 32-bit
 * instructions, and a third of the kinds of instruction are done by functions like these: they take the object and the
 * instruction, and a third argument with flags of the run, and answer -255 to go on or something else to stop for this
 * picture. All of them find an operand from twelve bits of the instruction, with a function of their own (80035410):
 *
 *   operand_place       where such an operand is
 *   script_show_frame   (80037DAC) show this frame of the animation and wait so many pictures, maybe mirrored
 *   script_move         (80036B88) the instruction for movement: along the path, or a speed along the heading (another
 *                       six things it can do are left to the original)
 *   script_jump_to      (80037EDC) go to another state if a condition holds; ours does it when it does not
 *   box_touched         (80031868 and 800317C0) is this place inside a box of the level? */
#include "parts.h"
#include "n_object.h"
#include "n_math.h"

int32_t follow_path(uint32_t o, int32_t along, uint32_t out);

enum { GO_ON = -0xFF, POP = 0xE1F, PLACES = 0x1F800040 };

/* 80035410: a word of one of the object's two tables of constants; one of the frame of its script; a field of one it is
 * linked to; nothing, or one; or a number written in the operand, put in one of two places of the scratchpad by turns. */
static uint32_t operand_at(uint32_t o, uint32_t x)
{
    uint32_t v;
    if (!(x & 0x800)) return r32(r32(o + (x & 0x400 ? 0x14 : 0x10)) + 0x18) + (x & 0x3FF) * 4;
    if (x & 0x400) {
        v = r32(o + 0x40 + (x >> 4 & 0x1C));
        return v ? v + 0x40 + (x & 0x3F) * 4 : 0;
    }
    if ((x & 0x300) == 0x300) return x & 0x80 ? x == 0xBE0 ? 0 : x == 0xBF0 ? 1 : 0xBF0 : r32(o + 0xC4) + (uint32_t)((int32_t)(x << 25) >> 23);
    v = !r32(R[GP] + 0x1A8);
    w32(R[GP] + 0x1A8, v);
    w32(PLACES + v * 4, (uint32_t)(x & 0x200 ? (int32_t)(x << 24) >> 20 : (int32_t)(x << 23) >> 15));
    return PLACES + v * 4;
}

/* The same with the object's own fields and the top of its stack, taken off, in front: what each of the functions does first. */
static uint32_t operand(uint32_t o, uint32_t x)
{
    uint32_t top;
    x &= 0xFFF;
    if ((x & 0xE00) != 0xE00) return operand_at(o, x);
    if (x != POP) return o + 0x40 + (x & 0x1FF) * 4;
    top = r32(o + O_TOP) - 4;
    w32(o + O_TOP, top);
    return top;
}

/* The word there. Where there is nothing the address is 0 or 1, and the original reads the first bytes of the memory. */
static uint32_t word_at(uint32_t at) { return r32(PLAIN(at) ? at : 0x80000000u | (at & 0x1FFFFC)); }

int operand_place(void) { R[V0] = operand_at(R[A0], R[A1]); SPARE(COMPILED); return 1; }

int script_show_frame(void)
{
    uint32_t o = R[A0], w = R[A1], at = operand(o, w), top = r32(o + O_TOP), how = w >> 22 & 3;
    int32_t wide = i32(o + O_SIZE);

    w32(o + 0xEC, word_at(at));
    w32(top, (w >> 16 & 0x3F) << 24 | r32(G_TIME)); /* for the object's turn (n_object_turn.c): how long, and since when */
    w32(o + O_TOP, top + 4);
    if (how == 2 || (how == 0 && wide < 0) || (how == 1 && wide > 0)) w32(o + O_SIZE, -wide);
    R[V0] = R[A2] & 4 ? (uint32_t)GO_ON : 0;
    SPARE(COMPILED);
    return 1;
}

int script_move(void)
{
    uint32_t o = R[A0], w = R[A1], what = w >> 18 & 7, to = o + O_AT + (w >> 12 & 7) * 12, at, i;

    if (what != 0 && what != 2) return 0;
    at = operand(o, w);
    if (what == 0) { /* a place of the path, and what the ground is there */
        uint32_t out = R[SP] - 0x90 + 0x18; /* where the original has it: as it was, when there is nothing to write */
        if (at && r32(o + O_PATH)) {
            for (i = 0; i < 12; i += 4) w32(out + i, r32(to + i));
            follow_path(o, (int32_t)word_at(at), out);
            for (i = 0; i < 12; i += 4) w32(to + i, r32(out + i));
            w32(o + O_FLOOR, r32(to + 4));
        }
    } else { /* a pace along the heading, over the ground or, for what is seen from the side, up and down */
        int32_t pace = (int32_t)word_at(at);
        uint32_t heading = r32(o + O_HEADING), kind = mem_r8(o + O_KIND);
        w32(to, (int32_t)((uint32_t)(sine_of(heading) >> 4) * (uint32_t)pace) >> 8);
        w32(to + (kind == 6 || kind == 7 ? 4 : 8), (int32_t)((uint32_t)(cosine_of(heading) >> 4) * (uint32_t)pace) >> 8);
        w32(o + O_PACE, pace);
    }
    SPARE(COMPILED | NO_V0);
    return 1;
}

int script_jump_to(void)
{
    uint32_t o = R[A0], w = R[A1], which = w >> 12 & 0x3F, top = r32(o + O_TOP) - ((w & 0xFFF) == POP ? 4 : 0), is;

    if (r32(which == 0x1F ? top - 4 : o + 0x40 + which * 4)) return 0; /* it goes */
    if ((w & 0xFFF) != POP) operand(o, w);
    if (which == 0x1F) top -= 4;
    is = r32(o + O_IS) & 0xFFFDFFFF;
    w32(o + O_IS, is);
    w32(o + O_WAIT, 0);
    w32(o + O_TOP, top - (w >> 16 & 0x1C)); /* and what was for it on the stack goes */
    R[V0] = 0;
    SPARE(COMPILED);
    return 1;
}

/* A box of a level: a corner and three sides, in 256ths of what places are counted in. */
static uint32_t inside(uint32_t box, uint32_t place)
{
    uint32_t i;
    for (i = 0; i < 12; i += 4) {
        int32_t from = i32(box + i), at = i32(place + i);
        if (at < (int32_t)((uint32_t)from << 8) || at >= (int32_t)((uint32_t)(from + i32(box + 12 + i)) << 8)) return 0;
    }
    return 1;
}
int box_touched(void) { R[V0] = inside(r32(R[A0] + 0x14), R[A1]); SPARE(NO_V1); return 1; }
int inside_box(void) { R[V0] = inside(R[A0], R[A1]); SPARE(NO_V1); return 1; }
