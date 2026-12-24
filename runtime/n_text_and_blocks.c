/* Writing a line of text into a list of lines, and moving a picture between memory and video memory (USA 800185C8,
 * 800186D8, 80018820). Names and meanings are guesses from what each reads and writes. */
#include "parts.h"
#include "n_object.h"

/* The character a text is written with in place of one the game's font draws differently. */
static uint32_t character_for(uint32_t c)
{
    if (c < 0x20) c = 0x20;
    if (c == 0x7B) c = 0x28;
    if (c == 0x7D) c = 0x29;
    if (c == 0x7E) c = 0x7B;
    if (c == 0x25) c = 0x7D;
    if (c == 0x26) c = 0x5F;
    return c;
}

/* A record keeps its lines of text from +0xC on, one after the other, each ended by a 0 byte. Line number (a1 >> 8) is
 * found, and a3 characters of the text at a2 are written there, those under 0x20 as spaces and five of the signs
 * changed to the ones the font keeps in their places; when the text ends first the rest is filled with spaces. It
 * does not put in a 0 byte (USA 800185C8). Answers the place of the last character written less 0xC. */
int text_line_written(void)
{
    uint32_t base = R[A0] + 0xCu, at = 0, n = R[A3], i = 0, c, v0 = R[V0];
    int32_t lines = (int32_t)R[A1] >> 8, k;

    if (lines > 0) {
        for (k = 0; k < lines; k++) {
            while (mem_r8(base + at) != 0) at++;
            at++;
        }
        v0 = 0;
    }
    if (n != 0) {
        while (n != 0 && (c = mem_r8(R[A2] + i)) != 0) { mem_w8(base + at + i, character_for(c)); n--; i++; }
        while (n != 0) { mem_w8(base + at + i, 0x20); n--; i++; }
        v0 = R[A0] + at + i - 1u;
    }
    R[V0] = v0;
    SPARE(COMPILED);
    return 1;
}

/* Moves a rectangle of video memory (a1: the rectangle, its width and height at +4 and +6) to or from memory a3, by the
 * game's two library calls (8004C8AC puts it in, 8004C90C takes it out, 8004C600 waits for the drawing to end). When the
 * memory is not on a multiple of 16 the rectangle goes by a buffer, a2, which the bytes are copied to or from. a0 is 1 to
 * put in. The word on the stack says "do not wait" (USA 800186D8). */
uint32_t video_block_moved(uint32_t pc)
{
    uint32_t n, i;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S0] = R[A1];
        R[S2] = R[A2];
        R[S1] = R[A3];
        R[S3] = r32(R[SP] + 0x38u);
        if (R[A0] == 1) {
            if (R[S1] & 0xF) {
                n = (uint32_t)(i16(R[S0] + 4u) * i16(R[S0] + 6u)) << 1;
                for (i = 0; i < n; i++) mem_w8(R[S2] + i, mem_r8(R[S1] + i));
                R[A0] = R[S0]; R[A1] = R[S2];
                DEAD(NO_V0);
                CALL(8004C8AC, 2, 80018764);
                goto wait;
            }
            R[A0] = R[S0]; R[A1] = R[S1];
            DEAD(NO_V0);
            CALL(8004C8AC, 2, 80018778);
            goto maybe_wait;
        }
        if (R[S1] & 0xF) {
            R[A0] = R[S0]; R[A1] = R[S2];
            DEAD(NO_V0);
            CALL(8004C90C, 2, 80018794);
            R[A0] = 0;
            DEAD(NO_V0);
            CALL(8004C600, 1, 8001879C);
            n = (uint32_t)(i16(R[S0] + 4u) * i16(R[S0] + 6u)) << 1;
            for (i = 0; i < n; i++) mem_w8(R[S1] + i, mem_r8(R[S2] + i));
            goto out;
        }
        R[A0] = R[S0]; R[A1] = R[S1];
        DEAD(NO_V0);
        CALL(8004C90C, 2, 800187F4);
    maybe_wait:
        if (R[S3] != 0) goto out;
    wait:
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(8004C600, 1, 80018804);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}

/* Moves a sprite's picture, or two, between memory and video memory: first the one a2's number names in sheet a1 (the
 * rectangle by sprite_rectangle, mode 2) with the memory of a3, then another from the stack's first word with mode 1; both
 * through video_block_moved with an aligned buffer of the frame's own and the last argument. Answers that argument
 * (USA 80018820). */
uint32_t video_blocks_moved(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x150, 0x130, 7);
        R[S5] = R[A0];
        R[S3] = R[A1];
        R[S4] = R[A2];
        R[S2] = R[A3];
        R[S6] = r32(R[SP] + 0x160u);
        R[S0] = r32(R[SP] + 0x164u);
        R[S1] = (R[SP] + 0x2Fu) & ~0xFu;
        if (R[S2] != 0) {
            R[A0] = 2; R[A1] = R[S3]; R[A2] = R[S4]; R[A3] = R[SP] + 0x18u;
            DEAD(NO_V0);
            CALL(8001832C, 4, 80018878);
            w32(R[SP] + 0x10u, R[S0]);
            R[A0] = R[S5]; R[A1] = R[SP] + 0x18u; R[A2] = R[S1]; R[A3] = R[S2];
            DEAD(NO_V0);
            CALL(800186D8, 4, 80018890);
        }
        if (R[S6] != 0) {
            R[A0] = 1; R[A1] = R[S3]; R[A2] = R[S4]; R[A3] = R[SP] + 0x18u;
            DEAD(NO_V0);
            CALL(8001832C, 4, 800188A8);
            w32(R[SP] + 0x10u, R[S0]);
            R[A0] = R[S5]; R[A1] = R[SP] + 0x18u; R[A2] = R[S1]; R[A3] = R[S6];
            DEAD(NO_V0);
            CALL(800186D8, 4, 800188C0);
        }
        R[V0] = R[S0];
        SPARE(COMPILED);
        return frame_out(0x150, 0x130, 7);
    default:
        return leave_it(pc);
    }
}
