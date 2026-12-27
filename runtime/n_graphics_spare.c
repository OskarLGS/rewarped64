/* The rest of the graphics library that the maker linked with the program and the game never asks for (USA 8004BFE4 to
 * 8004D3E8, between those of n_graphics_calls.c, with the same table of the chip's functions and the same lines for the
 * debugger). Compared in made-up situations only; names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"

int texture_page_word(void), palette_word(void);             /* n_gpu_commands.c: a0 and on to v0 */
int draw_area_upper_left(void), draw_area_lower_right(void), draw_offset_command(void), texture_window_command(void); /* n_gpu_library.c, the same */

enum {
    TABLE = 0x8005F400, PRINT = 0x8005F404, QUEUED = 0x8005F409, THE_LEVEL = 0x8005F40A, WHEN_DONE = 0x8005F414,
    LAST_DRAWN = 0x8005F418, LAST_SHOWN = 0x8005F474,       /* the environments in force, 0x5C and 0x14 bytes */
    COPY_PACKET = 0x8005F4A0, LAST_LINK = 0x8005F4C8, NOTHING_TO_DRAW = 0x8005F4B4,
    NO_MORE = 0x00FFFFFF
};
#define CHIP_CALL(e) r32(r32(TABLE) + (e))
static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }

/* A texture (or a palette) sent to video memory with its place made into the word that commands name it by (USA 8004BFE4; 8004C0CC
 * for 256 colours, 8004C130 for 16). A texture: a0 the pixels, a1 how many bits each (0 four, 1 eight, 2 sixteen), a2 the
 * blending, a3 and the stack where and how big, in pixels; the memory is counted in sixteen bits. */
uint32_t texture_sent(uint32_t pc)
{
    uint32_t box, width;
    switch (pc) {
    case 0:
        width = r32(R[SP] + 0x14);
        frame_in(0x30, 0x18, 4);
        box = R[SP] + 0x10;
        R[S0] = R[A1]; R[S1] = R[A3]; R[S2] = R[A2]; R[S3] = r32(R[SP] + 0x40);
        mem_w16(box, R[S1]); mem_w16(box + 2, R[S3]); mem_w16(box + 6, r32(R[SP] + 0x48));
        if (R[S0] < 3) mem_w16(box + 4, (uint32_t)((int32_t)width / (4 >> R[S0])));
        R[A1] = R[A0]; R[A0] = box;
        CALL(8004C8AC, 2, 8004C098);
        R[A0] = R[S0]; R[A1] = R[S2]; R[A2] = R[S1]; R[A3] = R[S3];
        texture_page_word();
        R[V0] &= 0xFFFF;
        SPARE(COMPILED);
        return frame_out(0x30, 0x18, 4);
    default:
        return leave_it(pc);
    }
}
#define PALETTE_SENT(colours, ret) \
    uint32_t box; \
    switch (pc) { \
    case 0: \
        frame_in(0x28, 0x18, 2); \
        box = R[SP] + 0x10; \
        R[S0] = R[A1]; R[S1] = R[A2]; \
        mem_w16(box, R[S0]); mem_w16(box + 2, R[S1]); mem_w16(box + 4, colours); mem_w16(box + 6, 1); \
        R[A1] = R[A0]; R[A0] = box; \
        CALL(8004C8AC, 2, ret); \
        R[A0] = R[S0]; R[A1] = R[S1]; \
        palette_word(); \
        R[V0] &= 0xFFFF; \
        SPARE(COMPILED); \
        return frame_out(0x28, 0x18, 2); \
    default: \
        return leave_it(pc); \
    }
uint32_t palette_sent_256(uint32_t pc) { PALETTE_SENT(256, 8004C10C) }
uint32_t palette_sent_16(uint32_t pc) { PALETTE_SENT(16, 8004C170) }

/* Whether work for the chip may wait in the queue (n_graphics_ports.c); what it was before. A change starts the queue
 * anew (USA 8004C454). */
uint32_t queue_switched(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S0] = R[A0]; R[S1] = QUEUED; R[S2] = mem_r8(QUEUED);
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010D6Cu; R[A1] = R[S0];
            DEAD(NO_V0);
            CALL_AT(r32(PRINT), 2, 8004C4A0);
        }
        if (mem_r8(R[S1]) != R[S0]) {
            R[A0] = 1;
            CALL_AT(CHIP_CALL(0x34), 1, 8004C4CC);
            R[A0] = 2; R[A1] = 0;
            mem_w8(R[S1], R[S0]);
            CALL(8004B4FC, 2, 8004C4DC);
        }
        R[V0] = R[S2];
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

int graphics_debug_level(void) { R[V0] = mem_r8(THE_LEVEL); SPARE(COMPILED); return 1; } /* 8004C4F8 */

/* The game's function to call when the chip has done all; the one there was (USA 8004C508). */
uint32_t end_of_drawing_told(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A0]; R[S0] = THE_LEVEL;
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010D80u; R[A1] = R[S1];
            DEAD(NO_V0);
            CALL_AT(r32(PRINT), 2, 8004C54C);
        }
        R[V0] = r32(WHEN_DONE);
        w32(WHEN_DONE, R[S1]);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The rectangle a0 of video memory filled with a colour, a1 to a3 (USA 8004C784); the second also when it is being shown
 * (8004C814). */
uint32_t rectangle_cleared(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S3] = R[A0]; R[S2] = R[A1]; R[S1] = R[A2]; R[S0] = R[A3];
        R[A0] = 0x80010DE8u; R[A1] = R[S3];
        CALL(8004C668, 2, 8004C7BC);
        R[S2] &= 0xFF; R[S1] = (R[S1] & 0xFF) << 8; R[S0] = (R[S0] & 0xFF) << 16 | R[S1];
        R[A0] = CHIP_CALL(0xC); R[A1] = R[S3]; R[A2] = 8; R[A3] = R[S0] | R[S2];
        CALL_AT(CHIP_CALL(8), 4, 8004C7F8);
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}
uint32_t rectangle_cleared_shown(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S3] = R[A0]; R[S2] = R[A1]; R[S0] = R[A2]; R[S1] = R[A3];
        R[A0] = 0x80010DF4u; R[A1] = R[S3];
        CALL(8004C668, 2, 8004C84C);
        R[S2] &= 0xFF; R[S0] = 0x80000000u | (R[S0] & 0xFF) << 8; R[S1] = (R[S1] & 0xFF) << 16 | R[S0];
        R[A0] = CHIP_CALL(0xC); R[A1] = R[S3]; R[A2] = 8; R[A3] = R[S1] | R[S2];
        CALL_AT(CHIP_CALL(8), 4, 8004C890);
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}

/* The rectangle a0 of video memory copied to a1, a2; -1 for an empty one (USA 8004C96C). */
uint32_t image_moved(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S0] = R[A0]; R[S2] = R[A1]; R[S1] = R[A2];
        R[A0] = 0x80010E18u; R[A1] = R[S0];
        CALL(8004C668, 2, 8004C99C);
        R[V0] = 0xFFFFFFFFu;
        if (mem_r16(R[S0] + 4) && mem_r16(R[S0] + 6)) {
            w32(COPY_PACKET + 0xC, R[S1] << 16 | (R[S2] & 0xFFFF));
            w32(COPY_PACKET + 8, r32(R[S0]));
            w32(COPY_PACKET + 0x10, r32(R[S0] + 4));
            R[A0] = CHIP_CALL(0x18); R[A1] = COPY_PACKET; R[A2] = 0x14; R[A3] = 0;
            CALL_AT(CHIP_CALL(8), 4, 8004CA0C);
        }
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* An ordering table of a1 words at a0 emptied: each place points at the next (USA 8004CA24, which falls into 8004CA2C), or, with
 * the chip's own channel, at the one before (8004CAEC, into 8004CAF4). The last points at a command that does nothing.
 * Answer the last of the first, or the first of the second: where that command hangs. */
static void table_ended(uint32_t at)
{
    w32(LAST_LINK, 0x04000000 | (NOTHING_TO_DRAW & NO_MORE));
    w32(at, LAST_LINK & NO_MORE);
    R[V0] = at;
}
uint32_t table_cleared_forwards(uint32_t pc)
{
    uint32_t at, n;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0]; R[S1] = R[A1];
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010E24u; R[A1] = R[S0]; R[A2] = R[S1];
            DEAD(NO_V0);
            CALL_AT(r32(PRINT), 3, 8004CA68);
        }
        for (at = R[S0], n = R[S1]; --n; at += 4) w32(at, (at + 4) & NO_MORE); /* the byte on top is how many words the command has: none */
        table_ended(at);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}
uint32_t table_cleared_backwards(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0]; R[S1] = R[A1];
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010E3Cu; R[A1] = R[S0]; R[A2] = R[S1];
            DEAD(NO_V0);
            CALL_AT(r32(PRINT), 3, 8004CB34);
        }
        R[A0] = R[S0]; R[A1] = R[S1];
        CALL_AT(CHIP_CALL(0x2C), 2, 8004CB50);
        table_ended(R[S0]);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The drawing environment a1 put in force and then the list a0 drawn, all in one (USA 8004CD24). */
uint32_t draw_env_put_with_list(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S2] = R[A0]; R[S1] = R[A1]; R[S3] = THE_LEVEL;
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010E80u; R[A1] = R[S2]; R[A2] = R[S1];
            DEAD(NO_V0);
            CALL_AT(r32(PRINT), 3, 8004CD7C);
        }
        R[S0] = R[S1] + 0x1C;
        R[A0] = R[S0]; R[A1] = R[S1];
        CALL(8004D65C, 2, 8004CD8C);
        w32(R[S0], (r32(R[S0]) & ~(uint32_t)NO_MORE) | (R[S2] & NO_MORE));
        R[A0] = CHIP_CALL(0x18); R[A1] = R[S0]; R[A2] = 0x40; R[A3] = 0;
        CALL_AT(CHIP_CALL(8), 4, 8004CDD0);
        R[A0] = LAST_DRAWN; R[A1] = R[S1]; R[A2] = 0x5C;
        CALL(800480F0, 3, 8004CDE0);
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}

/* The environments in force copied to a0: the drawing's (USA 8004CDFC) and the display's (8004D264). Answer a0. */
#define ENVIRONMENT_COPIED(from, bytes, ret) \
    switch (pc) { \
    case 0: \
        frame_in(0x18, 0x10, 1); \
        R[S0] = R[A0]; \
        R[A1] = (from); R[A2] = (bytes); \
        CALL(800480F0, 3, ret); \
        R[V0] = R[S0]; \
        SPARE(COMPILED); \
        return frame_out(0x18, 0x10, 1); \
    default: \
        return leave_it(pc); \
    }
uint32_t draw_env_kept(uint32_t pc) { ENVIRONMENT_COPIED(LAST_DRAWN, 0x5C, 8004CE1C) }
uint32_t display_env_kept(uint32_t pc) { ENVIRONMENT_COPIED(LAST_SHOWN, 0x14, 8004D284) }

/* Which of its two fields a screen is showing: the top bit of the chip's status, asked through the table (USA 8004D298,
 * which falls into 8004D2A0). */
uint32_t field_shown(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        CALL_AT(CHIP_CALL(0x38), 4, 8004D2B8);
        R[V0] >>= 31;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Commands for a list, at a0, that change how the ones after them are drawn. Two words each, and the number of words on
 * top of the link. */
static int command_made(uint32_t first, uint32_t second)
{
    mem_w8(R[A0] + 3, 2);
    w32(R[A0] + 4, first); w32(R[A0] + 8, second);
    SPARE(COMPILED | NO_V0);
    return 1;
}
int texture_window_changed(void) /* 8004D2C8: the texture repeats the rectangle a1 */
{
    uint32_t to = R[A0];
    mem_w8(to + 3, 2);
    R[A0] = R[A1];
    texture_window_command();
    R[A0] = to;
    return command_made(R[V0], 0);
}
int draw_area_changed(void) /* 8004D300: nothing is drawn outside the rectangle a1 */
{
    uint32_t to = R[A0], box = R[A1], first;
    mem_w8(to + 3, 2);
    R[A0] = s16(mem_r16(box)); R[A1] = s16(mem_r16(box + 2));
    draw_area_upper_left();
    w32(to + 4, first = R[V0]);
    R[A0] = s16(mem_r16(box) + mem_r16(box + 4) - 1); R[A1] = s16(mem_r16(box + 2) + mem_r16(box + 6) - 1);
    draw_area_lower_right();
    R[A0] = to;
    return command_made(first, R[V0]);
}
int draw_offset_changed(void) /* 8004D380: the two numbers at a1 added to every place */
{
    uint32_t to = R[A0], place = R[A1];
    mem_w8(to + 3, 2);
    R[A0] = s16(mem_r16(place)); R[A1] = s16(mem_r16(place + 2));
    draw_offset_command();
    R[A0] = to;
    return command_made(R[V0], 0);
}
int mask_changed(void) { return command_made(0xE6000000u | (R[A1] ? 2 : 0) | (R[A2] != 0), 0); } /* 8004D3C0: a1, not over pixels that have the mark; a2, put it */
int mark_changed(void) { return command_made(0xE6000000u | (R[A1] != 0), 0); } /* 8004D3E8: only the second */
