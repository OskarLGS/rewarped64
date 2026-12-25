/* The library's formatted print into a buffer (USA 80048120): a0 the buffer, a1 the format, the arguments after it as the
 * calling convention leaves them in the caller's frame. Understands the flags - + space # 0, a width and a precision (each
 * may be *), the size letters h l L, and the conversions d i u o x X p c s n %. Answers the length written. What the
 * original keeps in its frame (the flags word at +0x210 with a sign byte in +0x211, the width, the precision, the place of the
 * next argument, the format's place, which goes back into the caller's own slot for it) stays there: a call to the kernel's
 * string functions or to the block copy can come in the middle. Names and meanings are guesses from what the function
 * touches. */
#include "parts.h"
#include "n_object.h"

enum { FLAGS = 0x210, SIGN = 0x211, WIDTH = 0x214, PRECISION = 0x218, ARGUMENT_AT = 0x220, FORMAT_AT = 0x24C,
       START = 0x8005E198 /* three words that start the flags, the width and the precision (all 0) */,
       FLAG_LEFT = 1, FLAG_PLUS = 2, FLAG_ALT = 4, FLAG_ZERO = 8, FLAG_PRECISION = 0x10, FLAG_SHORT = 0x20, FLAG_LONG = 0x40, FLAG_LONGER = 0x80 };

uint32_t formatted_print(uint32_t pc)
{
    uint32_t sp = pc == 0 ? R[SP] - 0x248 : R[SP], a0v = 0, v, i;
    int32_t n;
    switch (pc) {
    case 0:
        w32(R[SP] + 4, R[A1]); w32(R[SP] + 8, R[A2]); w32(R[SP] + 0xC, R[A3]);
        frame_in(0x248, 0x228, 7);
        R[S3] = R[A0];
        w32(sp + ARGUMENT_AT, sp + 0x250);
        w32(sp + FORMAT_AT, R[A1]);
        R[A1] = mem_r8(R[A1]);
        R[S2] = 0;
        if (R[A1] == 0) goto finish;
        R[S5] = '-'; R[S6] = '+'; R[S4] = ' ';
    top:
        if (R[A1] != '%') { mem_w8(R[S3] + R[S2], R[A1]); R[S2]++; goto next; }
        w32(sp + FLAGS, r32(START)); w32(sp + WIDTH, r32(START + 4)); w32(sp + PRECISION, r32(START + 8));
        for (;;) { /* the flags */
            a0v = r32(sp + FORMAT_AT); w32(sp + FORMAT_AT, a0v + 1); R[A1] = mem_r8(a0v + 1);
            if (R[A1] == '-') w32(sp + FLAGS, r32(sp + FLAGS) | FLAG_LEFT);
            else if (R[A1] == '+') w32(sp + FLAGS, r32(sp + FLAGS) | FLAG_PLUS);
            else if (R[A1] == ' ') mem_w8(sp + SIGN, R[A1]);
            else if (R[A1] == '#') w32(sp + FLAGS, r32(sp + FLAGS) | FLAG_ALT);
            else if (R[A1] == '0') w32(sp + FLAGS, r32(sp + FLAGS) | FLAG_ZERO);
            else break;
        }
        if (R[A1] == '*') { /* the width from an argument; a negative one means left-justified */
            v = r32(sp + ARGUMENT_AT); w32(sp + ARGUMENT_AT, v + 4);
            R[V0] = r32(v); w32(sp + WIDTH, R[V0]);
            if ((int32_t)R[V0] < 0) { w32(sp + WIDTH, -R[V0]); w32(sp + FLAGS, r32(sp + FLAGS) | FLAG_LEFT); }
            w32(sp + FORMAT_AT, a0v + 2); R[A1] = mem_r8(a0v + 2);
        } else {
            while (R[A1] - 0x30 < 10) {
                w32(sp + WIDTH, r32(sp + WIDTH) * 10 - 0x30 + R[A1]);
                v = r32(sp + FORMAT_AT); w32(sp + FORMAT_AT, v + 1); R[A1] = mem_r8(v + 1);
            }
        }
        if (R[A1] == '.') { /* the precision */
            a0v = r32(sp + FORMAT_AT); w32(sp + FORMAT_AT, a0v + 1); R[A1] = mem_r8(a0v + 1);
            if (R[A1] == '*') {
                v = r32(sp + ARGUMENT_AT); w32(sp + ARGUMENT_AT, v + 4);
                w32(sp + PRECISION, r32(v));
                w32(sp + FORMAT_AT, a0v + 2); R[A1] = mem_r8(a0v + 2);
            } else {
                while (R[A1] - 0x30 < 10) {
                    w32(sp + PRECISION, r32(sp + PRECISION) * 10 - 0x30 + R[A1]);
                    v = r32(sp + FORMAT_AT); w32(sp + FORMAT_AT, v + 1); R[A1] = mem_r8(v + 1);
                }
            }
            if ((int32_t)r32(sp + PRECISION) >= 0) w32(sp + FLAGS, r32(sp + FLAGS) | FLAG_PRECISION);
        }
        if (r32(sp + FLAGS) & FLAG_LEFT) w32(sp + FLAGS, r32(sp + FLAGS) & ~(uint32_t)FLAG_ZERO);
        R[S1] = sp + FLAGS;
    dispatch:
        if (R[A1] - 0x4C >= 0x2D) goto other;
        switch (R[A1]) {
        case 'h': case 'l': case 'L':
            w32(sp + FLAGS, r32(sp + FLAGS) | (R[A1] == 'h' ? FLAG_SHORT : R[A1] == 'l' ? FLAG_LONG : FLAG_LONGER));
            v = r32(sp + FORMAT_AT); w32(sp + FORMAT_AT, v + 1); R[A1] = mem_r8(v + 1);
            goto dispatch;
        case 'd': case 'i': case 'u':
            v = r32(sp + ARGUMENT_AT); w32(sp + ARGUMENT_AT, v + 4); R[A0] = r32(v);
            if (R[A1] == 'u') {
                if (r32(sp + FLAGS) & FLAG_SHORT) R[A0] &= 0xFFFF;
                mem_w8(sp + SIGN, 0);
            } else {
                if (r32(sp + FLAGS) & FLAG_SHORT) R[A0] = (uint32_t)(int32_t)(int16_t)R[A0];
                if ((int32_t)R[A0] < 0) { R[A0] = -R[A0]; mem_w8(sp + SIGN, R[S5]); }
                else if (r32(sp + FLAGS) & FLAG_PLUS) mem_w8(sp + SIGN, R[S6]);
            }
            if (!(r32(sp + FLAGS) & FLAG_PRECISION)) {
                if (r32(sp + FLAGS) & FLAG_ZERO) {
                    w32(sp + PRECISION, r32(sp + WIDTH));
                    if (mem_r8(sp + SIGN)) w32(sp + PRECISION, r32(sp + WIDTH) - 1);
                }
                if ((int32_t)r32(sp + PRECISION) <= 0) w32(sp + PRECISION, 1);
            }
            R[S0] = 0;
            while (R[A0] != 0) { R[S1]--; R[S0]++; mem_w8(R[S1], R[A0] % 10 + 0x30); R[A0] /= 10; }
            while ((int32_t)R[S0] < (int32_t)r32(sp + PRECISION)) { R[S1]--; mem_w8(R[S1], '0'); R[S0]++; }
            if (mem_r8(sp + SIGN)) { R[S1]--; mem_w8(R[S1], mem_r8(sp + SIGN)); R[S0]++; }
            goto emit;
        case 'o':
            v = r32(sp + ARGUMENT_AT); w32(sp + ARGUMENT_AT, v + 4); R[A0] = r32(v);
            if (r32(sp + FLAGS) & FLAG_SHORT) R[A0] &= 0xFFFF;
            if (!(r32(sp + FLAGS) & FLAG_PRECISION)) {
                if (r32(sp + FLAGS) & FLAG_ZERO) w32(sp + PRECISION, r32(sp + WIDTH));
                if ((int32_t)r32(sp + PRECISION) <= 0) w32(sp + PRECISION, 1);
            }
            R[S0] = 0;
            while (R[A0] != 0) { R[S1]--; mem_w8(R[S1], (R[A0] & 7) + 0x30); R[A0] >>= 3; R[S0]++; }
            if ((r32(sp + FLAGS) & FLAG_ALT) && R[S0] != 0 && mem_r8(R[S1]) != '0') { R[S1]--; mem_w8(R[S1], '0'); R[S0]++; }
            while ((int32_t)R[S0] < (int32_t)r32(sp + PRECISION)) { R[S1]--; mem_w8(R[S1], '0'); R[S0]++; }
            goto emit;
        case 'p': case 'X': case 'x':
            if (R[A1] == 'p') { w32(sp + PRECISION, 8); w32(sp + FLAGS, r32(sp + FLAGS) | (FLAG_PRECISION | FLAG_LONG)); }
            R[A3] = R[A1] == 'x' ? 0x80010B48 : 0x80010B34;
            v = r32(sp + ARGUMENT_AT); w32(sp + ARGUMENT_AT, v + 4); R[A0] = r32(v);
            if (r32(sp + FLAGS) & FLAG_SHORT) R[A0] &= 0xFFFF;
            if (!(r32(sp + FLAGS) & FLAG_PRECISION)) {
                if (r32(sp + FLAGS) & FLAG_ZERO) {
                    w32(sp + PRECISION, r32(sp + WIDTH));
                    if (r32(sp + FLAGS) & FLAG_ALT) w32(sp + PRECISION, r32(sp + WIDTH) - 2);
                }
                if ((int32_t)r32(sp + PRECISION) <= 0) w32(sp + PRECISION, 1);
            }
            R[S0] = 0;
            while (R[A0] != 0) { R[S1]--; R[S0]++; mem_w8(R[S1], mem_r8(R[A3] + (R[A0] & 0xF))); R[A0] >>= 4; }
            while ((int32_t)R[S0] < (int32_t)r32(sp + PRECISION)) { R[S1]--; mem_w8(R[S1], '0'); R[S0]++; }
            if (r32(sp + FLAGS) & FLAG_ALT) { R[S1]--; mem_w8(R[S1], R[A1]); R[S1]--; R[S0] += 2; mem_w8(R[S1], '0'); }
            goto emit;
        case 'c':
            v = r32(sp + ARGUMENT_AT); R[S1]--; w32(sp + ARGUMENT_AT, v + 4);
            R[S0] = 1; mem_w8(R[S1], r32(v));
            goto emit;
        case 's':
            v = r32(sp + ARGUMENT_AT); w32(sp + ARGUMENT_AT, v + 4);
            R[S1] = r32(v);
            if (r32(sp + FLAGS) & FLAG_ALT) { /* a string that starts with its length */
                R[S0] = mem_r8(R[S1]); R[S1]++;
                if ((r32(sp + FLAGS) & FLAG_PRECISION) && (int32_t)r32(sp + PRECISION) < (int32_t)R[S0]) R[S0] = r32(sp + PRECISION);
                goto emit;
            }
            if (!(r32(sp + FLAGS) & FLAG_PRECISION)) {
                R[A0] = R[S1];
                CALL(800480C0, 1, 8004881C);
                R[S0] = R[V0];
                goto emit;
            }
            R[A0] = R[S1]; R[A1] = 0; R[A2] = r32(sp + PRECISION);
            CALL(8004897C, 3, 80048830);
            R[S0] = R[V0] - R[S1];
            if (R[V0] != 0) goto emit;
            R[S0] = r32(sp + PRECISION);
            goto emit;
        case 'n':
            v = r32(sp + ARGUMENT_AT); w32(sp + ARGUMENT_AT, v + 4);
            R[S1] = r32(v);
            if (r32(sp + FLAGS) & FLAG_SHORT) mem_w16(R[S1], R[S2]); else w32(R[S1], R[S2]);
            goto next;
        default:
            goto other;
        }
    other: /* nothing known: a % is itself, anything else ends the string */
        if (R[A1] != '%') goto finish;
        mem_w8(R[S3] + R[S2], R[A1]); R[S2]++;
        goto next;
    emit: /* s0 characters at s1, padded to the width on the side the flags say */
        R[A0] = R[S3] + R[S2];
        if ((int32_t)R[S0] < (int32_t)r32(sp + WIDTH) && !(r32(sp + FLAGS) & FLAG_LEFT)) {
            i = R[S2] + R[S3];
            do {
                mem_w8(i, R[S4]); i++;
                w32(sp + WIDTH, r32(sp + WIDTH) - 1);
                R[S2]++;
            } while ((int32_t)R[S0] < (int32_t)r32(sp + WIDTH));
            R[A0] = R[S3] + R[S2];
        }
        R[A1] = R[S1]; R[A2] = R[S0];
        CALL(8004898C, 3, 800488F0);
        n = (int32_t)r32(sp + WIDTH);
        R[S2] += R[S0];
        if ((int32_t)R[S0] < n) {
            i = R[S2] + R[S3];
            do {
                mem_w8(i, R[S4]); i++;
                R[S0]++; R[S2]++;
            } while ((int32_t)R[S0] < (int32_t)r32(sp + WIDTH));
        }
    next:
        v = r32(sp + FORMAT_AT); w32(sp + FORMAT_AT, v + 1);
        R[A1] = mem_r8(v + 1);
        if (R[A1] != 0) goto top;
    finish:
        mem_w8(R[S3] + R[S2], 0);
        R[V0] = R[S2];
        SPARE(COMPILED);
        return frame_out(0x248, 0x228, 7);
    default:
        return leave_it(pc);
    }
}
