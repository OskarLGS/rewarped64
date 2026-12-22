/* object_frame (8001B0BC): brings up to date, in an object's second record (pointed to at 0x08), what its
 * animation shows now. The object's animation (0xE8) is of a kind told by its first byte; for the kind with
 * frames (1) the record gets the animation's entry (0x28), the two frames to blend (0x20, 0x24, through
 * animation_frames), the frame number (0x2C) and the entry of the frame's model (0x28 again); for the hero
 * only, also its box: the frame's two corners, each coordinate shifted down by 8, times the hero's scale
 * (second argument, taken without its sign and given its sign back after), shifted down by 4 (0x30-0x44).
 * Other kinds leave -14 there, or 0 when the entry does not resolve to an address.
 *
 * The entries are found with find_entry; when any of them would have to be left to the original (a name not
 * looked up yet, a page not loaded), so is this whole call, and ours touches nothing: they are all looked
 * at first. v0, v1, hi and lo as the original leaves them, by the path taken. */
#include "parts.h"

int entry_address(uint32_t ref, uint32_t flags, uint32_t keep, uint32_t *at);
int animation_frames(void);

int object_frame(void)
{
    uint32_t o = cpu.r[A0], scale = cpu.r[A1], pd = mem_r32(o + 8), anim = mem_r32(o + 0xE8), kind = 0, ref, mask, r = 0, r2, frame, i, a, s, v = 0;
    int32_t box[6];
    int64_t x;

    if (anim) {
        kind = mem_r8(anim);
        if (kind != 4) {
            ref = kind == 1 ? anim + 0x10 : anim + 4;
            mask = ref & 0xFF800003u;
            if (mask != 0x80000000u) { mem_w32(pd + 0x28, 0); cpu.r[V0] = mask; cpu.r[V1] = 0x80000000u; return 1; }
            if (!entry_address(ref, 1, 0, &r)) return 0;
            if ((int32_t)r >= -0xFE) { mem_w32(pd + 0x28, 0); cpu.r[V0] = cpu.r[V1] = mem_r32(o + 8); return 1; }
        }
        if (kind == 1 && (!entry_address(anim + 0x10, 1, 0, &v) || !entry_address(anim + 0xC, 1, 0, &v))) return 0;
    }
    mem_w32(pd + 0x28, 0);
    if (!anim) { cpu.r[V0] = pd; return 1; }
    if (kind != 4) mem_w32(mem_r32(o + 8) + 0x28, r);
    if (mem_r8(mem_r32(o + 0xE8)) != 1) { mem_w32(mem_r32(o + 8) + 0x28, (uint32_t)-14); cpu.r[V0] = (uint32_t)-14; cpu.r[V1] = mem_r32(o + 8); return 1; }

    pd = mem_r32(o + 8);
    cpu.r[A0] = o; cpu.r[A1] = pd + 0x20; cpu.r[A2] = pd + 0x24;
    animation_frames();
    frame = cpu.r[V0];
    mem_w32(mem_r32(o + 8) + 0x2C, frame);
    s = mem_r32(mem_r32(o + 8) + 0x20);
    entry_address(anim + 0xC, 1, 0, &r2);
    pd = mem_r32(o + 8);
    mem_w32(pd + 0x28, r2);
    cpu.r[V1] = pd;
    if (o != mem_r32(0x80060A90u)) { cpu.r[V0] = r2; return 1; }

    a = mem_r32(scale);
    if ((int32_t)a < 0) mem_w32(scale, (uint32_t)-a);
    for (i = 0; i < 6; i++) box[i] = (int32_t)(mem_r32(s + 0x20 + (i % 3) * 4) + mem_r32(s + 0x2C + i * 4));
    for (i = 0; i < 6; i++) {
        x = (int64_t)(box[i] >> 8) * (int32_t)mem_r32(scale + (i % 3) * 4);
        cpu.lo = (uint32_t)x; cpu.hi = (uint32_t)(x >> 32);
        v = (uint32_t)((int32_t)cpu.lo >> 4);
        mem_w32(mem_r32(o + 8) + 0x30 + i * 4, v);
    }
    mem_w32(scale, a);
    cpu.r[V0] = v;
    cpu.r[V1] = mem_r32(o + 8);
    return 1;
}
