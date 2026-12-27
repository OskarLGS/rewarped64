/* The PSX 3D coprocessor ("GTE"): fixed-point vector and matrix arithmetic.
 *
 * It has 32 data registers, 32 control registers and a set of commands. Every
 * command works on those registers and records overflows in the FLAG register.
 * Numbers are fixed point: matrix elements are 1.3.12 (0x1000 is 1.0).
 *
 * Only the commands this game uses are implemented; the rest are logged.
 * Each command has a fast road for the numbers the game really uses, where one or two tests
 * prove that nothing overflows, so nothing has to be clamped and no flag is set. Anything else
 * takes the slow road, which does every step with its own test, as the manuals tell it. Both
 * give the same registers, flags included: test_gte.c compares them with a plain version.
 * ponytail: overflow of the 44-bit accumulators is checked on the final sum
 * only, not after each addition as the hardware does. */
#include <stdio.h>
#include "r64.h"

/* Data registers. */
enum { VXY0, VZ0, VXY1, VZ1, VXY2, VZ2, RGBC, OTZ, IR0, IR1, IR2, IR3, SXY0, SXY1, SXY2, SXYP,
       SZ0, SZ1, SZ2, SZ3, RGB0, RGB1, RGB2, RES1, MAC0, MAC1, MAC2, MAC3, IRGB, ORGB, LZCS, LZCR };
/* Control registers: three 3x3 matrices, each followed by a 3-element vector. */
enum { ROTATION = 0, TRANSLATION = 5, LIGHT = 8, BACKGROUND = 13, COLOR = 16, FAR_COLOR = 21,
       OFX = 24, OFY, H, DQA, DQB, ZSF3, ZSF4, FLAG };

uint32_t gte_reg[64];
#define d gte_reg
#define c (gte_reg + 32)

/* Number i of those packed two to a register, low half first (matrices, vertices, screen
 * points): one load, where taking the register apart is four instructions for two numbers. */
typedef int16_t __attribute__((may_alias)) Half;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define HALF(regs, i) ((int32_t)((const Half *)(regs))[(i) ^ 1])
#else
#define HALF(regs, i) ((int32_t)((const Half *)(regs))[i])
#endif
#define SLOW static __attribute__((noinline, cold))

static uint32_t flag;
static int sf, lm; /* slow road, per command: result shift (0 or 12) and "limit IR to positive" */

#ifdef N64 /* the count is for the trace program only */
#define COUNT(n) ((void)0)
#else
static unsigned long n_commands[64];
#define COUNT(n) (n_commands[n]++)
#endif

static void set_options(uint32_t odd)
{
    sf = (odd & GTE_SHIFT) ? 0 : 12;
    lm = (odd & GTE_POSITIVE) != 0;
}

/* FLAG also has a bit that sums up the errors that matter. */
static inline void set_flag(uint32_t f)
{
    if (f & 0x7F87E000) f |= 0x80000000u;
    c[FLAG] = f;
}

static int32_t clamp(int64_t v, int32_t lo, int32_t hi, uint32_t bit)
{
    if (v < lo) { flag |= bit; return lo; }
    if (v > hi) { flag |= bit; return hi; }
    return (int32_t)v;
}

static int32_t matrix(int base, int row, int col)
{
    int k = row * 3 + col;
    return (int16_t)(c[base + k / 2] >> ((k & 1) * 16));
}

/* MAC1-3 are 44-bit accumulators; the register keeps the low 32 bits after the shift. */
static void set_mac(int n, int64_t v)
{
    if (v >= ((int64_t)1 << 43)) flag |= 1u << (31 - n);
    else if (v < -((int64_t)1 << 43)) flag |= 1u << (28 - n);
    d[MAC0 + n] = (uint32_t)(v >> sf);
}

static void set_ir(int n, int limit_positive)
{
    d[IR0 + n] = (uint32_t)clamp((int32_t)d[MAC0 + n], limit_positive ? 0 : -0x8000, 0x7FFF, 1u << (25 - n));
}

static void check_mac0(int64_t v)
{
    if (v > 0x7FFFFFFFLL) flag |= 1u << 16;
    else if (v < -0x80000000LL) flag |= 1u << 15;
}

static void push_color(void)
{
    uint32_t r = (uint32_t)clamp((int32_t)d[MAC1] >> 4, 0, 255, 1u << 21);
    uint32_t g = (uint32_t)clamp((int32_t)d[MAC2] >> 4, 0, 255, 1u << 20);
    uint32_t b = (uint32_t)clamp((int32_t)d[MAC3] >> 4, 0, 255, 1u << 19);
    d[RGB0] = d[RGB1]; d[RGB1] = d[RGB2];
    d[RGB2] = r | g << 8 | b << 16 | (d[RGBC] & 0xFF000000);
}

/* One row of a matrix (its first number is number i) times a vector, divided by 4096. The
 * translation is added afterwards: it would have had nothing in the bits that go. */
static inline int64_t row(const uint32_t *m, int i, int32_t x, int32_t y, int32_t z)
{
    return ((int64_t)(HALF(m, i) * x) + HALF(m, i + 1) * y + HALF(m, i + 2) * z) >> 12;
}

/* A product of more than 32 bits. Knowing that both numbers fit 32, the compiler would use the
 * N64's 32-bit multiplication and put the result together from two halves, six instructions;
 * the 64-bit one does it alone, so the size of one number is kept from it. */
static inline int64_t wide(int64_t a, int64_t b)
{
    __asm__("" : "+r"(a));
    return a * b;
}

/* True if the three numbers fit IR1-3, 16 bits with sign. They come from a sum already
 * divided by 4096, so then the sum fitted its 44 bits too: one test for six flags. */
#define FIT(a, b, e) (!((uint64_t)(((a) + 0x8000) | ((b) + 0x8000) | ((e) + 0x8000)) >> 16))

/* The two tables of the division, worked out by the compiler: how far to shift a byte to
 * bring its highest bit to the top, and the hardware's table of reciprocals. */
#define ZEROS(i) ((i) < 2 ? 7 : (i) < 4 ? 6 : (i) < 8 ? 5 : (i) < 16 ? 4 : (i) < 32 ? 3 : (i) < 64 ? 2 : (i) < 128 ? 1 : 0)
#define RECIPROCAL(i) ((0x40000 / ((i) + 0x100) + 1) / 2 - 0x101)
#define FOUR(F, i) F(i), F((i) + 1), F((i) + 2), F((i) + 3)
#define SIXTEEN(F, i) FOUR(F, i), FOUR(F, (i) + 4), FOUR(F, (i) + 8), FOUR(F, (i) + 12)
#define SIXTY_FOUR(F, i) SIXTEEN(F, i), SIXTEEN(F, (i) + 16), SIXTEEN(F, (i) + 32), SIXTEEN(F, (i) + 48)
#define ALL(F) SIXTY_FOUR(F, 0), SIXTY_FOUR(F, 64), SIXTY_FOUR(F, 128), SIXTY_FOUR(F, 192)
static const uint8_t zeros[256] = { ALL(ZEROS) };
static const uint8_t reciprocal[257] = { ALL(RECIPROCAL), 0 };

/* Perspective division H / SZ3, the way the hardware does it: a reciprocal
 * table and one Newton-Raphson step. Result is 1.16 fixed point, capped.
 * Only for h < sz * 2; the caller deals with the rest. */
static inline uint32_t divide(uint32_t h, uint32_t sz)
{
    uint32_t z = sz >> 8 ? zeros[sz >> 8] : 8u + zeros[sz], u, r;
    uint64_t n;

    sz <<= z;
    u = reciprocal[(sz - 0x7FC0) >> 7] + 0x101u;
    r = (0x2000080 - sz * u) >> 8;
    r = (0x0000080 + r * u) >> 8;
    n = ((uint64_t)wide(h << z, r) + 0x8000) >> 16;
    return n > 0x1FFFF ? 0x1FFFF : (uint32_t)n;
}

/* The slow road of project, in three parts. This one leaves MAC1-3 and IR1-3 and returns the depth. */
SLOW int32_t rotate_slow(uint32_t odd, const uint32_t *vertex)
{
    int32_t x = HALF(vertex, 0), y = HALF(vertex, 1), z = HALF(vertex, 2), depth;
    int64_t mac = 0;
    uint32_t keep;
    int i;

    set_options(odd);
    for (i = 0; i < 3; i++) {
        mac = ((int64_t)(int32_t)c[TRANSLATION + i] << 12) + (int64_t)matrix(ROTATION, i, 0) * x
            + (int64_t)matrix(ROTATION, i, 1) * y + (int64_t)matrix(ROTATION, i, 2) * z;
        set_mac(i + 1, mac);
    }
    set_ir(1, lm);
    set_ir(2, lm);
    /* Hardware quirk: IR3's overflow flag looks at the value before the sf shift. */
    depth = (int32_t)(mac >> 12);
    if (depth < -0x8000 || depth > 0x7FFF) flag |= 1u << 22;
    keep = flag; set_ir(3, lm); flag = keep;
    return depth;
}

SLOW uint32_t screen_slow(int64_t sx, int64_t sy)
{
    check_mac0(sx);
    check_mac0(sy);
    return (uint32_t)(clamp(sx >> 16, -0x400, 0x3FF, 1u << 14) & 0xFFFF)
         | (uint32_t)clamp(sy >> 16, -0x400, 0x3FF, 1u << 13) << 16;
}

SLOW uint32_t fog_factor_slow(int64_t v)
{
    check_mac0(v);
    return (uint32_t)clamp(v >> 12, 0, 0x1000, 1u << 12);
}

/* Rotate, translate and project: the heart of every 3D frame. Slot 2 does vertex 0 and
 * queues the result; slot 0 does the three vertices, which fill the whole queue. */
void gte_project(uint32_t odd, int slot)
{
    const uint32_t *vertex = d;
    uint32_t *out = d + slot;

    COUNT(slot ? 0x01 : 0x30);
    flag = 0;
    if (slot) {
        d[SZ0] = d[SZ1]; d[SZ1] = d[SZ2]; d[SZ2] = d[SZ3];
        d[SXY0] = d[SXY1]; d[SXY1] = d[SXY2];
    } else d[SZ0] = d[SZ3];

    for (;; vertex += 2, out++) {
        int32_t x = HALF(vertex, 0), y = HALF(vertex, 1), z = HALF(vertex, 2), ir1, ir2, depth;
        int64_t m1 = (int32_t)c[TRANSLATION] + row(c, 0, x, y, z);
        int64_t m2 = (int32_t)c[TRANSLATION + 1] + row(c, 3, x, y, z);
        int64_t m3 = (int32_t)c[TRANSLATION + 2] + row(c, 6, x, y, z);
        int64_t sx, sy, fog;
        uint32_t h = c[H] & 0xFFFF, n, xy, ir0;

        if (FIT(m1, m2, m3) && !odd) {
            ir1 = (int32_t)m1; ir2 = (int32_t)m2; depth = (int32_t)m3;
            if (out == d + 2) {
                d[MAC1] = d[IR1] = (uint32_t)ir1;
                d[MAC2] = d[IR2] = (uint32_t)ir2;
                d[MAC3] = d[IR3] = (uint32_t)depth;
            }
        } else {
            depth = rotate_slow(odd, vertex);
            ir1 = (int32_t)d[IR1]; ir2 = (int32_t)d[IR2];
        }
        if ((uint32_t)depth > 0xFFFF) { flag |= 1u << 18; depth = depth < 0 ? 0 : 0xFFFF; }
        out[SZ1] = (uint32_t)depth;

        if (h < (uint32_t)depth * 2) n = divide(h, (uint32_t)depth);
        else { flag |= 1u << 17; n = 0x1FFFF; }

        sx = wide(n, ir1) + (int32_t)c[OFX];
        sy = wide(n, ir2) + (int32_t)c[OFY];
        xy = ((uint32_t)(sx >> 16) & 0xFFFF) | ((uint32_t)sy & 0xFFFF0000);
        if ((uint64_t)(((sx >> 16) + 0x400) | ((sy >> 16) + 0x400)) >> 11) xy = screen_slow(sx, sy);
        out[SXY0] = xy;

        fog = wide(n, HALF(&c[DQA], 0)) + (int32_t)c[DQB];
        ir0 = (uint32_t)(fog >> 12);
        if ((uint64_t)(fog >> 12) > 0x1000) ir0 = fog_factor_slow(fog);
        if (out == d + 2) {
            d[MAC0] = (uint32_t)fog;
            d[IR0] = ir0;
            break;
        }
    }
    set_flag(flag);
}

/* The same for our own drawing routines, which only want to know where a corner falls and how
 * far it is: no fog, no flags, no queue, and nothing left in the registers. Whatever is out of
 * the ordinary goes the long way (and does leave its traces). */
void gte_point(uint32_t xy, uint32_t z0, uint32_t *screen, uint32_t *far)
{
    int32_t x = (int16_t)xy, y = (int32_t)xy >> 16, z = (int16_t)z0;
    int64_t m1 = (int32_t)c[TRANSLATION] + row(c, 0, x, y, z);
    int64_t m2 = (int32_t)c[TRANSLATION + 1] + row(c, 3, x, y, z);
    int64_t m3 = (int32_t)c[TRANSLATION + 2] + row(c, 6, x, y, z);
    uint32_t h = c[H] & 0xFFFF;

    if (FIT(m1, m2, m3) && m3 >= 0) {
        uint32_t n = h < (uint32_t)m3 * 2 ? divide(h, (uint32_t)m3) : 0x1FFFF;
        int64_t sx = (wide(n, m1) + (int32_t)c[OFX]) >> 16, sy = (wide(n, m2) + (int32_t)c[OFY]) >> 16;
        *far = (uint32_t)m3;
        *screen = ((uint32_t)(sx < -0x400 ? -0x400 : sx > 0x3FF ? 0x3FF : sx) & 0xFFFF) | (uint32_t)(sy < -0x400 ? -0x400 : sy > 0x3FF ? 0x3FF : sy) << 16;
        return;
    }
    d[0] = xy; d[1] = (uint32_t)z;
    gte_project(0, 2);
    *screen = d[SXY0 + 2]; *far = d[SZ0 + 3];
}

/* Is any corner of the box that starts there, 0x1FE0 a side, on the screen and at 0xC8 or more? One product of the matrix for all: from a corner to
 * the next only a side is added. What is too near is known before the division. */
int gte_box_seen(uint32_t xy, uint32_t z0)
{
    enum { SIDE = 0x1FE0, MOST = 0x7FFF - SIDE };
    static const uint8_t corners[8] = { 0, 1, 3, 2, 6, 4, 5, 7 }; /* bits: x, y, z; in the order that finds one soonest */
    const int32_t x = (int16_t)xy, y = (int32_t)xy >> 16, z = (int16_t)z0;
    const uint32_t h = c[H] & 0xFFFF;
    const int one_by_one = x > MOST || y > MOST || z > MOST || (y & 1); /* some number goes round, or is not what the original makes of it */
    int64_t from[3], side[3][3];
    uint32_t i, k;
    for (i = 0; i < 3; i++) {
        const int32_t a = HALF(c, 3 * i), b = HALF(c, 3 * i + 1), e = HALF(c, 3 * i + 2);
        from[i] = ((int64_t)(int32_t)c[TRANSLATION + i] << 12) + (int64_t)(a * x) + b * y + e * z;
        side[i][0] = a * SIDE; side[i][1] = b * SIDE; side[i][2] = e * SIDE;
    }
    for (k = 0; k < 8; k++) {
        const uint32_t w = corners[k];
        uint32_t at, far;
        if (!one_by_one) {
#define ALONG(i) ((from[i] + (w & 1 ? side[i][0] : 0) + (w & 2 ? side[i][1] : 0) + (w & 4 ? side[i][2] : 0)) >> 12)
            int64_t m3 = ALONG(2), m1, m2;
            if (m3 < 0xC8 && m3 > -0x7F000000) continue; /* (below that, the coprocessor's sum goes round and comes out far away) */
            m1 = ALONG(0); m2 = ALONG(1);
#undef ALONG
            if (FIT(m1, m2, m3)) {
                uint32_t n = h < (uint32_t)m3 * 2 ? divide(h, (uint32_t)m3) : 0x1FFFF;
                if ((uint64_t)(wide(n, m1) + (int32_t)c[OFX]) >> 16 < 0x200 && (uint64_t)(wide(n, m2) + (int32_t)c[OFY]) >> 16 < TALL) return 1;
                continue;
            }
        }
        gte_point((w & 1 ? (xy + SIDE) & 0xFFFEFFFF : xy) + (w & 2 ? (uint32_t)SIDE << 16 : 0), w & 4 ? z0 + SIDE : z0, &at, &far);
        if (at >> 16 < TALL && (at & 0xFFFF) < 0x200 && far >= 0xC8) return 1;
    }
    return 0;
}

/* gte_point for n corners of a pose kept as objects.c does (a and b: for every eight, 8 x, 8 y, 8 z; the sum of both, times 16, from
 * the origin): only where they fall, with all that does not change in hand. */
void gte_shape(const uint8_t *a, const uint8_t *b, uint32_t n, uint32_t oxy, uint32_t oz, uint32_t *out)
{
    const int32_t ox = (int16_t)oxy, oy = (int32_t)oxy >> 16;
    const uint32_t h = c[H] & 0xFFFF;
    int64_t from[3], to_x = (int32_t)c[OFX], to_y = (int32_t)c[OFY];
    int32_t m[9];
    uint32_t i, j;
    for (i = 0; i < 9; i++) m[i] = HALF(c, i) * 16;
    for (i = 0; i < 3; i++) from[i] = ((int64_t)(int32_t)c[TRANSLATION + i] << 12) + (int64_t)HALF(c, 3 * i) * ox + (int64_t)HALF(c, 3 * i + 1) * oy + (int64_t)HALF(c, 3 * i + 2) * (int16_t)oz;
    j = ox > 0x7FFF - 8160 || oy > 0x7FFF - 8160 || (int16_t)oz > 0x7FFF - 8160 || (oy & 1); /* some number may go round */
    for (i = 0; i < n; i++, a += i & 7 ? 1 : 17, b += i & 7 ? 1 : 17) {
        int32_t x = a[0] + b[0], y = a[8] + b[8], z = a[16] + b[16];
        int64_t m1 = (from[0] + m[0] * x + m[1] * y + m[2] * z) >> 12, m2 = (from[1] + m[3] * x + m[4] * y + m[5] * z) >> 12, m3 = (from[2] + m[6] * x + m[7] * y + m[8] * z) >> 12;
        if (!j && FIT(m1, m2, m3) && m3 >= 0) {
            uint32_t q = h < (uint32_t)m3 * 2 ? divide(h, (uint32_t)m3) : 0x1FFFF;
            int64_t sx = (wide(q, m1) + to_x) >> 16, sy = (wide(q, m2) + to_y) >> 16;
            out[i] = ((uint32_t)(sx < -0x400 ? -0x400 : sx > 0x3FF ? 0x3FF : sx) & 0xFFFF) | (uint32_t)(sy < -0x400 ? -0x400 : sy > 0x3FF ? 0x3FF : sy) << 16;
        } else {
            uint32_t far;
            gte_point((((uint32_t)x << 4 | (uint32_t)y << 20) + oxy) & ~0x10000u, ((uint32_t)z << 4) + oz, &out[i], &far);
        }
    }
}

/* Specks that fly past (n_draw_streaks.c). No translation, corners at most 0x4000 from the camera on each axis and a matrix that makes nothing much
 * longer: then no sum needs more than 32 bits and nothing is ever cut to 16, whatever the speck. */
int gte_streaks_can(void)
{
    int i;
    for (i = 0; i < 9; i += 3) {
        int32_t a = HALF(c, i), b = HALF(c, i + 1), e = HALF(c, i + 2);
        if ((a < 0 ? -a : a) + (b < 0 ? -b : b) + (e < 0 ? -e : e) > 0x1FFF) return 0;
    }
    return (c[H] & 0xFFFF) < 0x8000 && (uint32_t)((int32_t)c[OFX] >> 16) < 0x200 && (uint32_t)((int32_t)c[OFY] >> 16) < 0x200;
}

/* n specks, each three numbers of eight bits in a word, x lowest, in steps of 128 (z too; y goes in the upper half of a corner).
 * Leaves in ends where the two ends of each one to be drawn fall, and answers how many. */
uint32_t gte_streaks(Streaks *s, const uint32_t *speck, uint32_t n, uint32_t *ends)
{
    const int32_t m0 = HALF(c, 0), m1 = HALF(c, 1), m2 = HALF(c, 2), m3 = HALF(c, 3), m4 = HALF(c, 4), m5 = HALF(c, 5), m6 = HALF(c, 6), m7 = HALF(c, 7), m8 = HALF(c, 8);
    const int32_t h = (int32_t)(c[H] & 0xFFFF);
    const int64_t to_x = (int32_t)c[OFX], to_y = (int32_t)c[OFY];
    const uint32_t xy0 = s->xy[0], xy1 = s->xy[1], z0 = s->z[0], z1 = s->z[1], gap = xy0 - xy1, gap_z = z0 - z1;
    /* two pixels more than the screen on each side: the division is rounded */
    const int32_t left = (int32_t)(to_x >> 16) + 2, right = 0x202 - left + 2, up = (int32_t)(to_y >> 16) + 2, down = TALL + 2 - up + 4;
    const int32_t dx = (int16_t)gap, dy = (int32_t)(gap - (uint32_t)dx) >> 16, dz = (int16_t)gap_z;
    const int32_t g1 = m0 * dx + m1 * dy + m2 * dz, g2 = m3 * dx + m4 * dy + m5 * dz, g3 = m6 * dx + m7 * dy + m8 * dz;
    uint32_t *out = ends;

    for (; n--; speck++) {
        uint32_t w = *speck, b = (w << 7 & 0x7F80) | (w << 14 & 0x3FC00000), a0 = (b + xy0) & 0x3FFF7FFF, a1 = (b + xy1) & 0x3FFF7FFF, e0, e1, k, q0, q1;
        int32_t x, y, z, r1, r2, r3, p0, p1, d0, d1;
        if (a0 - a1 != gap) continue; /* cut by the edge of the box */
        a0 = (a0 - 0x20004000) & ~0x10000u; a1 = (a1 - 0x20004000) & ~0x10000u;
        s->tried[0] = a0; s->tried[1] = a1;
        w = w >> 9 & 0x7F80;
        e0 = (w + z0) & 0x7FFF; e1 = (w + z1) & 0x7FFF;
        if (e0 - e1 != gap_z) continue;
        s->last_xy[0] = a0; s->last_xy[1] = a1; s->last_z[0] = e0 - 0x4000; s->last_z[1] = e1 - 0x4000;
        s->done++;
        x = (int16_t)a0; y = (int32_t)a0 >> 16; z = (int32_t)e0 - 0x4000;
        r3 = m6 * x + m7 * y + m8 * z;
        if (a0 - a1 == gap) {
            d0 = r3 >> 12; d1 = (r3 - g3) >> 12;
            if ((d0 | d1) < 0) continue; /* behind the camera */
            r1 = m0 * x + m1 * y + m2 * z;
            r2 = m3 * x + m4 * y + m5 * z;
            p0 = r1 >> 12; p1 = (r1 - g1) >> 12;
            q0 = (uint32_t)(r2 >> 12); q1 = (uint32_t)((r2 - g2) >> 12);
        } else { /* the halves of a packed corner borrow from each other: the ends are not quite as far apart */
            int32_t x1 = (int16_t)a1, y1 = (int32_t)a1 >> 16, zz = (int32_t)e1 - 0x4000;
            d0 = r3 >> 12; d1 = (m6 * x1 + m7 * y1 + m8 * zz) >> 12;
            if ((d0 | d1) < 0) continue;
            p0 = (m0 * x + m1 * y + m2 * z) >> 12; p1 = (m0 * x1 + m1 * y1 + m2 * zz) >> 12;
            q0 = (uint32_t)((m3 * x + m4 * y + m5 * z) >> 12); q1 = (uint32_t)((m3 * x1 + m4 * y1 + m5 * zz) >> 12);
        }
        if (h < d0 * 2 && h < d1 * 2) { /* both ends off the same side? without the division */
            int32_t u = p0 * h, v = p1 * h;
            if (u < 0 ? v < 0 && u < -left * d0 && v < -left * d1 : v > 0 && u > right * d0 && v > right * d1) continue;
            u = (int32_t)q0 * h; v = (int32_t)q1 * h;
            if (u < 0 ? v < 0 && u < -up * d0 && v < -up * d1 : v > 0 && u > down * d0 && v > down * d1) continue;
        }
        {
            uint32_t f0 = h < d0 * 2 ? divide((uint32_t)h, (uint32_t)d0) : 0x1FFFF, f1 = h < d1 * 2 ? divide((uint32_t)h, (uint32_t)d1) : 0x1FFFF;
            int32_t sx0 = (int32_t)((wide(f0, p0) + to_x) >> 16), sy0 = (int32_t)((wide(f0, (int32_t)q0) + to_y) >> 16);
            int32_t sx1 = (int32_t)((wide(f1, p1) + to_x) >> 16), sy1 = (int32_t)((wide(f1, (int32_t)q1) + to_y) >> 16);
#define CUT(v) ((v) < -0x400 ? -0x400 : (v) > 0x3FF ? 0x3FF : (v))
            e0 = ((uint32_t)CUT(sx0) & 0xFFFF) | (uint32_t)CUT(sy0) << 16;
            e1 = ((uint32_t)CUT(sx1) & 0xFFFF) | (uint32_t)CUT(sy1) << 16;
        }
        k = ~((e0 - SCREEN_CORNER) | (e1 - SCREEN_CORNER)) | (e0 & e1);
        if ((int32_t)k < 0 || (int32_t)(k << 16) < 0) continue;
        *out++ = e0; *out++ = e1;
    }
    return (uint32_t)(out - ends) / 2;
}

/* The registers as the last speck leaves them. The third corner is always the camera itself, so its depth, 0, is in the queue. */
void gte_streaks_end(const Streaks *s)
{
    if (s->done) {
        d[VXY0] = s->last_xy[0]; d[VZ0] = s->last_z[0]; d[VXY1] = s->last_xy[1]; d[VZ1] = s->last_z[1];
        if (s->done > 1) d[SZ3] = 0;
        gte_project(0, 0);
    }
    d[VXY0] = s->tried[0]; d[VXY1] = s->tried[1]; /* one more may have been cut by the box in depth, after these two were written */
}

/* Where a point would land against the screen, without the division: 1 left of it, 2 above, 4 right
 * of it (x at least w), 8 below (y at least h); 16 when that cannot be told this way (too near, or
 * numbers RTPS would saturate). x < 0 is n * m1 + OFX < 0, with n = H * 65536 / m3: both sides
 * times m3. The hardware's quotient is rounded, so a point right on an edge may be told the other way. */
uint32_t gte_sides(uint32_t xy, uint32_t z0, uint32_t w, uint32_t h)
{
    int32_t x = (int16_t)xy, y = (int32_t)xy >> 16, z = (int16_t)z0;
    int64_t m1 = (int32_t)c[TRANSLATION] + row(c, 0, x, y, z);
    int64_t m2 = (int32_t)c[TRANSLATION + 1] + row(c, 3, x, y, z);
    int64_t m3 = (int32_t)c[TRANSLATION + 2] + row(c, 6, x, y, z);
    int64_t far = (int64_t)(c[H] & 0xFFFF) << 16, ox = (int32_t)c[OFX], oy = (int32_t)c[OFY];
    uint32_t side = 0;

    if (!FIT(m1, m2, m3) || (c[H] & 0xFFFF) >= (uint64_t)m3 * 2) return 16;
    if (far * m1 + ox * m3 < 0) side |= 1;
    else if (far * m1 + (ox - ((int64_t)w << 16)) * m3 >= 0) side |= 4;
    if (far * m2 + oy * m3 < 0) side |= 2;
    else if (far * m2 + (oy - ((int64_t)h << 16)) * m3 >= 0) side |= 8;
    return side;
}

/* Which way a triangle faces: twice its signed area on the screen. Six products in the
 * manual, three here; each fits 32 bits, their sum may not. */
void gte_nclip(void)
{
    const uint32_t *p = d + SXY0;
    int32_t y0 = HALF(p, 1), y1 = HALF(p, 3), y2 = HALF(p, 5);
    int64_t v = (int64_t)(HALF(p, 0) * (y1 - y2)) + HALF(p, 2) * (y2 - y0) + HALF(p, 4) * (y0 - y1);

    COUNT(0x06);
    d[MAC0] = (uint32_t)v;
    c[FLAG] = 0;
    if (v != (int32_t)v) c[FLAG] = 0x80000000u | (v < 0 ? 1u << 15 : 1u << 16);
}

SLOW void average_slow(int64_t v)
{
    flag = 0;
    check_mac0(v);
    d[OTZ] = (uint32_t)clamp(v >> 12, 0, 0xFFFF, 1u << 18);
    set_flag(flag);
}

static inline void average(uint32_t sum, int32_t scale)
{
    int64_t v = wide(scale, (int32_t)sum);
    d[MAC0] = (uint32_t)v;
    if ((uint64_t)v >> 28) { average_slow(v); return; }
    d[OTZ] = (uint32_t)v >> 12;
    c[FLAG] = 0;
}

void gte_average3(void)
{
    COUNT(0x2D);
    average(d[SZ1] + d[SZ2] + d[SZ3], HALF(&c[ZSF3], 0));
}

void gte_average4(void)
{
    COUNT(0x2E);
    average(d[SZ0] + d[SZ1] + d[SZ2] + d[SZ3], HALF(&c[ZSF4], 0));
}

/* Blend a colour towards the far colour by IR0 (fog), then queue it. */
SLOW void blend_slow(uint32_t odd, uint32_t color)
{
    int i;

    set_options(odd);
    for (i = 0; i < 3; i++) {
        int64_t m = (int64_t)((color >> (8 * i)) & 0xFF) << 16;
        set_mac(i + 1, ((int64_t)(int32_t)c[FAR_COLOR + i] << 12) - m);
        set_ir(i + 1, 0);
        set_mac(i + 1, (int64_t)(int32_t)d[IR1 + i] * (int32_t)d[IR0] + m);
    }
    for (i = 1; i <= 3; i++) set_ir(i, lm);
    push_color();
}

static void blend(uint32_t odd, uint32_t color)
{
    int32_t r = (int32_t)(color & 0xFF) << 4, g = (int32_t)(color >> 4 & 0xFF0), b = (int32_t)(color >> 12 & 0xFF0);
    int32_t ir0 = (int32_t)d[IR0];
    int64_t m1 = (int64_t)(int32_t)c[FAR_COLOR] - r, m2 = (int64_t)(int32_t)c[FAR_COLOR + 1] - g, m3 = (int64_t)(int32_t)c[FAR_COLOR + 2] - b;

    if (!FIT(m1, m2, m3) || odd) { blend_slow(odd, color); return; }
    r += ((int32_t)m1 * ir0) >> 12;
    g += ((int32_t)m2 * ir0) >> 12;
    b += ((int32_t)m3 * ir0) >> 12;
    if ((uint32_t)(r | g | b) > 0xFFF) { blend_slow(odd, color); return; }
    d[MAC1] = d[IR1] = (uint32_t)r;
    d[MAC2] = d[IR2] = (uint32_t)g;
    d[MAC3] = d[IR3] = (uint32_t)b;
    d[RGB0] = d[RGB1]; d[RGB1] = d[RGB2];
    d[RGB2] = (uint32_t)r >> 4 | ((uint32_t)g & 0xFF0) << 4 | ((uint32_t)b & 0xFF0) << 12 | (d[RGBC] & 0xFF000000);
}

/* Fog on the current colour. */
void gte_fog(uint32_t odd)
{
    COUNT(0x10);
    flag = 0;
    blend(odd, d[RGBC]);
    set_flag(flag);
}

/* Fog on the three queued colours: each result pushes the queue, so the next one is first in turn. */
void gte_fog3(uint32_t odd)
{
    COUNT(0x2A);
    flag = 0;
    blend(odd, d[RGB0]);
    blend(odd, d[RGB0]);
    blend(odd, d[RGB0]);
    set_flag(flag);
}

SLOW void multiply_slow(uint32_t op, int32_t x, int32_t y, int32_t z)
{
    int mx = (int)(op >> 17) & 3, cv = (int)(op >> 13) & 3, i;

    flag = 0;
    c[FLAG] = 0;
    if (mx == 3) { log_once(0x67E0FF00, "GTE MVMVA with the invalid matrix"); return; }
    set_options(op ^ GTE_SHIFT);
    for (i = 0; i < 3; i++) {
        int64_t t = cv == 3 ? 0 : (int64_t)(int32_t)c[TRANSLATION + cv * 8 + i] << 12;
        int64_t a = (int64_t)matrix(mx * 8, i, 0) * x;
        int64_t b = (int64_t)matrix(mx * 8, i, 1) * y + (int64_t)matrix(mx * 8, i, 2) * z;
        /* Hardware bug: with the far colour as translation, the first term is lost. */
        set_mac(i + 1, cv == 2 ? b : t + a + b);
    }
    for (i = 1; i <= 3; i++) set_ir(i, lm);
    set_flag(flag);
}

/* Any of the matrices times any of the vectors, plus one of the translations. */
void gte_multiply(uint32_t op)
{
    static const uint32_t nothing[3];
    uint32_t mx = op >> 17 & 3, vv = op >> 15 & 3, cv = op >> 13 & 3;
    const uint32_t *m = c + mx * 8, *t = cv == 3 ? nothing : c + TRANSLATION + cv * 8;
    int32_t x, y, z;
    int64_t m1, m2, m3;

    COUNT(0x12);
    if (vv == 3) { x = (int32_t)d[IR1]; y = (int32_t)d[IR2]; z = (int32_t)d[IR3]; }
    else { const uint32_t *v = d + vv * 2; x = HALF(v, 0); y = HALF(v, 1); z = HALF(v, 2); }
    if (((op ^ GTE_SHIFT) & (GTE_SHIFT | GTE_POSITIVE)) || mx == 3 || cv == 2) { multiply_slow(op, x, y, z); return; }

    m1 = (int32_t)t[0] + row(m, 0, x, y, z);
    m2 = (int32_t)t[1] + row(m, 3, x, y, z);
    m3 = (int32_t)t[2] + row(m, 6, x, y, z);
    if (!FIT(m1, m2, m3)) { multiply_slow(op, x, y, z); return; }
    d[MAC1] = d[IR1] = (uint32_t)m1;
    d[MAC2] = d[IR2] = (uint32_t)m2;
    d[MAC3] = d[IR3] = (uint32_t)m3;
    c[FLAG] = 0;
}

#ifdef R64_FIRST_GAMES /* the third game has no use for them */
/* Colours by light: The first two games use one or two of these, the whole family is here because
 * a test program with a real console's answers goes through it (docs/05). */
SLOW void light(int v) /* how much of each of three lamps a normal catches */
{
    int32_t x = HALF(d + v * 2, 0), y = HALF(d + v * 2, 1), z = HALF(d + v * 2, 2);
    int i;
    for (i = 0; i < 3; i++) set_mac(i + 1, (int64_t)matrix(LIGHT, i, 0) * x + (int64_t)matrix(LIGHT, i, 1) * y + (int64_t)matrix(LIGHT, i, 2) * z);
    for (i = 1; i <= 3; i++) set_ir(i, lm);
}
SLOW void lamp_colors(void) /* the lamps' colours by that much, and the light there is everywhere */
{
    int32_t x = (int32_t)d[IR1], y = (int32_t)d[IR2], z = (int32_t)d[IR3];
    int i;
    for (i = 0; i < 3; i++) set_mac(i + 1, ((int64_t)(int32_t)c[BACKGROUND + i] << 12) + (int64_t)matrix(COLOR, i, 0) * x + (int64_t)matrix(COLOR, i, 1) * y + (int64_t)matrix(COLOR, i, 2) * z);
    for (i = 1; i <= 3; i++) set_ir(i, lm);
}
/* The polygon's own colour under that light; fog: then towards the far colour; own = 0: IR itself towards it. */
SLOW void lit_color(int own, int fog)
{
    int i;
    for (i = 0; i < 3; i++) {
        int64_t m = own ? (int64_t)(int32_t)d[IR1 + i] * (int32_t)(d[RGBC] >> (8 * i) & 0xFF) << 4 : (int64_t)(int32_t)d[IR1 + i] << 12;
        if (fog) {
            set_mac(i + 1, ((int64_t)(int32_t)c[FAR_COLOR + i] << 12) - m);
            set_ir(i + 1, 0);
            m += (int64_t)(int32_t)d[IR1 + i] * (int32_t)d[IR0];
        }
        set_mac(i + 1, m);
    }
    for (i = 1; i <= 3; i++) set_ir(i, lm);
    push_color();
}
/* The road of NCCT and NCCS, a sixth of the first game's time on the N64: shift of 12, nothing below zero, and a
 * background that cannot overflow. Numbers of 16 bits then, so no accumulator can: only the clamps are left. */
static inline int32_t above_zero(int32_t v, uint32_t bit)
{
    if ((uint32_t)v <= 0x7FFF) return v;
    flag |= bit;
    return v < 0 ? 0 : 0x7FFF;
}
static inline int32_t row_plus(const uint32_t *m, int i, int32_t x, int32_t y, int32_t z, int32_t plus)
{
    return plus + (int32_t)(((int64_t)(HALF(m, i) * x) + HALF(m, i + 1) * y + HALF(m, i + 2) * z) >> 12);
}
static int quick_light(uint32_t op, int n)
{
    int32_t br = (int32_t)c[BACKGROUND], bg = (int32_t)c[BACKGROUND + 1], bb = (int32_t)c[BACKGROUND + 2];
    int32_t r = (int32_t)(d[RGBC] & 0xFF), g = (int32_t)(d[RGBC] >> 8 & 0xFF), b = (int32_t)(d[RGBC] >> 16 & 0xFF);
    int v;
    if (((op ^ GTE_SHIFT) & GTE_SHIFT) || !(op & GTE_POSITIVE) || (((uint32_t)br + 0x40000000u) | ((uint32_t)bg + 0x40000000u) | ((uint32_t)bb + 0x40000000u)) >> 31) return 0;
    for (v = 0; v < n; v++) {
        int32_t x = HALF(d + v * 2, 0), y = HALF(d + v * 2, 1), z = HALF(d + v * 2, 2), l1, l2, l3, m1, m2, m3;
        l1 = above_zero(row_plus(c + LIGHT, 0, x, y, z, 0), 1u << 24);
        l2 = above_zero(row_plus(c + LIGHT, 3, x, y, z, 0), 1u << 23);
        l3 = above_zero(row_plus(c + LIGHT, 6, x, y, z, 0), 1u << 22);
        m1 = r * above_zero(row_plus(c + COLOR, 0, l1, l2, l3, br), 1u << 24) >> 8;
        m2 = g * above_zero(row_plus(c + COLOR, 3, l1, l2, l3, bg), 1u << 23) >> 8;
        m3 = b * above_zero(row_plus(c + COLOR, 6, l1, l2, l3, bb), 1u << 22) >> 8;
        d[MAC1] = d[IR1] = (uint32_t)m1; d[MAC2] = d[IR2] = (uint32_t)m2; d[MAC3] = d[IR3] = (uint32_t)m3; /* at most 0x7F7F: they fit */
        push_color();
    }
    return 1;
}
/* The light on one normal, for our own routines: what NCCT multiplies a polygon's colour by. Leaves nothing in the
 * registers. 0: numbers out of the ordinary, ask the coprocessor. */
int gte_light(int32_t x, int32_t y, int32_t z, int16_t *out)
{
    int32_t br = (int32_t)c[BACKGROUND], bg = (int32_t)c[BACKGROUND + 1], bb = (int32_t)c[BACKGROUND + 2], l1, l2, l3;
    uint32_t keep = flag;
    if ((((uint32_t)br + 0x40000000u) | ((uint32_t)bg + 0x40000000u) | ((uint32_t)bb + 0x40000000u)) >> 31) return 0;
    l1 = above_zero(row_plus(c + LIGHT, 0, x, y, z, 0), 0);
    l2 = above_zero(row_plus(c + LIGHT, 3, x, y, z, 0), 0);
    l3 = above_zero(row_plus(c + LIGHT, 6, x, y, z, 0), 0);
    out[0] = (int16_t)above_zero(row_plus(c + COLOR, 0, l1, l2, l3, br), 0);
    out[1] = (int16_t)above_zero(row_plus(c + COLOR, 3, l1, l2, l3, bg), 0);
    out[2] = (int16_t)above_zero(row_plus(c + COLOR, 6, l1, l2, l3, bb), 0);
    flag = keep;
    return 1;
}
SLOW int lighting(uint32_t op)
{
    int v, n = 1;
    switch (op & 63) {
    case 0x11: lit_color(0, 1); return 1;                           /* INTPL */
    case 0x29: lit_color(1, 1); return 1;                           /* DCPL */
    case 0x14: lamp_colors(); lit_color(1, 1); return 1;            /* CDP */
    case 0x1C: lamp_colors(); lit_color(1, 0); return 1;            /* CC */
    case 0x16: case 0x20: case 0x3F: n = 3;                         /* the three normals: NCDT, NCT, NCCT */
        /* fall through */
    case 0x13: case 0x1E: case 0x1B:                                /* the first: NCDS, NCS, NCCS */
        if (((op & 63) == 0x3F || (op & 63) == 0x1B) && quick_light(op, n)) return 1;
        for (v = 0; v < n; v++) {
            light(v);
            lamp_colors();
            if ((op & 63) == 0x1E || (op & 63) == 0x20) push_color();
            else lit_color(1, (op & 63) == 0x13 || (op & 63) == 0x16);
        }
        return 1;
    }
    return 0;
}
#else
#define lighting(op) 0
#endif

/* The commands the game hardly uses, or never: no fast road. */
void gte_rare(uint32_t op)
{
    int32_t ir0 = (int32_t)d[IR0], ir1 = (int32_t)d[IR1], ir2 = (int32_t)d[IR2], ir3 = (int32_t)d[IR3];
    int i;

    COUNT(op & 63);
    flag = 0;
    set_options(op ^ GTE_SHIFT);
    switch (op & 63) {
    case 0x0C: {                                                    /* OP: cross product with the matrix diagonal */
        int32_t d1 = matrix(ROTATION, 0, 0), d2 = matrix(ROTATION, 1, 1), d3 = matrix(ROTATION, 2, 2);
        set_mac(1, (int64_t)ir3 * d2 - (int64_t)ir2 * d3);
        set_mac(2, (int64_t)ir1 * d3 - (int64_t)ir3 * d1);
        set_mac(3, (int64_t)ir2 * d1 - (int64_t)ir1 * d2);
        for (i = 1; i <= 3; i++) set_ir(i, lm);
        break;
    }
    case 0x28:                                                      /* SQR */
        set_mac(1, (int64_t)ir1 * ir1); set_mac(2, (int64_t)ir2 * ir2); set_mac(3, (int64_t)ir3 * ir3);
        for (i = 1; i <= 3; i++) set_ir(i, lm);
        break;
    case 0x3D:                                                      /* GPF: scale IR by IR0 */
        set_mac(1, (int64_t)ir1 * ir0); set_mac(2, (int64_t)ir2 * ir0); set_mac(3, (int64_t)ir3 * ir0);
        for (i = 1; i <= 3; i++) set_ir(i, lm);
        push_color();
        break;
    case 0x3E: {                                                    /* GPL: the same, added to MAC */
        int64_t m1 = (int64_t)(int32_t)d[MAC1] << sf, m2 = (int64_t)(int32_t)d[MAC2] << sf, m3 = (int64_t)(int32_t)d[MAC3] << sf;
        set_mac(1, (int64_t)ir1 * ir0 + m1); set_mac(2, (int64_t)ir2 * ir0 + m2); set_mac(3, (int64_t)ir3 * ir0 + m3);
        for (i = 1; i <= 3; i++) set_ir(i, lm);
        push_color();
        break;
    }
    default:
        if (lighting(op)) break;
        log_once(0x67E00000 | (op & 63), "GTE command %02X not implemented", op & 63);
    }
    set_flag(flag);
}

/* For whoever does not know the command or the register until the program runs. */
void gte_command_any(uint32_t op) { gte_choose(op); }

uint32_t gte_read_any(int reg)
{
    if (GTE_ODD_READ(reg)) { /* IR1-3 as a 15-bit colour */
        uint32_t color = 0;
        int i;
        for (i = 0; i < 3; i++) {
            int32_t v = (int32_t)d[IR1 + i] >> 7;
            color |= (uint32_t)(v < 0 ? 0 : v > 31 ? 31 : v) << (5 * i);
        }
        return color;
    }
    return gte_plain_read(reg);
}

void gte_write_any(int reg, uint32_t v)
{
    switch (reg) {
    case 32 + FLAG:
        set_flag(v & 0x7FFFF000); break;
    case SXYP: /* writing here pushes the screen coordinate queue */
        d[SXY0] = d[SXY1]; d[SXY1] = d[SXY2]; d[SXY2] = v; break;
    case IRGB:
        d[IR1] = (v & 31) << 7; d[IR2] = ((v >> 5) & 31) << 7; d[IR3] = ((v >> 10) & 31) << 7; break;
    case LZCS: { /* count of leading bits equal to the sign bit */
        uint32_t x = (v & 0x80000000) ? ~v : v, n = 0;
        while (n < 32 && !(x & (0x80000000u >> n))) n++;
        d[LZCS] = v; d[LZCR] = n; break;
    }
    case ORGB: case LZCR: break; /* read only */
    default: gte_plain_write(reg, v);
    }
}

void gte_report(void)
{
#ifndef N64
    int i;
    printf("GTE commands:");
    for (i = 0; i < 64; i++)
        if (n_commands[i]) printf(" %02X x%lu", i, n_commands[i]);
    printf("\n");
#endif
}
