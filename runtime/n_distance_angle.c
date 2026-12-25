/* A cheap length across three numbers and an angle from a vector (USA 80031A54, 80031E84). Names are guesses. */
#include "parts.h"
#include "n_object.h"

/* A cheap length of the way between two places in all three directions: the longest of the three differences plus a
 * quarter of the other two added (rounded towards zero). Compiled leaf: v1, hi and lo not compared (USA 80031A54). */
int distance_cheap_3d(void)
{
    uint32_t p = or_low(R[A0]), q = or_low(R[A1]);
    uint32_t dx = r32(p) - r32(q), dy = r32(p + 4) - r32(q + 4), dz = r32(p + 8) - r32(q + 8);
    uint32_t x = (int32_t)dx < 0 ? 0u - dx : dx, y = (int32_t)dy < 0 ? 0u - dy : dy, z = (int32_t)dz < 0 ? 0u - dz : dz, sum, big;
    SPARE(COMPILED);
    if (!((int32_t)x < (int32_t)y) && !((int32_t)x < (int32_t)z)) { big = x; sum = y + z; }
    else if (!((int32_t)y < (int32_t)x) && !((int32_t)y < (int32_t)z)) { big = y; sum = x + z; }
    else { big = z; sum = y + x; }
    R[V0] = big + (uint32_t)((int32_t)(sum + ((int32_t)sum < 0 ? 3u : 0u)) >> 2);
    return 1;
}

/* The angle a vector at a1 (x, y, z) turns the object towards, as the game's angle-from-two-numbers (8004F794) sees it from
 * the vector's x and z turned about: when that is within a quarter turn of a2 (4,096ths of a turn) the answer is built
 * from the vector's own angle (+4) and the two sines of its opposite (8003C364, 8003C2F0); else -0x400. Stored at
 * a0 (+0 the angle, +4 the vector's own, +8 zero) (USA 80031E84). */
uint32_t angle_turned_to(uint32_t pc)
{
    int32_t d, a, b;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 6);
        R[S3] = R[A0]; R[S5] = R[A1]; R[S0] = R[A2];
        R[S4] = 0u - r32(R[S5]);
        R[S2] = 0u - r32(R[S5] + 8);
        R[A0] = R[S4]; R[A1] = R[S2];
        DEAD(NO_V0);
        CALL(8004F794, 2, 80031ECC);
        R[S1] = R[V0] & 0xFFF;
        R[S0] &= 0xFFF;
        d = (int32_t)(R[S1] - R[S0]);
        if (d > 0x800) d -= 0x1000;
        else if (d < -0x800) d += 0x1000;
        w32(R[S3] + 4, R[S1]);
        if ((uint32_t)(d + 0x400) < 0x801u) {
            R[S1] = 0u - R[S1];
            R[A0] = R[S1];
            DEAD(NO_V0);
            CALL(8003C364, 1, 80031F14);
            R[A0] = R[S1]; R[S0] = R[V0];
            DEAD(NO_V0);
            CALL(8003C2F0, 1, 80031F20);
            a = ((int32_t)R[S2] >> 8) * (int32_t)R[S0];
            b = ((int32_t)R[S4] >> 8) * (int32_t)R[V0];
            R[A0] = R[S1];
            R[S0] = (uint32_t)((a >> 4) - (b >> 4));
            DEAD(NO_V0);
            CALL(8003C2F0, 1, 80031F50);
            R[A0] = R[S1];
            DEAD(NO_V0);
            CALL(8003C364, 1, 80031F58);
            R[A0] = r32(R[S5] + 4); R[A1] = R[S0];
            DEAD(NO_V0);
            CALL(8004F794, 2, 80031F64);
            R[V0] &= 0xFFF;
        } else {
            R[V0] = 0xFFFFFC00u;
        }
        w32(R[S3], R[V0]);
        w32(R[S3] + 8, 0);
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 6);
    default:
        return leave_it(pc);
    }
}
