/* The scenery as a list of records (Scene in r64.h), drawn in the plainest way: what n64/rsp_scene.S does,
 * for the PC, with the software graphics chip at the end. The same for the objects (ObjectCall; n64/rsp_object.S).
 * Only for tests: R64_NATIVE=scene in the trace, or objects for both. */
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

static uint32_t ref_make(SceneRecord *r, const uint32_t *words, int corners)
{
    int step = words[0] >> 24 & 4 ? 3 : 2, k; /* colour, place and perhaps texture coordinate of each corner */
    r->how = (uint16_t)step;
    for (k = 0; k < corners; k++) { r->rgba[k] = words[k * step]; if (step == 3) r->st[k] = words[k * step + 2]; }
    return 0;
}

static int ref_still(uint32_t what) { (void)what; return 1; }

/* The triangles of the objects that are to be drawn: ready but for the order, which is a chain for each place of the table. */
enum { REF_SURFACE = LAND_DRAWN / 2 * 5 }; /* a far cell of the land takes five here: two triangles, twice, and the mode */
static struct { uint32_t words[9]; int n, next; } ref_faces[2][OBJECT_DRAWN + REF_SURFACE];
static int ref_heads[2][0x800 + 32], ref_n[4]; /* the last two: of the land and the sea */
static unsigned long ref_objects, ref_lost;
static int ref_most, ref_cells;

static void ref_texture(ObjectTexture *t, uint32_t code, const uint32_t *uv, uint32_t far, uint32_t *tint)
{
    int k;
    for (k = 0; k < 3; k++) t->st[k] = uv[k];
    t->how = (uint16_t)code; t->far = far;
    *tint = 0;
}
static void ref_paint(uint32_t *rgba, const uint32_t *colors, uint32_t code, const uint32_t *uv, const ObjectTexture *t)
{
    (void)code; (void)uv; (void)t;
    rgba[0] = colors[0]; rgba[1] = colors[1]; rgba[2] = colors[2];
}
static uint32_t ref_paint_one(uint32_t colour, uint32_t code, uint32_t uv, const ObjectTexture *t) { (void)code; (void)uv; (void)t; return colour; }
/* What is over the water of a triangle that crosses it, as rsp_object.S cuts it: on the screen. high: of its corners. Returns
 * how many corners are left: a triangle, or four corners to be drawn as two with the diagonal the game gives them. */
static int ref_cut(uint32_t place[4], uint32_t colors[4], uint32_t st[4], const int32_t *high)
{
    int over[3], n = 0, o, k, j;
    uint32_t p[5], c[5], t[5]; /* the three corners and the two new ones */
    for (k = 0; k < 3; k++) { p[k] = place[k]; c[k] = colors[k]; t[k] = st[k]; over[k] = high[k] > 0; n += over[k]; }
    if (!n || n == 3) return n;
    for (o = 0; over[o] != (n == 1); o++) {} /* the one alone on its side */
    {
        const int other[2] = { !o, o == 2 ? 1 : 2 };
        for (k = 0; k < 2; k++) {
            int q = other[k];
            int64_t part = abs(high[o]), all = part + abs(high[q]);
#define BETWEEN(a, b) ((int32_t)(a) + (int32_t)(((int64_t)(b) - (a)) * part / all))
            p[3 + k] = (uint32_t)(BETWEEN((int16_t)p[o], (int16_t)p[q]) & 0xFFFF) | (uint32_t)BETWEEN((int32_t)p[o] >> 16, (int32_t)p[q] >> 16) << 16;
            t[3 + k] = (uint32_t)BETWEEN((int32_t)(t[o] & 255), (int32_t)(t[q] & 255)) | (uint32_t)BETWEEN((int32_t)(t[o] >> 8 & 255), (int32_t)(t[q] >> 8 & 255)) << 8;
            for (c[3 + k] = 0, j = 0; j < 24; j += 8) c[3 + k] |= (uint32_t)BETWEEN((int32_t)(c[o] >> j & 255), (int32_t)(c[q] >> j & 255)) << j;
        }
        {
            const int left[4] = { 3, n == 1 ? o : other[0], n == 1 ? 4 : other[1], 4 };
            for (k = 0; k < 4; k++) { place[k] = p[left[k]]; colors[k] = c[left[k]]; st[k] = t[left[k]]; }
        }
    }
    return n + 2;
}
static int ref_object(Scene *s, const ObjectCall *o)
{
    static uint32_t xy[OBJECT_CORNERS], z[OBJECT_CORNERS], fog[OBJECT_CORNERS];
    static int32_t high[OBJECT_CORNERS];
    const ObjectFace *f = (const ObjectFace *)(void *)(object_hooks.memory + o->faces);
    int k, i, j, which = (int)(s->turn & 1);
    if (!s->objects) { for (i = 0; i < 0x800; i++) ref_heads[which][i] = -1; ref_n[which] = 0; }
    ref_objects += !o->shadow;
    if ((o->faces | o->pose[0] | o->pose[1] | o->textures) & 7) fatal("an object the RSP could not read: it reads from multiples of 8");
    for (k = 0; k < o->n_corners; k++) {
        const uint8_t *a = object_hooks.memory + o->pose[0] + k / 8 * 24 + k % 8, *b = object_hooks.memory + o->pose[1] + k / 8 * 24 + k % 8;
        int units = o->small ? 2 : 16;
        uint32_t x = (uint32_t)((a[0] + b[0]) * units + o->origin[0]), y = (uint32_t)((a[8] + b[8]) * units + o->origin[1]), deep = (uint32_t)((a[16] + b[16]) * units + o->origin[2]);
        gte_point((x & 0xFFFF) | y << 16, deep, &xy[k], &z[k]);
        i = DARK_FROM + FADES_IN - (int32_t)z[k];
        fog[k] = !o->fade ? o->fog : i < 0 ? 0 : i > FADES_IN ? 4096 : (uint32_t)i * 4096 / FADES_IN;
        z[k] = z[k] * (uint32_t)o->average >> 11;
        high[k] = (((int16_t)x * o->up[0] + (int16_t)y * o->up[1] + (int16_t)deep * o->up[2]) >> 12) - o->level;
    }
    for (i = 0; i < o->n_faces; i++, f++) {
        const ObjectTexture *t = (const ObjectTexture *)(void *)(object_hooks.memory + o->textures) + (f->how >> 5);
        uint32_t c[3], place[4], colors[4], st[4], all, some;
        int32_t area, side, slot;
        int corners = 3, first;
        for (k = 0; k < 3; k++) { place[k] = xy[f->corner[k] / 4]; c[k] = z[f->corner[k] / 4]; colors[k] = f->rgba[k]; }
#define X(k) ((int32_t)(int16_t)place[k])
#define Y(k) ((int32_t)place[k] >> 16)
        area = (X(1) - X(0)) * (Y(2) - Y(0)) - (X(2) - X(0)) * (Y(1) - Y(0));
        side = (int32_t)((uint32_t)area ^ o->side ^ (f->how & FACE_TURNED ? 0x80000000u : 0));
        if ((f->how & FACE_ONE_SIDED) && (!area || side < 0)) continue;
        all = place[0] & place[1] & place[2];
        some = (place[0] - o->screen) | (place[1] - o->screen) | (place[2] - o->screen);
        if ((all | ~some) & 0x80008000u) continue;
        if (o->fade && fog[f->corner[0] / 4] + fog[f->corner[1] / 4] + fog[f->corner[2] / 4] == 3 * 4096) continue;
        slot = o->base[f->how & FACE_BASE_2 ? 1 : 0] - (int32_t)((c[0] + c[1] + c[2]) >> (o->small ? 4 : 6));
        if (o->small && (!c[0] || !c[1] || !c[2])) continue;
        { const int32_t most = f->how & FACE_BASE_2 ? 0x7FF - o->back : 0x7FF; slot = slot < 0 ? 0 : slot > most ? most : slot; }
        if (o->shadow) { /* one colour, in a list of its own */
            if (ref_n[which] == OBJECT_DRAWN) { ref_lost++; continue; }
            j = ref_n[which]++;
            slot = 0x800 + (int)(o->shadow & 255);
            ref_faces[which][j].n = 4; ref_faces[which][j].words[0] = SILHOUETTE_COMMAND;
            for (k = 0; k < 3; k++) ref_faces[which][j].words[1 + k] = place[k];
            ref_faces[which][j].next = ref_heads[which][slot];
            ref_heads[which][slot] = j;
            continue;
        }
        if ((o->fog || o->fade) && !(f->how & FACE_NO_FOG)) for (k = 0; k < 3; k++) for (j = 0; j < 24; j += 8) {
            int32_t v = (int32_t)(colors[k] >> j & 255), far = (int32_t)(t->far >> j & 255);
            v += (far - v) * (int32_t)fog[f->corner[k] / 4] >> 12;
            colors[k] = (colors[k] & ~(255u << j)) | (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v) << j;
        }
        for (k = 0; k < 3; k++) st[k] = t->st[k];
        if (o->cut) {
            int32_t h[3];
            for (k = 0; k < 3; k++) h[k] = high[f->corner[k] / 4];
            corners = ref_cut(place, colors, st, h);
        }
        for (first = 0; first + 3 <= corners; first++) { /* one, or two that share the first corner, or none */
            uint32_t *w;
            if (ref_n[which] == OBJECT_DRAWN) { ref_lost++; continue; }
            j = ref_n[which]++;
            if (j > ref_most) ref_most = j;
            ref_faces[which][j].n = t->how & 4 ? 9 : 6;
            for (k = 0; k < 3; k++) {
                int from = k ? first + k : 0;
                w = &ref_faces[which][j].words[k * ref_faces[which][j].n / 3];
                w[0] = colors[from]; w[1] = place[from];
                if (t->how & 4) w[2] = (t->st[k] & 0xFFFF0000) | (st[from] & 0xFFFF);
            }
            ref_faces[which][j].words[0] = (ref_faces[which][j].words[0] & 0xFFFFFF) | (uint32_t)t->how << 24;
            if ((t->how & 6) == 2) { /* light with no texture: the way to mix goes before it */
                w = ref_faces[which][j].words;
                for (k = 6; k; k--) w[k] = w[k - 1];
                w[0] = 0xE1000A20;
                ref_faces[which][j].n = 7;
            }
            ref_faces[which][j].next = ref_heads[which][slot];
            ref_heads[which][slot] = j;
        }
    }
    return 1;
}


static uint32_t ref_shadow(Scene *s) /* as shadow_list in n64/draw.c */
{
    static uint32_t turn, n;
    if (!s->objects) { ObjectCall none; memset(&none, 0, sizeof none); ref_object(s, &none); s->objects++; }
    if (turn != s->turn) { turn = s->turn; n = 0; }
    if (n == 31) return 0;
    ref_heads[turn & 1][0x800 + ++n] = -1;
    return (turn & 1) << 8 | n;
}
static void ref_shadow_out(uint32_t list, int off_x, int off_y, int clip_x0, int clip_y0, int clip_x1, int clip_y1)
{
    int i;
    (void)off_x; (void)off_y; (void)clip_x0; (void)clip_y0; (void)clip_x1; (void)clip_y1;
    for (i = ref_heads[list >> 8][0x800 + (list & 255)]; i >= 0; i = ref_faces[list >> 8][i].next) gpu_packet(ref_faces[list >> 8][i].words, 4);
}

/* The land and the sea (surface_ref.h), drawn as the original does. */
#include "surface_ref.h"
static int ref_here;
static uint32_t *ref_face(int which, int slot, int n)
{
    int j = ref_n[which + 2]++;
    if (j >= REF_SURFACE) fatal("more land or sea than there is room for");
    j += OBJECT_DRAWN;
    ref_faces[which][j].n = n;
    ref_faces[which][j].next = ref_heads[which][slot];
    ref_heads[which][slot] = j;
    return ref_faces[which][j].words;
}
static void ref_triangle(int which, int slot, uint32_t code, const RefCorner *a, const RefCorner *b, const RefCorner *c, uint32_t clut, uint32_t page)
{
    uint32_t *w = ref_face(which, slot, code & 4 ? 9 : 6);
    const RefCorner *p[3];
    int k;
    p[0] = a; p[1] = b; p[2] = c;
    for (k = 0; k < 3; k++) {
        *w++ = (code & 4 ? p[k]->colour : p[k]->amount * 0x010101) | (k ? 0 : code << 24);
        *w++ = p[k]->xy;
        if (code & 4) *w++ = p[k]->place | (k == 0 ? clut : k == 1 ? page : 0) << 16;
    }
}
static int ref_which;
static void ref_cell(const Surface *o, RefCorner *p, int slot, uint32_t what, uint32_t least, uint32_t w)
{
    int i, which = ref_which;
    ref_here++;
    if (o->sea) {
        uint32_t clut = ref_game(o->patterns + 4) >> 16, page = (ref_game(o->patterns + 8) >> 16 & ~0x60u) | 0x20;
        if (what >= 4) ref_triangle(which, slot, 0x36, &p[ref_halves[what - 4][0]], &p[ref_halves[what - 4][1]], &p[ref_halves[what - 4][2]], clut, page);
        else { ref_triangle(which, slot, 0x36, &p[0], &p[1], &p[2], clut, page); ref_triangle(which, slot, 0x36, &p[1], &p[2], &p[3], clut, page); }
    } else {
        uint32_t page = ref_game(w + 8) >> 16;
        p[0].place = ref_game(w + 4) & 0xFFFF; p[1].place = ref_game(w + 8) & 0xFFFF; p[2].place = ref_game(w + 12) & 0xFFFF; p[3].place = ref_game(w + 12) >> 16;
        for (i = 0; i < 6; i += 3) ref_triangle(which, slot, least == 0x80 ? 0x34 : 0x36, &p[i], &p[1], &p[2], ref_game(w + 4) >> 16, least == 0x80 ? page : page ^ 0x40);
        if (least == 0x80) return;
        for (i = 0; i < 6; i += 3) ref_triangle(which, slot, 0x32, &p[i], &p[1], &p[2], 0, 0);
        { uint32_t *e = ref_face(which, slot, 1); e[0] = 0xE1000A40; }
    }
}
static int ref_surface(Scene *s, const Surface *o)
{
    static uint32_t ref_last = ~0u;
    int which = (int)(s->turn & 1), i;
    if (ref_last == s->turn) return 0; /* one in a picture, as in draw.c */
    ref_last = s->turn;
    if (!s->objects) { for (i = 0; i < 0x800; i++) ref_heads[which][i] = -1; ref_n[which] = 0; s->objects++; }
    ref_n[which + 2] = 0;
    ref_which = which; ref_here = 0;
    ref_cells_of(o, ref_cell);
    if (ref_here > ref_cells) ref_cells = ref_here;
    return 1;
}
static void ref_report(void) { if (ref_cells) printf("land or sea drawn the RSP's way: at most %d cells in a picture; there is room for %d of land, %d of sea\n", ref_cells, LAND_DRAWN / 2, SEA_DRAWN / 2); printf("objects drawn the RSP's way: %lu; at most %d triangles in a picture, %lu lost\n", ref_objects, ref_most + 1, ref_lost); }

/* What an effect does to a corner: moves it (before the scenery's place is added: x, y, z with it) and says how far its colour goes
 * towards the effect's, of 4,096. */
static int32_t ref_effect(const SceneEffect *f, int marks, int32_t *at, const int *near)
{
    if (f->kind & SCENE_WAVES) {
        const int16_t *w = f->wave[(uint32_t)(at[0] + at[2] + f->phase) >> 2 & 63];
        if (marks & 1) { at[0] += w[0]; at[2] += w[1]; }
        return marks & 2 ? 0 : w[2] >> 3;
    } else {
        int32_t light = marks & 2 ? 0x4CB : 0, l;
        if (marks == 1) return 0;
        for (l = 0; l < 2; l++) {
            int32_t far = abs(at[0] - f->lamp[l][0]) + abs(at[1] - f->lamp[l][1]) + abs(at[2] - f->lamp[l][2]);
            if (near[l] && far < 1300) light += 4 * (1300 - far);
        }
        return light > 4096 ? 0 : 4096 - light;
    }
}
static uint32_t ref_shine(uint32_t c, const int16_t *far, int32_t t)
{
    uint32_t out = c & 0xFF000000;
    int j;
    for (j = 0; j < 3; j++) {
        int32_t v = (int32_t)(c >> 8 * j & 255);
        v = (v * 65536 + (far[j] / 8 - 16 * v) * t) >> 16;
        out |= (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v) << 8 * j;
    }
    return out;
}

static void ref_scenery(Scene *s, int end)
{
    static const int from[8] = { 32, 33, 34, 35, 36, 58, 56, 57 }; /* the coprocessor's registers, as view has them */
    uint32_t kept[11];
    int i, k, i_lamp;
    for (i = 0; i < 8; i++) { kept[i] = gte_read(from[i]); gte_write(from[i], (uint32_t)s->view[i]); }
    for (i = 0; i < 3; i++) { kept[8 + i] = gte_read(37 + i); gte_write(37 + i, 0); }
    for (i = s->first; i < end; i++) {
        const SceneRecord *r = &scene_hooks.records[(s->items[i] & 0xFFFFC0) / sizeof(SceneRecord)];
        const int16_t *place = s->place[s->items[i] & 7];
        uint32_t words[12], xy[4], z, all = ~0u, some = 0;
        int n = r->quad ? 4 : 3, near[2] = { 0, 0 }, dark = 0;
        int32_t t[4] = { 0, 0, 0, 0 };
        for (k = 0; k < n; k++) {
            int marks = s->effect ? r->z[k] & 3 : 0;
            int32_t at[3] = { r->x[k] + place[0], r->y[k] + place[1], r->z[k] - marks + place[2] };
            if (s->effect) {
                if (!k) for (i_lamp = 0; i_lamp < 2; i_lamp++) near[i_lamp] = abs(at[0] - s->effect->lamp[i_lamp][0]) + abs(at[1] - s->effect->lamp[i_lamp][1]) + abs(at[2] - s->effect->lamp[i_lamp][2]) <= 2100;
                dark |= marks;
                t[k] = ref_effect(s->effect, marks, at, near);
            }
            gte_point(((uint32_t)at[0] & 0xFFFF) | (uint32_t)at[1] << 16, (uint32_t)at[2], &xy[k], &z);
            all &= xy[k]; some |= xy[k] - s->screen;
        }
        if ((all | ~some) & 0x80008000u) continue;
        if (s->effect && (s->effect->kind & SCENE_LAMPS) && !dark && !near[0] && !near[1]) { /* no light at all: a black patch */
            words[0] = n == 4 ? 0x28000000u : 0x20000000u;
            for (k = 0; k < n; k++) words[k + 1] = xy[k];
            gpu_packet(words, n + 1);
            continue;
        }
        for (k = 0; k < n; k++) {
            words[k * r->how] = t[k] ? ref_shine(r->rgba[k], s->effect->far, t[k]) : r->rgba[k];
            words[k * r->how + 1] = !s->centred ? xy[k] : ((xy[k] - ((uint32_t)s->view[6] >> 16)) & 0xFFFF) | ((xy[k] >> 16) - ((uint32_t)s->view[7] >> 16)) << 16; /* the chip adds the middle itself */
            if (r->how == 3) words[k * 3 + 2] = r->st[k];
        }
        gpu_packet(words, n * r->how);
    }
    for (i = 0; i < 8; i++) gte_write(from[i], kept[i]);
    for (i = 0; i < 3; i++) gte_write(37 + i, kept[8 + i]);
}

static void ref_draw(Scene *s, int end, int slot, int off_x, int off_y)
{
    int i, first = s->slot + 1;
    (void)off_x; (void)off_y; /* the software chip adds them itself */
    if (s->objects) for (; first <= slot; first++) { /* in each place of the table, the objects before the scenery */
        for (i = s->first; i < end && s->slots[i] < first; i++) {}
        ref_scenery(s, i);
        s->first = i;
        for (i = ref_heads[s->turn & 1][first]; i >= 0; i = ref_faces[s->turn & 1][i].next) gpu_packet(ref_faces[s->turn & 1][i].words, ref_faces[s->turn & 1][i].n);
    }
    ref_scenery(s, end);
}

static void scene_reference(int objects)
{
    scene_hooks.records = calloc(SCENE_RECORDS, sizeof(SceneRecord));
    if (!scene_hooks.records) fatal("no memory for the scenery's records");
    scene_hooks.records_at = 0;
    scene_hooks.make = ref_make;
    scene_hooks.still = ref_still;
    scene_hooks.draw = ref_draw;
    if (!objects) return;
    object_hooks.memory = malloc(OBJECT_MEMORY);
    memset(ref_heads, 0xFF, sizeof ref_heads); /* nothing in any list: a snapshot may ask for the shadow of a picture begun before it */
    if (!object_hooks.memory) fatal("no memory for the objects");
    object_hooks.texture = ref_texture;
    object_hooks.paint = ref_paint; object_hooks.paint_one = ref_paint_one;
    object_hooks.draw = ref_object;
    object_hooks.surface = ref_surface;
    object_hooks.shadow = ref_shadow; object_hooks.shadow_out = ref_shadow_out;
    atexit(ref_report);
}
