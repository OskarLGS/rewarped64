/* An object's turn and size as a matrix (USA 8003D470, 8003F044, 8003E754, 80040C20: one for each order of the turns). Called
 * once for each object and picture, through a table, when its position has been worked out; what draws the object
 * uses the matrix later. Hand-written code of the game's, but called from compiled C and as such.
 *
 *   a0  where to write: the matrix, five words of two 16-bit numbers (as the 3D coprocessor keeps them), and at
 *       0x14 the three scales it was made with
 *   a1  three angles, a2 three scales (4,096 is one), a3 three more scales, those of the model, or 0
 *
 * The original has the 3D coprocessor multiply whole matrices, one for each turn and one for the scales. A turn about
 * an axis only mixes two columns, and the scales go each to a column, so ours does just that, on the main processor.
 * The rotation is left in the coprocessor too, as the original leaves it; what is left in its other registers, the
 * vectors and answers of the last multiplication, is not copied (nothing uses them without filling them first). */
#include "parts.h"
#include "n_math.h"

static int32_t times(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }

/* Columns p and q of m mixed by a turn. */
static void turn(int32_t *m, int p, int q, uint32_t angle)
{
    int32_t s, c, i, a, b;
    if (!angle) return;
    s = sine_of(angle); c = cosine_of(angle);
    if (p == 1) s = -s; /* the sideways one goes the other way */
    for (i = 0; i < 3; i++, m += 3) {
        a = m[p]; b = m[q];
        m[p] = (times(a, c) - times(b, s)) >> 12;
        m[q] = (times(a, s) + times(b, c)) >> 12;
    }
}

void turn_matrix(int order, uint32_t to, uint32_t angles, uint32_t scales, uint32_t more)
{
    uint32_t x = r32(angles), y = r32(angles + 4), z = r32(angles + 8), i, j, w;
    int32_t m[9], v;

    for (i = 0; i < 9; i++) m[i] = i & 3 ? 0 : 0x1000;
    if (order == 0) turn(m, 0, 2, y);
    else if (order == 1) turn(m, 0, 2, z);
    else turn(m, 0, 1, z);
    turn(m, 1, 2, x);
    if (order == 0) turn(m, 0, 1, z);
    else if (order != 2) turn(m, 0, 2, order == 1 ? y - z : y);

    for (i = 0, j = 0; i < 3; i++) {
        w = r32(scales + i * 4);
        if (more) w = (uint32_t)((int32_t)(r32(more + i * 4) * w) >> 12);
        w32(to + 0x14 + i * 4, w);
        j |= i < 2 ? w & 0xFFFF : w;
    }
    if (j != 0x1000) for (j = 0; j < 9; j++) { /* not all three one (nor one of them, and the others 0: the original looks no further) */
        v = times(m[j], i16(to + 0x14 + j % 3 * 4)) >> 12;
        m[j] = v < -0x8000 ? -0x8000 : v > 0x7FFF ? 0x7FFF : v; /* as the coprocessor's answers are */
    }
    for (i = 0; i < 5; i++) {
        w = i == 4 ? (uint32_t)m[8] : (uint32_t)(uint16_t)m[i * 2] | (uint32_t)m[i * 2 + 1] << 16;
        gte_reg[32 + i] = w;
        w32(to + i * 4, w);
    }
}

static int from_registers(int order)
{
    turn_matrix(order, R[A0], R[A1], R[A2], R[A3]);
    SPARE(COMPILED | NO_V0);
    return 1;
}
int turn_matrix_yxz(void) { return from_registers(0); }
int turn_matrix_yxy(void) { return from_registers(1); }
int turn_matrix_zxy(void) { return from_registers(3); }
int turn_matrix_zx(void) { return from_registers(2); }
