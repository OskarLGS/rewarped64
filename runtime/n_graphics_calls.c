/* The graphics library's calls that go through its table of the chip's functions (the word at 0x8005F400), most of them
 * with a line of debug output first when the library's level (the byte at 0x8005F40A) is 2 or more: the start-up by
 * mode, the debug level, the drawing of a list of commands, and the wrappers that send a rectangle or a packet
 * (USA 8004C284, 8004C3F8, 8004C568, 8004C600, 8004C668, 8004C8AC, 8004C90C, 8004CB98, 8004CBF4, 8004CC64). The output goes
 * through a pointer the library keeps (the word at 0x8005F404). Names and meanings are guesses from what the functions
 * touch. */
#include "parts.h"
#include "n_object.h"

enum { TABLE = 0x8005F400, PRINT = 0x8005F404, THE_LEVEL = 0x8005F40A, WIDTH = 0x8005F40C, HEIGHT = 0x8005F40E, ENV = 0x8005F408 };

/* Start-up in mode a0 (USA 8004C284): modes 0, 3 and 5 clear the library's record, ask the table to start, and set
 * the record from the mode (for 0 and 3 a line is printed first); the other modes only ask the table's call at +0x34 with 1. */
uint32_t graphics_started(uint32_t pc)
{
    uint32_t mode, v;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A0];
        mode = R[S1] & 7;
        if (mode == 0 || mode == 3 || mode == 5) {
            if (mode != 5) {
                R[A0] = 0x80010D0C; R[A1] = 0x8005F3C0; R[A2] = ENV;
                CALL(80048110, 3, 8004C2EC);
            }
            R[S0] = ENV;
            R[A0] = R[S0]; R[A1] = 0; R[A2] = 0x80;
            CALL(8004F1A4, 3, 8004C304);
            CALL(8004B49C, 0, 8004C30C);
            R[A0] = r32(TABLE) & 0x00FFFFFFu;
            CALL(8004F1D4, 1, 8004C324);
            R[A0] = R[S1];
            CALL(8004E8C0, 1, 8004C32C);
            R[A0] = R[S0] + 0x10;
            mem_w8(R[S0], R[V0]);
            v = mem_r8(R[S0]);
            mem_w8(R[S0] + 1, 1);
            mem_w16(R[S0] + 4, mem_r16(0x8005F488 + v * 4));
            mem_w16(R[S0] + 6, mem_r16(0x8005F494 + v * 4));
            R[A1] = 0xFFFFFFFFu; R[A2] = 0x5C;
            CALL(8004F1A4, 3, 8004C378);
            R[A0] = R[S0] + 0x6C; R[A1] = 0xFFFFFFFFu; R[A2] = 0x14;
            CALL(8004F1A4, 3, 8004C388);
            R[V0] = mem_r8(R[S0]);
            goto out;
        }
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010D2C; R[A1] = R[S1];
            CALL_AT(r32(PRINT), 2, 8004C3C8);
        }
        R[A0] = 1;
        CALL_AT(r32(r32(TABLE) + 0x34), 1, 8004C3E4);
    out:
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Sets the debug level to a0 and answers the old one; printing the new settings when it is not 0 (USA 8004C3F8). */
uint32_t graphics_debug_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = mem_r8(THE_LEVEL);
        mem_w8(THE_LEVEL, R[A0]);
        R[V0] = R[S0];
        if (R[A0] & 0xFF) {
            R[A0] = 0x80010D40; R[A1] = mem_r8(THE_LEVEL); R[A2] = mem_r8(THE_LEVEL - 2); R[A3] = mem_r8(THE_LEVEL + 1);
            CALL_AT(r32(PRINT), 4, 8004C440);
            R[V0] = R[S0];
        }
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Draws the list of commands a0 or, for 0, clears the library's record of the last list and asks the table's call
 * at +0x10 with 0x03000001 (0x03000000 for a list) (USA 8004C568). */
uint32_t graphics_list_drawn(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = THE_LEVEL;
        R[S0] = R[A0];
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010D9C; R[A1] = R[S0];
            CALL_AT(r32(PRINT), 2, 8004C5B0);
        }
        if (R[S0] == 0) {
            R[A0] = R[S1] + 0x6A; R[A1] = 0xFFFFFFFFu; R[A2] = 0x14;
            CALL(8004F1A4, 3, 8004C5C4);
        }
        R[A0] = R[S0] ? 0x03000000u : 0x03000001u;
        CALL_AT(r32(r32(TABLE) + 0x10), 1, 8004C5EC);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Asks the table's call at +0x3C with a0 (USA 8004C600). */
uint32_t graphics_ask_3c(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010DB0; R[A1] = R[S0];
            CALL_AT(r32(PRINT), 2, 8004C63C);
        }
        R[A0] = R[S0];
        CALL_AT(r32(r32(TABLE) + 0x3C), 1, 8004C658);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Debug check of the rectangle a1 (x, y, width, height) for the call named a0: at level 1 it prints when the rectangle is
 * outside the picture or empty; at level 2 it prints always (USA 8004C668). */
uint32_t graphics_rect_checked(uint32_t pc)
{
    uint32_t level, name, r;
    int bad;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x18, 1);
        name = R[T0] = R[A0];
        R[S0] = R[A1];
        level = mem_r8(THE_LEVEL);
        if (level == 1) {
            int32_t x, y, w, h, pw = (int16_t)mem_r16(WIDTH), ph = (int16_t)mem_r16(HEIGHT);
            r = R[S0];
            w = (int16_t)mem_r16(r + 4); x = (int16_t)mem_r16(r); y = (int16_t)mem_r16(r + 2); h = (int16_t)mem_r16(r + 6);
            bad = pw < w || pw < w + x || ph < y || ph < y + h || w <= 0 || x < 0 || y < 0 || !(h > 0);
            if (!bad) goto out;
            R[A0] = 0x80010DC4;
        } else if (level == 2) R[A0] = 0x80010DE4;
        else goto out;
        R[A1] = name;
        CALL_AT(r32(PRINT), 2, 8004C74C);
        r = R[S0];
        R[A1] = (uint32_t)(int32_t)(int16_t)mem_r16(r); R[A2] = (uint32_t)(int32_t)(int16_t)mem_r16(r + 2);
        R[A3] = (uint32_t)(int32_t)(int16_t)mem_r16(r + 4);
        w32(R[SP] + 0x10, (uint32_t)(int32_t)(int16_t)mem_r16(r + 6));
        R[A0] = 0x80010DD0;
        CALL_AT(r32(PRINT), 5, 8004C774);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x18, 1);
    default:
        return leave_it(pc);
    }
}

/* Two sends of the rectangle a0 with a1 as the data: the checked call (for the name at 0x80010E00 or 0x80010E0C), then
 * the table's call at +8 with the table's word at +0x20 or +0x1C, the rectangle, 8 and the data (USA 8004C8AC, 8004C90C). */
uint32_t rect_sent_a(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0]; R[S1] = R[A1];
        R[A0] = 0x80010E00; R[A1] = R[S0];
        CALL(8004C668, 2, 8004C8D4);
        R[A1] = R[S0]; R[A2] = 8; R[A3] = R[S1];
        R[A0] = r32(r32(TABLE) + 0x20);
        CALL_AT(r32(r32(TABLE) + 8), 4, 8004C8F8);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}
uint32_t rect_sent_b(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0]; R[S1] = R[A1];
        R[A0] = 0x80010E0C; R[A1] = R[S0];
        CALL(8004C668, 2, 8004C934);
        R[A1] = R[S0]; R[A2] = 8; R[A3] = R[S1];
        R[A0] = r32(r32(TABLE) + 0x1C);
        CALL_AT(r32(r32(TABLE) + 8), 4, 8004C958);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Asks the table's call at +0x3C with 0, then the one at +0x14 with the packet a0 + 4 and its length (the byte at +3)
 * (USA 8004CB98). */
uint32_t packet_sent(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0];
        R[S1] = mem_r8(R[S0] + 3);
        R[A0] = 0;
        CALL_AT(r32(r32(TABLE) + 0x3C), 1, 8004CBC4);
        R[A0] = R[S0] + 4; R[A1] = R[S1];
        CALL_AT(r32(r32(TABLE) + 0x14), 2, 8004CBE0);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Asks the table's call at +8 with the table's word at +0x18, the pointer a0, 0 and 0 (USA 8004CBF4). */
uint32_t pointer_sent(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010E54; R[A1] = R[S0];
            CALL_AT(r32(PRINT), 2, 8004CC30);
        }
        R[A1] = R[S0]; R[A2] = 0;
        R[A0] = r32(r32(TABLE) + 0x18); R[A3] = 0;
        CALL_AT(r32(r32(TABLE) + 8), 4, 8004CC54);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* The drawing environment a0 put in force: its packet made (8004D65C), the packet's first word linked to the end, sent with
 * the table's call at +8, and the environment copied over the library's own record (0x5C bytes at 0x8005F418). Answers a0
 * (USA 8004CC64). */
uint32_t draw_env_put(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S2] = THE_LEVEL;
        R[S1] = R[A0];
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010E68; R[A1] = R[S1];
            CALL_AT(r32(PRINT), 2, 8004CCB0);
        }
        R[S0] = R[S1] + 0x1C;
        R[A0] = R[S0]; R[A1] = R[S1];
        CALL(8004D65C, 2, 8004CCC0);
        R[A0] = 0x00FFFFFFu; R[A1] = R[S0]; R[A2] = 0x40;
        w32(R[S1] + 0x1C, r32(R[S1] + 0x1C) | R[A0]);
        R[A0] = r32(r32(TABLE) + 0x18); R[A3] = 0;
        CALL_AT(r32(r32(TABLE) + 8), 4, 8004CCF8);
        R[A0] = R[S2] + 0xE; R[A1] = R[S1]; R[A2] = 0x5C;
        CALL(800480F0, 3, 8004CD08);
        R[V0] = R[S1];
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* The display environment a0 put in force (USA 8004CE30): the start of the shown area is sent at once; when the screen
 * rectangle (+8 to +0xE, the first two numbers taken as ten per pixel) is not the one the library kept, the horizontal and
 * vertical ranges are worked out, kept inside what a television shows, and sent; when the rectangle (+0 to +6) or the
 * flags (+0x10 to +0x12) are not those it kept, the mode word is sent (bits for the width, interlace, colour depth,
 * the kind of television the kernel says it is, and the height); and then the 0x14 bytes are copied over the library's own.
 * Answers a0. */
uint32_t display_env_put(uint32_t pc)
{
    enum { KEPT = 0x8005F474, KEPT_SCREEN = 0x8005F47C, KEPT_WORD = 0x8005F484 };
    uint32_t env, a2, a3;
    int32_t v;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S0] = R[A0];
        R[S1] = THE_LEVEL;
        R[S3] = 0x08000000;
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010E9C; R[A1] = R[S0];
            CALL_AT(r32(PRINT), 2, 8004CE84);
        }
        env = R[S0];
        R[A0] = 0x05000000u | (mem_r16(env) & 0x3FF) | ((mem_r16(env + 2) & 0x3FF) << 10);
        CALL_AT(r32(r32(TABLE) + 0x10), 1, 8004CEB8);
        env = R[S0];
        if (mem_r16(KEPT_SCREEN) != mem_r16(env + 8) || mem_r16(KEPT_SCREEN + 2) != mem_r16(env + 10)
            || mem_r16(KEPT_SCREEN + 4) != mem_r16(env + 12) || mem_r16(KEPT_SCREEN + 6) != mem_r16(env + 14)) {
            CALL(8004BFD4, 0, 8004CF24);
            env = R[S0];
            mem_w8(env + 0x12, R[V0]);
            a2 = (uint32_t)i16(env + 8) * 10 + 0x260;
            R[S1] = (R[V0] & 0xFF) ? (uint32_t)i16(env + 10) + 0x13 : (uint32_t)i16(env + 10) + 0x10;
            v = i16(env + 12);
            a3 = v ? a2 + (uint32_t)v * 10 : a2 + 0xA00;
            v = i16(env + 14);
            R[S2] = v ? R[S1] + (uint32_t)v : R[S1] + 0xF0;
            { /* the horizontal range, from 0x1F4 to 0xCDA and at least 0x50 wide */
                uint32_t a1;
                a1 = 0x1F4;
                if ((int32_t)a2 >= 0x1F4) { a1 = 0xCDA; if ((int32_t)a2 < 0xCDB) a1 = a2; }
                a2 = a1;
                a1 = a2 + 0x50;
                if (!((int32_t)a3 < (int32_t)a1)) { uint32_t b = 0xCDA; if ((int32_t)a3 < 0xCDB) b = a3; a1 = b; }
                a3 = a1;
            }
            if ((int32_t)R[S1] < 0x10) R[S1] = 0x10;
            else if (mem_r8(env + 0x12)) { if ((int32_t)R[S1] >= 0x137) R[S1] = 0x136; }
            else if ((int32_t)R[S1] >= 0x101) R[S1] = 0x100;
            if ((int32_t)R[S2] < (int32_t)R[S1] + 2) R[S2] = R[S1] + 2;
            else if (mem_r8(env + 0x12)) { if ((int32_t)R[S2] >= 0x139) R[S2] = 0x138; }
            else if ((int32_t)R[S2] >= 0x103) R[S2] = 0x102;
            R[A0] = 0x06000000u | (a2 & 0xFFF) | ((a3 & 0xFFF) << 12);
            CALL_AT(r32(r32(TABLE) + 0x10), 1, 8004D0A4);
            R[A0] = 0x07000000u | (R[S1] & 0x3FF) | ((R[S2] & 0x3FF) << 10);
            CALL_AT(r32(r32(TABLE) + 0x10), 1, 8004D0D0);
        }
        env = R[S0];
        if (r32(KEPT_WORD) != r32(env + 0x10) || mem_r16(KEPT) != mem_r16(env) || mem_r16(KEPT + 2) != mem_r16(env + 2)
            || mem_r16(KEPT + 4) != mem_r16(env + 4) || mem_r16(KEPT + 6) != mem_r16(env + 6)) {
            CALL(8004BFD4, 0, 8004D154);
            env = R[S0];
            mem_w8(env + 0x12, R[V0]);
            if ((R[V0] & 0xFF) == 1) R[S3] |= 8;
            if (mem_r8(env + 0x11)) R[S3] |= 0x10;
            if (mem_r8(env + 0x10)) R[S3] |= 0x20;
            if (mem_r8(THE_LEVEL + 1)) R[S3] |= 0x80;
            v = i16(env + 4);
            if (v >= 0x119) {
                if (v < 0x161) R[S3] |= 1;
                else if (v < 0x191) R[S3] |= 0x40;
                else if (v < 0x231) R[S3] |= 2;
                else R[S3] |= 3;
            }
            v = i16(env + 6);
            if (!(mem_r8(env + 0x12) ? v < 0x121 : v < 0x101)) R[S3] |= 0x24;
            R[A0] = R[S3];
            CALL_AT(r32(r32(TABLE) + 0x10), 1, 8004D230);
        }
        R[A0] = KEPT; R[A1] = R[S0]; R[A2] = 0x14;
        CALL(800480F0, 3, 8004D244);
        R[V0] = R[S0];
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}
