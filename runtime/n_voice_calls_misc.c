/* A few small functions that ask the sound library and the entry finder (USA 80033760, 8003505C, 800351EC, 80035224,
 * 8003529C). Names are guesses from what each reads and writes. */
#include "parts.h"
#include "n_object.h"

/* An entry asked for by name (a1 points at a word: a name, or a pointer to one): the game's 80015414 is asked about it
 * and its answer kept at +0x14 of the record a0 (and the word at +0xC); the record's flags (bits 15 to 17, with bits
 * 18 and 19 in the answer's place) are cleared and set by what the finder (800142B4) says of the name. Answers 0, a
 * number made from the finder's pointer, or -0xE when it is neither a pointer nor 0 (USA 80033760). */
uint32_t entry_link_found(uint32_t pc)
{
    uint32_t a0, v0, mask = 0xFFFC7FFFu;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A1]; R[S0] = R[A0];
        a0 = r32(R[S1]);
        if (!(a0 & 1)) a0 = r32(a0 + 4);
        R[A0] = a0;
        DEAD(NO_V0);
        CALL(80015414, 1, 80033798);
        v0 = R[V0];
        w32(R[S0], r32(R[S0]) & mask);
        w32(R[S0] + 0x14, v0);
        w32(R[S0] + 0xC, r32(R[S1]));
        if (v0) {
            w32(R[S0], (r32(R[S0]) & mask) | 0x50000u);
            R[V0] = 0;
            goto out;
        }
        R[A0] = R[S1]; R[A1] = 0; R[A2] = 1;
        DEAD(NO_V0);
        CALL(800142B4, 3, 800337E8);
        a0 = R[V0];
        if (a0 != 0) {
            if (!((int32_t)a0 < -0xFE)) { R[V0] = (uint32_t)-0xE; goto out; }
            if ((a0 & 0xC0000002u) == 0xC0000002u) { R[V0] = (a0 & 0x3FFFFFFDu) >> 2; goto out; }
        }
        w32(R[S0], (r32(R[S0]) & mask) | 0x48000u);
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Sets the game's word at gp + 0x2A0 to 1 if it was 0; answers 1 (USA 8003505C). */
int voice_flag_raised(void)
{
    if (!r32(R[GP] + 0x2A0u)) w32(R[GP] + 0x2A0u, 1);
    R[V0] = 1;
    SPARE(COMPILED);
    return 1;
}

/* When gp + 0x190 is set: clears that voice's word (the half at gp + 0x2A6 asked of 8003529C with 1) and asks the library
 * (8005321C), then forgets it (USA 800351EC). */
uint32_t voice_stopped(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        if (r32(R[GP] + 0x190u)) {
            R[A0] = (uint32_t)i16(R[GP] + 0x2A6u); R[A1] = 1;
            DEAD(NO_V0);
            CALL(8003529C, 2, 80035208);
            DEAD(NO_V0);
            CALL(8005321C, 0, 80035210);
            w32(R[GP] + 0x190u, 0);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A voice's record (a0: +0 the half a2, +4 -1, +0x10 and +0x12 the two halves taken from a1 and gp + 0x290, as a mono
 * sound has them) is told to the library (80056DAC with the voice at gp + 0x2A6, a2 and the two halves) (USA 80035224). */
uint32_t voice_set_up(uint32_t pc)
{
    uint32_t v1, v0;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        v1 = R[A0];
        if ((int16_t)mem_r16(R[GP] + 0x284u) < 2 || R[A2] != 1) {
            mem_w16(v1 + 0x10, (uint32_t)((int32_t)R[A1] >> 16) & 0xFFFF);
            mem_w16(v1 + 0x12, R[A1] & 0xFFFF);
        } else {
            v0 = mem_r16(R[GP] + 0x290u);
            mem_w16(v1 + 0x12, v0);
            mem_w16(v1 + 0x10, v0);
        }
        R[A0] = (uint32_t)i16(R[GP] + 0x2A6u);
        R[A1] = (uint32_t)((int32_t)(R[A2] << 16) >> 16);
        mem_w16(v1, R[A2] & 0xFFFF);
        R[A2] = (uint32_t)i16(v1 + 0x10);
        R[A3] = (uint32_t)i16(v1 + 0x12);
        w32(v1 + 4, 0xFFFFFFFFu);
        DEAD(NO_V0);
        CALL(80056DAC, 4, 8003528C);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A voice (a0, a half) is told to the library (80052DD4) unless it is -1 and, when a1 is set and the voice at gp + 0x2A4
 * is not -1, that one too (8005AA68) (USA 8003529C). */
uint32_t voice_cleared(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A1];
        R[A0] = (uint32_t)(int32_t)(int16_t)R[A0];
        R[S0] = 0xFFFFFFFFu;
        if (R[A0] != R[S0]) {
            DEAD(NO_V0);
            CALL(80052DD4, 1, 800352C8);
        }
        if (R[S1]) {
            R[A0] = (uint32_t)i16(R[GP] + 0x2A4u);
            if (R[A0] != R[S0]) {
                DEAD(NO_V0);
                CALL(8005AA68, 1, 800352E8);
            }
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}
