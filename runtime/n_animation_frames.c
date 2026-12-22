/* animation_frames (8001B524): the frames of an object's animation to draw now. The object (first argument)
 * points at its animation (at 0xE8), whose entry holds a table of frames, and keeps where it is in it (0xEC,
 * in 256ths of a frame). Some animations store every second frame only (a flag in the animation). With one
 * place to write to, it writes the frame's address there; with two, the two frames to blend between: the
 * same one twice, or, in an animation of every second frame at an odd position, the stored frames on either
 * side (unless that runs past the end). Answers the whole frame number. The entry is found with find_entry,
 * and when that has to be left to the original, so is this (nothing touched). v1 as the original leaves it. */
#include "parts.h"

int entry_address(uint32_t ref, uint32_t flags, uint32_t keep, uint32_t *at);

int animation_frames(void)
{
    uint32_t o = cpu.r[A0], out = cpu.r[A1], out2 = cpu.r[A2], anim = mem_r32(o + 0xE8), e, frame, halves, k, v;

    if (!entry_address(anim + 0x10, 1, 0, &e)) return 0;
    halves = mem_r32(anim + 4) & 1;
    frame = mem_r32(o + 0xEC) >> 8;
    cpu.r[V0] = frame;
    if (!out2) {
        v = mem_r32(e + (halves ? frame >> 1 : frame) * 4 + 0x10);
        mem_w32(out, v);
        cpu.r[V1] = v;
        return 1;
    }
    if (!halves) { cpu.r[V1] = mem_r32(o + 0xEC); k = frame; }
    else if ((frame & 1) && frame + 1 < mem_r16(anim + 2)) {
        k = frame >> 1;
        mem_w32(out, mem_r32(e + k * 4 + 0x10));
        mem_w32(out2, mem_r32(e + (k + 1) * 4 + 0x10));
        cpu.r[V1] = k + 1;
        return 1;
    } else k = cpu.r[V1] = (frame + 1) >> 1;
    v = mem_r32(e + k * 4 + 0x10);
    mem_w32(out, v);
    mem_w32(out2, v);
    return 1;
}
