/* Things that are sent off, dropped or thrown by something else and that carry on by themselves: they watch how far they are
 * from what they aim at (docs/11, "The code of the level files"), take their colour and size from that, fall with the
 * clock's steps and, in the end, hand over to what made them. The piece is in three level files. Written by hand from piece
 * E975EF5FA5159212. */
#include "disc.h"
#include "stretch.h"

enum { O_OWNER = 0x54, O_BEGAN_AT = 0xFC, O_FLAGS = 0x100, O_FLAG_TEMP = 0xD4, O_REACHED = 0x140, O_KIND_ASKED = 0x144,
       O_FROM_PLACE = 0x44, O_BY = 0x13C, O_BY_SAVED = 0x12C, G_ANGLE = 0xA4, G_LIKE_ME = 0x88 };

static inline uint32_t bit_of(uint32_t n) { return (int32_t)n >= 0 ? 1u << (n & 31) : 1u >> ((0u - n) & 31); }
static inline uint32_t angle_apart(uint32_t a, uint32_t b) { return size_of(sar((a << 20) - (b << 20), 20)); }

/* Three sizes the same */
static inline void sizes_all(uint32_t o, uint32_t v) { put(0x80, v); put(0x7C, v); put(0x78, v); }

/* It begins small, at where it was made, and is of a kind that the script asked for */
static inline void begun(uint32_t o)
{
    sizes_all(o, 0x2000);
    put(O_BEGAN_AT, get(0x64)); put(0x118, 0xA); put(O_FLAGS, 9);
}

/* Its speed from the difference of its place and that of the one that made it */
static inline void speed_from_owner(uint32_t o)
{
    const uint32_t who = get(O_OWNER);
    put(0x84, get(0x60) - r32(who + 0x60));
    put(0x88, get(0x64) - r32(who + 0x64));
    put(0x8C, sar(get(0x68) - r32(who + 0x68), 2));
}

/* A flag of the script that says -1 is seen as 1: kept in a word of the object */
static inline uint32_t is_minus_one(uint32_t o)
{
    const uint32_t v = (get(O_FLAG_TEMP) == 0xFFFFFFFFu);
    put(O_FLAG_TEMP, v);
    return v;
}

/* How far it is from what it aims at, and what the script does about it: far, it stops looking; near, it falls in steps */
void dropped_checks(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, x, w;
    switch (at) {
    case 0x000: case 0x090: case 0x0BC: case 0x0E0: case 0x1BC: case 0x310: GO(0x00C);
    case 0x014:
        v = game(G_ANGLE);
        w = r32(TOP);
        x = get(O_REACHED);
        stack_moves(-1);
        if (0x271 < angle_apart(v, w) && (int32_t)0x1F4000 < (int32_t)x) { put(0xE8, 0); GO(0x088); }
        if ((int32_t)0x5DC000 < (int32_t)x) GO(0x0B4);
        if ((int32_t)0x1F4000 < (int32_t)x) GO(0x0D8);
        if ((int32_t)0xFA000 < (int32_t)x) {
            v = game(G_LIKE_ME);
            put(O_FLAG_TEMP, v);
            if (!v) goto settled_a;
            v = (int32_t)get(O_BY) < 1;
            put(O_FLAG_TEMP, v);
            if (v) goto in_a;
            GO(0x130);
        }
        v = game(G_LIKE_ME);
        put(O_FLAG_TEMP, v);
        if (!v) goto settled_b;
        v = (int32_t)get(O_BY) < 1;
        put(O_FLAG_TEMP, v);
        if (v) goto in_b;
        GO(0x1F8);
    case 0x138:
        if (is_minus_one(o)) goto in_a;
        put(O_FLAG_TEMP, 0);
    in_a:
        v = get(O_FLAG_TEMP);
        if (!v) {
    settled_a:
            v = 0;
        }
        put(O_FLAG_TEMP, v);
        if (!v) GO(0x1B4);
        GO(0x190);
    case 0x1A0:
        put(O_BY, get(O_BY_SAVED));
        GO(0x1B4);
    case 0x200:
        if (is_minus_one(o)) goto in_b;
        put(O_FLAG_TEMP, 0);
    in_b:
        v = get(O_FLAG_TEMP);
        if (!v) {
    settled_b:
            v = 0;
        }
        put(O_FLAG_TEMP, v);
        if (v) GO(0x258);
        /* fall through */
    case 0x268:
        if (at == 0x268) put(O_BY, get(O_BY_SAVED));
        speed_from_owner(o);
        GO(0x2C4);
    case 0x2CC:
        v = r32(TOP);
        stack_moves(-1);
        if ((int32_t)v < 0x23000) w32(get(O_OWNER) + 0x58, o);
        GO(0x308);
    }
}

/* Its colour, as a part of what it has gone, and its size: the number it was given and where it was made go on the stack */
void dropped_colour(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, d;
    switch (at) {
    case 0x3A8: GO(0x3B0);
    case 0x458: GO(0x460);
    case 0x3B8: case 0x468:
        v = r32(TOP);
        w32(R[S6], PAL(0xD55, 0x1000)); w32(TOP, get(O_BEGAN_AT)); put(O_REACHED, v);
        stack_moves(1);
        GO(at == 0x3B8 ? 0x3E0 : 0x490);
    case 0x3E8:
        v = r32(TOP);
        mem_w16(o + 0x22, 0);
        d = get(O_REACHED);
        put(0x64, v);
        stack_moves(-1);
        if ((int32_t)0x9C4000 < (int32_t)d) mem_w16(o + 0x20, 0xE66);
        else {
            const uint32_t n = sar(d, 8) * 0xE66;
            mem_w16(o + 0x20, (int32_t)n / 0x9C40);
        }
        DONE;
    case 0x498:
        v = r32(TOP);
        mem_w16(o + 0x20, 0); mem_w16(o + 0x22, 0x1000);
        put(0x64, v);
        stack_moves(-1);
        GO(0x4BC);
    }
}

/* How one is made: of the kind it is asked to be, big or small, from where; and how it moves about as it goes */
void dropped_made(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w, x;
    switch (at) {
    case 0x6FC:
        put(O_KIND_ASKED, r32(ARG(5)));
        if (get(0xB4) != 0x240004) goto given;
        put(O_KIND_ASKED, 0x200);
        w32(OWN(0), sar(game(0), 8));
        stack_moves(1);
        v = r32(OWN(0));
        if ((int32_t)v < 0x20) put(O_FLAG_TEMP, game(0x234) & bit_of(v));
        else put(O_FLAG_TEMP, game(0x238) & bit_of(v - 0x20));
        w = game(0);
        x = get(O_FLAG_TEMP) | (w == 0x2600) | (w == 0x2500) | (w == 0x2700) | (w == 0x2100) | (w == 0x1F00);
        stack_moves(-1);
        if (!x) GO(0x84C);
        goto given;
    case 0x858:
    given:
        v = r32(ARG(4));
        if (v) put(0x148, v);
        else {
            w32(OWN(0), get(O_KIND_ASKED));
            stack_moves(1);
            w = r32(OWN(0));
            put(0x148, w == 0x300 ? 0 : w == 0x100 ? 0x6100 : 0x6400);
            stack_moves(-1);
        }
        if (!r32(ARG(2))) { begun(o); GO(0x990); }
        put(0x6C, 0); put(0x70, 0); put(0x74, 0);
        put(O_FLAGS, get(O_FLAGS) | 0x10000);
        GO(0x930);
    case 0x938: push(0x7D000); GO(0x954);
    case 0x960: begun(o); GO(0x990);
    case 0x13AC: begun(o); GO(0x13DC);
    case 0x9C8: {
        const uint32_t step = r32(S_STEP);
        const uint32_t vx = get(0x154), vz = get(0x15C), vy = get(0x158);
        const uint32_t px = sar(vx * step, 10) + get(0x60);
        const uint32_t pz = sar(vz * step, 10) + get(0x68);
        const uint32_t py = sar(vy * step, 10) + get(O_BEGAN_AT);
        put(0x60, px); put(0x154, sar(vx * 0xFE, 8));
        put(0x68, pz); put(0x15C, sar(vz * 0xFE, 8));
        put(O_BEGAN_AT, py);
        if (0x36B000 < (int32_t)py) put(0x158, sar(vy * 0xCC, 8));
        DONE;
    }
    }
}

/* Its fall, in five stretches of how far it has gone: lower and lower on the screen, a size by the distance */
void dropped_falls(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, x;
    switch (at) {
    case 0xA80: case 0xB48: case 0xB88: case 0xC0C: case 0xC8C: case 0xDD0:
        put(0x50, game(0x184));
        GO(0xAA0);
    case 0xAA8:
        v = r32(TOP);
        x = get(0x4C) | (get(O_FLAGS) & 8);
        put(O_REACHED, v);
        stack_moves(-1);
        if (!x) { push2(0xFFFC1800, get(O_KIND_ASKED)); GO(0xAFC); }
        /* fall through */
    case 0xB04:
        v = get(O_REACHED);
        if (0x1388000 < (int32_t)v) { put(0x64, get(O_BEGAN_AT)); put(O_FLAGS, 9); put(0xE8, 0); GO(0xB40); }
        if (0x2EE000 < (int32_t)v) { put(0x64, get(O_BEGAN_AT)); put(O_FLAGS, 9); GO(0xB7C); }
        w32(R[S6], get(0xDC) << 6); put(O_FLAGS, 1); stack_moves(1);
        GO(0xFA000 < (int32_t)v ? 0xBCC : 0x50000 < (int32_t)v ? 0xC4C : 0xCBC);
    case 0xBD4: case 0xC54: case 0xCC4:
        v = get(O_BEGAN_AT) - (r32(TOP) << 2);
        if (at != 0xCC4) {
            put(0x64, v);
            stack_moves(-1);
            GO(at == 0xBD4 ? 0xC00 : 0xC80);
        }
        x = (int32_t)get(O_REACHED) < 0x1E000;
        put(0x64, v);
        stack_moves(-1);
        if (x) GO(0xD0C);
        if ((int32_t)r32(get(O_OWNER) + 0x64) < (int32_t)(v + 0xFFFE7000u)) {
            push2(0, get(O_KIND_ASKED) != 0x300);
            GO(0xD74);
        }
        /* fall through */
    case 0xD14: case 0xDB8: GO(0xDC4);
    case 0xD7C:
        v = r32(R[S6] - 4);
        w32(R[S6] - 8, r32(R[S6] - 8) | ((int32_t)v < 0x25800));
        stack_moves(-1);
        GO(0xDB0);
    }
}

/* It goes where the one that made it is, just above and a way off, or with a push of colour and size of its own */
static inline void with_the_owner(uint32_t o)
{
    const uint32_t who = get(O_FROM_PLACE);
    const uint32_t x = r32(who + 0x60), z = r32(who + 0x68), y = r32(who + 0x64);
    const uint32_t up = y + r32(ARG(2)) + 0x11800;
    put(0x9C, x); put(0x60, x);
    put(0xA4, z); put(0x68, z);
    put(0x64, up); put(0xA0, y + 0xFFFE7000u);
}

/* Starts, in the colours and sizes asked, and follows its owner till the owner is done */
void dropped_follows(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0xEE0:
        v = 0x80;
        mem_w16(o + 0x28, v); mem_w16(o + 0x2A, v); mem_w16(o + 0x2C, v);
        mem_w16(o + 0x34, v); mem_w16(o + 0x36, v); mem_w16(o + 0x38, v);
        v = r32(ARG(1));
        sizes_all(o, 0xB33);
        w32(OWN(0), v); put(O_KIND_ASKED, v);
        stack_moves(1);
        v = r32(OWN(0));
        if (v == 0x200) GO(0xF44);
        if (v == 0x300) GO(0xFD0);
        GO(0xFE8);
    case 0xF4C:
#if !LATER_DISC /* on the other two discs it looks like the others */
        v = (((get(0x120) & 0xFFFFFF00u) | 0xA) & 0xFF00FFFFu) | 0x30000;
        mem_w16(o + 0x28, 0xD8); mem_w16(o + 0x2A, 0xD2); mem_w16(o + 0x2C, 9);
        mem_w16(o + 0x2E, 0xF493); mem_w16(o + 0x30, 0x61F); mem_w16(o + 0x32, 0x960);
        mem_w16(o + 0x20, 0x400);
        put(0x120, v);
#endif
        stack_moves(-1);
        with_the_owner(o);
        GO(0x1058);
    case 0xFD8: case 0xFF0:
        stack_moves(-1);
        with_the_owner(o);
        GO(0x1058);
    case 0x1060: put(0x64, get(0x64) + 0xFFFEE800u); GO(0x1080);
    case 0x1088:
        if (!(r32(get(O_FROM_PLACE) + 0x100) & 8)) { with_the_owner(o); GO(0x1058); }
        DONE;
    }
}

/* Its end: where it came to, what it pushes before it, and what it does to the one that made it: it is held lower */
void dropped_ends(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, who;
    switch (at) {
    case 0x13E4:
        if (game(0) == 0x1F00) {
            w32(R[S6] + 0xC, 0); w32(R[S6] + 8, 0xFFFFF800); w32(R[S6] + 4, 0xFFFFF334); w32(R[S6], 0x900);
            stack_moves(4);
            GO(0x1434);
        }
        w32(R[S6] + 0x18, 0x80); w32(R[S6] + 0x14, 0x80); w32(R[S6] + 0x10, 0x80);
        w32(R[S6] + 0xC, 0); w32(R[S6] + 8, 0xFFFFF800); w32(R[S6] + 4, 0xFFFFF334); w32(R[S6], 0);
        stack_moves(7);
        GO(0x1484);
    case 0x143C: case 0x148C:
        who = get(0x4C);
        w32(who + 0x64, r32(who + 0x64) + 0xFFFC1800u);
        GO(0x14B4);
    case 0x14BC:
        v = r32(TOP);
        put(O_REACHED, v);
        stack_moves(-1);
        GO(0x14D8);
    case 0x14E0:
        v = get(O_REACHED);
        if (0x4B000 < (int32_t)v) { put(O_FLAGS, 1); GO(0x150C); }
        put(O_FLAGS, 1);
        if ((int32_t)v < 0x1E000) GO(0x1540);
        v = get(0x64) + 0xFFFE7000u;
        push2(0, (int32_t)r32(get(O_OWNER) + 0x64) < (int32_t)v);
        GO(0x1594);
    case 0x1514: case 0x15AC: GO(0x14B4);
    case 0x1548: case 0x159C: GO(0x15A4);
    }
}
