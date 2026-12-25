/* The plan of what stands around the hero, before he is moved against it (USA 8002EC2C, 8003B874 and 8003BBF0): 32 by
 * 32 places seen from above, a bit each, that are taken. It is drawn from the list of pieces of the level that touch
 * him (tree_searched, n_tree_search.c): round the outline of each, every 8 places, a disc of his own thickness is
 * stamped. What is left free is where his middle can be. Later the way out of a taken place is looked for there
 * (8002E4F0, n_plan_things.c).
 *
 * In the scratchpad: the plan at 0x100, the disc at 0x380, and at 0x180 a bit for each place a disc has been stamped
 * at, two words a row since they can be outside. */
#include "n_plan.h"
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

/* pieces: the list; zone: the corner its places are counted from. The heights say who stands in his way: feet and head
 * for walls, `roof` for what hangs, `step` for what he can walk up. All: also pieces he only collides with at times. */
static void walls_drawn(uint32_t pieces, uint32_t zone, uint32_t all, int32_t step, int32_t head, int32_t feet, int32_t x, int32_t z)
{
    const int32_t zone_x = i32(zone) - x, zone_y = i32(zone + 4), zone_z = i32(zone + 8) - z;
    uint32_t size_x = 0, size_y = 0, size_z = 0, cuts_x = 0, cuts_y = 0, cuts_z = 0;

    for (;; pieces += 8) {
        const uint32_t a = r32(pieces);
        uint32_t b, deep, kind, what;
        int32_t from, to, from_x, from_z, to_x, to_z;
        if ((a & 0xFFFF) == 0xFFFF) return;
        b = r32(pieces + 4);
        if (!(a & 0xFFFF)) { /* the pieces of another zone: its sides, and how many times each can be cut */
            size_x = a >> 16 << 8; size_y = (b & 0xFFFF) << 8; size_z = b >> 16 << 8;
            pieces += 8;
            b = r32(pieces + 4);
            cuts_x = r32(pieces) >> 16; cuts_y = b & 0xFFFF; cuts_z = b >> 16;
            continue;
        }
        kind = a >> 3 & 7; what = a >> 6 & 0x3F;
        if (kind == 3 || kind == 4) continue;
        deep = a & 7;
        from = zone_y + (int32_t)(int16_t)b * 16;
        to = from + (int32_t)(size_y >> (cuts_y < deep ? cuts_y : deep));
        if (kind == 1 || (EDITION == 3 && kind == 5)) { if (!(step < to && from < feet)) continue; }
        else if (EDITION == 3 && kind == 6) { if (!(from < step && head < to)) continue; }
        else if ((what && what < (EDITION == 1 ? 0x27u : 0x1Bu) && !all) || !(head < to && from < feet)) continue;
        w32(0x1F8000E0, all); w32(0x1F8000E4, step);
        from_x = zone_x + ((int32_t)a >> 16) * 16; from_z = zone_z + ((int32_t)b >> 16) * 16;
        to_x = from_x + (int32_t)(size_x >> (cuts_x < deep ? cuts_x : deep)); to_z = from_z + (int32_t)(size_z >> (cuts_z < deep ? cuts_z : deep));
        from_x = (int32_t)((uint32_t)from_x << 2) >> 13; to_x = (int32_t)((uint32_t)to_x << 2) >> 13;
        from_z = (int32_t)((uint32_t)from_z << 2) >> 13; to_z = (int32_t)((uint32_t)to_z << 2) >> 13;
        side_stamped(from_z, from_x, to_x, 1);
        side_stamped(to_x, from_z, to_z, 0);
        side_stamped(to_z, to_x, from_x, 1);
        side_stamped(from_x, to_z, from_z, 0);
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
