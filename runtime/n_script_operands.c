/* Script instructions and operands that call nothing of the game's (USA 80035538, 80035ABC, 800356B8, 80035AC4, 80035BE0,
 * 80037CD8, 800389C8). Names are guesses from what each reads and writes. They are called, as functions, from the script
 * interpreter's handlers: a0 is the object, a1 the instruction, a2 what the run is doing (bit 2: go on after waiting). Where
 * one calls others of ours (the operand finder, the property reader, the angle and the square root) it does it as C. */
#include "parts.h"
#include "n_object.h"
#include "n_math.h"
#include "n_script_take.h"

int property_value(void);

enum { TOP = 0xBC, GO_ON = -0xFF };

/* The operand finder's twin that can also put: where the operand a1 of object a0 is, for a2 = 0 to read (the stack's top is
 * taken off) and else to write (the stack's next word is put on). A number written in the instruction is put in one of two
 * places by turns, the same as 80035410 does with another pair of variables (USA 80035538). */
int operand_pushed(void)
{
    uint32_t o = R[A0], x = R[A1], v, top, k, slot;
    if (!(x & 0x800)) v = r32(r32(o + (x & 0x400 ? 0x14 : 0x10)) + 0x18) + (x & 0x3FF) * 4;
    else if (x & 0x400) {
        if (x & 0x200) {
            k = x & 0x1FF;
            if (k == 0x1F) {
                top = r32(o + TOP);
                if (R[A2]) { v = top; w32(o + TOP, top + 4); } else { v = top - 4; w32(o + TOP, v); }
            } else v = o + 0x40 + k * 4;
        } else {
            v = r32(o + 0x40 + (x >> 4 & 0x1C));
            v = v ? v + 0x40 + (x & 0x3F) * 4 : 0;
        }
    } else if ((x & 0x300) == 0x300) {
        if (!(x & 0x80)) v = r32(o + 0xC4) + (uint32_t)((int32_t)(x << 25) >> 23);
        else v = x == 0xBE0 ? 0 : x == 0xBF0 ? 1 : 0xBF0;
    } else {
        slot = !r32(R[GP] + 0x1B0);
        v = r32(R[GP] + 0x1AC) + slot * 4;
        w32(R[GP] + 0x1B0, slot);
        w32(v, (uint32_t)(x & 0x200 ? (int32_t)(x << 24) >> 20 : (int32_t)(x << 23) >> 15));
    }
    R[V0] = v;
    SPARE(COMPILED);
    return 1;
}

/* An instruction that does nothing (USA 80035ABC). */
int script_nothing(void) { return 1; }

/* The word of the game's table of controller buttons that a name (the high four bits of a half) points at. */
static uint32_t button_word(uint32_t rec, uint32_t at) { return r32(0x8005BF00u + ((r32(rec + at) & 0xF000) >> 8)); }

/* A question about the controller, in an instruction (USA 800356B8): is what the instruction asks of the pad (port a1) so?
 * It asks in two stages. First which buttons: 12 bits of the instruction (a mask) against what the pad has, now (+0x28), as
 * it was pressed (+0x2C), or both together or with what came since (+0x30, +0x34), or nothing at all. If none, the answer is
 * "no" (the top bit of its kind, 0x100000, turns every answer round). Then, among those, what the high bits say about
 * the pad's own names for buttons (the half of the instruction's bits 16 to 19): a shape of a button, or a name that the
 * pad's record has in +0x2C or +0x30. The answer is what that gives (not always 0 or 1: a mask), turned round by the flag. */
int pad_asked(void)
{
    uint32_t w = R[A0], rec = PAD + R[A1] * 0x50, a2, kind, bits = w & 0xFFF, a1, a0;
    kind = w >> 12 & 3;
    if (kind == 0) a2 = 1;
    else if (kind == 1) a2 = (r32(rec + 0x28) & 0xFFF) & w;
    else if (kind == 2) a2 = (r32(rec + 0x2C) & 0xFFF) & w;
    else a2 = bits & (r32(rec + 0x28) | r32(rec + 0x34));
    if (a2 == 0) { R[V0] = (w & 0x100000) != 0; SPARE(COMPILED); return 1; }
    a1 = w >> 16 & 0xF;
    kind = w >> 14 & 3;
    if (kind == 0) a0 = a2;
    else if (kind == 3) {
        a2 = a1 == button_word(rec, 0x2C) || a1 == button_word(rec, 0x30);
        a0 = a2;
    } else {
        uint32_t at = kind == 1 ? 0x28 : 0x2C;
        if (a1 >= 9 && a1 <= 12) a2 = r32(rec + at) & (0x1000u << (a1 - 9));
        else if (kind == 1) a2 = a1 == button_word(rec, 0x2C) ? a1 != button_word(rec, 0x30) : 0;
        else a2 = a1 == button_word(rec, 0x2C);
        a0 = a2;
    }
    R[V0] = w & 0x100000 ? a0 == 0 : a0;
    SPARE(COMPILED);
    return 1;
}

/* Asks the property reader (80032DF8, ours): the entry at +0xF0 of the object, the property a1, its default a2 (and the
 * arguments on the original's stack that this instruction leaves at 0, or 2 for the kind). The answer is in v0. */
static uint32_t property_of(uint32_t entry, uint32_t a1, uint32_t a2, uint32_t kind)
{
    uint32_t sp = R[SP];
    R[SP] = sp - 0x30; /* the original's frame: the reader looks for its seventh argument above the stack pointer it is given */
    w32(R[SP] + 0x10, 0); w32(R[SP] + 0x14, kind); w32(R[SP] + 0x18, 0);
    R[A0] = entry; R[A1] = a1; R[A2] = a2; R[A3] = 0;
    property_value();
    R[SP] = sp;
    return R[V0];
}

/* Reads a property of the entry the object is linked to (+0xF0): which one is a number of the instruction's first operand
 * (in 256ths), and the answer goes where the second operand says (the stack's next word, or a slot) (USA 80035BE0). Without
 * a link, or without a place to put it, 0 (the slot is made 0 when there is a place and no link). */
int script_property_put(void)
{
    uint32_t o = R[A0], w = R[A1], first = r32(take_operand(o, w >> 12 & 0xFFF)), dest = put_operand(o, w & 0xFFF), v = 0;
    if (dest) {
        if (r32(o + 0xF0)) v = property_of(r32(o + 0xF0), first >> 8, 0, 2);
        w32(dest, v);
    }
    R[V0] = v;
    SPARE(COMPILED);
    return 1;
}

/* The same, which property taken from the second operand (read) and the first operand the default, and the answer pushed
 * on the stack (USA 80035AC4). */
int script_property_push(void)
{
    uint32_t o = R[A0], w = R[A1], first = r32(take_operand(o, w >> 12 & 0xFFF)), wanted = r32(take_operand(o, w & 0xFFF)), top = r32(o + TOP), v = 0;
    w32(o + TOP, top + 4);
    if (r32(o + 0xF0)) v = property_of(r32(o + 0xF0), wanted >> 8, first, 0);
    w32(top, v);
    R[V0] = v;
    SPARE(COMPILED);
    return 1;
}

/* The instruction that shows a frame and waits, with the frame, the wait and the turn all in the instruction itself (USA
 * 80037CD8; script_show_frame, in n_script_steps.c, takes the frame from an operand). */
int script_show_plain(void)
{
    uint32_t o = R[A0], x = R[A1], top = r32(o + TOP), how = x >> 22 & 3;
    int32_t wide = i32(o + O_SIZE);
    w32(o + 0xEC, (x & 0x7F) << 8);
    w32(o + 0xE8, r32(r32(o + 0xC) + 0x24) + (x >> 5 & 0x7FC));
    w32(top, (x >> 16 & 0x3F) << 24 | r32(G_TIME));
    w32(o + TOP, top + 4);
    if (how == 2 || (how == 0 && wide < 0) || (how == 1 && wide > 0)) w32(o + O_SIZE, (uint32_t)-wide);
    R[V0] = R[A2] & 4 ? (uint32_t)GO_ON : 0;
    SPARE(COMPILED);
    return 1;
}

/* Aims: the place at the second operand (x, y, z), seen from the origin, gives where to turn (the angle across, into the
 * word at +4 of the first operand's place), how far up (a quarter turn less the angle of the height against the flat
 * distance, +0) and 0 (+8) (USA 800389C8). The distance is worked in 256ths. */
int script_aim(void)
{
    uint32_t o = R[A0], w = R[A1], dest = take_operand(o, w >> 12 & 0xFFF), src = take_operand(o, w & 0xFFF), x = r32(src), z = r32(src + 8), len;
    int32_t across = (int32_t)(x & 0x80000000u ? 0u - x : x) >> 8, ahead = (int32_t)(z & 0x80000000u ? 0u - z : z) >> 8;
    w32(dest + 4, (uint32_t)angle_of((int32_t)x, (int32_t)z));
    len = root_of((uint32_t)across * (uint32_t)across + (uint32_t)ahead * (uint32_t)ahead);
    R[V0] = (uint32_t)angle_of(i32(src + 4), (int32_t)(len << 8));
    w32(dest, 0x400u - R[V0]);
    w32(dest + 8, 0);
    SPARE(COMPILED);
    return 1;
}
