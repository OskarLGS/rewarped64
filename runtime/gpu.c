/* The PSX graphics chip, drawn in software.
 *
 * The chip owns 1 MB of video memory: a 1024x512 grid of 15-bit pixels that
 * holds the picture on screen, the back buffer and every texture and palette.
 * The program sends it lists of 2D primitives, already projected and sorted
 * back to front. There is no depth buffer and no perspective correction.
 *
 * ponytail: no dithering and no exact emulation of the chip's rounding. This
 * is the readable reference; each platform will have its own fast version. */
#include <stdio.h>
#include <string.h>
#include "r64.h"

enum { VW = GPU_VRAM_W, VH = GPU_VRAM_H };
#define APART __attribute__((noinline)) /* the N64 hardly uses this drawing: not in the middle of what it does use (n64/code.ld) */
#ifdef R64_SMALL
#define SOFT __attribute__((optimize("Os"))) /* software fallback: keep it small so .sdata/.guest_ram stay under a 64 KB step */
#else
#define SOFT
#endif
enum { TEXTURED = 4, SEMI = 2, RAW = 1 }; /* bits of the command byte */

typedef struct { int x, y, u, v, r, g, b; } Vertex;

/* On the N64 the pictures are the console's own (n64/draw.c): of video memory only the rows under them are
 * kept, where the game puts its textures and palettes and draws the hero's shadow. Above them, a write goes
 * nowhere (spare) and a read is black. On the PC all of it, as the original. */
#if defined(TEXTURE_CART) && GPU_KEPT
uint16_t gpu_kept[VW * (256 - GPU_KEPT) + 1] __attribute__((aligned(8))); /* nor those: the cartridge has them (gpu_cart.c) */
#else
uint16_t gpu_kept[VW * (VH - GPU_KEPT)] __attribute__((aligned(8))); /* (draw.c reads eight bytes at a time) */
#endif
const uint16_t gpu_black[VW] __attribute__((aligned(8)));
#if !defined(TEXTURE_CART) || GPU_KEPT
static uint16_t spare[VW];
#endif
#define vram gpu_kept
#if defined(TEXTURE_CART) && GPU_KEPT == 256
static uint16_t *row_w(int y) { (void)y; return spare; }
#elif defined(TEXTURE_CART) && GPU_KEPT
static uint16_t *row_w(int y) { y &= VH - 1; return y >= GPU_KEPT ? vram + (y - GPU_KEPT) * VW : spare; }
#elif GPU_KEPT
static uint16_t *row_w(int y) { y &= VH - 1; if (y >= GPU_KEPT) return vram + (y - GPU_KEPT) * VW; log_once(0x69200000, "video memory written above row %d: dropped\n", GPU_KEPT); return spare; }
#else
static uint16_t *row_w(int y) { return vram + (y & (VH - 1)) * VW; }
#endif
#ifndef TEXTURE_CART
#define GET(x, y) gpu_row(y)[(x) & (VW - 1)]
#define SET(x, y, c) (row_w(y)[(x) & (VW - 1)] = (c))
#else
#define GET(x, y) tex_get(x, y)
static void set(int x, int y, uint16_t c)
{
    x &= VW - 1; y &= VH - 1;
    if (y >= 256) tex_set(x, y, c); else row_w(y)[x] = c;
}
#define SET(x, y, c) set(x, y, c)
static uint32_t page_head[4]; /* of the pixels arriving, if they may be a page of textures the cartridge has... */
static int page_words = 4;    /* ...as many as are here; 4: they have been looked at */
static int dropping;          /* it has it */
#endif
static uint32_t fifo[64];         /* words waiting for the rest of their command */
static int fifo_len;
static const uint32_t *cmd;       /* the command being carried out: in the fifo, or still where the program wrote it */
static int cmd_len;
static struct { int x, y, w, i, n, col, row; } load, readback; /* col, row: where pixel i falls (load only) */ /* transfers in progress, in pixels */
static uint32_t read_latch;
static int tex_x, tex_y, blend_mode, tex_depth;     /* texture page */
static int win_mask_x FAR_AREA, win_mask_y FAR_AREA, win_off_x FAR_AREA, win_off_y FAR_AREA;
static int clip_x0, clip_y0, clip_x1 = VW - 1, clip_y1 = VH - 1, off_x, off_y;
static uint16_t set_mask;
static int check_mask, dma_dir, display_off;
static int disp_x, disp_y, disp_w = 320, disp_h = 240;
static unsigned long n_unknown FAR_AREA, n_polygons FAR_AREA, n_lines FAR_AREA, n_rects FAR_AREA, n_loads FAR_AREA, n_fills FAR_AREA;
unsigned long gpu_flips;
void (*gpu_list_sent)(void);
static int lines = 240, tall;

const uint16_t *gpu_vram(void) { return vram; }

void gpu_display(int *x, int *y, int *w, int *h)
{
    *x = disp_x; *y = disp_y; *w = disp_w; *h = disp_h;
}

static uint16_t to15(uint32_t c) { return (uint16_t)(((c >> 3) & 31) | ((c >> 11) & 31) << 5 | ((c >> 19) & 31) << 10); }
static int sx11(uint32_t v) { return ((int)(v & 0x7FF) ^ 0x400) - 0x400; } /* 11-bit signed coordinate */

static SOFT uint16_t blend(uint16_t back, uint16_t front)
{
    int i, out = 0;
    for (i = 0; i < 15; i += 5) {
        int b = (back >> i) & 31, f = (front >> i) & 31, c;
        switch (blend_mode) {
        case 0: c = (b + f) >> 1; break;
        case 1: c = b + f; break;
        case 2: c = b - f; break;
        default: c = b + (f >> 2);
        }
        out |= (c < 0 ? 0 : c > 31 ? 31 : c) << i;
    }
    return (uint16_t)out;
}

static void put(int x, int y, uint16_t c, int semi)
{
    uint16_t was;
    if (x < clip_x0 || x > clip_x1 || y < clip_y0 || y > clip_y1) return;
    was = GET(x, y);
    if (check_mask && (was & 0x8000)) return;
    if (semi) c = blend(was, c) | (c & 0x8000);
    SET(x, y, c | set_mask);
}

/* A texel is found through the texture page, the colour depth and, for 4 and 8 bit textures, a palette. */
static SOFT uint16_t texel(int u, int v, int clut)
{
    int cx = (clut & 0x3F) * 16, cy = (clut >> 6) & 0x1FF;
    uint16_t w;

    u = (u & ~win_mask_x) | win_off_x;
    v = (v & ~win_mask_y) | win_off_y;
    if (tex_depth == 0) {
        w = GET(tex_x + u / 4, tex_y + v);
        return GET(cx + ((w >> ((u & 3) * 4)) & 15), cy);
    }
    if (tex_depth == 1) {
        w = GET(tex_x + u / 2, tex_y + v);
        return GET(cx + ((w >> ((u & 1) * 8)) & 255), cy);
    }
    return GET(tex_x + u, tex_y + v);
}

/* One pixel of a primitive: texture lookup, tint, transparency. Colour is 8 bits per channel. */
static SOFT void shade(int x, int y, int r, int g, int b, int u, int v, int flags, int clut)
{
    uint16_t c;
    if (flags & TEXTURED) {
        uint16_t t = texel(u & 255, v & 255, clut);
        if (!t) return; /* all-zero texels are transparent */
        if (flags & RAW) c = t;
        else { /* 0x80 leaves the texel as it is; brighter values can saturate */
            int tr = (t & 31) * r >> 7, tg = ((t >> 5) & 31) * g >> 7, tb = ((t >> 10) & 31) * b >> 7;
            c = (uint16_t)((tr > 31 ? 31 : tr) | (tg > 31 ? 31 : tg) << 5 | (tb > 31 ? 31 : tb) << 10 | (t & 0x8000));
        }
        put(x, y, c, (flags & SEMI) && (t & 0x8000));
    } else {
        put(x, y, (uint16_t)((r >> 3) | (g >> 3) << 5 | (b >> 3) << 10), flags & SEMI);
    }
}

/* (Coordinates are 11 bits plus an 11-bit offset, and a primitive is at most 1023 by 511: all
 * of this fits in 32 bits, also multiplied by a colour further down.) */
static int edge(const Vertex *a, const Vertex *b, int px, int py)
{
    return (b->x - a->x) * (py - a->y) - (b->y - a->y) * (px - a->x);
}

/* Pixels exactly on an edge belong to the triangle only on its top and left sides,
 * so two triangles that share an edge never draw the same pixel twice. */
static int bias(const Vertex *a, const Vertex *b)
{
    int dx = b->x - a->x, dy = b->y - a->y;
    return (dy < 0 || (dy == 0 && dx > 0)) ? 0 : -1;
}

/* A triangle of one colour: nothing to work out per pixel. A row goes in from the left until it
 * is inside all three sides, and is filled until it is outside one of them. w: how far inside
 * each side the first pixel is (negative = outside); dx, dy: how that changes to the right and down. */
static SOFT void flat_triangle(int x0, int y0, int x1, int y1, int *w, const int *dx, const int *dy, uint16_t c, int semi)
{
    int x, y;
    int dx0 = dx[0], dx1 = dx[1], dx2 = dx[2];
    int dy0 = dy[0], dy1 = dy[1], dy2 = dy[2];
    int lw0 = w[0], lw1 = w[1], lw2 = w[2];
#ifdef TEXTURE_CART
    if (!semi && !check_mask && y1 < 256) { /* a row of memory: only the pictures are */
#else
    if (!semi && !check_mask) {
#endif
        uint16_t col = c | set_mask;
        for (y = y0; y <= y1; y++, lw0 += dy0, lw1 += dy1, lw2 += dy2) {
            uint16_t *row = row_w(y);
            int w0 = lw0, w1 = lw1, w2 = lw2;
            for (x = x0; x <= x1 && (w0 | w1 | w2) < 0; x++) { w0 += dx0; w1 += dx1; w2 += dx2; }
            for (; x <= x1 && (w0 | w1 | w2) >= 0; x++) { row[x] = col; w0 += dx0; w1 += dx1; w2 += dx2; }
        }
        return;
    }
    for (y = y0; y <= y1; y++, lw0 += dy0, lw1 += dy1, lw2 += dy2) {
        int w0 = lw0, w1 = lw1, w2 = lw2;
        for (x = x0; x <= x1 && (w0 | w1 | w2) < 0; x++) { w0 += dx0; w1 += dx1; w2 += dx2; }
        for (; x <= x1 && (w0 | w1 | w2) >= 0; x++) { put(x, y, c, semi); w0 += dx0; w1 += dx1; w2 += dx2; }
    }
}

static SOFT void triangle(Vertex a, Vertex b, Vertex c, int flags, int clut)
{
    int area = edge(&a, &b, c.x, c.y);
    int x0, y0, x1, y1, x, y, b0, b1, b2;

    if (area == 0) return;
    if (area < 0) { Vertex t = b; b = c; c = t; area = -area; }
    x0 = a.x < b.x ? a.x : b.x; if (c.x < x0) x0 = c.x;
    x1 = a.x > b.x ? a.x : b.x; if (c.x > x1) x1 = c.x;
    y0 = a.y < b.y ? a.y : b.y; if (c.y < y0) y0 = c.y;
    y1 = a.y > b.y ? a.y : b.y; if (c.y > y1) y1 = c.y;
    if (x1 - x0 > 1023 || y1 - y0 > 511) return; /* the chip refuses oversized primitives */
    if (x0 < clip_x0) x0 = clip_x0;
    if (y0 < clip_y0) y0 = clip_y0;
    if (x1 > clip_x1) x1 = clip_x1;
    if (y1 > clip_y1) y1 = clip_y1;
    b0 = bias(&b, &c); b1 = bias(&c, &a); b2 = bias(&a, &b);

    if (!(flags & TEXTURED) && a.r == b.r && a.r == c.r && a.g == b.g && a.g == c.g && a.b == b.b && a.b == c.b) {
        int w[3] = { edge(&b, &c, x0, y0) + b0, edge(&c, &a, x0, y0) + b1, edge(&a, &b, x0, y0) + b2 };
        int dx[3] = { b.y - c.y, c.y - a.y, a.y - b.y }, dy[3] = { c.x - b.x, a.x - c.x, b.x - a.x };
        flat_triangle(x0, y0, x1, y1, w, dx, dy, (uint16_t)((a.r >> 3) | (a.g >> 3) << 5 | (a.b >> 3) << 10), flags & SEMI);
        return;
    }

    for (y = y0; y <= y1; y++) {
        /* how far inside each side; along a row each changes by a fixed step */
        int w0 = edge(&b, &c, x0, y), w1 = edge(&c, &a, x0, y), w2 = edge(&a, &b, x0, y);
        for (x = x0; x <= x1; x++, w0 -= c.y - b.y, w1 -= a.y - c.y, w2 -= b.y - a.y) {
            if (w0 + b0 < 0 || w1 + b1 < 0 || w2 + b2 < 0) continue;
            shade(x, y,
                  (w0 * a.r + w1 * b.r + w2 * c.r) / area, (w0 * a.g + w1 * b.g + w2 * c.g) / area,
                  (w0 * a.b + w1 * b.b + w2 * c.b) / area,
                  (w0 * a.u + w1 * b.u + w2 * c.u) / area, (w0 * a.v + w1 * b.v + w2 * c.v) / area,
                  flags, clut);
        }
    }
}

static APART SOFT void line(Vertex a, Vertex b, int flags)
{
    int dx = b.x - a.x, dy = b.y - a.y, steps = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy), i;
    if (steps > 1023) return;
    for (i = 0; i <= steps; i++) {
        int n = steps ? steps : 1;
        shade(a.x + dx * i / n, a.y + dy * i / n, a.r + (b.r - a.r) * i / n, a.g + (b.g - a.g) * i / n,
              a.b + (b.b - a.b) * i / n, 0, 0, flags & SEMI, 0);
    }
}

static void set_texpage(uint32_t v)
{
    tex_x = (int)(v & 15) * 64;
    tex_y = (int)((v >> 4) & 1) * 256;
    blend_mode = (int)(v >> 5) & 3;
    tex_depth = (int)(v >> 7) & 3;
}

static Vertex vertex(uint32_t color, uint32_t xy)
{
    Vertex v;
    v.r = (int)(color & 255); v.g = (int)((color >> 8) & 255); v.b = (int)((color >> 16) & 255);
    v.x = sx11(xy) + off_x; v.y = sx11(xy >> 16) + off_y;
    v.u = v.v = 0;
    return v;
}

static APART SOFT void polygon(void)
{
    int op = (int)(cmd[0] >> 24), n = (op & 8) ? 4 : 3, i = 0, k, clut = 0;
    uint32_t color = cmd[0];
    Vertex v[4];


    for (k = 0; k < n; k++) {
        if (k == 0 || (op & 0x10)) color = cmd[i++];
        v[k] = vertex(color, cmd[i++]);
        if (op & TEXTURED) {
            uint32_t uv = cmd[i++];
            v[k].u = (int)(uv & 255); v[k].v = (int)((uv >> 8) & 255);
            if (k == 0) clut = (int)(uv >> 16);
            if (k == 1) set_texpage(uv >> 16);
        }
    }
    triangle(v[0], v[1], v[2], op, clut);
    if (n == 4) triangle(v[1], v[2], v[3], op, clut);
    n_polygons++;
}

static APART SOFT void rectangle(void)
{
    static const int sizes[4] = { 0, 1, 8, 16 };
    int op = (int)(cmd[0] >> 24), i = 2, w, h, x, y, u = 0, v = 0, clut = 0;
    Vertex p = vertex(cmd[0], cmd[1]);

    if (op & TEXTURED) { u = (int)(cmd[i] & 255); v = (int)((cmd[i] >> 8) & 255); clut = (int)(cmd[i] >> 16); i++; }
    w = h = sizes[(op >> 3) & 3];
    if (!w) { w = (int)(cmd[i] & 0x3FF); h = (int)((cmd[i] >> 16) & 0x1FF); }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            shade(p.x + x, p.y + y, p.r, p.g, p.b, u + x, v + y, op, clut);
    n_rects++;
}

static APART SOFT void fill(void)
{
    int x0 = (int)(cmd[1] & 0x3F0), y0 = (int)((cmd[1] >> 16) & 0x1FF);
    int w = (int)(((cmd[2] & 0x3FF) + 15) & ~15u), h = (int)((cmd[2] >> 16) & 0x1FF), x, y;
    uint16_t c = to15(cmd[0]);
#ifdef TEXTURE_CART
    if (((y0 + h - 1) & (VH - 1)) >= 256) {
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) SET(x0 + x, y0 + y, c);
    } else
#endif
    if (x0 + w <= VW) {
        if (!c) {
            for (y = 0; y < h; y++) memset(row_w(y0 + y) + x0, 0, (size_t)w * 2);
        } else {
            uint32_t c2 = (uint32_t)c | (uint32_t)c << 16;
            for (y = 0; y < h; y++) {
                uint32_t *p = (uint32_t *)(void *)(row_w(y0 + y) + x0);
                for (x = 0; x < w / 2; x++) p[x] = c2;
            }
        }
    } else {
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                SET(x0 + x, y0 + y, c);
    }
    n_fills++;
}

static APART SOFT void copy(void)
{
    int sx = (int)(cmd[1] & 0x3FF), sy = (int)((cmd[1] >> 16) & 0x1FF), dx = (int)(cmd[2] & 0x3FF), dy = (int)((cmd[2] >> 16) & 0x1FF);
    int w = (int)(((cmd[3] - 1) & 0x3FF) + 1), h = (int)((((cmd[3] >> 16) - 1) & 0x1FF) + 1), x, y;
    for (y = 0; y < h; y++) {
        if (GPU_KEPT && ((dy + y) & (VH - 1)) < GPU_KEPT) continue; /* a picture copied into a picture: the platform's business */
        for (x = 0; x < w; x++) SET(dx + x, dy + y, GET(sx + x, sy + y));
    }
}

/* How many words a command takes, from its first word. 0 = until a terminator (polylines). */
static int command_length(uint32_t w)
{
    int op = (int)(w >> 24);
    if (op == 0x02) return 3;
    if (op >= 0x20 && op < 0x40) {
        int n = (op & 8) ? 4 : 3;
        return 1 + n * ((op & TEXTURED) ? 2 : 1) + ((op & 0x10) ? n - 1 : 0);
    }
    if (op >= 0x40 && op < 0x60) return (op & 8) ? 0 : (op & 0x10) ? 4 : 3;
    if (op >= 0x60 && op < 0x80) return 2 + ((op & TEXTURED) ? 1 : 0) + (((op >> 3) & 3) ? 0 : 1);
    if (op >= 0x80 && op < 0xA0) return 4;
    if (op >= 0xA0 && op < 0xE0) return 3;
    return 1;
}

int gpu_nodraw;
void (*gpu_draw)(const uint32_t *words, int n, int off_x, int off_y, int clip_x, int clip_y);
int (*gpu_shadow)(const uint32_t *words, int n, int off_x, int off_y, int clip_x0, int clip_y0, int clip_x1, int clip_y1);
int (*gpu_silhouette)(const uint32_t *corners, int triangles, int off_x, int off_y, int clip_x0, int clip_y0, int clip_x1, int clip_y1);
void (*gpu_written)(int x, int y, int w, int h);
void (*gpu_prepare)(uint32_t *words, int corners);
void (*gpu_prepared)(const uint32_t *words, int corners, int off_x, int off_y);

/* Not everything is drawn to be seen. The game draws the hero's outline, from below, into a
 * corner of video memory under the pictures, and then uses that corner as a texture: it is
 * his shadow. Such drawing belongs in video memory even where the platform draws the
 * pictures itself. Pictures are always at the top, so below the one on screen means texture. */
static int told; /* the platform knows that the area being drawn to is changing */
static APART int for_texture_slow(int op)
{
    if (op == 0x02) {
        int y = (int)((cmd[1] >> 16) & 0x1FF);
        if (gpu_shadow && gpu_shadow(cmd, cmd_len, off_x, off_y, 0, 0, 0, 0)) return 2;
        if (gpu_written) gpu_written((int)(cmd[1] & 0x3F0), y, (int)(((cmd[2] & 0x3FF) + 15) & ~15u), (int)((cmd[2] >> 16) & 0x1FF));
        return 1;
    }
    if (op == 0x20 && !set_mask && !check_mask && gpu_shadow && gpu_shadow(cmd, cmd_len, off_x, off_y, clip_x0, clip_y0, clip_x1, clip_y1)) return 2;
    if (gpu_written && !told) gpu_written(clip_x0, clip_y0, clip_x1 - clip_x0 + 1, clip_y1 - clip_y0 + 1);
    told = 1; /* once is enough: to use the texture the program has to move the area back to the picture first */
    return 1;
}

static inline int for_texture(int op)
{
    if ((op == 0x02 ? (int)((cmd[1] >> 16) & 0x1FF) : clip_y0) < disp_y + disp_h) return 0;
    return for_texture_slow(op);
}

static void execute(void)
{
    uint32_t w = cmd[0];
    int op = (int)(w >> 24);

    if (op == 0x02 || (op >= 0x20 && op < 0x80)) {
        int t = gpu_draw ? for_texture(op) : 0;
        if (!t && gpu_draw) { gpu_draw(cmd, cmd_len, off_x, off_y, clip_x0, clip_y0); return; } /* the platform's own graphics hardware */
        if (t == 2 || gpu_nodraw) return;
    } /* tests of the game's code do not need the picture */
    if (gpu_draw && (op == 0xE1 || (op >= 0x80 && op < 0xA0))) gpu_draw(cmd, cmd_len, off_x, off_y, clip_x0, clip_y0); /* it needs to know the texture page too, and copies: one may take a picture it drew (below too) */
    if (gpu_written && op >= 0x80 && op < 0xC0) /* a copy inside video memory, or pixels about to arrive */
        gpu_written((int)(cmd[op < 0xA0 ? 2 : 1] & 0x3FF), (int)((cmd[op < 0xA0 ? 2 : 1] >> 16) & 0x1FF),
                    (int)(((cmd[op < 0xA0 ? 3 : 2] - 1) & 0x3FF) + 1), (int)((((cmd[op < 0xA0 ? 3 : 2] >> 16) - 1) & 0x1FF) + 1));
    if (op == 0x02) fill();
    else if (op >= 0x20 && op < 0x40) polygon();
    else if (op >= 0x40 && op < 0x60) {
        int step = (op & 0x10) ? 2 : 1, i; /* shaded lines carry a colour per point */
        for (i = 1; i + step < cmd_len && (cmd[i + step] & 0xF000F000) != 0x50005000; i += step)
            line(vertex((op & 0x10) && i > 1 ? cmd[i - 1] : cmd[0], cmd[i]),
                 vertex((op & 0x10) ? cmd[i + 1] : cmd[0], cmd[i + step]), op);
        n_lines++;
    }
    else if (op >= 0x60 && op < 0x80) rectangle();
    else if (op >= 0x80 && op < 0xA0) copy();
    else if (op >= 0xA0 && op < 0xE0) { /* pixel transfer to (A0) or from (C0) video memory */
        int tw = (int)(((cmd[2] - 1) & 0x3FF) + 1), th = (int)((((cmd[2] >> 16) - 1) & 0x1FF) + 1);
        if (op < 0xC0) { load.x = (int)(cmd[1] & 0x3FF); load.y = (int)((cmd[1] >> 16) & 0x1FF); load.w = tw; load.i = 0; load.col = load.row = 0; load.n = tw * th; n_loads++;
#ifdef TEXTURE_CART
            page_words = 0; dropping = 0;
#endif
        }
        else { readback.x = (int)(cmd[1] & 0x3FF); readback.y = (int)((cmd[1] >> 16) & 0x1FF); readback.w = tw; readback.i = 0; readback.n = tw * th; }
    }
    else switch (op) {
    case 0x00: case 0x01: break;
    case 0xE1: set_texpage(w); break;
    case 0xE2: /* texture window: repeat a part of the page */
        win_mask_x = (int)(w & 31) * 8; win_mask_y = (int)((w >> 5) & 31) * 8;
        win_off_x = ((int)((w >> 10) & 31) * 8) & win_mask_x; win_off_y = ((int)((w >> 15) & 31) * 8) & win_mask_y;
        break;
    case 0xE3:
        told = 0;
        if (gpu_shadow && clip_y0 >= disp_y + disp_h && (int)((w >> 10) & 0x1FF) < disp_y + disp_h)
            gpu_shadow(cmd, 0, 0, 0, 0, 0, 0, 0);
        clip_x0 = (int)(w & 0x3FF); clip_y0 = (int)((w >> 10) & 0x1FF);
        break;
    case 0xE4: told = 0; clip_x1 = (int)(w & 0x3FF); clip_y1 = (int)((w >> 10) & 0x1FF); break;
    case 0xE5: off_x = sx11(w); off_y = sx11(w >> 11); break;
    case 0xE6: set_mask = (w & 1) ? 0x8000 : 0; check_mask = (int)(w >> 1) & 1; break;
    default: n_unknown++; log_once(0x69000000 | (uint32_t)op, "GPU command %02X not implemented", op);
    }
}

#ifdef TEXTURE_CART
uint32_t gpu_drop(uint32_t words)
{
    uint32_t left = (uint32_t)(load.n - load.i + 1) / 2;
    if (!dropping || load.i >= load.n) return 0;
    if (words >= left) { words = left; load.i = load.n; dropping = 0; }
    else load.i += (int)words * 2;
    return words;
}
#endif

void gpu_gp0(uint32_t w)
{
    int need;

    if (load.i < load.n) { /* two pixels per word */
        int k;
#ifdef TEXTURE_CART
        if (dropping) { gpu_drop(1); return; }
        if (page_words < 4) page_head[page_words++] = w; /* written all the same: the page's first pixels are these, whether it is known or not... */
        if (page_words == 4 && load.i == 6 && tex_page(load.x, load.y, load.w, load.n / load.w, page_head)) { dropping = 1; gpu_drop(1); return; } /* ...and what was written goes with it */
#endif
        for (k = 0; k < 2 && load.i < load.n; k++, load.i++) {
            SET(load.x + load.col, load.y + load.row, (uint16_t)(w >> (k * 16)));
            if (++load.col == load.w) { load.col = 0; load.row++; }
        }
        return;
    }
    if (fifo_len == 64) { log_once(0x690000FF, "GPU command too long, dropped"); fifo_len = 0; }
    fifo[fifo_len++] = w;
    need = command_length(fifo[0]);
    if (need ? fifo_len >= need : (fifo_len >= 4 && (w & 0xF000F000) == 0x50005000)) {
        cmd = fifo; cmd_len = fifo_len;
        execute();
        fifo_len = 0;
    }
}

/* A packet of a drawing list. Nearly always it holds whole commands, which can be carried out
 * from where they are. Anything else (a command begun in another packet or not finished in
 * this one, pixels, polylines) goes word by word, as it would reach the chip. */
struct SceneHooks scene_hooks;
struct ObjectHooks object_hooks;
#ifdef R64_FIRST_GAMES
void gpu_drawing_offset(int *x, int *y) { *x = off_x - clip_x0; *y = off_y - clip_y0; }
#endif
void gpu_scene(Scene *s, int end, int slot)
{
#ifdef R64_FIRST_GAMES
    if (s->centred) { /* the middle is where the drawing offset says: the lists count from the picture's corner */
        if (!s->begun) {
            s->view[6] = (off_x - clip_x0) * 65536; s->view[7] = (off_y - clip_y0) * 65536;
            s->screen = (uint32_t)(clip_y1 - clip_y0 + 1) << 16 | (uint32_t)(clip_x1 - clip_x0 + 1);
        }
        if (s->first < end || (s->objects && s->slot < slot)) scene_hooks.draw(s, end, slot, 0, 0);
    } else
#endif
    if (s->first < end || (s->objects && s->slot < slot)) scene_hooks.draw(s, end, slot, off_x - clip_x0, off_y - clip_y0);
    s->first = end;
    if (slot > s->slot) s->slot = slot; /* never back: the objects of a place would be drawn twice */
}

/* A packet that starts with one of our own marks. Out of the way: gpu_packet has little room where it is (n64/code.ld). */
static APART int by_ours(const uint32_t *w, int n)
{
    static uint32_t one[4] = { SILHOUETTE_COMMAND };
    if (load.i < load.n) return 0; /* a picture's pixels, on their way to video memory: any word may be among them */
    if (w[0] >> 24 == GPU_PREPARED && gpu_prepared) { /* by our own routines, which put one in each packet, and only for the screen */
        gpu_prepared(w, n / 3, off_x - clip_x0, off_y - clip_y0);
        return 1;
    }
    if (w[0] == GPU_SHADOW_LIST && object_hooks.shadow_out) { object_hooks.shadow_out(w[1], off_x, off_y, clip_x0, clip_y0, clip_x1, clip_y1); return 1; }
#ifdef LIGHT_LAYER
    if (w[0] == GPU_LIGHT_LIST && object_hooks.light_out) { object_hooks.light_out(w[1], off_x - clip_x0, off_y - clip_y0); return 1; }
#endif
    if (w[0] != GPU_SILHOUETTE) return 0;
    w++; n /= 3;
    if (gpu_silhouette && clip_y0 >= disp_y + disp_h && !set_mask && !check_mask && gpu_silhouette(w, n, off_x, off_y, clip_x0, clip_y0, clip_x1, clip_y1)) return 1;
    for (cmd = one, cmd_len = 4; n; n--, w += 3) { one[1] = w[0]; one[2] = w[1]; one[3] = w[2]; execute(); }
    return 1;
}

void gpu_packet(const uint32_t *w, int n)
{
    if ((w[0] >> 24) - GPU_PREPARED < 2 && by_ours(w, n)) return; /* the two marks are neighbours */
    while (n > 0) {
        int need = fifo_len || load.i < load.n ? 0 : command_length(w[0]);
        if (need && need <= n) { cmd = w; cmd_len = need; execute(); }
        else { gpu_gp0(w[0]); need = 1; }
        w += need; n -= need;
    }
}

int gpu_left = 0x260; /* 0x260: where this library puts it when nobody has moved it */
void gpu_gp1(uint32_t w)
{
    static const int widths[4] = { 256, 320, 512, 640 };
    switch (w >> 24) {
    case 0x00: /* reset */
        fifo_len = 0; load.n = readback.n = 0; display_off = 1; dma_dir = 0;
        clip_x0 = clip_y0 = 0; clip_x1 = VW - 1; clip_y1 = VH - 1; off_x = off_y = 0;
        break;
    case 0x01: fifo_len = 0; load.n = 0; break;
    case 0x02: break;
    case 0x03: display_off = (int)(w & 1); break;
    case 0x04: dma_dir = (int)(w & 3); break;
    case 0x05: /* which part of video memory is on screen: games flip between two buffers */
        if (disp_x != (int)(w & 0x3FF) || disp_y != (int)((w >> 10) & 0x1FF)) gpu_flips++;
        disp_x = (int)(w & 0x3FF); disp_y = (int)((w >> 10) & 0x1FF);
        break;
    case 0x06: gpu_left = (int)(w & 0xFFF); break; /* where the picture starts on the TV's line, in ticks of the chip: the player can move it */
    case 0x07: /* first and last scanline of the picture: this is where its height comes from */
        lines = (int)((w >> 10) & 0x3FF) - (int)(w & 0x3FF);
        if (lines < 200 || lines > 288) lines = 240;
        disp_h = lines * (tall ? 2 : 1);
        break;
    case 0x08:
        hw_pal = (w >> 3) & 1;
        tall = (w & 0x24) == 0x24; /* interlaced: twice the lines */
        disp_w = (w & 0x40) ? 368 : widths[w & 3];
        disp_h = lines * (tall ? 2 : 1);
        break;
    case 0x10: read_latch = (w & 15) == 7 ? 2 : 0; break; /* chip version */
    default: log_once(0x69100000 | (w >> 24), "GPU control %02X not implemented", w >> 24);
    }
}

uint32_t gpu_read(void)
{
    uint32_t v = 0;
    int k;
    if (readback.i >= readback.n) return read_latch;
    for (k = 0; k < 2 && readback.i < readback.n; k++, readback.i++)
        v |= (uint32_t)GET(readback.x + readback.i % readback.w, readback.y + readback.i / readback.w) << (k * 16);
    return v;
}

static uint32_t polls; /* the interlace bit has to move or the libraries wait forever */

void gpu_snap(void)
{
    snap_tag("GPU ");
#ifdef TEXTURE_CART
    { int y; for (y = 0; y < 256; y++) snap_u16s(row_w(y), VW); } /* on the N64, spare */
    tex_snap();
#else
    { int y; for (y = 0; y < VH; y++) snap_u16s(y < GPU_KEPT ? spare : vram + (y - GPU_KEPT) * VW, VW); } /* the whole of it in the file, whatever this platform keeps */
#endif
    SNAP_ALL(fifo); SNAP(fifo_len);
    SNAP(load.x); SNAP(load.y); SNAP(load.w); SNAP(load.i); SNAP(load.n); SNAP(load.col); SNAP(load.row);
    SNAP(readback.x); SNAP(readback.y); SNAP(readback.w); SNAP(readback.i); SNAP(readback.n);
    SNAP(read_latch); SNAP(tex_x); SNAP(tex_y); SNAP(blend_mode); SNAP(tex_depth);
    SNAP(win_mask_x); SNAP(win_mask_y); SNAP(win_off_x); SNAP(win_off_y);
    SNAP(clip_x0); SNAP(clip_y0); SNAP(clip_x1); SNAP(clip_y1); SNAP(off_x); SNAP(off_y);
    SNAP(set_mask); SNAP(check_mask); SNAP(dma_dir); SNAP(display_off);
    SNAP(disp_x); SNAP(disp_y); SNAP(disp_w); SNAP(disp_h); SNAP(gpu_flips); SNAP(lines); SNAP(tall); SNAP(told); SNAP(polls);
}

uint32_t gpu_status(void)
{
    return 0x1C000000 | (dma_dir ? 0x02000000u : 0) | (uint32_t)dma_dir << 29 | (uint32_t)display_off << 23 | (polls++ & 1) << 31;
}

void gpu_report(void)
{
    printf("GPU: %lu polygons, %lu rectangles, %lu lines, %lu fills, %lu texture loads; display %dx%d at (%d,%d)%s\n",
           n_polygons, n_rects, n_lines, n_fills, n_loads, disp_w, disp_h, disp_x, disp_y, display_off ? ", switched off" : "");
#ifdef TEXTURE_CART
    printf("textures from the cartridge: %u blocks and %u pieces of palettes brought, %u pages not known, %u blocks in memory now\n", tex_blocks, tex_pieces, tex_unknown, tex_own);
#endif
    if (n_unknown) printf("GPU: %lu commands it does not know: something wrote them wrong\n", n_unknown);
}

/* Writes video memory as raw 16-bit pixels; tools/vram2png.py turns it into a picture. */
void gpu_dump(const char *path)
{
    FILE *f = fopen(path, "wb");
    int y;
    if (!f) return;
    for (y = 0; y < VH; y++) fwrite(gpu_part(0, y, 0, VW), 2, VW, f);
    fclose(f);
}
