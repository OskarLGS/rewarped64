/* The game's drawing commands on the N64's own graphics hardware (the RDP, through
 * libdragon's rdpq). The game sends flat lists of 2D primitives already sorted back to
 * front, which is what this hardware draws natively: no depth buffer is needed.
 *
 * Textures are the hard part. The original keeps them in its video memory, 256x256 "pages"
 * in three depths (4 or 8 bits through a palette, or 15 bits direct), and a primitive can
 * use any corner of a page. This hardware holds 4 KB of texture at a time. So each
 * primitive's patch of its page is converted into a small tile (2 KB), kept in a cache,
 * and loaded into the hardware when the tile changes. A patch too big for a tile is
 * shrunk (every 2nd or 4th texel); with TEX_CUTS, a triangle in a close-up is cut into
 * smaller triangles instead.
 *
 * ponytail: no transparency between primitives (only "this texel is see-through"), no
 * lines, no texture window, colours brighter than "as it is" are clamped. */
#include <libdragon.h>
#include "r64.h"

enum { TILES = 128, TILE_BYTES = 2048, PAL_BYTES = 512, VW = 1024 };
typedef struct {
    uint32_t page, patch;           /* texture page and palette; corner of the patch and how much it is shrunk */
    uint16_t x0, y0, x1, y1;        /* where it came from in video memory, to know when it goes stale */
    uint16_t px0, px1, py;          /* and its palette */
    uint16_t used;                  /* the last picture that needed it */
    uint8_t depth, live;
    uint8_t solid;                  /* most of its colours carry no see-through mark: drawn solid even by a see-through primitive */
} Tile;
static Tile tiles[TILES];
static uint8_t *pool;               /* texels and palettes, where the graphics hardware reads them: never through the cache */
static const Tile *loaded;          /* the tile the hardware holds now */
static uint16_t picture;            /* counts pictures, to tell old tiles from fresh ones */
static int mode = -1;               /* how the hardware is set up: see set_mode */
static uint32_t texpage;            /* the current texture page, as the game last set it */
uint32_t draw_stat[6]; /* for the speed report: processor ticks spent here, primitives, tiles converted, tiles loaded, mode changes */
static const int tile_w[3] = { 64, 64, 32 }, tile_h[3] = { 64, 32, 32 };

void draw_begin(surface_t *fb)
{
    if (!pool) pool = malloc_uncached(TILES * (TILE_BYTES + PAL_BYTES));
    rdpq_attach(fb, NULL);
    picture++;
    mode = -1;
    loaded = 0;
}

/* Video memory changes there: forget the tiles made from it. */
void draw_written(int x, int y, int w, int h)
{
    int i;
    for (i = 0; i < TILES; i++) {
        Tile *t = &tiles[i];
        if (!t->live) continue;
        if ((x < t->x1 && x + w > t->x0 && y < t->y1 && y + h > t->y0) ||
            (t->depth < 2 && y <= t->py && y + h > t->py && x < t->px1 && x + w > t->px0)) {
            t->live = 0;
            if (loaded == t) loaded = 0;
        }
    }
}

static int sx11(uint32_t v) { return ((int)(v & 0x7FF) ^ 0x400) - 0x400; }

/* A pixel of the original (5 bits each of red, green, blue from the low end) as this hardware wants it. All zeros is see-through. */
static int bl; /* 8 while the primitive being drawn is see-through (a bit of set_mode's number) */
/* dark 1: for a primitive that adds to the picture, a black texel changes nothing: leave it out.
 * dark 2: for one that takes from the picture, what matters is how much: the texel becomes
 * black with that much alpha (the palette is then read as intensity and alpha, 8 bits each). */
static uint16_t pixel(uint16_t p, int dark)
{
    if (!p || (dark && !(p & 0x7FFF))) return 0;
    if (dark == 2) {
        int r = p & 31, g = (p >> 5) & 31, b = (p >> 10) & 31, m = r > g ? (r > b ? r : b) : (g > b ? g : b);
        return (uint16_t)(m << 3 | m >> 2);
    }
    return (uint16_t)((p & 31) << 11 | ((p >> 5) & 31) << 6 | ((p >> 10) & 31) << 1 | 1);
}

/* The tile holding the patch (u0..u1, v0..v1) of a page, made now if the cache does not have it.
 * Gives back the patch's corner and shrink, to turn the game's texture coordinates into the tile's. */
static const Tile *tile_for(uint32_t page, uint32_t clut, int u0, int v0, int u1, int v1, int *cu, int *cv, int *shrink)
{
    int depth = (int)((page >> 7) & 3), tw, th, s, i, j, slot, dark = !bl ? 0 : ((page >> 5) & 3) == 2 && depth < 2 ? 2 : (page & 0x60) ? 1 : 0, plain = 0, marked = 0;
    int tx = (int)(page & 15) * 64, ty = (int)((page >> 4) & 1) * 256, cx = (int)(clut & 0x3F) * 16, cy = (int)((clut >> 6) & 0x1FF);
    const uint16_t *vram = gpu_vram();
    uint32_t key, patch;
    uint8_t *tex;
    uint16_t *pal;
    Tile *t;

    if (depth > 2) depth = 2;
    tw = tile_w[depth]; th = tile_h[depth];
    for (s = 0; s < 3; s++) { /* the corner snaps to half a tile, so neighbours share tiles */
        *cu = u0 & ~((tw << s) / 2 - 1); *cv = v0 & ~((th << s) / 2 - 1);
        if (u1 < *cu + (tw << s) && v1 < *cv + (th << s)) break;
    }
    *shrink = s;
    key = (page & 0x19F) | (depth < 2 ? clut << 9 : 0) | (uint32_t)dark << 30;
    patch = (uint32_t)*cu | (uint32_t)*cv << 8 | (uint32_t)s << 16;
    /* Four places where it may be, in a row from a hash of what it holds. If it is in none,
     * it takes an empty one, or the one unused for longest: two tiles needed in the same
     * picture must not keep throwing each other out. */
    slot = (int)(((key * 2654435761u) ^ (patch * 40503u)) >> 7) % TILES;
    for (i = 0, j = slot; i < 4; i++) {
        t = &tiles[(slot + i) % TILES];
        if (t->live && t->page == key && t->patch == patch) { t->used = picture; return t; }
        if (!t->live || (tiles[j].live && (uint16_t)(picture - t->used) > (uint16_t)(picture - tiles[j].used))) j = (slot + i) % TILES;
    }
    t = &tiles[slot = j];
    t->used = picture;

    draw_stat[2]++;
    tex = pool + slot * (TILE_BYTES + PAL_BYTES);
    pal = (uint16_t *)(tex + TILE_BYTES);
    for (j = 0; j < th; j++) {
        const uint16_t *row = vram + (ty + ((*cv + (j << s)) & 255)) * VW;
        if (s == 0 && depth < 2 && *cu + tw <= 256) { /* the usual case, a word of video memory at a time (4 or 2 texels) */
            const uint16_t *src = row + tx + (*cu >> (2 - depth));
            uint8_t *dst = tex + j * (depth ? tw : tw / 2);
            int words = tw >> (2 - depth);
            for (i = 0; i < words; i++) {
                uint16_t w = src[i]; /* its low byte comes first; at 4 bits, so does each byte's low half */
                if (depth == 0) w = (uint16_t)((w & 0x0F0F) << 4 | (w & 0xF0F0) >> 4);
                dst[i * 2] = (uint8_t)w; dst[i * 2 + 1] = (uint8_t)(w >> 8);
            }
            continue;
        }
        for (i = 0; i < tw; i++) {
            int u = (*cu + (i << s)) & 255;
            if (depth == 0) { /* 4 bits a texel: two to a byte, first one in the high half */
                int k = (row[(tx + u / 4) & (VW - 1)] >> ((u & 3) * 4)) & 15;
                uint8_t *b = &tex[j * (tw / 2) + i / 2];
                *b = (i & 1) ? (uint8_t)(*b | k) : (uint8_t)(k << 4);
            } else if (depth == 1) tex[j * tw + i] = (uint8_t)(row[(tx + u / 2) & (VW - 1)] >> ((u & 1) * 8));
            else ((uint16_t *)tex)[j * tw + i] = pixel(row[(tx + u) & (VW - 1)], dark);
        }
    }
    if (depth < 2)
        for (i = 0; i < (depth ? 256 : 16); i++) {
            uint16_t c = vram[cy * VW + ((cx + i) & (VW - 1))];
            pal[i] = pixel(c, dark);
            if (c & 0x8000) marked++; else if (c) plain++;
        }
    t->solid = (uint8_t)(plain > marked);
    if (loaded == t) loaded = 0;
    t->page = key; t->patch = patch; t->depth = (uint8_t)depth; t->live = 1;
    t->x0 = (uint16_t)(tx + (*cu >> (2 - depth))); t->x1 = (uint16_t)(tx + ((*cu + (tw << s)) >> (2 - depth)) + 1);
    t->y0 = (uint16_t)(ty + *cv); t->y1 = (uint16_t)(ty + *cv + (th << s));
    t->px0 = (uint16_t)cx; t->px1 = (uint16_t)(cx + (depth ? 256 : 16)); t->py = (uint16_t)cy;
    return t;
}

/* 0: shaded polygons, 1: fills, 2: textured polygons, 3: textured rectangles; +4 for 15-bit textures (no palette) */
static void set_mode(int m)
{
    if (m == mode) return;
    mode = m;
    draw_stat[4]++;
    if (m == 1) return; /* fills set themselves up, with their colour */
    rdpq_set_mode_standard();
    if (m & 8) rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY); /* see-through: mixed with what is already drawn */
    if ((m & 7) == 0) { rdpq_mode_combiner(RDPQ_COMBINER_SHADE); return; }
    rdpq_mode_combiner((m & 3) == 2 ? RDPQ_COMBINER_TEX_SHADE : RDPQ_COMBINER_TEX_FLAT);
    rdpq_mode_alphacompare(1); /* see-through texels are not drawn */
    rdpq_mode_tlut((m & 4) ? TLUT_NONE : (m & 16) ? TLUT_IA16 : TLUT_RGBA16);
}

static void use(const Tile *t)
{
    uint8_t *tex = pool + (t - tiles) * (TILE_BYTES + PAL_BYTES);
    surface_t s;
    if (t == loaded) return;
    loaded = t;
    draw_stat[3]++;
    if (t->depth < 2) rdpq_tex_upload_tlut((uint16_t *)(tex + TILE_BYTES), 0, t->depth ? 256 : 16);
    s = surface_make_linear(tex, t->depth == 0 ? FMT_CI4 : t->depth == 1 ? FMT_CI8 : FMT_RGBA16, (uint16_t)tile_w[t->depth], (uint16_t)tile_h[t->depth]);
    rdpq_tex_upload(TILE0, &s, NULL);
}

/* See-through primitives. The original chip has four ways of mixing a primitive with the
 * picture behind it; this console's blender has one that works: front * a + back * (1 - a).
 *   half of each           -> a = 1/2: exact
 *   back + front           -> a = the front's brightness, at most 0.6: dim things add little, bright ones cover
 *   back - front           -> black, a = how much is taken (the vertex colour, times the texel's brightness)
 *   back + front / 4       -> as adding, a quarter of it
 * (Adding for real wraps around when it overflows.) A shadow is a mesh that takes more in the
 * middle and nothing at its rim, so the amount has to follow the colours, not be a constant.
 * ponytail: approximations, compared by eye with the exact picture in one place of one level;
 * two-pass drawing (solid texels, then marked ones) if they show. */
static int tx; /* the primitive being drawn has a texture */
static float see(uint32_t *c)
{
    int how = (int)(texpage >> 5) & 3, r = (int)(*c & 255), g = (int)((*c >> 8) & 255), b = (int)((*c >> 16) & 255);
    float m = (float)(r > g ? (r > b ? r : b) : (g > b ? g : b)) / 255.0f; /* how much of itself the primitive adds or takes */
    if (!bl) return 1.0f;
    if (how == 0) return 0.5f;
    if (how == 2) { *c = 0; return tx ? (m > 0.5f ? 1.0f : m * 2.0f) : m; } /* with a texture, its texels carry the rest of the amount */
    if (m > 0.6f) m = 0.6f; /* a glow must not hide what is behind it */
    return how == 3 ? m * 0.25f : m;
}
/* How to set the hardware up for a textured primitive, and whether it is see-through after all:
 * the original mixes only the texels that carry a mark. A tile most of whose colours carry
 * none (a character's skin, drawn "see-through" for the sake of a few texels) is drawn solid. */
static int tex_mode(const Tile *t, int base, float p[][9], int corners)
{
    int k, see_through = bl && !t->solid;
    if (bl && t->solid) for (k = 0; k < corners; k++) p[k][5] = 1.0f;
    return base | (t->depth == 2 ? 4 : 0) | (see_through ? 8 : 0) | (see_through && t->depth < 2 && ((texpage >> 5) & 3) == 2 ? 16 : 0);
}
static void flat_quad(float p[4][9])
{
    set_mode(bl);
    rdpq_triangle(&TRIFMT_SHADE, p[0], p[1], p[2]);
    rdpq_triangle(&TRIFMT_SHADE, p[1], p[2], p[3]);
}
static void corner(float *q, float x, float y, uint32_t c)
{
    float a = see(&c);
    q[0] = x; q[1] = y; q[5] = a;
    q[2] = (float)(c & 255) / 255.0f; q[3] = (float)((c >> 8) & 255) / 255.0f; q[4] = (float)((c >> 16) & 255) / 255.0f;
}
static void box(int x, int y, int w, int h, uint32_t c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (w <= 0 || h <= 0) return;
    mode = 1;
    rdpq_set_mode_fill(RGBA32(c & 255, (c >> 8) & 255, (c >> 16) & 255, 255));
    rdpq_fill_rectangle(x, y, x + w, y + h);
}

/* A textured primitive's colour multiplies its texture, with 0x80 meaning "as it is". */
static uint32_t lit(uint32_t c, int op)
{
    uint32_t r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255;
    if (!(op & 4)) return c;
    if (op & 1) return 0xFFFFFF; /* "raw": the texture alone */
    r = r > 127 ? 255 : r * 2; g = g > 127 ? 255 : g * 2; b = b > 127 ? 255 : b * 2;
    return r | g << 8 | b << 16;
}

static void command(const uint32_t *f, int n, int off_x, int off_y, int clip_x, int clip_y);

/* One textured triangle. Each corner: x, y, red, green, blue, alpha, then its place in the
 * texture page (in texels) and a 1. A triangle whose patch of texture is too big for a tile
 * is shrunk when it is small on the screen (nothing is lost: the screen has fewer pixels than
 * the patch has texels). In a close-up it is cut in two across its longest side (longest in
 * texels), and the halves again, up to TEX_CUTS times; a neighbour sharing that side cuts
 * it at the same point. Every cut costs: more triangles, and more tiles going in and out of
 * the hardware. Six cuts keep every texel of any patch and halve the speed of a close-up. */
#ifndef TEX_CUTS
#define TEX_CUTS 0 /* off: measured, two cuts take a third of the speed of a close-up */
#endif
static void tex_triangle(uint32_t page, uint32_t clut, const float *a, const float *b, const float *c, int cuts)
{
    const float *q[3] = { a, b, c };
    int depth = (int)((page >> 7) & 3) > 2 ? 2 : (int)((page >> 7) & 3), tw = tile_w[depth], th = tile_h[depth];
    int u0 = 255, v0 = 255, u1 = 0, v1 = 0, cu = 0, cv = 0, shrink = 0, k, i;
    float p[3][9], size = 0.0f;
    const Tile *t;

    for (k = 0; k < 3; k++) {
        int u = (int)q[k][6], v = (int)q[k][7];
        if (u < u0) u0 = u;
        if (u > u1) u1 = u;
        if (v < v0) v0 = v;
        if (v > v1) v1 = v;
    }
    for (k = 0; k < 3; k++) /* how much the patch would have to shrink to fit a tile */
        if (u1 < (u0 & ~((tw << k) / 2 - 1)) + (tw << k) && v1 < (v0 & ~((th << k) / 2 - 1)) + (th << k)) break;
    for (i = 0; i < 2; i++) { /* the triangle's size on the screen, in pixels */
        float lo = a[i] < b[i] ? (a[i] < c[i] ? a[i] : c[i]) : (b[i] < c[i] ? b[i] : c[i]);
        float hi = a[i] > b[i] ? (a[i] > c[i] ? a[i] : c[i]) : (b[i] > c[i] ? b[i] : c[i]);
        if (hi - lo > size) size = hi - lo;
    }
    /* shrinking only shows when the screen has more pixels than the shrunk patch has texels */
    if (k && cuts < TEX_CUTS && size > (float)(((u1 - u0 > v1 - v0 ? u1 - u0 : v1 - v0) + 1) >> k)) {
        float m[9], best = -1.0f;
        int from = 0;
        for (k = 0; k < 3; k++) {
            float du = q[k][6] - q[(k + 1) % 3][6], dv = q[k][7] - q[(k + 1) % 3][7];
            if (du * du + dv * dv > best) { best = du * du + dv * dv; from = k; }
        }
        for (i = 0; i < 9; i++) m[i] = (q[from][i] + q[(from + 1) % 3][i]) * 0.5f;
        tex_triangle(page, clut, q[from], m, q[(from + 2) % 3], cuts + 1);
        tex_triangle(page, clut, m, q[(from + 1) % 3], q[(from + 2) % 3], cuts + 1);
        return;
    }
    t = tile_for(page, clut, u0, v0, u1, v1, &cu, &cv, &shrink);
    for (k = 0; k < 3; k++) {
        memcpy(p[k], q[k], sizeof p[k]);
        p[k][6] = (q[k][6] - (float)cu) / (float)(1 << shrink);
        p[k][7] = (q[k][7] - (float)cv) / (float)(1 << shrink);
    }
    set_mode(tex_mode(t, 2, p, 3));
    use(t);
    rdpq_triangle(&TRIFMT_SHADE_TEX, p[0], p[1], p[2]);
}

void draw_command(const uint32_t *f, int n, int off_x, int off_y, int clip_x, int clip_y)
{
    uint32_t t = C0_COUNT();
    command(f, n, off_x, off_y, clip_x, clip_y);
    draw_stat[0] += C0_COUNT() - t;
    draw_stat[1]++;
}

static void command(const uint32_t *f, int n, int off_x, int off_y, int clip_x, int clip_y)
{
    int op = (int)(f[0] >> 24), textured = op & 4;

    bl = (op >= 0x20 && op < 0x80 && (op & 2)) ? 8 : 0;
    tx = textured && op >= 0x20 && op < 0x80;

    if (op == 0xE1) texpage = f[0] & 0x1FF;
    else if (op == 0x02) { /* fill: its coordinates are places in video memory, not on the screen */
        box((int)(f[1] & 0x3F0) - clip_x, (int)((f[1] >> 16) & 0x1FF) - clip_y,
            (int)(((f[2] & 0x3FF) + 15) & ~15u), (int)((f[2] >> 16) & 0x1FF), f[0]);
    } else if (op >= 0x20 && op < 0x40) { /* polygon: 3 or 4 corners, each perhaps with a colour and a texture coordinate */
        int corners = (op & 8) ? 4 : 3, i = 0, k, u[4], v[4], u0 = 255, v0 = 255, u1 = 0, v1 = 0;
        uint32_t color = f[0], clut = 0;
        float p[4][9];
        for (k = 0; k < corners; k++) {
            uint32_t c;
            if (k == 0 || (op & 0x10)) color = f[i++];
            c = lit(color, op);
            corner(p[k], (float)(sx11(f[i]) + off_x - clip_x), (float)(sx11(f[i] >> 16) + off_y - clip_y), c);
            i++;
            if (textured) {
                u[k] = (int)(f[i] & 255); v[k] = (int)((f[i] >> 8) & 255);
                if (k == 0) clut = f[i] >> 16;
                if (k == 1) texpage = (f[i] >> 16) & 0x1FF;
                if (u[k] < u0) u0 = u[k];
                if (u[k] > u1) u1 = u[k];
                if (v[k] < v0) v0 = v[k];
                if (v[k] > v1) v1 = v[k];
                i++;
            }
        }
        if (!textured) {
            set_mode(bl);
            rdpq_triangle(&TRIFMT_SHADE, p[0], p[1], p[2]);
            if (corners == 4) rdpq_triangle(&TRIFMT_SHADE, p[1], p[2], p[3]);
            return;
        }
        {
            int depth = (int)((texpage >> 7) & 3) > 2 ? 2 : (int)((texpage >> 7) & 3), tw = tile_w[depth], th = tile_h[depth];
            int cu = 0, cv = 0, shrink = 0;
            if (TEX_CUTS == 0 || (u1 < (u0 & ~(tw / 2 - 1)) + tw && v1 < (v0 & ~(th / 2 - 1)) + th)) {
                /* nearly always: the whole primitive's patch fits one tile */
                const Tile *t = tile_for(texpage, clut, u0, v0, u1, v1, &cu, &cv, &shrink);
                for (k = 0; k < corners; k++) {
                    p[k][6] = (float)(u[k] - cu) / (float)(1 << shrink);
                    p[k][7] = (float)(v[k] - cv) / (float)(1 << shrink);
                    p[k][8] = 1.0f;
                }
                set_mode(tex_mode(t, 2, p, corners));
                use(t);
                rdpq_triangle(&TRIFMT_SHADE_TEX, p[0], p[1], p[2]);
                if (corners == 4) rdpq_triangle(&TRIFMT_SHADE_TEX, p[1], p[2], p[3]);
                return;
            }
            for (k = 0; k < corners; k++) { p[k][6] = (float)u[k]; p[k][7] = (float)v[k]; p[k][8] = 1.0f; }
            tex_triangle(texpage, clut, p[0], p[1], p[2], 0);
            if (corners == 4) tex_triangle(texpage, clut, p[1], p[2], p[3], 0);
        }
    } else if (op >= 0x60 && op < 0x80) { /* rectangle: upright, one texel per pixel */
        static const int sizes[4] = { 0, 1, 8, 16 };
        int i = textured ? 3 : 2, w = sizes[(op >> 3) & 3], h = w, x = sx11(f[1]) + off_x - clip_x, y = sx11(f[1] >> 16) + off_y - clip_y;
        uint32_t c = lit(f[0], op);
        float a = see(&c);
        if (!w) { w = (int)(f[i] & 0x3FF); h = (int)((f[i] >> 16) & 0x1FF); }
        if (!textured && bl) {
            float p[4][9];
            for (i = 0; i < 4; i++) corner(p[i], (float)(x + (i & 1) * w), (float)(y + (i >> 1) * h), c);
            flat_quad(p);
            return;
        }
        if (!textured) { box(x, y, w, h, c); return; }
        if (w <= 0 || h <= 0) return;
        {
            int tu = (int)(f[2] & 255), tv = (int)((f[2] >> 8) & 255), cu = 0, cv = 0, shrink = 0;
            const Tile *t = tile_for(texpage, f[2] >> 16, tu, tv, tu + w - 1 > 255 ? 255 : tu + w - 1, tv + h - 1 > 255 ? 255 : tv + h - 1, &cu, &cv, &shrink);
            float k = 1.0f / (float)(1 << shrink);
            if (bl && t->solid) a = 1.0f;
            set_mode(tex_mode(t, 3, 0, 0));
            use(t);
            rdpq_set_prim_color(RGBA32(c & 255, (c >> 8) & 255, (c >> 16) & 255, (int)(a * 255.0f)));
            rdpq_texture_rectangle_scaled(TILE0, x, y, x + w, y + h, (float)(tu - cu) * k, (float)(tv - cv) * k, (float)(tu + w - cu) * k, (float)(tv + h - cv) * k);
        }
    } else if (op >= 0x40 && op < 0x60) { /* lines, perhaps a chain of them: each a strip one pixel thick */
        int step = (op & 0x10) ? 2 : 1, i;
        for (i = 1; i + step < n && (f[i + step] & 0xF000F000) != 0x50005000; i += step) {
            uint32_t c0 = (op & 0x10) && i > 1 ? f[i - 1] : f[0], c1 = (op & 0x10) ? f[i + 1] : f[0];
            float x0 = (float)(sx11(f[i]) + off_x - clip_x), y0 = (float)(sx11(f[i] >> 16) + off_y - clip_y);
            float x1 = (float)(sx11(f[i + step]) + off_x - clip_x), y1 = (float)(sx11(f[i + step] >> 16) + off_y - clip_y);
            int flat = (x1 > x0 ? x1 - x0 : x0 - x1) >= (y1 > y0 ? y1 - y0 : y0 - y1); /* nearer to lying down than to standing */
            float p[4][9];
            corner(p[0], x0, y0, c0); corner(p[1], x0 + (float)!flat, y0 + (float)flat, c0);
            corner(p[2], x1, y1, c1); corner(p[3], x1 + (float)!flat, y1 + (float)flat, c1);
            flat_quad(p);
        }
    }
}
