/* Puts one object in the lists of things to draw this picture (USA 8001B7A0). The records come from a pool
 * that is emptied every picture (its next free place at +0x2098 of the block the word at 80061A84 points
 * to); a nearly full pool drops the object, unless it is the hero. What the object is drawn as is in the
 * first byte of its picture entry (+0xE8):
 *   1, a model: a 0x70-byte record linked at +0x2090, filled with the model's frames, the pose, the light,
 *      the colour, and, for some kinds of light, the direction of the light turned into the object's own
 *      axes (by its 3x3 matrix, then made one unit long with the game's integer square root);
 *   4, a 0x48-byte record linked at +0x209C;
 *   2, one sprite, and 5, a row of them: 0x2C and 0x30-byte records linked at +0x2090. Each sprite's texture
 *      is first looked up by a function of the game (80019090) that, once it has found it, marks it with
 *      bit 0x200 and from then on does nothing.
 * `queue_now` is for those that need no looking up, nearly all: 0 when one does, nothing done. queue_for_drawing does them all. */
#include "parts.h"
#include "n_object.h"

static int32_t s16(uint32_t a) { return (int16_t)mem_r16(a); }

static int32_t mul(int32_t a, int32_t b)
{
    int64_t p = (int64_t)a * b;
    cpu.lo = (uint32_t)p; cpu.hi = (uint32_t)((uint64_t)p >> 32);
    return (int32_t)cpu.lo;
}

static int32_t quot(int32_t a, int32_t b) /* b is a square root of something positive: never 0 nor -1 */
{
    cpu.lo = (uint32_t)(a / b); cpu.hi = (uint32_t)(a % b);
    return (int32_t)cpu.lo;
}

/* The game's integer square root (8003D9DC, hand-written), two bits a turn. */
static int32_t root(uint32_t x)
{
    uint32_t r = 0, rest = 0, t;
    int i;
    for (i = 0; i < 16; i++) {
        rest |= x >> 30;
        t = rest - (r * 4 + 1);
        r <<= 1;
        if ((int32_t)t >= 0) { r++; rest = t; }
        x <<= 2; rest <<= 2;
    }
    return (int32_t)r;
}

/* A vector times the object's matrix (+0x84, nine words), each row shifted down 18: the light in its axes. */
static void turn(uint32_t o, int32_t *x, int32_t *y, int32_t *z)
{
    uint32_t a, b, c;
    a = mul(*x, r32(o + 0x90)); a += mul(*y, r32(o + 0x94)); a += mul(*z, r32(o + 0x98));
    b = mul(*x, r32(o + 0x9C)); b += mul(*y, r32(o + 0xA0)); b += mul(*z, r32(o + 0xA4));
    c = mul(*x, r32(o + 0x84)); c += mul(*y, r32(o + 0x88)); c += mul(*z, r32(o + 0x8C));
    *x = (int32_t)a >> 18; *y = (int32_t)b >> 18; *z = (int32_t)c >> 18;
}

/* One unit long (4,096), or all 0. */
static void unit(int32_t *x, int32_t *y, int32_t *z)
{
    uint32_t n = mul(*x, *x);
    int32_t r;
    n += mul(*y, *y); n += mul(*z, *z);
    if (!n) { *x = *y = *z = 0; return; }
    r = root(n);
    *x = quot((int32_t)((uint32_t)*x << 12), r);
    *y = quot((int32_t)((uint32_t)*y << 12), r);
    *z = quot((int32_t)((uint32_t)*z << 12), r);
}

enum { BLOCK = 0x80061A84 };

static int model(uint32_t o, uint32_t pair, uint32_t rec)
{
    uint32_t p = r32(BLOCK), m = r32(o + 8), frame0 = r32(m + 0x20), frame1 = r32(m + 0x24), q, kind, light, i, w, v1;
    int32_t x, y, z, lx, ly, lz;

    w32(p + 0x2098, rec + 0x70);
    w32(rec, r32(r32(BLOCK) + 0x2090));
    w32(r32(BLOCK) + 0x2090, rec);
    m = r32(o + 8);
    kind = mem_r8(o + 0x121);
    q = r32(m + 0x28);
    w32(rec + 0x14, m);
    w32(rec + 4, r32(pair));
    w32(rec + 0x10, o);
    w32(rec + 0x50, r32(o + 0xA0));
    w32(rec + 0x18, r32(o + 0xAC) & 0x100000 ? r32(o + 0xE4) : r32(0x80069034));
    w32(rec + 0x24, r32(o + 0xAC) & 0x40000 ? 0x8003E034 : 0x8003DEF4);
    if (!kind) kind = r32(0x80067A1C);
    light = mem_r8(o + 0x122);
    w32(rec + 0x28, r32(0x8005C230 + light * 4));
    w32(rec + 0x2C, r32(0x8005C250 + light * 4));
    if (light == 6) w32(rec + 0x4C, r32(o + 0x13C));
    if (light == 3 || light == 4) {
        kind = 6;
        x = s16(o + 0x2E); y = s16(o + 0x30); z = s16(o + 0x32);
        if (light == 4) turn(o, &x, &y, &z);
        w32(rec + 0x50, (uint32_t)y << 16 | (x & 0xFFFF));
        w32(rec + 0x54, (uint32_t)z);
        i = mem_r8(o + 0x120);
        if (i == 10 || i == 15) {
            lx = (int32_t)(r32(0x80065CF0) - r32(o + 0x60)) >> 8;
            ly = (int32_t)(r32(0x80065CF4) - r32(o + 0x64)) >> 8;
            lz = (int32_t)(r32(0x80065CF8) - r32(o + 0x68)) >> 8;
            unit(&lx, &ly, &lz);
        } else { lx = -0xB50; ly = 0; lz = 0xB50; }
        if (light == 4) turn(o, &lx, &ly, &lz);
        lx = (int32_t)((uint32_t)lx + x); ly = (int32_t)((uint32_t)ly + y + z); /* sic: the third coordinate is added to the second */
        unit(&lx, &ly, &lz);
        w32(rec + 0x58, (uint32_t)ly << 16 | (lx & 0xFFFF));
        w32(rec + 0x5C, (uint32_t)lz);
    }
    w32(rec + 0x48, r32(o + 0x118));
    i = kind - 10;
    if (i == 4 || i == 20) { /* 14 and 30 */
        uint32_t f = r32(0x80067A28);
        if (!(f & 0x1000)) kind = 6;
        else if ((o == r32(HERO) || r32(o + 0xB4) == 0x3001E) && !(f & 0x2000000)) kind = 6;
        else if (o == r32(HERO) && 0x64000 < (int32_t)(r32(o + 0x64) - ((int32_t)r32(0x800676E4) >> 4))) kind = 6;
        else i = 0;
    }
    if (i == 0 || i == 8 || i == 12) { /* 10, 18, 22 */
        if ((int32_t)r32(o + 0xAC) < 0) {
            uint32_t a = r32(o + 0x134);
            w32(rec + 0x54, r32(a) << 4);
            w32(rec + 0x58, r32(a + 4));
            w32(rec + 0x5C, r32(a + 8));
            w32(rec + 0x48, r32(o + 0x118) + r32(a + 0x14));
            w32(rec + 0x4C, r32(o + 0x118) + r32(a + 0x18));
            w32(rec + 0x64, r32(a + 0xC));
            w32(rec + 0x68, r32(a + 0x10));
        } else {
            w32(rec + 0x54, r32(0x800676E4));
            w32(rec + 0x48, r32(o + 0x118) + r32(0x80067A20));
            w32(rec + 0x4C, r32(o + 0x118) + r32(0x80067A24));
            w32(rec + 0x58, r32(0x800676E8));
            v1 = r32(0x800676EC);
            w32(rec + 0x64, 0);
            w32(rec + 0x68, 0);
            w32(rec + 0x5C, v1);
        }
    } else if (i == 16) { /* 26 */
        w32(rec + 0x68, 0x8006AEB8);
        w32(rec + 0x64, 0);
    }
    if (frame0 == frame1) {
        w32(rec + 8, r32(0x8005C2F8 + kind * 4));
        v1 = r32(0x8005C270 + kind * 4);
        w32(rec + 0x30, frame1);
        w = 0x40000000;
    } else {
        w32(rec + 8, r32(0x8005C2F8 + (kind + 1) * 4));
        v1 = r32(0x8005C270 + (kind + 1) * 4);
        w32(rec + 0x30, frame0);
        w32(rec + 0x34, frame1);
        w = 0x60000000;
    }
    w32(rec + 0x1C, w);
    w32(rec + 0xC, v1);
    if (mem_r16(o + 0xB6) == 0x38) w32(rec + 0x1C, r32(rec + 0x1C) | 0x10000000);
    if (r32(o + 0xAC) & 0x10000000) {
        uint32_t a = r32(0x800690C4);
        if (a && o == r32(a + 0x44)) w32(cpu.r[GP] + 0x220, rec);
        a = r32(0x800691E0);
        if (a && o == r32(a + 0x44)) w32(cpu.r[GP] + 0x224, rec);
    }
    w32(rec + 0x38, r32(q + 0x14));
    w32(rec + 0x3C, r32(q + 0x18));
    w32(rec + 0x40, r32(q + 0x1C));
    w32(rec + 0x44, r32(q + 0x20));
    w32(rec + 0x6C, r32(q + 0x10));
    w32(rec + 0x60, (int32_t)r32(q + 0xC) < 6 ? 0 : r32(q + 0x24));
    if (s16(o + 0x26)) {
        w32(rec + 0x20, (uint32_t)s16(o + 0x3A) << 20 | (uint32_t)s16(o + 0x3C) << 12 | (uint32_t)s16(o + 0x3E) << 4);
        w32(rec + 0x1C, r32(rec + 0x1C) | (uint32_t)s16(o + 0x26));
    }
    v1 = r32(rec + 0x1C);
    if ((int32_t)r32(o + 0x78) < 0) v1 |= 0x80000000;
    w32(rec + 0x1C, v1);
    cpu.r[V0] = 0x80000000; cpu.r[V1] = v1;
    return 1;
}

/* The end shared by both kinds of sprite: the pose, and the record's last words. v1 as the original leaves it
 * when the pose is not there. */
static void pose(uint32_t o, uint32_t rec, uint32_t v1)
{
    int32_t h = s16(o + 0x26);
    if (h) {
        w32(rec + 0x20, (uint32_t)s16(o + 0x3A) << 20 | (uint32_t)s16(o + 0x3C) << 12 | (uint32_t)s16(o + 0x3E) << 4);
        v1 = (uint32_t)s16(o + 0x3E) << 4;
    }
    w32(rec + 0x1C, (uint32_t)h);
    cpu.r[V0] = (uint32_t)h; cpu.r[V1] = v1;
}

static int marked(uint32_t piece) { return mem_r16(piece + 6) & 0x200; }

/* A new record of n bytes at the head of the list at +0x2090. */
static uint32_t take(uint32_t n)
{
    uint32_t rec = r32(r32(BLOCK) + 0x2098);
    w32(r32(BLOCK) + 0x2098, rec + n);
    w32(rec, r32(r32(BLOCK) + 0x2090));
    w32(r32(BLOCK) + 0x2090, rec);
    return rec;
}

static void sprite(uint32_t o, uint32_t pair, uint32_t what, uint32_t at, uint32_t place)
{
    uint32_t rec = take(0x2C), word = r32(o + 0x120), kind;
    kind = word >> 8 & 0xFF;
    if (!kind) kind = (word & 0xFF) == 6 || (word & 0xFF) == 13 ? 4 : r32(0x80067A2C);
    w32(rec + 0x14, r32(o + 8));
    w32(rec + 4, r32(pair));
    w32(rec + 8, r32(0x8005C2F8 + kind * 4));
    w32(rec + 0x10, o);
    w32(rec + 0x24, what + at * 16 + 8);
    w32(rec + 0xC, r32(0x8005C270 + kind * 4));
    pose(o, rec, r32(0x8005C270 + kind * 4));
    w32(rec + 0x28, place);
}

static void sprites(uint32_t o, uint32_t pair, uint32_t what, uint32_t at, uint32_t place)
{
    uint32_t rec = take(0x30);
    w32(rec + 0x14, r32(o + 8));
    w32(rec + 4, r32(pair));
    w32(rec + 8, r32(0x8005C300));
    w32(rec + 0x10, o);
    w32(rec + 0x24, what);
    w32(rec + 0xC, r32(0x8005C278));
    pose(o, rec, 0x80061A78);
    w32(rec + 0x28, place);
    w32(rec + 0x2C, at);
}

int queue_now(void)
{
    uint32_t pair = cpu.r[A1], at, piece, i, n, o = cpu.r[A0], p = r32(BLOCK), what = r32(o + 0xE8), next = r32(p + 0x2098), kind;

    if (next - r32(p + 0x2094) + 0xE0 >= 0x1A41 && o != r32(HERO)) { cpu.r[V0] = r32(HERO); cpu.r[V1] = r32(o + 0xEC); return 1; }
    kind = mem_r8(what);
    if (kind == 1) return model(o, cpu.r[A1], next);
    if (kind == 4) {
        uint32_t first = r32(p + 0x209C);
        w32(p + 0x209C, next);
        p = r32(BLOCK);
        w32(p + 0x2098, r32(p + 0x2098) + 0x48);
        w32(r32(r32(BLOCK) + 0x209C), first);
        w32(r32(r32(BLOCK) + 0x209C) + 4, o);
        cpu.r[V0] = r32(r32(BLOCK) + 0x209C); cpu.r[V1] = r32(BLOCK);
        return 1;
    }
    at = r32(o + 0xEC) >> 8;
    if (kind == 2) {
        if (!marked(what + at * 16 + 12)) return 0;
        sprite(o, pair, what, at, r32(pair + 4));
        return 1;
    }
    if (kind == 5) {
        n = r32(what + 8);
        for (i = 0, piece = what + at * n * 24 + 16; (int32_t)i < (int32_t)n; i++, piece += 24)
            if (!marked(piece)) return 0;
        sprites(o, pair, what, at, r32(pair + 4));
        return 1;
    }
    cpu.r[V0] = kind < 3 ? 1 : 5; cpu.r[V1] = kind;
    return 1;
}

/* a0: the object; a1: two words more for its record. */
uint32_t queue_for_drawing(uint32_t pc)
{
    uint32_t o, what;
    switch (pc) {
    case 0:
        SPARE(COMPILED);
        if (queue_now()) return R[RA];
        o = R[A0]; what = r32(o + 0xE8);
        frame_in(0x68, 0x40, 9);
        R[S3] = r32(o + 0xEC) >> 8; R[S4] = o; R[S5] = R[A1];
        if (mem_r8(what) == 2) {
            R[S0] = BLOCK - 12; R[S1] = what; R[S2] = r32(R[S5] + 4);
            R[A0] = what + R[S3] * 16 + 12; R[A1] = what + 4;
            CALL(80019090, 2, 8001B880);
            sprite(R[S4], R[S5], R[S1], R[S3], R[S2]);
        } else {
            R[S0] = 0; R[S1] = what + R[S3] * r32(what + 8) * 24 + 12; R[S2] = what; R[S6] = r32(R[S5] + 4);
            do {
                R[A0] = R[S1] + 4; R[A1] = R[S2] + 4;
                CALL(80019090, 2, 8001B9E0);
                R[S1] += 24;
            } while ((int32_t)++R[S0] < i32(R[S2] + 8));
            sprites(R[S4], R[S5], R[S2], R[S3], R[S6]);
        }
        SPARE(COMPILED);
        return frame_out(0x68, 0x40, 9);
    default:
        return leave_it(pc);
    }
}
