/* object_frame (8001B0BC): brings up to date, in an object's second record (pointed to at 0x08), what its
 * animation shows now. The object's animation (0xE8) is of a kind told by its first byte; for the kind with
 * frames (1) the record gets the animation's entry (0x28), the two frames to blend (0x20, 0x24, through
 * animation_frames), the frame number (0x2C) and the entry of the frame's model (0x28 again); for the hero
 * only, also its box: the frame's two corners, each coordinate shifted down by 8, times the hero's scale
 * (second argument, taken without its sign and given its sign back after), shifted down by 4 (0x30-0x44).
 * Other kinds leave -14 there, or 0 when the entry does not resolve to an address.
 *
 * The entries are found with find_entry, and are nearly always in memory: they are all looked at first, and then it is
 * done at once (object_frame_now, which n_movement.c calls too). When one is not (its name not looked up yet, its page
 * not loaded), nothing has been touched, and it is done step by step with the game's calls, as the original. */
#include "parts.h"
#include "n_object.h"

int entry_address(uint32_t ref, uint32_t flags, uint32_t keep, uint32_t *at);
int frames_at_once(uint32_t o, uint32_t out, uint32_t out2, uint32_t *frame); /* n_animation_frames.c */

#define SHOWN(o) (r32((o) + O_RECORD) + 0x28)

/* Where the reference to its entry is, for the kinds that have one. */
static uint32_t reference(uint32_t anim) { return mem_r8(anim) == 1 ? anim + 0x10 : anim + 4; }
static int in_memory(uint32_t ref) { return (ref & 0xFF800003u) == 0x80000000u; }
#define AN_ADDRESS(v) ((int32_t)(v) < -0xFE)

/* The box of the hero, from the frame s. */
static void box_of_hero(uint32_t o, uint32_t s, uint32_t scale)
{
    uint32_t i, a = r32(scale);
    int32_t box[6];
    if ((int32_t)a < 0) w32(scale, 0 - a);
    s = or_low(s);
    for (i = 0; i < 6; i++) box[i] = (int32_t)(r32(s + 0x20 + (i % 3) * 4) + r32(s + 0x2C + i * 4));
    for (i = 0; i < 6; i++) w32(r32(o + O_RECORD) + 0x30 + i * 4, (uint32_t)((int32_t)((uint32_t)(box[i] >> 8) * r32(scale + (i % 3) * 4)) >> 4));
    w32(scale, a);
}

int object_frame_now(void)
{
    uint32_t o = R[A0], scale = R[A1], anim = r32(o + O_ANIM), pd = r32(o + O_RECORD), kind, ref, r = 0, model, frame, v;

    SPARE(COMPILED | NO_V0);
    if (!anim) { w32(pd + 0x28, 0); return 1; }
    kind = mem_r8(anim);
    if (kind != 4) {
        ref = reference(anim);
        if (!in_memory(ref)) { w32(pd + 0x28, 0); return 1; }
        if (!entry_address(ref, 1, 0, &r)) return 0;
        if (!AN_ADDRESS(r)) { w32(pd + 0x28, 0); return 1; }
    }
    if (kind != 1) { w32(pd + 0x28, (uint32_t)-14); return 1; }
    if (!entry_address(anim + 0x10, 1, 0, &v) || !entry_address(anim + 0xC, 1, 0, &model)) return 0;
    frames_at_once(o, pd + 0x20, pd + 0x24, &frame);
    w32(pd + 0x2C, frame);
    w32(pd + 0x28, model);
    if (o == r32(HERO)) box_of_hero(o, r32(pd + 0x20), scale);
    return 1;
}

uint32_t object_frame(uint32_t pc)
{
    uint32_t anim;
    switch (pc) {
    case 0:
        if (object_frame_now()) return R[RA];
        frame_in(0x38, 0x28, 3);
        R[S1] = R[A0]; R[S2] = R[A1];
        R[S0] = r32(R[S1] + O_ANIM);
        w32(SHOWN(R[S1]), 0);
        if (mem_r8(R[S0]) != 4) {
            R[A0] = reference(R[S0]); R[A1] = 1; R[A2] = 0;
            DEAD(NO_V0);
            CALL(800142B4, 3, 8001B124);
            w32(SHOWN(R[S1]), R[V0]);
            if (!AN_ADDRESS(R[V0])) { w32(SHOWN(R[S1]), 0); goto done; }
        }
        if (mem_r8(r32(R[S1] + O_ANIM)) != 1) { w32(SHOWN(R[S1]), (uint32_t)-14); goto done; }
        R[A0] = R[S1]; R[A1] = r32(R[S1] + O_RECORD) + 0x20; R[A2] = R[A1] + 4;
        DEAD(NO_V0);
        CALL(8001B524, 3, 8001B174);
        anim = R[S0];
        w32(r32(R[S1] + O_RECORD) + 0x2C, R[V0]);
        R[S0] = r32(r32(R[S1] + O_RECORD) + 0x20);
        R[A0] = anim + 0xC; R[A1] = 1; R[A2] = 0;
        DEAD(NO_V0);
        CALL(800142B4, 3, 8001B198);
        w32(SHOWN(R[S1]), R[V0]);
        if (R[S1] == r32(HERO)) box_of_hero(R[S1], R[S0], R[S2]);
    done:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x38, 0x28, 3);
    default:
        return leave_it(pc);
    }
}
