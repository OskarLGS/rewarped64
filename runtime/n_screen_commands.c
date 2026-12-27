/* Commands for the graphics chip that cover the screen or part of it: a small rectangle, the diamond and the whole-screen
 * cover, the clear and cover that start a scene, and the fade (USA 80016CE4, 80017204, 8001742C, 800176A0). They write
 * into the list that the game keeps for the picture being made (the record that the word at 0x80061A84 points to: its
 * +8 is where the next command goes, its +0x201C the head of the list of commands to send) and hand each to the game's
 * library with its function that links one in (8004F244). Names and meanings are guesses from what the functions write. */
#include "parts.h"
#include "n_object.h"

enum { VARS = 0x80061A78u, LIST_AT = VARS + 0xCu, HEAD = 0x201Cu };

/* Takes room for size bytes at the end of the list's commands and answers where it starts. */
static uint32_t take(uint32_t size)
{
    uint32_t list = r32(LIST_AT), at = r32(list + 8u);
    w32(list + 8u, at + size);
    return at;
}

/* A rectangle at (a0, a1) relative to the drawing area, a2 wide and a3 high, of the colour in the caller's three stack
 * words (+0x10, +0x14, +0x18 from its stack pointer): a 16-byte command (code 3, 2 words) (USA 80016CE4). */
uint32_t rectangle_command(uint32_t pc)
{
    uint32_t cmd, list, red, green, blue;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        cmd = take(0x10u);
        red = r32(R[SP] + 0x28u); green = r32(R[SP] + 0x2Cu); blue = r32(R[SP] + 0x30u);
        mem_w8(cmd + 3u, 3);
        mem_w8(cmd + 7u, 2);
        mem_w16(cmd + 0xCu, R[A2]);
        mem_w16(cmd + 0xEu, R[A3]);
        mem_w8(cmd + 4u, red);
        mem_w8(cmd + 5u, green);
        mem_w8(cmd + 6u, blue);
        list = r32(LIST_AT);
        mem_w16(cmd + 8u, mem_r16(list + 0x2034u) + R[A0]);
        list = r32(LIST_AT);
        mem_w16(cmd + 0xAu, mem_r16(list + 0x2036u) + R[A1]);
        R[A0] = r32(LIST_AT) + 0x20u;
        R[A1] = cmd;
        DEAD(NO_V0);
        CALL(8004F244, 2, 80016D7C);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* One textured four-cornered command of 40 bytes, with the texture page the game's library works out from (2, 2, 0, 0x100)
 * and its flags set the way the library asks, linked into the list. corners are x, y for each of the four. */
static const int16_t DIAMOND[8] = { 0x100, PAL(0x3C, 0x40), 0x180, PAL(0x78, 0x80), 0x80, PAL(0x78, 0x80), 0x100, PAL(0xB4, 0xC0) };
static const int16_t FULL[8] = { 0, 0, 0x200, 0, 0, PAL(0xF0, 0x100), 0x200, PAL(0xF0, 0x100) };

static void quad_fill(uint32_t cmd, const int16_t *c)
{
    mem_w16(cmd + 8u, (uint32_t)c[0]);  mem_w16(cmd + 0xAu, (uint32_t)c[1]);
    mem_w16(cmd + 0x10u, (uint32_t)c[2]); mem_w16(cmd + 0x12u, (uint32_t)c[3]);
    mem_w16(cmd + 0x18u, (uint32_t)c[4]); mem_w16(cmd + 0x1Au, (uint32_t)c[5]);
    mem_w16(cmd + 0x20u, (uint32_t)c[6]); mem_w16(cmd + 0x22u, (uint32_t)c[7]);
    mem_w8(cmd + 0xCu, 0); mem_w8(cmd + 0xDu, 0);
    mem_w8(cmd + 0x14u, 0); mem_w8(cmd + 0x15u, 0);
    mem_w8(cmd + 0x1Cu, 0); mem_w8(cmd + 0x1Du, 0);
    mem_w8(cmd + 0x24u, 0); mem_w8(cmd + 0x25u, 0);
}

/* Covers the screen for transition number a0 (USA 80017204): from 7 to 0x1D with a darkened (colour 8) diamond in the
 * middle, from 0x1F on with the whole screen; one for 0x1E (and below 7) nothing. From 0x3F on, the game's word at
 * 0x800691FC is set to -1, bit 23 of its flags (+0x70 of the variables at 0x80068E98) cleared, and +0x208 set to 0x120.
 * Of the first branch's own such tail, nothing can be reached (it is under 0x1E). */
uint32_t screen_cover(uint32_t pc)
{
    uint32_t cmd;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S2] = R[A0];
        if (R[S2] - 7u < 0x17u) {
            R[S0] = VARS;
            cmd = R[S1] = take(0x28u);
            mem_w8(cmd + 4u, 8); mem_w8(cmd + 5u, 8); mem_w8(cmd + 6u, 8);
            R[A0] = 2; R[A1] = 2; R[A2] = 0; R[A3] = 0x100;
            DEAD(NO_V0);
            CALL(8004F1E4, 4, 80017268);
            cmd = R[S1];
            mem_w16(cmd + 0x16u, R[V0]);
            quad_fill(cmd, DIAMOND);
            R[A0] = cmd; R[A1] = 0x100;
            DEAD(NO_V0);
            CALL(8004F2F4, 1, 800172CC);
            R[A0] = R[S1]; R[A1] = 1;
            DEAD(NO_V0);
            CALL(8004F2A4, 2, 800172D8);
            R[A0] = r32(LIST_AT) + HEAD; R[A1] = R[S1];
            DEAD(NO_V0);
            CALL(8004F244, 2, 800172E8);
            goto out;
        }
        if ((int32_t)R[S2] < 0x1F) goto out;
        R[S0] = VARS;
        cmd = R[S1] = take(0x28u);
        mem_w8(cmd + 4u, 8); mem_w8(cmd + 5u, 8); mem_w8(cmd + 6u, 8);
        R[A0] = 2; R[A1] = 2; R[A2] = 0; R[A3] = 0x100;
        DEAD(NO_V0);
        CALL(8004F1E4, 4, 8001736C);
        cmd = R[S1];
        mem_w16(cmd + 0x16u, R[V0]);
        quad_fill(cmd, FULL);
        R[A0] = cmd;
        DEAD(NO_V0);
        CALL(8004F2F4, 1, 800173C0);
        R[A0] = R[S1]; R[A1] = 1;
        DEAD(NO_V0);
        CALL(8004F2A4, 2, 800173CC);
        R[A0] = r32(LIST_AT) + HEAD; R[A1] = R[S1];
        DEAD(NO_V0);
        CALL(8004F244, 2, 800173DC);
        if ((int32_t)R[S2] >= 0x3F) {
            w32(0x800691FCu, 0xFFFFFFFFu);
            w32(0x80068E98u + 0x70u, r32(0x80068E98u + 0x70u) & 0xFF7FFFFFu);
            w32(0x80068E98u + 0x208u, 0x120);
            R[V0] = 0x80068E98u;
        } else {
            R[V0] = 1;
        }
        goto done;
    out:
        R[V0] = 1;
    done:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* The start of a scene (USA 8001742C): a0 > 0 is a transition number, which is covered by screen_cover after the game's
 * 80016D8C has been given 16 and a table of eight words (a copy of the game's own, from 0x80010230, kept on the stack).
 * With a0 <= 0 a one-line rectangle at the bottom is sent to the video library (8004C8AC), the drawing waited for
 * (8004C600), a mask command (code 2, 0xE6000000) linked into the list, the whole screen covered as above, and a second
 * mask command (0xE6000001). In both cases a last 24-byte command, built from the record at +8 of the variables, goes
 * into the list through the game's 8004F314. */
uint32_t screen_clear_and_cover(uint32_t pc)
{
    uint32_t cmd, i, list;
    switch (pc) {
    case 0:
        frame_in(PAL(0x50, 0x58), 0x40, PAL(3, 4));
        R[S0] = R[A0];
        for (i = 0; i < 8; i++) w32(R[SP] + 0x20u + i * 4u, r32(0x80010230u + i * 4u));
        if ((int32_t)R[S0] > 0) {
            R[A0] = 0x10; R[A1] = R[SP] + 0x20u;
            DEAD(NO_V0);
            CALL(80016D8C, 2, 800174DC);
            R[A0] = R[S0];
            DEAD(NO_V0);
            CALL(80017204, 1, 800174E4);
            goto last;
        }
#ifdef R64_EUR
#define TWO R[S3]
        R[S2] = 0x100;
#else
#define TWO R[S2]
#endif
        R[A0] = R[SP] + 0x18u;
        mem_w16(R[SP] + 0x1Au, 0x100);
        mem_w16(R[SP] + 0x1Cu, 0x10);
        mem_w16(R[SP] + 0x18u, 0);
        mem_w16(R[SP] + 0x1Eu, 1);
        DEAD(NO_V0);
        CALL(8004C8AC, 1, 80017510);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(8004C600, 1, 80017518);
        R[S1] = VARS;
        TWO = 2;
        cmd = take(0xCu);
        mem_w8(cmd + 3u, TWO);
        w32(cmd + 4u, 0xE6000000u);
        w32(cmd + 8u, 0);
        R[A0] = r32(LIST_AT) + HEAD; R[A1] = cmd;
        DEAD(NO_V0);
        CALL(8004F244, 2, 80017554);
        R[S0] = take(0x28u);
        mem_w8(R[S0] + 4u, 0); mem_w8(R[S0] + 5u, 0); mem_w8(R[S0] + 6u, 0);
        R[A0] = 2; R[A1] = 1; R[A2] = 0; R[A3] = 0x100;
        DEAD(NO_V0);
        CALL(8004F1E4, 4, 80017584);
        mem_w16(R[S0] + 0x16u, R[V0]);
        quad_fill(R[S0], FULL);
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(8004F2F4, 1, 800175D8);
        R[A0] = R[S0]; R[A1] = 1;
        DEAD(NO_V0);
        CALL(8004F2A4, 2, 800175E4);
        R[A0] = r32(LIST_AT) + HEAD; R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(8004F244, 2, 800175F4);
        cmd = take(0xCu);
        mem_w8(cmd + 3u, TWO);
        w32(cmd + 4u, 0xE6000001u);
        w32(cmd + 8u, 0);
        R[A0] = r32(LIST_AT) + HEAD; R[A1] = cmd;
        DEAD(NO_V0);
        CALL(8004F244, 2, 80017624);
    last:
        R[S0] = VARS;
        R[S1] = take(0x18u);
        list = r32(VARS + 8u);
        mem_w16(R[SP] + 0x12u, 0);
        mem_w16(R[SP] + 0x14u, 0x200);
        mem_w16(R[SP] + 0x16u, PAL(0xF0, 0x100));
        mem_w16(R[SP] + 0x10u, mem_r16(list + 0x2034u));
        R[A0] = R[S1];
        R[A1] = R[SP] + 0x10u;
        R[A2] = (uint32_t)(int32_t)(int16_t)mem_r16(r32(LIST_AT) + 0x2034u);
        R[A3] = 0;
        DEAD(NO_V0);
        CALL(8004F314, 4, 80017678);
        R[A0] = r32(LIST_AT) + HEAD; R[A1] = R[S1];
        DEAD(NO_V0);
        CALL(8004F244, 2, 80017688);
        SPARE(COMPILED);
        return frame_out(PAL(0x50, 0x58), 0x40, PAL(3, 4));
    default:
        return leave_it(pc);
    }
}

/* A dark band over the whole picture for a fade of strength a0 (USA 800176A0), 0 for none: the tail of the list is
 * found (a chain of 24-bit offsets that ends in 0xFFFFFF), a flat four-cornered command of 24 bytes is made, its grey
 * level worked out from a table of bytes at 0x8005C000 (a0 >> 4 and the next one, mixed by the low four bits), made
 * half transparent and linked at the end of the list; a drawing-mode command (the texture page the game's library
 * gives for the transparency mode that bit 23 of the game's flags picks) is then linked after it. */
uint32_t fade_band(uint32_t pc)
{
    uint32_t amount, a, b, v, mode;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x18, 3);
        amount = R[A0];
        R[S2] = take(0xCu);
        R[S0] = take(0x18u);
        R[S1] = r32(LIST_AT) + HEAD;
        if (amount == 0) { R[V0] = r32(LIST_AT); goto out; }
        if ((r32(R[S1]) & 0xFFFFFFu) != 0xFFFFFFu) {
            do {
                R[S1] = (R[S1] & 0xFF000000u) | (r32(R[S1]) & 0xFFFFFFu);
            } while ((r32(R[S1]) & 0xFFFFFFu) != 0xFFFFFFu);
        }
        a = mem_r8(0x8005C000u + (amount >> 4));
        b = mem_r8(0x8005C000u + (amount >> 4) + 1u);
        v = ((b - a) * (amount & 0xFu)) >> 4;
        mem_w16(R[S0] + 8u, 0);
        mem_w16(R[S0] + 0x10u, 0);
        mem_w16(R[S0] + 0xAu, (uint32_t)-LEFT_ABOVE); mem_w16(R[S0] + 0xEu, (uint32_t)-LEFT_ABOVE);
        mem_w16(R[S0] + 0xCu, 0x200);
        mem_w16(R[S0] + 0x12u, PAL(0xE4, 0x100));
        mem_w16(R[S0] + 0x14u, 0x200);
        mem_w16(R[S0] + 0x16u, PAL(0xE4, 0x100));
        mem_w8(R[S0] + 4u, v + a); mem_w8(R[S0] + 5u, v + a); mem_w8(R[S0] + 6u, v + a);
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(8004F2D4, 1, 800177B4);
        R[A0] = R[S0]; R[A1] = 1;
        DEAD(NO_V0);
        CALL(8004F2A4, 2, 800177C0);
        R[A0] = R[S1]; R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(8004F244, 2, 800177CC);
        mode = (r32(0x80068E98u + 0x84u) & 0x800000u) ? 1 : 2;
        R[A0] = 0; R[A1] = mode; R[A2] = 0; R[A3] = 0;
        DEAD(NO_V0);
        CALL(8004F1E4, 4, 800177F8);
        w32(R[SP] + 0x10u, 0);
        R[A0] = R[S2]; R[A1] = 1; R[A2] = 0; R[A3] = R[V0] & 0xFFFFu;
        DEAD(NO_V0);
        CALL(8004D410, 4, 80017810);
        R[A0] = R[S1]; R[A1] = R[S2];
        DEAD(NO_V0);
        CALL(8004F244, 2, 8001781C);
    out:
        SPARE(COMPILED);
        return frame_out(0x28, 0x18, 3);
    default:
        return leave_it(pc);
    }
}
