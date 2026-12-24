/* The game's random number and what picks a variant of the level's music with it (USA 80032160, 80030940). */
#include "parts.h"
#include "n_object.h"

/* A random number from 0 to a0 - 1 (0 when a0 is 0). The game's seed (gp + 0x160) is moved on by the usual
 * multiply and add; the number taken from it goes through a division by a constant, which compiled code does by
 * multiplying, and a remainder (USA 80032160). */
int random_below(void)
{
    uint32_t n = R[A0], seed, a0, t, v1;
    SPARE(COMPILED);
    if (n == 0) { R[V0] = 0; return 1; }
    seed = (uint32_t)((int32_t)r32(R[GP] + 0x160u) * (int32_t)0x41C64E6D) + 0x3039u;
    w32(R[GP] + 0x160u, seed);
    a0 = (uint32_t)(((uint64_t)seed * 0x88888889u) >> 32) >> 3;
    t = (uint32_t)(((uint64_t)a0 * 0x21u) >> 32);
    t = (t + ((a0 - t) >> 1)) >> 26;
    v1 = a0 - ((t << 27) - t);
    if ((int32_t)v1 < 0) v1 = 0u - v1;
    R[V0] = (int32_t)n == -1 ? 0 : (uint32_t)((int32_t)v1 % (int32_t)n);
    return 1;
}

/* Which of a level's pieces of music to start: a0 where the name goes; a name of five letters is made from six bytes
 * kept at 0x800609CC with a random digit (80032160 over what the finder, 800122E4, found for the level: 0 means none) and the
 * level's own letter (80012224), then the game's name-to-number (800120AC). With nothing found the name is 0x6396347F,
 * and the music's flag at 0x80068F3C cleared unless the mode word is 2 (USA 80030940). */
uint32_t music_variant_picked(uint32_t pc)
{
    uint32_t sp, i;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x18, 4);
        R[S3] = R[A0];
        R[S2] = 0x80061030u;
        R[A0] = R[S2]; R[A1] = 0x13;
        DEAD(NO_V0);
        CALL(800122E4, 2, 80030970);
        sp = R[SP];
        R[S0] = R[V0];
        R[S1] = sp + 0x10u;
        for (i = 0; i < 6; i++) mem_w8(sp + 0x10 + i, mem_r8(0x800609CCu + i));
        R[A0] = sp + 0x16u; R[A1] = 0; R[A2] = 2;
        DEAD(NO_V0);
        CALL(80048100, 3, 800309B0);
        sp = R[SP];
        if (R[S0] == 0) {
            w32(R[S3], 0x6396347Fu);
            if (r32(0x80060ABCu) != 2) w32(0x80068F3Cu, 0);
            goto out;
        }
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(80032160, 1, 800309E4);
        sp = R[SP];
        mem_w8(sp + 0x12, R[V0] + 0x30u);
        R[A0] = r32(R[S2] + 4);
        DEAD(NO_V0);
        CALL(80012224, 1, 800309F4);
        sp = R[SP];
        mem_w8(sp + 0x13, R[V0]);
        R[A0] = R[S1];
        DEAD(NO_V0);
        CALL(800120AC, 1, 80030A00);
        w32(R[S3], R[V0]);
        w32(R[S2] + 0x24, 0xFFFFFFFFu);
        w32(0x8006909Cu, 3);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x30, 0x18, 4);
    default:
        return leave_it(pc);
    }
}
