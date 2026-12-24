/* Whether an object (a0) is a better candidate than the one a query (a1) holds so far (USA 80019ACC). Names and meanings
 * are guesses from what it reads and writes.
 *
 * The query: +0 which kinds of object are wanted (a bit each, by the byte at +5 of the object's kind record), +4 the object
 * asked from, +8 and +0xC the best so far and its distance, +0x10 what is asked (0xFF: nothing particular). The test
 * reads a halfword of a table the object's kind has (+0x1C) and a word of another (+0x20); the answer is always 0, what
 * it finds is left in the query. */
#include "parts.h"
#include "n_object.h"

uint32_t candidate_considered(uint32_t pc)
{
    uint32_t v, other, ask, word, flags;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x18, 4);
        R[S2] = R[A1];
        other = r32(R[S2] + 4);
        R[S1] = R[A0];
        if (R[S1] == other) goto zero;
        v = r32(r32(r32(R[S1] + 0xC) + 0x10) + 4);
        if (!((1u << (((int32_t)v >> 8) & 31)) & r32(R[S2]))) goto zero;
        R[A0] = R[S1] + 0x60; R[A1] = other + 0x60;
        DEAD(NO_V0);
        CALL(80031A54, 2, 80019B2C);
        R[S3] = R[V0];
        if (!((int32_t)R[S3] < i32(R[S2] + 0xC))) goto zero;
        ask = r32(R[S2] + 0x10);
        if (ask == 0xFF) goto neither;
        R[S0] = mem_r16(r32(r32(R[S1] + 0xC) + 0x1C) + (((int32_t)ask >> 8) << 1));
        if (R[S0] == 0xFF) {
            if (ask == 0x300) {
                if (r32(R[S1] + 0x108) - 2u >= 3u && !(r32(R[S1] + 0xB0) & 2)) goto neither;
            }
            v = r32(R[S2] + 0x10);
            if (v == 0xA00 && !(r32(R[S1] + 0x100) & 0x200)) goto neither;
            if (v != 0x1D00) goto zero;
            if (!(r32(R[S1] + 0x100) & 0x800000)) goto neither;
            goto zero;
        }
        if (!(R[S0] & 0x8000)) {
            word = r32(r32(r32(R[S1] + 0xC) + 0x20) + (R[S0] << 4));
            flags = r32(R[S1] + 0xB0);
            if ((r32(R[S1] + 0x108) - 2u < 3u ? (flags | 0x402) & word : flags & word) != 0) goto zero;
            goto record;
        }
        if (r32(R[S2] + 0x10) != 0xF00) goto record;
        R[A0] = R[S1]; R[A1] = R[S0]; R[A2] = 1; R[A3] = R[SP] + 0x10;
        w32(R[SP] + 0x10, 0x100);
        w32(R[S1] + 0x5C, r32(R[S2] + 4));
        DEAD(NO_V0);
        CALL(8001E42C, 4, 80019C68);
        if (r32(r32(R[S2] + 4) + 0xD8) == 0) goto zero;
        goto record;
    neither:
        R[S0] = 0xFE;
    record:
        if (R[S0] != 0xFF) { w32(R[S2] + 8, R[S1]); w32(R[S2] + 0xC, R[S3]); }
    zero:
        R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x30, 0x18, 4);
    default:
        return leave_it(pc);
    }
}
