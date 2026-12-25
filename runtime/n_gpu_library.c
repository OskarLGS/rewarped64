/* The graphics library's records for the drawing area and mode (USA 8004C194, 8004C248, 8004D410, 8004D464, 8004D65C,
 * 8004D8CC, 8004D8EC, 8004D984, 8004DA1C, 8004DA38): the record of a drawing environment (an area of the picture, an
 * offset, a texture window, and whether to clear it), and the commands for the graphics chip that put it in force,
 * each a word whose top byte is the command: 0xE1 the drawing mode, 0xE2 the texture window, 0xE3 and 0xE4 the
 * corners of the drawing area, 0xE5 its offset, 0xE6 the mask bits. A command list is linked from word 0 of a packet
 * (its top byte is how many words follow, at +3). The picture's width and height are two half words of the library at
 * 0x8005F40C and 0x8005F40E. Names and meanings are guesses from what the functions touch. */
#include "parts.h"
#include "n_object.h"

enum { WIDTH = 0x8005F40C, HEIGHT = 0x8005F40E };

/* The record of a drawing environment at a0: the area (a1, a2, a3 and the fifth argument on the stack, as x, y, width,
 * height), everything else zero (USA 8004C248; 8004C194 does the same and also sets the clear colour and the number of
 * the texture window, and asks the library whether it is in the other mode: 8004BFD4). */
int draw_area_made(void)
{
    uint32_t p = R[A0];
    mem_w16(p, R[A1]); mem_w16(p + 2, R[A2]); mem_w16(p + 4, R[A3]);
    mem_w16(p + 8, 0); mem_w16(p + 0xA, 0); mem_w16(p + 0xC, 0); mem_w16(p + 0xE, 0);
    mem_w8(p + 0x11, 0); mem_w8(p + 0x10, 0); mem_w8(p + 0x13, 0); mem_w8(p + 0x12, 0);
    mem_w16(p + 6, r32(R[SP] + 0x10));
    R[V0] = p;
    SPARE(COMPILED);
    return 1;
}

uint32_t draw_env_made(uint32_t pc)
{
    uint32_t p;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 5);
        R[S2] = r32(R[SP] + 0x38);
        R[S1] = R[A0]; R[S3] = R[A1]; R[S4] = R[A2]; R[S0] = R[A3];
        CALL(8004BFD4, 0, 8004C1C8);
        p = R[S1];
        mem_w16(p, R[S3]); mem_w16(p + 2, R[S4]); mem_w16(p + 4, R[S0]);
        mem_w16(p + 0xC, 0); mem_w16(p + 0xE, 0); mem_w16(p + 0x10, 0); mem_w16(p + 0x12, 0);
        mem_w8(p + 0x19, 0); mem_w8(p + 0x1A, 0); mem_w8(p + 0x1B, 0); mem_w8(p + 0x16, 1);
        mem_w16(p + 6, R[S2]);
        mem_w8(p + 0x17, R[V0] == 0 ? (int32_t)R[S2] < 0x101 : (int32_t)R[S2] < 0x121);
        mem_w16(p + 8, R[S3]); mem_w16(p + 0xA, R[S4]); mem_w16(p + 0x14, 0xA); mem_w8(p + 0x18, 0);
        R[V0] = p;
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 5);
    default:
        return leave_it(pc);
    }
}

/* The drawing-mode command: 0xE1000000 with bit 9 (a1: drawing on the shown area is allowed... ) and bit 10 (a0) as asked,
 * and the page bits of a2 (0x9FF) (USA 8004D8CC). */
int draw_mode_command(void)
{
    R[V0] = (R[A1] ? 0xE1000200u : 0xE1000000u) | (R[A2] & 0x9FF) | (R[A0] ? 0x400u : 0);
    SPARE(COMPILED);
    return 1;
}

/* A corner a0, a1 (each a signed half word) held within the picture, as x | y << 10 behind the command byte: 0xE3 for the
 * upper left (USA 8004D8EC), 0xE4 for the lower right (8004D984). Over the edge, the last pixel; below 0, 0. */
static uint32_t corner_command(uint32_t command, uint32_t x, uint32_t y)
{
    if ((int16_t)x < 0) x = 0;
    else if ((int32_t)(int16_t)mem_r16(WIDTH) - 1 < (int16_t)x) x = mem_r16(WIDTH) - 1;
    if ((int16_t)y < 0) y = 0;
    else if ((int32_t)(int16_t)mem_r16(HEIGHT) - 1 < (int16_t)y) y = mem_r16(HEIGHT) - 1;
    return command | (y & 0x3FF) << 10 | (x & 0x3FF);
}
int draw_area_upper_left(void) { R[V0] = corner_command(0xE3000000u, R[A0], R[A1]); SPARE(COMPILED); return 1; }
int draw_area_lower_right(void) { R[V0] = corner_command(0xE4000000u, R[A0], R[A1]); SPARE(COMPILED); return 1; }

/* The drawing offset command: 0xE5 with a0 and a1 as 11 bits each (USA 8004DA1C). */
int draw_offset_command(void)
{
    R[V0] = 0xE5000000u | (R[A0] & 0x7FF) | (R[A1] & 0x7FF) << 11;
    SPARE(COMPILED);
    return 1;
}

/* The texture window command from the record at a0 (a rectangle of bytes: x at +0, y at +2, width at +4, height at +6): in
 * units of 8, the offsets the negated width and height; 0 when there is no record (USA 8004DA38). */
int texture_window_command(void)
{
    uint32_t t = R[A0];
    if (!t) { R[V0] = 0; SPARE(COMPILED); return 1; }
    {
        uint32_t x = mem_r8(t) >> 3, y = mem_r8(t + 2) >> 3;
        uint32_t w = (uint32_t)(0 - (int32_t)(int16_t)mem_r16(t + 4)) & 0xFF, h = (uint32_t)(0 - (int32_t)(int16_t)mem_r16(t + 6)) & 0xFF;
        w >>= 3; h >>= 3;
        R[V0] = 0xE2000000u | x << 10 | y << 15 | h << 5 | w;
    }
    SPARE(COMPILED);
    return 1;
}

/* A packet a0 for the drawing mode: a1 whether the area may be drawn over (dfe), a2 whether the picture is dithered (dtd), a3 the page,
 * and the texture window on the stack; the packet has the mode command, and the window command at +8 (USA 8004D410). */
uint32_t draw_mode_packet(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0];
        R[A0] = R[A1];
        R[A1] = R[A2];
        R[S1] = r32(R[SP] + 0x30);
        R[A2] = R[A3] & 0xFFFF;
        mem_w8(R[S0] + 3, 2);
        R[V0] = 2;
        CALL(8004D8CC, 3, 8004D440);
        w32(R[S0] + 4, R[V0]);
        R[A0] = R[S1];
        CALL(8004DA38, 1, 8004D44C);
        w32(R[S0] + 8, R[V0]);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The packet that puts a drawing environment a1 in force at a0: the area (two corners), the offset, the mode with its
 * texture window, a last command 0xE6.. (the mask bits); and, when the environment says to clear (+0x18), a rectangle
 * fill of the area in the colour at +0x19: with the area moved by the offset (command 0x60), or, in the second form
 * (USA 8004D65C), as a plain fill (0x02) when its left edge and width are multiples of 64 (USA 8004D464). */
static uint32_t fill_added(uint32_t p, uint32_t e, int aligned_form)
{
    uint32_t x = mem_r16(e), y = mem_r16(e + 2), w = mem_r16(e + 4), h = mem_r16(e + 6), at = p + 7 * 4, rgb;
    w = (int16_t)w < 0 ? 0 : (int32_t)(int16_t)mem_r16(WIDTH) - 1 < (int16_t)w ? mem_r16(WIDTH) - 1u : w;
    h = (int16_t)h < 0 ? 0 : (int32_t)(int16_t)mem_r16(HEIGHT) - 1 < (int16_t)h ? mem_r16(HEIGHT) - 1u : h;
    w &= 0xFFFF; h &= 0xFFFF;
    rgb = mem_r8(e + 0x19) | mem_r8(e + 0x1A) << 8 | mem_r8(e + 0x1B) << 16;
    if (aligned_form && !(x & 0x3F) && !(w & 0x3F)) w32(at, 0x02000000u | rgb);
    else {
        x = (x - mem_r16(e + 8)) & 0xFFFF; y = (y - mem_r16(e + 0xA)) & 0xFFFF;
        w32(at, 0x60000000u | rgb);
    }
    w32(at + 4, x | y << 16);
    w32(at + 8, w | h << 16);
    return 10;
}

#define ENV_PACKET(NAME, ALIGNED, R1, R2, R3, R4, R5) \
uint32_t NAME(uint32_t pc) \
{ \
    uint32_t e, t; \
    switch (pc) { \
    case 0: \
        frame_in(0x28, 0x18, 2); \
        R[S0] = R[A1]; R[S1] = R[A0]; \
        R[A0] = (uint32_t)(int32_t)(int16_t)mem_r16(R[S0]); R[A1] = (uint32_t)(int32_t)(int16_t)mem_r16(R[S0] + 2); \
        CALL(8004D8EC, 2, R1); \
        w32(R[S1] + 4, R[V0]); \
        e = R[S0]; \
        R[A0] = (uint32_t)(int32_t)(int16_t)(mem_r16(e + 4) + mem_r16(e) - 1); \
        R[A1] = (uint32_t)(int32_t)(int16_t)(mem_r16(e + 2) + mem_r16(e + 6) - 1); \
        CALL(8004D984, 2, R2); \
        w32(R[S1] + 8, R[V0]); \
        e = R[S0]; \
        R[A0] = (uint32_t)(int32_t)(int16_t)mem_r16(e + 8); R[A1] = (uint32_t)(int32_t)(int16_t)mem_r16(e + 0xA); \
        CALL(8004DA1C, 2, R3); \
        w32(R[S1] + 0xC, R[V0]); \
        e = R[S0]; \
        R[A0] = mem_r8(e + 0x17); R[A1] = mem_r8(e + 0x16); R[A2] = mem_r16(e + 0x14); \
        CALL(8004D8CC, 3, R4); \
        w32(R[S1] + 0x10, R[V0]); \
        R[A0] = R[S0] + 0xC; \
        CALL(8004DA38, 1, R5); \
        w32(R[S1] + 0x14, R[V0]); \
        w32(R[S1] + 0x18, 0xE6000000u); \
        t = mem_r8(R[S0] + 0x18) ? fill_added(R[S1], R[S0], ALIGNED) : 7; \
        mem_w8(R[S1] + 3, t - 1); \
        R[V0] = t - 1; \
        return frame_out(0x28, 0x18, 2); \
    default: \
        return leave_it(pc); \
    } \
}
ENV_PACKET(draw_env_packet, 0, 8004D48C, 8004D4C4, 8004D4D8, 8004D4F0, 8004D4FC)
ENV_PACKET(draw_env_packet_aligned, 1, 8004D684, 8004D6BC, 8004D6D0, 8004D6E8, 8004D6F4)
