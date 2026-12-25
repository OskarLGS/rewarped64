/* The plan of what stands around the hero, before he is moved against it (USA 8002EC2C, 8003B874 and 8003BBF0): 32 by
 * 32 places seen from above, a bit each, that are taken. It is drawn from the list of pieces of the level that touch
 * him (tree_searched, n_tree_search.c): round the outline of each, every 8 places, a disc of his own thickness is
 * stamped. What is left free is where his middle can be. Later the way out of a taken place is looked for there
 * (8002E4F0, n_plan_things.c).
 *
 * In the scratchpad: the plan at 0x100, the disc at 0x380, and at 0x180 a bit for each place a disc has been stamped
 * at, two words a row since they can be outside. */
#include "parts.h"
#include "n_object.h"

/* The first two games know fewer kinds of piece, and the first has more that he only collides with at times (docs/12). */
#ifndef R64_FIRST_GAMES
#define EDITION 3
#elif !defined R64_SMALL
static int edition = 3;
#define EDITION edition
#elif defined R64_OLD_PAGES
#define EDITION 1
#else
#define EDITION 2
#endif

enum { PLAN = 0x1F800100, STAMPED = 0x1F800180, DISC = 0x1F800380, FAR_OUT = 32 };

static void stamp(int32_t x, int32_t y)
{
    uint32_t at = STAMPED + (uint32_t)(y + FAR_OUT) * 8 + (x >= 0 ? 4 : 0), bit = 1u << (x & 31), row = y < 0 ? (uint32_t)-y : 0, end = y < 0 ? 32 : 32 - (uint32_t)y;
    uint32_t to = PLAN + (y < 0 ? 0 : (uint32_t)y) * 4;
    if (r32(at) & bit) return;
    w32(at, r32(at) | bit);
    for (; row < end; row++, to += 4) w32(to, r32(to) | (x < 0 ? r32(DISC + row * 4) << -x : r32(DISC + row * 4) >> x));
}

/* One side of an outline: from one corner towards the other, every 8 places, in the plan or near it. across: along x. */
static void side(int32_t fixed, int32_t from, int32_t to, int across)
{
    int32_t step = from < to ? 8 : -8;
    if (fixed <= -FAR_OUT || fixed >= FAR_OUT) return;
    for (; step > 0 ? from < FAR_OUT && from < to : from > -FAR_OUT && from > to; from += step)
        if (from > -FAR_OUT && from < FAR_OUT) { if (across) stamp(from, fixed); else stamp(fixed, from); }
}

/* pieces: the list; zone: the corner its places are counted from. The heights say who stands in his way: feet and head
 * for walls, `roof` for what hangs, `step` for what he can walk up. All: also pieces he only collides with at times. */
static void walls_drawn(uint32_t pieces, uint32_t zone, uint32_t all, int32_t step, int32_t head, int32_t feet, int32_t x, int32_t z)
{
    uint32_t a, b, i, size[3] = { 0, 0, 0 }, cuts[3] = { 0, 0, 0 };

    for (;; pieces += 8) {
        int32_t from[3], to[3];
        uint32_t deep, kind, what;
        a = r32(pieces); b = r32(pieces + 4);
        if ((a & 0xFFFF) == 0xFFFF) return;
        if (!(a & 0xFFFF)) { /* the pieces of another zone: its sides, and how many times each can be cut */
            size[0] = a >> 16 << 8; size[1] = (b & 0xFFFF) << 8; size[2] = b >> 16 << 8;
            pieces += 8;
            a = r32(pieces); b = r32(pieces + 4);
            cuts[0] = a >> 16; cuts[1] = b & 0xFFFF; cuts[2] = b >> 16;
            continue;
        }
        deep = a & 7;
        from[0] = (int32_t)a >> 16; from[1] = (int16_t)b; from[2] = (int32_t)b >> 16;
        for (i = 0; i < 3; i++) {
            from[i] = i32(zone + i * 4) + from[i] * 16;
            to[i] = from[i] + (int32_t)(size[i] >> (cuts[i] < deep ? cuts[i] : deep));
        }
        kind = a >> 3 & 7; what = a >> 6 & 0x3F;
        if (kind == 3 || kind == 4) continue;
        if (kind == 1 || (EDITION == 3 && kind == 5)) { if (!(step < to[1] && from[1] < feet)) continue; }
        else if (EDITION == 3 && kind == 6) { if (!(from[1] < step && head < to[1])) continue; }
        else if ((what && what < (EDITION == 1 ? 0x27u : 0x1Bu) && !all) || !(head < to[1] && from[1] < feet)) continue;
        w32(0x1F8000E0, all); w32(0x1F8000E4, step);
        for (i = 0; i < 3; i += 2) {
            from[i] = (int32_t)((uint32_t)(from[i] - (i ? z : x)) << 2) >> 13;
            to[i] = (int32_t)((uint32_t)(to[i] - (i ? z : x)) << 2) >> 13;
        }
        side(from[2], from[0], to[0], 1);
        side(to[0], from[2], to[2], 0);
        side(to[2], to[0], from[0], 1);
        side(from[0], to[2], from[2], 0);
    }
}

static void registers_kept(void) { uint32_t i; for (i = 0; i < 16; i++) w32(0x1F800000 + i * 4, R[S0 + i]); } /* where the original leaves its caller's */

int walls_on_plan(void)
{
    uint32_t sp = R[SP];
    registers_kept();
    walls_drawn(R[A0], R[A1], R[A2], (int32_t)R[A3], i32(sp + 0x10), i32(sp + 0x14), i32(sp + 0x18), i32(sp + 0x1C));
    SPARE(COMPILED | NO_V0);
    return 1;
}

#ifdef R64_FIRST_GAMES
#ifdef R64_SMALL
#define AS_IN(which) return walls_on_plan()
#else
#define AS_IN(which) edition = which; walls_on_plan(); edition = 3; return 1
#endif
int first_walls_on_plan(void) { AS_IN(1); }
int second_walls_on_plan(void) { AS_IN(2); }
#endif

/* s0 the hero, s1 where he would be, s2 the list of pieces with the zone at 0x1008. */
uint32_t walls_around(uint32_t pc)
{
    uint32_t i, a, f;
    switch (pc) {
    case 0:
        frame_in(0x68, 0x50, 4);
        R[S1] = R[A0]; R[S3] = R[A1]; R[S0] = R[A2]; R[S2] = R[A3];
        if (!(r32(r32(r32(0x80065D5C) + 0x10) + 0x2DC) & 0x100000)) {
            a = r32(R[GP] + 0x264);
            for (i = 0; i < 0x80; i += 4) w32(a + i, 0);
            a = r32(R[GP] + 0x260);
            for (i = 0; i < 0x200; i += 4) w32(a + i, 0);
            a = r32(R[S0] + O_AT + 4);
            R[RA] = 0x8002ED14u;
            registers_kept();
            w32(R[SP] + 0x14, f = r32(R[S1] + 4) + r32(r32(R[S0] + O_RECORD) + 0x40));
            w32(R[SP] + 0x18, r32(R[S1])); w32(R[SP] + 0x1C, r32(R[S1] + 8));
            walls_drawn(R[S2], R[S2] + 0x1008, r32(R[S0] + O_MODE) - 2 < 3 ? 2 : r32(R[S0] + 0xB0) & 2, (int32_t)(a + r32(R[GP] + 0x148)),
                        (int32_t)a + 0x3200, (int32_t)f, i32(R[S1]), i32(R[S1] + 8));
            f = r32(0x80067A28);
            if ((r32(G_FLAGS) & 0x4000000) && (f & 0x20000) && (!(f & 0x40000) || (r32(R[S0] + O_STATE) & 0x2000000))) {
                R[A0] = R[S1]; R[A1] = 0; R[A2] = 0x40;
                w32(R[SP] + 0x10, r32(R[S0] + O_AT + 4) + 0x3200);
                CALL(8002F678, 3, 8002ED70);
            }
        }
        R[A0] = R[S1]; R[A1] = R[S3]; R[A2] = R[S0]; R[A3] = R[S2];
        w32(R[SP] + 0x10, 1);
        CALL(8002E4F0, 4, 8002ED8C);
        return frame_out(0x68, 0x50, 4);
    default:
        return leave_it(pc);
    }
}
