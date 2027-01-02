/* Test of draw.c on the PC: draws random primitives and checks the words it would send to the
 * console against what rdpq's own functions would have sent for the same primitive. Here
 * rdpq is replaced by stand-ins that take notes. From the repo's root:
 *   mkdir -p build/test && : > build/test/libdragon.h
 *   gcc -O1 -Wall -o build/test/draw.exe -Ibuild/test -Iruntime n64/test_draw.c runtime/gte.c -lm && build/test/draw.exe
 *
 * Checked: every triangle, word by word; the texels and palette of its tile, against video
 * memory read in the plainest way; what adding light gives over every background, against the
 * software graphics chip's sum; and that no tile is written over before the hardware,
 * which runs behind, has read it. In one picture of every two the triangles go by way of main memory (run_add). */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>

/* ---- the stand-ins ---- */
typedef struct { void *buffer; int width, height, stride; } surface_t;
typedef struct { uint8_t r, g, b, a; } color_t;
typedef uint64_t rdpq_combiner_t;
typedef int rdpq_tile_t;
enum { TILE2 = 2, FMT_I8 = 17, FMT_RGBA16 = 2, FMT_CI4 = 8, FMT_CI8 = 9, FMT_IA16 = 14, FMT_I4 = 16, TLUT_NONE = 0, TLUT_RGBA16 = 2, TLUT_IA16 = 3 };
enum { RDPQ_CMD_TRI = 8, RDPQ_CMD_TRIANGLE = 0x1E, RDPQ_CMD_TRIANGLE_DATA = 0x1F, RDPQ_CMD_SYNC_LOAD = 0x26, RDPQ_CMD_SYNC_PIPE = 0x27,
       RDPQ_CMD_LOAD_TLUT = 0x30, RDPQ_CMD_LOAD_BLOCK = 0x33, RDPQ_CMD_LOAD_TILE = 0x34, RDPQ_CMD_SYNC_TILE = 0x28, RDPQ_CMD_SET_TEXTURE_IMAGE = 0x3D };
#define RDPQ_OVL_ID 0xC0000000u
#define RDPQ_COMBINER_SHADE 1
#define RDPQ_COMBINER_FLAT 0
#define RDPQ_COMBINER_TEX_SHADE 2
#define RDPQ_COMBINER_TEX_FLAT 3
#define RDPQ_COMBINER1(rgb, alpha) 4
#define RDPQ_COMBINER2(rgb0, alpha0, rgb1, alpha1) 5
#define RDPQ_BLENDER_MULTIPLY 1
static void fail(const char *what);
static uint32_t words[128];
static int n_words, n_waits, piped; /* piped: the pipeline has drained since the last triangle */
#define rspq_write(ovl, cmd, ...) do { uint32_t a_[] = { __VA_ARGS__ }; if (sizeof a_ > 48) fail("too many words at once"); if ((ovl) != RDPQ_OVL_ID) { piped = 0; break; } /* a run of triangles: see read_run */ a_[0] |= (ovl) + ((uint32_t)(cmd) << 24); \
    memcpy(words + n_words, a_, sizeof a_); n_words += (int)(sizeof a_ / 4); } while (0)
#define PhysicalAddr(p) ((uint32_t)((uint8_t *)(p) - pool))
#define RGBA32(r, g, b, a) ((color_t){ (uint8_t)(r), (uint8_t)(g), (uint8_t)(b), (uint8_t)(a) })
#define malloc_uncached malloc
#define CachedAddr(p) (p)
#define UncachedAddr(p) (p)
#define gap_before_ram ram /* no gap here: every tile from malloc */
#define guest_physical(p) PhysicalAddr(p)
#define malloc_uncached_aligned(align, n) malloc(n)
typedef struct { uint8_t *data, *data_end; } rsp_ucode_t;
#define DEFINE_RSP_UCODE(name) static rsp_ucode_t name /* never sent anywhere; draw_scenes is not called here */
#define free_uncached free
#define SOM_COVERAGE_DEST_CLAMP 0ull
#define SOM_COVERAGE_DEST_ZAP (2ull << 8)
#define SOM_COVERAGE_DEST_SAVE (3ull << 8)
#define SOM_COVERAGE_DEST_MASK (3ull << 8)
#define SOM_SAMPLE_POINT 0ull
#define SOM_SAMPLE_BILINEAR (2ull << 44)
#define SOM_SAMPLE_MASK (3ull << 44)
#define SOM_TEXTURE_PERSP (1ull << 51)
#define rdpq_sync_load() ((void)0)
#define rdpq_set_mode_copy(t) ((void)0)
#define rdpq_tex_blit(s, x, y, ...) ((void)(s))
#define rspq_overlay_register(u) ((void)(u), 0u)
#define data_cache_hit_writeback(p, n) ((void)(p))
#define data_cache_hit_invalidate(p, n) ((void)(p))
#define data_cache_hit_writeback_invalidate(p, n) ((void)(p))
#define rdpq_attach(fb, z) ((void)(fb))
#define rdpq_set_scissor(x0, y0, x1, y1) ((void)0)
#define rdpq_set_tile(...) ((void)0)
#define rdpq_set_tile_size(...) ((void)0)
#define rdpq_set_combiner_raw(c) ((void)(c))
#define rdpq_mode_combiner(c) ((void)(c))
#define rdpq_mode_blender(b) ((void)(b))
#define rdpq_mode_alphacompare(n) ((void)0)
#define rdpq_mode_tlut(t) ((void)0)
#define rdpq_set_prim_color(c) ((void)(c))
#define rdpq_set_env_color(c) ((void)(c))
#define color_from_packed32(c) (c)
#define rdpq_set_fill_color(c) ((void)(c))
#define rdpq_texture_rectangle_scaled(t, x0, y0, x1, y1, s0, t0, s1, t1) ((void)((s0) + (t0)))
#define rdpq_sync_pipe() (piped = 1)
#define rdpq_sync_tile() ((void)0)
#define surface_make(p, format, w, h, pitch) ((surface_t){ (p), (w), (h), (pitch) })
static void *target; /* where the hardware draws now */
static void change_target(void *to);
#define rdpq_set_color_image(s) change_target((s)->buffer)
#define __rdpq_set_scissor(a, b) ((void)((a) + (b)))
#define C0_COUNT() 0u
static void mode_changes(void) { if (!piped) fail("the mode changes while triangles are being drawn"); }
static void rdpq_set_mode_standard(void) { mode_changes(); }
static void rdpq_set_other_modes_raw(uint64_t m) { (void)m; mode_changes(); }
static void rdpq_set_mode_fill(color_t c) { (void)c; mode_changes(); }
static uint64_t rdpq_get_other_modes_raw(void) { return 1; }
static int filled_to; /* the last row of those filled */
static void rdpq_fill_rectangle(int x0, int y0, int x1, int y1) { if (x0 >= x1 || y0 >= y1) fail("empty fill"); if (y1 > filled_to) filled_to = y1; }
typedef int rspq_syncpoint_t;
static void rdpq_fence(void) {}
static void rspq_flush(void) {}
static bool rspq_syncpoint_check(int s) { (void)s; return true; }
static rspq_syncpoint_t rspq_syncpoint_new(void);

uint16_t gpu_kept[512 * 1024];
const uint16_t gpu_black[1024];
#define vram gpu_kept
int filter, straight; /* page.c */
struct SceneHooks scene_hooks;
void log_once(uint32_t key, const char *f, ...) { (void)key; (void)f; }
struct ObjectHooks object_hooks; /* the way to the second processor is not tested here */
uint32_t object_memory(uint32_t bytes) { (void)bytes; return 0; }
uint32_t object_passing(uint32_t turn, uint32_t bytes) { (void)turn; (void)bytes; return 0; }
void fatal(const char *f, ...) { fail(f); exit(1); }
#include "r64.h"
#undef R64_FIRST_GAMES /* the third game's drawing: what the first two do otherwise has no reference here */
uint8_t ram[RAM_SIZE]; /* the land and the sea ask for it: not tested here either */
#define ONE_PASS /* the textures drawn in two, solid and mixed, are not tested here */
#ifdef LIGHT_LAYER
#define rdpq_mode_filter(f) ((void)0)
#define rdpq_texture_rectangle(t, x0, y0, x1, y1, s, u) (n_words = 0) /* nobody looks at these */
int lights;
static _Alignas(16) uint8_t light_more[4096];
#define MORE ((LightMore *)(void *)light_more)
void objects_forget(void) {}
#endif
#include "draw.c"
void scene_forget(void) {} /* the 4 MB build borrows the scenery's room for the page of options */
void picture_open(void) {}

static void change_target(void *to)
{
    if (!piped) fail("the target changes while triangles are being drawn");
    if (run && run_open != run_next) fail("the target changes with triangles of the picture still waiting");
    target = to;
}
/* The hero's shadow, as the game sends it: an area emptied and triangles in it, among the picture's; then a quad with it. */
static unsigned long n_shadows;
static void shadow_test(surface_t *fb)
{
    uint32_t fill[3] = { 0x02000000, 0x01400280, 0x00400040 }, tri[4] = { 0x20204088, 0x00010001, 0x00010020, 0x00200001 };
    uint32_t quad[9] = { 0x2E808080, 0x00100010, 0x78004000, 0x00100040, 0x005A40FF, 0x00400010, 0x7F00, 0x00400040, 0x7FFF };
    vram[480 * 1024 + 1] = 0xFFFF;
    n_words = 0;
    if (!draw_shadow(fill, 3, 0, 0, 0, 0, 0, 0) || !draw_shadow(tri, 4, 0x280, 0x140, 0x280, 0x140, 0x2BF, 0x17F)) fail("the shadow is not taken");
    if (target != shadow_px) fail("the shadow is not drawn in its own place");
    draw_shadow(tri, 0, 0, 0, 0, 0, 0, 0);
    if (target != fb->buffer) fail("the shadow leaves the target changed");
    n_words = 0;
    draw_command(quad, 9, 0, 12, 0, 12);
    n_words = 0;
    piped = 0; /* its two triangles */
    n_shadows++;
}

/* ---- what the console has been told, and has perhaps not done yet ---- */
static struct { uint32_t at, n, sum, picture; } waiting[100000]; /* pieces of tile memory it is going to read */
static int n_waiting;
static uint32_t pictures;
static uint32_t sum(uint32_t at, uint32_t n) { uint32_t s = 0; while (n--) s = s * 31 + pool[at++]; return s; }
static void done(uint32_t before) /* it reads them at the last moment: then they must be as when they were sent */
{
    int i, k = 0;
    for (i = 0; i < n_waiting; i++) {
        if (waiting[i].picture >= before) { waiting[k++] = waiting[i]; continue; }
        if (sum(waiting[i].at, waiting[i].n) != waiting[i].sum) fail("a tile was written over before it was read");
    }
    n_waiting = k;
}
static rspq_syncpoint_t rspq_syncpoint_new(void) { n_waits++; done(~0u); return 0; }
static void reads(uint32_t at, uint32_t n)
{
    if (n_waiting == 100000) fail("too much waiting");
    waiting[n_waiting].at = at; waiting[n_waiting].n = n; waiting[n_waiting].sum = sum(at, n); waiting[n_waiting++].picture = pictures;
}

/* The triangles left in main memory since the last look, as the words the queue would have had: what rsp_scene.S does with them. */
static unsigned long n_runs;
static int doubled; /* the last triangle was sent in a mode that doubles its texture's colours */
static void read_run(void)
{
    static int seen, from;
    static uint32_t picture;
    static uint32_t texture, palette;
    if (!run) return;
    if (run_open != from || picture != pictures) { picture = pictures; seen = from = run_open; texture = palette = ~0u; } /* another run: it knows nothing of what is loaded */
    for (; seen < run_next; seen++) {
        const Ready *r = &run[seen];
        uint32_t tag = r->tag_how >> 17, w[] = { r->xy0, r->rgba[0], r->st[0], r->xy1, r->rgba[1], r->st[1], r->xy2, r->rgba[2], r->st[2] };
        int i, k = (int)(r->tag_how & 7), tex = (int)(r->tag_how & 0x200);
        if (r->next != (uint32_t)seen + 2) fail("the chain is broken");
        if (tex && r->tile != texture) {
            texture = r->tile;
            for (i = 0; i < TILES && PhysicalAddr(tiles[i].texels) != r->tile; i++) { }
            loaded = &tiles[i];
            rspq_write(RDPQ_OVL_ID, RDPQ_CMD_SYNC_LOAD, 0, 0);
            rspq_write(RDPQ_OVL_ID, RDPQ_CMD_SYNC_PIPE, 0, 0);
            if (kinds[k].depth < 2 && (tag == 0x7FFF || (tag | (uint32_t)kinds[k].depth << 16) != palette)) { /* (how many colours is part of it) */
                palette = tag | (uint32_t)kinds[k].depth << 16;
                rspq_write(RDPQ_OVL_ID, RDPQ_CMD_SET_TEXTURE_IMAGE, 0, PhysicalAddr(loaded->palette));
                rspq_write(RDPQ_OVL_ID, RDPQ_CMD_LOAD_TLUT, 0, (kinds[k].depth ? 255u : 15u) << 14);
            }
            rspq_write(RDPQ_OVL_ID, RDPQ_CMD_SET_TEXTURE_IMAGE, 0, r->tile);
            rspq_write(RDPQ_OVL_ID, RDPQ_CMD_LOAD_BLOCK, 0, (uint32_t)(kinds[k].bytes / 2 - 1) << 12);
        }
        for (i = 0; i < 3; i++) rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, (uint32_t)i * 32, w[3 * i], 0, w[3 * i + 1], w[3 * i + 2], tex ? 0x10000 : 0, tex ? 0x10000 : 0);
        rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE, r->tag_how & 0xFF87);
        doubled = (r->tag_how >> 3 & 15) >= 8;
        n_runs++;
    }
}

static uint32_t rnd(void) { static uint32_t x = 2463534242u; x ^= x << 13; x ^= x >> 17; return x ^= x << 5; }
static unsigned long n_commands, n_triangles, n_doubled;
static void fail(const char *what) { printf("FAILED after %lu commands: %s\n", n_commands, what); exit(1); }

/* ---- the reference: a triangle the way rdpq_triangle turns it into words ---- */
typedef struct { float x, y, r, g, b, a, s, t; } Float;
static void rdpq_words(uint32_t *w, const Float *v, int tex)
{
    uint32_t r = v->r * 255.0, g = v->g * 255.0, b = v->b * 255.0, a = v->a * 255.0;
    int16_t x = (int16_t)floorf(v->x * 4.0f), y = (int16_t)floorf(v->y * 4.0f), s = tex ? (int16_t)(v->s * 32.0f) : 0, t = tex ? (int16_t)(v->t * 32.0f) : 0;
    w[0] = (uint32_t)x << 16 | (y & 0xFFFF); w[1] = 0; w[2] = r << 24 | g << 16 | b << 8 | a;
    w[3] = (uint32_t)s << 16 | (t & 0xFFFF); w[4] = w[5] = tex ? 0x10000 : 0;
}
/* The corner's colours and amount, in fractions. t: its tile, if the primitive is textured. over: brighter than its texture somewhere */
static int shape; /* its texture is more than a dot */
static void colours(Float *p, uint32_t c, int op, int how, int mixed, const Tile *t, int over)
{
    float q[3], m;
    int i;
    for (i = 0; i < 3; i++) {
        int k = (int)(c >> (8 * i)) & 255;
        if ((op & 4) && mixed && t->twice) k = (op & 1) ? 128 : k;
        else if (over) { if (k * t->bright[i] > 184 * 255) k = 184 * 255 / t->bright[i]; } /* the hardware doubles it: as it is, but for what would go round past its top */
        else if (op & 4) k = (op & 1) ? 255 : k > 127 ? 255 : k * 2;
        if ((op & 4) && !mixed) k = k * 250 >> 8; /* a texel's 31 is 255 here, more than 31 steps of 8 */
        q[i] = (float)k / 255.0f;
        if ((op & 4) && mixed && (how & 1)) q[i] *= (float)t->hue[i] / 255.0f;
    }
    m = fmaxf(q[0], fmaxf(q[1], q[2]));
    p->a = 1.0f;
    if (mixed && how == 0) p->a = 0.5f;
    else if (mixed && how == 2) { q[0] = q[1] = q[2] = 0; p->a = (op & 4) ? (m > 0.5f ? 1.0f : m * 2.0f) : m;
        if ((op & 4) && t->kind == 2 && m * 255 < 31.5f) p->a = (float)((int)(m * 255 + 0.5f) * 31 / 128 * 8 + 4) / 255.0f; } /* direct colours, little: whole steps of 31 */
    else if (mixed) { float white = op & 4 && shape ? 0.25f : 0; for (i = 0; i < 3 && m > 0; i++) q[i] = (1 - white) * q[i] / m + white; /* with no texture, or one that is a dot, its colour goes pure: over_ground adds what is behind (not here: no picture has been shown) */ p->a = how == 3 ? m * 0.25f : m; }
    p->r = q[0]; p->g = q[1]; p->b = q[2];
}

static uint16_t plain_pixel(uint16_t p, int dark, const uint8_t *hue)
{
    int r = p & 31, g = p >> 5 & 31, b = p >> 10 & 31, m = r > g ? r : g;
    if (b > m) m = b;
    if (!p || (dark && !(r | g | b))) return 0;
    if (dark > 2) { /* the amount, and how far the texel is from the light's colour to white */
        int low = r < g ? r : g, pale = hue[0] < hue[1] ? hue[0] : hue[1], white;
        if (b < low) low = b;
        if (hue[2] < pale) pale = hue[2];
        white = low * 255 / m - pale;
        white = white > 0 && pale <= (dark == 4 ? DIM_GREYS : GREYS) ? white * 255 / (255 - pale) : 0; /* a grey light has no way to white; a dim one (4) is taken for one before */
        m = (m * 8 + m / 4) * (dark - 2);
        return (uint16_t)(white * 256 + (m > 255 ? 255 : m));
    }
    return dark == 2 ? (uint16_t)(m * 8 + m / 4) : (uint16_t)(r * 2048 + g * 64 + b * 2 + 1);
}
/* When the light's colour is divided out the whole numbers round down: near enough is enough there. Dim ones round the most,
 * and are the ones that show the least: what counts is the colour times the amount. */
static int alike(uint32_t a, uint32_t b, float most) /* most: the amount of the primitive's strongest corner */
{
    int i, m = (int)(a & 255), d = (int)(b & 255) - m;
    if (d < -2 || d > 2) return 0;
    if (!m) m = (int)(most * 255.0f); /* a black corner: its colour shows on the way to the others */
    for (i = 8; i < 32; i += 8) { d = (int)(a >> i & 255) - (int)(b >> i & 255); if (d * m > 3 * 255 || d * m < -3 * 255) return 0; }
    return 1;
}
/* The tile's memory against video memory. A PC keeps the bytes of a number the other way round
 * than the console, so the places within a group of eight bytes have to be turned. */
static void check_tile(const Tile *t, uint32_t page, uint32_t clut, int mixed)
{
    int d = kinds[t->kind].depth, w = kinds[t->kind].w, h = kinds[t->kind].h, cu = t->patch & 255, cv = t->patch >> 8 & 255, s = t->patch >> 16 & 15;
    int quick = s == 0 && d < 2 && cu + w <= 256 && (int)(page & 15) * 64 + ((cu + w) >> (2 - d)) <= 1024, i, j, marked = 0, others = 0, how = page >> 5 & 3, dark;
    uint16_t *pal = (uint16_t *)t->palette, clear = 0;
    int sum[3] = { 0, 0, 0 };
    for (i = 0; d < 2 && i < (d ? 256 : 16); i++) { uint16_t c = vram[(clut >> 6 & 511) * 1024 + (((clut & 63) * 16 + i) & 1023)]; if (c & 0x8000) marked++; else others += c != 0; }
    if (t->kind == 2) /* direct colours: counted over its own texels */
        for (j = 0; j < h; j++) for (i = 0; i < w; i++) {
            uint16_t c = vram[((page >> 4 & 1) * 256 + ((cv + (j << s)) & 255)) * 1024 + (((page & 15) * 64 + ((cu + (i << s)) & 255)) & 1023)];
            if (c & 0x8000) marked++; else others += c != 0;
        }
    if (t->solid != (others > marked)) fail("solid");
    dark = !mixed || !how ? 0 : t->solid ? 1 : how & 1 ? 3 + t->twice : d < 2 ? 2 : 1;
    for (i = 0; d < 2 && i < (d ? 256 : 16); i++) { /* what is see-through has the others' average under it, for the filter (docs/15) */
        uint16_t c = vram[(clut >> 6 & 511) * 1024 + (((clut & 63) * 16 + i) & 1023)];
        sum[0] += c & 31; sum[1] += c >> 5 & 31; sum[2] += c >> 10 & 31;
    }
    if (dark < 2 && marked + others) clear = (uint16_t)((sum[0] / (marked + others)) << 11 | (sum[1] / (marked + others)) << 6 | (sum[2] / (marked + others)) << 1);
    for (i = 0; d < 2 && i < (d ? 256 : 16); i++) {
        uint16_t want = plain_pixel(vram[(clut >> 6 & 511) * 1024 + (((clut & 63) * 16 + i) & 1023)], dark, t->hue);
        if (pal[i ^ 3] != (want ? want : clear)) fail("palette");
    }
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) {
        int u = (cu + (i << s)) & 255, v = (cv + (j << s)) & 255, per = d == 0 ? 4 : d == 1 ? 2 : 1, want, got, at = (j * w + i) * (4 << d) / 8;
        uint16_t word;
        if (cu + (i << s) > 255 || cv + (j << s) > 255) continue; /* no coordinate gets there */
        word = vram[((page >> 4 & 1) * 256 + v) * 1024 + (((page & 15) * 64 + u / per) & 1023)];
        if (d == 2) { want = plain_pixel(word, dark, t->hue); got = ((uint16_t *)t->texels)[(at / 2) ^ 3]; }
        else {
            want = word >> (u % per * (4 << d)) & (d ? 255 : 15);
            got = t->texels[at ^ (quick ? 1 : 7)];
            if (d == 0) got = (i & 1) ? got & 15 : got >> 4;
        }
        if (want != got) fail("texels");
    }
}

/* Prepared in one picture, drawn in the next: with the right texture, or not at all. */
static struct { uint32_t f[12], page, clut; int corners; } late[4000];
static int n_late;
static unsigned long n_prepared, n_drawn_late;
static void draw_late(void)
{
    int i;
    for (i = 0; i < n_late; i++) {
        uint32_t lost = draw_stat[5];
        if (i % 50 == 49) { const Tile *t = &tiles[late[i].f[6] >> 24]; draw_written(t->x0, t->y0, 1, 1); vram[t->y0 * 1024 + (t->x0 & 1023)] ^= 0x4321; }
        n_words = 0;
        draw_prepared(late[i].f, late[i].corners, 0, 0);
        read_run();
        if (draw_stat[5] != lost) continue;
        check_tile(loaded, late[i].page, late[i].clut, 0);
        piped = 0;
        if (run) piped = 1; /* not sent yet */
        n_drawn_late++;
    }
    n_late = 0;
    draw_flush();
    loaded = 0; /* these words did not go through the imitation of the hardware below */
}

static void polygon_test(void)
{
    static const uint8_t ops[8] = { 0x20, 0x24, 0x28, 0x2C, 0x30, 0x34, 0x38, 0x3C };
    static uint32_t page = 0x8, again;
    static int near;
    uint32_t f[12], slot[3][6], how, color = 0, clut = 0;
    int op = ops[rnd() & 7] | (rnd() & 3), corners = (op & 8) ? 4 : 3, n = 0, k, i, j, drawn = 0, off_x = (int)(rnd() & 1) * 512, off_y = 12, tex = op & 4;
    int u0 = rnd() & 255, v0 = rnd() & 255, size = 1 << (rnd() % 9), u[4], v[4], mixed, adds, best = 0, over = 0, prepared_one = 0;
    Float p[4];
    if (!(op & 4)) op &= ~1;
    if (rnd() % 8 == 0) page = rnd() & 0x1FF;
    near = rnd() % 16;
    clut = (rnd() % 32) * 64 * 8 + rnd() % 48;
    if (near) clut = (clut & 7) | 480 * 64;
    if (again) { clut = again - 1; again = 0; }
    for (k = 0; k < corners; k++) {
        int x = (int)(rnd() % 2048) - 1024, y = (int)(rnd() % 2048) - 1024;
        if (near & 1) { x /= 4; y /= 8; }
        if (k == 0 || (op & 0x10)) { color = rnd() % 5 ? rnd() & 0xFFFFFF : 0; f[n++] = color | (uint32_t)op << 24; }
        f[n++] = (uint32_t)(x & 0x7FF) | (uint32_t)(y & 0x7FF) << 16;
        u[k] = (u0 & -size) + (int)(rnd() % (unsigned)size); v[k] = (v0 & -size) + (int)(rnd() % (unsigned)size);
        if (tex) f[n++] = (uint32_t)u[k] | (uint32_t)v[k] << 8 | (k == 0 ? clut << 16 : k == 1 ? page << 16 : 0);
        p[k].x = (float)(x + off_x - off_x); p[k].y = (float)(y + off_y - 12 + top);
        p[k].s = (float)color; /* kept here until it is known whether the primitive is mixed */
    }
    n_words = 0;
    if ((op & 0xF7) == 0x34 && (rnd() & 1)) { /* the short cut must send the same */
        for (k = 0; k < corners; k++) f[3 * k + 1] = (uint32_t)(sx11(f[3 * k + 1]) & 0xFFFF) | (uint32_t)sx11(f[3 * k + 1] >> 16) << 16; /* as the coprocessor gives them, with their sign */
        draw_prepare(f, corners);
        if (f[0] >> 24 != GPU_PREPARED) fail("not marked as prepared");
        if (rnd() % 64 == 0) { int x = loaded ? loaded->x0 : 0, y = loaded ? loaded->y0 : 0; draw_written(x, y, 1, 1); vram[y * 1024 + x] ^= 0x1234; } /* the texture may change meanwhile */
        if (n_late < 4000) { memcpy(late[n_late].f, f, sizeof f); late[n_late].corners = corners; late[n_late].page = page; late[n_late++].clut = clut; }
        draw_prepared(f, corners, 0, off_y - 12);
        n_prepared++;
        prepared_one = 1;
    } else
    draw_command(f, n, off_x, off_y, off_x, 12);
    doubled = !!DOUBLED(mode); /* unless it is one of a run */
    read_run();
    n_commands++;
    mixed = op & 2;
    if (tex) { if (loaded == 0) fail("no tile"); check_tile(loaded, page, clut, mixed);
        if (loaded->solid) { /* few marked texels: drawn solid, unless all it uses is one of them (the whirl's darkening) */
            int one = loaded->solid == 1 && loaded->kind == 2 && vram[((page >> 4 & 1) * 256 + (uint32_t)v[0]) * 1024 + (((page & 15) * 64 + (uint32_t)u[0]) & 1023)] >> 15;
            for (k = 1; k < corners; k++) if (u[k] != u[0] || v[k] != v[0]) one = 0;
            if (!one) mixed = 0;
        } }
    if (tex && !(op & 1) && !mixed && !prepared_one) for (k = 0; k < corners; k++) for (i = 0; i < 24; i += 8) if (((uint32_t)p[k].s >> i & 255) > 128) over = 1;
    if (n_words && over != doubled) fail("doubled or not");
    n_doubled += (unsigned long)over;
    for (shape = 0, k = 1; tex && k < corners; k++) if ((u[k] ^ u[0]) & 0xFC || (v[k] ^ v[0]) & 0xFC) shape = 1;
    for (k = 0; k < corners; k++) {
        float c = p[k].s;
        colours(&p[k], (uint32_t)c, op & 7, (int)(texpage >> 5 & 3), mixed, loaded, over);
        if (tex) {
            int s = loaded->patch >> 16 & 15, cu = loaded->patch & 255, cv = loaded->patch >> 8 & 255;
            if (u[k] < cu || u[k] >= cu + (kinds[loaded->kind].w << s) || v[k] < cv || v[k] >= cv + (kinds[loaded->kind].h << s)) fail("the tile does not cover the patch");
            p[k].s = (float)(u[k] - cu) / (float)(1 << s); p[k].t = (float)(v[k] - cv) / (float)(1 << s);
        }
    }
    adds = mixed && (texpage & 0x20);
    for (k = 1; k < corners; k++) if (p[k].a > p[best].a) best = k;
    for (i = 0; i < n_words; ) { /* what the second processor would do with the words */
        uint32_t w = words[i];
        static uint32_t image;
        static uint8_t palette[512], texels[2048]; /* what the hardware holds */
        switch ((w >> 24) - 0xC0) {
        case RDPQ_CMD_TRIANGLE_DATA: memcpy(slot[(w & 0xFF) / 32], words + i + 1, 24); i += 7; break;
        case RDPQ_CMD_SYNC_PIPE: piped = 1; i += 2; break;
        case RDPQ_CMD_SYNC_LOAD: i += 2; break;
        case RDPQ_CMD_SET_TEXTURE_IMAGE: if (!piped) fail("texture image while drawing"); image = words[i + 1]; i += 2; break;
        case RDPQ_CMD_LOAD_TLUT: if (image != PhysicalAddr(loaded->palette)) fail("palette address"); reads(image, ((words[i + 1] >> 14 & 255) + 1) * 2); memcpy(palette, pool + image, ((words[i + 1] >> 14 & 255) + 1) * 2); i += 2; break;
        case RDPQ_CMD_LOAD_BLOCK:
            if (image != PhysicalAddr(loaded->texels)) fail("texels address");
            if ((words[i + 1] >> 12 & 0xFFF) + 1 != (uint32_t)kinds[loaded->kind].w * kinds[loaded->kind].h * (4u << kinds[loaded->kind].depth) / 16) fail("texels loaded");
            reads(image, ((words[i + 1] >> 12 & 0xFFF) + 1) * 2); memcpy(texels, pool + image, ((words[i + 1] >> 12 & 0xFFF) + 1) * 2); i += 2; break;
        case RDPQ_CMD_TRIANGLE:
            how = tex ? 0xC000 | 0xE00 | loaded->kind : 0xC000 | 0xC00;
            if ((w & 0xFFFFFF) != how) fail("kind of triangle");
            if (tex && memcmp(texels, loaded->texels, kinds[loaded->kind].bytes)) fail("other texels in the hardware");
            if (tex && kinds[loaded->kind].depth < 2 && memcmp(palette, loaded->palette, kinds[loaded->kind].depth ? 512 : 32)) fail("another palette in the hardware");
            for (j = 0; j < 3; j++) { /* corners 0, 1, 2; then 3 in the place of 0: rdpq was given 1, 2, 3, the same triangle */
                uint32_t want[6];
                rdpq_words(want, &p[drawn && j == 0 ? 3 : j], tex);
                if (adds && (want[2] & 255)) { if (alike(slot[j][2], want[2], 0)) want[2] = slot[j][2]; }
                else if (adds && p[best].a > 0) for (want[2] = ~slot[j][2], k = 0; k < corners; k++) { /* a black corner has the brightest one's colour; of two as bright, either's */
                    uint32_t other[6];
                    rdpq_words(other, &p[k], tex);
                    if (p[k].a > p[best].a - 1.5f / 255.0f && alike(slot[j][2], other[2] & ~255u, p[best].a)) { want[2] = slot[j][2]; break; }
                }
                if (slot[j][2] != want[2]) { printf("op %02X page %03X kind %d solid %d twice %d got %08X want %08X\n", op, texpage, tex ? loaded->kind : -1, tex ? loaded->solid : 0, tex ? loaded->twice : 0, slot[j][2], want[2]); fail("colour"); }
                if (memcmp(want, slot[j], 24)) fail("corner");
            }
            piped = 0; drawn++; n_triangles++; i++;
            break;
        default: fail("unknown command");
        }
    }
    if (drawn != corners - 2) fail("number of triangles");
    if (tex && rnd() % 64 == 0) { int x = (int)(clut & 63) * 16, y = (int)(clut >> 6 & 511); draw_written(x, y, 1, 1); vram[y * 1024 + x] ^= 0x1234; again = clut + 1; } /* another palette in the same place, and used at once */
    if (run) piped = 1; /* not sent yet */
}

/* One square that adds light, over each of the 32 brightnesses the picture can have: what the
 * game's chip leaves and what this console does with the words draw.c sends (the sum its blender
 * makes was read out of ares with a small program, 20-12-2026: 5 bits of alpha, rounding down). */
static int worst, sum_off, n_off, worst_darker;
static void light_test(uint16_t texel, uint32_t tint, int white)
{
    uint32_t f[9] = { 0x2E000000 | tint, 0, 0x78000000, 0x20, 0x003D0001, 0x200000, 0x0100, 0x200020, 0x0101 }, c;
    int i, b, page = 0x2D, amount;
    if (texel) { /* the first texels of a page in that colour; their neighbours, in the same tile, bright green */
        for (i = 0; i < 64 * 32; i++) vram[(i / 64) * 1024 + 13 * 64 + i % 64] = i / 64 < 4 && i % 64 == 0 ? 0 : 0x1111;
        for (i = 0; i < 16; i++) vram[480 * 1024 + i] = i ? 0x83E0 : texel;
        draw_written(0, 0, 1024, 512);
        f[4] = (uint32_t)page << 16 | 1;
    } else { f[0] = 0x2A000000 | tint; f[2] = 0x20; f[3] = 0x200000; f[4] = 0x200020; texpage = 0x2D; }
    n_words = 0;
    draw_command(f, texel ? 9 : 5, 0, 12, 0, 12);
    read_run();
    for (i = 0; words[i] >> 24 != 0xC0 + RDPQ_CMD_TRIANGLE_DATA; i += 2) { }
    c = words[i + 3];
    amount = (int)(c & 255);
    if (texel) amount = (amount * (((uint16_t *)loaded->palette)[3] & 255) + 128) >> 8;
    for (b = 0; b < 32; b++) for (i = 0; i < 3; i++) {
        int add = (int)(tint >> (8 * i) & 255) >> 3, exact, got, a = amount >> 3, off, light = (int)(c >> (24 - 8 * i) & 255);
        if (texel) { add = (texel >> (5 * i) & 31) * (int)(tint >> (8 * i) & 255) >> 7; if (add > 31) add = 31; light += (255 - light) * (((uint16_t *)loaded->palette)[3] >> 8) / 256; }
        exact = b + add > 31 ? 31 : b + add;
        got = (light * a + b * 8 * (32 - a)) >> 8;
        off = abs(got - exact);
        if (off > worst) worst = off;
        if (b - got > worst_darker) worst_darker = b - got;
        sum_off += off; n_off++;
        if (white && got < b) fail("white light darkens");
        if (b == 0 && white && off > 2) fail("white light over black");
        if (b == 0 && !white && tint != 0xFFFFFF && off > 9) fail("coloured light over black"); /* a quarter of white goes in it */
    }
}
static void light_tests(void)
{
    static const uint32_t tints[] = { 0x808080, 0x404040, 0xFFFFFF, 0x202020, 0x804000, 0x0040C0 };
    int i, k;
    for (k = 0; k < 2; k++) {
        worst = sum_off = n_off = worst_darker = 0;
        for (i = 0; i < (k ? 6 : 4); i++) {
            light_test(0, tints[i], !k); light_test(0xC210, tints[i], !k);
            light_test(0xA108, tints[i], !k); if (k) light_test(0xE14F, tints[i], 0);
        }
        printf("%s light: off by %.2f of 31 on average, %d at most; darkens by %d at most\n", k ? "any" : "white", (double)sum_off / n_off, worst, worst_darker);
    }
}

/* A picture that needs nearly every small tile there is, over and over, coming after others with tiles of their own: from the
 * third time on nothing is to be made again. (With the places given out by turns it never settled.) */
static void full_test(surface_t *fb)
{
    uint32_t made = 0;
    int i, k;
    for (i = 0; i < 6; i++) {
        piped = 1;
        draw_begin(fb);
        if (i == 3) made = draw_stat[2];
        for (k = 0; k < SMALL - 20; k++) {
            uint32_t u = (uint32_t)(k & 7) * 32, v = (uint32_t)(k >> 3 & 7) * 32;
            uint32_t f[7] = { 0x24808080, 0, 480u << 22 | v << 8 | u, 0x20, (16u + (uint32_t)(k >> 6)) << 16 | v << 8 | (u + 31), 0x200000, (v + 31) << 8 | u };
            n_words = 0;
            draw_command(f, 7, 0, 12, 0, 12);
        }
    }
    if (draw_stat[2] != made) fail("tiles made again though there is room for all");
}

static Ready run_memory[2 * RUN];
#ifdef LIGHT_LAYER
/* A light at the foot of the tallest picture there is: is the layer as tall? */
static void layer_test(void)
{
    static uint16_t picture[2 * 256 * 512];
    int tall, row;
    layer = surface_make(picture, FMT_RGBA16, LAYER_W, LAYER_H, LAYER_W * 2);
    for (tall = 1; tall <= 2; tall++) {
        static surface_t of[3]; /* they are looked at in the pictures after */
        surface_t *fb = &of[tall];
        uint32_t fill[3] = { 0x02000000, 0, (uint32_t)SCREEN_LINES << 16 | 0x200 };
        draw_wide = 4; draw_tall = draw_next = draw_most = tall;
        *fb = surface_make(picture, FMT_RGBA16, 512, SCREEN_LINES * tall, 1024);
        piped = 1; draw_begin(fb); draw_command(fill, 3, 0, 0, 0, 0); piped = 1;
        if (window_h != SCREEN_LINES) fail("the tallest window");
        layer_begin(); filled_to = 0;
        layer_cover(100, SCREEN_LINES - 40, 400, SCREEN_LINES + 40, 0);
        for (row = 0; row < LAYER_ROWS; row++) if (MORE->surely[row]) fail("squares added whether there is light in them or not");
        layer_cover(200, SCREEN_LINES - 40, 300, SCREEN_LINES + 40, 1); /* black already, and now wanted in any case */
        row = (SCREEN_LINES * tall - 1) / CELL_H;
        if (MORE->surely[row] != (((2u << 299 / CELL_W) - 1) & ~((1u << 200 / CELL_W) - 1)) || MORE->surely[row] & ~touched[row]) fail("the squares that have to be added");
        if (filled_to != LAYER_H) fail("the light's layer is not as tall as the picture");
        n_words = 0; piped = 1; layer_end();
    }
    printf("the light's layer: %d rows\n", LAYER_H);
}
#endif

int main(void)
{
    surface_t fb = { 0, 512, 240 };
    int i, k;
    for (i = 0; i < 512 * 1024; i++) vram[i] = (uint16_t)(rnd() >> 8);
    for (i = 480 * 1024; i < 512 * 1024; i++) if (i & 16) vram[i] &= 0x7FFF; /* palettes with few marks */
    for (pictures = 0; pictures < 300; pictures++) {
        uint32_t fill[3] = { 0x02000000, 0x000C0000, 0x00D80200 }, dot[2] = { 0x68FFFFFF, 0x00200020 };
        int prims = pictures % 3 ? 300 : 2500; /* now and then more tiles than there is room for */
        if (pictures) done(pictures - 1);
        piped = 1;
        run = pictures & 1 ? run_memory : 0; run_open = run_next;
        draw_begin(&fb);
        draw_command(fill, 3, 0, 12, 0, 12);
        if (top != 12 || window_h != 216) fail("window");
        draw_late();
        for (k = 0; k < prims; k++) {
            polygon_test();
            if (rnd() % 64 == 0) draw_command(dot, 2, 0, 12, 0, 12);
            if (rnd() % 256 == 0) shadow_test(&fb);
            if (rnd() % 256 == 0) { int x = rnd() % 1000, y = rnd() % 500; draw_written(x, y, 8, 8); for (i = 0; i < 64; i++) vram[(y + i / 8) * 1024 + x + i % 8] ^= 0x1234; }
        }
    }
    done(~0u);
    piped = 1; draw_begin(&fb);
    light_tests();
    full_test(&fb);
    printf("%lu primitives, %lu triangles, same words as rdpq's; %u tiles made, %d waits: ok\n",
           n_commands, n_triangles, draw_stat[2], n_waits);
    printf("%lu triangles by way of main memory, %lu shadows, %lu primitives brighter than their texture\n", n_runs, n_shadows, n_doubled);
    printf("%lu by the short cut, %lu of them again in the next picture (%u lost their tile)\n", n_prepared, n_drawn_late, draw_stat[5]);
#ifdef LIGHT_LAYER
    layer_test();
#endif
    return 0;
}
