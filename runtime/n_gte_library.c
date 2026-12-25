/* The 3D coprocessor's small calls in the game's library (USA 8004F37C, 8004F514, 8004F544, 8004F674, 8004F6A4,
 * 8004F6C4, 8004F6E4, 8004F704, 8004F724, 8004F734, 8004F764): setting it up, loading its rotation and translation,
 * reading what it left, and two single projections. A matrix here is five words (nine 16-bit numbers, 4,096 being one)
 * and, from +0x14, a translation of three words. The coprocessor's registers 0 to 31 are the data ones, 32 to 63 the
 * control ones (32 + number), as in n_matrix.c. Names and meanings are guesses from what the functions touch. */
#include "parts.h"
#include "n_object.h"

/* Start-up of the coprocessor (USA 8004F37C): the library's 8004F914 is called first (the return address is kept in a
 * word of the game's memory, not on the stack), then the coprocessor is switched on in the processor's status word and
 * its scale factors, screen distance, depth cue and screen offsets are given their first values. */
uint32_t coprocessor_start(uint32_t pc)
{
    enum { KEPT_RA = 0x8005F6A8u };
    switch (pc) {
    case 0:
        w32(KEPT_RA, R[RA]);
        DEAD(NO_V0);
        CALL(8004F914, 0, 8004F38C);
        R[RA] = r32(KEPT_RA);
        cop0_write(12, cpu.cop0[12] | 0x40000000u);
        gte_write(32 + 29, 0x155);
        gte_write(32 + 30, 0x100);
        gte_write(32 + 26, 0x3E8);
        gte_write(32 + 27, 0xFFFFEF9Eu);
        gte_write(32 + 28, 0x01400000u);
        gte_write(32 + 24, 0);
        gte_write(32 + 25, 0);
        R[T0] = 0x01400000u;
        SPARE(COMPILED | NO_V0);
        return R[RA];
    default:
        return leave_it(pc);
    }
}

/* Copies the translation of three words at a1 into the matrix at a0 (+0x14); answers the matrix (USA 8004F514). */
int translation_copied(void)
{
    uint32_t m = R[A0], t = R[A1];
    w32(m + 0x14u, r32(t));
    w32(m + 0x18u, r32(t + 4u));
    w32(m + 0x1Cu, r32(t + 8u));
    R[V0] = m;
    SPARE(COMPILED);
    return 1;
}

/* Scales the matrix at a0 in place: its numbers 0, 3, 6 by the first of the three words at a1, 1, 4, 7 by the second,
 * 2, 5, 8 by the third, each product shifted down by 12 (USA 8004F544). Answers the matrix. */
int matrix_scaled_by_vector(void)
{
    uint32_t m = R[A0], v = R[A1], i;
    uint32_t s[3];
    for (i = 0; i < 3; i++) s[i] = r32(v + i * 4u);
    for (i = 0; i < 9; i++) {
        uint32_t at = m + i * 2u;
        int32_t n = (int16_t)mem_r16(at);
        uint32_t scaled = (uint32_t)((int32_t)((uint32_t)n * s[i % 3]) >> 12);
        if (i == 8) w32(at, scaled); /* the last is a whole word: the original does not cut it to half */
        else mem_w16(at, scaled);
    }
    R[V0] = m;
    SPARE(COMPILED);
    return 1;
}

/* Gives the coprocessor the rotation of the matrix at a0 (control registers 0 to 4) (USA 8004F674). */
int rotation_set(void)
{
    uint32_t i;
    for (i = 0; i < 5; i++) gte_write(32 + (int)i, r32(R[A0] + i * 4u));
    SPARE(COMPILED);
    return 1;
}

/* And its translation, the three words at +0x14 (control registers 5 to 7) (USA 8004F6A4). */
int translation_set(void)
{
    uint32_t i;
    for (i = 0; i < 3; i++) gte_write(32 + 5 + (int)i, r32(R[A0] + 0x14u + i * 4u));
    SPARE(COMPILED);
    return 1;
}

/* Writes the three depths of the last projection to a0, a1 and a2 (data registers 17 to 19) (USA 8004F6C4). */
int depths_read(void)
{
    w32(R[A0], gte_read(17));
    w32(R[A1], gte_read(18));
    w32(R[A2], gte_read(19));
    SPARE(COMPILED);
    return 1;
}

/* Reads the screen offsets (control registers 24 and 25, in the top half) to a0 and a1 (USA 8004F6E4). */
int offsets_read(void)
{
    w32(R[A0], (uint32_t)((int32_t)gte_read(32 + 24) >> 16));
    w32(R[A1], (uint32_t)((int32_t)gte_read(32 + 25) >> 16));
    SPARE(COMPILED);
    return 1;
}

/* Sets them from a0 and a1 (USA 8004F704). */
int offsets_set(void)
{
    gte_write(32 + 24, R[A0] << 16);
    gte_write(32 + 25, R[A1] << 16);
    SPARE(COMPILED);
    return 1;
}

/* Sets the distance of the screen (control register 26) (USA 8004F724). */
int screen_distance_set(void)
{
    gte_write(32 + 26, R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* Projects the point of three words (two for x and y, one for z) at a0: the screen place goes to a1, the depth cue
 * factor to a2, the flags to a3, and the answer is the depth divided by 4 (USA 8004F734). */
int point_projected(void)
{
    uint32_t flags;
    gte_write(0, r32(R[A0]));
    gte_write(1, r32(R[A0] + 4u));
    gte_command(0x4A180001u);
    w32(R[A1], gte_read(14));
    w32(R[A2], gte_read(8));
    flags = gte_read(32 + 31);
    R[V1] = flags;
    R[V0] = (uint32_t)((int32_t)gte_read(19) >> 2);
    w32(R[A3], flags);
    SPARE(NO_HI_LO);
    return 1;
}

/* Turns the vector at a0 by the rotation in the coprocessor (a command without translation): the three results go to a1,
 * the flags to a2 and are answered (USA 8004F764). */
int vector_turned(void)
{
    gte_write(0, r32(R[A0]));
    gte_write(1, r32(R[A0] + 4u));
    gte_command(0x4A480012u);
    w32(R[A1], gte_read(25));
    w32(R[A1] + 4u, gte_read(26));
    w32(R[A1] + 8u, gte_read(27));
    R[V0] = gte_read(32 + 31);
    w32(R[A2], R[V0]);
    SPARE(NO_HI_LO);
    return 1;
}
