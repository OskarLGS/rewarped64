/* Light that adds, kept apart until it can be added (docs/09, "Light on a layer of its own"). Part of draw.c. Only when the player asks for
 * it (LIGHTS in page.c); otherwise everything is as the comment of paint says.
 *
 * What goes wrong when a big light is mixed straight into the picture is that one amount serves for red, green and blue: a red that
 * is full takes the ground's green and blue away with it. So the big lights are drawn on a second picture that starts black, where
 * there is nothing to take away, and then that one is added to the picture in one go, by the part of the hardware that does stop at
 * white in each colour: the one that puts textures together (the combiner), with both pictures as textures.
 *
 * Only the squares of 64 by 16 dots of the picture that a light touches are cleared and added. The layer is open while lights follow one another;
 * whatever else is to be drawn closes it (layer_end) and goes on top.
 * The layer has half the picture's columns, and the game's rows also when the picture has twice as many: light is soft, and the chip that paints
 * has that many fewer pixels to go through for every light. So it is drawn by that program for the scenery which leaves the height alone. */
#include "page.h" /* SCREEN_LINES */
#ifndef LIGHT_CELLS
#define LIGHT_CELLS 150
#endif
enum { LAYER_W = 320, LAYER_H = SCREEN_LINES /* the European game draws down to the last of its 256 */, CELL_W = 64 /* of the picture; half of it on the layer */, CELL_H = 16, LAYER_ROWS = 2 * LAYER_H / CELL_H,
       LAYER_SMALL = 2000,   /* pixels: a smaller light does not open it */
       LAYER_CELLS = LIGHT_CELLS };  /* squares in a picture of 512 by 240; from there on, the game's own commands stay out of it */
#define CELLS_MOST (LAYER_CELLS * draw_wide * draw_tall / 4)
#define LAYER_PROGRAM scene_overlays[draw_most != 1]
static surface_t layer;
static uint16_t touched[LAYER_ROWS];    /* a bit for each square of a row that has been made black */
/* And what follows the lights' View in memory. Not variables of their own: some bytes more among those of draw.c and everything after them falls
 * elsewhere in the data cache, 10 ms of a second in level file 05. */
typedef struct {
    uint64_t lit[2][10][8];             /* LIT (rsp_object.S) of the groups of lights of two pictures; never through the cache */
    uint16_t surely[LAYER_ROWS];        /* squares that have to be added whatever LIT says */
    uint32_t lists;                     /* the groups on the layer, a bit each, and which picture's */
    int down;                           /* where the last list was drawn: the next will be there too, or its LIT will not be looked at (so at first it may say anything) */
} LightMore;
#ifndef MORE /* test_draw.c */
#define MORE ((LightMore *)(uintptr_t)(0x80000000u + light_run_view + sizeof(View)))
#endif
#define LIT_OF(list, g) ((uint64_t *)UncachedAddr(MORE->lit[(list) >> 8][(g) - groups[(list) >> 8]]))
static uint32_t light_modes[10][6];     /* modes, for a list or a run that is for the layer: 1 to 6 are its own (light_code) */

/* Black, and to be added at the end: the squares under these places of the picture (the last ones included). */
static __attribute__((noinline, optimize("Os"))) void layer_cover(int x0, int y0, int x1, int y1, int sure)
{
    int row, x;
    if (x0 < 0) x0 = 0;
    if (y0 < top) y0 = top;
    if (x1 >= screen_w) x1 = screen_w - 1;
    if (y1 >= top + window_h) y1 = top + window_h - 1;
    if (x0 > x1) return;
    x0 = x0 * draw_wide / 4; x1 = x1 * draw_wide / 4; y0 *= draw_tall; y1 = y1 * draw_tall + draw_tall - 1;
    for (row = y0 / CELL_H; row <= y1 / CELL_H; row++) {
        uint32_t want = ((2u << x1 / CELL_W) - 1) & ~((1u << x0 / CELL_W) - 1);
        if (sure) MORE->surely[row] |= (uint16_t)want;
        want &= ~(uint32_t)touched[row];
        if (!want) continue;
        touched[row] |= (uint16_t)want;
        draw_flush();
        for (x = 0; want >> x; x++) if (want >> x & 1) {
            int from = x;
            while (want >> (x + 1) & 1) x++;
            box(from * CELL_W / 2, row * CELL_H / draw_tall, (x + 1 - from) * CELL_W / 2, CELL_H / draw_tall, 0);
            layer_cells += x + 1 - from;
        }
    }
}

static void layer_target(const surface_t *s, int w, int tall) /* w: of its dots */
{
    if (busy) rdpq_sync_pipe();
    rdpq_set_color_image(s);
    if (window_h) __rdpq_set_scissor((uint32_t)(top * tall * 4), (uint32_t)((w * 4) << 12) | (uint32_t)((top + window_h) * tall * 4));
    mode = -1;
    loaded = 0;
    busy = 0;
}

static __attribute__((noinline, optimize("Os"))) void layer_begin(void)
{
    draw_flush(); /* the triangles waiting are the picture's */
    layer_target(&layer, screen_w * draw_wide / 8, 1);
    rdpq_set_env_color(RGBA32(ramp_ends[1][0], ramp_ends[1][1], ramp_ends[1][2], 255));
    rdpq_set_prim_color(RGBA32(ramp_ends[2][0], ramp_ends[2][1], ramp_ends[2][2], 255));
    memset(touched, 0, sizeof touched);
    memset(MORE->surely, 0, sizeof MORE->surely);
    MORE->lists = 0;
    layer_on = 1;
}

/* The sum. A texture's colour and another's, added, may pass one and a half, and there the combiner goes round to black, as the blender
 * does past one. So it is done in two steps that cannot: picture * (1 - light) + 0.49 * light, and then the light once more: 1.49 times
 * the light over black, never over 1.49 in all. That gives back what the layer was not given (LAYER_PART). Against min(1, picture + light):
 * the same over black, and less over a bright colour, where the light takes some of it away before adding. */
#define LAYER_SUM RDPQ_COMBINER2((ENV, TEX0, TEX1, TEX0), (0, 0, 0, 1), (1, 0, TEX1, COMBINED), (0, 0, 0, 1))
DEFINE_RSP_UCODE(rsp_light);
static uint32_t light_overlay;
static uint64_t sum_mode;
static __attribute__((noinline, optimize("Os"))) void layer_end(void)
{
    int row;
    draw_flush();
    layer_on = 0;
    layer_target(drawing, screen_w * draw_wide / 4, draw_tall);
    rdpq_set_combiner_raw(LAYER_SUM);
    rdpq_set_other_modes_raw(sum_mode);
    rdpq_set_env_color(RGBA32(125, 125, 125, 255));
    rdpq_set_tile(TILE2, FMT_RGBA16, 0, CELL_W * 2, NULL);
    rdpq_set_tile(TILE3, FMT_RGBA16, 2048, CELL_W, &(rdpq_tileparms_t){ .s.clamp = true, .t.clamp = true, .s.shift = 1, .t.shift = draw_tall == 2 });
    rspq_write(light_overlay, 1, MORE->lists & 0xFFFF, PhysicalAddr(MORE->lit[MORE->lists >> 16]), PhysicalAddr(drawing->buffer), PhysicalAddr(layer.buffer), (uint32_t)(drawing->width - 1) << 16 | (draw_tall == 2));
    for (row = 0; row < LAYER_ROWS; row++) if (MORE->lists ? touched[row] : MORE->surely[row]) /* square by square: rsp_light.S */
        rspq_write(light_overlay, 0, (uint32_t)row << 16 | touched[row], MORE->surely[row]);
    rspq_write(RDPQ_OVL_ID, RDPQ_CMD_SYNC_TILE, 0, 0);
    rdpq_set_tile(TILE2, kinds[2].format, 0, kinds[2].pitch, NULL); /* back as the tiles want them */
    rdpq_set_tile_size(TILE2, 0, 0, kinds[2].w, kinds[2].h);
    rdpq_set_tile(TILE3, kinds[3].format, 0, kinds[3].pitch, NULL);
    rdpq_set_tile_size(TILE3, 0, 0, kinds[3].w, kinds[3].h);
    rdpq_sync_pipe();
    rdpq_set_env_color(RGBA32(255, 255, 255, 128)); /* as draw_begin leaves it */
    mode = -1;
    loaded = 0;
    busy = 1;
}

/* The objects that are nothing but light and big (hand_object). Like the hero's shadow, their triangles go to lists of their
 * own; each list is drawn on the layer when the game's order comes to it. Between two lists there may be something else to draw, and then
 * each is a sum of its own: so once the lists of a picture could take CELLS_MOST squares, a light goes with the one nearest to it. */
enum { GROUPS = 10, BOXES = 6 };
typedef struct { uint32_t list; int far; uint16_t middle; uint8_t pair; int8_t n, wide; int16_t down, box[BOXES][4]; } LightGroup; /* down, wide: for which picture LIT is; pair, middle: light_pair */
_Static_assert(GROUPS == 10, "lit, and rsp_light.S");
static LightGroup groups[2][GROUPS];
static __attribute__((noinline, optimize("Os"))) LightGroup *group_of(uint32_t list)
{
    LightGroup *g = groups[list >> 8];
    int i;
    for (i = 0; i < GROUPS; i++) if (g[i].list == list) return &g[i];
    return 0;
}
static int cells_of(const int *box)
{
    int x0 = box[0] < 0 ? 0 : box[0], x1 = box[2] >= screen_w ? screen_w - 1 : box[2], y0 = box[1] < 0 ? 0 : box[1], y1 = box[3] >= LAYER_H ? LAYER_H - 1 : box[3];
    return x0 > x1 || y0 > y1 ? 0 : (x1 * draw_wide / 4 / CELL_W - x0 * draw_wide / 4 / CELL_W + 1) * (y1 * draw_tall / CELL_H - y0 * draw_tall / CELL_H + 1);
}
static __attribute__((noinline, optimize("Os"))) LightGroup *group_begin(LightGroup *g, uint32_t list, int far)
{
    int i;
    *g = (LightGroup){ .list = list, .far = far, .wide = (int8_t)draw_wide, .down = (int16_t)MORE->down };
    for (i = 0; i < 8; i++) LIT_OF(list, g)[i] = 0;
    return g;
}
static __attribute__((noinline, optimize("Os"))) void group_box(LightGroup *g, const int *box)
{
    int k;
    if (g->n < BOXES) { for (k = 0; k < 4; k++) g->box[g->n][k] = (int16_t)box[k]; g->n++; }
    else for (k = 0; k < 4; k++) if (k < 2 ? box[k] < g->box[BOXES - 1][k] : box[k] > g->box[BOXES - 1][k]) g->box[BOXES - 1][k] = (int16_t)box[k];
}
static __attribute__((noinline, optimize("Os"))) uint32_t light_list(Scene *s, int far, const int *box, int *fresh)
{
    static uint32_t turn;
    static int n, cells;
    LightGroup *g = groups[s->turn & 1], *best = 0;
    int i, more = cells_of(box), over = *fresh & 1, pair = *fresh >> 1; /* one for the top of everything shares no other's place: more squares for it */
    if (turn != s->turn) { turn = s->turn; n = cells = 0; }
    for (i = 0; i < n; i++) { /* the nearest to it of those behind it, or, with none, of all: a light seen through a thing in front of it is worse than one covered */
        int d = far - g[i].far, was = best ? far - best->far : 0;
        if (!best || (d <= 0 ? was > 0 || d > was : was > 0 && d < was)) best = &g[i];
    }
    *fresh = 0;
    /* light_pair. A crystal with a fire in it stands among others: some of its light is in front of them and some behind, and with one place for all
     * of it they would cover it or it them. So it has two lists, one after the other, and rsp_object.S puts each triangle in one or the
     * other by its depth, in units as big as the distance to the middle. The squares that it touches are written down once, for the nearer half */
    if (pair && n + 2 <= GROUPS && cells + 2 * more <= CELLS_MOST) {
        uint32_t back = shadow_list(s), front = back ? shadow_list(s) : 0;
        if (front) {
            group_begin(&g[n], back, far + box[5])->pair = 1; group_box(&g[n++], box);
            group_begin(&g[n], front, far - box[5])->middle = (uint16_t)(box[4] > 0xFFFF ? 0xFFFF : box[4]); group_box(&g[n++], box);
            cells += 2 * more;
            *fresh = 2;
            return front | 1 << 16;
        }
    }
    if (!best || (abs(best->far - far) > 1 && n < GROUPS && cells + more <= CELLS_MOST << over)) {
        uint32_t list = shadow_list(s);
        if (list) { best = group_begin(&g[n++], list, far); *fresh = 1; }
        else if (!best) return 0;
    }
    cells += more;
    group_box(best, box);
    return best->list;
}
/* What is different in the block of an object whose triangles are for one of those lists (object_draw): where they go, and which squares they
 * touch (LIT in rsp_object.S). */
static __attribute__((noinline, optimize("Os"))) void light_block(uint32_t list, int16_t *block)
{
    const LightGroup *g = group_of(list & 0xFFFF);
    uint32_t *w = (uint32_t *)(void *)&block[24];
    block[22] = (int16_t)(list >> 16 ? 0x191919u / g->middle : 0); /* three corners at 85 hundredths of that depth come to 64, which is one place: by pictures of 03, the nearest to the original (docs/09) */
    list &= 0xFFFF;
    w[0] = w[1] = BASE(list & 255, 0);
    w[8] = PhysicalAddr(shadow_heads[list >> 8]);
    w[12] |= (draw_wide == 5 ? 3u : 1u) << 16;
    w[14] = PhysicalAddr(LIT_OF(list, g));
    w[15] = (w[15] & 0xFFFF) | (uint32_t)g->down << 18;
}
static __attribute__((noinline, optimize("Os"))) void light_out(uint32_t list, int off_x, int off_y)
{
    const LightGroup *g = group_of(list);
    int i, n = (int)(list & 255), known;
    if (!g) return;
    if (!layer_on) layer_begin();
    off_y += top;
    known = off_x == 0 && g->down == off_y && g->wide == draw_wide && (!MORE->lists || MORE->lists >> 16 == list >> 8);
    MORE->down = off_y;
    if (known) MORE->lists |= 1u << (g - groups[list >> 8] + g->pair) | list >> 8 << 16;
    for (i = 0; i < g->n; i++) layer_cover(g->box[i][0] + off_x, g->box[i][1] + off_y, g->box[i][2] + off_x, g->box[i][3] + off_y, !known);
    draw_flush();
    if (mode == 1) set_mode(0); /* as in scene_draw */
    rspq_write(LAYER_PROGRAM, 0, PhysicalAddr(&shadow_view[list >> 8]), 0, 0, pair(off_x * 2, off_y * 4), pair(n - 1, n));
    mode = -1;
    busy = 1;
    loaded = 0;
}

/* A command: a polygon with a texture that adds, if it is big or the layer is open anyway. 0: not one for the layer. */
static __attribute__((noinline)) int light_command(const uint32_t *f, int off_x, int off_y)
{
    int op = (int)(f[0] >> 24), corners = op & 8 ? 4 : 3, step = 2 + (op >> 4 & 1), x0 = 9999, y0 = 9999, x1 = -9999, y1 = -9999, k, was = (int)texpage;
    uint32_t page = f[2 + step] >> 16 & 0x1FF, xy[4], rgba[4], st[4];
    Corner p[4];
    const Tile *t;
    if (!object_hooks.light || (page & 0x60) != 0x20 || (page & 0x180) >= 0x100 || !run || !window_h) return 0;
    for (k = 0; k < corners; k++) {
        int x = sx11(f[1 + k * step]) + off_x, y = sx11(f[1 + k * step] >> 16) + off_y;
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
        xy[k] = pair(x * 2, y * 4); /* quarters of a pixel, and half the columns */
    }
    if (!layer_on && ((x1 - x0) * (y1 - y0) < LAYER_SMALL || layer_cells > CELLS_MOST)) return 0;
    if (x1 < 0 || y1 < top || x0 >= screen_w || y0 >= top + window_h) return 1; /* not in the picture */
    ramp = true_light = 1;
    t = make_up(f, corners, step, p, &k);
    ramp = true_light = 0;
    if (!t->pale || !run_room()) { texpage = (uint32_t)was; return 0; } /* solid texels in it: not only light */
    if (!layer_on) layer_begin();
    layer_cover(x0, y0, x1, y1, 1);
    for (k = 0; k < corners; k++) { rgba[k] = p[k].rgba; st[k] = p[k].st; }
    for (; k < 3; k++) xy[k] = rgba[k] = st[k] = 0;
    run_add(26, t, 0x7FFF, xy, rgba, st, 0);
    if (corners == 4) run_add(26, t, 0x7FFF, xy, rgba, st, 3);
    return 1;
}

static uint32_t own_shadow(Scene *s) { return shadow_fits ? shadow_list(s) : 0; }

/* Once: the layer and the modes. Of a texel, how far to go from the corner's colour to the end's, and the amount. */
static void layer_init(View *shadows, const View *of_runs)
{
    static const rdpq_combiner_t to_end[3] = { RDPQ_COMBINER1((1, SHADE, TEX0, SHADE), (TEX0, 0, SHADE, 0)),
                                               RDPQ_COMBINER1((ENV, SHADE, TEX0, SHADE), (TEX0, 0, SHADE, 0)),
                                               RDPQ_COMBINER1((PRIM, SHADE, TEX0, SHADE), (TEX0, 0, SHADE, 0)) };
    View *v = malloc_uncached_aligned(16, sizeof *v + sizeof(LightMore) + 15 /* whole lines */);
    void *px = malloc_uncached_aligned(64, LAYER_W * LAYER_H * 2);
    int i;
    if (!v || !px) fatal("no memory for the light");
    layer = surface_make(px, FMT_RGBA16, LAYER_W, LAYER_H, LAYER_W * 2);
    memcpy(light_modes, modes, sizeof light_modes);
    for (i = 0; i < 6; i++) {
        memcpy(light_modes[1 + i], modes[mode_code(i < 3 ? 26 : 30)], sizeof light_modes[0]);
        light_modes[1 + i][4] = (light_modes[1 + i][4] & ~0xF0u) | 0xC0; /* the amount dithered: it has 5 bits, and a small light would be lost. Not the colours: what is there would grow with every triangle, even one of no light */
        light_modes[1 + i][2] = 0xFC000000 | ((uint32_t)(to_end[i % 3] >> 32) & 0xFFFFFF);
        light_modes[1 + i][3] = (uint32_t)to_end[i % 3];
    }
    memcpy(light_modes[7], modes[mode_code(8)], sizeof light_modes[0]); /* without a texture. Nothing else on the layer has that number */
    light_modes[7][4] = (light_modes[7][4] & ~0xF0u) | 0xC0;
    light_overlay = rspq_overlay_register(&rsp_light);
    rdpq_set_mode_standard();
    rdpq_mode_combiner(LAYER_SUM);
    rdpq_mode_filter(FILTER_BILINEAR); /* between two columns of the layer; the picture's pixels fall on its texels' very places and stay as they are */
    sum_mode = rdpq_get_other_modes_raw();
    mode = -1;
    *v = *of_runs;
    memcpy(v->modes, light_modes, sizeof v->modes);
    light_run_view = PhysicalAddr(v);
    for (i = 0; i < 2; i++) memcpy(shadows[i].modes, light_modes, sizeof v->modes); /* the shadows use mode 0, which is the same */
    object_hooks.light_out = light_out; /* and light_list, when the player wants it: draw_look */
}
