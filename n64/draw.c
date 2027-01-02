/* The game's drawing commands on the N64's own graphics hardware (the RDP, through
 * libdragon's rdpq). The game sends flat lists of 2D primitives already sorted back to
 * front, which is what this hardware draws natively: no depth buffer is needed.
 *
 * Textures are the hard part. The original keeps them in its video memory, 256x256 "pages"
 * in three depths (4 or 8 bits through a palette, or 15 bits direct), and a primitive can
 * use any corner of a page. This hardware holds 4 KB of texture at a time. So each
 * primitive's patch of its page is converted into a small tile, kept in a cache, and
 * loaded into the hardware when the tile changes. A patch too big for a tile is shrunk
 * (every 2nd, 4th or 8th texel).
 *
 * A picture is a thousand primitives, nearly every one with a tile of its own, so what each
 * costs the processor counts. rdpq's own calls for triangles, textures and modes take
 * floating point numbers and work everything out each time; here the same commands are
 * written directly, in whole numbers, with all that repeats worked out beforehand.
 * n64/test_draw.c compares the triangles with what rdpq's formula gives.
 *
 * ponytail: mixing with the picture is approximate (see paint), no texture window, colours
 * brighter than "as it is" are clamped. */
#include <libdragon.h>
#include <malloc.h>
#include "r64.h"

enum { VW = 1024 };

/* The kinds of tile: 0-2 the biggest that fit, by depth; 3 and 4 for a patch inside one
 * 32x32 square, as most are (a quarter or half of the texels to convert and to load); 5 as 2,
 * for a primitive that adds (its texels say how much: see pixel).
 * The hardware has eight tile descriptors: each kind keeps its own (same number) set up for
 * the whole picture. The last two are for loading, texels and palettes. */
enum { KINDS = 6, LOAD_TEXELS = 6, LOAD_PALETTE = 7 };
static const struct { uint8_t w, h, depth, pitch; uint16_t bytes, format; } kinds[KINDS] = {
    { 64, 64, 0, 32, 2048, FMT_CI4 }, { 64, 32, 1, 64, 2048, FMT_CI8 }, { 32, 32, 2, 64, 2048, FMT_RGBA16 },
    { 32, 32, 0, 16, 512, FMT_CI4 }, { 32, 32, 1, 32, 1024, FMT_CI8 }, { 32, 32, 2, 64, 2048, FMT_IA16 },
};
/* The cache has small places, for kind 3 (the most common by far), and big ones for all others: texels, then palette. */
#ifdef R64_FIRST_GAMES
enum { BIG = 96 }; /* their memory is tighter */
#elif defined BIG_TILES /* to try others: EXTRA="-DBIG_TILES=64 -DSMALL_TILES=128 -DRUN_ROOM=512" (docs/14) */
enum { BIG = BIG_TILES };
#else
enum { BIG = 128 }; /* with 96 a level with several moving textures made 130 to 170 again every second; the 32 more are 80 KB */
#endif
#ifndef RUN_ROOM
#define RUN_ROOM 1024
#endif
#ifndef SMALL_TILES
#define SMALL_TILES 256
#endif
#ifdef R64_FOUR
/* With little memory there are no places of two sizes: one stretch of units as big as a small tile, and each tile takes as many in a
 * row as its kind needs (see find). What the levels need at once, in units, is in docs/14, "The build for 4 MB". */
#ifndef TILE_UNITS
#define TILE_UNITS 560
#endif
#ifndef TILE_NUMBERS
#define TILE_NUMBERS 384
#endif
enum { UNITS = TILE_UNITS, TILES = TILE_NUMBERS }; /* no more than 512 of these: a primitive says its tile in nine bits */
static const uint8_t units_of[KINDS] = { 4, 5, 4, 1, 3, 4 };
#else
enum { TILES = SMALL_TILES + BIG };
#endif
enum { SMALL = SMALL_TILES, SMALL_TEXELS = 512, SMALL_BYTES = 512 + 32, BIG_TEXELS = 2048, BIG_BYTES = 2048 + 512 };

typedef struct {
    uint32_t page, patch;           /* texture page and palette; corner of the patch, how much it is shrunk and its kind */
    uint16_t x0, y0, x1, y1;        /* where it came from in video memory, to know when it goes stale */
    uint16_t px0, px1, py;          /* and its palette */
    int16_t next;                   /* the next one with the same hash, -1: none */
    uint32_t used;                  /* when it was last needed: see now */
    uint8_t kind, live;
    uint16_t turn;                  /* how many times its place has been given away: whoever remembers a tile asks if it is the same. Of 32, as it was, one in 32 of what had not been seen for long took another's texture for its own */
    uint8_t hash;
    uint8_t solid;                  /* most of its colours carry no see-through mark: drawn solid even by a see-through primitive */
    uint8_t twice, hue[3], pale;    /* for a primitive that adds: its amounts are doubled; the colour of its light and how near to white that is (see light_of) */
    uint8_t bright[3];              /* brightest channel (0..255) in this tile, to keep 2*TEX0*SHADE below the RDP CC wrap at 1.5 */
#ifndef R64_FIRST_GAMES
    uint8_t lift;                   /* an object's, solid: its texels are brighter than the game's, 128 of these for each lift of those; 128: as they are */
#endif
    uint8_t many;                   /* a light of several hues (an insect of red and green): drawn in its own colours, see light_of */
#ifdef R64_FIRST_GAMES
    uint16_t ci8_t, ci8_p;          /* ci8_rtiles only: slots in the shared CI8 texel and palette caches, and their generations */
    uint32_t ci8_tg, ci8_pg;
#endif
    uint8_t *texels;                /* where the graphics hardware reads them: never through the processor's cache */
    uint64_t *palette;
} Tile;
#ifdef R64_FIRST_GAMES
/* The first game's title menu draws 528 16x16 CI8 rectangles with 46 palettes from 154 32x32 patches (380 combinations),
 * which thrashes the 96-slot big pool every picture. Give textured rectangles their own 448-entry CI8 header table backed
 * by shared texel and palette caches; tiles[] stays untouched so rsp_scene.S keeps its fixed texels+2048 palette offset. */
enum { CI8_TEX = 256, CI8_PAL = 128, CI8_RECTS = 448 };
typedef struct { uint32_t key, used, gen; uint16_t x0, y0, x1, y1; uint8_t live; uint8_t *texels; } Ci8Tex;
typedef struct { uint32_t key, used, gen; uint16_t px0, px1, py; uint8_t live, solid; uint64_t *palette; } Ci8Pal;
static Ci8Tex ci8_tex[CI8_TEX];
static Ci8Pal ci8_pal[CI8_PAL];
static Tile ci8_rtiles[CI8_RECTS];
static int16_t ci8_rfirst[256];
static uint8_t *ci8_pool;
#endif
static Tile tiles[TILES];
static struct { uint16_t y0, y1, py; } rows[TILES]; /* of video memory that a tile comes from, and its palette's: apart, to look through them quickly. Of one that is not live: none */
static uint32_t highest = 512;      /* the first row any tile has come from */
static int16_t first[256];          /* by hash */
static uint8_t *pool;
static const Tile *loaded;          /* the tile the hardware holds now */
static uint32_t now = 2;            /* counts pictures. Tiles of this one and the one before may still be waiting to be drawn */
static int mode = -1;               /* how the hardware is set up: see set_mode */
static uint32_t filling;            /* in mode 1: with which colour */
static int busy;                    /* primitives sent since the last wait for the hardware's pipeline: it must drain before its set-up changes */
static uint32_t texpage;            /* the current texture page, as the game last set it */
static int bl;                      /* the primitive being drawn is see-through */
/* Everything here is worked out for a screen as wide and tall as the game's (screen_w, screen_h), and grows at the last moment, on
 * its way to the hardware: that many quarters as wide, that many times as tall. Set before draw_scenes. */
#ifdef R64_FIRST_GAMES
enum { draw_wide = 4, draw_tall = 1 }; /* they have no memory for bigger ones, and working it out for each corner cost the river 13% */
#else
int draw_wide = 4, draw_tall = 1;
/* A picture of the big sizes may be painted with half its lines when the chip cannot keep up (main.c decides: docs/15, "Half the lines when
 * there is no time"). Each picture in memory has its own height, then: how many times the game's. It changes only where the game clears
 * the picture, for with the game paused it goes on over what was there. */
int draw_most = 1, draw_next = 1;       /* the size's own; and what the next picture that is cleared will have */
static struct { const void *px; int tall; } heights[3];
int draw_height(const void *px)
{
    int i;
    for (i = 0; i < 3; i++) if (heights[i].px == px) return heights[i].tall;
    return draw_most;
}
static void scene_turn(void);
#endif
static int screen_w, screen_h;
#ifdef LIGHT_LAYER
static int layer_cells;             /* squares of 64 by 16 added in this picture (light_layer.h) */
#endif
static int top, window_h;           /* the rows of the screen the game's picture takes; window_h 0: not known yet */
uint32_t draw_stat[6]; /* for the speed report: processor ticks spent here, primitives, tiles converted, tiles loaded, mode changes */
static int cleared;                 /* down to which row this picture has been cleared, from the top of the game's */
static void set_window(int h)
{
    window_h = h;
    top = (screen_h - window_h) / 2;
    rdpq_set_scissor(0, top > 0 ? top * draw_tall : 0, screen_w * draw_wide / 4, (top + window_h < screen_h ? top + window_h : screen_h) * draw_tall);
}
static void picture_done(surface_t *next), run_turn(void);
/* The picture was handed to the screen before the game asked for it to be shown (main.c, "Two pictures"). If the game draws again
 * all the same, that goes in the next one. */
int draw_closed;
void picture_open(void);
#ifdef R64_FIRST_GAMES /* always three pictures: never closed before its time */
#define OPEN() ((void)0)
#else
#define OPEN() do { if (draw_closed) picture_open(); } while (0)
#endif
#ifdef COUNT_ROOM
unsigned room_used[3], kinds_used[KINDS + 1];
static int run_next, run_end;
#endif

static int sh_x, sh_y, sh_valid, sh_active;
static uint8_t *shadow_px;
static surface_t shadow_surf FAR_AREA;
static void shadow_end(void);

int draw_hidden; /* what the game draws in this picture will be covered entirely (page.c): it is not sent. Only changes between one picture and the next */
void (*draw_under)(void); /* what is to be in a picture before the game draws in it (page.c) */
void draw_begin(surface_t *fb)
{
    int i;
    if (sh_active) shadow_end();
    picture_done(fb);
#ifdef COUNT_ROOM /* how many tiles two pictures in a row need, small and big, and triangles of the commands one: the most in each 60 frames (main.c) */
    {
        extern unsigned room_used[3];
        unsigned n[2] = { 0, 0 };
        for (i = 0; i < TILES; i++) if (tiles[i].live && tiles[i].used + 1 >= now) n[tiles[i].kind != 3]++;
        for (i = 0; i < 2; i++) if (n[i] > room_used[i]) room_used[i] = n[i];
        { extern unsigned kinds_used[KINDS + 1]; unsigned c[KINDS] = { 0 }, sum; static const uint8_t units[KINDS] = { 4, 5, 4, 1, 3, 4 };
          for (i = 0; i < TILES; i++) if (tiles[i].live && tiles[i].used + 1 >= now) c[tiles[i].kind]++;
          for (sum = 0, i = 0; i < KINDS; i++) sum += c[i] * units[i];
          if (sum > kinds_used[KINDS]) { kinds_used[KINDS] = sum; for (i = 0; i < KINDS; i++) kinds_used[i] = c[i]; } }
        n[0] = run_end ? (unsigned)(run_next - (run_end - RUN_ROOM)) : 0;
        if (n[0] > room_used[2]) room_used[2] = n[0];
    }
#endif
#ifdef LIGHT_LAYER
    layer_cells = 0;
#endif
    if (!pool) {
        /* The game's memory starts at a multiple of 64 KB, and what is left free before it changes with every build: as many
         * of the big tiles as fit go there (docs/06, "Gaps closed"). It is 0 to 61 KB that nobody else can have. */
        extern uint8_t gap_before_ram[]; /* (n64/Makefile) */
        uint8_t *gap = (uint8_t *)(((uintptr_t)gap_before_ram + 63) & ~(uintptr_t)63);
#ifdef R64_PIECES
        int in_gap = 0; /* the game's memory comes out of the heap: no gap */
#else
        int in_gap = (ram - gap) / BIG_BYTES;
#endif
        if (in_gap > BIG) in_gap = BIG;
        data_cache_hit_writeback_invalidate(gap, (size_t)in_gap * BIG_BYTES);
#ifdef R64_FOUR
        pool = malloc_uncached(UNITS * SMALL_BYTES);
#else
        pool = malloc_uncached(SMALL * SMALL_BYTES + (BIG - in_gap) * BIG_BYTES);
#endif
        shadow_px = malloc_uncached_aligned(64, 64 * 64);
#ifdef R64_FIRST_GAMES
        ci8_pool = malloc_uncached(CI8_TEX * 1024 + CI8_PAL * 512);
        if (!pool || !ci8_pool || !shadow_px) fatal("no memory for the textures");
        for (i = 0; i < CI8_TEX; i++) ci8_tex[i].texels = ci8_pool + i * 1024;
        for (i = 0; i < CI8_PAL; i++) ci8_pal[i].palette = (uint64_t *)(ci8_pool + CI8_TEX * 1024 + i * 512);
        for (i = 0; i < CI8_RECTS; i++) ci8_rtiles[i].next = -1;
        memset(ci8_rfirst, -1, sizeof ci8_rfirst);
#else
        if (!pool || !shadow_px) fatal("no memory for the textures");
#endif
        shadow_surf = surface_make(shadow_px, FMT_I8, 64, 64, 64);
        for (i = 0; i < TILES; i++) {
            tiles[i].texels = i >= TILES - in_gap ? (uint8_t *)UncachedAddr(gap) + (i - (TILES - in_gap)) * BIG_BYTES
                                                  : pool + (i < SMALL ? i * SMALL_BYTES : SMALL * SMALL_BYTES + (i - SMALL) * BIG_BYTES);
            tiles[i].next = -1;
        }
        memset(first, -1, sizeof first);
    }
    rdpq_attach(fb, NULL);
#ifdef R64_FIRST_GAMES
    screen_w = fb->width; screen_h = fb->height;
#else
    screen_w = fb->width * 4 / draw_wide; screen_h = fb->height / draw_most;
    draw_tall = draw_height(fb->buffer);
    scene_turn();
#endif
    if (draw_under) { draw_under(); rdpq_sync_pipe(); rdpq_sync_tile(); rdpq_sync_load(); } /* before the tiles are set up: it may use them */
    if (cleared) window_h = cleared; /* of the last picture: it may have been a lower one than those before */
    cleared = 0;
    if (window_h) set_window(window_h);
    for (i = 0; i < KINDS; i++) {
        rdpq_set_tile((rdpq_tile_t)i, kinds[i].format, 0, kinds[i].pitch, NULL);
        rdpq_set_tile_size((rdpq_tile_t)i, 0, 0, kinds[i].w, kinds[i].h);
    }
    rdpq_set_tile(LOAD_TEXELS, FMT_RGBA16, 0, 0, NULL); /* whatever they are, texels travel in 16-bit pieces */
    rdpq_set_tile(LOAD_PALETTE, FMT_I4, 0x800, 256, NULL);
    rdpq_set_env_color(RGBA32(255, 255, 255, 128)); /* used to double TEX0*SHADE in 2-cycle overbright mode; its alpha, by the filter (combiner) */
    now++;
    mode = -1;
    loaded = 0;
    busy = 0;
    run_turn();
}

void draw_wait(void), draw_flush(void);
/* Video memory changes there: forget the tiles made from it. */
void draw_written(int x, int y, int w, int h)
{
    uint32_t i, y1 = (uint32_t)(y + h);
    if (sh_valid && x < sh_x + 64 && x + w > sh_x && y < sh_y + 64 && y + h > sh_y) sh_valid = 0;
    if (y1 <= highest) return; /* a picture: twice in each one */
#ifdef R64_FIRST_GAMES
    for (i = 0; i < CI8_TEX; i++) {
        Ci8Tex *ct = &ci8_tex[i];
        if (ct->live && x < ct->x1 && x + w > ct->x0 && y < ct->y1 && y + h > ct->y0) ct->live = 0;
    }
    for (i = 0; i < CI8_PAL; i++) {
        Ci8Pal *cp = &ci8_pal[i];
        if (cp->live && y <= cp->py && y + h > cp->py && x < cp->px1 && x + w > cp->px0) cp->live = 0;
    }
    for (i = 0; i < CI8_RECTS; i++) {
        Tile *t = &ci8_rtiles[i];
        if (t->live && ((x < t->x1 && x + w > t->x0 && y < t->y1 && y + h > t->y0) ||
            (y <= t->py && y + h > t->py && x < t->px1 && x + w > t->px0))) {
            t->live = 0;
            if (loaded == t) loaded = 0;
        }
    }
#endif
    for (i = 0; i < TILES; i++) {
        Tile *t = &tiles[i];
        if (!((uint32_t)y < rows[i].y1 && y1 > rows[i].y0) && (uint32_t)(rows[i].py - y) >= (uint32_t)h) continue;
        if (!t->live) continue;
        if ((x < t->x1 && x + w > t->x0 && y < t->y1 && y + h > t->y0) ||
            (kinds[t->kind].depth < 2 && y <= t->py && y + h > t->py && x < t->px1 && x + w > t->px0)) {
            draw_flush(); /* a run loads a palette once: the one that comes now may be another in the same place */
            t->live = 0;
            rows[i].y0 = rows[i].y1 = 0; rows[i].py = 0xFFFF;
            if (loaded == t) loaded = 0;
        }
    }
}

/* The game's pictures are drawn here, never in its video memory. But now and then the game takes one it
 * has shown: it copies it into the next one and draws over the copy, or draws with it as a texture (the
 * whirl into a level: the last picture turning and shrinking into a darkening diamond). Without them,
 * the copy was whatever an older picture had left in that buffer (every second one without the talking
 * heads) and the texture was black. So the last pictures are remembered, with the place of video memory
 * each stands for: a copy from one goes from picture to picture, and a quad textured with one is drawn straight
 * from it (from_picture). Video memory keeps no pictures here (gpu.c): anything else textured with one would
 * be black. Never seen. */
typedef struct { const uint16_t *px; surface_t *surface; int x, y, top, h, stride, tall, keyed; } Shown;
static Shown shown[2];                 /* the newest first */
static surface_t *drawing;
static int here_x = -1, here_y;        /* the corner of the game's drawing area: video memory (here_x, here_y) is (0, top) in the picture; -1: no command yet */

static void picture_done(surface_t *next)
{
    if (drawing && here_x >= 0) {
        shown[1] = shown[0];
        shown[0] = (Shown){ drawing->buffer, drawing, here_x, here_y, top, window_h ? window_h : screen_h - top, drawing->stride / 2, draw_tall, 0 };
        draw_written(here_x, here_y, screen_w, shown[0].h); /* tiles made from it before are stale */
    }
    drawing = next;
    here_x = -1;
}

/* With the game paused, what was on the screen stays in a corner of it: the game does not draw there any more, and each picture has it since
 * before. Our page of options goes over those pictures, and the player may change their size. So before the first thing of ours a clean
 * picture is put aside, and when the page is closed it goes back under each of them (page.c). */
static struct { uint16_t *px; int stride, wide, tall; } clean;
#ifdef R64_FOUR
/* No memory for it: it borrows the scenery's polygons'. Paused, the game draws no scenery, and afterwards they are made again. */
static uint16_t *clean_room(size_t bytes) { if (bytes > SCENE_RECORDS * sizeof(SceneRecord)) return 0; scene_forget(); return (uint16_t *)(void *)scene_hooks.records; }
#define clean_free(px) ((void)0)
#else
#define clean_room(bytes) malloc_uncached_aligned(64, bytes)
#define clean_free(px) free_uncached(px)
#endif
void draw_let_go(void) { if (clean.px) { draw_wait(); clean_free(clean.px); clean.px = 0; } }
/* 0: there is none. */
int draw_back(void)
{
    surface_t s;
    if (!clean.px) return 0;
    s = surface_make(clean.px, FMT_RGBA16, (uint16_t)clean.stride, (uint16_t)(screen_h * clean.tall), (uint16_t)(clean.stride * 2));
    if (clean.tall == draw_tall && clean.wide == draw_wide) rdpq_set_mode_copy(false); else rdpq_set_mode_standard(); /* copying cannot stretch */
    rdpq_tex_blit(&s, 0, 0, &(rdpq_blitparms_t){ .scale_x = (float)draw_wide / (float)clean.wide, .scale_y = (float)draw_tall / (float)clean.tall });
    return 1;
}
/* The picture as it is now, all but what is ours. It stays as it is when the player changes the size: there may be no room for another. Without the
 * memory for a big one, in the 512 by 240 of the original; without that either, black. */
void draw_keep(void)
{
    const uint16_t *from = drawing->buffer;
    int x, y, wide = draw_wide, tall = draw_tall;
    if (clean.px) return;
    draw_wait();
    clean.px = clean_room((size_t)(drawing->stride * screen_h * tall));
    if (!clean.px && (wide > 4 || tall > 1)) { wide = 4; tall = 1; clean.px = clean_room((size_t)(screen_w * screen_h * 2)); }
    clean.wide = wide; clean.tall = tall; clean.stride = wide == draw_wide && tall == draw_tall ? drawing->stride / 2 : screen_w;
    if (!clean.px) return;
    if (wide == draw_wide && tall == draw_tall) { memcpy(clean.px, from, (size_t)(drawing->stride * screen_h * tall)); return; }
    for (y = 0; y < screen_h; y++, from += draw_tall * drawing->stride / 2) for (x = 0; x < screen_w; x++) clean.px[y * screen_w + x] = from[x * draw_wide / 4];
}

/* The newest picture, other than the one being drawn, that covers that place of video memory (x0, y0 included, x1, y1 not), or 0. */
static const Shown *shown_at(int x0, int y0, int x1, int y1)
{
    int i;
    for (i = 0; i < 2; i++) {
        const Shown *p = &shown[i];
        if (p->px && p->px != drawing->buffer && x0 < p->x + screen_w && x1 > p->x && y0 < p->y + p->h && y1 > p->y) return p;
    }
    return 0;
}

/* A copy inside video memory, into the picture being drawn: from a picture, picture to picture.
 * ponytail: from anywhere else (a texture onto the picture) it is not drawn. */
static __attribute__((noinline)) void copy_into(const uint32_t *f, int clip_x, int clip_y)
{
    int sx = (int)(f[1] & 0x3FF), sy = (int)(f[1] >> 16 & 0x1FF), dx = (int)(f[2] & 0x3FF) - clip_x, dy = (int)(f[2] >> 16 & 0x1FF) - clip_y + top;
    int w = (int)(((f[3] - 1) & 0x3FF) + 1), h = (int)((((f[3] >> 16) - 1) & 0x1FF) + 1), y;
    const Shown *p = shown_at(sx, sy, sx + w, sy + h);
    uint16_t *to = drawing->buffer;
    if (!p) return;
    sx -= p->x; sy += p->top - p->y; /* now places in the two pictures */
    if (sx < 0) { w += sx; dx -= sx; sx = 0; }
    if (dx < 0) { w += dx; sx -= dx; dx = 0; }
    if (sy < p->top) { h -= p->top - sy; dy += p->top - sy; sy = p->top; }
    if (dy < top) { h -= top - dy; sy += top - dy; dy = top; }
    if (sx + w > screen_w) w = screen_w - sx;
    if (dx + w > screen_w) w = screen_w - dx;
    if (sy + h > p->top + p->h) h = p->top + p->h - sy;
    if (dy + h > (window_h ? top + window_h : screen_h)) h = (window_h ? top + window_h : screen_h) - dy;
    if (w <= 0 || h <= 0) return;
    draw_wait(); /* whatever was sent before goes under it */
    sx = sx * draw_wide / 4; dx = dx * draw_wide / 4; w = w * draw_wide / 4; dy *= draw_tall; h *= draw_tall;
    for (y = 0; y < h; y++) memcpy(to + (dy + y) * (drawing->stride / 2) + dx, p->px + (sy * p->tall + y * p->tall / draw_tall) * p->stride + sx, (size_t)w * 2);
}

static int sx11(uint32_t v) { return ((int)(v & 0x7FF) ^ 0x400) - 0x400; }

/* A light with a "pale" (see pixel) over this is a grey one, whose texels were each rounded to five bits its own way. */
enum { GREYS = 240, DIM_GREYS = 224 }; /* dim ones are rounded more: of 9 parts of 31, one less is 226 (light_of) */
#ifdef LIGHT_LAYER
extern int lights; /* page.c */
#include "light_ramp.h"
#else
enum { ramp = 0, layer_on = 0, RAMP_KEY = 0 };
#define layer_end() ((void)0)
#endif
/* A pixel of the original (5 bits each of red, green, blue from the low end) as this hardware wants it. All zeros is see-through.
 * dark 1: for a primitive that adds to the picture, a black texel changes nothing: leave it out.
 * dark 2: for one that takes from the picture, what matters is how much: the texel becomes
 * black with that much alpha (the palette is then read as intensity and alpha, 8 bits each).
 * dark 3: for one that adds, the same amount, and in place of the black how much nearer to white
 * the texel is than the light's colour (pale: how near that one is); 4: twice the amount. */
#ifdef R64_FIRST_GAMES
enum { MANY = 5, MANY_ALPHA = 208 };
#endif
static uint16_t pixel(uint32_t p, int dark, uint32_t pale)
{
#ifdef R64_FIRST_GAMES
    if (dark == MANY) { if (!(p & 0x8000) || ((p & 31) < 4 && (p >> 5 & 31) < 4 && (p >> 10 & 31) < 4)) return 0; dark = 1; }
#endif
    if (!p || (dark && !(p & 0x7FFF))) return 0;
    if (dark >= 2) {
        uint32_t r = p & 31, g = (p >> 5) & 31, b = (p >> 10) & 31, m = r > g ? (r > b ? r : b) : (g > b ? g : b), white = 0;
        if (dark > 2) {
            uint32_t l = r < g ? (r < b ? r : b) : (g < b ? g : b);
            l = l * 255 / m;
            white = l > pale ? (l - pale) * 255 / (255 - pale) : 0;
            if (pale > GREYS) white = 0; /* greys, each rounded to five bits its own way: the corners' colour, or a red light through them is white */
        }
        m = m << 3 | m >> 2;
        if (dark == 4) m = m > 127 ? 255 : m * 2;
        return (uint16_t)(white << 8 | m);
    }
    return (uint16_t)((p << 11 & 0xF800) | (p << 1 & 0x7C0) | (p >> 9 & 0x3E) | 1);
}

/* Fills a tile from video memory. Memory outside the cache is slow to write whatever the size
 * of the piece: always eight bytes at a time. */
typedef uint64_t __attribute__((may_alias)) Eight;
/* A row of a page, to read w texels of it from cu on (they go round the page: see gpu_part, r64.h). */
static inline const uint16_t *texel_row(int tx, int y, int depth, int cu, int w)
{
    if (cu + w > 256) cu = 0, w = 256;
    return gpu_part(0, y, tx + (cu >> (2 - depth)), w >> (2 - depth));
}
#ifndef R64_FIRST_GAMES
static int may_be_picture; /* scene_make: see light_of */
#endif
static int allow_mixed; /* command() can draw two passes (solid texels, then marked ones) */
#ifdef R64_FIRST_GAMES
#define MIXED(dark) (dark)
#define HAS(has) 0 /* by the palette, as their pictures were compared */
#else
#define MIXED(dark) ((dark) || bl) /* half and half too (dark 0): a gun's sights, solid lines over a clear glass */
#define HAS(has) ((has) >= 0)
#endif
/* Which texels the piece has: 1 (bit 0) if more are solid than marked as see-through; 2 (bit 1) if both are common; -1: nothing but holes. dark: it adds or takes, and then a marked one that is black does nothing: no more than a hole. */
static __attribute__((noinline)) int texels_of(const Tile *t, const uint16_t *colours, int dark)
{
#ifdef ONE_PASS /* test_draw.c: its textures are noise, and all of them would be */
    return -1;
#endif
    const int depth = kinds[t->kind].depth, w = kinds[t->kind].w, h = kinds[t->kind].h;
    const int tx = (int)(t->page & 15) * 64, ty = (int)(t->page >> 4 & 1) * 256, cu = (int)(t->patch & 255), cv = (int)(t->patch >> 8 & 255), s = (int)(t->patch >> 16 & 15), cx = t->px0;
    /* Sample 8x8 texels from cached guest VRAM to check if both kinds are common (>= ~10%). */
    int du = w >> 3, dv = h >> 3, solid_px = 0, mark_px = 0, i, j;
    for (j = 0; j < h; j += dv) {
        const uint16_t *row = texel_row(tx, ty + ((cv + (j << s)) & 255), depth, cu, w << s);
        for (i = 0; i < w; i += du) {
            int u = (cu + (i << s)) & 255;
            uint32_t idx = depth == 0 ? ((row[(tx + u / 4) & (VW - 1)] >> ((u & 3) * 4)) & 15)
                                      : ((row[(tx + u / 2) & (VW - 1)] >> ((u & 1) * 8)) & 255);
            uint32_t c = colours[(cx + idx) & (VW - 1)];
            if (c & 0x8000) mark_px += !dark || c & 0x7FFF; else if (c) solid_px++;
        }
    }
    return solid_px + mark_px ? (solid_px > mark_px) | (solid_px >= 6 && mark_px >= 6) << 1 : -1;
}

#ifndef R64_FIRST_GAMES
/* The average of the texels at the rim of a cut-out shape, as the hardware wants it: in one row of each four, those with a see-through one beside them. If there are none, of the palette. */
static __attribute__((noinline, optimize("Os"))) uint32_t rim_of(const Tile *t, const uint16_t *colours, int holes)
{
    const int depth = kinds[t->kind].depth, w = kinds[t->kind].w, h = kinds[t->kind].h;
    const int tx = (int)(t->page & 15) * 64, ty = (int)(t->page >> 4 & 1) * 256, cu = (int)(t->patch & 255), cv = (int)(t->patch >> 8 & 255), s = (int)(t->patch >> 16 & 15), cx = t->px0;
    uint32_t r = 0, g = 0, b = 0, n = 0;
    int i, j;
    /* Most rows are all hole or all solid for a good while: with one see-through colour, 16 or 8 texels are looked at together, and one by one only where there are both. */
    const uint64_t each = depth ? 0x0101010101010101 : 0x1111111111111111;
    const int many = depth ? 8 : 16, together = holes == 1 && s == 0 && cu + w <= 256 && tx + ((cu + w) >> (2 - depth)) <= VW;
    uint64_t hole = 0;
    if (together) { for (i = 0; colours[(cx + i) & (VW - 1)]; i++) {} hole = each * (unsigned)i; }
    for (j = 1; holes && j < h; j += 4) {
        const uint16_t *row = texel_row(tx, ty + ((cv + (j << s)) & 255), depth, cu, w << s);
        const Eight *eight = (const Eight *)(const void *)(row + tx + (cu >> (2 - depth)));
        uint32_t was = 1, c;
        for (i = 0; i < w; i++, was = c) {
            if (together && !(i & (many - 1))) {
                const uint64_t x = eight[i / many] ^ hole;
                if (!i) was = x != 0;
                if (!x ? !was : was && !((x - each) & ~x & each * (depth ? 128 : 8))) i += many - 1; /* all as the one before: the last of them says what was */
            }
            {
                const int u = (cu + (i << s)) & 255;
                c = depth == 0 ? ((row[(tx + u / 4) & (VW - 1)] >> ((u & 3) * 4)) & 15) : ((row[(tx + u / 2) & (VW - 1)] >> ((u & 1) * 8)) & 255);
                c = colours[(cx + c) & (VW - 1)];
            }
            if (i && !c != !was) { const uint32_t e = c | was; r += e & 31; g += e >> 5 & 31; b += e >> 10 & 31; n++; }
        }
    }
    if (!n) for (i = 0; i < (depth ? 256 : 16); i++) { /* no rim in those rows: the palette's */
        const uint32_t e = colours[(cx + i) & (VW - 1)];
        r += e & 31; g += e >> 5 & 31; b += e >> 10 & 31; n += e != 0;
    }
    return n ? (r / n) << 11 | (g / n) << 6 | (b / n) << 1 : 0;
}
#endif
/* Whether a tile is solid (t->solid: 0 no, 1 yes, 2 both, drawn in two goes), and how its texels are to be made (dark, see pixel). */
static __attribute__((noinline, optimize("Os"))) int solid_or_light(Tile *t, const uint16_t *colours, int dark, int solid_only, int plain, int marked)
{
    /* The palette cannot say it when it is shared: that of a propeller's glow has more solid colours than marked ones, and none of them in the glow, which came out as a black disc. */
    const int has = !solid_only && (dark || bl) && plain && marked ? texels_of(t, colours, HAS(0) ? dark : 0) : -1;
    t->solid = solid_only ? 1 : HAS(has) ? has & 1 : plain > marked;
#ifdef LIGHT_LAYER
    if (dark == RAMP) t->solid = has > 0 || (has < 0 && plain > marked); /* then it is not only light */
#endif
    if (allow_mixed && MIXED(dark) && has > 1) t->solid = 2; /* two-pass: solid twin first, then marked texels blended here */
    if (t->solid == 1 && dark) { dark = 1; t->twice = t->pale = 0; } /* it will be drawn in its own colours */
    return dark;
}
#ifndef R64_FIRST_GAMES
static int lifting; /* object_texture: see lifted */
/* The game's colours pass 128, which means "as the texture is", up to twice as bright; the hardware multiplies by one at most. It can go twice as far in two cycles a
 * dot, and the scenery does, but nearly all the objects have such a colour somewhere. Most of their textures are dark, though: so their palette is made as bright as it can
 * be and the corners' colours are made darker by as much (painted), and then there is room over 128 for nothing. */
static uint8_t lifts[32]; /* each of the 32 steps, lifted */
static void lifting_by(Tile *t, uint32_t most)
{
    uint32_t k;
    t->lift = (uint8_t)(most < 16 ? 64 : (most * 128 + 30) / 31);
    for (k = 0; k < 32; k++) { const uint32_t v = (k * 128 + t->lift / 2) / t->lift; lifts[k] = (uint8_t)(v > 31 ? 31 : v); }
}
static inline uint32_t lifted(uint32_t c)
{
    const uint32_t out = (c & 0x8000) | (uint32_t)lifts[c >> 10 & 31] << 10 | (uint32_t)lifts[c >> 5 & 31] << 5 | lifts[c & 31];
    return c ? out ? out : 1 : 0;
}
#endif
static void convert(Tile *t, int tx, int ty, int cu, int cv, int s, int cx, int cy, int dark)
{
    int depth = kinds[t->kind].depth, w = kinds[t->kind].w, h = kinds[t->kind].h, i, j, n = depth ? 256 : 16, marked = 0, plain = 0;
    const uint16_t *colours = depth < 2 ? gpu_part(1, cy, cx, n) : 0;
    int solid_only = dark < 0;
    uint32_t br = 0, bg = 0, bb = 0, clear = 0; /* clear: what a see-through texel is under its nothing */
    uint64_t *out = (uint64_t *)t->texels, v = 0;

    if (solid_only) dark = 0;
    if (depth < 2) {
        for (i = 0; i < n; i++) {
            uint32_t c = colours[(cx + i) & (VW - 1)];
            if (c & 0x8000) marked++; else if (c) plain++;
            if ((c & 31) > br) br = c & 31;
            if ((c >> 5 & 31) > bg) bg = c >> 5 & 31;
            if ((c >> 10 & 31) > bb) bb = c >> 10 & 31;
        }
        dark = solid_or_light(t, colours, dark, solid_only, plain, marked);
#ifndef R64_FIRST_GAMES
        if (marked + plain && (t->solid == 1 || dark < 2)) { /* the average of the others: with the filter, the rim of a cut-out shape takes from it, and black would be a dark line */
            clear = rim_of(t, colours, n - marked - plain); /* of those at the rim: a dark outline stays dark */
        }
#endif
#ifndef R64_FIRST_GAMES
        const uint32_t most = lifting && !solid_only && dark < 2 && (!bl || t->solid == 1) ? br > bg ? br > bb ? br : bb : bg > bb ? bg : bb : 31;
        if (most < 30) lifting_by(t, most);
        if (most < 30 && clear) clear = pixel(lifted((clear >> 11 & 31) | (clear >> 1 & 0x3E0) | (clear << 9 & 0x7C00)), 0, 0) & ~1u;
#endif
        for (i = 0; i < n; i++) {
            uint32_t c = colours[(cx + i) & (VW - 1)];
            uint16_t px;
#ifndef R64_FIRST_GAMES
            if (most < 30) c = lifted(c);
#endif
            if (solid_only && (c & 0x8000)) px = 0;
            else if (t->solid == 2 && !(c & 0x8000)) px = 0;
#ifdef LIGHT_LAYER
            else if (dark == RAMP) px = ramp_pixel(c, t);
#endif
            else if (dark < 2) px = !c || (dark && !(c & 0x7FFF)) ? 0 : (uint16_t)((c << 11 & 0xF800) | (c << 1 & 0x7C0) | (c >> 9 & 0x3E) | 1); /* pixel, here: most of them */
            else px = pixel(c, dark, t->pale);
            v = v << 16 | (px ? px : clear);
            if ((i & 3) == 3) t->palette[i >> 2] = v;
        }
    } else t->solid = 0;

#ifdef TEXTURE_CART
    if (s == 0 && depth < 2 && cu + w <= 256 && tx + ((cu + w) >> (2 - depth)) <= VW && ty + cv >= 256 && cv + h <= 256) { /* nearly all of them: as they come, but at 4 bits each byte's low half is the first */
        const int across = w >> (5 - depth);
        if (depth) gpu_raw(out, tx + (cu >> 1), ty + cv, across, h);
        else {
            static uint64_t some[32]; /* (the texture's memory is slow to read: 16 rows at a time) */
            for (j = 0; j < h; j += 16 / across) {
                gpu_raw(some, tx + (cu >> 2), ty + cv + j, across, 16 / across);
                for (i = 0; i < 32; i++) { v = some[i]; *out++ = (v & 0x0F0F0F0F0F0F0F0F) << 4 | (v >> 4 & 0x0F0F0F0F0F0F0F0F); }
            }
        }
    } else
#endif
    for (j = 0; j < h; j++) {
        const uint16_t *row = texel_row(tx, ty + ((cv + (j << s)) & 255), depth, cu, w << s);
#ifndef TEXTURE_CART /* (there only the few from the upper half come here) */
        if (s == 0 && depth < 2 && cu + w <= 256 && tx + ((cu + w) >> (2 - depth)) <= VW) { /* the usual case: 16 or 8 texels at a time */
            const Eight *src = (const Eight *)(row + tx + (cu >> (2 - depth)));
            for (i = w >> (4 - depth); i; i--) {
                v = *src++; /* of every 16 bits the low byte comes first; at 4 bits, so does each byte's low half */
                if (depth == 0) v = (v & 0x0F0F0F0F0F0F0F0F) << 4 | (v >> 4 & 0x0F0F0F0F0F0F0F0F);
                *out++ = (v & 0x00FF00FF00FF00FF) << 8 | (v >> 8 & 0x00FF00FF00FF00FF);
            }
            continue;
        }
#endif
        for (i = 0; i < w; i++) {
            int u = (cu + (i << s)) & 255;
            if (depth == 0) v = v << 4 | ((row[(tx + u / 4) & (VW - 1)] >> ((u & 3) * 4)) & 15);
            else if (depth == 1) v = v << 8 | ((row[(tx + u / 2) & (VW - 1)] >> ((u & 1) * 8)) & 255);
            else {
                uint32_t c = row[(tx + u) & (VW - 1)];
                if (c & 0x8000) marked++; else if (c) plain++;
                if ((c & 31) > br) br = c & 31;
                if ((c >> 5 & 31) > bg) bg = c >> 5 & 31;
                if ((c >> 10 & 31) > bb) bb = c >> 10 & 31;
#ifdef LIGHT_LAYER
                if (dark == RAMP) v = v << 16 | ramp_pixel(c, t); else
#endif
                v = v << 16 | pixel(c, dark, t->pale);
            }
            if (((i + 1) << (2 + depth) & 63) == 0) *out++ = v;
        }
    }
    if (t->kind == 2) t->solid = plain > marked; /* as with a palette (a picture of the game's taken as a texture has no marks) */
    t->bright[0] = (uint8_t)(br << 3 | br >> 2);
    t->bright[1] = (uint8_t)(bg << 3 | bg >> 2);
    t->bright[2] = (uint8_t)(bb << 3 | bb >> 2);
}

/* What light a texture gives: a tile for a primitive that adds keeps only how much each texel
 * adds and how whitish it is (there is no room for a colour besides), so the colour is the
 * average of the texels the primitive uses; not of the whole tile, where a neighbour's may be.
 * If they are all dim, the amounts are kept doubled: then a corner's colour can brighten them
 * up to twice, as the original does, where otherwise it stops at "as it is".
 * ponytail: the first primitive to need the tile decides, and 64 or so texels of it are looked at. */
#ifndef R64_FIRST_GAMES
__attribute__((optimize("Os"))) /* once for each new tile; its place among the others is small (code_*.ld) */
#endif
static __attribute__((noinline)) void light_of(Tile *t, int depth, int tx, int ty, int cx, int cy, int u0, int v0, int u1, int v1)
{
    uint32_t sum[3] = { 0, 0, 0 }, most = 0, brightest = 0;
#ifdef LIGHT_LAYER
    uint16_t seen[81];
    int n = 0;
#endif
#ifndef R64_FIRST_GAMES
    uint32_t weakest = 31;
#endif
    uint32_t each = 0, strongest; /* the strongest channel of every texel: with a single hue it is always the same one */
    int u, v, i, du = ((u1 - u0) >> 3) + 1, dv = ((v1 - v0) >> 3) + 1;
    const uint16_t *colours = depth < 2 ? gpu_part(1, cy, cx, depth ? 256 : 16) : 0;
    for (v = v0; v <= v1; v += dv) for (u = u0; u <= u1; u += du) {
        uint32_t c = gpu_part(0, ty + v, tx + (u0 >> (2 - depth)), ((u1 - u0) >> (2 - depth)) + 2)[(tx + (u >> (2 - depth))) & (VW - 1)];
        if (depth == 0) c = colours[(cx + ((c >> ((u & 3) * 4)) & 15)) & (VW - 1)];
        else if (depth == 1) c = colours[(cx + ((c >> ((u & 1) * 8)) & 255)) & (VW - 1)];
#ifdef R64_FIRST_GAMES
        if (!(c & 0x8000)) continue; /* this one does not add */
#else
        if (!(c & 0x8000)) { weakest = 0; continue; } /* the same */
#endif
#ifdef LIGHT_LAYER
        if (n < 81) seen[n++] = (uint16_t)c;
#endif
        strongest = c & 31;
        if ((c >> 5 & 31) > strongest) strongest = c >> 5 & 31;
        if ((c >> 10 & 31) > strongest) strongest = c >> 10 & 31;
        each += strongest;
#ifndef R64_FIRST_GAMES
        if (strongest < weakest) weakest = strongest;
#endif
        for (i = 0; i < 3; i++) {
            uint32_t k = (c >> (5 * i)) & 31;
            sum[i] += k;
            if (k > brightest) brightest = k;
        }
    }
    for (i = 0; i < 3; i++) if (sum[i] > most) most = sum[i];
    for (i = 0; i < 3; i++) t->hue[i] = (uint8_t)(most ? sum[i] * 255 / most : 255);
    t->pale = t->hue[0] < t->hue[1] ? t->hue[0] : t->hue[1];
    if (t->hue[2] < t->pale) t->pale = t->hue[2];
    t->twice = brightest <= 16;
#ifndef R64_FIRST_GAMES
    if (t->twice && t->pale > DIM_GREYS) t->pale = 255; /* a grey */
#endif
#ifdef LIGHT_LAYER
    if (ramp) ramp_of(t, seen, n, depth ? 0 : colours + (cx & (VW - 1)), 16);
#endif
#ifdef R64_FIRST_GAMES
    /* Several hues have no colour in common to give to the corners. As the blender wants a texel's amount or its colour, not both,
     * the colour is chosen: nearly solid (MANY_ALPHA), without its darkest texels, which would add next to nothing. */
    if (most * 4 < each * 3) { t->many = 1; t->twice = 0; }
#else
#ifndef ONE_PASS
    /* The same, for a picture (a far building that comes little by little, light over what has just been darkened). A light has dark at its rim, and would take from what is
     * behind: so only if no texel is dark or a hole, and only the scenery (scene_make) asks for it. */
    if (may_be_picture && most * 16 < each * 15 && weakest > 2) { t->many = 1; t->twice = 0; t->hue[0] = t->hue[1] = t->hue[2] = 255; }
#endif
#endif
}

/* Wait until everything sent so far is drawn. Not rspq_wait: it wakes the second processor once, and a wake-up that comes
 * just as that one goes to sleep is lost (the library knows, and tries twice; in ares both can be). Here: until it is done. */
void draw_wait(void)
{
    rspq_syncpoint_t s;
    draw_flush();
    rdpq_fence();
    s = rspq_syncpoint_new();
    do rspq_flush(); while (!rspq_syncpoint_check(s));
}

/* A place for a new tile, small or big. The hardware runs behind the processor, so a tile of
 * this picture or the last may not have been read yet, and writing over it would put the new
 * texture where the old one belongs (a stretch of stone wall once came out as grass). So: one, taken by
 * chance, that has not been needed since. Not in turns: a moving texture asks for its pictures in turns too, and with a
 * few tiles more than places each was given away just before it was wanted again, all of them, always: some 14 made
 * again every second picture (docs/06, "The heaviest moments"). If there is none, a small tile goes in a big place (texels first
 * and palette after them, as in its own), and if there is none there either: wait until everything sent has been drawn,
 * and take those of the last picture that this one has not asked for. After a wait any would do, but the
 * ones already asked for in this picture are needed in the next one too: with them given away as well, a level that uses
 * 166 small tiles a picture made nearly all of them again in each, and waited in each, and never got out of it. */
#ifndef R64_FOUR
static __attribute__((noinline)) int next_free(int small, uint32_t before)
{
    static uint32_t chance = 1; /* always the same series: a run can be repeated */
    int from = small ? 0 : SMALL, to = small ? SMALL : TILES, n, i;
    chance = chance * 1664525 + 1013904223;
    i = from + (int)((chance >> 16) * (uint32_t)(to - from) >> 16);
    for (n = to - from; n; n--) {
        if (tiles[i].used < before) return i;
        if (++i == to) i = from;
    }
    return -1;
}
#endif
static void let_go(int i) /* what is in that place is not a tile any more */
{
    int16_t *p = &first[tiles[i].hash];
    while (*p >= 0 && *p != i) p = &tiles[*p].next;
    if (*p >= 0) *p = tiles[i].next;
    if (loaded == &tiles[i]) loaded = 0;
    tiles[i].turn++;
}
#ifdef R64_FOUR
static int16_t holder[UNITS];     /* whose each unit is: its number, plus one; 0: nobody's */
static uint16_t unit_at[TILES];      /* where a tile's begin */
static uint8_t unit_n[TILES];        /* and how many; 0: that number is free */
static int units_free = UNITS;       /* how many are nobody's */
static int whose(int u) { return holder[u] - 1; }
/* Those that had to go although they were in use: a polygon made ready before may still ask for one (prepared), and then it is made again.
 * Only for the next pictures: a tile's turn is said in five bits, and comes round. */
enum { GONE = 32 };
static struct { uint32_t page, patch, used; uint16_t what; } gone[GONE];
static unsigned gone_n;
static void empty(int i)             /* a tile gives up its units and its number */
{
    int k;
    if (tiles[i].live && tiles[i].used + 1 >= now) {
        gone[gone_n % GONE].page = tiles[i].page; gone[gone_n % GONE].patch = tiles[i].patch; gone[gone_n % GONE].used = tiles[i].used;
        gone[gone_n++ % GONE].what = (uint16_t)(i | (tiles[i].turn & 31) << 9);
    }
    if (tiles[i].live) { tiles[i].live = 0; rows[i].y0 = rows[i].y1 = 0; rows[i].py = 0xFFFF; }
    let_go(i);
    tiles[i].next = -1; tiles[i].used = 0;
    for (k = 0; k < unit_n[i]; k++) holder[unit_at[i] + k] = 0;
    units_free += unit_n[i];
    unit_n[i] = 0;
}
/* n units in a row for a tile, none wanted since `before`; -1: there are not. First those that are nobody's, for a small tile from one
 * end and for the others from the other, or the small ones would end up scattered and leave no four in a row. Then those of tiles that
 * nobody has asked for in a while, RESTED pictures; by chance among them (see above). Without this many went that were asked for
 * every second or third picture: 180 made again a second in one level, now 60. Then a tile as big or bigger that is only not in use
 * now; then whatever lies together. What was looked for in vain is not looked for again in the same picture: a tile only becomes more
 * recent, so there will be none later either (in a second that made 178 tiles, looking for places took 54 ms). */
enum { RESTED = 8 };
static __attribute__((noinline)) int find(int n, uint32_t before)
{
    static uint32_t chance = 1;
    static uint32_t no_rested[8], no_idle[8]; /* by n: the `before` for which there was none */
    int u, i, k, run;
    if (before > now) goto any;
    if (units_free < n) {}
    else if (n == 1) { for (u = 0; u < UNITS; u++) if (whose(u) < 0) return u; }
    else for (u = UNITS - 1, run = 0; u >= 0; u--) if (whose(u) >= 0) run = 0; else if (++run == n) return u;
    chance = chance * 1664525 + 1013904223;
    if (no_rested[n] == before) goto idle;
    i = (int)((chance >> 16) * (uint32_t)TILES >> 16);
    for (k = TILES; k; k--) { if (unit_n[i] == n && tiles[i].used + RESTED < before) return unit_at[i]; if (++i == TILES) i = 0; }
    for (u = UNITS - 1, run = 0; u >= 0; u--) if ((i = whose(u)) >= 0 && tiles[i].used + RESTED >= before) run = 0; else if (++run == n) return u;
    no_rested[n] = before;
idle:
    if (no_idle[n] == before) goto any;
    i = (int)((chance >> 16) * (uint32_t)TILES >> 16);
    for (run = 0, k = TILES; k; k--) {
        if (unit_n[i] >= n && tiles[i].used < before) {
            if (unit_n[i] == n) return unit_at[i];
            run = i + 1; /* bigger than it need be: if there is no other */
        }
        if (++i == TILES) i = 0;
    }
    if (run) return unit_at[run - 1];
    no_idle[n] = before;
any:
    {   /* when those of this same picture go too, each time the ones after the last: always the same few would come round to the same turn (five bits, see gone) */
        static int from;
        for (k = before > now ? from : UNITS - 1; ; k = UNITS - 1) {
            for (u = k, run = 0; u >= 0; u--) if ((i = whose(u)) >= 0 && tiles[i].used >= before) run = 0; else if (++run == n) { from = u - 1; return u; }
            if (k == UNITS - 1) return -1;
        }
    }
}
#ifdef LOG_TILES /* -DLOG_TILES: how often, each 60 frames, a place was waited for, and how often there was none even so (main.c) */
unsigned tiles_waited[2];
#define COUNTED(k) do { tiles_waited[k]++; if (k) debugf("no place, frame %lu\n", hw_frames); } while (0)
#define AGAIN() tiles_again++
unsigned tiles_again;
#define DROPPED(what) debugf("no texture, frame %lu, tile %lu\n", hw_frames, (unsigned long)((what) & 511))
#else
#define COUNTED(k) (void)0
#define DROPPED(what) (void)0
#define AGAIN() (void)0
#endif
static Tile *place(int kind)
{
    static uint32_t waited; /* the last picture in which everything sent before was waited for */
    int n = units_of[kind], u = find(n, waited == now ? now : now - 1), i, k;
    Tile *t;
    if (u < 0 && waited != now) { draw_wait(); waited = now; u = find(n, now); COUNTED(0); }
    if (u < 0) { draw_wait(); loaded = 0; u = find(n, now + 1); COUNTED(1); } /* there are not n together: those of this picture too, all that has been sent is drawn. But for what is sure to be drawn yet (now + 1) */
    while (u < 0) { draw_wait(); now += 2; loaded = 0; u = find(n, now - 1); COUNTED(1); } /* one picture needs more than there are: any */
    for (k = 0; k < n; k++) if ((i = whose(u + k)) >= 0) empty(i);
    for (i = 0; i < TILES && unit_n[i]; i++) {}
    if (i == TILES) { /* no number: that of one at rest, and there is always one: no scene has as many as TILES. By chance too (see above) */
        static uint32_t chance = 1;
        chance = chance * 1664525 + 1013904223;
        i = (int)((chance >> 16) * (uint32_t)TILES >> 16);
        for (k = TILES - 1; k && tiles[i].used >= now - 1; k--) if (++i == TILES) i = 0;
        empty(i);
    }
    unit_at[i] = (uint16_t)u; unit_n[i] = (uint8_t)n;
    for (k = 0; k < n; k++) holder[u + k] = (int16_t)(i + 1);
    units_free -= n;
    t = &tiles[i];
    t->texels = pool + u * SMALL_BYTES;
    t->palette = (uint64_t *)(t->texels + kinds[kind].bytes);
    return t;
}
#else
static Tile *place(int kind)
{
    static uint32_t waited; /* the last picture in which everything sent before was waited for */
    int small = kind == 3, i = next_free(small, waited == now ? now : now - 1);
    Tile *t;
    if (i < 0 && small) i = next_free(0, now - 1);
    if (i < 0 && waited != now) { draw_wait(); waited = now; i = next_free(small, now); }
    while (i < 0) { draw_wait(); now += 2; loaded = 0; i = next_free(small, now - 1); } /* one picture needs more than there are: any (loaded: tile_for hands that one out without marking it) */
    t = &tiles[i];
    let_go(i);
    t->palette = (uint64_t *)(t->texels + (small ? SMALL_TEXELS : BIG_TEXELS));
    return t;
}
#endif

static void live(Tile *t) /* its texels have just been made */
{
    int i = (int)(t - tiles);
    t->live = 1;
    rows[i].y0 = t->y0; rows[i].y1 = t->y1; rows[i].py = kinds[t->kind].depth < 2 ? t->py : 0xFFFF;
    if (t->y0 < highest) highest = t->y0;
    if (rows[i].py < highest) highest = rows[i].py;
}

#ifdef R64_FIRST_GAMES
static int ci8_alive(const Tile *t)
{
    return ci8_tex[t->ci8_t].live && ci8_tex[t->ci8_t].gen == t->ci8_tg &&
           ci8_pal[t->ci8_p].live && ci8_pal[t->ci8_p].gen == t->ci8_pg;
}

static void ci8_fill_tex(Ci8Tex *ct, int tx, int ty, int cu, int cv)
{
    uint64_t *out = (uint64_t *)ct->texels, v = 0;
    int i, j;
    for (j = 0; j < 32; j++) {
        const uint16_t *row = gpu_row(ty + ((cv + j) & 255));
        if (cu + 32 <= 256 && tx + ((cu + 32) >> 1) <= VW) {
            const Eight *src = (const Eight *)(row + tx + (cu >> 1));
            for (i = 4; i; i--) {
                v = *src++;
                *out++ = (v & 0x00FF00FF00FF00FF) << 8 | (v >> 8 & 0x00FF00FF00FF00FF);
            }
            continue;
        }
        for (i = 0; i < 32; i++) {
            int u = (cu + i) & 255;
            v = v << 8 | ((row[(tx + u / 2) & (VW - 1)] >> ((u & 1) * 8)) & 255);
            if ((i & 7) == 7) *out++ = v;
        }
    }
}

static void ci8_fill_pal(Ci8Pal *cp, int cx, int cy, int dark)
{
    const uint16_t *colours = gpu_row(cy);
    int i, marked = 0, plain = 0;
    uint64_t v = 0;
    for (i = 0; i < 256; i++) {
        uint32_t c = colours[(cx + i) & (VW - 1)];
        if (c & 0x8000) marked++; else if (c) plain++;
    }
    cp->solid = plain > marked;
    if (cp->solid && dark) dark = 1;
    for (i = 0; i < 256; i++) {
        v = v << 16 | pixel(colours[(cx + i) & (VW - 1)], dark, 0);
        if ((i & 3) == 3) cp->palette[i >> 2] = v;
    }
}

static void ci8_attach(Tile *t, int tx, int ty, int cu, int cv, int cx, int cy, int dark)
{
    static int thand, phand;
    uint32_t tkey = ((t->page & 0x19F) | (uint32_t)cu << 9 | (uint32_t)cv << 17);
    uint32_t pkey = ((t->page >> 9 & 0xFFFF) | (uint32_t)dark << 16);
    int i, n;
    Ci8Tex *ct = 0;
    Ci8Pal *cp = 0;
    for (i = 0; i < CI8_TEX; i++) {
        if (ci8_tex[i].live && ci8_tex[i].key == tkey) { ct = &ci8_tex[i]; break; }
    }
    if (!ct) {
        for (n = CI8_TEX; ; ) {
            Ci8Tex *c = &ci8_tex[thand];
            if (++thand == CI8_TEX) thand = 0;
            if (c->used + 1 < now) { ct = c; break; }
            if (--n == 0) { draw_wait(); now += 2; n = CI8_TEX; }
        }
        ct->key = tkey; ct->gen++; ct->live = 1;
        ct->x0 = t->x0; ct->y0 = t->y0; ct->x1 = t->x1; ct->y1 = t->y1;
        ci8_fill_tex(ct, tx, ty, cu, cv);
    }
    ct->used = now;
    for (i = 0; i < CI8_PAL; i++) {
        if (ci8_pal[i].live && ci8_pal[i].key == pkey) { cp = &ci8_pal[i]; break; }
    }
    if (!cp) {
        for (n = CI8_PAL; ; ) {
            Ci8Pal *c = &ci8_pal[phand];
            if (++phand == CI8_PAL) phand = 0;
            if (c->used + 1 < now) { cp = c; break; }
            if (--n == 0) { draw_wait(); now += 2; n = CI8_PAL; }
        }
        cp->key = pkey; cp->gen++; cp->live = 1;
        cp->px0 = t->px0; cp->px1 = t->px1; cp->py = t->py;
        ci8_fill_pal(cp, cx, cy, dark);
    }
    cp->used = now;
    t->ci8_t = (uint16_t)(ct - ci8_tex); t->ci8_tg = ct->gen; t->texels = ct->texels;
    t->ci8_p = (uint16_t)(cp - ci8_pal); t->ci8_pg = cp->gen; t->palette = cp->palette;
    t->solid = cp->solid;
}

static const Tile *tile_for(uint32_t page, uint32_t clut, int u0, int v0, int u1, int v1);
static const Tile *tile_for_rect(uint32_t page, uint32_t clut, int u0, int v0, int u1, int v1)
{
    int depth = (int)((page >> 7) & 3), dark = !bl ? 0 : (page & 0x20) ? 3 : !(page & 0x40) ? 0 : depth < 2 ? 2 : 1;
    uint32_t key, patch, hash;
    int cu, cv, tx, ty, i, n;
    static int rhand;
    Tile *t;
    if (depth != 1 || dark == 3 || ((u0 ^ u1) | (v0 ^ v1)) >= 32) return tile_for(page, clut, u0, v0, u1, v1);
    cu = u0 & ~31; cv = v0 & ~31;
    key = (page & 0x19F) | clut << 9 | (uint32_t)dark << 30;
    patch = (uint32_t)cu | (uint32_t)cv << 8 | 4u << 20;
    if (loaded && loaded->page == key && loaded->patch == patch && ci8_alive(loaded)) {
        ci8_tex[loaded->ci8_t].used = now; ci8_pal[loaded->ci8_p].used = now;
        return loaded;
    }
    hash = ((key * 2654435761u) ^ (patch * 2246822519u)) >> 24;
    for (i = ci8_rfirst[hash]; i >= 0; i = ci8_rtiles[i].next) {
        t = &ci8_rtiles[i];
        if (t->page == key && t->patch == patch && t->live) {
            if (!ci8_alive(t)) { t->live = 0; if (loaded == t) loaded = 0; continue; }
            ci8_tex[t->ci8_t].used = now; ci8_pal[t->ci8_p].used = now;
            t->used = now; return t;
        }
    }
    draw_stat[2]++;
    for (n = CI8_RECTS; ; ) {
        t = &ci8_rtiles[rhand];
        if (++rhand == CI8_RECTS) rhand = 0;
        if (t->used + 1 < now) {
            int16_t *p = &ci8_rfirst[t->hash];
            while (*p >= 0 && *p != t - ci8_rtiles) p = &ci8_rtiles[*p].next;
            if (*p >= 0) *p = t->next;
            if (loaded == t) loaded = 0;
            break;
        }
        if (--n == 0) { draw_wait(); now += 2; n = CI8_RECTS; }
    }
    tx = (int)(page & 15) * 64; ty = (int)((page >> 4) & 1) * 256;
    t->page = key; t->patch = patch; t->kind = 4; t->live = 1; t->used = now;
    t->hash = (uint8_t)hash; t->next = ci8_rfirst[hash]; ci8_rfirst[hash] = (int16_t)(t - ci8_rtiles);
    t->px0 = (uint16_t)((clut & 0x3F) * 16); t->px1 = (uint16_t)(t->px0 + 256); t->py = (uint16_t)((clut >> 6) & 0x1FF);
    t->x0 = (uint16_t)(tx + (cu >> 1)); t->x1 = (uint16_t)(tx + ((cu + 32) >> 1) + 1);
    if (t->x1 > VW + 1) { t->x0 = 0; t->x1 = VW; }
    t->y0 = (uint16_t)(ty + cv); t->y1 = (uint16_t)(ty + cv + 32);
    if (t->y0 < highest) highest = t->y0; /* as live() does for the others */
    if (t->py < highest) highest = t->py;
    t->twice = t->pale = 0;
    ci8_attach(t, tx, ty, cu, cv, t->px0, t->py, dark);
    return t;
}
#endif

/* The tile holding the patch (u0..u1, v0..v1) of a page, made now if the cache does not have it.
 * Its corner and shrink, to turn the game's texture coordinates into the tile's, are in its patch. */
static int in_colour; /* photograph */
#ifndef R64_FIRST_GAMES
#define LIFT_KEY | (lifting ? 1u << 5 : 0) /* free: how the page mixes is not in the key */
#else
#define LIFT_KEY
#endif
static const Tile *tile_for(uint32_t page, uint32_t clut, int u0, int v0, int u1, int v1)
{
    int depth = (int)((page >> 7) & 3), kind, s = 0, i, cu, cv, tx, ty;
    int dark = in_colour ? 1 : !bl ? 0 : (page & 0x20) ? 3 : !(page & 0x40) ? 0 : depth < 2 ? 2 : 1;
    uint32_t key, patch, hash;
    Tile *t;

    if (depth > 2) depth = 2;
    if (depth < 2 && ((u0 ^ u1) | (v0 ^ v1)) < 32) { kind = 3 + depth; cu = u0 & ~31; cv = v0 & ~31; }
    else {
        kind = depth == 2 && dark == 3 ? 5 : depth;
        for (;; s++) { /* the corner snaps to half a tile, so neighbours share tiles */
            int w = kinds[kind].w << s, h = kinds[kind].h << s;
            cu = u0 & ~(w / 2 - 1); cv = v0 & ~(h / 2 - 1);
            if (u1 < cu + w && v1 < cv + h) break;
        }
    }
    key = (page & 0x19F) | (depth < 2 ? clut << 9 : 0) | (uint32_t)dark << 30 | (allow_mixed && MIXED(dark) && depth < 2 ? 1u << 28 : 0) | (ramp ? RAMP_KEY : 0) LIFT_KEY;
    patch = (uint32_t)cu | (uint32_t)cv << 8 | (uint32_t)s << 16 | (uint32_t)kind << 20;
#ifdef R64_FIRST_GAMES
    /* not a rectangle's: its palette is not after its texels, where rsp_scene.S looks for a triangle's */
    if (loaded && loaded->page == key && loaded->patch == patch && (loaded < ci8_rtiles || loaded >= ci8_rtiles + CI8_RECTS)) return loaded;
#else
    if (loaded && loaded->page == key && loaded->patch == patch) return loaded;
#endif
    hash = ((key * 2654435761u) ^ (patch * 2246822519u)) >> 24;
    for (i = first[hash]; i >= 0; i = tiles[i].next) {
        t = &tiles[i];
        if (t->page == key && t->patch == patch && t->live) { t->used = now; return t; }
    }

    draw_stat[2]++;
    tx = (int)(page & 15) * 64; ty = (int)((page >> 4) & 1) * 256;
    t = place(kind);
    t->page = key; t->patch = patch; t->kind = (uint8_t)kind; t->used = now;
    t->hash = (uint8_t)hash; t->next = first[hash]; first[hash] = (int16_t)(t - tiles);
    t->px0 = (uint16_t)((clut & 0x3F) * 16); t->px1 = (uint16_t)(t->px0 + (depth ? 256 : 16)); t->py = (uint16_t)((clut >> 6) & 0x1FF);
    t->x0 = (uint16_t)(tx + (cu >> (2 - depth))); t->x1 = (uint16_t)(tx + ((cu + (kinds[kind].w << s)) >> (2 - depth)) + 1);
    if (t->x1 > VW + 1) { t->x0 = 0; t->x1 = VW; } /* off the right edge of video memory: it goes on from the left one */
    t->y0 = (uint16_t)(ty + cv); t->y1 = (uint16_t)(ty + cv + (kinds[kind].h << s));
#if GPU_KEPT < 256 /* the Japanese letters, whose patch begins in the picture: or every picture would make all of them again */
    if (t->y0 < GPU_KEPT && t->y1 > GPU_KEPT) t->y0 = GPU_KEPT;
#endif
    live(t);
    t->twice = t->pale = 0;
    t->many = 0;
#ifndef R64_FIRST_GAMES
    t->lift = 128;
#endif
    if (dark == 3) light_of(t, depth, tx, ty, t->px0, t->py, u0, v0, u1, v1);
#ifndef R64_FIRST_GAMES
    else if (dark == 2 && allow_mixed) { light_of(t, depth, tx, ty, t->px0, t->py, u0, v0, u1, v1); t->twice = t->pale = t->many = 0; } /* what it takes has a colour too (a footprint in the snow takes the yellow): over_ground */
#endif
#ifdef R64_FIRST_GAMES
    if (t->many) dark = MANY;
#else
    if (t->many) dark = 1;
#endif
#ifdef LIGHT_LAYER
    if (ramp) { convert(t, tx, ty, cu, cv, s, t->px0, t->py, RAMP); return t; }
#endif
    convert(t, tx, ty, cu, cv, s, t->px0, t->py, dark + t->twice);
#ifndef R64_FIRST_GAMES
    if (t->many) t->twice = 2; /* use: its palette is not that of a light with the same colours */
#endif
    return t;
}

/* Commands are written as words into rspq's queue. One rspq_write can carry several, up to
 * 12 words in all (it makes sure of 16 free ones beforehand, and its buffer's end takes the rest):
 * this is how one after the first starts. */
#define CMD(id) (RDPQ_OVL_ID + ((uint32_t)(id) << 24))

/* 0: shaded polygons, 1: fills, 2: textured polygons, 3: textured rectangles; +4 for 15-bit
 * textures (no palette); +8 mixed with what is already drawn; +16 the palette (or the texture) is
 * whiteness and alpha: the colour is the corners', taken that far towards white. The black of a primitive that takes stays black */
#define WHITENED(colour) RDPQ_COMBINER1((1, colour, TEX0, colour), (TEX0, 0, colour, 0))
/* Bit 32: 2 * TEX0 * SHADE in 2-cycle mode (raw PSX vertex colour 0..255 = 0..2.0x), clamped cleanly to 1.0. */
extern int straight; /* page.c: textures by their depth */
extern int filter; /* page.c: the four texels around each dot, mixed */
static int overbright, allow_overbright; /* allow: 1: if the colours need it; 2: whatever they are (the second game's objects, whose colours come later) */
#define DOUBLED(m) ((m) & 32)
#define DOUBLED_TEX_SHADE RDPQ_COMBINER2((TEX0, 0, SHADE, 0), (TEX0, 0, SHADE, 0), (COMBINED, 0, ENV, COMBINED), (0, 0, 0, COMBINED))
enum { FROM_PICTURE = 46 }; /* its number is free: nothing see-through is doubled. How much is the corners' alone: a picture's black is drawn too */
static rdpq_combiner_t combiner(int m)
{
#ifndef R64_FIRST_GAMES
    if (m == FROM_PICTURE) return RDPQ_COMBINER1((TEX0, 0, SHADE, 0), (0, 0, 0, SHADE));
#endif
#ifndef R64_FIRST_GAMES
    if (filter && !(m & 24) && (m & 3)) { /* a solid texel is there or is not: with the filter there are halves, and only from a third on they count (the amount once and a half, less a half: further down than that it goes round) */
        if (m & 32) return RDPQ_COMBINER2((TEX0, 0, SHADE, 0), (0, 0, 0, TEX0), (COMBINED, 0, ENV, COMBINED), (COMBINED, 1, ENV, COMBINED));
        return (m & 3) == 2 ? RDPQ_COMBINER1((TEX0, 0, SHADE, 0), (TEX0, 1, ENV, TEX0)) : RDPQ_COMBINER1((TEX0, 0, PRIM, 0), (TEX0, 1, ENV, TEX0));
    }
#endif
    if (m & 32) return DOUBLED_TEX_SHADE;
    if (m & 16) return (m & 3) == 2 ? WHITENED(SHADE) : WHITENED(PRIM);
    return (m & 3) == 0 ? RDPQ_COMBINER_SHADE : (m & 3) == 2 ? RDPQ_COMBINER_TEX_SHADE : RDPQ_COMBINER_TEX_FLAT;
}
static uint64_t ready_modes[64]; /* what rdpq made of each mode, the first time it was needed */
static int smooth_edges;
static uint64_t covered(int m, uint64_t other) /* what a mode does with the number that says how much of a pixel is covered: draw_look */
{
#ifndef R64_FIRST_GAMES
    if (m & 3) other = (other & ~SOM_SAMPLE_MASK) | (filter ? SOM_SAMPLE_BILINEAR : SOM_SAMPLE_POINT);
    if ((m & 3) == 2) other = (other & ~SOM_TEXTURE_PERSP) | (straight ? SOM_TEXTURE_PERSP : 0); /* (never for rectangles: they have no depth) */
#endif
    return (other & ~SOM_COVERAGE_DEST_MASK) | (!smooth_edges ? SOM_COVERAGE_DEST_ZAP : m & 8 ? SOM_COVERAGE_DEST_SAVE : SOM_COVERAGE_DEST_CLAMP);
}
static void set_mode(int m)
{
    rdpq_combiner_t colour;
    if (m == mode) return;
    mode = m;
    colour = combiner(m);
    draw_stat[4]++;
    if (busy) rdpq_sync_pipe();
    if (ready_modes[m]) { rdpq_set_combiner_raw(colour); rdpq_set_other_modes_raw(ready_modes[m]); return; }
    rdpq_set_mode_standard();
#ifdef R64_FIRST_GAMES
    rdpq_mode_combiner(colour);
    if (m & 8) rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
#else
    if (m & 8) rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_combiner(colour);
#endif
    if (m & 3) {
        rdpq_mode_alphacompare(1); /* see-through texels are not drawn (the threshold stays in the hardware: nobody else sets it) */
        rdpq_mode_tlut((m & 4) ? TLUT_NONE : (m & 16) ? TLUT_IA16 : TLUT_RGBA16);
    }
    ready_modes[m] = covered(m, rdpq_get_other_modes_raw()); /* waits for everything sent so far: once per mode, never again */
}

static void use(const Tile *t)
{
    uint32_t bytes = kinds[t->kind].bytes;
    if (t == loaded) return;
    draw_stat[3]++;
    if (kinds[t->kind].depth < 2 && !(loaded && ((loaded->page ^ t->page) & ~0x7Fu) == 0 && loaded->twice == t->twice && loaded->pale == t->pale && !(t->page & RAMP_KEY))) /* the palette too, unless the last tile had the same one */
        rspq_write(RDPQ_OVL_ID, RDPQ_CMD_SYNC_LOAD, 0, 0, CMD(RDPQ_CMD_SYNC_PIPE), 0,
                   CMD(RDPQ_CMD_SET_TEXTURE_IMAGE) | FMT_RGBA16 << 19 | 255, PhysicalAddr(t->palette),
                   CMD(RDPQ_CMD_LOAD_TLUT), LOAD_PALETTE << 24 | (kinds[t->kind].depth ? 255 : 15) << 14,
                   CMD(RDPQ_CMD_SET_TEXTURE_IMAGE) | FMT_RGBA16 << 19 | (bytes / 64 - 1) << 10 | 31, PhysicalAddr(t->texels),
                   CMD(RDPQ_CMD_LOAD_BLOCK), LOAD_TEXELS << 24 | (bytes / 2 - 1) << 12 | 16384u / kinds[t->kind].pitch);
    else
        rspq_write(RDPQ_OVL_ID, RDPQ_CMD_SYNC_LOAD, 0, 0, CMD(RDPQ_CMD_SYNC_PIPE), 0,
                   CMD(RDPQ_CMD_SET_TEXTURE_IMAGE) | FMT_RGBA16 << 19 | (bytes / 64 - 1) << 10 | 31, PhysicalAddr(t->texels),
                   CMD(RDPQ_CMD_LOAD_BLOCK), LOAD_TEXELS << 24 | (bytes / 2 - 1) << 12 | 16384u / kinds[t->kind].pitch);
    loaded = t;
}

/* A corner as the triangle program in the second processor wants it. The last two are the
 * distance and its inverse, for perspective: the game's own packets do not say, so always 1;
 * our own drawing routines will know. */
typedef struct { uint32_t xy, rgba, st, w, inv_w; } Corner; /* xy in quarters of a pixel, st in 1/32 of a texel; w with 16 bits of fraction */
static uint32_t pair(int hi, int lo) { return (uint32_t)hi << 16 | (lo & 0xFFFF); }
static inline uint32_t high(uint32_t xy) { return sh_active ? xy : pair(((int32_t)xy >> 16) * draw_wide >> 2, (int16_t)xy * draw_tall); }
#define WIDER(x) ((float)(x) * (float)draw_wide / 4)
#define TALLER(y) ((float)(y) * (float)draw_tall)

/* The second processor keeps three corners, in places 0, 1 and 2, and is told to draw them. */
static void triangle(uint32_t how, const Corner *a, const Corner *b, const Corner *c)
{
    rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 0, high(a->xy), 0, a->rgba, a->st, a->w, a->inv_w);
    rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 32, high(b->xy), 0, b->rgba, b->st, b->w, b->inv_w);
    rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 64, high(c->xy), 0, c->rgba, c->st, c->w, c->inv_w,
               CMD(RDPQ_CMD_TRIANGLE) | how);
}
/* Three or four corners, already set up for (see set_mode, use). The fourth makes a second
 * triangle with the two before it, which are still there. */
static void polygon(uint32_t how, const Corner *p, int corners)
{
    triangle(how, &p[0], &p[1], &p[2]);
    if (corners == 4)
        rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 0, high(p[3].xy), 0, p[3].rgba, p[3].st, p[3].w, p[3].inv_w,
                   CMD(RDPQ_CMD_TRIANGLE) | how);
    busy = 1;
}
/* Going through the queue, a triangle is some 30 words, each written outside the cache: a few thousand of the processor's
 * cycles with the waits. But the program that draws the scenery (rsp_scene.S) also takes triangles from main memory, the
 * objects', ready but for being moved, in chains: so the commands' triangles are left there in the same form, through the
 * cache, and one short command draws a whole run of them. Whatever else is sent must send the run at hand first (draw_flush),
 * and so must a change of where the hardware draws: the triangles waiting are always for where it draws now.
 * That program finds chains by a table with one for each place: here a table that never changes, in which place n
 * has the chain that begins at triangle n. */
typedef struct { uint32_t xy0, xy1, tag_how, tile, rgba[3], xy2, st[3], next; } Ready;
/* In what was free of it goes how near the second corner and the third are beside the first, 12 bits each: the upper half of next has the second's and
 * the last 4 of the third's, and the first byte of tile its other 8 (rsp_object.S, for textures that do not bend). Zeros: the three the same */
enum { RUN = RUN_ROOM }; /* triangles in a picture; the rest go through the queue. Two pictures' worth: see scene_draw */
static Ready *run;                     /* 0: this way is closed */
static int run_open, run_next, run_end; /* the first of the run at hand, the next free one, the end of this picture's half */
static uint32_t run_overlay, run_view;
static __attribute__((unused)) uint32_t scene_overlays[2]; /* the scenery's program for the size's own height, and for half of it (scene_turn) */
static void set_mode(int m);

static __attribute__((noinline)) void send_run(void)
{
    run[run_next - 1].next = 0;
    data_cache_hit_writeback(&run[run_open], (unsigned long)(run_next - run_open) * sizeof *run);
    if (mode == 1) set_mode(0); /* as in scene_draw */
#ifdef LIGHT_LAYER
    rspq_write(layer_on ? scene_overlays[draw_most != 1] : run_overlay, 0, layer_on ? light_run_view : run_view, 0, 0, 0, pair(run_open - 1, run_open));
#else
    rspq_write(run_overlay, 0, run_view, 0, 0, 0, pair(run_open - 1, run_open));
#endif
    mode = -1;
    busy = 1;
    loaded = 0;
    run_open = run_next;
}
void draw_flush(void) { if (run_open != run_next) send_run(); }
static void run_turn(void)
{
    if (!run) return;
    run_open = run_next = run_end == RUN ? RUN : 0;
    run_end = run_next + RUN;
}
static int run_room(void) { return run_next + 2 <= run_end; } /* a polygon is one or two */
/* mode, as set_mode has it; tag: which palette, 0x7FFF: load it whatever was there */
static int mode_code(int m) { return m == 26 ? 2 : m == 30 ? 6 : m == 34 ? 8 : m == 38 ? 9 : m >> 1 & 7; }
#ifdef LIGHT_LAYER
#define CODE(m, t) ((t) && (t)->page & RAMP_KEY ? light_code(t) : mode_code(m))
#else
#define CODE(m, t) mode_code(m)
#endif
static void run_add(int m, const Tile *t, uint32_t tag, const uint32_t *xy, const uint32_t *rgba, const uint32_t *st, int k0)
{
    Ready *r = &run[run_next++];
    about_to_fill((uint8_t *)r, sizeof *r);
    r->xy0 = xy[k0]; r->xy1 = xy[1]; r->xy2 = xy[2];
    r->tag_how = tag << 17 | (t ? 0xCE00u | t->kind : 0xCC00u) | (uint32_t)CODE(m, t) << 3;
    r->tile = t ? PhysicalAddr(t->texels) : 0;
    r->rgba[0] = rgba[k0]; r->rgba[1] = rgba[1]; r->rgba[2] = rgba[2];
    r->st[0] = st[k0]; r->st[1] = st[1]; r->st[2] = st[2];
    r->next = (uint32_t)run_next + 1;
}
enum { SHADED = 0xC000 | (RDPQ_CMD_TRI | 4) << 8, TEXTURED = SHADED | 2 << 8 }; /* how; a textured one adds its tile descriptor */

/* A colour of the game's, with how much of it goes over the picture behind. For a textured
 * primitive (tint has bit 4) the colour multiplies its texture, with 0x80 meaning "as it is",
 * or is ignored (bit 1).
 *
 * The original chip has four ways of mixing a see-through primitive with the picture behind
 * it; this console's blender has one that works: front * a + back * (1 - a).
 *   half of each           -> a = 1/2: exact
 *   back + front           -> a = the front's brightness, the front as bright as that colour can be
 *   back - front           -> black, a = how much is taken (the vertex colour, times the texel's brightness)
 *   back + front / 4       -> as adding, a quarter of it
 * Adding for real (the blender can) wraps around to black when it passes white. What is done
 * here instead gives front + back * (1 - a): the same over black, less the brighter the back, never
 * past white. White light never darkens anything. Coloured light over something bright can take
 * from the colours it lacks: no mixing with a single "a" for red, green and blue can have both
 * the right colour over black and never darken. So a quarter of white goes into the light
 * (WHITER, out of 4: 0 gives truer colours in the dark, 4 never darkens and has no colour).
 * A shadow is a mesh that takes more in the middle and nothing at its rim, so the amount has
 * to follow the colours, not be a constant.
 * ponytail: two-pass drawing (solid texels, then marked ones) if it shows. */
enum { WHITER = 1 };
#ifdef R64_FIRST_GAMES
static int true_light; /* the light's own colour, with no white in it: add_to_ground does better */
#define WHITEN (true_light ? 0 : WHITER)
#else
static int true_light; /* the light's own colour, with no white in it: over_ground takes care */
#define WHITEN (true_light ? 0 : WHITER)
#endif
#ifndef R64_FIRST_GAMES
static int doubled_later; /* light of an object: rsp_object.S doubles its amount after the fog; before, it stopped at 255 and then dimmed */
#define LATER (bl && t && (!t->twice || t->many) && (texpage & 0x20) ? 0x1000u : 0u)
#else
#define LATER 0u
#endif
/* how: -1 solid, or its way of mixing; bright: overbright; doubled: doubled_later. Handed in, so that object_paint, which knows them, need not leave them for it to find */
static inline __attribute__((always_inline)) uint32_t painted(uint32_t c, int tint, const Tile *t, int how, int bright, int doubled)
{
    uint32_t r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255, a = 255;
#ifdef R64_FIRST_GAMES
    int many = bl && t && t->many;
    (void)doubled;
    if (many) how = -1;
#endif
    if (tint & 4) {
        if (tint & 1) r = g = b = 128; /* "raw": the texture alone */
#ifdef R64_FIRST_GAMES
        if (!bright && (many || !(bl && t && t->twice)) && !(true_light && (how == 1 || how == 3))) { r = r > 127 ? 255 : r * 2; g = g > 127 ? 255 : g * 2; b = b > 127 ? 255 : b * 2; }
#else
        if (!bright && !(how >= 0 && t && (t->twice || (doubled && (how & 1))))) {
            uint32_t by = t ? t->lift : 128;
            r = r * by >> 6; g = g * by >> 6; b = b * by >> 6;
            r |= (uint32_t)((int32_t)(255 - r) >> 31); g |= (uint32_t)((int32_t)(255 - g) >> 31); b |= (uint32_t)((int32_t)(255 - b) >> 31);
            r &= 255; g &= 255; b &= 255;
        }
#endif
        if (bright && t) {
            /* The RDP CC wraps 2*TEX0*SHADE to 0 once it hits 1.5 (384/255): cap each channel safely below that. */
            if (t->bright[0] && r * t->bright[0] > 184u * 255u) r = 184u * 255u / t->bright[0];
            if (t->bright[1] && g * t->bright[1] > 184u * 255u) g = 184u * 255u / t->bright[1];
            if (t->bright[2] && b * t->bright[2] > 184u * 255u) b = 184u * 255u / t->bright[2];
        }
        /* A texel's 31 is 255 here and 248 in the original's sums, which cut what is under a step of its 32: as it was, one dot in
         * five came out a step lighter. A colour that much smaller gives texel * colour / 128 of the original's, cut the same (249 of 256 on paper; 250 measured nearer). */
        if (how < 0) { r = r * 250 >> 8; g = g * 250 >> 8; b = b * 250 >> 8; }
        if (t && (how == 1 || how == 3)) { r = r * t->hue[0] / 255; g = g * t->hue[1] / 255; b = b * t->hue[2] / 255; }
    }
#ifdef R64_FIRST_GAMES
    if (many) a = MANY_ALPHA;
#endif
    if (how == 0) a = 127;
    else if (how > 0) {
        a = r > g ? (r > b ? r : b) : (g > b ? g : b); /* how much the primitive adds or takes; with a texture, its texels carry the rest of the amount */
        if (how == 2) {
            r = g = b = 0;
#ifndef R64_FIRST_GAMES
            if (t && t->kind == 2 && a < 32) a = (a * 31 >> 7) * 8 + 4; /* the whirl's darkening: whole steps of 31, as many as the original takes from what is dim (1 of 32 of anything takes one) */
            else
#endif
            if (tint & 4) a = a > 127 ? 255 : a * 2;
        }
        else if (a) {
            uint32_t k = 65280 / a; /* so that the strongest of the three becomes 255 */
            r = r * k >> 8; g = g * k >> 8; b = b * k >> 8;
            r += (255 - r) * WHITEN / 4; g += (255 - g) * WHITEN / 4; b += (255 - b) * WHITEN / 4;
            if (how == 3) a >>= 2;
#ifdef LIGHT_LAYER
            if (!t && true_light == 2) { /* a crystal: three or four of its faces one over another. The original's red stops at the top and the green goes on, and here both would stay as in one */
                r += r >> 2; g += g >> 2; b += b >> 2;
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
            }
#endif
        }
    }
    return r << 24 | g << 16 | b << 8 | a;
}
static uint32_t paint(uint32_t c, int tint, const Tile *t)
{
#ifdef R64_FIRST_GAMES
    return painted(c, tint, t, bl ? (int)(texpage >> 5) & 3 : -1, overbright, 0);
#else
    return painted(c, tint, t, bl ? (int)(texpage >> 5) & 3 : -1, overbright, doubled_later);
#endif
}

/* In a primitive that adds, a black corner is light of no colour: it takes the brightest
 * corner's, or the light would darken on its way there as well as fade. */
static void same_light(Corner *p, int corners)
{
    int k, best = 0;
    if (!bl || !(texpage & 0x20)) return;
    for (k = 1; k < corners; k++) if ((p[k].rgba & 255) > (p[best].rgba & 255)) best = k;
    for (k = 0; k < corners; k++) if (!(p[k].rgba & 255)) p[k].rgba = p[best].rgba & ~255u;
}

/* The mode for primitives textured with that tile */
static int tex_mode(const Tile *t, int base)
{
    int own = kinds[t->kind].depth == 2; /* no palette */
    if (own) base |= 4;
    if (bl && t->many && !(t->page & RAMP_KEY)) return base | 8;
    if (bl) base |= 8 | (t->kind == 5 || (!own && (texpage & 0x60)) ? 16 : 0);
    return base;
}

static void box(int x, int y, int w, int h, uint32_t c)
{
    color_t colour = RGBA32(c & 255, (c >> 8) & 255, (c >> 16) & 255, 255);
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (w <= 0 || h <= 0) return;
    if (mode != 1) {
        if (busy) rdpq_sync_pipe();
        mode = 1;
        rdpq_set_mode_fill(colour);
    } else if (filling != c) rdpq_set_fill_color(colour); /* stars and sparks come hundreds in a row */
    filling = c;
    if (sh_active || layer_on) rdpq_fill_rectangle(x, y, x + w, y + h);
    else rdpq_fill_rectangle(x * draw_wide / 4, y * draw_tall, (x + w) * draw_wide / 4, (y + h) * draw_tall);
}

#ifndef R64_FIRST_GAMES
/* This picture, about to be cleared, has the other height from here on. Above and below the game's window, black in both. */
static __attribute__((noinline, optimize("Os"))) void other_height(void)
{
    int i, below;
    draw_tall = draw_next;
    for (i = 0; i < 2 && heights[i].px && heights[i].px != drawing->buffer; i++) { }
    heights[i].px = drawing->buffer; heights[i].tall = draw_tall;
    scene_turn();
    below = top + window_h;
    if (top > 0) {
        rdpq_set_scissor(0, 0, screen_w * draw_wide / 4, screen_h * draw_tall);
        box(0, 0, screen_w, top, 0);
        box(0, below, screen_w, screen_h - below, 0);
    }
    if (window_h) set_window(window_h);
}
#endif

/* before a picture is handed over */
#ifndef R64_FIRST_GAMES
static void draw_rim(void);
void draw_done(void) { if (layer_on) layer_end(); draw_flush(); draw_rim(); }
#elif defined LIGHT_LAYER
void draw_done(void) { if (layer_on) layer_end(); draw_flush(); }
#endif

/* For what goes over a finished picture, anywhere on the screen (page.c). */
void draw_on_top(void)
{
    OPEN();
    if (layer_on) layer_end();
    draw_flush();
    rdpq_set_scissor(0, 0, screen_w * draw_wide / 4, screen_h * draw_tall);
    busy = 1; mode = -1; /* whatever the second processor left set up */
}

/* A number in the top left corner, in digits of seven bars like a clock's: the pictures shown
 * last second. No font, so no memory. */
void draw_counter(unsigned n)
{
    OPEN();
    static const uint8_t bars[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F }; /* a top, b c right, d bottom, e f left, g middle */
    static const int8_t at[7][4] = { {1,0,4,1}, {5,1,1,4}, {5,6,1,4}, {1,10,4,1}, {0,6,1,4}, {0,1,1,4}, {1,5,4,1} };
    int digits = n >= 100 ? 3 : n >= 10 ? 2 : 1, d, b, x0 = 8, y0 = top + 8, k = 2; /* k: size of one unit, in pixels */

    draw_on_top();
    box(x0 - k, y0 - k, digits * 8 * k + k, 13 * k, 0x000000);
    for (d = digits - 1; d >= 0; d--, n /= 10)
        for (b = 0; b < 7; b++)
            if (bars[n % 10] >> b & 1) box(x0 + d * 8 * k + at[b][0] * k, y0 + at[b][1] * k, at[b][2] * k, at[b][3] * k, 0x40FF40);
}

/* All of a polygon but its places: the corners, the mode it needs and its tile (0: no texture).
 * Inline by force: on its own it fell outside the part of the cache that code.ld keeps for commands, and they got 10% slower. */
/* Solid-only twin of a mixed tile (t->solid == 2): same texels, marked entries left transparent. */
static __attribute__((noinline)) const Tile *solid_twin(const Tile *mixed, uint32_t page, uint32_t clut)
{
    int kind = mixed->kind, cu = (int)(mixed->patch & 255), cv = (int)(mixed->patch >> 8 & 255), s = (int)(mixed->patch >> 16 & 15);
    int tx = (int)(page & 15) * 64, ty = (int)((page >> 4) & 1) * 256, i;
    uint32_t key = (page & 0x19F) | clut << 9 | 1u << 29, patch = mixed->patch;
    uint32_t hash = ((key * 2654435761u) ^ (patch * 2246822519u)) >> 24;
    Tile *t;
    for (i = first[hash]; i >= 0; i = tiles[i].next) {
        t = &tiles[i];
        if (t->page == key && t->patch == patch && t->live) { t->used = now; return t; }
    }
    draw_stat[2]++;
    {
        uint32_t saved_used = mixed->used;
        ((Tile *)mixed)->used = now + 1; /* protect mixed tile if place() falls back to pass 1 */
        t = place(kind);
        ((Tile *)mixed)->used = saved_used;
    }
    t->page = key; t->patch = patch; t->kind = (uint8_t)kind; t->used = now;
    t->hash = (uint8_t)hash; t->next = first[hash]; first[hash] = (int16_t)(t - tiles);
    t->x0 = mixed->x0; t->y0 = mixed->y0; t->x1 = mixed->x1; t->y1 = mixed->y1;
    t->px0 = mixed->px0; t->px1 = mixed->px1; t->py = mixed->py;
    t->twice = t->pale = t->many = 0;
#ifndef R64_FIRST_GAMES
    t->lift = 128;
#endif
    live(t);
    convert(t, tx, ty, cu, cv, s, t->px0, t->py, -1);
    return t;
}

static inline __attribute__((always_inline)) const Tile *make_up(const uint32_t *f, int corners, int step, Corner *p, int *m)
{
    const uint32_t *q = f + 1; /* a corner: its place, its texture coordinate, the next one's colour */
    const Tile *t = 0;
    int op = (int)(f[0] >> 24), k, cu = 0, cv = 0, s = 0;
    bl = op & 2;
    if (op & 4) {
        int u0 = 255, v0 = 255, u1 = 0, v1 = 0;
        for (k = 0; k < corners; k++) {
            int u = (int)(q[k * step + 1] & 255), v = (int)((q[k * step + 1] >> 8) & 255);
            if (u < u0) u0 = u;
            if (u > u1) u1 = u;
            if (v < v0) v0 = v;
            if (v > v1) v1 = v;
        }
        texpage = (q[step + 1] >> 16) & 0x1FF;
        t = tile_for(texpage, q[1] >> 16, u0, v0, u1, v1);
        cu = (int)(t->patch & 255); cv = (int)(t->patch >> 8 & 255); s = (int)(t->patch >> 16 & 15);
#ifndef R64_FIRST_GAMES
        if (t->solid == 1 && t->kind == 2 && u0 == u1 && v0 == v1 && gpu_part(0, (int)(texpage >> 4 & 1) * 256 + v0, (int)(texpage & 15) * 64 + u0, 1)[((int)(texpage & 15) * 64 + u0) & (VW - 1)] >> 15) ; /* all of it one marked texel (what darkens the middle of the whirl): its neighbours do not matter */
        else
#endif
        if (t->solid == 1) bl = 0; /* the original mixes only the marked texels: with few of them (a character's skin) better not at all */
        *m = tex_mode(t, 2);
        overbright = 0;
        if (allow_overbright && !(op & 1) && !(*m & 24)) {
            int nchk = (op & 0x10) ? corners : 1;
            if (allow_overbright == 2) { overbright = 1; *m |= 32; nchk = 0; }
            for (k = 0; k < nchk; k++) {
                uint32_t c = q[k * step - 1];
                if ((c & 0x808080u) && ((c & 255) > 128 || (c >> 8 & 255) > 128 || (c >> 16 & 255) > 128)) { overbright = 1; *m |= 32; break; }
            }
        }
    } else {
        *m = bl ? 8 : 0;
        overbright = 0;
    }
    for (k = 0; k < corners; k++, q += step) {
        p[k].rgba = k && !(op & 0x10) ? p[0].rgba : paint(q[-1], op & 5, t);
        if (t) {
            p[k].st = pair(((int)(q[1] & 255) - cu) * 32 >> s, ((int)(q[1] >> 8 & 255) - cv) * 32 >> s);
            p[k].w = p[k].inv_w = 0x10000;
        } else p[k].st = p[k].w = p[k].inv_w = 0;
    }
    same_light(p, corners);
    return t;
}

/* A textured four-sided one whose texture is a picture shown (the whirl into a level: the last picture, turned and a
 * little bigger, over and over). Through video memory it would be one tile, shrunk eight times, and the whirl stood
 * still in big blocks; so it is drawn straight from that picture, in pieces of 32 by 32 texels loaded one after
 * another. Before a whirl the game marks every pixel of the picture as see-through (a black polygon that adds nothing,
 * with the bit that marks what is drawn), so all of it is mixed half and half, black too: that is what makes the hole round.
 * The first two games' way: black texels are not drawn: the picture's black pixels get the see-through bit and
 * the rest the solid one (the hardware sets that bit as it likes when it draws; nobody shows it). 0: not one of those.
 * The four are exact parallelograms: two triangles with the same slant. */
#ifdef R64_FIRST_GAMES
static inline int quarters(float v) { return (int)(v * 4.0f); }
#else
static inline int quarters(float v) { return (int)(v * 4.0f + 8192.5f) - 8192; } /* the nearest, left of the screen too */
#endif
static __attribute__((noinline)) int from_picture(const uint32_t *f, int step, int off_x, int off_y)
{
    const uint32_t *q = f + 1;
    uint32_t page = q[step + 1] >> 16 & 0x1FF, colour;
    int tx = (int)(page & 15) * 64, u[4], v[4], k, umin = 255, umax = 0, vmin = 255, vmax = 0, s0, t0, s, t;
    float x[3], y[3], det, dux, duy, dvx, dvy;
    Shown *p;
    if (page & 0x10) return 0; /* the bottom half of video memory: no pictures there */
    for (k = 0; k < 4; k++) {
        u[k] = (int)(q[k * step + 1] & 255); v[k] = (int)(q[k * step + 1] >> 8 & 255);
        if (u[k] < umin) umin = u[k];
        if (u[k] > umax) umax = u[k];
        if (v[k] < vmin) vmin = v[k];
        if (v[k] > vmax) vmax = v[k];
    }
    if (!(p = (Shown *)shown_at(tx + umin, vmin, tx + umax + 1, vmax + 1))) return 0;
    det = (float)((u[1] - u[0]) * (v[2] - v[0]) - (v[1] - v[0]) * (u[2] - u[0]));
    if (det == 0.0f) return 0;
    for (k = 0; k < 3; k++) { x[k] = (float)(sx11(q[k * step]) + off_x); y[k] = (float)(sx11(q[k * step] >> 16) + off_y); }
    /* on the screen, a step of one texel across and one down */
    dux = ((x[1] - x[0]) * (float)(v[2] - v[0]) - (x[2] - x[0]) * (float)(v[1] - v[0])) / det;
    duy = ((y[1] - y[0]) * (float)(v[2] - v[0]) - (y[2] - y[0]) * (float)(v[1] - v[0])) / det;
    dvx = ((x[2] - x[0]) * (float)(u[1] - u[0]) - (x[1] - x[0]) * (float)(u[2] - u[0])) / det;
    dvy = ((y[2] - y[0]) * (float)(u[1] - u[0]) - (y[1] - y[0]) * (float)(u[2] - u[0])) / det;

    s0 = tx + umin - p->x; t0 = vmin - p->y + p->top; /* in the picture */
    if (s0 < 0 || t0 < 0 || s0 + umax - umin > screen_w || t0 + vmax - vmin > screen_h) return 0; /* partly outside it */
#ifdef R64_FIRST_GAMES
    if (!p->keyed) { /* once per picture */
        /* through the cache, a piece of it at a time: a word outside it is slow to read, and this is the whole picture */
        uint64_t *w = CachedAddr((uint64_t *)(void *)(uintptr_t)p->px), *end = w + p->stride * screen_h * draw_tall / 4;
        const uint64_t colour = 0xFFFEFFFEFFFEFFFEull, low = 0x7FFE7FFE7FFE7FFEull, carry = 0x7FFF7FFF7FFF7FFFull, ones = 0x0001000100010001ull;
        p->keyed = 1;
        draw_wait();
        while (w < end) {
            uint64_t *from = w, *to = end - w > 512 ? w + 512 : end;
            data_cache_hit_invalidate(from, (unsigned long)(to - from) * 8);
            for (; w < to; w++) { /* four pixels at once: a colour that is not 0 carries into its top bit */
                uint64_t a = *w, b = a & colour;
                b |= (b | ((b & low) + carry)) >> 15 & ones;
                if (b != a) *w = b;
            }
            data_cache_hit_writeback_invalidate(from, (unsigned long)(to - from) * 8);
        }
    }
#endif
    draw_flush();
    bl = ((f[0] >> 24) & 2) && !(page & 0x60);
    texpage = page;
    colour = paint(f[0], (int)(f[0] >> 24 & 5), 0);
#ifdef R64_FIRST_GAMES
    set_mode(bl ? 14 : 6); /* textured, direct colours; 50% blend when asked (the whirl into a level) */
#else
    if (bl) colour = (colour & ~255u) | 128; /* 16 of 32: half of each, cut as the original's (127 is 15 of 32, and picture after picture it adds up) */
    set_mode(FROM_PICTURE);
#endif
    const int all_w = ((umax - umin) * draw_wide + 3) / 4, all_h = (vmax - vmin) * p->tall; /* from here on, in dots of that picture as it is */
    const float across = 4.0f / (float)draw_wide, down = 1.0f / (float)p->tall;
    s0 = s0 * draw_wide / 4; t0 *= p->tall;
    for (t = 0; t < all_h; t += 32) for (s = 0; s < all_w; s += 32) {
        int w = all_w - s < 32 ? all_w - s : 32, h = all_h - t < 32 ? all_h - t : 32, i;
        Corner c[4];
        rspq_write(RDPQ_OVL_ID, RDPQ_CMD_SYNC_LOAD, 0, 0, CMD(RDPQ_CMD_SYNC_TILE), 0, CMD(RDPQ_CMD_SYNC_PIPE), 0,
                   CMD(RDPQ_CMD_SET_TEXTURE_IMAGE) | FMT_RGBA16 << 19 | (uint32_t)(p->stride - 1), PhysicalAddr(p->px),
                   CMD(RDPQ_CMD_LOAD_TILE) | (uint32_t)(s0 + s) << 14 | (uint32_t)(t0 + t) << 2,
                   2u << 24 | (uint32_t)(s0 + s + w - 1) << 14 | (uint32_t)(t0 + t + h - 1) << 2); /* into kind 2's descriptor, which now starts there; beyond its last texel it clamps */
        for (i = 0; i < 4; i++) {
            float du = (float)(umin - u[0]) + (float)(s + (i & 1) * w) * across, dv = (float)(vmin - v[0]) + (float)(t + (i >> 1) * h) * down;
            c[i] = (Corner){ pair(quarters(x[0] + dux * du + dvx * dv), quarters(y[0] + duy * du + dvy * dv)),
                             colour, pair((s0 + s + (i & 1) * w) * 32, (t0 + t + (i >> 1) * h) * 32), 0x10000, 0x10000 };
        }
        polygon(TEXTURED | 2, c, 4);
    }
    rspq_write(RDPQ_OVL_ID, RDPQ_CMD_SYNC_TILE, 0, 0); /* a command is two words, even an empty one */
    rdpq_set_tile_size(TILE2, 0, 0, kinds[2].w, kinds[2].h); /* back as the tiles want it */
    loaded = 0;
    return 1;
}

/* The hero's shadow, drawn by the RDP into a 64x64 8-bit surface (4 KB = one full TMEM) instead of
 * into the kept half of video memory by software, and sampled back with a single LOAD_BLOCK and quad. */
static __attribute__((noinline, optimize("Os"))) void shadow_end(void)
{
    draw_flush(); /* the shadow's own triangles, before the hardware goes back to the picture */
    sh_active = 0;
    if (busy) rdpq_sync_pipe();
    rdpq_set_color_image(drawing);
    if (window_h) set_window(window_h);
    mode = -1;
    loaded = 0;
    busy = 1;
}

static __attribute__((optimize("Os"))) void shadow_begin(void)
{
    if (layer_on) layer_end();
    draw_flush(); /* the triangles waiting are the picture's */
    if (busy) rdpq_sync_pipe();
    rdpq_set_color_image(&shadow_surf);
    sh_active = 1;
    mode = -1;
    loaded = 0;
    busy = 0;
}

static int shadow_fits;                    /* the last one was of the kind that is drawn there (sh_x...): the first is told by its commands */
__attribute__((optimize("Os"))) int draw_shadow(const uint32_t *f, int n, int off_x, int off_y, int clip_x0, int clip_y0, int clip_x1, int clip_y1)
{
    OPEN();
    int op;
    if (!n) { if (sh_active) shadow_end(); return 1; }
    if (!shadow_px) return 0;
    op = (int)(f[0] >> 24);
    if (op == 0x02) {
        int x = (int)(f[1] & 0x3F0), y = (int)((f[1] >> 16) & 0x1FF);
        int w = (int)(((f[2] & 0x3FF) + 15) & ~15u), h = (int)((f[2] >> 16) & 0x1FF);
        if ((f[0] & 0xFFFFFF) || w != 64 || h != 64 || (x & 63) || y < 256 || y + 64 > 512) return 0;
        sh_x = x; sh_y = y; sh_valid = 1;
        if (!sh_active) shadow_begin();
        draw_flush();
        box(0, 0, 64, 64, 0);
        return 1;
    }
    if (op == 0x20 && n == 4 && f[0] == 0x20204088u && sh_valid &&
        clip_x0 == sh_x && clip_y0 == sh_y && clip_x1 == sh_x + 63 && clip_y1 == sh_y + 63) {
        Corner p[3];
        uint32_t xy[3];
        static const uint32_t white[3] = { ~0u, ~0u, ~0u }, none[3];
        int k;
        if (!sh_active) shadow_begin();
        for (k = 0; k < 3; k++) xy[k] = pair((sx11(f[1 + k]) + off_x - sh_x) * 4, (sx11(f[1 + k] >> 16) + off_y - sh_y) * 4);
        if (run && run_room()) { run_add(0, 0, 0, xy, white, none, 0); return 1; }
        draw_flush();
        set_mode(0);
        for (k = 0; k < 3; k++) {
            p[k].xy = xy[k];
            p[k].rgba = 0xFFFFFFFF;
            p[k].st = p[k].w = p[k].inv_w = 0;
        }
        polygon(SHADED, p, 3);
        return 1;
    }
    return 0;
}

/* The same triangles, many at once (GPU_SILHOUETTE, r64.h). */
__attribute__((optimize("Os"))) int draw_silhouette(const uint32_t *f, int n, int off_x, int off_y, int clip_x0, int clip_y0, int clip_x1, int clip_y1)
{
    OPEN();
    static const uint32_t white[3] = { ~0u, ~0u, ~0u }, none[3];
    if (!shadow_px || !run || !sh_valid || clip_x0 != sh_x || clip_y0 != sh_y || clip_x1 != sh_x + 63 || clip_y1 != sh_y + 63) return 0;
    if (run_next + n > run_end) return 0; /* no room left for them in this picture */
    if (!sh_active) shadow_begin();
    for (off_x -= sh_x, off_y -= sh_y; n; n--, f += 3) {
        uint32_t xy[3];
        int k;
        for (k = 0; k < 3; k++) xy[k] = pair((sx11(f[k]) + off_x) * 4, (sx11(f[k] >> 16) + off_y) * 4);
        run_add(0, 0, 0, xy, white, none, 0);
    }
    shadow_fits = 1;
    return 1;
}

#ifndef R64_FIRST_GAMES
/* Four dots of an earlier picture, from that place (of the original's 512 by 240: in a picture of another size, where it is there). */
static inline uint64_t behind(const Shown *q, int x, int y) { return *(const Eight *)(const void *)&q->px[y * q->tall * q->stride + (x * draw_wide / 4 & ~3)]; }
/* A shadow takes the same from any ground; the blender can only multiply, and the amounts of paint() are right over a ground of middle brightness: on a
 * dark road there was almost no shadow. So: the brightness of what is at its corners, where it takes nothing, in an earlier picture; half of the way to the new one in each picture, or it would jump. Each corner has its own. 128: middle. */
static __attribute__((noinline, optimize("Os"))) void ground_light(const uint32_t *f, int off_x, int off_y, uint32_t *light)
{
    static uint32_t before[4], when;
    const Shown *q = &shown[1]; /* the newest one may still be on its way through the hardware */
    uint32_t all = 0, seen = 0;
    int k, i;
    for (k = 0; k < 4; k++) {
        int x = sx11(f[1 + k * 2]) + off_x, y = sx11(f[1 + k * 2] >> 16) + off_y;
        uint32_t sum = 0, n = 0;
        uint64_t four;
        light[k] = 0;
        if (!q->px || x < 0 || y < top || x + 8 > screen_w || y >= top + window_h) continue;
        four = behind(q, x, y);
        for (i = 0; i < 12; i++, four >>= i % 3 ? 5 : 6) { uint32_t c = (uint32_t)four >> 1 & 31; sum += c * c * 8; n += c; } /* the three colours: the brighter, the more it counts, or a blue floor would be left black */
        light[k] = n ? sum / n : 1;
        all += light[k]; seen++;
    }
    for (k = 0; k < 4; k++) {
        if (!light[k]) light[k] = seen ? all / seen : before[k] ? before[k] : 128; /* out of the picture */
        if (light[k] < 32) light[k] = 32;
        if (when + 8 >= now && before[k]) light[k] = (before[k] + light[k] + 1) / 2; /* not at once, or it would jump */
        before[k] = light[k];
    }
    when = now;
}
#endif
static __attribute__((noinline, optimize("Os"))) int from_shadow(const uint32_t *f, int off_x, int off_y)
{
    uint32_t page = f[4] >> 16 & 0x1FF, clut = f[2] >> 16, c1, rgba, m;
    int u0 = 255, v0 = 255, u1 = 0, v1 = 0, k, cx, cy, vy = sh_y & 255;
    Corner p[4];
    if (!sh_valid || page != (uint32_t)(0x040 | ((sh_y >> 4) & 0x10) | (sh_x >> 6))) return 0;
    for (k = 0; k < 4; k++) {
        int u = (int)(f[2 + k * 2] & 255), v = (int)(f[2 + k * 2] >> 8 & 255);
        if (u < u0) u0 = u;
        if (u > u1) u1 = u;
        if (v < v0) v0 = v;
        if (v > v1) v1 = v;
    }
    if (u0 != 0 || u1 != 255 || v0 != vy || v1 != vy + 63) return 0;
    cx = (int)(clut & 0x3F) * 16; cy = (int)((clut >> 6) & 0x1FF);
    c1 = gpu_part(1, cy, cx, 16)[(cx + 1) & (VW - 1)];
    if (!c1 || !(c1 & 0x8000)) return 0;
    {
        uint32_t r = c1 & 31, g = (c1 >> 5) & 31, b = (c1 >> 10) & 31;
        uint32_t cr = f[0] & 255, cg = (f[0] >> 8) & 255, cb = (f[0] >> 16) & 255, a;
        m = r > g ? (r > b ? r : b) : (g > b ? g : b);
        m = m << 3 | m >> 2;
        a = cr > cg ? (cr > cb ? cr : cb) : (cg > cb ? cg : cb);
        a = a > 63 ? 255 : a * 4; /* match paint()'s double scale for subtract-blended textures */
        rgba = (a * m) / 255u;
    }
#ifndef R64_FIRST_GAMES
    uint32_t light[4];
    ground_light(f, off_x, off_y, light);
#endif
    draw_flush();
    set_mode(14);
    rdpq_sync_tile();
    rdpq_set_tile(TILE2, FMT_I8, 0, 64, NULL);
    rdpq_set_tile_size(TILE2, 0, 0, 64, 64);
    rspq_write(RDPQ_OVL_ID, RDPQ_CMD_SYNC_LOAD, 0, 0, CMD(RDPQ_CMD_SYNC_PIPE), 0,
               CMD(RDPQ_CMD_SET_TEXTURE_IMAGE) | FMT_RGBA16 << 19 | (4096 / 64 - 1) << 10 | 31, PhysicalAddr(shadow_px),
               CMD(RDPQ_CMD_LOAD_BLOCK), LOAD_TEXELS << 24 | (4096 / 2 - 1) << 12 | 16384u / 64);
    for (k = 0; k < 4; k++) {
        int u = (int)(f[2 + k * 2] & 255), v = (int)(f[2 + k * 2] >> 8 & 255);
        p[k].xy = pair((sx11(f[1 + k * 2]) + off_x) * 4, (sx11(f[1 + k * 2] >> 16) + off_y) * 4);
#ifndef R64_FIRST_GAMES
        p[k].rgba = rgba * 128 / light[k] > 255 ? 255 : rgba * 128 / light[k];
#else
        p[k].rgba = rgba;
#endif
        p[k].st = pair((u * 32) >> 2, (v - vy) * 32);
        p[k].w = p[k].inv_w = 0x10000;
    }
    polygon(TEXTURED | 2, p, 4);
    rdpq_sync_tile();
    rdpq_set_tile(TILE2, kinds[2].format, 0, kinds[2].pitch, NULL);
    rdpq_set_tile_size(TILE2, 0, 0, kinds[2].w, kinds[2].h);
    loaded = 0;
    return 1;
}

#ifdef R64_FIRST_GAMES
/* A shadow that takes from what is behind it (the elder two's, under the hero: two textured triangles). Taking the same
 * from any ground leaves a dark one black; the blender can only multiply, and paint()'s amount is right for a ground of
 * middle brightness, so on dark sand there was almost no shadow. To multiply by the right amount the ground's
 * brightness is needed: it is read from an earlier picture, where the corners are now (the shadow is round: its corners take nothing).
 * The triangle after it that shares two corners is the other half: the same amount, or the seam would show. */
static __attribute__((noinline)) void take_from_ground(const uint32_t *f, int corners, int step, int off_x, int off_y, Corner *p)
{
    static uint32_t before[4], when, light;
    static int had;
    uint32_t at[4], sum = 0, n = 0;
    int k, i, same = 0, op = (int)(f[0] >> 24);
    const Shown *q = &shown[1]; /* the newest one may still be on its way through the hardware */
    for (k = 0; k < corners; k++) at[k] = f[1 + k * step];
    if (when == now) for (k = 0; k < corners; k++) for (i = 0; i < had; i++) same += at[k] == before[i];
    if (same < 2) {
        for (k = 0; k < corners && q->px; k++) {
            int x = (sx11(at[k]) + off_x) & ~3, y = sx11(at[k] >> 16) + off_y;
            uint64_t four;
            if (x < 0 || y < top || x + 4 > screen_w || y >= top + window_h) continue;
            four = *(const Eight *)(const void *)&q->px[y * q->stride + x];
            for (i = 0; i < 4; i++, four >>= 16) { sum += ((uint32_t)four >> 10 & 62) + ((uint32_t)four >> 6 & 31) * 5 + ((uint32_t)four >> 1 & 31); n++; }
        }
        light = n ? sum / n : 127; /* (2 r + 5 g + b) / 8, of 255 */
        if (light < 8) light = 8;
    }
    for (k = 0; k < corners; k++) {
        uint32_t c = op & 1 ? 0x808080 : f[op & 0x10 ? k * step : 0], r = c & 255, g = c >> 8 & 255, b = c >> 16 & 255, a = r > g ? (r > b ? r : b) : (g > b ? g : b);
        a = a * 508 / light;
        p[k].rgba = a > 255 ? 255 : a;
        before[k] = at[k];
    }
    had = corners; when = now;
}

#endif

/* Upright flat-shaded textured quads drawn as RDP texture rectangles: avoids RSP triangle setup
 * drift on 1:1 text quads (e.g. "PRESS START" and the names of the bosses, shifting rows by 1 px)
 * and splits tall CI8 quads (e.g. the first game's 64x64 title logo) into 32-row strips so they stay at full resolution (s=0). */
static float last(float from, float texels, float texel, float dots) /* where the texture would be one dot after the last one */
{
#ifndef R64_FIRST_GAMES
    if (filter && dots > texels) return from + (texels - 1) * texel * dots / (dots - 1); /* more dots than texels, in a bigger picture: the last one is the last texel, and not half of the next, which is somebody else's */
#endif
    (void)dots;
    return from + texels * texel;
}
static __attribute__((noinline, optimize("Os"))) void rectangle(const Tile *t, int x0, int y0, int x1, int y1, float s, float r, int du, int dv, float k) /* du by dv texels, k of the tile's each */
{
    rdpq_texture_rectangle_scaled((rdpq_tile_t)t->kind, WIDER(x0), TALLER(y0), WIDER(x1), TALLER(y1), s, r, last(s, (float)du, k, WIDER(x1) - WIDER(x0)), last(r, (float)dv, k, TALLER(y1) - TALLER(y0)));
}
static int first_rect_quad(const uint32_t *f, int off_x, int off_y)
{
    int op = (int)(f[0] >> 24), x0 = sx11(f[1]) + off_x, y0 = sx11(f[1] >> 16) + off_y;
    int x1 = sx11(f[3]) + off_x, y1 = sx11(f[3] >> 16) + off_y;
    int x2 = sx11(f[5]) + off_x, y2 = sx11(f[5] >> 16) + off_y;
    int x3 = sx11(f[7]) + off_x, y3 = sx11(f[7] >> 16) + off_y;
    int u0 = (int)(f[2] & 255), v0 = (int)(f[2] >> 8 & 255), u1 = (int)(f[4] & 255), v1 = (int)(f[4] >> 8 & 255);
    int u2 = (int)(f[6] & 255), v2 = (int)(f[6] >> 8 & 255), u3 = (int)(f[8] & 255), v3 = (int)(f[8] >> 8 & 255);
    uint32_t page = (f[4] >> 16) & 0x1FF, clut = f[2] >> 16;
    int depth = (int)((page >> 7) & 3), du = u1 - u0, dv = v2 - v0, vs;
    if ((op != 0x2C && op != 0x2E) || x0 != x2 || x1 != x3 || y0 != y1 || y2 != y3 || x1 <= x0 || y2 <= y0) return 0;
    if (u0 != u2 || u1 != u3 || v0 != v1 || v2 != v3 || du <= 0 || dv <= 0) return 0;
    if (!(op & 1) && ((f[0] & 255) > 128 || (f[0] >> 8 & 255) > 128 || (f[0] >> 16 & 255) > 128)) return 0;
    if (!(depth == 1 && dv >= 32 && dv < 64 && du < 64) && !(du == x1 - x0 && dv == y2 - y0)) return 0;
    draw_flush(); /* the triangles waiting go under it */
    texpage = page;
    for (vs = v0; vs < v2; ) {
        int ve = (depth == 1 && dv >= 32 && dv < 64 && du < 64) ? (((vs & ~31) + 32) < v2 ? ((vs & ~31) + 32) : v2) : v2;
        int ys = y0 + (y2 - y0) * (vs - v0) / dv, ye = ve == v2 ? y2 : y0 + (y2 - y0) * (ve - v0) / dv;
        int ve_in = ve == v2 ? v2 : ve - 1;
        const Tile *t;
        float k, s0, r0;
        int twin = 0;
        if (ye <= ys) { vs = ve; continue; }
        bl = op & 2;
#ifndef R64_FIRST_GAMES
        allow_mixed = !(page & 0x40); /* a buoy: its strip at the water's line is solid above and light below */
#endif
        t = tile_for(page, clut, u0, vs, u1, ve_in);
        allow_mixed = 0;
        k = 1.0f / (float)(1 << (t->patch >> 16 & 15));
        s0 = (float)(u0 - (int)(t->patch & 255)) * k;
        r0 = (float)(vs - (int)(t->patch >> 8 & 255)) * k;
        for (;;) { /* in two goes if it has both kinds: the solid ones first */
            const Tile *q = t->solid == 2 && !twin ? solid_twin(t, page, clut) : t;
            twin = q != t;
            bl = q->solid == 1 ? 0 : op & 2;
            set_mode(tex_mode(q, 3));
            use(q);
            overbright = 0;
            rdpq_set_prim_color(color_from_packed32(paint(f[0], op & 5, q)));
            rectangle(q, x0, ys, x1, ye, s0, r0, du, ve - vs, k);
            busy = 1;
            if (!twin) break;
        }
        vs = ve;
    }
    return 1;
}

#ifdef R64_FIRST_GAMES

/* A polygon that adds light. The blender gives front * a + back * (1 - a); if the front's colour is the light's plus the
 * back's, that is light * a + back: a true sum, whatever each texel's a. So the back is needed here too, and is read
 * from an earlier picture at each corner (corners shared by two polygons get the same). Where the sum passes white the colour stops there
 * and the result falls short of it: a small light (a spark) then gets a bigger a, and what does not fit in a goes in a second layer
 * (its amounts in more; 0: there is none). Not a big one: those come many on top of each other, and would hide what is behind. */
static __attribute__((noinline)) int add_to_ground(const uint32_t *f, int corners, int step, int off_x, int off_y, Corner *p, const Tile *t, uint32_t *more)
{
    enum { SMALL_LIGHT = 32, MOST = 640 }; /* pixels; times a, of 256 */
    const Shown *q = &shown[1];
    int k, i, any = 0, small = 1;
    for (k = 1; k < corners; k++) if (abs(sx11(f[1 + k * step]) - sx11(f[1])) > SMALL_LIGHT || abs(sx11(f[1 + k * step] >> 16) - sx11(f[1] >> 16)) > SMALL_LIGHT) small = 0;
    for (k = 0; k < corners; k++) {
        int x = (sx11(f[1 + k * step]) + off_x) & ~3, y = sx11(f[1 + k * step] >> 16) + off_y;
        uint32_t light[3] = { p[k].rgba >> 24, p[k].rgba >> 16 & 255, p[k].rgba >> 8 & 255 }, back[3] = { 0, 0, 0 };
        uint32_t a = (p[k].rgba & 255) << (t && !t->twice), times = 256, c = 0; /* times: of 256 */
        uint64_t four;
        if (q->px) {
            x = x < 0 ? 0 : x + 4 > screen_w ? screen_w - 4 : x;
            y = y < top ? top : y >= top + window_h ? top + window_h - 1 : y;
            four = *(const Eight *)(const void *)&q->px[y * q->stride + x];
            for (i = 0; i < 4; i++, four >>= 16) { back[0] += (uint32_t)four >> 10 & 62; back[1] += (uint32_t)four >> 5 & 62; back[2] += (uint32_t)four & 62; } /* a quarter of eight times five bits: twice */
        }
        for (i = 0; small && i < 3; i++) if (light[i] + back[i] > 255) {
            uint32_t need = back[i] > 200 ? MOST : light[i] * 256 / (255 - back[i]);
            if (need > times) times = need > MOST ? MOST : need;
        }
        for (i = 0; i < 3; i++) { uint32_t v = light[i] + back[i]; c = c << 8 | (v > 255 ? 255 : v); }
        a = a * times >> 8;
        more[k] = a <= 255 ? 0 : a > 510 ? 255 : a - 255;
        any |= more[k];
        p[k].rgba = c << 8 | (a > 255 ? 255 : a);
    }
    return any;
}
#endif

#ifndef R64_FIRST_GAMES
/* A picture that comes little by little (Tile.many), and not a light: as much of it as the game adds, in place of what is behind. paint has put how much in "a", not doubled. */
static void as_picture(int corners, Corner *p)
{
    int k;
    for (k = 0; k < corners; k++) p[k].rgba += (p[k].rgba & 255) > 127 ? 255 - (p[k].rgba & 255) : p[k].rgba & 255;
}

/* A command that adds light (a beam of fire, the bars of a door) or takes a colour (a clear red panel takes green and blue, a footprint in the snow yellow). The blender
 * gives front * a + back * (1 - a), and has one a for the three colours. If the front is made of the back, it can be exact: back + light / a comes out as back + light,
 * and back - light / a as back - light, each colour its own, whatever the texel leaves of a. a is the smallest with which the front fits between black and white, and at most
 * twice what it was, or four times if it takes: where the ground is not as at the corners, a big one would hide it, and a very big one (the sun's glare over the whole picture) would show its own two triangles: for those, half as much. So the back is needed, and is read a little inside of each
 * corner from an earlier picture, without this one's own share, which is there already: with it in, a light that stays grew whiter with every picture. Of what takes and has a
 * shape, or takes the same of all three colours, the darkest corner stands for all. What takes the same of the three and is big, or a shape, stays black with its
 * amount: a whole picture that goes dark is one of those. Lights with a shape are left as they were. */
static int strongest(uint32_t c) { int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31; return (r > g ? r > b ? r : b : g > b ? g : b) * 8; }
static uint16_t one_over[256]; /* 65536 / n, a little more, so that a whole result stays whole; from 2 on: a division is 37 cycles, and here there were up to 18 for a triangle */
static __attribute__((noinline)) void over_ground(const uint32_t *f, int corners, int step, int off_x, int off_y, Corner *p, const Tile *t)
{
    enum { DIM = 8, NEAR = 5 /* dots from its middle: what is behind is read once for all its corners */, PANEL = 128 }; /* how far from its middle, at most: one that takes the same of all three colours is exact too if it is small (the panels under the signs) */
    const Shown *q = &shown[1];
    const int takes = !(texpage & 0x20), op = (int)(f[0] >> 24), depth = (int)(texpage >> 7 & 3), s = depth < 2 ? 2 - depth : 0;
    int k, i, mx = 0, my = 0, best = 0, even = 1, big = 0, apart = 0, own = 256, light[4][3], back[4][3], least[3] = { 255, 255, 255 }; /* even: its texture is a dot or a few, all alike */
    uint64_t four = 0;
    uint32_t result[4];
    if (t && t->many) { as_picture(corners, p); return; }
    for (k = 1; t && k < corners; k++) if ((f[2 + k * step] ^ f[2]) & 0xFCFC) even = 0;
    if (!even && !takes) { /* rings, foam, sparks: there may be tens of them in a picture, and it is not worth the time. A quarter of white (painted) stands for what is behind */
        for (k = 0; k < corners; k++) if (p[k].rgba) p[k].rgba += (~p[k].rgba >> 2 & 0x3F3F3F00);
        return;
    }
    if (!q->px) return;
    for (k = 0; k < corners; k++) { mx += sx11(f[1 + k * step]); my += sx11(f[1 + k * step] >> 16); if ((p[k].rgba & 255) > (p[best].rgba & 255)) best = k; }
    if (!takes && (p[best].rgba & 255) < DIM) return; /* of what is behind it takes less than a step of 31 */
    for (k = 0; k < corners; k++) {
        const int x = abs(sx11(f[1 + k * step]) * corners - mx), y = abs(sx11(f[1 + k * step] >> 16) * corners - my);
        if (x > apart) apart = x;
        if (y > apart) apart = y;
    }
    big = apart > PANEL * corners;
    if (!one_over[2]) for (k = 2; k < 256; k++) one_over[k] = (uint16_t)(65536 / k + 1);
    if (t) { /* how much of it the corners' texel lets through: of a shape they are its rim, nothing */
        own = 0;
        if (even) {
            const int u = (int)(f[2] & 255), tx = (int)(texpage & 15) * 64 + (u >> s), cx = (int)(f[2] >> 16 & 63) * 16;
            uint32_t texel = gpu_part(0, (int)(texpage >> 4 & 1) * 256 + (int)(f[2] >> 8 & 255), tx, 1)[tx & (VW - 1)];
            if (s) texel = gpu_part(1, (int)(f[2] >> 22 & 0x1FF), cx, depth ? 256 : 16)[(cx + (texel >> ((u & ((1 << s) - 1)) << (2 + depth)) & (depth ? 255 : 15))) & (VW - 1)];
            if (texel & 0x8000) own = strongest(texel) << t->twice;
        }
    }
    for (k = 0; k < corners; k++) {
        const uint32_t c = takes ? op & 1 ? 0x808080 : f[op & 0x10 ? k * step : 0] : p[k].rgba;
        for (i = 0; i < 3; i++) {
            int mine = takes ? (int)(c >> 8 * i & 255) << (t != 0) : (int)((c >> (24 - 8 * i) & 255) * (c & 255) >> 8);
            if (mine > 255) mine = 255;
            light[k][i] = takes && t ? mine * t->hue[i] / 255 : mine;
        }
    }
    if (takes && abs(light[best][0] - light[best][1]) + abs(light[best][1] - light[best][2]) < (int)(p[best].rgba & 255) >> 2) {
        if (big || !even) return;
        even = 0; /* the darkest corner for all: another may be over a bright thing (a portrait beside a panel), and the panel took its colour */
    }
    for (k = 0; k < corners; k++) {
        int x = sx11(f[1 + k * step]), y = sx11(f[1 + k * step] >> 16);
        x += off_x + (mx > x * corners ? 1 : -5); y += off_y + (my > y * corners ? 1 : -2);
        x = x < 0 ? 0 : x + 4 > screen_w ? screen_w - 4 : x;
        y = y < top ? top : y >= top + window_h ? top + window_h - 1 : y;
        if (!k || apart > NEAR * corners) four = behind(q, x, y);
        for (i = 0; i < 3; i++) {
            int v = 0, j;
            const int mine = light[k][i] * own >> 8;
            for (j = 10 - 5 * i; j < 64; j += 16) v += (int)(four >> j & 62); /* a quarter of eight times five bits: twice */
            v = takes ? v + mine : v > mine ? v - mine : 0;
            back[k][i] = v = v > 255 ? 255 : v;
            if (v < least[i]) least[i] = v;
        }
    }
    for (k = 0; k < corners; k++) {
        const int *const from = p[k].rgba & 255 ? light[k] : light[best]; /* black: no light, but of the strongest one's colour (same_light) */
        const int share = (int)(p[p[k].rgba & 255 ? k : best].rgba & 255);
        int a = 1, most = share * (takes ? 4 : 2) / (big ? 2 : 1);
        uint32_t sum = 0;
        for (i = 0; i < 3; i++) {
            const int over = even ? back[k][i] : least[i], room = takes ? over : 255 - over, need = from[i] >= room ? 255 : (int)((uint32_t)(from[i] * 255) * one_over[room] >> 16); /* (room is 2 or more: from is less, and with none nothing is needed) */
            back[k][i] = over;
            if ((room > 7 || !even) && need > a) a = need; /* (nothing there in that colour: it does not matter, unless it stands for brighter places) */
        }
        if (a > most) a = most;
        if (a < share && !takes && !t) a = share;
        if (a > 255) a = 255;
        if (!a) a = 1;
        for (i = 0; i < 3; i++) {
            int v = a == 1 ? from[i] * 255 : (int)((uint32_t)(from[i] * 255) * one_over[a] >> 16);
            v = takes ? back[k][i] - v : back[k][i] + v;
            sum = sum << 8 | (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v);
        }
        result[k] = sum << 8 | (p[k].rgba & 255 ? (uint32_t)a : 0);
    }
    for (k = 0; k < corners; k++) p[k].rgba = result[k];
}
#endif

/* Pass 1 of a mixed-tile polygon: solid texels only (marked entries left out by alpha compare). */
static __attribute__((noinline)) void draw_solid_pass(const uint32_t *f, int corners, int step, int off_x, int off_y, const Corner *p, const Tile *t)
{
    const Tile *st = solid_twin(t, texpage, f[2] >> 16);
    int op = (int)(f[0] >> 24), saved_bl = bl, saved_ob = overbright, sm = 2, k;
    uint32_t srgba[4], xy[4], sst[4];
    bl = overbright = 0;
    if (!(op & 1)) {
        int nchk = (op & 0x10) ? corners : 1;
        for (k = 0; k < nchk; k++) {
            uint32_t c = f[k * step];
            if ((c & 0x808080u) && ((c & 255) > 128 || (c >> 8 & 255) > 128 || (c >> 16 & 255) > 128)) { overbright = 1; sm |= 32; break; }
        }
    }
    for (k = 0; k < corners; k++) srgba[k] = k && !(op & 0x10) ? srgba[0] : paint(f[k * step], op & 5, st);
    for (k = 0; k < 3 || k < corners; k++) {
        uint32_t at = f[1 + k * step];
        xy[k] = pair((sx11(at) + off_x) * 4, (sx11(at >> 16) + off_y) * 4);
        sst[k] = p[k].st;
    }
    if (run && run_next + 4 <= run_end) {
        run_add(sm, st, 0x7FFF, xy, srgba, sst, 0);
        if (corners == 4) run_add(sm, st, 0x7FFF, xy, srgba, sst, 3);
    } else {
        Corner sp[4];
        draw_flush();
        set_mode(sm);
        use(st);
        for (k = 0; k < corners; k++) sp[k] = (Corner){ xy[k], srgba[k], sst[k], 0x10000, 0x10000 };
        polygon(TEXTURED | st->kind, sp, corners);
    }
    bl = saved_bl; overbright = saved_ob;
}

/* A piece of a photograph that adds to what is behind: the publisher's logo, in pieces of 64 by 64 with 256 colours or more, over black.
 * As light (light_of) it would have one colour a piece, and as one tile half its dots, because that many do not fit in the
 * hardware. So it is cut along the lines between tiles of 32 by 32, and each part drawn in its own colours, which over black is the same sum. */
typedef struct { float x, y, u, v; } Cut;
static __attribute__((noinline, optimize("Os"))) int cut_along(const Cut *in, int n, Cut *out, int down, float at, float side) /* what is on that side of a line of the texture */
{
    int i, m = 0;
    for (i = 0; i < n; i++) {
        const Cut *a = &in[i], *b = &in[(i + 1) % n];
        float p = ((down ? a->v : a->u) - at) * side, q = ((down ? b->v : b->u) - at) * side;
        if (p >= 0) out[m++] = *a;
        if ((p > 0 && q < 0) || (p < 0 && q > 0)) {
            float k = p / (p - q);
            out[m++] = (Cut){ a->x + (b->x - a->x) * k, a->y + (b->y - a->y) * k, a->u + (b->u - a->u) * k, a->v + (b->v - a->v) * k };
        }
    }
    return m;
}
static __attribute__((noinline, optimize("Os"))) void photograph(const uint32_t *f, int off_x, int off_y)
{
    Cut whole[3], one[8], two[8];
    uint32_t page = f[5] >> 16 & 0x1FF;
    int k, u, v, n;
    draw_flush();
    bl = overbright = 0;
    for (k = 0; k < 3; k++) whole[k] = (Cut){ (float)(sx11(f[1 + k * 3]) + off_x), (float)(sx11(f[1 + k * 3] >> 16) + off_y), (float)(f[2 + k * 3] & 255), (float)(f[2 + k * 3] >> 8 & 255) };
    for (v = 0; v < 256; v += 32) for (u = 0; u < 256; u += 32) {
        const Tile *t;
        Corner p[8];
        n = cut_along(whole, 3, one, 0, (float)u, 1); /* a side's last dot is 31, and the next one's first 32: between them, the line is at 32 */
        n = cut_along(one, n, two, 0, (float)(u + 32), -1);
        n = cut_along(two, n, one, 1, (float)v, 1);
        n = cut_along(one, n, two, 1, (float)(v + 32), -1);
        if (n < 3) continue;
        in_colour = 1;
        t = tile_for(page, f[2] >> 16, u, v, u + 31, v + 31);
        in_colour = 0;
        set_mode(tex_mode(t, 2));
        use(t);
        for (k = 0; k < n; k++) p[k] = (Corner){ pair((int)(two[k].x * 4 + 0.5f), (int)(two[k].y * 4 + 0.5f)), paint(f[0], 4, t),
            pair((int)((two[k].u - (float)(t->patch & 255)) * 32), (int)((two[k].v - (float)(t->patch >> 8 & 255)) * 32)), 0x10000, 0x10000 };
        for (k = 2; k < n; k++) triangle(TEXTURED | t->kind, &p[0], &p[k - 1], &p[k]);
        busy = 1;
    }
}

static void command(const uint32_t *f, int n, int off_x, int off_y, int clip_x, int clip_y)
{
    int op = (int)(f[0] >> 24), textured = op & 4;

    if (sh_active) shadow_end();
#ifdef LIGHT_LAYER
    if ((op & 0xE6) == 0x26 && light_command(f, off_x - clip_x, off_y + top - clip_y)) { here_x = clip_x; here_y = clip_y; return; }
#endif
    if (layer_on && op != 0xE1) layer_end();
    bl = op >= 0x20 && op < 0x80 && (op & 2);
    here_x = clip_x; here_y = clip_y;
    off_x -= clip_x; off_y += top - clip_y; /* from places in video memory to places on the screen */

    if (op >= 0x20 && op < 0x40) { /* polygon: 3 or 4 corners, each perhaps with a colour and a texture coordinate */
        int corners = (op & 8) ? 4 : 3, step = 1 + (textured ? 1 : 0) + ((op & 0x10) ? 1 : 0), k, m;
        Corner p[4];
        const Tile *t;
        if (op == 0x2E && from_shadow(f, off_x, off_y)) return;
        if (op == 0x36 && f[5] & PHOTOGRAPH) { photograph(f, off_x, off_y); return; }
        if (textured && corners == 4 && !(op & 0x10) && (f[4] >> 23 & 3) == 2 && from_picture(f, step, off_x, off_y)) return; /* only plain textured quads of direct colours are looked at */
        if (corners == 4 && first_rect_quad(f, off_x, off_y)) return;
#ifdef R64_FIRST_GAMES
        uint32_t more[4];
        int again;
        allow_overbright = true_light = allow_mixed = 1;
        t = make_up(f, corners, step, p, &m);
        allow_overbright = true_light = allow_mixed = 0;
        again = bl && (texpage & 0x20) && !(t && t->many) && add_to_ground(f, corners, step, off_x, off_y, p, t, more);
        if (t && bl && (texpage >> 5 & 3) == 2) take_from_ground(f, corners, step, off_x, off_y, p);
#else
        allow_overbright = allow_mixed = true_light = 1;
        t = make_up(f, corners, step, p, &m);
        allow_overbright = allow_mixed = true_light = 0;
        if (bl && texpage & 0x60 && !(t && t->kind == 2)) over_ground(f, corners, step, off_x, off_y, p, t);
#endif
        if (t && t->solid == 2) draw_solid_pass(f, corners, step, off_x, off_y, p, t);
#ifdef R64_FIRST_GAMES
    layer:
#endif
        if (run && run_room()) { /* modes 8 and 9 carry doubled brightness in rsp_scene.S */
            uint32_t xy[4], rgba[4], st[4], tag = op & 2 ? 0x7FFF : textured ? f[2] >> 16 & 0x7FFF : 0; /* the palette for a see-through one is made to its measure */
            for (k = 0; k < 3 || k < corners; k++) { uint32_t at = f[1 + k * step]; xy[k] = pair((sx11(at) + off_x) * 4, (sx11(at >> 16) + off_y) * 4); rgba[k] = p[k].rgba; st[k] = p[k].st; }
            run_add(m, t, tag, xy, rgba, st, 0);
            if (corners == 4) run_add(m, t, tag, xy, rgba, st, 3);
#ifdef R64_FIRST_GAMES
            if (again) goto more_light;
#endif
            return;
        }
        draw_flush();
        set_mode(m);
        if (t) use(t);
        for (k = 0; k < corners; k++) p[k].xy = pair((sx11(f[1 + k * step]) + off_x) * 4, (sx11(f[1 + k * step] >> 16) + off_y) * 4);
        polygon(t ? TEXTURED | t->kind : SHADED, p, corners);
#ifdef R64_FIRST_GAMES
        if (again) {
        more_light:
            again = 0;
            for (k = 0; k < corners; k++) p[k].rgba = (p[k].rgba & ~255u) | more[k];
            goto layer;
        }
#endif
    } else if (op == 0xE1) texpage = f[0] & 0x1FF;
    else if (op >= 0x80 && op < 0xA0) copy_into(f, clip_x, clip_y);
    else if (draw_flush(), op == 0x02) { /* fill: its coordinates are places in video memory, not on the screen */
        int x = (int)(f[1] & 0x3F0) - clip_x, y = (int)((f[1] >> 16) & 0x1FF) - clip_y;
        int w = (int)(((f[2] & 0x3FF) + 15) & ~15u), h = (int)((f[2] >> 16) & 0x1FF);
        /* A picture may be cleared in two stretches (ground and sky: e.g. levels 03, 0D, 19 and the first game):
         * its height is where the lowest ends. The upper one may come last and end low too (a horizon at row 182 of 216, seen
         * in 0F: the picture shrank, with black bars): so it grows at once, and shrinks only after a whole picture (draw_begin). */
        if (!x && y >= 0 && w >= screen_w && y + h >= 128) {
#ifndef R64_FIRST_GAMES
            if (!cleared && draw_next != draw_tall) other_height();
#endif
            if (y + h > cleared) cleared = y + h < screen_h ? y + h : screen_h;
            if (cleared > window_h) set_window(cleared);
        }
        box(x, y + top, w, h, f[0]);
    } else if (op >= 0x60 && op < 0x80) { /* rectangle: upright, one texel per pixel */
        static const int sizes[4] = { 0, 1, 8, 16 };
        int i = textured ? 3 : 2, w = sizes[(op >> 3) & 3], h = w, x = sx11(f[1]) + off_x, y = sx11(f[1] >> 16) + off_y;
        if (!w) { w = (int)(f[i] & 0x3FF); h = (int)((f[i] >> 16) & 0x1FF); }
        if (w <= 0 || h <= 0) return;
        if (textured) { /* never seen in the parts played so far: left to rdpq */
            int u = (int)(f[2] & 255), v = (int)((f[2] >> 8) & 255);
#ifdef R64_FIRST_GAMES
            const Tile *t = tile_for_rect(texpage, f[2] >> 16, u, v, u + w - 1 > 255 ? 255 : u + w - 1, v + h - 1 > 255 ? 255 : v + h - 1);
#else
            const Tile *t = tile_for(texpage, f[2] >> 16, u, v, u + w - 1 > 255 ? 255 : u + w - 1, v + h - 1 > 255 ? 255 : v + h - 1);
#endif
            float k = 1.0f / (float)(1 << (t->patch >> 16 & 15));
            float s = (float)(u - (int)(t->patch & 255)) * k, r = (float)(v - (int)(t->patch >> 8 & 255)) * k;
            if (t->solid) bl = 0;
            set_mode(tex_mode(t, 3));
            use(t);
            rdpq_set_prim_color(color_from_packed32(paint(f[0], op & 5, t)));
            rectangle(t, x, y, x + w, y + h, s, r, w, h, k);
            busy = 1;
        } else if (bl) {
            Corner p[4];
            for (i = 0; i < 4; i++) p[i] = (Corner){ pair((x + (i & 1) * w) * 4, (y + (i >> 1) * h) * 4), paint(f[0], 0, 0), 0, 0, 0 };
            set_mode(8);
            polygon(SHADED, p, 4);
        } else box(x, y, w, h, f[0] & 0xFFFFFF);
    } else if (op >= 0x40 && op < 0x60) { /* lines, perhaps a chain of them: each a strip one pixel thick */
        int step = (op & 0x10) ? 2 : 1, i;
        for (i = 1; i + step < n && (f[i + step] & 0xF000F000) != 0x50005000; i += step) {
            uint32_t c0 = paint((op & 0x10) && i > 1 ? f[i - 1] : f[0], 0, 0), c1 = paint((op & 0x10) ? f[i + 1] : f[0], 0, 0);
            int x0 = sx11(f[i]) + off_x, y0 = sx11(f[i] >> 16) + off_y, x1 = sx11(f[i + step]) + off_x, y1 = sx11(f[i + step] >> 16) + off_y;
            int flat = abs(x1 - x0) >= abs(y1 - y0); /* nearer to lying down than to standing */
            Corner p[4] = { { pair(x0 * 4, y0 * 4), c0, 0, 0, 0 }, { pair((x0 + !flat) * 4, (y0 + flat) * 4), c0, 0, 0, 0 },
                            { pair(x1 * 4, y1 * 4), c1, 0, 0, 0 }, { pair((x1 + !flat) * 4, (y1 + flat) * 4), c1, 0, 0, 0 } };
            same_light(p, 4);
            set_mode(bl ? 8 : 0);
            polygon(SHADED, p, 4);
        }
    }
}

/* The short cut for our own scenery and objects (see gpu_prepare in r64.h). Most of what a
 * polygon costs above is finding out again what the routine that wrote it knew: which patch
 * of which page. So that is settled when the polygon is written, and remembered by its texture
 * coordinates, which come from a table of the game's and are the same picture after picture.
 * In each group of three words, one per corner:
 *   the colour as the hardware wants it, red highest, in the low 24 bits. Above, for the first
 *   corner GPU_PREPARED; for the second and the third, 16 bits: the tile, its turn (of 32: it is drawn soon), the page's way of mixing;
 *   the place, in quarters of a pixel (it must come with its sign in all 16 bits, as the coprocessor gives it);
 *   the texture coordinate in the tile. */
void draw_prepare(uint32_t *f, int corners)
{
    static struct { uint32_t uv[4], st[4]; uint16_t what, turn; } known[256], *e;
    uint32_t uv3 = corners == 4 ? f[11] & 0xFFFF : 0x10000; /* no coordinate: a triangle */
    Tile *t;
    int k;
    e = &known[((f[2] ^ f[5] << 5 ^ f[8] << 11 ^ f[8] >> 13) * 2654435761u) >> 24];
    t = &tiles[e->what & 511];
    if (e->uv[0] == f[2] && e->uv[1] == f[5] && e->uv[2] == f[8] && e->uv[3] == uv3 && t->live && t->turn == e->turn) t->used = now;
    else {
        int u0 = 255, v0 = 255, u1 = 0, v1 = 0, s;
        for (k = 0; k < corners; k++) {
            int u = (int)(f[3 * k + 2] & 255), v = (int)(f[3 * k + 2] >> 8 & 255);
            if (u < u0) u0 = u;
            if (u > u1) u1 = u;
            if (v < v0) v0 = v;
            if (v > v1) v1 = v;
        }
        bl = 0;
        t = &tiles[tile_for(f[5] >> 16 & 0x1FF, f[2] >> 16, u0, v0, u1, v1) - tiles];
        s = (int)(t->patch >> 16 & 15);
        e->uv[0] = f[2]; e->uv[1] = f[5]; e->uv[2] = f[8]; e->uv[3] = uv3;
        for (k = 0; k < corners; k++)
            e->st[k] = pair(((int)(f[3 * k + 2] & 255) - (int)(t->patch & 255)) * 32 >> s, ((int)(f[3 * k + 2] >> 8 & 255) - (int)(t->patch >> 8 & 255)) * 32 >> s);
        e->what = (uint16_t)((t - tiles) | (t->turn & 31) << 9 | (f[5] >> 21 & 3) << 14);
        e->turn = t->turn;
    }
    for (k = 0; k < corners; k++, f += 3) {
        uint32_t c = f[0], xy = f[1], bright = c >> 7 & 0x010101;
        c = (c << 1 & 0xFEFEFE) | bright * 255; /* 0x80 means "as it is": twice, and no more than 255 */
        c = ((c & 0xFF00FF) * 250 >> 8 & 0xFF00FF) | ((c & 0xFF00) * 250 >> 8 & 0xFF00); /* as in paint */
        f[0] = (c & 255) << 16 | (c & 0xFF00) | (c >> 16 & 255) | (k == 0 ? (uint32_t)GPU_PREPARED << 24 : k == 1 ? (uint32_t)(e->what >> 8) << 24 : (uint32_t)e->what << 24);
        f[1] = xy << 18 | (xy >> 14 & 0xFFFC);
        f[2] = e->st[k];
    }
}

/* Its video memory changed after it was chosen. What was sent with the old texels goes first. */
static void remake(Tile *t)
{
    int tx = (int)(t->page & 15) * 64, ty = (int)(t->page >> 4 & 1) * 256;
    bl = 0;
    draw_wait();
    draw_stat[2]++;
    convert(t, tx, ty, (int)(t->patch & 255), (int)(t->patch >> 8 & 255), (int)(t->patch >> 16 & 15), t->px0, t->py, 0);
    live(t);
    if (loaded == t) loaded = 0;
}

static void prepared(const uint32_t *f, int corners, uint32_t dx, uint32_t dy)
{
    uint32_t what = (f[3] >> 16 & 0xFF00) | f[6] >> 24, how;
    if (layer_on) layer_end();
    Tile *t = &tiles[what & 511];
    if ((t->turn & 31) != (what >> 9 & 31)) { /* its place was given away since: only when there was no other for one of the same picture */
#ifdef R64_FOUR
        unsigned i = gone_n, k = 0;
        do { if (k++ == GONE || !i || gone[(i - 1) % GONE].used + 3 < now) { draw_stat[5]++; DROPPED(what); return; } i--; } while (gone[i % GONE].what != (what & 0x3FFF));
        {
            const uint32_t patch = gone[i % GONE].patch, page = gone[i % GONE].page, kind = patch >> 20 & 15, by = patch >> 16 & 15;
            const int u = (int)(patch & 255), v = (int)(patch >> 8 & 255);
            bl = 0;
            t = &tiles[tile_for(page & 0x19F, page >> 9 & 0x7FFF, u, v, u + (kinds[kind].w << by) - 1, v + (kinds[kind].h << by) - 1) - tiles];
            AGAIN();
        }
#else
        draw_stat[5]++; return;
#endif
    }
    if (!t->live) remake(t);
    t->used = now;
#define AT(k) ((f[3 * (k) + 1] & 0xFFFF0000) + dx) | ((f[3 * (k) + 1] + dy) & 0xFFFF)
    if (run && run_room()) {
        uint32_t xy[4], rgba[4], st[4];
        int k, m = kinds[t->kind].depth == 2 ? 6 : 2;
        for (k = 0; k < 3 || k < corners; k++) { xy[k] = AT(k); rgba[k] = f[3 * k] << 8 | 255; st[k] = f[3 * k + 2]; }
        run_add(m, t, t->page >> 9 & 0x7FFF, xy, rgba, st, 0);
        if (corners == 4) run_add(m, t, t->page >> 9 & 0x7FFF, xy, rgba, st, 3);
        texpage = (t->page & 0x19F) | (what >> 14) << 5;
        return;
    }
    draw_flush();
    texpage = (t->page & 0x19F) | (what >> 14) << 5;
    bl = 0;
    set_mode(kinds[t->kind].depth == 2 ? 6 : 2);
    use(t);
    how = TEXTURED | t->kind;
    rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 0, high((AT(0))), 0, f[0] << 8 | 255, f[2], 0x10000, 0x10000);
    rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 32, high((AT(1))), 0, f[3] << 8 | 255, f[5], 0x10000, 0x10000);
    rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 64, high((AT(2))), 0, f[6] << 8 | 255, f[8], 0x10000, 0x10000, CMD(RDPQ_CMD_TRIANGLE) | how);
    if (corners == 4) rspq_write(RDPQ_OVL_ID, RDPQ_CMD_TRIANGLE_DATA, 0, high((AT(3))), 0, f[9] << 8 | 255, f[11], 0x10000, 0x10000, CMD(RDPQ_CMD_TRIANGLE) | how);
    busy = 1;
}
void draw_prepared(const uint32_t *f, int corners, int off_x, int off_y)
{
    OPEN();
    if (draw_hidden) return;
    uint32_t t = C0_COUNT();
    prepared(f, corners, (uint32_t)off_x << 18, (uint32_t)(off_y + top) * 4);
    draw_stat[0] += C0_COUNT() - t;
    draw_stat[1]++;
}

void draw_command(const uint32_t *f, int n, int off_x, int off_y, int clip_x, int clip_y)
{
    OPEN();
    if (draw_hidden && f[0] >> 24 != 0xE1 && f[0] >> 29 != 4) return; /* all but the texture page and the copies, which others count on */
    uint32_t t = C0_COUNT();
    command(f, n, off_x, off_y, clip_x, clip_y);
    draw_stat[0] += C0_COUNT() - t;
    draw_stat[1]++;
}

/* The scenery, whose geometry and triangles the second processor does by itself (rsp_scene.S). Here: what
 * a record holds besides the corners, and sending the lists.
 * A record stands for a tile, so whoever uses the one needs the other: still says if it is there yet.
 * Between choosing the polygons and drawing them the game may go on to the next picture: hence now + 1.
 * ponytail: if one picture needs more tiles than there are, some polygons show another's texture. */
DEFINE_RSP_UCODE(rsp_scene);
static uint32_t scene_overlay;
#ifdef R64_FIRST_GAMES
#define scene_twin rsp_scene /* one height only */
#else
/* The same program twice for the SDK, each with its own data: they say how much bigger a picture is, and the pictures waiting may be of both heights. */
static rsp_ucode_t scene_twin;
static void scene_turn(void) { scene_overlay = run_overlay = scene_overlays[draw_tall != draw_most]; }
#endif

/* The modes these two programs use, as they know them: a number from 0 to 9, at 8 in a record's how. */
static uint32_t modes[10][6]; /* the commands for each: wait, colours, the rest */

static uint32_t scene_make(SceneRecord *r, const uint32_t *f, int corners)
{
    uint32_t page = texpage, tag;
    int k, mode_needed;
    Corner p[4];
    const Tile *t;
    allow_overbright = 1;
#ifndef R64_FIRST_GAMES
    may_be_picture = 1;
#endif
    t = make_up(f, corners, f[0] >> 24 & 4 ? 3 : 2, p, &mode_needed);
#ifndef R64_FIRST_GAMES
    may_be_picture = 0;
    if (t && t->many && bl) as_picture(corners, p);
#endif
    allow_overbright = 0;
    texpage = page; /* that one is the drawing commands' */
    for (k = 0; k < corners; k++) { r->rgba[k] = p[k].rgba; r->st[k] = p[k].st; }
    r->how = (uint16_t)((t ? TEXTURED | t->kind : SHADED) | mode_code(mode_needed) << 3);
    if (!t) return ~0u;
    tag = f[0] >> 25 & 1 ? 0x7FFF : f[2] >> 16 & 0x7FFF; /* which palette, not to load it twice in a row; one for a see-through polygon is made to its measure */
    r->quad = (uint16_t)(tag << 1 | (corners == 4));
    r->tile = PhysicalAddr(t->texels);
    tiles[t - tiles].used = now + 1;
    return (uint32_t)(t - tiles) | (uint32_t)t->turn << 9;
}

#ifndef R64_FIRST_GAMES
/* A record's colours for an effect that the second processor works out (SceneEffect): the game's own, not doubled yet. Where
 * light is added or taken (paint), how much is in the fourth value, and that is what the effect changes. */
static void scene_raw(SceneRecord *r, uint32_t what, const uint32_t *f, int corners)
{
    int textured = f[0] >> 26 & 1, step = textured ? 3 : 2, k;
    const Tile *t = textured ? &tiles[what & 511] : 0;
    int mixed = textured && (f[0] >> 25 & 1) && !t->solid, adds = mixed ? f[5] >> 21 & 3 : 0; /* (no scenery without texture is see-through) */
    if (r->how & 0x40) r->how ^= r->how & 8 ? 0x50 : 0x48; /* not modes 8 and 9, which double too (to 1 and 3): the effect stops at white and those may go past it */
    if (adds) r->how |= SCENE_LIT_ALPHA;
    if (adds == 3 || (adds && t->many)) return; /* a quarter of it: no level has one with an effect. As painted, near enough */
    if (textured && !(mixed && t->twice)) r->how |= SCENE_LIT_TWICE;
    for (k = 0; k < corners; k++) {
        uint32_t c = f[k * step], red = c & 255, green = c >> 8 & 255, blue = c >> 16 & 255;
        if (adds) {
            red = red * t->hue[0] / 255; green = green * t->hue[1] / 255; blue = blue * t->hue[2] / 255;
            if (green > red) red = green;
            r->rgba[k] = (r->rgba[k] & ~255u) | (red > blue ? red : blue);
        } else r->rgba[k] = red << 24 | green << 16 | blue << 8 | (r->rgba[k] & 255);
    }
}
#endif

static int scene_still(uint32_t what)
{
    Tile *t;
    if (what == ~0u) return 1; /* no texture */
    t = &tiles[what & 511];
    if (!t->live || t->turn != what >> 9) return 0;
    t->used = now + 1;
    return 1;
}

/* What the second processor reads of a picture besides the items: the start of the object's block is the same. */
typedef struct {
    int16_t view[16], place[8][4];
    uint32_t modes[10][6], heads, ready;
    uint32_t effect, unused;
} View;
static int half = 2; /* a pixel: on average what cutting to whole pixels takes; 0 when they are cut */
static void view_of(int16_t *v, const int32_t *view, uint32_t screen)
{
    int i;
    for (i = 0; i < 4; i++) { v[2 * i] = (int16_t)view[i]; v[2 * i + 1] = (int16_t)(view[i] >> 16); }
    v[8] = (int16_t)view[4];
    v[9] = (int16_t)((view[5] & 0xFFFF) >> 1);
    v[10] = (int16_t)(view[5] >> 8 & 255); v[11] = (int16_t)(view[5] << 8);
    v[12] = (int16_t)((view[6] >> 14) - half); v[13] = (int16_t)((view[7] >> 14) - half);
    v[14] = (int16_t)(screen << 2); v[15] = (int16_t)(screen >> 16 << 2);
}

/* The objects' triangles on their way from one program to the other: for each of two pictures (a third one is not begun
 * before the first is sent), the chains of the table, then the triangles, 48 bytes each. */
enum { HEADS_BYTES = 0x800 * 2, READY_BYTES = OBJECT_DRAWN * 48 };
static uint8_t *ready;

static void scene_draw(Scene *s, int end, int slot, int off_x, int off_y)
{
    OPEN();
    if (draw_hidden) return;
    /* One for each list on its way. Nobody asks whether the second processor has read the oldest, and nobody needs to: there are
     * three pictures in memory, and the one this list is for was only free once an older one was on the screen, so all of
     * that one's list had been read. True as long as a picture has one list of scenery; the lists in world.c count on it too. */
    static View views[3] __attribute__((aligned(16)));
    static int turn;
    uint32_t t = C0_COUNT();
    if (layer_on) layer_end();
    draw_flush();
    if (!s->begun) {
        View *v;
        turn = (turn + 1) % 3;
        s->begun = turn + 1;
        v = &views[turn];
        view_of(v->view, s->view, s->screen);
        memcpy(v->place, s->place, sizeof v->place);
        memcpy(v->modes, modes, sizeof v->modes);
        v->heads = s->objects ? PhysicalAddr(ready + (s->turn & 1) * (HEADS_BYTES + READY_BYTES)) : 0;
        v->ready = v->heads + HEADS_BYTES;
        v->effect = s->effect ? PhysicalAddr(s->effect) : 0;
        if (s->effect) data_cache_hit_writeback((void *)(uintptr_t)s->effect, sizeof *s->effect);
        data_cache_hit_writeback(v, sizeof *v);
        data_cache_hit_writeback(s->items + s->first, (unsigned long)(s->end - s->first) * 4);
    }
    if (mode == 1) set_mode(0); /* fills have their own idea of where the picture ends */
    rspq_write(scene_overlay, 0, PhysicalAddr(&views[s->begun - 1]), PhysicalAddr(s->items + s->first), end - s->first, pair(off_x * 4, (off_y + top) * 4), pair(s->slot, slot));
    mode = -1;
    busy = 1;
    loaded = 0;
    draw_stat[1] += (uint32_t)(end - s->first);
    draw_stat[0] += C0_COUNT() - t;
}

/* The objects (rsp_object.S). The texture of a triangle, with the fog's colour as that texture would have it. */
DEFINE_RSP_UCODE(rsp_object);
static uint32_t object_overlay;

#ifdef R64_FIRST_GAMES
#define MANY_OF(t) ((t) && (t)->many)
#else
#define MANY_OF(t) 0
#endif
#ifndef R64_FIRST_GAMES
#define LIFTED(t) ^ ((t)->lift != 128 ? 0x4000 : 0) /* a palette that is not the scenery's of the same place. All of them are in the lower half of video memory, so this names none */
#else
#define LIFTED(t)
#endif
static void object_texture(ObjectTexture *o, uint32_t code, const uint32_t *uv, uint32_t far, uint32_t *tint)
{
    uint32_t f[9], page = texpage, w;
    int k, m, step = code & 4 ? 3 : 2;
    Corner p[4];
    const Tile *t;
    if (!(code & 4)) texpage = uv[1] >> 16 & 0x1FF; /* how to mix: with a texture, make_up looks there itself */
    for (k = 0; k < 3; k++) { f[k * step] = far; f[k * step + 1] = 0; if (code & 4) f[k * step + 2] = uv[k]; }
    f[0] |= (code & 255) << 24;
#ifdef R64_SECOND_GAME
    allow_overbright = 2; /* its splinters and insects are grey textures in colours up to twice as bright: all its solid objects are drawn that way */
#endif
    if (code & 0x100) allow_overbright = 2; /* polished: their glints */
#ifndef R64_FIRST_GAMES
    doubled_later = 1;
    lifting = (code & 0x304) == 4;
#endif
#ifdef LIGHT_LAYER
    ramp = true_light = code >> 9 & 1; /* hand_object: for the layer */
#endif
    t = make_up(f, 3, step, p, &m);
#ifdef LIGHT_LAYER
    ramp = true_light = 0;
#endif
#ifndef R64_FIRST_GAMES
    doubled_later = lifting = 0;
#endif
    allow_overbright = 0;
    for (k = 0; k < 3; k++) o->st[k] = p[k].st;
    o->far = p[0].rgba;
    o->tints = bl && (texpage & 0x20) && !MANY_OF(t) ? 0 : ~0u; /* light: paint has put how much there is in "a" and left the colour at its brightest. Fog on both would dim it twice */
    if (code & 0x400) { if (!t) m = 8; o->far = 0; o->tints = 0; } /* veiled: its own colours, and the fog takes from how much of them there is */
    w = (uint32_t)(!t ? 0 : code & 2 ? 0x7FFF << 1 : ((uv[0] >> 16 & 0x7FFF) LIFTED(t)) << 1) << 16 | (t ? TEXTURED | t->kind : SHADED) | (uint32_t)CODE(m, t) << 3 | LATER;
#ifdef LIGHT_LAYER
    if (code & 0x200 && !t) w = (w & ~0x78u) | 7 << 3; /* layer_init */
#endif
    o->tag = (uint16_t)(w >> 16); o->how = (uint16_t)w;
    o->tile = t ? PhysicalAddr(t->texels) : 0;
    o->what = t ? (uint32_t)(t - tiles) | (uint32_t)t->turn << 9 : ~0u;
    *tint = !bl ? 0 : !t ? 1 : MANY_OF(t) ? 3 << 28 : 1 | (t->twice & 1u) << 1 | (texpage >> 5 & 3) << 2 | (uint32_t)(t->hue[0] >> 1) << 4 | (uint32_t)t->hue[1] << 11 | (uint32_t)t->hue[2] << 19;
#ifdef LIGHT_LAYER
    if (code & 0x200 && t && !(t->page & RAMP_KEY && t->pale)) *tint = 0; /* solid texels in it: not only light */
#endif
    if (t) tiles[t - tiles].used = now + 1;
    texpage = page;
}

static void object_paint(uint32_t *rgba, const uint32_t *colors, uint32_t code, const uint32_t *uv, const ObjectTexture *o)
{
    const Tile *t = o->what == ~0u ? 0 : &tiles[o->what & 511];
    uint32_t page = texpage;
    Corner p[3];
    int k;
    texpage = uv[1] >> 16 & 0x1FF;
    bl = (code & 2) && !(t && t->solid);
#ifdef R64_SECOND_GAME
    overbright = t && !bl; /* as object_texture chose */
#else
    overbright = t && !bl && (code & 0x100); /* the same */
#ifndef R64_FIRST_GAMES
    doubled_later = 1;
#endif
#endif
#ifdef LIGHT_LAYER
    true_light = code >> 8 & 2;
#endif
    if (colors[0] == colors[1] && colors[1] == colors[2]) rgba[0] = rgba[1] = rgba[2] = paint(colors[0], (int)(code & 4), t);
    else {
        for (k = 0; k < 3; k++) p[k].rgba = paint(colors[k], (int)(code & 4), t);
        same_light(p, 3);
        for (k = 0; k < 3; k++) rgba[k] = p[k].rgba;
    }
    if ((code & 0x404) == 0x404) for (k = 0; k < 3; k++) rgba[k] |= 255; /* veiled: see object_texture */
#ifdef LIGHT_LAYER
    true_light = 0;
#endif
#ifndef R64_FIRST_GAMES
    doubled_later = 0;
#endif
    texpage = page;
}

/* The hero's shadow is an object whose triangles go to a list of its own, for shadow_surf. The lists of a picture, all short of
 * one of the 64-byte pieces that rsp_object.S brings of a table; the triangles are among those of its objects. */
enum { SHADOWS = 32 };
static uint16_t (*shadow_heads)[SHADOWS];  /* of two pictures */
static View *run_seen;                     /* what rsp_scene.S wants to know of the triangles in runs */
static View *shadow_view;                  /* and what rsp_scene.S wants to know of each */
static ObjectTexture *shadow_texture;      /* none */
static int object_draw(Scene *s, const ObjectCall *o);
static __attribute__((unused)) uint32_t shadow_list(Scene *s) /* its number, from 1 in each picture, and in which half */
{
    static uint32_t turn, n;
    unsigned i;
#ifndef LIGHT_LAYER /* the lists are the lights' too */
    if (!shadow_fits) return 0;
#endif
    if (!s->objects) { ObjectCall none; memset(&none, 0, sizeof none); if (!object_draw(s, &none)) return 0; s->objects++; } /* it empties the table */
    if (turn != s->turn) { turn = s->turn; n = 0; for (i = 0; i < sizeof *shadow_heads / 8; i++) ((Eight *)(void *)shadow_heads[turn & 1])[i] = 0; }
    if (n == SHADOWS - 1) return 0;
    return (turn & 1) << 8 | ++n;
}
static __attribute__((unused)) void shadow_out(uint32_t list, int off_x, int off_y, int clip_x0, int clip_y0, int clip_x1, int clip_y1)
{
    OPEN();
    int n = (int)(list & 255);
    if (!shadow_px || !sh_valid || clip_x0 != sh_x || clip_y0 != sh_y || clip_x1 != sh_x + 63 || clip_y1 != sh_y + 63) { shadow_fits = 0; return; }
    if (!sh_active) shadow_begin();
    draw_flush();
    if (mode == 1) set_mode(0); /* as in scene_draw */
    rspq_write(run_overlay, 0, PhysicalAddr(&shadow_view[list >> 8]), 0, 0, 
        (draw_wide != 4 || draw_tall != 1) /* the lowest bit: these stay as they are (rsp_scene.S) */ + pair((off_x - sh_x) * 4, (off_y - sh_y) * 4), pair(n - 1, n));
    mode = -1;
    busy = 1;
    loaded = 0;
}

#ifdef R64_FIRST_GAMES
#define BASE(place, back) ((uint32_t)(place))
#else
#define BASE(place, back) ((uint32_t)(place) << 16 | (uint32_t)(0x7FF - (back))) /* and the nearest place it may come to */
#endif
#ifdef LIGHT_LAYER
#include "light_layer.h"
#endif

/* One colour for the whole triangle: the third game's polished things, some 300 a picture. What object_paint does, without leaving
 * anything in memory for paint to find */
static uint32_t object_paint_one(uint32_t colour, uint32_t code, uint32_t uv, const ObjectTexture *o)
{
#ifdef R64_FIRST_GAMES
    uint32_t c[3] = { colour, colour, colour }, words[3] = { 0, uv, 0 };
    object_paint(c, c, code, words, o);
    return c[0];
#else
    const Tile *t = o->what == ~0u ? 0 : &tiles[o->what & 511];
    int solid = !(code & 2) || (t && t->solid);
    return painted(colour, (int)(code & 4), t, solid ? -1 : (int)(uv >> 21) & 3, t && solid && (code & 0x100), 1);
#endif
}

static uint32_t surface_turn = 0u - 3, surface_most; /* the last picture with one (below), and the triangles kept for it */
static int object_draw(Scene *s, const ObjectCall *o)
{
    static int16_t block[56] __attribute__((aligned(16)));
    int32_t view[8], far_away[3];
    uint32_t at, *w = (uint32_t *)(void *)&block[24], place;
    int i;
    for (i = 0; i < 3; i++) far_away[i] = (int32_t)gte_read(32 + 5 + i);
    for (i = 0; i < 3; i++) if (far_away[i] != (int16_t)far_away[i]) return 0;
    for (i = 0; i < 5; i++) view[i] = (int32_t)gte_read(32 + i);
    view[5] = (int32_t)gte_read(32 + 26); view[6] = (int32_t)gte_read(32 + 24); view[7] = (int32_t)gte_read(32 + 25);
#ifdef LIGHT_LAYER
    uint32_t screen = o->screen;
    if (o->light) { /* half as wide: light_layer.h */
        view[0] = (int32_t)(((uint32_t)view[0] & 0xFFFF0000) | (uint16_t)((int16_t)view[0] >> 1));
        view[0] = (view[0] >> 17 << 16) | (view[0] & 0xFFFF);
        view[1] = (int32_t)(((uint32_t)view[1] & 0xFFFF0000) | (uint16_t)((int16_t)view[1] >> 1));
        far_away[0] >>= 1; view[6] >>= 1; screen = (screen & 0xFFFF0000) | (screen & 0xFFFF) >> 1;
    }
#else
#define screen o->screen
#endif
    view_of(block, view, screen);
    for (i = 0; i < 3; i++) { block[16 + i] = (int16_t)far_away[i]; block[19 + i] = (int16_t)o->origin[i]; }
    block[22] = (int16_t)(o->average << 5);
    block[23] = (int16_t)(o->fade || o->fog > 0xFFF ? 0xFFFF : o->fog << 4);
    for (i = 0; i < 2; i++) w[i] = BASE(o->base[i] > 32767 ? 32767 : o->base[i], i ? o->back : 0);
    block[14] = (int16_t)o->level;
#ifndef R64_FIRST_GAMES
    block[15] = (int16_t)(straight ? (uint32_t)(uint16_t)block[9] * (uint16_t)block[22] >> 16 : 0); /* NEAREST, in the depths' own units (none for a shadow: it has no texture) */
#endif
    w[2] = o->side; w[3] = screen << 18 | (screen >> 14 & 0xFFFC);
#undef screen
    at = PhysicalAddr(object_hooks.memory);
    w[4] = at + o->pose[0]; w[5] = at + o->pose[1]; w[6] = at + o->faces; w[7] = at + o->textures;
    w[8] = PhysicalAddr(ready + (s->turn & 1) * (HEADS_BYTES + READY_BYTES)); w[9] = w[8] + HEADS_BYTES;
    w[10] = (uint32_t)(o->n_corners + 7) / 8; w[11] = (uint32_t)o->n_faces;
    w[12] = !s->objects;
    if (o->shadow) { w[0] = w[1] = BASE(o->shadow & 255, 0); w[7] = PhysicalAddr(shadow_texture); w[8] = PhysicalAddr(shadow_heads[o->shadow >> 8]); }
    w[13] = (uint32_t)(o->cut != 0) << 16 | (OBJECT_DRAWN - (s->turn - surface_turn < 3 ? surface_most : 0)); /* CUT and MOST: the land or the sea has the rest */
    w[14] = (uint32_t)(uint16_t)o->up[0] << 16 | (uint16_t)o->up[1]; w[15] = (uint32_t)(uint16_t)o->up[2] << 16 | (o->fade != 0);
#ifdef LIGHT_LAYER
    if (o->light) { light_block(o->light, block); block[15] = 0; } /* the layer's modes know of no depths */
#endif
    place = object_passing(s->turn, sizeof block);
    for (i = 0; i < (int)sizeof block / 8; i++) ((Eight *)(void *)(object_hooks.memory + place))[i] = ((const Eight *)(const void *)block)[i];
    rspq_write(object_overlay, 0, at + place);
    return 1;
}

#ifndef R64_FIRST_GAMES
/* The land and the sea of the third game's open levels (rsp_surface.inc). Their triangles share the objects' memory: from
 * its end, LAND_DRAWN or SEA_DRAWN of them, and the objects of such a picture have less. (The first picture of a level does not know
 * yet: if its objects came that far, some of them would show pieces of the other.) */
DEFINE_RSP_UCODE(rsp_land);
DEFINE_RSP_UCODE(rsp_sea);
static uint32_t surface_overlay[2];
typedef struct {
    int16_t view[16], ramp[8], fade[8], up, mix;
    uint16_t first, last, behind, ahead, each, round;
    uint32_t heads, ready, screen, lines, size, pitch, second, along_x, how, tile, colour;
    uint16_t whose, nearest;
} SurfaceBlock;
typedef struct { uint32_t at; int16_t fixed; uint8_t begin, end, from, to; uint16_t index; union { struct { uint16_t row, column; } land; uint32_t coast; } u; } SurfaceLine;
typedef struct { uint32_t cap, solid, mixed, tile, st[4]; } SurfacePattern; /* cap: the brightest a corner can be (red, green, blue, and 255) in the mode that doubles, see paint */
_Static_assert(sizeof(SurfaceBlock) == 128 && sizeof(SurfaceLine) == 16 && sizeof(SurfacePattern) == 32, "rsp_surface.inc knows them by heart");
static const uint32_t *in_game(uint32_t a) { return (const uint32_t *)(const void *)(ram + (a & (RAM_SIZE - 1))); }
static uint32_t surface_map(uint32_t a, int n, uint32_t turn) /* a map of n by n words, for the second processor: where it is */
{
#ifdef R64_POOL /* its pieces are anywhere, and may not be there: a copy for this picture */
    uint32_t k = object_passing(turn, (uint32_t)(n * n * 4)), i;
    const uint32_t *from = in_game(a);
    uint32_t *to = (uint32_t *)(void *)(object_hooks.memory + k);
    for (i = 0; i < (uint32_t)(n * n); i++) to[i] = from[i];
    return PhysicalAddr(object_hooks.memory) + k;
#else
    (void)turn;
    data_cache_hit_writeback(in_game(a), (unsigned long)(n * n * 4));
    return guest_physical(in_game(a));
#endif
}

/* The land's 64 patterns, for each of the four ways the game walks it: a tile each, solid or, far away, mixed with what is behind. */
static const SurfacePattern *land_patterns(const Surface *o)
{
    static SurfacePattern known[64] __attribute__((aligned(8)));
    static struct { uint32_t uv; uint16_t tile, turn; } from[64];
    const uint32_t *w = in_game(o->patterns) + (o->back + !o->along_x * 2) * 256;
    int i, k;
    bl = 0;
    for (i = 0; i < 64; i++, w += 4) {
        uint32_t uv = w[1] ^ w[2] << 3 ^ w[3] << 7 ^ w[3] >> 9;
        Tile *t = &tiles[from[i].tile];
        if (from[i].uv != uv || !t->live || t->turn != from[i].turn) {
            uint32_t c[4] = { w[1] & 0xFFFF, w[2] & 0xFFFF, w[3] & 0xFFFF, w[3] >> 16 };
            int u0 = 255, v0 = 255, u1 = 0, v1 = 0, s;
            for (k = 0; k < 4; k++) {
                int u = (int)(c[k] & 255), v = (int)(c[k] >> 8);
                if (u < u0) u0 = u;
                if (u > u1) u1 = u;
                if (v < v0) v0 = v;
                if (v > v1) v1 = v;
            }
            t = &tiles[tile_for(w[2] >> 16 & 0x1FF, w[1] >> 16, u0, v0, u1, v1) - tiles];
            if (kinds[t->kind].depth == 2) return 0; /* no palette: never seen, and the program does not know that mode */
            s = (int)(t->patch >> 16 & 15);
            for (k = 0, known[i].cap = 255; k < 3; k++) known[i].cap |= (t->bright[k] > 184 ? 184u * 255u / t->bright[k] : 255u) << (24 - 8 * k);
            for (k = 0; k < 4; k++) known[i].st[k] = pair(((int)(c[k] & 255) - (int)(t->patch & 255)) * 32 >> s, ((int)(c[k] >> 8) - (int)(t->patch >> 8 & 255)) * 32 >> s);
            known[i].tile = PhysicalAddr(t->texels);
            known[i].solid = (w[1] >> 16 & 0x7FFF) << 17 | TEXTURED | t->kind | (uint32_t)mode_code(tex_mode(t, 2)) << 3;
            known[i].mixed = (w[1] >> 16 & 0x7FFF) << 17 | TEXTURED | t->kind | (uint32_t)mode_code(tex_mode(t, 2) | 8) << 3;
            from[i].uv = uv; from[i].tile = (uint16_t)(t - tiles); from[i].turn = t->turn;
        }
        t->used = now + 1;
    }
    return known;
}

/* The sea's texture, 64 by 64 in 256 colours, only ever adds light. Elsewhere such a texture becomes amounts of one colour of
 * light (see paint), but a sea at sunset is red here and blue there. So this one keeps its colours, and the amount of light, all of
 * it in the corners, is how much of the sea covers what is behind: over black, and there is little else under the sea, the same sum.
 * With its palette only 64 by 32 fit in the hardware: every other row. */
static const Tile *sea_tile(const Surface *o)
{
    static Tile *t;
    static uint16_t turn;
    const uint32_t *w = in_game(o->patterns);
    uint32_t page = w[2] >> 16 & 0x1FF, clut = w[1] >> 16, key = (page & 0x19F) | clut << 9;
    int u0 = (int)(w[1] & 255), v0 = (int)(w[1] >> 8 & 255), i, j, tx = (int)(page & 15) * 64, ty = (int)(page >> 4 & 1) * 256, cx = (int)(clut & 0x3F) * 16, cy = (int)(clut >> 6 & 0x1FF);
    if (!t || !t->live || t->turn != turn || t->page != key) {
        uint64_t v = 0;
        if ((page >> 7 & 3) != 1) return 0;
        t = place(1);
        turn = t->turn;
        draw_stat[2]++;
        t->page = key; t->patch = 1u << 24; /* nobody else finds it */
        t->kind = 1; t->hash = (uint8_t)(key >> 3); t->next = first[t->hash]; first[t->hash] = (int16_t)(t - tiles);
        t->x0 = (uint16_t)(tx + u0 / 2); t->x1 = (uint16_t)(t->x0 + 33); t->y0 = (uint16_t)(ty + v0); t->y1 = (uint16_t)(t->y0 + 64);
        t->px0 = (uint16_t)cx; t->px1 = (uint16_t)(cx + 256); t->py = (uint16_t)cy;
        t->solid = t->twice = t->pale = t->many = 0;
#ifndef R64_FIRST_GAMES
        t->lift = 128;
#endif
        live(t);
        const uint16_t *colours = gpu_part(1, cy, cx, 256);
        for (j = 0; j < 32; j++) for (i = 0; i < 64; i++) {
            v = v << 8 | (gpu_part(0, ty + v0 + j * 2, tx + u0 / 2, 33)[(tx + (u0 + i) / 2) & (VW - 1)] >> (((u0 + i) & 1) * 8) & 255);
            if ((i & 7) == 7) ((uint64_t *)t->texels)[j * 8 + i / 8] = v;
        }
        for (i = 0; i < 256; i++) {
            v = v << 16 | pixel(colours[(cx + i) & (VW - 1)], 0, 0);
            if ((i & 3) == 3) t->palette[i >> 2] = v;
        }
    }
    t->used = now + 1;
    return t;
}

#ifdef CHECK_SURFACE
/* EXTRA="-DCHECK_SURFACE -DSTRAIGHT=0" (otherwise the corners come with the nearest first): what the second processor has left in memory against the same worked out in plain C, for every
 * triangle: places on the screen (a pixel and a half, the original's being whole, and what two units more or less are at that
 * distance: the waves here are not cut to whole heights), how much is left of each corner, and how many. */
#include "surface_ref.h"
static struct { const Ready *at, *end; unsigned made, found, edge, missing, wide, bright, wraps, worst, pictures; } check;
static int apart(uint32_t a, uint32_t b) { int d = (int16_t)a - (int16_t)b; return d < 0 ? -d : d; }
static void check_triangle(const Surface *o, const RefCorner *a, const RefCorner *b, const RefCorner *c)
{
    const RefCorner *p[3] = { a, b, c };
    const Ready *r;
    int x0 = 9999, x1 = -9999, y0 = 9999, y1 = -9999, k;
    for (k = 0; k < 3; k++) {
        int x = (int16_t)p[k]->xy, y = (int32_t)p[k]->xy >> 16;
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    if (x1 - x0 > 1023 || y1 - y0 > 511) { check.wide++; return; }
    check.made++;
    for (r = check.at; r < check.end && r < check.at + 8; r++) {
        const uint32_t xy[3] = { r->xy0, r->xy1, r->xy2 };
        int most = 0, fade = 0;
        for (k = 0; k < 3; k++) {
            int dx = apart(xy[k] >> 16, (p[k]->xy & 0xFFFF) * 4), dy = apart(xy[k], (p[k]->xy >> 16) * 4), da = (int)(r->rgba[k] & 255) - (int)(o->sea ? p[k]->amount * 2 : p[k]->amount * 255 / 128);
            { int near = p[k]->z ? (int)(8 * (gte_read(32 + 26) & 0xFFFF) / p[k]->z) : 16; dx -= near; dy -= near; }
            if (dx > most) most = dx;
            if (dy > most) most = dy;
            if (da < 0) da = -da;
            if (da > fade) fade = da;
        }
        if (most > 6 || fade > 6) continue;
        if ((unsigned)most > check.worst) check.worst = (unsigned)most;
        check.found++;
        if ((r->tag_how >> 3 & 15) >= 8) { /* the mode that doubles: past one and a half it goes round */
            const Tile *t = tiles;
            while (t < tiles + TILES && PhysicalAddr(t->texels) != (r->tile & 0xFFFFFF)) t++;
            check.bright++;
            for (k = 0; k < 9 && t < tiles + TILES; k++) if ((r->rgba[k / 3] >> (24 - 8 * (k % 3)) & 255) * t->bright[k % 3] >= 190u * 255u) { check.wraps++; break; }
        }
        check.at = r + 1;
        return;
    }
    if (x1 <= 1 || x0 >= (int)(o->screen & 0xFFFF) - 1 || y1 <= 1 || y0 >= (int)(o->screen >> 16) - 1) { check.edge++; return; } /* whether a cell there shows is a matter of quarters */
    if (check.missing++ < 8) debugf("surface: no triangle %d,%d %d,%d %d,%d (left %lX %lX %lX); the next one is %08lX %08lX %08lX, colours %08lX %08lX %08lX\n", (int)(int16_t)a->xy, (int)((int32_t)a->xy >> 16),
        (int)(int16_t)b->xy, (int)((int32_t)b->xy >> 16), (int)(int16_t)c->xy, (int)((int32_t)c->xy >> 16), a->amount, b->amount, c->amount, check.at->xy0, check.at->xy1, check.at->xy2, check.at->rgba[0], check.at->rgba[1], check.at->rgba[2]);
}
static void check_cell(const Surface *o, RefCorner *p, int slot, uint32_t what, uint32_t least, uint32_t w)
{
    (void)slot; (void)least; (void)w;
    if (what >= 4) { const uint8_t *h = ref_halves[what - 4]; check_triangle(o, what == 4 ? &p[3] : &p[h[0]], what == 4 ? &p[1] : &p[h[1]], what == 4 ? &p[2] : &p[h[2]]); return; }
    check_triangle(o, &p[0], &p[1], &p[2]);
    check_triangle(o, &p[3], &p[1], &p[2]);
}
static void surface_check(const Surface *o, const Ready *from)
{
    static unsigned written;
    const Ready *r;
    draw_wait();
    for (r = from; r < from + surface_most && r->next != 0xDEADBEEF; r++) {}
    check.at = from; check.end = r; written += (unsigned)(r - from);
    ref_cells_of(o, check_cell);
    if (++check.pictures % 30 == 0) debugf("surface check: %u pictures, %u triangles in memory, %u worked out in C (and %u too big for the original), %u found, %u not, besides %u right at the edge; %u brighter than their texture, %u of them too much; places at most %u quarters of a pixel away\n",
        check.pictures, written, check.made, check.wide, check.found, check.missing, check.edge, check.bright, check.wraps, check.worst);
}
#endif

static int surface_draw(Scene *s, const Surface *o)
{
    static struct { SurfaceBlock block; SurfaceLine line[SURFACE_LINES]; } b __attribute__((aligned(16)));
    SurfaceBlock *q = &b.block;
    const Eight *from;
    const SurfacePattern *patterns = 0;
    const Tile *t = 0;
    int32_t view[8], i, k, n = o->sea ? 32 : 64, cell = o->sea ? 0x100 : 0x400, along = o->along_x ? o->from_x : o->from_z, across = o->along_x ? o->from_z : o->from_x;
    uint32_t c_along = o->along_x ? o->cell_x : o->cell_z, c_across = o->along_x ? o->cell_z : o->cell_x, at, map, waves = 0, size;
    if (surface_turn == s->turn) return 0; /* one in a picture */
    for (i = 0; i < 3; i++) if (gte_read(32 + 5 + i)) return 0;
    if (o->sea) { if (!(t = sea_tile(o))) return 0; } else if (!(patterns = land_patterns(o))) return 0;
    surface_turn = s->turn; surface_most = o->sea ? SEA_DRAWN : LAND_DRAWN;
    if (!s->objects) { ObjectCall none; memset(&none, 0, sizeof none); if (!object_draw(s, &none)) return 0; s->objects++; } /* it empties the table */
    map = surface_map(o->map, n, s->turn);
    if (o->sea) waves = surface_map(o->waves, n, s->turn);

    size = sizeof b + (o->sea ? sizeof o->coast : 64 * sizeof *patterns);
    k = (int32_t)object_memory(size);
    at = PhysicalAddr(object_hooks.memory) + (uint32_t)k;
    for (i = 0; i < 5; i++) view[i] = (int32_t)gte_read(32 + i);
    view[5] = (int32_t)gte_read(32 + 26); view[6] = (int32_t)gte_read(32 + 24); view[7] = (int32_t)gte_read(32 + 25);
    view_of(q->view, view, o->screen);
    if (!o->along_x) for (i = 0; i < 9; i += 3) { int16_t x = q->view[i]; q->view[i] = q->view[i + 2]; q->view[i + 2] = x; }
    for (i = 0; i < 8; i++) { q->ramp[i] = (int16_t)(along + i * cell); q->fade[i] = o->sea ? 0x1800 : 0x5000; }
    q->up = (int16_t)(o->up * 2); q->mix = (int16_t)(o->mix * 8);
    q->first = (uint16_t)(OBJECT_DRAWN - surface_most); q->last = OBJECT_DRAWN;
    q->behind = o->back ? 16 : 0; q->ahead = o->back ? 0 : 16;
    q->each = o->along_x ? 4 : 8; q->round = (uint16_t)(n * q->each - 1);
    q->heads = PhysicalAddr(ready + (s->turn & 1) * (HEADS_BYTES + READY_BYTES)); q->ready = q->heads + HEADS_BYTES;
    q->screen = o->screen << 18 | (o->screen >> 14 & 0xFFFC);
    q->lines = at + sizeof b.block;
    q->size = o->along_x ? (uint32_t)n * 4 + 8 - 1 : (uint32_t)(n - 1) << 12 | (8 - 1);
    q->pitch = (uint32_t)n * 4;
    q->nearest = straight ? (uint16_t)q->view[9] : 0;
    q->second = o->sea ? waves - map : at + sizeof b;
    if (o->sea) {
        q->how = (t->page >> 9 & 0x7FFF) << 17 | TEXTURED | t->kind | (uint32_t)mode_code(10) << 3;
        q->tile = PhysicalAddr(t->texels); q->colour = 0xFFFFFF00;
        q->along_x = (uint32_t)o->along_x;
        q->whose = (uint16_t)(o->along_x ? o->back : !o->back);
    }
    for (k = 0; k < SURFACE_LINES; k++) {
        SurfaceLine *l = &b.line[k];
        int32_t r = o->back ? 48 - k : k, lo = 48, hi = -1;
        uint32_t m = (c_across + (uint32_t)r) & (uint32_t)(n - 1);
        for (i = k ? k - 1 : 0; i <= k && i < SURFACE_LINES - 1; i++) if (o->row[i][0] < o->row[i][1]) {
            if (o->row[i][0] < lo) lo = o->row[i][0];
            if (o->row[i][1] > hi) hi = o->row[i][1];
        }
        l->at = map + m * (o->along_x ? (uint32_t)n * 4 : 4);
        l->fixed = (int16_t)(across + r * cell);
        l->begin = l->end = l->from = l->to = 0;
        if (hi >= 0) { l->begin = (uint8_t)(lo >> 3); l->end = (uint8_t)((hi >> 3) + 1); }
        if (k) { l->from = o->row[k - 1][0]; l->to = o->row[k - 1][1]; }
        l->index = (uint16_t)((c_along & (uint32_t)(n - 1)) * q->each);
        if (o->sea) l->u.coast = at + sizeof b + (uint32_t)k * SURFACE_COLUMNS;
        else { /* the pattern of a cell goes by its first corner in the maps, one more along x: so the game's four tables come out the same */
            l->u.land.row = (uint16_t)(((c_across + (uint32_t)(o->back ? r + !o->along_x : r - o->along_x)) & 7) * 256);
            l->u.land.column = (uint16_t)(((c_along + l->from + (uint32_t)o->along_x) & 7) * 32);
        }
    }
    from = (const Eight *)(const void *)&b;
    for (i = 0; i < (int)size / 8; i++) {
        if (i == (int)sizeof b / 8) from = (o->sea ? (const Eight *)(const void *)o->coast : (const Eight *)(const void *)patterns) - i;
        ((Eight *)(void *)(object_hooks.memory + (at - PhysicalAddr(object_hooks.memory))))[i] = from[i];
    }
#ifdef CHECK_SURFACE
    {
        Ready *from = (Ready *)(void *)(ready + (s->turn & 1) * (HEADS_BYTES + READY_BYTES) + HEADS_BYTES) + q->first;
        draw_wait();
        for (i = 0; i < (int)surface_most; i++) from[i].next = 0xDEADBEEF;
        rspq_write(surface_overlay[o->sea], 0, at);
        surface_check(o, from);
        return 1;
    }
#endif
    rspq_write(surface_overlay[o->sea], 0, at);
    return 1;
}
#endif

/* From the next picture on, they are that much bigger. Nothing may be waiting to be drawn. The program for the scenery and all the triangles
 * grows their places by itself: the numbers are in its data, after the two that say where a place is cut, and that data is
 * read again every time another program has been running, as happens in each picture. */
static int16_t *scene_numbers(int twin)
{
    int16_t *d = (int16_t *)(twin ? scene_twin.data : rsp_scene.data), *end = (int16_t *)(twin ? scene_twin.data_end : rsp_scene.data_end);
    while (d < end && (d[0] != -4096 || d[1] != 4092)) d += 8;
    if (d >= end) fatal("rsp_scene.S has changed: where are its numbers?");
    return d;
}
void draw_size(int wide, int tall)
{
#ifdef R64_FIRST_GAMES
    (void)wide; (void)tall;
#else
    int i, k;
    draw_wide = wide; draw_tall = draw_most = draw_next = tall;
    for (k = 0; k < 2; k++) {
        int16_t *d = scene_numbers(k);
        d[4] = (int16_t)((wide - 4) << 14); d[6] = (int16_t)(k ? 1 : tall);
        for (i = 0; i < 3; i++) { d[8 + 2 * i] = d[4]; d[17 + 2 * i] = d[6]; }
        data_cache_hit_writeback(d, 64);
    }
    memset(shown, 0, sizeof shown); /* those are gone */
    memset(heights, 0, sizeof heights);
    drawing = 0;
#endif
}

/* How it looks, which the player chooses (page.c). Wobble: corners on whole pixels, as the original. Smooth: each pixel at a triangle's edge
 * is written with how much of it the triangle covers, and the chip that sends the picture to the screen mixes it with those beside it
 * (main.c asks it to). Nothing is read back for that, so painting costs the same. What is see-through leaves the number that was there. */
#ifndef R64_FIRST_GAMES
/* At the end of a picture. To smooth an edge the screen's chip mixes its dots with those above and below, and beyond the picture's first and last lines there is black:
 * wherever two triangles of the sky met there, a black dash. So the dots of those two lines are said to be whole: a strip of nothing at all over them, which
 * leaves every colour as it was. */
static __attribute__((noinline, optimize("Os"))) void draw_rim(void)
{
    if (!smooth_edges || !window_h) return;
    rdpq_sync_pipe();
    rdpq_set_mode_standard();
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    rdpq_set_prim_color(RGBA32(0, 0, 0, 0));
    rdpq_fill_rectangle(0, top * draw_tall, WIDER(screen_w), (top + 1) * draw_tall);
    rdpq_fill_rectangle(0, (top + window_h - 1) * draw_tall, WIDER(screen_w), (top + window_h) * draw_tall);
    mode = -1;
    busy = 1;
}
#endif
void draw_look(int wobble, int smooth)
{
    static const uint8_t used[] = { 0, 8, 2, 6, 10, 14, 26, 30, 34, 38 };
    unsigned i;
#ifdef R64_FIRST_GAMES
    enum { PROGRAMS = 1 };
#else
    enum { PROGRAMS = 2 };
#endif
    for (i = 0; i < PROGRAMS; i++) {
        int16_t *d = scene_numbers((int)i);
        d[7] = wobble ? -4 : -1;
#ifndef R64_FIRST_GAMES
        d[15] = (int16_t)straight;
#endif
        data_cache_hit_writeback(d, 32);
    }
    half = wobble ? 0 : 2;
    smooth_edges = smooth;
#ifdef LIGHT_LAYER
    if (lights != (object_hooks.light != 0)) { object_hooks.light = lights ? light_list : 0; objects_forget(); } /* the models' triangles were painted for the other way */
#endif
    for (i = 0; i < 64; i++) if (ready_modes[i]) ready_modes[i] = covered((int)i, ready_modes[i]);
    for (i = 0; i < sizeof used; i++) {
        const uint64_t colour = combiner(used[i]), other = ready_modes[used[i]];
        uint32_t *c = modes[mode_code(used[i])];
        c[2] = 0xFC000000 | ((uint32_t)(colour >> 32) & 0xFFFFFF); c[3] = (uint32_t)colour;
        c[4] = 0xEF000000 | ((uint32_t)(other >> 32) & 0xFFFFFF); c[5] = (uint32_t)other;
    }
    memcpy(run_seen->modes, modes, sizeof modes);
#if !defined R64_FIRST_GAMES && !defined LIGHT_LAYER /* there the lists have modes of their own, and nothing in them goes straight to the screen */
    for (i = 0; i < 2; i++) memcpy(shadow_view[i].modes, modes, sizeof modes);
#endif
    mode = -1;
}

void draw_scenes(void)
{
    static const uint8_t used[] = { 0, 8, 2, 6, 10, 14, 26, 30, 34, 38 };
    unsigned i;
#ifndef R64_FIRST_GAMES
    {
        const size_t bytes = (size_t)((uint8_t *)rsp_scene.data_end - (uint8_t *)rsp_scene.data);
        scene_twin = rsp_scene;
        scene_twin.data = memalign(16, bytes + 15);
        if (!scene_twin.data) fatal("no memory for the scenery's program");
        scene_twin.data_end = (uint8_t *)scene_twin.data + bytes;
        memcpy(scene_twin.data, rsp_scene.data, bytes);
        data_cache_hit_writeback(scene_twin.data, bytes);
    }
#endif
    draw_size(draw_wide, draw_tall);
    scene_overlay = rspq_overlay_register(&rsp_scene);
#ifndef R64_FIRST_GAMES
    scene_overlays[0] = scene_overlay;
    scene_overlays[1] = rspq_overlay_register(&scene_twin);
#endif
    scene_hooks.records = malloc_uncached_aligned(64, SCENE_RECORDS * sizeof(SceneRecord));
    if (!scene_hooks.records) fatal("no memory for the scenery's records");
    scene_hooks.records_at = PhysicalAddr(scene_hooks.records);
    scene_hooks.make = scene_make;
    scene_hooks.still = scene_still;
    scene_hooks.dropped = draw_wait;
#ifndef R64_FIRST_GAMES
    scene_hooks.raw = scene_raw;
#endif
    scene_hooks.draw = scene_draw;
    for (i = 0; i < sizeof used; i++) {
        uint32_t *c = modes[mode_code(used[i])];
        uint64_t other, colour = combiner(used[i]);
        set_mode(used[i]);
        other = ready_modes[used[i]];
        c[0] = CMD(RDPQ_CMD_SYNC_PIPE); c[1] = 0;
        c[2] = 0xFC000000 | ((uint32_t)(colour >> 32) & 0xFFFFFF); c[3] = (uint32_t)colour;
        c[4] = 0xEF000000 | ((uint32_t)(other >> 32) & 0xFFFFFF); c[5] = (uint32_t)other;
    }
    { /* the commands' triangles in runs */
        View *v = malloc_uncached_aligned(16, sizeof *v);
        uint16_t *heads = lasting(2 * RUN * 2);
        run = malloc_uncached_aligned(16, 2 * RUN * sizeof *run); /* (for a place that shares no line of the cache with anything else) */
        if (!v || !heads || !run) fatal("no memory for the triangles");
        data_cache_hit_writeback_invalidate(heads, 2 * RUN * 2);
        heads = UncachedAddr(heads);
        run = (Ready *)CachedAddr(run);
        memset(v, 0, sizeof *v);
        memcpy(v->modes, modes, sizeof v->modes);
        v->heads = PhysicalAddr(heads); v->ready = PhysicalAddr(run);
        for (i = 0; i < 2 * RUN; i++) heads[i] = (uint16_t)(i + 1);
        shadow_view = v; /* the shadows' begin as this one */
        run_seen = v; run_view = PhysicalAddr(v); run_overlay = scene_overlay;
    }
    object_overlay = rspq_overlay_register(&rsp_object);
    object_hooks.memory = malloc_uncached(OBJECT_MEMORY);
    ready = malloc_uncached(2 * (HEADS_BYTES + READY_BYTES));
    if (!object_hooks.memory || !ready) fatal("no memory for the objects");
#ifndef R64_FIRST_GAMES
    {
        View *v = malloc_uncached_aligned(16, 2 * sizeof *v + sizeof *shadow_heads * 2 + sizeof *shadow_texture);
        if (!v) fatal("no memory for the shadows");
        shadow_heads = (void *)(v + 2); shadow_texture = (void *)(shadow_heads + 2);
        for (i = 0; i < 2; i++) { v[i] = *shadow_view; v[i].heads = PhysicalAddr(shadow_heads[i]); v[i].ready = PhysicalAddr(ready + i * (HEADS_BYTES + READY_BYTES) + HEADS_BYTES); }
        shadow_view = v;
        memset(shadow_texture, 0, sizeof *shadow_texture);
        shadow_texture->tints = ~0u; shadow_texture->how = SHADED; shadow_texture->what = ~0u;
        object_hooks.shadow = shadow_list; object_hooks.shadow_out = shadow_out;
#ifdef LIGHT_LAYER
        object_hooks.shadow = own_shadow;
        layer_init(v, (const View *)UncachedAddr((void *)(uintptr_t)(run_view | 0x80000000u)));
#endif
    }
#endif
    object_hooks.texture = object_texture;
    object_hooks.paint = object_paint;
    object_hooks.paint_one = object_paint_one;
    object_hooks.draw = object_draw;
#ifndef R64_FIRST_GAMES
    surface_overlay[0] = rspq_overlay_register(&rsp_land);
    surface_overlay[1] = rspq_overlay_register(&rsp_sea);
    object_hooks.surface = surface_draw;
#endif
#ifdef R64_FIRST_GAMES
    extern void first_obj_init(uint8_t *, uint32_t, void (*)(int16_t *, const int32_t *, uint32_t),
                               void (*)(ObjectTexture *, uint32_t, const uint32_t *, uint32_t, uint32_t *)) __attribute__((weak));
    if (first_obj_init) first_obj_init(ready, HEADS_BYTES + READY_BYTES, view_of, object_texture);
#endif
}
