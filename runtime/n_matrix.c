/* Turning places and boxes, for the objects' movement and for the boxes they collide with. A matrix here is nine
 * 16-bit numbers in the game's memory, row after row, 4,096 being one. All compiled C but matrix_times and
 * matrix_scaled, which are the library's and hand-written, and are called from compiled C all the same. */
#include "parts.h"
#include "n_math.h"

typedef int16_t Matrix[9];

/* a = a * b with the 3D coprocessor, a column of b at a time, as the library does it (8004F404): what it leaves in the
 * coprocessor (a as the rotation, the last column as vector 0 and as the last answer) is left here too. */
static void times(Matrix a, const Matrix b)
{
    uint32_t i, j;
#define PAIR(m, k) ((uint32_t)(uint16_t)(m)[k] | (uint32_t)(m)[(k) + 1] << 16)
    gte_write(32, PAIR(a, 0)); gte_write(33, PAIR(a, 2)); gte_write(34, PAIR(a, 4)); gte_write(35, PAIR(a, 6)); gte_write(36, (uint32_t)a[8]);
    for (j = 0; j < 3; j++) {
        gte_write(0, (uint32_t)(uint16_t)b[j] | (uint32_t)b[3 + j] << 16);
        gte_write(1, (uint32_t)b[6 + j]);
        gte_command(0x4A486012);
        for (i = 0; i < 3; i++) a[i * 3 + j] = (int16_t)gte_reg[9 + i];
    }
}

/* A turn about the vertical (axis 1) or sideways (axis 0) axis. */
static void turn(Matrix m, int axis, uint32_t angle)
{
    int32_t s = sine_of(angle), c = cosine_of(angle);
    int i;
    for (i = 0; i < 9; i++) m[i] = 0;
    if (axis) { m[0] = m[8] = (int16_t)c; m[2] = (int16_t)s; m[6] = (int16_t)-s; m[4] = 0x1000; }
    else { m[4] = m[8] = (int16_t)c; m[5] = (int16_t)-s; m[7] = (int16_t)s; m[0] = 0x1000; }
}

static void load(Matrix m, uint32_t at) { uint32_t i; for (i = 0; i < 9; i++) m[i] = (int16_t)i16(at + i * 2); }

/* v = m * v (80018DD4), plain products of 32 bits. */
static void apply(const Matrix m, int32_t v[3])
{
    uint32_t x = (uint32_t)v[0], y = (uint32_t)v[1], z = (uint32_t)v[2], i;
    for (i = 0; i < 3; i++, m += 3) v[i] = (int32_t)((uint32_t)m[0] * x + (uint32_t)m[1] * y + (uint32_t)m[2] * z) >> 12;
}

/* What an object's three angles do to a place (8001FE98), which is then moved to where the object is (8001FFF0): v,
 * counted from the object's middle, becomes a place of the world. scales: three scales of the object, or 0. */
void turned_place(int32_t v[3], uint32_t place, uint32_t angles, uint32_t scales)
{
    Matrix m, n;
    uint32_t y = r32(angles + 4), z = r32(angles + 8), i;

    turn(m, 1, z);
    turn(n, 0, r32(angles)); times(m, n);
    turn(n, 1, 0 - ((z - y) & 0xFFF)); times(m, n);
    if (scales) for (i = 0; i < 9; i++) m[i] = (int16_t)((int32_t)((uint32_t)m[i] * r32(scales + i % 3 * 4)) >> 12);
    for (i = 0; i < 3; i++) v[i] >>= 4;
    apply(m, v);
    for (i = 0; i < 3; i++) v[i] = (int32_t)(((uint32_t)v[i] << 4) + r32(place + i * 4));
}

/* A direction given on the pad as seen by the camera, turned into one of the world (80020184): the camera's two
 * turns, one after the other, and the matrix used the other way round, columns for rows. */
void turned_by_camera(int32_t v[3])
{
    enum { TILT = 0x80065D04, WAY = 0x80065DA4 };
    Matrix m, n, back;
    uint32_t a = 0 - r32(TILT), i;

    for (i = 0; i < 9; i++) m[i] = 0;
    m[0] = m[4] = (int16_t)cosine_of(a); m[3] = (int16_t)sine_of(a); m[1] = (int16_t)-m[3]; m[8] = 0x1000;
    turn(n, 1, 0 - r32(WAY));
    times(m, n);
    for (i = 0; i < 9; i++) back[i] = m[i % 3 * 3 + i / 3];
    apply(back, v);
}

/* The box round a model's box once the object is turned (8003148C): the middle is turned as a place, and each side
 * grows by what the box measures along the three axes, turned and counted as positive. The boxes are two corners,
 * three coordinates each; the matrix is the one turn_matrix left (n_turn_matrix.c). */
void turned_box(uint32_t to, uint32_t box, uint32_t matrix, uint32_t place)
{
    Matrix m;
    int32_t mid[3];
    uint32_t i, j;

    load(m, matrix);
    for (i = 0; i < 3; i++) mid[i] = ((int32_t)(r32(box + i * 4) + r32(box + 12 + i * 4)) >> 1) / 16;
    apply(m, mid);
    for (i = 0; i < 3; i++) {
        uint32_t half = 0, at = ((uint32_t)mid[i] << 4) + r32(place + i * 4);
        for (j = 0; j < 3; j++) {
            int32_t side = (int32_t)(r32(box + 12 + j * 4) - r32(box + j * 4)) >> 2, part = (int32_t)((uint32_t)side * (uint32_t)m[i * 3 + j]) >> 12;
            half += (uint32_t)(part < 0 ? -part : part);
        }
        w32(to + 12 + i * 4, at + half * 2);
        w32(to + i * 4, at - half * 2);
    }
}

/* The ways in for the functions of the game that call these. */
static void get(int32_t v[3], uint32_t at) { v[0] = i32(at); v[1] = i32(at + 4); v[2] = i32(at + 8); }
static void put(uint32_t at, const int32_t v[3]) { w32(at, v[0]); w32(at + 4, v[1]); w32(at + 8, v[2]); }
int place_turned(void)
{
    int32_t v[3];
    get(v, R[A0]);
    turned_place(v, R[A1], R[A2], R[A3]);
    put(r32(R[SP] + 0x14), v);
    SPARE(NO_V0 | NO_V1 | NO_HI_LO);
    return 1;
}
int way_from_camera(void)
{
    int32_t v[3];
    get(v, R[A0]);
    turned_by_camera(v);
    put(R[A1], v);
    R[V0] = (uint32_t)-0xFF;
    SPARE(NO_V1 | NO_HI_LO);
    return 1;
}
int box_turned(void)
{
    turned_box(R[A0], R[A1], R[A2], R[A3]);
    SPARE(NO_V0 | NO_V1 | NO_HI_LO);
    return 1;
}
int matrix_times(void)
{
    uint32_t a = R[A0], i;
    Matrix m, n;
    load(m, a); load(n, R[A1]);
    times(m, n);
    for (i = 0; i < 8; i++) mem_w16(a + i * 2, (uint32_t)m[i]);
    w32(a + 16, (uint32_t)m[8]);
    R[V0] = a;
    return 1;
}
