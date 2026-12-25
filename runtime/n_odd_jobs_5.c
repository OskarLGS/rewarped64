/* A few more of the functions no recorded game reaches: a page slot's state set from the level files' code (USA 80013B00), an
 * eased step between two angles (8001FD58) and the sound rate that a distance in pitch steps makes (800525E0). Names are
 * guesses from what the functions read and write. */
#include "parts.h"
#include "n_object.h"
#include "n_math.h"

enum { PLAYERS = 0x8006D7F0 };
static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }

static int32_t quotient(int32_t a, int32_t b)
{
    if (b == 0) return 0;
    if (b == -1) return (int32_t)(0u - (uint32_t)a);
    return a / b;
}

/* A page slot (record a0 of 0x2C bytes from 0x80060D70) is told to wait (a1 not 0: 80013A30 is asked for it first and the
 * state of the slot made 0x1E) or to go back to state 1 if it was 0x1E (80013B00). */
uint32_t slot_wait_set(uint32_t pc)
{
    uint32_t slot;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        if (R[A1] != 0) {
            DEAD(NO_V0);
            CALL(80013A30, 2, 80013B1C);
            mem_w16(0x80060D70u + R[S0] * 0x2Cu + 4u, 0x1E);
            R[V0] = 0x1E;
        } else {
            R[V0] = 1;
            slot = 0x80060D70u + R[S0] * 0x2Cu;
            if ((int16_t)mem_r16(slot + 4u) == 0x1E) mem_w16(slot + 4u, 1);
        }
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* An eased step (8001FD58): a0 is cut to 12 bits (an angle), a1 the length of the whole move, a2 its size. The angle's whole
 * multiples of the length are kept; the rest is turned into a place in the length, a sine of it (a half turn up) gives a
 * curve from -0x1000 to 0x1000 scaled by a2, cut to those, taken to 0..0x2000 and shifted down (by 2 when the length is over
 * 0xFFFF, so as not to overflow) times the length; answers the multiples plus that. No move of the game has a length of 0. */
int eased_step(void)
{
    int32_t s1 = (int32_t)(R[A0] & 0xFFFu), len = (int32_t)R[A1], size = (int32_t)R[A2], a, v, shift, base, part;
    uint32_t t;

    SPARE(COMPILED);
    if (len == 0) return NOT_OURS("a move of no length");
    a = quotient((int32_t)((uint32_t)(len == -1 ? 0 : s1 % len) << 11), len);
    shift = 0xFFFF < len ? 2 : 0;
    v = (int32_t)((uint32_t)sine_of((uint32_t)a - 0x400u) * (uint32_t)size) >> 12;
    if (!(v < 0x1000)) v = 0x1000;
    else if (v < -0x1000) v = -0x1000;
    base = (int32_t)((uint32_t)quotient(s1, len) * (uint32_t)len);
    t = (uint32_t)((v + 0x1000) >> shift) * (uint32_t)len;
    part = (int32_t)t >> (13 - shift);
    R[V0] = (uint32_t)base + (uint32_t)part;
    return 1;
}

/* The rate (a 14-bit number for the sound chip) a distance in pitch makes (800525E0): the two pitches (a0 and a2 whole parts
 * of 16 bits shifted up 7 with a1 and a3 added) are taken apart; the size of the gap is cut into whole steps of 1,536 and a
 * rest; a falling gap lifts the step count by one and turns the rest round. The base is 0x1000 shifted up (or down for
 * a falling gap) by the steps, then 48 small steps of 4155/4096 are walked to and the rest taken between two of them:
 * answers the number cut to 0x3FFF. */
int pitch_gap_rate(void)
{
    uint32_t a0 = (R[A0] & 0xFFFFu) << 7, a2 = (R[A2] & 0xFFFFu) << 7, t, steps, rest, i, t0, t1, a3, base, p;
    int32_t gap, size;

    a0 += R[A1] & 0xFFFFu;
    a2 += R[A3] & 0xFFFFu;
    gap = (int32_t)(a2 - a0);
    size = gap < 0 ? -gap : gap;
    t = (uint32_t)((int64_t)size * 0x2AAAAAABLL >> 32);
    steps = (uint32_t)((int32_t)t >> 8) - (uint32_t)(size >> 31);
    rest = (uint32_t)size - steps * 1536u;
    if (gap < 0) {
        base = 0x1000u;
        if (rest != 0) { steps++; rest = 0x600u - rest; }
        base = (uint32_t)((int32_t)0x1000 >> (steps & 31));
    } else {
        base = 0x1000u << (steps & 31);
    }
    base &= 0xFFFFu;
    p = 0x103Bu;
    a3 = base << 12;
    t1 = base * p;
    t0 = rest & 0x1Fu;
    for (i = 0; i < (rest >> 5); i++) {
        a3 = base * p;
        p = (p * 4155u) >> 12;
        t1 = base * p;
    }
    t = ((t1 - a3) >> 5) * t0;
    t = (a3 + t) >> 12;
    R[V0] = t < 0x4000u ? t & 0xFFFFu : 0x3FFFu;
    SPARE(COMPILED);
    return 1;
}

/* One step of a volume ramp (800557C4), the counterpart of the ramp set in n_odd_jobs_2.c: a0 the player, a1 the track. The
 * ramp's counter (+0xA0) goes down; every +0x4C counts (+0x4C is the step, positive up, negative down) the number of steps
 * left (+0x4A) moves by one and the two levels (8005A190) are moved by the step with 80059C54 (a down-ramp keeps to 0x7F
 * of the top: when both levels are 0x7F or more away the voices are told 0x7F and the ramp flag 0x10 is cleared). A ramp
 * that has run out tells the voices 0x7F and clears flag 0x10. At the end the levels are read again into +0x5C and +0x5E. */
uint32_t volume_ramp_stepped(uint32_t pc)
{
    uint32_t sp, rec, v, a1v, a2v;
    int32_t step;
    switch (pc) {
    case 0:
        frame_in(0x48, 0x28, 6);
        R[S3] = PLAYERS + (s16(R[A0]) << 2);
        R[S2] = s16(R[A1]) * 0xB0u;
        R[S5] = R[A0];
        R[S4] = R[A1];
        R[S0] = r32(R[S3]) + R[S2];
        v = r32(R[S0] + 0xA0u) - 1u;
        w32(R[S0] + 0xA0u, v);
        if ((int32_t)v < 0) { rec = R[S2] + r32(R[S3]); goto clear_bit; }
        step = (int16_t)mem_r16(R[S0] + 0x4Cu);
        if (step <= 0) goto negative_or_zero;
        if ((int32_t)v % step != 0) goto set_levels;
        v = mem_r16(R[S0] + 0x4Au) - 1u;
        mem_w16(R[S0] + 0x4Au, v);
        if ((int32_t)(v << 16) < 0) goto finished;
        R[S1] = s16(R[S5] | (R[S4] << 8));
        sp = R[SP];
        R[A0] = R[S1]; R[A1] = sp + 0x10u; R[A2] = sp + 0x12u;
        DEAD(NO_V0);
        CALL(8005A190, 3, 800558C4);
        sp = R[SP];
        a1v = mem_r16(sp + 0x10u);
        step = (int16_t)mem_r16(R[S0] + 0x4Au);
        R[A0] = R[S1];
        if ((int32_t)(a1v + (uint32_t)step) < (int32_t)(a1v + 1u)) goto settle;
        R[A1] = (a1v + 1u) & 0xFFFFu;
        R[A2] = (mem_r16(sp + 0x12u) + 1u) & 0xFFFFu;
        R[A3] = 1;
        goto set_volume;

    negative_or_zero:
        if (step == 0) goto set_levels;
        v = mem_r16(R[S0] + 0x4Au) + (uint32_t)step;
        mem_w16(R[S0] + 0x4Au, v);
        if ((int32_t)(v << 16) < 0) goto finished;
        R[S1] = s16(R[S5] | (R[S4] << 8));
        sp = R[SP];
        R[A0] = R[S1]; R[A1] = sp + 0x10u; R[A2] = sp + 0x12u;
        DEAD(NO_V0);
        CALL(8005A190, 3, 8005593C);
        sp = R[SP];
        step = (int16_t)mem_r16(R[S0] + 0x4Cu);
        R[A0] = R[S1];
        if ((int32_t)(mem_r16(sp + 0x10u) - (uint32_t)step) >= 0x7F && (int32_t)(mem_r16(sp + 0x12u) - (uint32_t)step) >= 0x7F) {
            R[A1] = 0x7F; R[A2] = 0x7F; R[A3] = 1;
            DEAD(NO_V0);
            CALL(80059C54, 4, 80055980);
            rec = R[S2] + r32(R[S3]);
            w32(rec + 0x98u, r32(rec + 0x98u) & 0xFFFFFFEFu);
        }
        sp = R[SP];
        step = (int16_t)mem_r16(R[S0] + 0x4Cu);
        v = (r32(R[S0] + 0x9Cu) - r32(R[S0] + 0xA0u)) * (0u - (uint32_t)step);
        if (!((int32_t)v < (int16_t)mem_r16(R[S0] + 0x48u))) goto settle;
        R[A0] = s16(R[S5] | (R[S4] << 8));
        R[A3] = 1;
        R[A1] = (mem_r16(sp + 0x10u) - (uint32_t)step) & 0xFFFFu;
        a2v = mem_r16(sp + 0x12u) - (uint32_t)step;
        R[A2] = a2v & 0xFFFFu;
    set_volume:
        DEAD(NO_V0);
        CALL(80059C54, 4, 800559F8);
        goto settle;

    finished:
        R[A0] = s16(R[S5] | (R[S4] << 8));
        R[A1] = 0x7F; R[A2] = 0x7F; R[A3] = 1;
        DEAD(NO_V0);
        CALL(80059C54, 4, 80055A20);
        rec = R[S2] + r32(R[S3]);
        w32(rec + 0x98u, r32(rec + 0x98u) & 0xFFFFFFEFu);
    settle:
        if (r32(R[S0] + 0xA0u) != 0 && (int16_t)mem_r16(R[S0] + 0x4Au) > 0) goto set_levels;
        rec = r32(PLAYERS + (s16(R[S5]) << 2)) + s16(R[S4]) * 0xB0u;
    clear_bit:
        w32(rec + 0x98u, r32(rec + 0x98u) & 0xFFFFFFEFu);
    set_levels:
        R[A0] = s16(R[S5] | (R[S4] << 8));
        R[A1] = R[S0] + 0x5Cu;
        R[A2] = R[S0] + 0x5Eu;
        DEAD(NO_V0);
        CALL(8005A190, 3, 80055ABC);
        SPARE(COMPILED);
        return frame_out(0x48, 0x28, 6);
    default:
        return leave_it(pc);
    }
}

/* One step of a volume ramp's other way, from a down-ramp's start to its end (80055AE4): as 800557C4 with the levels
 * counted down to 0 (the voices are told 0 and the ramp flag 0x20 is cleared when one level reaches 0, when the ramp has
 * run out, or when the steps left run to nothing). */
uint32_t volume_ramp_stepped_down(uint32_t pc)
{
    uint32_t sp, rec, v, a1v, a2v;
    int32_t step, left;
    switch (pc) {
    case 0:
        frame_in(0x48, 0x28, 6);
        R[S3] = PLAYERS + (s16(R[A0]) << 2);
        R[S2] = s16(R[A1]) * 0xB0u;
        R[S5] = R[A0];
        R[S4] = R[A1];
        R[S0] = r32(R[S3]) + R[S2];
        v = r32(R[S0] + 0xA0u) - 1u;
        w32(R[S0] + 0xA0u, v);
        if ((int32_t)v < 0) { rec = R[S2] + r32(R[S3]); goto clear_bit; }
        step = (int16_t)mem_r16(R[S0] + 0x4Cu);
        if (step <= 0) goto negative_or_zero;
        if ((int32_t)v % step != 0) goto set_levels;
        v = mem_r16(R[S0] + 0x4Au) - 1u;
        mem_w16(R[S0] + 0x4Au, v);
        if ((int32_t)(v << 16) < 0) goto finished;
        R[S1] = s16(R[S5] | (R[S4] << 8));
        sp = R[SP];
        R[A0] = R[S1]; R[A1] = sp + 0x10u; R[A2] = sp + 0x12u;
        DEAD(NO_V0);
        CALL(8005A190, 3, 80055BE4);
        sp = R[SP];
        a1v = mem_r16(sp + 0x10u);
        left = (int16_t)mem_r16(R[S0] + 0x4Au);
        if ((int32_t)(a1v - 1u) < (int32_t)(a1v - (uint32_t)left)) {
            a2v = mem_r16(sp + 0x12u);
            if ((int32_t)(a2v - 1u) < (int32_t)(a2v - (uint32_t)left)) goto settle;
        }
        R[A0] = R[S1];
        if (a1v == 0 || mem_r16(sp + 0x12u) == 0) { rec = R[S2] + r32(R[S3]); goto clear_bit_settle; }
        R[A1] = (a1v - 1u) & 0xFFFFu;
        R[A2] = (mem_r16(sp + 0x12u) - 1u) & 0xFFFFu;
        R[A3] = 1;
        goto set_volume;

    negative_or_zero:
        if (step == 0) goto set_levels;
        v = mem_r16(R[S0] + 0x4Au) + (uint32_t)step;
        mem_w16(R[S0] + 0x4Au, v);
        if ((int32_t)(v << 16) < 0) goto finished;
        R[S1] = s16(R[S5] | (R[S4] << 8));
        sp = R[SP];
        R[A0] = R[S1]; R[A1] = sp + 0x10u; R[A2] = sp + 0x12u;
        DEAD(NO_V0);
        CALL(8005A190, 3, 80055C94);
        sp = R[SP];
        step = (int16_t)mem_r16(R[S0] + 0x4Cu);
        R[A0] = R[S1];
        if (!((int32_t)(mem_r16(sp + 0x10u) + (uint32_t)step) > 0) && !((int32_t)(mem_r16(sp + 0x12u) + (uint32_t)step) > 0)) {
            R[A1] = 0; R[A2] = 0; R[A3] = 1;
            DEAD(NO_V0);
            CALL(80059C54, 4, 80055CD0);
            rec = R[S2] + r32(R[S3]);
            w32(rec + 0x98u, r32(rec + 0x98u) & 0xFFFFFFDFu);
        }
        sp = R[SP];
        step = (int16_t)mem_r16(R[S0] + 0x4Cu);
        v = (r32(R[S0] + 0x9Cu) - r32(R[S0] + 0xA0u)) * (0u - (uint32_t)step);
        if (!((int32_t)v < (int16_t)mem_r16(R[S0] + 0x48u))) goto settle;
        a1v = mem_r16(sp + 0x10u);
        if (a1v == 0) goto level_zero;
        a2v = mem_r16(sp + 0x12u);
        if (a2v == 0) goto level_zero;
        R[A0] = s16(R[S5] | (R[S4] << 8));
        R[A1] = (a1v + (uint32_t)step) & 0xFFFFu;
        R[A2] = (a2v + (uint32_t)step) & 0xFFFFu;
        R[A3] = 1;
        goto set_volume;
    level_zero:
        rec = r32(PLAYERS + (s16(R[S5]) << 2)) + s16(R[S4]) * 0xB0u;
    clear_bit_settle:
        w32(rec + 0x98u, r32(rec + 0x98u) & 0xFFFFFFDFu);
        goto settle;
    set_volume:
        DEAD(NO_V0);
        CALL(80059C54, 4, 80055DA4);
        goto settle;

    finished:
        R[A0] = s16(R[S5] | (R[S4] << 8));
        R[A1] = 0; R[A2] = 0; R[A3] = 1;
        DEAD(NO_V0);
        CALL(80059C54, 4, 80055DCC);
        rec = R[S2] + r32(R[S3]);
        w32(rec + 0x98u, r32(rec + 0x98u) & 0xFFFFFFDFu);
    settle:
        if (r32(R[S0] + 0xA0u) != 0 && (int16_t)mem_r16(R[S0] + 0x4Au) > 0) goto set_levels;
        rec = r32(PLAYERS + (s16(R[S5]) << 2)) + s16(R[S4]) * 0xB0u;
    clear_bit:
        w32(rec + 0x98u, r32(rec + 0x98u) & 0xFFFFFFDFu);
    set_levels:
        R[A0] = s16(R[S5] | (R[S4] << 8));
        R[A1] = R[S0] + 0x5Cu;
        R[A2] = R[S0] + 0x5Eu;
        DEAD(NO_V0);
        CALL(8005A190, 3, 80055E68);
        SPARE(COMPILED);
        return frame_out(0x48, 0x28, 6);
    default:
        return leave_it(pc);
    }
}

/* A block of the sound memory asked for (8005B348): a0 is the size, made a multiple of the unit (+0x114 is the unit less
 * one when rounding up, 1 << +0x11C the step it is cut to). The table of blocks (8006 table, 8 bytes each: flags and size)
 * is searched for the first block that is the free one at index 0 (flag 0x40000000) or a free one (0x80000000) large
 * enough. Index and block are made smaller by what is taken, a new entry is added behind it if there is room; the table is
 * tidied (8005AB6C) after each change. Answers the block's flags word after the change, or -1 when nothing fits. */
uint32_t sound_memory_taken(uint32_t pc)
{
    enum { WITH_START = 0x8005FF44, UNIT_LESS = 0x8005FF48, SHIFT = 0x8005FEE4, ROUND = 0x8005FEEC, TABLE = 0x8005FF24,
           COUNT = 0x8005FF1C, NEXT = 0x8005FF20 };
    uint32_t s1, tbl, n, i, a2, a3, v1, t0, a0, v0;
    int found;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S1] = R[A0];
        R[S0] = 0;
        R[S2] = 0xFFFFFFFFu;
        R[S3] = r32(WITH_START) ? (0x10000u - r32(UNIT_LESS)) << (r32(SHIFT) & 31u) : 0;
        v1 = r32(ROUND);
        if (R[S1] & ~v1) R[S1] += v1;
        R[S1] = (uint32_t)((int32_t)R[S1] >> (r32(SHIFT) & 31u)) << (r32(SHIFT) & 31u);
        tbl = r32(TABLE);
        if (r32(tbl) & 0x40000000u) {
            R[S2] = 0;
            goto picked;
        }
        DEAD(NO_V0);
        CALL(8005AB6C, 0, 8005B3F8);
        s1 = R[S1];
        n = r32(COUNT);
        i = (uint32_t)R[S0];
        a0 = (i << 3) + r32(TABLE);
        found = 0;
        if ((int32_t)i < (int32_t)n) {
            for (;;) {
                v1 = r32(a0);
                if ((v1 & 0x40000000u) || ((v1 & 0x80000000u) && !(r32(a0 + 4) < s1))) { R[S2] = i; found = 1; break; }
                i++;
                a0 += 8;
                if (!((int32_t)i < (int32_t)n)) break;
            }
            R[S0] = i;
        }
        (void)found;
    picked:
        R[V0] = 0xFFFFFFFFu;
        if (R[S2] == 0xFFFFFFFFu) goto leave;
        R[S0] = R[S2] << 3;
        a3 = r32(TABLE);
        a2 = R[S0] + a3;
        v1 = r32(a2);
        t0 = 0x40000000u;
        s1 = R[S1];
        if (v1 & t0) {
            if (!((int32_t)R[S2] < (int32_t)r32(COUNT))) goto leave;
            if ((r32(a2 + 4) - R[S3]) < s1) goto leave;
            a0 = R[S2] + 1;
            v1 = (a0 << 3) + a3;
            w32(v1, ((r32(a2) & 0x0FFFFFFFu) + s1) | t0);
            w32(v1 + 4, r32(a2 + 4) - s1);
            v0 = r32(a2);
            w32(NEXT, a0);
            w32(a2 + 4, s1);
            R[A0] = a0;
            w32(a2, v0 & 0x0FFFFFFFu);
            DEAD(NO_V0);
            CALL(8005AB6C, 0, 8005B528);
            R[V0] = r32(R[S0] + r32(TABLE));
            goto leave;
        }
        t0 = r32(a2 + 4);
        a0 = 0x0FFF0000u;
        if (s1 < t0) {
            a2 = r32(NEXT);
            if ((int32_t)a2 < (int32_t)r32(COUNT)) {
                uint32_t e = (a2 << 3) + a3, x0, x1;
                a0 = 0x80000000u;
                v1 = (v1 + s1) | a0;
                x0 = r32(e);
                x1 = r32(e + 4);
                w32(e, v1);
                w32(e + 4, t0 - s1);
                w32(NEXT, a2 + 1);
                w32(e + 8, x0);
                w32(e + 0xC, x1);
                a0 = 0x0FFF0000u;
            }
        }
        v1 = r32(TABLE);
        R[S0] = R[S2] << 3;
        v1 += R[S0];
        v0 = r32(v1);
        w32(v1 + 4, R[S1]);
        w32(v1, v0 & (a0 | 0xFFFFu));
        R[A0] = a0 | 0xFFFFu;
        DEAD(NO_V0);
        CALL(8005AB6C, 0, 8005B5DC);
        R[V0] = r32(R[S0] + r32(TABLE));
    leave:
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}
