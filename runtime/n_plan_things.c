/* What else stands round the hero, put on the same plan as the walls (USA 8002E4F0, called by n_walls.c): the things of
 * the level that can be touched (a list of records at 0x80069228, counted at 0x80068EF4). Each one whose box meets the
 * box the hero would fill is looked at; the ones he may be pushed by or stand on empty the place on the plan where he is
 * (so that it is not a wall), those that are walls are stamped on it as outlines (the same 8002D944 as the walls), and
 * the game is told what he touches (8001B328).
 *
 * Arguments: a0 where he is, a1 where he would be, a2 him, a3 the zone (a counter at 0x1050 of it), and in the caller's
 * frame a flag that says whether to stamp and tell, or only look. In its own frame, as the original keeps them: the box
 * from 0x18 (his box moved by his place), the same widened at 0x30, the corners of the thing at 0x48. */
#include "parts.h"
#include "n_object.h"

enum { COUNT = 0x80068EF4, THINGS = 0x80069228, F_TELL = 0xB8 };
#define AT(o) (R[SP] + (o))

/* A distance of the world in cells of the plan: times 4, divided by 0x2000, rounded towards 0. */
static int32_t cells(uint32_t d)
{
    d <<= 2;
    if ((int32_t)d < 0) d += 0x1FFF;
    return (int32_t)d >> 13;
}

static int32_t lower(int32_t a, int32_t b) { return a < b ? a : b; }
static int32_t higher(int32_t a, int32_t b) { return a < b ? b : a; }

uint32_t things_on_plan(uint32_t pc)
{
    uint32_t x, z, rec, hero, plan, mask;
    int32_t xc, zc, zmax;
    switch (pc) {
    case 0:
        frame_in(0xA8, 0x80, 9);
        w32(AT(0xA8), R[A0]); w32(AT(0xB0), R[A2]);
        w32(AT(0x64), !((r32(r32(r32(0x80065D5C) + 0x10) + 0x2DC) >> 20) & 1));
        x = r32(R[A0]); z = r32(R[A0] + 8);
        w32(AT(0x68), x); w32(AT(0x6C), z);
        if (!r32(COUNT)) { R[V0] = 0; goto leave; }
        w32(AT(0x70), r32(R[A2] + 0x58));
        zc = cells(r32(R[A1] + 8) - z) + 16;
        xc = cells(r32(R[A1]) - x) + 16;
        w32(AT(0x78), (uint32_t)zc);
        w32(AT(0x74), (uint32_t)xc);
        if ((uint32_t)xc < 32 && zc >= 0 && zc < 32) {
            mask = 0x80000000u >> xc;
            w32(AT(0x74), mask);
            w32(AT(0x7C), r32(r32(R[GP] + 0x264) + zc * 4) & mask);
        } else {
            w32(AT(0x74), 0); w32(AT(0x78), 0); w32(AT(0x7C), 0);
        }
        /* his box where he would be, then the same grown to take in what is near him */
        rec = r32(R[A2] + 8);
        w32(AT(0x18), r32(R[A0]) + r32(rec + 0x30));
        w32(AT(0x1C), r32(R[A0] + 4) + r32(rec + 0x34));
        w32(AT(0x20), r32(R[A0] + 8) + r32(rec + 0x38));
        w32(AT(0x24), r32(R[A0]) + r32(rec + 0x3C));
        w32(AT(0x28), r32(R[A0] + 4) + r32(rec + 0x40));
        zmax = (int32_t)(r32(R[A0] + 8) + r32(rec + 0x44));
        w32(AT(0x2C), (uint32_t)zmax);
        w32(AT(0x30), (uint32_t)lower(i32(AT(0x18)), (int32_t)x - 0x7FBC) - 0x6400u);
        w32(AT(0x34), r32(AT(0x1C)));
        w32(AT(0x38), (uint32_t)lower(i32(AT(0x20)), (int32_t)z - 0x7FBC) - 0x6400u);
        w32(AT(0x3C), (uint32_t)higher((int32_t)x + 0x7FBC, zmax) + 0x6400u); /* sic: the original compares x with the depth's far side */
        w32(AT(0x40), r32(AT(0x28)));
        w32(AT(0x44), (uint32_t)higher((int32_t)z + 0x7FBC, zmax) + 0x6400u);
        w32(R[A3] + 0x1050, r32(R[A3] + 0x1050) + 0x100);
        w32(AT(0x60), 0);
        if ((int32_t)r32(COUNT) <= 0) goto finish;
    next_thing:
        R[S5] = r32(THINGS + r32(AT(0x60)) * 4);
        R[S0] = r32(R[S5] + 4);
        R[S8] = r32(R[S5]) & 7;
        R[S7] = R[S8] ? R[S5] + 0x2C : R[S5] + 8;
        if (R[S0] == r32(AT(0x70)) && r32(AT(F_TELL)) && !(i32(AT(0x34)) < i32(R[S7] + 0x10))) goto step;
        R[A0] = AT(0x30); R[A1] = R[S7];
        DEAD(NO_V0);
        CALL(8003191C, 2, 8002E81C);
        if (!R[V0]) goto step;
        if (!r32(AT(0x64))) goto after_stamp;
        if (!(r32(R[S0] + 0xAC) & 0x10000)) goto after_stamp;
        hero = r32(AT(0xB0));
        if ((r32(hero + 0x100) & 0x10) || r32(hero + 0x108) == 5) {
            if (r32(r32(r32(R[S0] + 0xC) + 0x10) + 4) == 0x300 && !(r32(R[S0] + 0xB0) & 0x412)) goto what_it_is;
            if (r32(R[S0] + 0x100) & 0x20) goto what_it_is;
        }
        if (!(r32(hero + 0x100) & 0x4000)) goto not_a_wall;
    what_it_is:
        if (!(r32(R[S0] + 0x100) & 0x4000)) goto after_stamp;
    not_a_wall:
        if (r32(R[S0] + 0xA8) & 0x4000) goto after_stamp;
        if (mem_r16(R[S0] + 0xB6) == 0xE && !(i32(AT(0x34)) < i32(R[S7] + 4))) goto after_stamp;
        plan = r32(R[GP] + 0x264) + r32(AT(0x78)) * 4;
        w32(plan, r32(plan) & ~r32(AT(0x74)));
        if (R[S8] == 0) {
            uint32_t k = r32(R[S0] + 0x128);
            w32(AT(0x48), r32(R[S5] + 8) + k);
            w32(AT(0x4C), r32(R[S5] + 0xC));
            w32(AT(0x50), r32(R[S5] + 0x10) + k);
            w32(AT(0x54), r32(R[S5] + 0x14) - k);
            w32(AT(0x58), r32(R[S5] + 0x18));
            w32(AT(0x5C), r32(R[S5] + 0x1C) - k);
            R[S1] = (uint32_t)cells(r32(AT(0x48)) - r32(AT(0x68)));
            R[S6] = R[S1];
            R[S3] = (uint32_t)cells(r32(AT(0x54)) - r32(AT(0x68)));
            R[S4] = (uint32_t)cells(r32(AT(0x50)) - r32(AT(0x6C)));
            R[S0] = R[S4];
            R[S2] = (uint32_t)cells(r32(AT(0x5C)) - r32(AT(0x6C)));
            R[A0] = R[S1]; R[A1] = R[S4]; R[A2] = R[S3]; R[A3] = R[S2];
            w32(AT(0x10), 1);
            DEAD(NO_V0);
            CALL(8002D990, 5, 8002EA50);
            if (!r32(AT(F_TELL))) goto after_stamp;
            /* the outline of its floor, round the four sides, every 8 cells */
            if ((int32_t)R[S1] < (int32_t)R[S3]) {
                do {
                    R[A0] = R[S1]; R[A1] = R[S0];
                    DEAD(NO_V0);
                    CALL(8002D944, 2, 8002EA74);
                    R[S1] += 8;
                } while ((int32_t)R[S1] < (int32_t)R[S3]);
            }
            R[S1] = R[S3];
            if ((int32_t)R[S0] < (int32_t)R[S2]) {
                do {
                    R[A0] = R[S1]; R[A1] = R[S0];
                    DEAD(NO_V0);
                    CALL(8002D944, 2, 8002EA9C);
                    R[S0] += 8;
                } while ((int32_t)R[S0] < (int32_t)R[S2]);
            }
            R[S0] = R[S2];
            if ((int32_t)R[S6] < (int32_t)R[S1]) {
                do {
                    R[A0] = R[S1]; R[A1] = R[S0];
                    DEAD(NO_V0);
                    CALL(8002D944, 2, 8002EAC4);
                    R[S1] -= 8;
                } while ((int32_t)R[S6] < (int32_t)R[S1]);
            }
            R[S1] = R[S6];
            if ((int32_t)R[S4] < (int32_t)R[S0]) {
                do {
                    R[A0] = R[S1]; R[A1] = R[S0];
                    DEAD(NO_V0);
                    CALL(8002D944, 2, 8002EAEC);
                    R[S0] -= 8;
                } while ((int32_t)R[S4] < (int32_t)R[S0]);
            }
        } else if (R[S8] == 1) {
            R[A0] = R[S5]; R[A1] = AT(0x30); R[A2] = r32(AT(0xA8)); R[A3] = r32(AT(F_TELL));
            DEAD(NO_V0);
            CALL(8002DA74, 4, 8002EB14);
        }
        if (!r32(AT(F_TELL))) goto after_stamp;
        mask = r32(r32(R[GP] + 0x264) + r32(AT(0x78)) * 4) & r32(AT(0x74));
        w32(AT(0x7C), r32(AT(0x7C)) | mask);
        if (!mask) goto after_stamp;
        R[A3] = R[S8] ? 0 : R[S7];
        R[A0] = r32(AT(0xB0)); R[A2] = r32(R[S5] + 4); R[A1] = AT(0x18);
        DEAD(NO_V0);
        CALL(8001B328, 4, 8002EB74);
    after_stamp:
        if (R[S8]) goto step;
        if (!r32(AT(F_TELL))) goto step;
        R[A0] = AT(0x18);
        R[S0] = R[S5] + 8;
        R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(8003191C, 2, 8002EB9C);
        if (!R[V0]) goto step;
        R[A1] = AT(0x18); R[A0] = r32(AT(0xB0)); R[A2] = r32(R[S5] + 4); R[A3] = R[S0];
        DEAD(NO_V0);
        CALL(8001B328, 4, 8002EBB8);
    step:
        w32(AT(0x60), r32(AT(0x60)) + 1);
        if ((int32_t)r32(AT(0x60)) < (int32_t)r32(COUNT)) goto next_thing;
    finish:
        plan = r32(R[GP] + 0x264) + r32(AT(0x78)) * 4;
        R[V0] = r32(plan) | r32(AT(0x7C));
        w32(plan, R[V0]);
    leave:
        SPARE(COMPILED);
        return frame_out(0xA8, 0x80, 9);
    default:
        return leave_it(pc);
    }
}
