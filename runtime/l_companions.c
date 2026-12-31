/* Small things that go along with another object, sparkling round it or flying off it: each is given a few chance numbers by
 * the script (what the interpreter answers sits on top of the stack) and is held at its owner's place (docs/11, "The code of
 * the level files"). The piece is in 37 level files. Written by hand from piece 86DD77F0D5C131F6. */
#include "disc.h"
#include "stretch.h"

enum { O_OWNER = 0x50, O_COUNT = 0xE4, O_PICTURES = 0xEC, O_WHICH = 0x120, O_KIND_OF = 0x118, O_AIM = 0x94, O_AIM_UP = 0x98 };

/* x * a / b for a number made up of the clock, as the script makes its chance: a turn of the clock that many long */
static inline uint32_t share_of_clock(int32_t *part, int32_t long_of)
{
    *part = i32(S_PICTURE) % long_of;
    return (uint32_t)(0x1000 * *part / long_of);
}
/* A number the script was given on the stack, scaled: by 4,096 */
static inline uint32_t scaled(uint32_t v, uint32_t by) { return sar(v * by, 12); }
static inline void all_sizes(uint32_t o, uint32_t v) { put(O_SIZE + 8, v); put(O_SIZE + 4, v); put(O_SIZE, v); }

/* Thrown about from a place by the clock: three chance numbers, kept apart in the frame's variable and the stack */
void thrown_about(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    int32_t part;
    uint32_t v;
    switch (at) {
    case 0x000:
        w32(OWN(0), 0); stack_moves(1);
        v = share_of_clock(&part, PAL(0x78, 0x64));
        w32(R[S6], v); w32(OWN(0), (uint32_t)part); stack_moves(1);
        GO(0x05C);
    case 0x064:
        v = scaled(r32(TOP), 0u - 0x38) + game(0xA4);
        w32(TOP, (uint32_t)(0x1000 * i32(OWN(0)) / PAL(0x78, 0x64)));
        put(O_TURN + 8, v); put(O_TURN + 4, v);
        GO(0x0C4);
    case 0x0CC:
        v = get(0x188) + scaled(r32(TOP), 0x2800);
        w32(TOP, share_of_clock(&part, PAL(0x45, 0x39)));
        put(O_AT, v); w32(OWN(0), (uint32_t)part);
        GO(0x134);
    case 0x13C:
        v = scaled(r32(TOP), 0u - 0x38);
        w32(TOP, (uint32_t)(0x1000 * i32(OWN(0)) / PAL(0x45, 0x39)));
        put(O_TURN, v);
        GO(0x184);
    case 0x18C:
        put(O_AT + 4, get(0x18C) + scaled(r32(TOP), 0x7800));
        stack_moves(-2);
        DONE;
    }
}

/* Each is made at its owner, the same size at its turn of the clock */
void sparkle_made(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    int32_t part;
    uint32_t v, t;
    switch (at) {
    case 0x8A0: case 0x9B4: {
        const uint32_t who = get(O_OWNER), count = get(O_COUNT);
        const uint32_t x = r32(who + O_AT), y = r32(who + O_AT + 4), z = r32(who + O_AT + 8);
        if (at == 0x8A0) {
            const uint32_t turn = game(0xA0), up = game(0xA4);
            push2(count, (uint32_t)((int32_t)count / PAL(0xC, 0xA)));
            put(O_AT, x); put(O_AT + 4, y); put(O_AT + 8, z); put(O_TURN, turn); put(O_TURN + 8, up); put(O_TURN + 4, up);
            GO(0x908);
        }
        push2(0, (uint32_t)((int32_t)count / PAL(0xC, 0xA)));
        put(O_AT, x); put(O_AT + 4, y); put(O_AT + 8, z);
        GO(0xA04);
    }
    case 0x910:
        v = r32(TOP);
        w32(TOP, share_of_clock(&part, PAL(0x5A, 0x4B)));
        all_sizes(o, v); put(0xD8, (uint32_t)part);
        GO(0x960);
    case 0x968: case 0xA88:
        mem_w16(o + O_COLOUR, scaled(r32(TOP), 0x333) + 0x333);
        stack_moves(-1);
        DONE;
    case 0xA0C:
        v = r32(TOP); all_sizes(o, v);
        stack_moves(-1);
        GO(0xA30);
    case 0xA38:
        w32(R[S6], share_of_clock(&part, PAL(0x5A, 0x4B))); put(0xD8, (uint32_t)part);
        stack_moves(1);
        GO(0xA80);
    case 0xAC8:
        if (get(O_IS) & 0x20) { /* first time: the size to start from */
            put(O_KIND_OF, 0x12C);
            put(O_SIZE, 0); put(O_SIZE + 4, 0); put(O_SIZE + 8, 0);
            put(0x19C, 0x4800); put(0x1A0, 0);
            put(O_WHICH, (get(O_WHICH) & 0xFFFF00FFu) | 0x600);
        }
        t = game(0xA4);
        push2(get(0x19C), 0x1000);
        put(O_TURN + 8, t); put(O_TURN + 4, t); put(O_TURN, game(0xA0));
        GO(0xB64);
    case 0xB6C:
        v = r32(TOP);
        w32(R[S6], PAL(0x155, 0x199)); w32(TOP, 0x1000);
        all_sizes(o, v);
        stack_moves(1);
        GO(0xB9C);
    case 0xBA4:
        v = r32(TOP);
        mem_w16(o + O_COLOUR, v);
        t = get(O_SIZE);
        put(0x1A0, v);
        stack_moves(-1);
        if (get(0x19C) != t) DONE;
        GO(0xBE0);
    case 0xBE8: put(0x19C, 0); DONE;
    }
}

/* Through its pictures, round and round, as often as it is told */
void pictures_round(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    /* the same code twice, the second a little farther on */
    const uint32_t shift = at >= 0x10DC ? 0x3D0 : 0;
    switch (at - shift) {
    case 0xD0C: w32(OWN(0), 0); stack_moves(1); GO(0xD28 + shift);
    case 0xD30: w32(OWN(0), r32(TOP) + 4); stack_moves(-1); GO(0xD50 + shift);
    case 0xD58: put(O_PICTURES, r32(TOP) << 8); stack_moves(-1); GO(0xD78 + shift);
    case 0xD80: break;
    case 0xDA8:
        v = get(O_PICTURES) + 0x100;
        put(O_PICTURES, (int32_t)v > PAL(0x1D00, 0x1800) ? 0 : v);
        break;
    }
    if (r32(OWN(0))) { w32(OWN(0), r32(OWN(0)) - 1); GO(0xDA0 + shift); }
    stack_moves(-1);
    DONE;
}

/* What it does at each picture: aimed up and across by what the script gives it, sized from its count, and held at its owner's
 * place, which it keeps while the rest moves */
void follows_its_owner(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, owner;
    /* the same code twice, the second 0x3D8 farther on */
    const uint32_t shift = at >= 0x11D8 ? 0x3D8 : 0;
    switch (at - shift) {
    case 0xE00:
        if (!(get(O_IS) & 0x20)) break;
        GO(0xE1C + shift);
    case 0xE24: w32(TOP, sar((0xCCC + r32(TOP)) * 0x2E, 8)); GO(0xE4C + shift);
    case 0xE58: w32(TOP, (shift ? 0xAE1u : 0x51Eu) + r32(TOP)); GO(0xE70 + shift);
    case 0xE78:
        owner = get(O_OWNER);
        v = r32(owner + O_KIND_OF) + (shift ? 0x50u : 0u - 0xA);
        put(O_COUNT, r32(owner + O_COUNT)); put(O_KIND_OF, v);
        put(O_WHICH, (((get(O_WHICH) & 0xFFFFFF00u) | 5) & 0xFFFF00FFu) | 0x600);
        w32(R[S6], game(0xA4));
        stack_moves(1);
        GO(0xEE0 + shift);
    case 0xEE8:
        v = r32(R[S6] - 8) + (0x471 - r32(TOP)) - 0x400;
        w32(R[S6] - 8, game(0xA0)); put(O_TURN + 4, v);
        stack_moves(-1);
        GO(0xF2C + shift);
    case 0xF34:
        v = r32(R[S6] - 8) + (0x2AA - r32(TOP));
        put(O_TURN, 0); put(O_TURN + 8, v);
        stack_moves(-2);
        GO(0xF68 + shift);
    case 0xF70:
        v = pop();
        if (v) GO(0xF8C + shift);
        put(O_AIM, 0); put(O_AIM_UP, 0);
        GO(0xFF4 + shift);
    case 0xF94: put(O_AIM, PAL(0x22, 0x28) - r32(TOP)); stack_moves(-1); GO(0xFB4 + shift);
    case 0xFBC: put(O_AIM_UP, PAL(0x22, 0x28) - r32(TOP)); stack_moves(-1); GO(0xFF4 + shift);
    case 0xFFC: if (pop()) GO(0x1018 + shift); GO(0x1048 + shift);
    case 0x1020: mem_w16(o + O_COLOUR, 0x400 + r32(TOP)); stack_moves(-1); goto sized;
    case 0x1050: mem_w16(o + O_COLOUR, 0x800 + r32(TOP)); stack_moves(-1);
sized:
        all_sizes(o, sar(0x60 * get(O_COUNT), 8));
    }
    /* the end of each: kept at the owner's place, with the aim added to the turn */
    owner = get(O_OWNER);
    v = r32(owner + O_AT); const uint32_t y = r32(owner + O_AT + 4), z = r32(owner + O_AT + 8);
    const uint32_t across = get(O_TURN + 4) + get(O_AIM), up = get(O_TURN + 8) + get(O_AIM_UP);
    put(O_AT, v); put(O_AT + 4, y); put(O_AT + 8, z); put(O_TURN + 4, across); put(O_TURN + 8, up);
    DONE;
}
