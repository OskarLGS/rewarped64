/* The PSX 3D coprocessor ("GTE"): fixed-point vector and matrix arithmetic.
 *
 * It has 32 data registers, 32 control registers and a set of commands. Every
 * command works on those registers and records overflows in the FLAG register.
 * Numbers are fixed point: matrix elements are 1.3.12 (0x1000 is 1.0).
 *
 * Only the commands this game uses are implemented; the rest are logged.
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

static uint32_t d[32], c[32], flag;
static unsigned long n_commands[64];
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

void gte_command(uint32_t op)
{
    int32_t ir1 = (int16_t)d[IR1], ir2 = (int16_t)d[IR2], ir3 = (int16_t)d[IR3], ir0 = (int16_t)d[IR0];
    int i;

    n_commands[op & 63]++;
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

uint32_t gte_read(int reg)
{
    if (reg == SXYP) return d[SXY2];
    if (reg == IRGB || reg == ORGB) return color555();
    return reg < 32 ? d[reg] : c[reg - 32];
}

void gte_write(int reg, uint32_t v)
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

void gte_report(void)
{
    int i;
    printf("GTE commands:");
    for (i = 0; i < 64; i++)
        if (n_commands[i]) printf(" %02X x%lu", i, n_commands[i]);
    printf("\n");
}
