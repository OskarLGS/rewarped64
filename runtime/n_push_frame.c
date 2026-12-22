/* push_frame (8001D588): a call in an object's script. Every object carries its own stack, with its top and
 * the current frame kept in the object (at 0xBC and 0xC4). This pushes a word (third argument), then the
 * object's place to go on from (0xC0), then a word that remembers where the old frame was and where the
 * arguments begin (the second argument is how many words of arguments are already on the stack), both as
 * distances from the start of the stack, the frame's in the upper half; the new frame starts where the
 * first word went. Answers -255 in v0 (the script interpreter reads it as "go on"); v1 is the remembering
 * word, as the original leaves it. */
#include "parts.h"

int push_frame(void)
{
    uint32_t o = cpu.r[A0], top = mem_r32(o + 0xBC), frame = mem_r32(o + 0xC4);
    uint32_t back = ((top - (cpu.r[A1] << 2) - 0x40 - o)) | ((frame - 0x40 - o) << 16);

    mem_w32(o + 0xC4, top);
    mem_w32(top, cpu.r[A2]);
    mem_w32(top + 4, mem_r32(o + 0xC0));
    mem_w32(top + 8, back);
    mem_w32(o + 0xBC, top + 12);
    cpu.r[V0] = (uint32_t)-0xFF;
    cpu.r[V1] = back;
    return 1;
}
