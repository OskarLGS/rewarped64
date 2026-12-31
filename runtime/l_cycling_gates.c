/* Things that open and close on a count of pictures, and what goes with them (docs/11, "The code of the level files"): the
 * count, taken by a period, says whether the thing waits shut, swings open, stands open or swings shut, and the picture it
 * shows and what it asks the script follow from that. It also drags along what stands on it while it swings, takes a
 * mirror image of its maker, and lifts what stands in its lane. Written by hand from piece 091E7804FE35F8F2, in two level
 * files. */
#include "disc.h"
#include "stretch.h"

enum {
    O_ASKING = 0x12C, O_FLAG = 0xD4, O_NEAR = 0xD8, O_FOLLOWED = 0x54, O_MAKER = 0x44, O_PARENT = 0x50,
    O_SINCE_CARRY = 0xE0, O_NOW = 0xDC, O_IS_NOW = 0xA8, O_ON_IT = 0x58,
    O_START = 0x140, O_PERIOD = 0x144, O_PHASE = 0x148,
    O_SHOWS = 0xE8, O_SHOWN_AT = 0xEC, O_KEEPS = 0xAC, O_LIGHT_OF = 0x174, O_CAUGHT = 0x178, O_IN_LANE = 0x17C,
    O_SIZE_SIGN = 0x78, REVEAL = 0x190000, SWAY = PAL(0x2D, 0x25),
};

/* A signed division as the processor does it, so that nonsense in the registers does not stop the program */
static inline uint32_t divide(uint32_t a, uint32_t b)
{
    if (!b) return (int32_t)a < 0 ? 1u : 0xFFFFFFFFu;
    if (a == 0x80000000u && b == 0xFFFFFFFFu) return a;
    return (uint32_t)((int32_t)a / (int32_t)b);
}
static inline uint32_t remainder_of(uint32_t a, uint32_t b)
{
    if (!b || (a == 0x80000000u && b == 0xFFFFFFFFu)) return b ? 0u : a;
    return (uint32_t)((int32_t)a % (int32_t)b);
}
/* Where it is in its count: the pictures so far, moved on by its phase, round the period */
static inline uint32_t in_the_count(uint32_t o) { return remainder_of(r32(S_PICTURE) + get(O_PHASE), get(O_PERIOD)); }
/* What it shows is of one of two sets, by whether what it keeps is past a limit */
static inline uint32_t shows_from(uint32_t o, uint32_t past, uint32_t before) { return (int32_t)REVEAL < (int32_t)get(O_NEAR) ? get(past) : get(before); }
static inline uint32_t as_picture_place(uint32_t phase) /* a turn of 16 pictures, or of 13 */
{
#ifdef R64_EUR
    return remainder_of(phase << 8, 0xD00);
#else
    return (phase << 8) & 0xFFF;
#endif
}

/* What it leaves for the script to ask about the one it follows: whether it is free of the ground and of being carried */
static inline void ask_if_free(uint32_t o)
{
    const uint32_t who = get(O_FOLLOWED);
    w32(R[S6] - 4, !(r32(who + 0x100) & 0x20) && r32(who + 0x108) == 0);
    w32(R[S6] - 8, 0x6400);
}

/* While it swings it drags along what follows it, a bit less each picture, for 45 pictures after it was last stood on */
static inline void drag_the_follower(uint32_t o)
{
    const uint32_t who = get(O_FOLLOWED), his = r32(who + O_IS_NOW), since = get(O_NOW);
    uint32_t last = get(O_SINCE_CARRY), spent, left, vx, vz;
    if ((his & 1) | (r32(who + 0x100) & 0x04080820) | ((int32_t)(since - last) >= SWAY)) put(O_NEAR, 0);
    if (get(O_ON_IT) ? (get(O_IS_NOW) & 0x4000) : 0) put(O_SINCE_CARRY, since);
    last = get(O_SINCE_CARRY);
    if (!(((last == since) | get(O_NEAR)) ? !(his & 0x01000000) : 0)) return;
    spent = since - last; left = SWAY - spent;
    vx = divide(get(0x84) * left, SWAY);
    vz = divide(get(0x8C) * left, SWAY);
    w32(who + 0x68, r32(who + 0x68) + in_a_picture(vz));
    w32(who + 0x60, r32(who + 0x60) + in_a_picture(vx));
    put(O_NEAR, 0x100);
    w32(who + O_IS_NOW, his | 0x01000000);
}

/* It copies its maker as a reflection: the same place, but turned over about the level of the water */
static inline void copy_the_maker_mirrored(uint32_t o)
{
    const uint32_t m = get(O_MAKER), g = r32(S_GAME), level = r32(g + O_LIGHT_OF);
    const uint32_t kept = get(0x120) & 0xFFFF00FFu;
    put(0x60, r32(m + 0x60)); put(0x64, r32(m + 0x64));
    put(O_SHOWN_AT, r32(m + O_SHOWN_AT)); put(O_SHOWS, r32(m + O_SHOWS));
    put(0x6C, r32(m + 0x6C)); put(0x74, r32(m + 0x74)); put(0x7C, r32(m + 0x7C)); put(0x80, r32(m + 0x80));
    put(0xE4, r32(m + 0xE4));
    put(O_SIZE_SIGN, 0u - r32(m + O_SIZE_SIGN));
    put(0x118, r32(m + 0x118) + r32(g + 0x314));
    put(0x70, 0x400 - sar((r32(m + 0x70) << 20) - (0x400u << 20), 20));
    put(0x68, level - (r32(m + 0x68) - level));
    put(O_KEEPS, r32(m + O_KEEPS) & 0x100000);
    put(0x120, kept);
}

/* Which of the four parts of its count it is in, and for each what it shows and says */
void gate_cycle(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, p, start, period, a, b;
    switch (at) {
    case 0x36C:
        v = r32(TOP); put(O_NEAR, v); stack_moves(-1);
        mem_w16(o + 0x20, (int32_t)v < 0x7D000 ? 0x1000 - divide(v << 12, 0x7D000) : 0);
        p = in_the_count(o);
        w32(OWN(0), p); w32(OWN(1), 0);
        stack_moves(2);
        start = get(O_START); period = get(O_PERIOD);
        if ((int32_t)p >= 0 && (int32_t)p <= (int32_t)start) {
            w32(OWN(1), p);
            if (get(O_ASKING)) GO(0x434);
            goto shut;
        }
        if ((int32_t)p >= (int32_t)start && (int32_t)p <= (int32_t)(start + PAL(0x20, 0x1B))) {
            a = p - start; b = divide(a * PAL(0x1F00, 0x1A00), PAL(0x20, 0x1B));
            w32(OWN(1), a); w32(OWN(2), b);
            stack_moves(1);
            put(O_SIZE_SIGN, size_of(get(O_SIZE_SIGN)));
            put(O_SHOWS, shows_from(o, 0x15C, 0x14C));
            put(O_SHOWN_AT, b);
            if ((int32_t)b >= PAL(0x1300, 0x1000)) {
                if (!get(O_ASKING)) GO(0x598);
                goto swinging_open;
            }
            if (get(O_ASKING)) GO(0x5D0);
            goto swung_shut;
        }
        if ((int32_t)p >= (int32_t)(start + PAL(0x20, 0x1B)) && (int32_t)p <= (int32_t)(period - PAL(0xF, 0xC))) {
            w32(OWN(1), p - (start + PAL(0x20, 0x1B)));
            if (!get(O_ASKING)) GO(0x654);
            goto open;
        }
        if ((int32_t)p >= (int32_t)(period - PAL(0xF, 0xC)) && (int32_t)p <= (int32_t)period) {
            a = p - (period - PAL(0xF, 0xC)); b = divide(a * PAL(0xE00, 0xB00), PAL(0xF, 0xC));
            w32(OWN(1), a); w32(OWN(2), b);
            stack_moves(1);
            if (!get(O_ASKING)) GO(0x774);
            goto closing;
        }
        goto leave;
    case 0x440:
shut:
        put(O_ASKING, 0); put(O_KEEPS, 0x40000);
        put(O_SHOWS, shows_from(o, 0x168, 0x158));
        put(O_SHOWN_AT, as_picture_place(in_the_count(o)));
        goto leave;
    case 0x5A4:
swinging_open:
        put(O_KEEPS, 0x40010);
        stack_moves(-1);
        goto leave;
    case 0x5DC: put(O_ASKING, 0);
swung_shut:
        put(O_KEEPS, 0x40000);
        stack_moves(-1);
        goto leave;
    case 0x660:
open:
        put(O_KEEPS, 0x40010);
        put(O_SIZE_SIGN, size_of(get(O_SIZE_SIGN)));
        put(O_SHOWS, shows_from(o, 0x160, 0x150));
        put(O_SHOWN_AT, as_picture_place(in_the_count(o) - (get(O_START) + PAL(0x20, 0x1B))));
        goto leave;
    case 0x780:
closing:
        put(O_KEEPS, 0x40010);
        put(O_SIZE_SIGN, 0u - size_of(get(O_SIZE_SIGN)));
        put(O_SHOWS, shows_from(o, 0x164, 0x154));
        v = r32(OWN(2));
        stack_moves(-1);
        put(O_SHOWN_AT, v);
leave:
        ask_if_free(o);
        GO(0x840);
    }
    DONE;
}

/* The ways that what it carries and what it follows are looked after, one after the other in the script */
void gate_carries(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x000:
        if (get(O_IS_NOW) & 0x20) DONE;
        v = get(O_ASKING); put(O_FLAG, v);
        if (v) GO(0x30);
        put(O_FLAG, 0);
        GO(0x7C);
    case 0x038:
        if (get(O_FLAG) != 0xFFFFFFFFu) { put(O_FLAG, 1); goto carry; }
        put(O_FLAG, 0);
        GO(0x7C);
    case 0x084:
        v = r32(TOP); stack_moves(-1);
        if ((int32_t)v < 0x1F4000) GO(0xB0);
        __attribute__((fallthrough));
    case 0x0C0:
carry:
        drag_the_follower(o);
        DONE;
    case 0x344: put(0x9C, game(0x94)); put(0xA4, game(0x9C)); GO(0x364);
    case 0x84C:
        put(0xF8, r32(get(O_MAKER) + 0xF8)); put(0xF0, r32(get(O_MAKER) + 0xF0));
        GO(0x86C);
    case 0x874:
        v = get(O_NEAR);
        if (v & 2) DONE;
        put(O_NEAR, v & 1);
        goto copy;
    case 0x9AC: case 0x9CC:
copy:
        if (!((game(0x1DC) & 0x1000) | get(O_NEAR))) { put(O_SHOWS, 0); GO(0x9C4); }
        copy_the_maker_mirrored(o);
        GO(0x9A4);
    case 0xCF8: push(get(O_NOW) << 6); GO(0xD18);
    case 0xD20: put(0x64, get(0xFC) + (r32(TOP) << 2)); stack_moves(-1); DONE;
    }
    DONE;
}

/* A light on it that fades with the time since it was lit; a catch that pulls it to the middle; the lane it lifts what stands in */
void gate_lights(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, c, who, d, rise, dz, lane_lo, lane_hi, near_lo, near_hi, e;
    switch (at) {
    case 0xE80: GO(0xE88);
    case 0xE90:
        if ((int32_t)(get(O_NOW) - get(O_SINCE_CARRY)) >= PAL(0xF, 0xC)) { push2(0, PAL(0x222, 0x28F)); GO(0xED0); }
        push2(0x1000, PAL(0x222, 0x28F));
        GO(0xF14);
    case 0xED8: case 0xF1C:
        v = r32(TOP); stack_moves(-1);
        put(O_LIGHT_OF, v);
        if (!v) DONE;
        GO(0xF3C);
    case 0xF48:
        v = r32(TOP);
        a = (0u - get(0x60)) << 1; b = (0u - get(0x64)) << 1;
        stack_moves(-1);
        put(O_CAUGHT, v);
        put(0x88, divide(b + sar(b, 2), 0xC)); put(0x84, divide(a + sar(a, 2), 0xC));
        DONE;
    case 0xFBC:
        if (!(get(O_IS_NOW) & 0x20)) GO(0x119C);
        put(0x118, 0xFA0);
        GO(0xFE4);
    case 0xFEC:
        put(0x120, (get(0x120) & 0xFFFFFF00u) | 6);
        v = get(0x184);
        put(O_IN_LANE, 0);
        w32(OWN(0), v);
        stack_moves(1);
        switch (v) {
        case 0x000: put(0x78, 0x40E); put(0x7C, 0x40E); break;
        case 0x100: put(0x78, 0x103); put(0x7C, 0x103); put(O_IN_LANE, 1); break;
        case 0x200: put(0x78, 0x103); put(0x7C, 0x103); put(O_IN_LANE, 1); break;
        case 0x300: put(0x78, 0x207); put(0x7C, 0x207); break;
        case 0x400: put(0x78, 0x103); put(0x7C, 0x103); break;
        case 0x500: put(0x78, 0x81); put(0x7C, 0x81); break;
        case 0x600: put(0x78, 0x103); put(0x7C, 0x103); break;
        case 0x700: put(0x78, 0x40E); put(0x7C, 0x40E); break;
        case 0x800: put(0x78, 0x207); put(0x7C, 0x207); break;
        }
        stack_moves(-1);
        GO(0x119C);
    case 0x11A4:
        v = r32(TOP); put(O_LIGHT_OF, v); stack_moves(-1);
        if (!v) { put(O_KEEPS, get(O_KEEPS) | 0x100); DONE; }
        who = get(O_PARENT);
        put(0x60, r32(who + 0x60)); put(0x64, r32(who + 0x64)); put(0x68, r32(who + 0x68));
        put(0x84, r32(who + 0x84)); put(0x88, r32(who + 0x88)); put(0x8C, r32(who + 0x8C));
        GO(0x1200);
    case 0x1208:
        v = r32(TOP);
        a = get(0x188);
        b = get(0x60) + sar(get(0x84) * a, 8);
        c = get(0x64) + sar(get(0x88) * a, 8);
        put(O_CAUGHT, v); put(0x60, b); put(0x64, c);
        stack_moves(-1);
        if (get(O_IN_LANE)) put(0x74, v + 0x200);
        mem_w16(o + 0x20, 0x1000 - get(O_LIGHT_OF));
        put(O_KEEPS, get(O_KEEPS) & 0xFFFFFEFFu);
        DONE;
    case 0x132C:
        who = get(O_FOLLOWED);
        d = r32(who + 0x60) - get(0x60);
        near_lo = get(0x154); near_hi = get(0x158);
        put(0x9C, d);
        if (!((int32_t)d >= (int32_t)near_lo && (int32_t)d <= (int32_t)near_hi)) DONE;
        lane_lo = get(0x14C); lane_hi = get(0x150);
        if ((int32_t)d >= (int32_t)lane_lo && (int32_t)d <= (int32_t)lane_hi) { w32(who + 0x68, get(0x68)); DONE; }
        if ((int32_t)d >= 0) {
            e = d - lane_hi;
            put(0x9C, e);
            put(O_NEAR, divide(sar(e, 8) * sar(get(0x15C), 8), sar(near_hi - lane_hi, 8)) << 8);
        } else {
            e = lane_lo - d;
            put(0x9C, e);
            put(O_NEAR, divide(sar(e, 8) * sar(get(0x15C), 8), sar(lane_lo - near_lo, 8)) << 8);
        }
        dz = r32(who + 0x68) - get(0x68);
        put(0xA4, dz);
        rise = get(O_NEAR);
        if ((int32_t)dz >= 0) { if ((int32_t)rise < (int32_t)dz) w32(who + 0x68, get(0x68) + rise); }
        else if ((int32_t)dz < (int32_t)(0u - rise)) w32(who + 0x68, get(0x68) - rise);
        DONE;
    }
    DONE;
}
