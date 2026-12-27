/* Laying out and drawing a line of text (USA 8001C3F8, 8001C824). A string may hold codes that start with a tilde: the
 * ones the game uses set the colour (c), move the pen along or down by a number written in the text (x, y), change the
 * glyphs' width (s x) or their height (s, any other letter), start another line (l, n, %) or take a number off the object's
 * stack and skip the text that goes with it (p). A glyph is a record of 20 bytes in the font. Names are guesses. */
#include "parts.h"
#include "n_object.h"

uint32_t text_layout(uint32_t pc);

/* A string taken off the text at s0 up to the next tilde into a small buffer of the stack (and ended), as the original does. */
static void tilde_text(uint32_t buffer)
{
    uint32_t n = 0, c = mem_r8(R[S0]);
    R[S0] += 1;
    if (c != 0x7E) {
        do {
            mem_w8(buffer + n++, c);
            c = mem_r8(R[S0]);
            R[S0] += 1;
        } while (c != 0x7E);
    }
    mem_w8(buffer + n, 0);
}

/* The Japanese disc's has more to do (its own letters), so its compiler gave out the registers and the stack in another way. */
#ifdef R64_JPN
#define FONT R[FP]
#define SHIFT R[S3]
#define WIDTH R[S6]
#define TILDE R[S7]
#define SIZE_TEXT R[S5]
#define MOVE_TEXT R[S4]
enum { MORE = 8, HEIGHT = 0x70, PICTURES = 0x6C };
#else
#define FONT R[S7]
#define SHIFT R[S6]
#define WIDTH R[FP]
#define TILDE R[S5]
#define SIZE_TEXT R[S4]
#define MOVE_TEXT R[S3]
enum { MORE = 0, HEIGHT = 0x68, PICTURES = 0xA8 };
#endif

/* a0 the object (whose stack top, +0xBC, the p code reads), a1 the string, a2 where the pen starts along, a3 the font; on the stack
 * the entry of the font's pictures, the shift that scales everything (a number of doublings), and, when it is not 0, that the text
 * is to be drawn (800192F8 for each glyph) and not only measured. Answers how far along the pen got at most. */
uint32_t text_layout(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, c, v, first;
        frame_in(0x98 + MORE, 0x70 + MORE, 9);
        sp = R[SP];
        R[S0] = R[A1];
        FONT = R[A3];
        SHIFT = r32(sp + 0xACu + MORE);
        WIDTH = 0x190u;
        w32(sp + 0x64u, 1u);
        w32(sp + 0x98u + MORE, R[A0]);
        w32(sp + 0xA0u + MORE, R[A2]);
        w32(sp + 0x60u, 0);
#ifdef R64_JPN
        w32(sp + 0x68u, 0); /* is this one a mark on the letter before? */
#endif
        w32(sp + HEIGHT, 0x190u);
        w32(sp + 0x20u, R[A2]);
        if (mem_r8(R[S0]) == 0) goto finish;
        R[S2] = 0;
        TILDE = 0x7Eu;
        SIZE_TEXT = sp + 0x50u;
        MOVE_TEXT = sp + 0x58u;
        c = mem_r8(R[S0]);
        goto top;
    again:
        c = mem_r8(R[S0]);
    top:
        sp = R[SP];
        if (c != 0x7Eu) goto draw;
    escape:
        sp = R[SP];
        R[S0] += 1u;
        v = mem_r8(R[S0]);
        R[S0] += 1u;
        if (v == 'p') {
            uint32_t digit = mem_r8(R[S0]);
            uint32_t on_stack = r32(r32(sp + 0x98u + MORE) + 0xBCu) - (digit - 0x2Eu) * 4u;
            R[S0] += 1u;
            if (r32(on_stack) == 1u) R[S0] += 1u;
            c = mem_r8(R[S0]);
            if (c == 0) goto finish;
            if (c == 0x7Eu) goto escape;
            goto draw;
        }
        if (v == 'l') {
            if (mem_r8(R[S0]) == 0) goto finish;
            R[S2] -= (uint32_t)(int32_t)(int16_t)mem_r16(FONT + 0x1Au) << (SHIFT & 31);
            goto again;
        }
        if (v == '%' || v == 'n') {
            if (mem_r8(R[S0]) == 0) goto finish;
            R[S2] -= (uint32_t)(int32_t)(int16_t)mem_r16(FONT + 0x1Au) << (SHIFT & 31);
            w32(sp + 0x20u, r32(sp + 0xA0u + MORE));
            goto again;
        }
        if (v == 'c') {
            uint32_t d = mem_r8(R[S0]);
            R[S0] += 1u;
            c = mem_r8(R[S0]);
            w32(sp + 0x64u, d == '1');
            if (c == 0x7Eu) goto escape;
            goto draw;
        }
        if (v == 's') {
            uint32_t kind = mem_r8(R[S0]);
            R[S0] += 1u;
            tilde_text(SIZE_TEXT);
            R[A0] = SIZE_TEXT;
            DEAD(NO_V0);
            if ((kind & 0xFFu) == 'x') {
#ifdef R64_JPN
                CALL(80048070, 1, THERE(8001C798));
#else
                CALL(80048070, 1, 8001C5D4);
#endif
                WIDTH = R[V0];
            } else {
#ifdef R64_JPN
                CALL(80048070, 1, THERE(8001C7A8));
#else
                CALL(80048070, 1, 8001C5E4);
#endif
                w32(R[SP] + HEIGHT, R[V0]);
            }
            goto after_tilde;
        }
        if (v == 'x' || v == 'y') {
            tilde_text(MOVE_TEXT);
            R[A0] = MOVE_TEXT;
            DEAD(NO_V0);
            if (v == 'x') {
#ifdef R64_JPN
                CALL(80048070, 1, THERE(8001C800));
#else
                CALL(80048070, 1, 8001C63C);
#endif
                w32(R[SP] + 0x20u, r32(R[SP] + 0x20u) + R[V0]);
            } else {
#ifdef R64_JPN
                CALL(80048070, 1, THERE(8001C81C));
#else
                CALL(80048070, 1, 8001C658);
#endif
                R[S2] += R[V0];
            }
        after_tilde:
            c = mem_r8(R[S0]);
            if (c == 0x7Eu) goto escape;
            goto draw;
        }
    draw:
        sp = R[SP];
        c = mem_r8(R[S0]);
        if (c == 0xAu) {
            R[S2] -= (uint32_t)(int32_t)(int16_t)mem_r16(FONT + 0x1Au) << (SHIFT & 31);
            w32(sp + 0x20u, r32(sp + 0xA0u + MORE));
            goto next;
        }
        if (c == 0x26u) goto finish;
        first = r32(sp + 0x20u) + (WIDTH << (SHIFT & 31));
#ifdef R64_JPN
        if (c >= 0x80u) { /* its other letters: 16 dots a side, in the rows of the video memory that systems_start filled; one record serves all */
            int32_t n = (int32_t)c - 0x7C, row = n >> 4;
            R[S1] = THERE(0x8005C750);
            v = (uint32_t)(n - row * 16) << 4;
            mem_w8(R[S1] + 0xCu, v); mem_w8(R[S1] + 4u, v);
            mem_w8(R[S1] + 0xEu, v + 0xFu); mem_w8(R[S1] + 8u, v + 0xFu);
            mem_w16(R[S1] + 0xAu, (uint32_t)row | 0x200u);
            if (((c + 0x44u) & 0xFFu) < 3u) { /* a mark goes over the letter before: a step back */
                v = (uint32_t)(int32_t)(int16_t)mem_r16(R[S1] + 0x10u) << (SHIFT & 31);
                w32(sp + 0x68u, 1u);
                w32(sp + 0x20u, r32(sp + 0x20u) - (uint32_t)((int32_t)(v * WIDTH) / 400));
                first = r32(sp + 0x20u) + (WIDTH << (SHIFT & 31));
            } else if (c == 0xFFu) R[S1] = THERE(0x8005C764);
        } else {
            R[S1] = FONT + c * 20u - 0x278u;
            w32(sp + 0x6Cu, r32(sp + 0xB0u));
        }
#else
        R[S1] = FONT + c * 20u - 0x278u;
#endif
        w32(sp + 0x2Cu, first);
        v = r32(sp + HEIGHT) << (SHIFT & 31);
        w32(sp + 0x30u, R[S2] + ((uint32_t)(int32_t)(int16_t)mem_r16(R[S1] + 0x12u) << (SHIFT & 31)));
        w32(sp + 0x24u, r32(sp + 0x30u) - v);
        if ((int32_t)r32(sp + 0x60u) < (int32_t)first) w32(sp + 0x60u, first);
        if (r32(sp + 0xB0u + MORE) != 0 && r32(R[S1]) != 0) {
            R[A0] = R[S1] + 4u;
            R[A1] = FONT + 4u;
            DEAD(NO_V0);
#ifdef R64_JPN
            CALL(80019090, 2, THERE(8001CA04));
#else
            CALL(80019090, 2, 8001C76C);
#endif
            sp = R[SP];
            R[A3] = r32(sp + PICTURES);
            w32(sp + 0x14u, r32(sp + 0xB0u + MORE));
            w32(sp + 0x10u, sp + 0x20u);
#ifdef R64_JPN
            w32(sp + 0x1Cu, r32(sp + 0x68u));
            w32(sp + 0x68u, 0);
#else
            w32(sp + 0x1Cu, 0);
#endif
            w32(sp + 0x18u, r32(sp + 0x64u));
            R[A0] = r32(sp + 0x98u + MORE);
            R[A2] = r32(R[A0] + 0x118u);
            R[A1] = R[S1];
            DEAD(NO_V0);
#ifdef R64_JPN
            CALL(800192F8, 4, THERE(8001CA44));
#else
            CALL(800192F8, 4, 8001C7A0);
#endif
        }
        sp = R[SP];
        v = (uint32_t)(int32_t)(int16_t)mem_r16(R[S1] + 0x10u) << (SHIFT & 31);
        v = (uint32_t)((int32_t)v * (int32_t)WIDTH);
        w32(sp + 0x20u, r32(sp + 0x20u) + (uint32_t)((int32_t)v / 400));
    next:
        R[S0] += 1u;
        c = mem_r8(R[S0]);
        if (c != 0) goto top;
    finish:
        sp = R[SP];
        R[V0] = r32(sp + 0x60u);
        SPARE(COMPILED);
        return frame_out(0x98 + MORE, 0x70 + MORE, 9);
    }
    default:
        return leave_it(pc);
    }
}

/* Fits the text of a string table (a1: the table, a2: which string, a0: the object) with the game's own format function
 * (80048120: what the object's stack holds is the arguments), takes the spaces off its end and lays it out twice: once to
 * measure (the pen along at 0), once to draw, starting from minus the width (or half of it, when the code a3's top asks to
 * be centred: s5 == 0). */
uint32_t text_line(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, o, t, p;
        int32_t x, scale;
        frame_in(0x108, 0xE8, 7);
        sp = R[SP];
        R[S2] = o = R[A0];
        R[S0] = R[A1];
        R[S1] = R[A2];
        R[S6] = R[A3];
        R[S5] = r32(sp + 0x118u);
        x = (int32_t)r32(o + 0x78u);
        if (x < 0) x = -x;
        scale = (int32_t)(((int64_t)x * 0x26705EBFLL) >> 32) >> 12;
        scale -= x >> 31;
        R[S3] = (uint32_t)scale;
        R[A0] = o + 0x60u;
        R[A1] = 0x80065CF0u;
        R[A2] = (uint32_t)((mem_r8(o + 0x120u) - 6u) < 2u);
        R[A3] = R[S3];
        w32(sp + 0x10u, 0x80065CB0u);
        w32(sp + 0x14u, r32(0x80065D54u));
        w32(sp + 0x18u, 0x3C00u);
        w32(sp + 0x1Cu, ((r32(o + 0xACu) >> 18) ^ 1u) & 1u);
        DEAD(NO_V0);
        CALL(8003C3D0, 4, 8001C8D4);
        if (R[V0] == 0) goto finish;
        {
            uint32_t table = R[S0], s1 = R[S1];
            int32_t seen = 0;
            sp = R[SP];
            p = table + 0xCu;
            if ((int32_t)s1 > 0) {
                do {
                    if (mem_r8(p) == 0) seen++;
                    p++;
                } while (seen < (int32_t)s1);
            }
            R[S0] = p;
            t = r32(R[S2] + 0x108u) >> 8;
            if (t == 0) t = r32(table + 8u);
            R[S1] = r32(r32(R[S2] + 0xCu) + 0x24u) + t * 4u;
            R[A0] = R[S1] + 4u;
            R[A1] = 1;
            R[A2] = 0;
            DEAD(NO_V0);
            CALL(800142B4, 3, 8001C940);
            sp = R[SP];
            R[S4] = R[V0];
            {
                uint32_t top = r32(R[S2] + 0xBCu), fmt = R[S0];
                w32(sp + 0x10u, r32(top - 0x10u));
                w32(sp + 0x14u, r32(r32(R[S2] + 0xBCu) - 0x14u));
                R[A0] = sp + 0x20u;
                R[S0] = R[A0];
                R[A1] = fmt;
                R[A2] = r32(top - 8u);
                R[A3] = r32(top - 0xCu);
            }
            DEAD(NO_V0);
            CALL(80048120, 4, 8001C978);
        }
        sp = R[SP];
        {
            uint32_t nul = R[S0], last;
            if (mem_r8(sp + 0x20u) != 0) {
                nul++;
                while (mem_r8(nul) != 0) nul++;
            }
            if (nul != R[S0]) {
                last = nul - 1u;
                if (last != R[S0]) {
                    while (mem_r8(last) == 0x20u) {
                        last--;
                        if (last == R[S0]) break;
                    }
                }
                mem_w8(last + 1u, 0);
            }
        }
        if ((int32_t)R[S5] <= 0) {
            R[A0] = R[S2];
            R[A1] = R[S0];
            R[A2] = 0;
            R[A3] = R[S1];
            w32(sp + 0x10u, R[S4]);
            w32(sp + 0x14u, R[S3]);
            w32(sp + 0x18u, 0);
            DEAD(NO_V0);
            CALL_OURS(text_layout, 8001C3F8, 4, 8001C9F8);
            if (R[S5] != 0) R[V0] = 0u - R[V0];
            else {
                uint32_t n = 0u - R[V0];
                R[V0] = (uint32_t)((int32_t)(n + (n >> 31)) >> 1);
            }
        } else R[V0] = 0;
        sp = R[SP];
        R[A0] = R[S2];
        R[A1] = R[S0];
        R[A2] = R[V0];
        R[A3] = R[S1];
        w32(sp + 0x10u, R[S4]);
        w32(sp + 0x14u, R[S3]);
        w32(sp + 0x18u, R[S6]);
        DEAD(NO_V0);
        CALL_OURS(text_layout, 8001C3F8, 4, 8001CA38);
    finish:
        SPARE(COMPILED);
        return frame_out(0x108, 0xE8, 7);
    }
    default:
        return leave_it(pc);
    }
}
