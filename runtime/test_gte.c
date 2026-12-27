/* Checks the 3D coprocessor: against cases worked out by hand, and against a plain version
 * of itself with random and extreme numbers, all 64 registers after every step. Run with
 * `make test`; test_gte.exe <millions> runs the second part for longer. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

void log_once(uint32_t key, const char *fmt, ...) { (void)key; (void)fmt; }
void fatal(const char *fmt, ...) { printf("fatal: %s\n", fmt); exit(1); }

static int failures;

static void expect(const char *what, uint32_t got, uint32_t want)
{
    if (got != want) { printf("FAIL %s: got %08X, want %08X\n", what, got, want); failures++; }
}

/* ---- The reference: the coprocessor as first written, one step after another, with nothing
 * done for speed. It lives only here. Do not improve it: it is what runtime/gte.c must equal. ---- */

/* Data registers. */
enum { VXY0, VZ0, VXY1, VZ1, VXY2, VZ2, RGBC, OTZ, IR0, IR1, IR2, IR3, SXY0, SXY1, SXY2, SXYP,
       SZ0, SZ1, SZ2, SZ3, RGB0, RGB1, RGB2, RES1, MAC0, MAC1, MAC2, MAC3, IRGB, ORGB, LZCS, LZCR };
/* Control registers: three 3x3 matrices, each followed by a 3-element vector. */
enum { ROTATION = 0, TRANSLATION = 5, LIGHT = 8, BACKGROUND = 13, COLOR = 16, FAR_COLOR = 21,
       OFX = 24, OFY, H, DQA, DQB, ZSF3, ZSF4, FLAG };

static uint32_t d[32], c[32], flag;
static int sf, lm; /* per command: result shift (0 or 12) and "limit IR to positive" */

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

static void set_mac0(int64_t v)
{
    if (v > 0x7FFFFFFFLL) flag |= 1u << 16;
    else if (v < -0x80000000LL) flag |= 1u << 15;
    d[MAC0] = (uint32_t)v;
}

static void push_color(void)
{
    uint32_t r = (uint32_t)clamp((int32_t)d[MAC1] >> 4, 0, 255, 1u << 21);
    uint32_t g = (uint32_t)clamp((int32_t)d[MAC2] >> 4, 0, 255, 1u << 20);
    uint32_t b = (uint32_t)clamp((int32_t)d[MAC3] >> 4, 0, 255, 1u << 19);
    d[RGB0] = d[RGB1]; d[RGB1] = d[RGB2];
    d[RGB2] = r | g << 8 | b << 16 | (d[RGBC] & 0xFF000000);
}

/* Perspective division H / SZ3, the way the hardware does it: a reciprocal
 * table and one Newton-Raphson step. Result is 1.16 fixed point, capped. */
static uint32_t divide(uint32_t h, uint32_t sz)
{
    static uint8_t table[257];
    uint32_t z = 0, u;
    int64_t n, dv;
    int i;

    if (!table[0])
        for (i = 0; i < 257; i++) {
            int v = (0x40000 / (i + 0x100) + 1) / 2 - 0x101;
            table[i] = (uint8_t)(v < 0 ? 0 : v);
        }
    if (h >= sz * 2) { flag |= 1u << 17; return 0x1FFFF; }
    while (!((sz << z) & 0x8000)) z++;
    n = (int64_t)h << z;
    dv = sz << z;
    u = table[(dv - 0x7FC0) >> 7] + 0x101u;
    dv = (0x2000080 - dv * u) >> 8;
    dv = (0x0000080 + dv * u) >> 8;
    n = (n * dv + 0x8000) >> 16;
    return n > 0x1FFFF ? 0x1FFFF : (uint32_t)n;
}

/* Rotate, translate and project one vertex: the heart of every 3D frame. */
static void project(int v)
{
    int32_t x = (int16_t)d[v * 2], y = (int16_t)(d[v * 2] >> 16), z = (int16_t)d[v * 2 + 1];
    int64_t mac[3], sx, sy, depth;
    int32_t zs;
    uint32_t n;
    int i;

    for (i = 0; i < 3; i++) {
        mac[i] = ((int64_t)(int32_t)c[TRANSLATION + i] << 12) + (int64_t)matrix(ROTATION, i, 0) * x
               + (int64_t)matrix(ROTATION, i, 1) * y + (int64_t)matrix(ROTATION, i, 2) * z;
        set_mac(i + 1, mac[i]);
    }
    set_ir(1, lm);
    set_ir(2, lm);
    /* Hardware quirk: IR3's overflow flag looks at the value before the sf shift. */
    zs = (int32_t)(mac[2] >> 12);
    if (zs < -0x8000 || zs > 0x7FFF) flag |= 1u << 22;
    { uint32_t keep = flag; set_ir(3, lm); flag = keep; }

    d[SZ0] = d[SZ1]; d[SZ1] = d[SZ2]; d[SZ2] = d[SZ3];
    d[SZ3] = (uint32_t)clamp(zs, 0, 0xFFFF, 1u << 18);

    n = divide(c[H] & 0xFFFF, d[SZ3]);
    sx = (int64_t)n * (int16_t)d[IR1] + (int32_t)c[OFX];
    sy = (int64_t)n * (int16_t)d[IR2] + (int32_t)c[OFY];
    set_mac0(sx);
    set_mac0(sy);
    d[SXY0] = d[SXY1]; d[SXY1] = d[SXY2];
    d[SXY2] = (uint32_t)(clamp(sx >> 16, -0x400, 0x3FF, 1u << 14) & 0xFFFF)
            | (uint32_t)clamp(sy >> 16, -0x400, 0x3FF, 1u << 13) << 16;

    depth = (int64_t)n * (int16_t)c[DQA] + (int32_t)c[DQB]; /* fog factor */
    set_mac0(depth);
    d[IR0] = (uint32_t)clamp(depth >> 12, 0, 0x1000, 1u << 12);
}

/* Blend a colour towards the far colour by IR0 (fog), then queue it. Inputs are 44-bit MAC values. */
static void depth_cue(int64_t m1, int64_t m2, int64_t m3)
{
    int64_t m[3];
    int i;

    m[0] = m1; m[1] = m2; m[2] = m3;
    for (i = 0; i < 3; i++) {
        set_mac(i + 1, ((int64_t)(int32_t)c[FAR_COLOR + i] << 12) - m[i]);
        set_ir(i + 1, 0);
        set_mac(i + 1, (int64_t)(int16_t)d[IR1 + i] * (int16_t)d[IR0] + m[i]);
    }
    for (i = 1; i <= 3; i++) set_ir(i, lm);
    push_color();
}

static void average_z(int count)
{
    int64_t sum = (int64_t)d[SZ1] + d[SZ2] + d[SZ3] + (count == 4 ? d[SZ0] : 0);
    int64_t v = (int16_t)c[count == 4 ? ZSF4 : ZSF3] * sum;
    set_mac0(v);
    d[OTZ] = (uint32_t)clamp(v >> 12, 0, 0xFFFF, 1u << 18);
}

static void multiply_vector(uint32_t op)
{
    int mx = (int)(op >> 17) & 3, vv = (int)(op >> 15) & 3, cv = (int)(op >> 13) & 3, i;
    int32_t x, y, z;

    if (vv == 3) { x = (int16_t)d[IR1]; y = (int16_t)d[IR2]; z = (int16_t)d[IR3]; }
    else { x = (int16_t)d[vv * 2]; y = (int16_t)(d[vv * 2] >> 16); z = (int16_t)d[vv * 2 + 1]; }
    if (mx == 3) { log_once(0x67E0FF00, "GTE MVMVA with the invalid matrix"); return; }

    for (i = 0; i < 3; i++) {
        int64_t t = cv == 3 ? 0 : (int64_t)(int32_t)c[TRANSLATION + cv * 8 + i] << 12;
        int64_t a = (int64_t)matrix(mx * 8, i, 0) * x;
        int64_t b = (int64_t)matrix(mx * 8, i, 1) * y + (int64_t)matrix(mx * 8, i, 2) * z;
        /* Hardware bug: with the far colour as translation, the first term is lost. */
        set_mac(i + 1, cv == 2 ? b : t + a + b);
    }
    for (i = 1; i <= 3; i++) set_ir(i, lm);
}

/* The colour commands, one step of the manual after another. */
static void irs(void) { int i; for (i = 1; i <= 3; i++) set_ir(i, lm); }
static void by_matrix(int m, int t, int32_t x, int32_t y, int32_t z) /* t: the vector added, or -1 */
{
    int i;
    for (i = 0; i < 3; i++)
        set_mac(i + 1, (t < 0 ? 0 : (int64_t)(int32_t)c[t + i] * 4096) + (int64_t)matrix(m, i, 0) * x + (int64_t)matrix(m, i, 1) * y + (int64_t)matrix(m, i, 2) * z);
    irs();
}
static void normal_color(int v) /* the lamps on normal v, then their colours; v = -1: only the colours */
{
    if (v >= 0) by_matrix(LIGHT, -1, (int16_t)d[v * 2], (int16_t)(d[v * 2] >> 16), (int16_t)d[v * 2 + 1]);
    by_matrix(COLOR, BACKGROUND, (int16_t)d[IR1], (int16_t)d[IR2], (int16_t)d[IR3]);
}
static void own_color(int fog)
{
    int64_t r = (int64_t)(d[RGBC] & 0xFF) * (int16_t)d[IR1] * 16, g = (int64_t)(d[RGBC] >> 8 & 0xFF) * (int16_t)d[IR2] * 16, b = (int64_t)(d[RGBC] >> 16 & 0xFF) * (int16_t)d[IR3] * 16;
    if (fog) { depth_cue(r, g, b); return; }
    set_mac(1, r); set_mac(2, g); set_mac(3, b);
    irs();
    push_color();
}

static void ref_command(uint32_t op)
{
    int32_t ir1 = (int16_t)d[IR1], ir2 = (int16_t)d[IR2], ir3 = (int16_t)d[IR3], ir0 = (int16_t)d[IR0];
    int i;

    flag = 0;
    sf = (op & (1 << 19)) ? 12 : 0;
    lm = (int)(op >> 10) & 1;

    switch (op & 63) {
    case 0x01: project(0); break;                                   /* RTPS */
    case 0x30: project(0); project(1); project(2); break;           /* RTPT */
    case 0x06: {                                                    /* NCLIP: which way a triangle faces */
        int64_t x0 = (int16_t)d[SXY0], y0 = (int16_t)(d[SXY0] >> 16);
        int64_t x1 = (int16_t)d[SXY1], y1 = (int16_t)(d[SXY1] >> 16);
        int64_t x2 = (int16_t)d[SXY2], y2 = (int16_t)(d[SXY2] >> 16);
        set_mac0(x0 * y1 + x1 * y2 + x2 * y0 - x0 * y2 - x1 * y0 - x2 * y1);
        break;
    }
    case 0x0C: {                                                    /* OP: cross product with the matrix diagonal */
        int32_t d1 = matrix(ROTATION, 0, 0), d2 = matrix(ROTATION, 1, 1), d3 = matrix(ROTATION, 2, 2);
        set_mac(1, (int64_t)ir3 * d2 - (int64_t)ir2 * d3);
        set_mac(2, (int64_t)ir1 * d3 - (int64_t)ir3 * d1);
        set_mac(3, (int64_t)ir2 * d1 - (int64_t)ir1 * d2);
        for (i = 1; i <= 3; i++) set_ir(i, lm);
        break;
    }
    case 0x10:                                                      /* DPCS: fog on the current colour */
        depth_cue((int64_t)(d[RGBC] & 0xFF) << 16, (int64_t)((d[RGBC] >> 8) & 0xFF) << 16, (int64_t)((d[RGBC] >> 16) & 0xFF) << 16);
        break;
    case 0x2A:                                                      /* DPCT: fog on the three queued colours */
        for (i = 0; i < 3; i++)
            depth_cue((int64_t)(d[RGB0] & 0xFF) << 16, (int64_t)((d[RGB0] >> 8) & 0xFF) << 16, (int64_t)((d[RGB0] >> 16) & 0xFF) << 16);
        break;
    case 0x12: multiply_vector(op); break;                          /* MVMVA */
    case 0x28:                                                      /* SQR */
        set_mac(1, (int64_t)ir1 * ir1); set_mac(2, (int64_t)ir2 * ir2); set_mac(3, (int64_t)ir3 * ir3);
        for (i = 1; i <= 3; i++) set_ir(i, lm);
        break;
    case 0x2D: average_z(3); break;                                 /* AVSZ3 */
    case 0x2E: average_z(4); break;                                 /* AVSZ4 */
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
    case 0x11: depth_cue((int64_t)ir1 * 4096, (int64_t)ir2 * 4096, (int64_t)ir3 * 4096); break; /* INTPL */
    case 0x29: own_color(1); break;                                 /* DCPL */
    case 0x14: normal_color(-1); own_color(1); break;               /* CDP */
    case 0x1C: normal_color(-1); own_color(0); break;               /* CC */
    case 0x13: normal_color(0); own_color(1); break;                /* NCDS */
    case 0x16: for (i = 0; i < 3; i++) { normal_color(i); own_color(1); } break; /* NCDT */
    case 0x1B: normal_color(0); own_color(0); break;                /* NCCS */
    case 0x3F: for (i = 0; i < 3; i++) { normal_color(i); own_color(0); } break; /* NCCT */
    case 0x1E: normal_color(0); push_color(); break;                /* NCS */
    case 0x20: for (i = 0; i < 3; i++) { normal_color(i); push_color(); } break; /* NCT */
    default:
        log_once(0x67E00000 | (op & 63), "GTE command %02X not implemented", op & 63);
    }
    c[FLAG] = flag | ((flag & 0x7F87E000) ? 0x80000000u : 0);
}

static uint32_t color555(void)
{
    uint32_t r = (uint32_t)clamp((int16_t)d[IR1] >> 7, 0, 31, 0);
    uint32_t g = (uint32_t)clamp((int16_t)d[IR2] >> 7, 0, 31, 0);
    uint32_t b = (uint32_t)clamp((int16_t)d[IR3] >> 7, 0, 31, 0);
    return r | g << 5 | b << 10;
}

static uint32_t ref_read(int reg)
{
    if (reg == SXYP) return d[SXY2];
    if (reg == IRGB || reg == ORGB) return color555();
    return reg < 32 ? d[reg] : c[reg - 32];
}

static void ref_write(int reg, uint32_t v)
{
    if (reg >= 32) {
        reg -= 32;
        if (reg == 4 || reg == 12 || reg == 20 || reg == H || reg == DQA || reg == ZSF3 || reg == ZSF4)
            v = (uint32_t)(int16_t)v; /* 16-bit registers read back sign-extended (H too: a hardware oddity) */
        else if (reg == FLAG)
            v = (v & 0x7FFFF000) | ((v & 0x7F87E000) ? 0x80000000u : 0);
        c[reg] = v;
        return;
    }
    switch (reg) {
    case VZ0: case VZ1: case VZ2: case IR0: case IR1: case IR2: case IR3:
        d[reg] = (uint32_t)(int16_t)v; break;
    case OTZ: case SZ0: case SZ1: case SZ2: case SZ3:
        d[reg] = v & 0xFFFF; break;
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
    default: d[reg] = v;
    }
}

/* ---- End of the reference. ---- */

enum { C = 32 }; /* control registers start here */

/* Translated code names registers and commands as constants, and then the compiler picks
 * another road through r64.h than for a number known only while running. Both are tried. */
#define EACH4(X, n) X(n) X(n + 1) X(n + 2) X(n + 3)
#define EACH16(X, n) EACH4(X, n) EACH4(X, n + 4) EACH4(X, n + 8) EACH4(X, n + 12)
#define EACH64(X) EACH16(X, 0) EACH16(X, 16) EACH16(X, 32) EACH16(X, 48)
#define READ(n) case n: return gte_read(n);
#define WRITE(n) case n: gte_write(n, v); break;
static uint32_t read_constant(int reg) { switch (reg) { EACH64(READ) } return 0; }
static void write_constant(int reg, uint32_t v) { switch (reg) { EACH64(WRITE) } }

/* The commands exactly as this game has them. */
#define GAME(X) X(0x4A180001) X(0x4A280030) X(0x4B400006) X(0x4B58002D) X(0x4B68002E) X(0x4A780010) X(0x4AF8002A) \
    X(0x4A486012) X(0x4A49E012) X(0x4A4AE012) X(0x4A4A6012) X(0x4A4B6012) X(0x4A4BE012) X(0x4A48E012) X(0x4A496012) \
    X(0x4A480012) X(0x4BA0003E)
#define LIST(op) op,
static const uint32_t game[] = { GAME(LIST) };
enum { N_GAME = sizeof game / sizeof *game };
#define COMMAND(op) case op: gte_command(op); break;
static void command_constant(uint32_t op) { switch (op) { GAME(COMMAND) } }

static uint32_t seed = 1;
static uint32_t rnd(void) /* xorshift: the same numbers on every machine */
{
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return seed;
}

/* A number for a register. Some are anything at all, some sit on the edges where things
 * overflow, some are like the game's, so that the fast roads are taken as well. */
static int wild; /* only the first two sorts */
static uint32_t number(int reg)
{
    static const uint32_t edge[] = { 0, 1, 0xFFFFFFFF, 0x7FFF, 0x8000, 0xFFFF, 0xFFFF8000, 0xFFFF7FFF, 0x10000, 0x7FFFFFFF,
        0x80000000, 0x7FFF7FFF, 0x80008000, 0x80007FFF, 0x7FFF8000, 0x1000, 0xFFFFF000, 0x0FFF, 0x1001, 0x7FF80000,
        0x00FFFFFF, 0x03FF03FF, 0xFC00FC00, 0x04000400 };
    uint32_t r = rnd(), kind = rnd() % (wild ? 4 : 64);

    if (kind < 1) return r;
    if (kind < 2) return edge[r % (sizeof edge / sizeof *edge)];
    if (kind < 3) return edge[r % (sizeof edge / sizeof *edge)] + rnd() % 5 - 2;
    if (kind < 4) return (uint32_t)((int32_t)r >> (rnd() & 31)); /* every size equally often */
    if ((reg >= C && reg < C + 5) || (reg >= C + 8 && reg < C + 13) || (reg >= C + 16 && reg < C + 21)) /* matrices: up to 1.0 */
        return ((r & 0x1FFF) - 0x1000) << 16 | (((r >> 13 & 0x1FFF) - 0x1000) & 0xFFFF);
    if (reg >= C + 21 && reg < C + 24) return r & 0xFF0;              /* far colour */
    if (reg >= C + 24 && reg < C + 26) return (r & 0x1FF) << 16;      /* screen centre */
    if (reg >= C && reg < C + 24) return (r & 0x3FFF) - 0x1000;       /* translations */
    if (reg == C + 26) return r & 0x3FF;                              /* screen distance */
    if (reg == 6 || (reg >= 20 && reg < 23)) return r;                /* colours */
    if (reg >= 12 && reg < 16) return (r & 0x03FF03FF) - 0x00800080;  /* screen */
    if (reg == 8) return r & 0xFFF;                                   /* how much fog */
    if (reg < 6 && !(reg & 1)) return (r & 0x07FF07FF) - 0x04000400;  /* vertices */
    return (r & 0xFFF) - (reg < 16 ? 0x800 : 0);
}

static int same(const char *after, uint32_t what)
{
    int i, bad = 0;
    for (i = 0; i < 64; i++) {
        uint32_t want = ref_read(i), got = gte_read(i), got2 = read_constant(i);
        if (got == want && got2 == want) continue;
        printf("FAIL after %s %08X: register %d is %08X (as a constant %08X), should be %08X\n", after, what, i, got, got2, want);
        bad = 1;
    }
    failures += bad;
    return !bad;
}

static void set(int reg, uint32_t v)
{
    ref_write(reg, v);
    if (rnd() & 1) write_constant(reg, v); else gte_write(reg, v);
}

static void against_reference(long steps)
{
    static unsigned long clean[64], flagged[64], points, boxes[2];
    static const uint8_t known[] = { 0x01, 0x30, 0x06, 0x2D, 0x2E, 0x10, 0x2A, 0x12, 0x0C, 0x28, 0x3D, 0x3E };
    long n;
    int i;

    for (i = 0; i < 64; i++) set(i, 0);
    for (n = 0; n < steps; n++) {
        uint32_t op, point[2], keep[64];
        if (n % 8 == 0) wild = rnd() % 4 == 0;
        if (n % 8 == 0) for (i = 0; i < 64; i++) set(i, number(i));
        else for (i = (int)(rnd() % 4); i > 0; i--) {
            int reg = (int)(rnd() & 63);
            uint32_t v = number(reg);
            set(reg, v);
            if (!same("writing register", (uint32_t)reg)) return;
        }
        memcpy(keep, gte_reg, sizeof keep); /* the short road for our own routines: the same place and depth */
        gte_point(gte_reg[0], gte_reg[1], &point[0], &point[1]);
        memcpy(gte_reg, keep, sizeof keep);
        { /* and a box, asked at once or corner by corner */
            uint32_t k, at, far, xy = n % 3 ? gte_reg[0] & ~0x10000u : gte_reg[0], z = gte_reg[1];
            int is = 0;
            for (k = 0; k < 8; k++) {
                gte_point((k & 1 ? (xy + 0x1FE0) & 0xFFFEFFFF : xy) + (k & 2 ? 0x1FE00000 : 0), k & 4 ? z + 0x1FE0 : z, &at, &far);
                memcpy(gte_reg, keep, sizeof keep);
                is |= at >> 16 < TALL && (at & 0xFFFF) < 0x200 && far >= 0xC8;
            }
            boxes[is]++;
            if (gte_box_seen(xy, z) != is) { printf("box %08X %08X: should be %d\n", (unsigned)xy, (unsigned)z, is); failures++; return; }
            memcpy(gte_reg, keep, sizeof keep);
        }
        if (rnd() & 1) {
            op = game[rnd() % N_GAME];
            command_constant(op);
        } else {
            op = rnd();
            if (rnd() % 64) op = (op & ~63u) | known[rnd() % sizeof known];
            if (rnd() & 1) op = (op & ~0x400u) | 0x80000; /* divide by 4096, keep the sign: what the game does */
            gte_command(op);
        }
        ref_command(op);
        if (!same("command", op)) return;
        if ((op & 0x3F) == 1 && (op & 0x80000) && !(op & 0x400)) {
            points++;
            expect("short road, place", point[0], ref_read(14));
            expect("short road, depth", point[1], ref_read(19));
            if (failures > 5) return;
        }
        if (ref_read(C + 31)) flagged[op & 63]++; else clean[op & 63]++;
    }
    /* The comparison is worth nothing for a command that only ever overflowed, or never did. */
    printf("short road: %lu points; boxes: %lu seen, %lu not\n", points, boxes[1], boxes[0]);
    printf("command: times without any flag / with flags\n");
    for (i = 0; i < (int)sizeof known; i++) {
        printf("  %02X: %lu / %lu\n", known[i], clean[known[i]], flagged[known[i]]);
        if (clean[known[i]] < 100 || flagged[known[i]] < 100) { printf("FAIL: too few\n"); failures++; }
    }
}

/* The division has tables with a place for every depth: try all depths. With no rotation and
 * a fog slope of 1, MAC0 is the quotient itself. */
static void every_depth(void)
{
    static const uint32_t screen[] = { 0, 1, 2, 255, 256, 280, 500, 1000, 0x7FFF, 0x8000, 0xFFFE, 0xFFFF };
    uint32_t sz, i;
    for (i = 0; i < 64; i++) set((int)i, 0);
    set(C + 27, 1);
    for (sz = 0; sz < 0x10000 && failures < 5; sz++) {
        set(C + 7, sz);
        for (i = 0; i < sizeof screen / sizeof *screen + 4; i++) {
            uint32_t h = i < sizeof screen / sizeof *screen ? screen[i] : i & 1 ? rnd() : rnd() % (sz * 2 + 1);
            if (i == 13) h = sz * 2 - 1; /* the largest quotient there is: the only one that needs the cap */
            ref_write(C + 26, h); gte_write(C + 26, h);
            ref_command(0x4A180001); gte_command(0x4A180001);
            expect("quotient", gte_read(24), ref_read(24));
            expect("division flag", gte_read(C + 31), ref_read(C + 31));
        }
    }
}

int main(int argc, char **argv)
{
    /* Identity rotation, object 1000 units in front of the camera, screen distance 500:
     * everything is halved on screen (500 / 1000). */
    gte_write(C + 0, 0x1000); gte_write(C + 2, 0x1000); gte_write(C + 4, 0x1000);
    gte_write(C + 7, 1000);          /* translation Z */
    gte_write(C + 26, 500);          /* H */
    gte_write(C + 24, 160 << 16);    /* screen centre X */
    gte_write(C + 25, 120 << 16);    /* screen centre Y */
    gte_write(0, (50u << 16) | 100); /* vertex 0 = (100, 50, 0) */
    gte_write(1, 0);
    gte_command(0x00080001 | 0x00100000); /* RTPS, sf = 1 */
    expect("RTPS depth", gte_read(19), 1000);
    expect("RTPS screen X", gte_read(14) & 0xFFFF, 160 + 50);
    expect("RTPS screen Y", gte_read(14) >> 16, 120 + 25);
    expect("RTPS flags", gte_read(C + 31), 0);

    /* A vertex behind the screen plane cannot be divided: the flag must say so. */
    gte_write(C + 7, 100);
    gte_command(0x00180001);
    expect("RTPS divide overflow flag", gte_read(C + 31) & (1u << 17), 1u << 17);

    /* NCLIP: twice the signed area of the screen triangle (0,0) (10,0) (0,10). */
    gte_write(12, 0); gte_write(13, 10); gte_write(14, 10u << 16);
    gte_command(0x00000006);
    expect("NCLIP", gte_read(24), 100);

    /* AVSZ3: average of three depths with ZSF3 = 0x1000 / 3. */
    gte_write(17, 300); gte_write(18, 600); gte_write(19, 900);
    gte_write(C + 29, 0x1000 / 3);
    gte_command(0x0000002D);
    expect("AVSZ3", gte_read(7), 599); /* 1800 * 1365 / 4096 */

    /* MVMVA: rotation matrix times vertex 0, plus translation. */
    gte_write(C + 5, 7); gte_write(C + 6, 8); gte_write(C + 7, 9);
    gte_command(0x00080012); /* sf = 1, matrix = rotation, vector = V0, add translation */
    expect("MVMVA X", gte_read(9), 107);
    expect("MVMVA Y", gte_read(10), 58);
    expect("MVMVA Z", gte_read(11), 9);

    /* Leading zero count. */
    gte_write(30, 0x00010000);
    expect("LZCR", gte_read(31), 15);

    every_depth();
    against_reference((argc > 1 ? atol(argv[1]) : 3) * 1000000);

    printf(failures ? "%d GTE checks failed\n" : "GTE checks passed\n", failures);
    return failures != 0;
}
