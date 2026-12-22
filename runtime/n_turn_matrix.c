/* An object's turn and size as a matrix (USA 8003D470, 8003F044, 8003E754, 80040C20: one for each order of the turns). Called
 * once for each object and picture, through a table, when its position has been worked out; what draws the object
 * uses the matrix later. Hand-written code of the game's, but called from compiled C and as such.
 *
 *   a0  where to write: the matrix, five words of two 16-bit numbers (as the 3D coprocessor keeps them), and at
 *       0x14 the three scales it was made with
 *   a1  three angles, a2 three scales (4,096 is one), a3 three more scales, those of the model, or 0
 *
 * The turns go one after the other: the first becomes the coprocessor's rotation, the others multiply it
 * (multiply_matrix, which works out what the coprocessor would). The rotation is left there as the original does. */
#include "parts.h"

int set_rotation(void), multiply_matrix(void), sine_cosine(void);

/* One turn about an axis as a matrix in t0-t4. */
static void turn(int axis, uint32_t angle, int first)
{
    uint32_t c, s, minus;
    if (!angle && !first) return;
    R[A0] = angle;
    sine_cosine();
    c = R[V0]; s = R[A1]; /* (that function calls sine what is the cosine here) */
    minus = 0 - s;
    if (axis == 1) { R[T0] = R[12] = c; R[T1] = s; R[T2] = 0x1000; R[11] = minus & 0xFFFF; }
    else if (axis == 0) { R[T0] = 0x1000; R[T1] = 0; R[T2] = minus << 16 | c; R[11] = s << 16; R[12] = c; }
    else { R[T0] = s << 16 | c; R[T1] = minus << 16; R[T2] = c; R[11] = 0; R[12] = 0x1000; }
    if (first) set_rotation(); else multiply_matrix();
}

static void put(uint32_t to, uint32_t i, uint32_t v) { w32(to + i * 4, v); }

void turn_matrix(int order, uint32_t to, uint32_t angles, uint32_t scales, uint32_t more)
{
    uint32_t x = r32(angles), y = r32(angles + 4), z = r32(angles + 8), s[3], i, one;

    if (order == 0) { turn(1, y, 1); turn(0, x, 0); turn(2, z, 0); }
    else if (order == 1) { turn(1, z, 1); turn(0, x, 0); turn(1, y - z, 0); }
    else { turn(2, z, 1); turn(0, x, 0); if (order == 3) turn(1, y, 0); }
    for (i = 0; i < 3; i++) {
        s[i] = r32(scales + i * 4);
        if (more) s[i] = (uint32_t)((int32_t)(r32(more + i * 4) * s[i]) >> 12);
        put(to, 5 + i, s[i]);
    }
    s[0] &= 0xFFFF; s[1] &= 0xFFFF;
    one = (s[0] | s[1] | s[2]) == 0x1000; /* all three are one (or one is and the others 0: the original does not look further) */
    if (!one) {
        R[T0] = s[0]; R[T1] = 0; R[T2] = s[1]; R[11] = 0; R[12] = s[2];
        multiply_matrix();
    }
    put(to, 0, gte_read(32)); put(to, 1, gte_read(33)); put(to, 2, gte_read(34)); put(to, 3, gte_read(35)); put(to, 4, gte_read(36));
}

static int from_registers(int order)
{
    turn_matrix(order, R[A0], R[A1], R[A2], R[A3]);
#ifndef R64_SMALL
    native_also = 0; /* the functions called above are compared on more registers than this one */
#endif
    SPARE(NO_V0 | NO_V1 | NO_HI_LO);
    return 1;
}
int turn_matrix_yxz(void) { return from_registers(0); }
int turn_matrix_yxy(void) { return from_registers(1); }
int turn_matrix_zxy(void) { return from_registers(3); }
int turn_matrix_zx(void) { return from_registers(2); }
