/* Looking up the picture of a sprite once (USA 80019090). A sprite's record keeps, in its top six bits at +6, which of the
 * references in the table a1 points to is its picture, and a bit (0x200) that says the lookup was done. The first time, the
 * game's entry finder (800142B4) is asked for it, and its answer, a small word of flags, is spread over the record's
 * halfword at +2, its halfword at +6 and the top bits of the bytes at +1, +5, +9 and +0xB. Always answers the entry's
 * address, as the first word of the picture's record. Written in parts because the finder may call the game's loader. */
#include "parts.h"
#include "n_object.h"

uint32_t reference_release(uint32_t at, uint32_t n); /* n_page_slots.c */

uint32_t sprite_picture_lookup(uint32_t pc)
{
    uint32_t o, v, e, top, ref;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S0] = R[A0];
        v = mem_r16(R[S0] + 6u);
        R[S1] = v >> 10;
        R[S2] = R[A1];
        if (v & 0x200u) goto done;
        ref = R[S2] + (R[S1] << 2);
        v = reference_release(ref, 0);
        if (v == 0) goto done;
        R[A0] = v; R[A1] = 3; R[A2] = 0;
        DEAD(NO_V0);
        CALL(800142B4, 3, 800190E4);
        o = R[S0];
        e = R[V0];
        top = e & 0x80u;
        mem_w16(o + 6u, (mem_r16(o + 6u) & 0xFFE3u) | (e & 0x1Cu) | 0x200u);
        mem_w16(o + 2u, (mem_r16(o + 2u) & 0x9FCFu) | ((e >> 4) & 0x6030u));
        mem_w8(o + 1u, (mem_r8(o + 1u) & 0x7Fu) | top);
        mem_w8(o + 5u, (mem_r8(o + 5u) & 0x7Fu) | top);
        mem_w8(o + 9u, (mem_r8(o + 9u) & 0x7Fu) | top);
        mem_w8(o + 0xBu, (mem_r8(o + 0xBu) & 0x7Fu) | top);
    done:
        R[V0] = r32(r32(R[S2] + (R[S1] << 2)));
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}
