/* Called for every object before it is drawn (USA 8001CA68). First a small timed state (+0x108, started
 * at the frame kept at +0x10C, counted by the word at 80068EEC) ends by itself: state 6 after 16 frames,
 * 7 after 16 or at once when bit 0 of +0xA8 is set (both then mark the object with bit 0x80 of +0xAC), 4
 * after 61, 3 after 451, 5 after 601 or at once when bit 0x2000000 of +0x100 is set. States 2, 3 and 5
 * also set a scale of 0x3C on all three axes and a turn of a quarter times a counter of the game; any
 * state but 1 to 7 clears that turn. Then, unless the object has no picture or a picture of kind 4, the
 * rotation it is drawn with (+0x26 and the three halfwords from +0x3A) is copied from the set at +0x22,
 * or from the one at +0x20 if its first halfword is not 0, or from the one at +0x24 if that one's is not. */
#include "parts.h"

enum { CLOCK = 0x80068EEC, COUNTER = 0x80069034 };

static void copy_angles(uint32_t o, uint32_t from)
{
    int i;
    for (i = 0; i < 4; i++) mem_w8(o + 0x3A + i, mem_r8(from + i));
    mem_w16(o + 0x3E, mem_r16(from + 4));
}

int pose_for_drawing(void)
{
    uint32_t o = cpu.r[A0], state = mem_r32(o + 0x108), v1 = state - 1, gone = mem_r32(CLOCK) - mem_r32(o + 0x10C), pic;
    int scale = 0;

    switch (state) {
    case 1: v1 = 0x800103C4; break; /* the original's jump table: v1 is left pointing into it */
    case 6: case 7:
        v1 = mem_r32(o + 0x10C);
        if (gone < PAL(0x10, 0xD) && (state == 6 || !(mem_r32(o + 0xA8) & 1))) break;
        mem_w32(o + 0x108, 0);
        mem_w32(o + 0xAC, mem_r32(o + 0xAC) | 0x80);
        break;
    case 4:
        v1 = mem_r32(o + 0x10C);
        if (gone >= PAL(0x3D, 0x33)) mem_w32(o + 0x108, 0);
        break;
    case 3:
        if (gone >= PAL(0x1C3, 0x178)) mem_w32(o + 0x108, 0);
        scale = 1;
        break;
    case 5:
        if (gone >= PAL(0x259, 0x1F5) || mem_r32(o + 0x100) & 0x2000000) mem_w32(o + 0x108, 0);
        scale = 1;
        break;
    case 2: scale = 1; break;
    default: mem_w16(o + 0x24, 0);
    }
    if (scale) {
        int32_t c = (int32_t)mem_r32(COUNTER);
        v1 = (uint32_t)c;
        mem_w16(o + 0x34, 0x3C); mem_w16(o + 0x36, 0x3C); mem_w16(o + 0x38, 0x3C);
        mem_w16(o + 0x24, (uint32_t)(c % 4) << 10);
    }
    pic = mem_r32(o + 0xE8);
    if (pic) {
        v1 = mem_r8(pic);
        if (v1 != 4) {
            mem_w16(o + 0x26, mem_r16(o + 0x22));
            copy_angles(o, o + 0x2E);
            if (mem_r16(o + 0x20)) { mem_w16(o + 0x26, mem_r16(o + 0x20)); copy_angles(o, o + 0x28); }
            if (mem_r16(o + 0x24)) { mem_w16(o + 0x26, mem_r16(o + 0x24)); copy_angles(o, o + 0x34); }
        }
    }
    cpu.r[V0] = 0xFFFFFF01; cpu.r[V1] = v1;
    return 1;
}
