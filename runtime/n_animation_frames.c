/* animation_frames (8001B524): the frames of an object's animation to draw now. The object (first argument)
 * points at its animation (at 0xE8), whose entry holds a table of frames, and keeps where it is in it (0xEC,
 * in 256ths of a frame). Some animations store every second frame only (a flag in the animation). With one
 * place to write to, it writes the frame's address there; with two, the two frames to blend between: the
 * same one twice, or, in an animation of every second frame at an odd position, the stored frames on either
 * side (unless that runs past the end). Answers the whole frame number. The entry is found with find_entry:
 * here at once when it is in memory, which is nearly always, and by a call when it is not. */
#include "parts.h"
#include "n_object.h"

enum { O_FRAME = 0xEC };

int entry_address(uint32_t ref, uint32_t flags, uint32_t keep, uint32_t *at);

/* With its table e. Answers the frame's number. */
static uint32_t frames_from(uint32_t e, uint32_t o, uint32_t anim, uint32_t out, uint32_t out2)
{
    uint32_t halves = r32(anim + 4) & 1, frame = r32(o + O_FRAME) >> 8, k = frame, v;

    e += 0x10;
    if (halves) {
        k = frame >> 1;
        if (out2 && (frame & 1)) {
            if (frame + 1 < mem_r16(anim + 2)) {
                w32(out, r32(or_low(e + k * 4)));
                w32(out2, r32(or_low(e + (k + 1) * 4)));
                return frame;
            }
            k++;
        }
    }
    v = r32(or_low(e + k * 4));
    w32(out, v);
    if (out2) w32(out2, v);
    return frame;
}

/* For n_object_frame.c: 0 when the entry is not in memory, and nothing touched. */
int frames_at_once(uint32_t o, uint32_t out, uint32_t out2, uint32_t *frame)
{
    uint32_t e, anim = r32(o + O_ANIM);
    if (!entry_address(anim + 0x10, 1, 0, &e)) return 0;
    *frame = frames_from(e, o, anim, out, out2);
    return 1;
}

uint32_t animation_frames(uint32_t pc)
{
    switch (pc) {
    case 0:
        SPARE(COMPILED);
        if (frames_at_once(R[A0], R[A1], R[A2], &R[V0])) return R[RA];
        frame_in(0x28, 0x10, 4);
        R[S0] = R[A0]; R[S3] = R[A1]; R[S2] = R[A2];
        R[S1] = r32(R[S0] + O_ANIM);
        R[A0] = R[S1] + 0x10; R[A1] = 1; R[A2] = 0;
        DEAD(NO_V0);
        CALL(800142B4, 3, 8001B55C);
        R[V0] = frames_from(R[V0], R[S0], R[S1], R[S3], R[S2]);
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}
