/* The objects (hero, crates, enemies), drawn by our own code: world.c does it for the scenery.
 *
 * The game prepares each object (its matrix, whether it can be seen, its fog) and then enters
 * one loop that walks the model: a list of 32-bit words, one per corner, that form strips and
 * fans of triangles. For each word it fetches a corner, projects it, and the corner makes a
 * triangle with the two before it. Triangles facing away or off the screen are dropped; the
 * rest become drawing commands hooked into the ordering table.
 *
 * Corners are packed. A model has many poses; a pose is three bytes per corner, or a stream of
 * bits with the differences from one corner to the next, and half of the time the game draws
 * the middle point between two poses. A corner used again later is kept in one of some 80
 * places of the scratchpad. The original keeps it as it is in the model and projects it at
 * every use; ours also keeps the projected one.
 *
 * This replaces that loop, so it starts with the registers the preparation has left:
 * gp = how the corners are packed (0: plain bytes), s4 and s5 = the one or two poses,
 * s2 = the rest of the list and t0 = its first word, s6 = colours, s1 = textures,
 * s0 = animated textures, s7 and s3 = the routines to fetch a corner and to write a command,
 * fp = the drawing block (the ordering table is at +20). Two poses use sp as data as well. If it does not know one of those two
 * routines it answers "not mine" and the translated loop runs. The commands and the table are
 * the same, word for word: with native_check both run at every call and are compared. */
#include <stdio.h>
#include <string.h>
#include "r64.h"

/* A word of a command or of the table: always main memory, so without mem_w32's questions. */
#define PUT(a, v) ram_w32(MEM_AT(a), v)
typedef uint32_t __attribute__((may_alias)) Word;
/* Out of the way of the main loop, which has to fit in the N64's instruction cache. */
#define RARE __attribute__((noinline))
/* Reflections are rare and the N64's memory nearly full: their code is made small. */
#define SMALL __attribute__((optimize("Os")))

/* The routines the registers may point to, from the start of the loop. The same in every disc. */
enum { ONE_POSE = 0x474, TWO_POSES = 0x1474, NORMAL = 0x3E30, TWO_BASES = 0x3E14, SILHOUETTE = 0x2F90, SHINY = 0xE14, SHINY_2 = 0x1C40, GLOWING = 0x1E14, FADING = 0x2E14 };
#define VEILED ((uint32_t)-0x164) /* the one before the loop */
#ifdef LIGHT_LAYER
enum { LIGHT_BIG = 2000 }; /* pixels of the screen that hold a light worth the layer */
#endif
enum { GLOWS = 1, FADES = 2, VEILS = 3, GLASS = 0x40000000 }; /* FADES, VEILS: see faded, veiled. to hand_object, where the table of glints would be: all of it adds its light to what is behind. With the table's address: SHINY_2 */
enum { SLOTS = 0x800 };
#ifdef R64_FIRST_GAMES
/* The second game has the loop twice, one for each way to fetch a corner, and one routine for the commands that does
 * less: it does not ask whether a triangle is on the screen, only whether all of it is in front (docs/12). The same
 * lists and poses, in units eight times bigger. The third game's build has SECOND as a plain 0. */
static int second;
#define SECOND second
enum { SECOND_ONE = 0x13200057, SECOND_CUT_ONE = 0x1320016F, SECOND_SCREEN = 0x00D90200 }; /* the first word of the loop for one pose, and of the one that cuts along the water; the screen's far corner */
#else
#define SECOND 0
enum { SECOND_ONE, SECOND_SCREEN };
#endif
#define TABLE (SECOND ? 0x18 : 0x20) /* the ordering table, in the drawing block */
enum { T3 = 11, T4, S0 = 16, S1, S2, S3, S4, S5, S6, S7, T9 = 25 }; /* the other registers' names are in r64.h */

/* The scratchpad, by offset. Read in place: colours and kept corners share the same stretch. */
#define PAD(o) (scratch + ((o) & 0x3FC))
enum { P_OUT = 0x14, P_TIME = 0x1C, P_RETURN = 0x68, P_FLAGS = 0xE8, P_FLAGS_SECOND = 0xEC, P_BASE = 0xF0, P_BASE_2 = 0xF4, P_BASE_3 = 0xF8,
       P_LAST = 0x110, P_ORIGIN = 0x118, P_KEPT = 0x140 };

enum { LEFT_FETCH, LEFT_EMIT, LEFT_OTHER, LEFT_REASONS };
static struct { uint32_t at; unsigned long n; } unknown[8]; /* the command routines it did not know */
static unsigned long n_calls, n_wrong, n_left[LEFT_REASONS], n_corners, n_projected, n_triangles, n_drawn;

typedef struct { uint32_t at, bits, last; int used; } Pose; /* a pose being read: next word, bits in hand, the last corner; used: 0 = none in hand, -31 = 31 */
typedef struct { uint32_t xy, z; } Screen;                  /* a projected corner */

static Pose pose[2];
static struct { uint32_t packing, colors, mask, origin_xy, origin_z; int poses; } model;
static Screen kept[128];          /* the projected side of the kept corners, by place */
static uint32_t kept_in[128], now; /* the call each was projected in: those of earlier objects do not count */

/* The next n bits of a pose, signed. */
static uint32_t take(Pose *p, uint32_t n)
{
    uint32_t v = p->bits;
    int used = p->used + (int)n;
    if (used > 0) {
        uint32_t next = mem_r32(p->at);
        p->at += 4;
        v |= next >> (n - (uint32_t)used);
        p->bits = next << used;
        used -= 32;
    } else p->bits = v << n;
    p->used = used;
    return (uint32_t)((int32_t)v >> (32 - n));
}

/* The next corner of a pose, as bytes x, z, y from the lowest. */
static uint32_t next_corner(Pose *p, uint32_t how)
{
    uint32_t n, x, y, z, last = p->last;
    if (!model.packing) {
        x = mem_r8(p->at) | mem_r8(p->at + 1) << 8 | mem_r8(p->at + 2) << 16;
        p->at += 3;
        return x;
    }
    /* how: for each of x, y, z, how many bits (less one) and what to add to the difference. 8 bits are not a difference */
    n = (how >> 6 & 7) + 1; x = take(p, n); if (n != 8) x += (uint32_t)((int32_t)how >> 25) * 2 + last;
    n = (how >> 3 & 7) + 1; y = take(p, n); if (n != 8) y += (how >> 17) + (last >> 16);
    n = (how & 7) + 1;      z = take(p, n); if (n != 8) z += (how >> 9) + (last >> 8);
    return p->last = (last & 0xFF000000) | (x & 255) | (z & 255) << 8 | (y & 255) << 16;
}

/* A corner turned by the matrix the reflections keep in the light matrix (MVMVA, no translation), as their routines
 * to fetch corners do: x and y in one word, z in the other, each clamped to 16 bits. */
static SMALL uint32_t turned(uint32_t xy, uint32_t *z)
{
    gte_write(0, xy); gte_write(1, *z);
    gte_command(0x4A4A6012); /* MVMVA: light matrix, V0, no translation */
    *z = gte_read(11);
    return gte_read(10) << 16 | (gte_read(9) & 0xFFFF);
}

/* The corner that a word of the list asks for, as the model has it (turned if asked), kept in the scratchpad. */
static SMALL void model_corner(uint32_t word, int turn_it, uint32_t *pxy, uint32_t *pz)
{
    uint32_t place = word >> 16 & 0x7F, xy, z;
    uint8_t *in = PAD(P_KEPT + 8 * place), *in_z = PAD(P_KEPT + 4 + 8 * place);

    if (word & 0x04000000) {
        xy = ram_r32(in);
        z = ram_r32(in_z);
    } else {
        uint32_t how = 0, a, b;
        if (model.packing) { how = mem_r32(model.packing); model.packing += 4; }
        a = next_corner(&pose[0], how);
        if (model.poses == 1) {
            xy = a << (SECOND ? 2 : 5) & model.mask;
            z = a >> (SECOND ? 6 : 3) & (SECOND ? 0x3FC : 0x1FE0);
        } else {
            b = next_corner(&pose[1], how);
            xy = ((a & model.mask) + (b & model.mask)) << (SECOND ? 1 : 4);
            z = ((a & 0xFF00) + (b & 0xFF00)) >> (SECOND ? 7 : 4);
        }
        xy = (xy + model.origin_xy) & 0xFFFEFFFFu; /* x and y added in one go, carry and all */
        z += model.origin_z;
        if (turn_it) xy = turned(xy, &z);
        ram_w32(in, xy);
        ram_w32(in_z, z);
    }
    *pxy = xy; *pz = z;
}

/* The corner that a word of the list asks for, projected. */
static Screen corner(uint32_t word)
{
    uint32_t place = word >> 16 & 0x7F, xy, z;

    n_corners++;
    if ((word & 0x04000000) && kept_in[place] == now) return kept[place];
    model_corner(word, 0, &xy, &z);
    n_projected++;
    gte_point(xy, z, &kept[place].xy, &kept[place].z);
    kept_in[place] = now;
    return kept[place];
}

static uint32_t color(uint32_t i, uint32_t copied) /* the first colours of a model are copied to the scratchpad */
{
    return copied ? ram_r32(PAD(P_KEPT + 4 * i)) : mem_r32(model.colors + 4 * i);
}

/* Which texture a word of the list asks for; 0 = none. */
static uint32_t texture(uint32_t word, uint32_t series, uint32_t time)
{
    uint32_t tex = word & 0xFF, k;
    if (word & 0x100) do { /* animated: which picture of the series is on now. It may be another series */
        k = mem_r32(series + 4 * tex);
        tex = (k + (((time >> (k >> 26 & 31)) + (k >> 19)) & (k >> 12 & 0x7F))) & 0x7FF;
    } while (k & 0x800);
    return tex;
}

/* Polished things. The model gives a direction instead of a colour; turned to face the light it
 * says how much of the far colour to mix in, plus a white glint from a table. side < 0: seen from behind. */
static uint32_t shine(uint32_t direction, int32_t side, uint32_t fog, uint32_t glints)
{
    uint32_t mix, glint = 0, v, sum = 0;
    int32_t z, i;
    for (i = 0; i < 3; i++) gte_write(9 + i, (uint32_t)((int32_t)(int8_t)(direction >> 8 * i) * 32));
    gte_command(0x4A4BE012); /* MVMVA: by the light matrix */
    mix = ((gte_read(9) + 0x1000) * 7 + 0x2000) >> 4;
    z = (int32_t)gte_read(11) >> 3;
    if (side < 0) mix >>= 1;
    mix -= fog;
    gte_write(8, (int32_t)mix < 0 ? 0 : mix);
    gte_command(0x4A780010); /* DPCS */
    z = (z < 0 ? -z : z) - 0x180;
    if (z >= 0) glint = mem_r8(glints + (z < 0x80 ? (uint32_t)z : 0x7F));
    if (side < 0) glint >>= 3;
    v = gte_read(22);
    for (i = 0; i < 24; i += 8) {
        uint32_t one = (v >> i & 255) + glint;
        sum |= (one > 255 ? 255 : one) << i;
    }
    return sum;
}

/* From here to draw: the objects for a platform that does the geometry itself (see ObjectCall in r64.h).
 *
 * Measured over 42 levels: each has 10 to 90 models, always the same, and nearly all the poses come back.
 * So a model's list is walked once and its triangles kept, with their colours as the hardware wants them,
 * and the same for the corners of each pose. For each picture: which model, which poses, where; and whether
 * its textures are still where they were.
 *
 * All of it lives in one piece of memory that is given out round and round. Nothing is used when it is older
 * than half a turn: it is made again at the front, so what the other processor has still to read is never
 * written over while the pictures on their way hold less than the other half.
 * ponytail: colours and textures that change from one picture to the next are the exception, painted in place;
 * the picture before may get a few triangles of the new ones. Give them new memory if it ever shows. */
typedef struct {
    uint32_t list, colors, table, series, loads; /* where it comes from, and how many times the disc drive had written there */
    uint32_t at, far, used;    /* at: object_given when it was made; used: the last picture */
    uint32_t faces, textures, states;
    uint32_t faces_m, at_m, shift, mask; /* mirrored pass (8003EC88): shifted and masked colours */
    uint32_t faces_s, at_s;    /* its shadow: the triangles with no texture and no colour */
    uint32_t sum;              /* of its colours: some change by themselves (the sky, as the day goes by) */
    uint16_t n_faces, n_corners, n_textures, n_colors;
    uint8_t shiny;             /* 4: it fades (faded). 2: it glows. 1, polished (3: glass): its colours are directions, and its triangles, kept with the number of theirs, are coloured at every call (hand_object) */
    uint8_t apart;             /* it goes back to corners too far behind for one part to hold: those are written again where they are asked for (again_at) */
    uint16_t n_again; uint32_t again_at;
#ifdef LIGHT_LAYER
    uint8_t light;             /* 1: all its textures add light; 2: and it has been big: it goes to a list for the layer (n64/light_layer.h), with colours made for that; 0: neither, or not only light */
#endif
    uint8_t photo;             /* photographs in pieces that add to what is behind (the publisher's logo, over black): not here, but as commands, which n64/draw.c cuts to measure (photograph) */
    uint8_t small;             /* in parts that can be cut along the water (OBJECT_CUT_CORNERS); 2: tried, and they were too many */
    /* The other processor has room for OBJECT_CORNERS corners: a bigger model goes in parts, one behind another.
     * Of each: its first triangle (an even number: 20 bytes each, and that processor reads from multiples of 8) and
     * how many, the first corner it needs (a multiple of 8) and how many from there on. */
    uint16_t n_parts;
    struct { uint16_t face, n, corner, n_corners; } part[OBJECT_PARTS];
} Model;
typedef struct { uint32_t at, packing, first, loads, n, given, place, last; } KeptPose; /* first, last: the corner before its first one and its last */
typedef struct { uint32_t id, tint; } State; /* of a texture: which one it is now, and how it colours its triangles */
static Model models[256];   /* each of these may be in four places: two, and the two beside them when those are taken by what is being shown. With only the */
static KeptPose poses[512]; /* first two, three things in sight that fell in the same place made each other again in every picture (docs/14) */
#define BESIDE(table, e) (&(table)[(uint32_t)((e) - (table)) ^ 2])
uint32_t object_given;
static unsigned long n_handed, n_walked, n_unpacked, n_painted, n_refused, n_sil_fast;
#define KEPT(type, at) ((type *)(void *)(object_hooks.memory + (at)))
enum { KEPT_MEMORY = OBJECT_MEMORY - OBJECT_PASSING };
#ifdef R64_FOUR
/* With so little, half a turn was not enough for what a level shows at once (some 100 KB), and all of it was made again without end. A picture
 * on its way takes a quarter at most (hand_object, sil_list), so what is this old has still a fifth of a turn left when it has been read. */
#define FRESH(given) (object_given - (given) < KEPT_MEMORY / 16 * 9)
#define AGEING(given) (object_given - (given) > KEPT_MEMORY / 2)
#else
#define FRESH(given) (object_given - (given) < KEPT_MEMORY / 2)
#define AGEING(given) (object_given - (given) > KEPT_MEMORY / 8 * 3)
#endif
/* AGEING: what is still in use then is copied to the front (copied): a tenth of the work of making it again */

uint32_t object_memory(uint32_t bytes)
{
    uint32_t at = object_given % KEPT_MEMORY;
    bytes = (bytes + 15) & ~15u;
    if (at + bytes > KEPT_MEMORY) { object_given += KEPT_MEMORY - at; at = 0; }
    object_given += bytes;
    return at;
}

/* What is written anew for every picture, apart: in with the rest it made models and poses that had not changed grow old
 * every ten pictures. A quarter for each picture: only three can be on their way (scene_draw in n64/draw.c). */
uint32_t object_passing(uint32_t turn, uint32_t bytes)
{
    static uint32_t whose, used;
    uint32_t at;
    if (whose != turn) { whose = turn; used = 0; }
    bytes = (bytes + 15) & ~15u;
#ifdef COUNT_ROOM
    { extern unsigned objects_room[6]; static uint32_t all, w2, g; if (w2 != turn) { w2 = turn; all = 0; if (object_given - g > objects_room[0]) objects_room[0] = object_given - g; g = object_given; } all += bytes; if (all > objects_room[1]) objects_room[1] = all; }
#endif
    if (used + bytes > OBJECT_PASSING / OBJECT_TURNS) return object_memory(bytes);
    at = KEPT_MEMORY + turn % OBJECT_TURNS * (OBJECT_PASSING / OBJECT_TURNS) + used;
    used += bytes;
    return at;
}

#ifdef COUNT_ROOM
unsigned objects_room[6]; /* the most in a picture: given, passing, refused; and what is alive: models, poses (KB) */
void objects_count(void)
{
    uint32_t i, m = 0, p = 0;
    for (i = 0; i < 256; i++) if (models[i].n_faces && models[i].at && FRESH(models[i].at)) m += models[i].n_faces * 20u * (1u + (models[i].faces_m != ~0u && FRESH(models[i].at_m)) + (models[i].faces_s != ~0u && FRESH(models[i].at_s))) + models[i].n_textures * 40u;
    for (i = 0; i < 512; i++) if (poses[i].given && FRESH(poses[i].given)) p += (poses[i].n + 7) / 8 * 24;
printf("  objects: given at most %u in a picture, passing %u, refused %lu; alive: models %lu KB, poses %lu KB; walked %lu, unpacked %lu, painted %lu, given in all %lu KB\n", objects_room[0], objects_room[1], n_refused, (unsigned long)m >> 10, (unsigned long)p >> 10, n_walked, n_unpacked, n_painted, (unsigned long)object_given >> 10);
    objects_room[0] = objects_room[1] = 0;
}
#endif
void objects_forget(void) { memset(models, 0, sizeof models); memset(poses, 0, sizeof poses); } /* after a snapshot is loaded */

static uint32_t loads_at(uint32_t a, uint32_t b, uint32_t c) { return cd_loaded[a >> 16 & 31] | (uint32_t)cd_loaded[b >> 16 & 31] << 8 | (uint32_t)cd_loaded[c >> 16 & 31] << 16; }

#ifdef LIGHT_LAYER
#define FOR_LAYER(m) ((m)->light > 1 ? 0x200u : 0u) /* to the platform, with a command's code */
#else
#define FOR_LAYER(m) 0u
#endif

static struct Again { uint16_t to, from; } repeats[64]; /* corners walk found again far from where they were: their new number, and the one they had */
#if !defined R64_SMALL || !defined R64_FIRST_GAMES
#define BOTH_SIDES /* the third game's, which is the one with polished things: not in the other two's builds for the N64 */
enum { TEXTURE_KEYS = 1024, FAR_SIDE = 0x200, FAR_COLOR = 0x80 }; /* added to a texture's number and to a direction's: of the triangles of a polished thing seen from behind */
#else
enum { TEXTURE_KEYS = 512, FAR_SIDE = 0, FAR_COLOR = 0 };
#endif
static uint16_t order[512]; /* the textures a model asks for, as walk found them */

/* What a texture's number says: the words of its corners, and the command's code. Of a polished thing, what is not solid adds its light;
 * behind, it is solid, or if it is glass takes from what there is. behind: FAR_SIDE or 0. */
static SMALL uint32_t texture_words(const Model *m, uint32_t id, uint32_t *uv, uint32_t behind)
{
    int k;
    if (m->shiny == 4) { for (k = 0; k < 3; k++) uv[k] = mem_r32(m->table + 12 * id - 12 + 4 * (uint32_t)k); return 0x36; } /* always textured, as the texture says: with none, what is before the first */
    if (m->shiny == 6) { /* its own colours over what is behind, as much of them as the fog leaves (object_texture, n64/draw.c) */
        uv[0] = uv[1] = uv[2] = 0;
        if (!id) return 0x430;
        for (k = 0; k < 3; k++) uv[k] = mem_r32(m->table + 12 * id - 12 + 4 * (uint32_t)k);
        uv[1] &= ~0x600000u;
        return 0x436;
    }
    if (!id) { uv[0] = uv[2] = 0; uv[1] = m->shiny == 2 ? 0x200000 : 0; return m->shiny == 2 ? 0x32 : 0x30; }
    for (k = 0; k < 3; k++) uv[k] = mem_r32(m->table + 12 * id - 12 + 4 * (uint32_t)k);
    if (m->shiny == 2) { uv[1] = (uv[1] & ~0x600000u) | 0x200000; return 0x36; }
    if ((m->shiny & 1) && (uv[1] & 0x600000)) uv[1] |= 0x600000;
    if (behind) uv[1] |= m->shiny == 1 ? 0x600000 : 0x400000;
    if ((uv[1] & 0x600000) == 0x600000) return m->shiny ? 0x134 : 0x34; /* 0x100: its colours pass 128, twice as bright as the texture at most */
    if (m->shiny && !behind) uv[1] |= 0x200000;
    return 0x36;
}

static RARE SMALL uint32_t nearer(uint16_t *place, uint32_t *corners, uint32_t *again, uint32_t room)
{
    if (*corners - *place > room * 2 / 3) {
        if (*again < sizeof repeats / sizeof *repeats) { repeats[*again].to = (uint16_t)*corners; repeats[*again].from = *place; }
        ++*again;
        *place = (uint16_t)(*corners)++;
    }
    return *place;
}

/* Walks a model's list as draw does. Writes its triangles if there is somewhere to; counts them, its corners and its textures.
 * only, or 0: of the triangles, those whose texture says 1 there; the others are written already and stay as they are. */
static RARE SMALL int walk(Model *m, uint32_t word, int two_bases, uint32_t shift, uint32_t mask, uint32_t faces_at, const uint8_t *only)
{
    static uint16_t number[TEXTURE_KEYS], place[128]; /* of each texture a word may ask for (from 1), and of each corner kept */
    uint32_t list = m->list, color_1 = 0, color_2 = 0, color_3 = 0, a = 0, b = 0, c = 0, corners = 0, faces = 0, textures = 0, most = 0, parts = 0, room = m->small == 1 ? OBJECT_CUT_CORNERS : OBJECT_CORNERS, again = 0;
    ObjectFace *out = faces_at != ~0u ? KEPT(ObjectFace, faces_at) : 0;
    memset(number, 0, sizeof number);
#define CORNER(w) ((w) & 0x04000000 ? m->apart ? nearer(&place[(w) >> 16 & 0x7F], &corners, &again, room) : place[(w) >> 16 & 0x7F] : (place[(w) >> 16 & 0x7F] = (uint16_t)corners++))
#define COLOR(w, shift) (most = ((w) >> (shift) & 0x7F) > most ? (w) >> (shift) & 0x7F : most, (w) >> (shift) & 0x7F) /* its number: looked up when a triangle is painted with it */
    for (;;) {
        uint32_t k, tex = word & 0x1FF;
        if (word & 0x80000000) {
            if (word == 0xFFFFFFFF) break;
            a = CORNER(word);                              color_1 = COLOR(word, 9);
            k = mem_r32(list);     b = CORNER(k);          color_2 = COLOR(k, 9);
            k = mem_r32(list + 4); c = CORNER(k);          color_3 = COLOR(k, 9);
            list += 8;
        } else if (word >> 16) {
            if (!(word & 0x40000000)) { a = b; color_1 = color_2; }
            b = c; color_2 = color_3;
            c = CORNER(word); color_3 = COLOR(word, 9);
        } else {
            color_1 = color_2 = COLOR(word, 9);
            color_3 = COLOR(word, 2);
            goto next;
        }
#ifndef BOTH_SIDES
        if (m->shiny & 1 && !(word & 0x10000000)) return 0; /* seen from both sides, each with its own look */
#endif
#ifdef LIGHT_LAYER
        if (m->shiny == 2 && !tex && !object_hooks.light) return 0; /* light with no texture: for the layer, or */
#else
        if (m->shiny == 2 && !tex) return 0; /* light with no texture: */
#endif
        /* as commands, which are a true sum on the console too (over_ground, n64/draw.c). There are few */
#ifdef BOTH_SIDES
    side: /* a polished triangle seen from both sides, each with its own look, is two of one side: tex has FAR_SIDE the second time */
#endif
        if (!number[tex]) {
            if (textures == sizeof order / sizeof *order) return 0;
            if (tex && !m->shiny) { /* direct colours that add: nothing else in the game has them */
                uint32_t uv[3];
                texture_words(m, texture(tex, m->series, 0), uv, 0);
                if ((uv[1] & 0x1E00000) == 0x1200000) { m->photo = 1; return 0; }
            }
            order[textures] = (uint16_t)tex;
            number[tex] = (uint16_t)++textures;
        }
        if (!out) { /* does it fit in the part being made? */
            uint32_t low = (a < b ? a < c ? a : c : b < c ? b : c) & ~7u, high = (a > b ? a > c ? a : c : b > c ? b : c) + 1;
            if (parts && parts <= OBJECT_PARTS) {
                uint32_t was = m->part[parts - 1].corner, end = was + m->part[parts - 1].n_corners;
                if (was < low) low = was;
                if (end > high) high = end;
            }
            if (!parts || high - low > room) { /* no: another begins with it */
                low = (a < b ? a < c ? a : c : b < c ? b : c) & ~7u; high = (a > b ? a > c ? a : c : b > c ? b : c) + 1;
                faces += faces & 1;
                if (parts++ < OBJECT_PARTS) m->part[parts - 1].face = (uint16_t)faces;
            }
            if (parts <= OBJECT_PARTS) { m->part[parts - 1].corner = (uint16_t)low; m->part[parts - 1].n_corners = (uint16_t)(high - low); m->part[parts - 1].n = (uint16_t)(faces + 1 - m->part[parts - 1].face); }
            if (high - low > room) parts = OBJECT_PARTS + 1; /* one triangle with corners that far apart: not seen */
        } else {
            const ObjectTexture *t = &KEPT(ObjectTexture, m->textures)[number[tex] - 1];
            uint32_t colors[3], id = KEPT(State, m->states)[number[tex] - 1].id & 0xFFFF, uv[3];
            ObjectFace f;
            uint32_t first;
            if (!parts || faces == (uint32_t)m->part[parts - 1].face + m->part[parts - 1].n) faces = m->part[parts++].face;
            if (only && !only[number[tex] - 1]) goto written;
            first = m->part[parts - 1].corner;
            f.corner[0] = (uint16_t)((a - first) * 4); f.corner[1] = (uint16_t)((b - first) * 4); f.corner[2] = (uint16_t)((c - first) * 4);
            f.how = (uint16_t)((number[tex] - 1) << 5 | (word >> 28 & 1) | (word >> 28 & 2) | (word >> 22 & 4) | (two_bases && (int32_t)(word << 6) <= 0 ? FACE_BASE_2 : 0));
            if (m->shiny & 1) { /* its light has the fog in it */
                texture_words(m, id, uv, tex & FAR_SIDE);
                f.how = (uint16_t)((f.how | FACE_ONE_SIDED | FACE_NO_FOG) ^ (tex & FAR_SIDE ? FACE_TURNED | FACE_BASE_2 : 0)); /* that base is a little nearer (hand_object) */
                f.rgba[0] = color_1 | (tex & FAR_SIDE ? FAR_COLOR : 0); f.rgba[1] = id ? uv[1] : 0; f.rgba[2] = 0; }
            else {
                colors[0] = (mem_r32(m->colors + 4 * color_1) >> (shift & 31)) & mask;
                colors[1] = color_2 == color_1 ? colors[0] : (mem_r32(m->colors + 4 * color_2) >> (shift & 31)) & mask;
                colors[2] = color_3 == color_2 ? colors[1] : (mem_r32(m->colors + 4 * color_3) >> (shift & 31)) & mask;
                if (m->shiny == 4 || m->shiny == 6) f.how &= (uint16_t)~FACE_NO_FOG;
                k = texture_words(m, id, uv, 0) | FOR_LAYER(m); object_hooks.paint(f.rgba, colors, k, uv, t); }
            { Word *to = (Word *)&out[faces];
#ifdef LIGHT_LAYER
            if (m->light > 1) to = (Word *)&out[2u * m->part[parts - 1].face + m->part[parts - 1].n - 1 - faces]; /* each part from its end: on the layer the order is seen (docs/09, "Why the big explosions were dull") */
#endif
            for (k = 0; k < sizeof f / 4; k++) to[k] = ((const Word *)&f)[k]; }
        }
    written:
        faces++;
#ifdef BOTH_SIDES
        if (m->shiny & 1 && !(word & 0x10000000) && !(tex & FAR_SIDE)) { tex |= FAR_SIDE; goto side; }
#endif
    next:
        word = mem_r32(list);
        list += 4;
        if (faces > 2047 || textures > 2047) break;
    }
    m->n_faces = (uint16_t)faces; m->n_corners = (uint16_t)(corners > 0xFFFF ? 0xFFFF : corners); m->n_textures = (uint16_t)textures; m->n_colors = (uint16_t)(most + 1);
    if (!out) { m->n_parts = (uint16_t)parts; m->n_again = (uint16_t)again; }
    if (again > sizeof repeats / sizeof *repeats) return 0;
    return parts <= OBJECT_PARTS && faces <= OBJECT_DRAWN && corners;
}

/* unpacked's loop for a pose of differences: take and next_corner with all they keep in registers */
static RARE void unpack(Pose *p, uint32_t packing, uint32_t n, uint64_t *out, const struct Again *next, const struct Again *end)
{
    const uint8_t *in = MEM_AT(p->at), *hows = MEM_AT(packing), *from = in, *place = (const uint8_t *)out;
    uint32_t bits = p->bits, x = p->last & 255, z = p->last >> 8 & 255, y = p->last >> 16 & 255, k, j;
    int used = p->used;
#define TAKE(to, count) do { \
        int count_ = (int)(count); uint32_t v_ = bits; \
        used += count_; \
        if (used > 0) { uint32_t w_ = ram_r32(in); in += 4; v_ |= w_ >> (count_ - used); bits = w_ << used; used -= 32; } else bits = v_ << count_; \
        v_ = (uint32_t)((int32_t)v_ >> (32 - count_)); to = count_ == 8 ? v_ : to + v_; } while (0)
    for (k = 0; k < n; k += 8, out += 3) {
        uint32_t xs[2] = { 0, 0 }, ys[2] = { 0, 0 }, zs[2] = { 0, 0 };
        for (j = 0; j < 8 && k + j < n; j++) {
            uint32_t to = 24 - 8 * (j & 3), h = j >> 2, how;
            if (next < end && next->to == k + j) { /* one there was already, long enough ago to have been written */
                const uint8_t *was = place + next->from / 8 * 24u + next->from % 8;
                xs[h] |= (uint32_t)was[0] << to; ys[h] |= (uint32_t)was[8] << to; zs[h] |= (uint32_t)was[16] << to;
                next++;
                continue;
            }
            how = ram_r32(hows); hows += 4;
            x += (uint32_t)((int32_t)how >> 25) * 2; TAKE(x, (how >> 6 & 7) + 1);
            y += how >> 17;                          TAKE(y, (how >> 3 & 7) + 1);
            z += how >> 9;                           TAKE(z, (how & 7) + 1);
            xs[h] |= (x & 255) << to; ys[h] |= (y & 255) << to; zs[h] |= (z & 255) << to;
        }
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define EIGHT_BYTES(a) ((uint64_t)a[0] << 32 | a[1])
#else
#define EIGHT_BYTES(a) ((uint64_t)__builtin_bswap32(a[1]) << 32 | __builtin_bswap32(a[0]))
#endif
        out[0] = EIGHT_BYTES(xs); out[1] = EIGHT_BYTES(ys); out[2] = EIGHT_BYTES(zs);
    }
    p->at += (uint32_t)(in - from); p->bits = bits; p->used = used;
    p->last = (p->last & 0xFF000000) | (x & 255) | (z & 255) << 8 | (y & 255) << 16;
}

static RARE uint32_t copied(uint32_t from, uint32_t bytes)
{
    uint32_t to = object_memory(bytes);
    memcpy(KEPT(Word, to), KEPT(Word, from), bytes);
    return to;
}

/* The corners of a pose, kept or unpacked now. last: what the packing needs to know of the corner before, and then of its last one. */
static RARE SMALL uint32_t unpacked(int i, uint32_t packing, uint32_t n, const Model *m)
{
    const struct Again *next = KEPT(struct Again, m->again_at), *end = next + m->n_again;
    uint32_t at = pose[i].at, loads = loads_at(at, packing, at + 3 * n), k, j;
    KeptPose *e = &poses[(at * 2654435761u >> 24) * 2];
#define THAT_POSE(e) ((e)->at == at && (e)->n == n && (e)->packing == packing)
    if (!THAT_POSE(e)) {
        KeptPose *o = BESIDE(poses, e), *old = e[1].given < e->given ? e + 1 : e;
        if (THAT_POSE(e + 1)) e++;
        else if (THAT_POSE(o)) e = o;
        else if (THAT_POSE(o + 1)) e = o + 1;
        else {
            if (old->given && FRESH(old->given)) { if (o->given < old->given) old = o; if (o[1].given < old->given) old = o + 1; }
            e = old;
        }
    }
    if (THAT_POSE(e) && e->loads == loads && e->given && FRESH(e->given)
        && (!packing || e->first == pose[i].last || (mem_r32(packing) & 0x1FF) == 0x1FF)) { /* 8 bits for each number of the first corner: it does not go by the one before, which is whatever the last object left there */
        pose[i].last = packing ? (pose[i].last & 0xFF000000) | (e->last & 0xFFFFFF) : e->last;
        if (AGEING(e->given)) { e->place = copied(e->place, (n + 7) / 8 * 24); e->given = object_given; }
        return e->place;
    }
    n_unpacked++;
    e->at = at; e->packing = packing; e->n = n; e->loads = loads; e->first = pose[i].last;
    e->place = object_memory((n + 7) / 8 * 24);
    e->given = object_given;
    model.packing = packing;
    if (packing) unpack(&pose[i], packing, n, KEPT(uint64_t, e->place), next, end);
    else for (k = 0; k < n; k += 8) {
        union { uint8_t b[24]; uint64_t d[3]; } eight;
        for (j = 0; j < 8; j++) {
            uint32_t v = 0;
            if (next < end && next->to == k + j) { /* one there was already, long enough ago to have been written */
                const uint8_t *was = KEPT(uint8_t, e->place) + next->from / 8 * 24u + next->from % 8;
                eight.b[j] = was[0]; eight.b[8 + j] = was[8]; eight.b[16 + j] = was[16];
                next++;
                continue;
            }
            if (k + j < n) {
                v = next_corner(&pose[i], 0);
            }
            eight.b[j] = (uint8_t)v; eight.b[8 + j] = (uint8_t)(v >> 16); eight.b[16 + j] = (uint8_t)(v >> 8);
        }
        for (j = 0; j < 3; j++) KEPT(uint64_t, e->place)[k / 8 * 3 + j] = eight.d[j];
    }
    e->last = pose[i].last;
    return e->place;
}

/* The triangles of a polished model, coloured for how it is turned now: what shine does, in whole numbers and once for each
 * direction, of which a model has a few dozen, and of each side (walk). glints: the table's address. */
static RARE uint32_t polished(const Model *m, uint32_t picture, uint32_t fog, uint32_t glints)
{
    static struct { uint32_t turn, colour; } known_as[128 + FAR_COLOR];
    static uint32_t turn;
    uint32_t to = object_passing(picture, m->n_faces * (uint32_t)sizeof(ObjectFace)), own = gte_read(6), k, i, p;
    const Word *from = KEPT(Word, m->faces);
    Word *out = KEPT(Word, to);
    int32_t l[6], far[3], base[3], step[3];
    const ObjectTexture *textures = KEPT(ObjectTexture, m->textures);
    uint32_t (*const paint)(uint32_t, uint32_t, uint32_t, const ObjectTexture *) = object_hooks.paint_one; /* asked for once: what is written here may keep taking the place of object_hooks in the cache */
    { uint32_t a = gte_read(32 + 8), b = gte_read(32 + 9), c = gte_read(32 + 11), d = gte_read(32 + 12);
      l[0] = (int16_t)a; l[1] = (int32_t)a >> 16; l[2] = (int16_t)b; l[3] = (int16_t)c; l[4] = (int32_t)c >> 16; l[5] = (int16_t)d; }
    for (i = 0; i < 3; i++) {
        far[i] = (int32_t)gte_read(32 + 21 + (int)i); base[i] = (int32_t)(own >> 8 * i & 255) << 4;
        step[i] = far[i] - base[i]; step[i] = step[i] > 32767 ? 32767 : step[i] < -32768 ? -32768 : step[i];
    }
    turn++;
    for (p = 0; p < m->n_parts; p++) for (from = KEPT(Word, m->faces) + m->part[p].face * 5u, out = KEPT(Word, to) + m->part[p].face * 5u, k = m->part[p].n; k; k--, from += 5, out += 5) {
        uint32_t n = from[2] & (127 + FAR_COLOR), uv = from[3], c; union { uint32_t word; uint16_t half[2]; } how;
        how.word = from[1];
        if (known_as[n].turn != turn) {
            uint32_t v = mem_r32(m->colors + 4 * (n & 127)), glint = 0, sum = 0;
            int32_t x = (int8_t)v * 32, y = (int8_t)(v >> 8) * 32, z = (int8_t)(v >> 16) * 32, to_light = (l[0] * x + l[1] * y + l[2] * z) >> 12, mix;
            z = (l[3] * x + l[4] * y + l[5] * z) >> 12 >> 3;
            mix = (int32_t)(((uint32_t)(to_light + 0x1000) * 7 + 0x2000) >> 4);
            if (n & FAR_COLOR) mix = (int32_t)((uint32_t)mix >> 1);
            mix -= (int32_t)fog;
            if (mix < 0) mix = 0;
            z = (z < 0 ? -z : z) - 0x180;
            if (z >= 0) glint = mem_r8(glints + (z < 0x80 ? (uint32_t)z : 0x7F));
            if (n & FAR_COLOR) glint >>= 3;
#define CHANNEL(i) { int32_t c = (base[i] + (step[i] * mix >> 12)) >> 4; c = (c < 0 ? 0 : c > 255 ? 255 : c) + (int32_t)glint; sum |= (uint32_t)(c > 255 ? 255 : c) << 8 * (i); }
            CHANNEL(0) CHANNEL(1) CHANNEL(2) /* (as a loop it went mostly into counting) */
#undef CHANNEL
            known_as[n].turn = turn; known_as[n].colour = sum;
        }
        c = paint(known_as[n].colour, !uv ? 0x30 : (uv & 0x600000) == 0x600000 ? 0x134 : 0x36, uv, &textures[how.half[1] >> 5]);
        out[0] = from[0]; out[1] = how.word; out[2] = out[3] = out[4] = c;
    }
    return to;
}

/* Returns 0, having changed nothing that matters, if this object has to go as commands.
 * mirror: the third loop (8003EC88), which draws the object mirrored vertically (column 1 of the rotation negated,
 * origin moved by level_2, colours shifted and masked, base P_BASE_3) and then as it is (base P_BASE_2).
 * glints, or 0: polished, and where its table is; or GLOWS or FADES.
 * turn_it: with water, its corners are turned by the light matrix first (turned): the two matrices go as one.
 * water, or 0: with mirror, the height the object is cut at both times: only what is over it (its y greater) is seen.
 * BOTH_HALVES in place of mirror: not mirrored, but what is under that height is drawn as well, with the colours and the base that
 * the mirrored one has. With water and no mirror, only what is over it. */
enum { BOTH_HALVES = 2 };
/* The coprocessor's matrix, with the one the reflections keep in the light matrix before it, and between them, if mirror, y turned
 * round and moved up by level (its upper half). 0: some number does not fit. */
static RARE SMALL int two_turns(uint32_t *out, int mirror, int32_t level)
{
    int32_t m[2][9], v[9];
    int i, j, k;
    for (k = 0; k < 2; k++) for (i = 0; i < 9; i++) m[k][i] = (int16_t)(gte_read(32 + 8 * k + i / 2) >> (i & 1) * 16);
    for (i = 0; i < 3; i++) out[5 + i] = gte_read(32 + 5 + i) + (mirror ? (uint32_t)(m[0][3 * i + 1] * level >> 12) : 0);
    if (mirror) for (i = 1; i < 9; i += 3) m[0][i] = -m[0][i];
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) {
        int64_t sum = 2048;
        for (k = 0; k < 3; k++) sum += (int64_t)m[0][3 * i + k] * m[1][3 * k + j];
        v[3 * i + j] = (int32_t)(sum >> 12);
        if (v[3 * i + j] != (int16_t)v[3 * i + j]) return 0;
    }
    for (i = 0; i < 4; i++) out[i] = (uint32_t)(uint16_t)v[2 * i] | (uint32_t)v[2 * i + 1] << 16;
    out[4] = (uint32_t)v[8];
    return 1;
}

/* The first of a model's textures, from k on, that does not show what it did or has lost its place. By itself, with all it needs
 * in registers: a model may have 150, and in hand_object the stack and the model kept taking each other's place in the cache. */
static RARE uint32_t unchanged(const Model *m, uint32_t k, uint32_t time)
{
    const State *st = KEPT(State, m->states);
    const ObjectTexture *t = KEPT(ObjectTexture, m->textures);
    uint32_t n = m->n_textures, series = m->series;
    int (*const still)(uint32_t) = scene_hooks.still;
    for (; k < n; k++) {
        uint32_t id = st[k].id;
        if ((id >> 16 & 0x100 ? texture(id >> 16, series, time) : id >> 16) != (id & 0xFFFF) || !still(t[k].what)) break;
    }
    return k;
}

#ifdef LIGHT_LAYER
/* Do all its textures add light? As the game says it: that some have solid texels too is found when they are made. 3: and some of it has no texture, which is for the layer whatever its size (walk), and in two halves (light_pair). */
static RARE SMALL int only_light(const Model *m, uint32_t time)
{
    uint32_t k, uv[3], kind = m->n_textures != 0;
    for (k = 0; k < m->n_textures; k++) {
        uint32_t id = texture(KEPT(State, m->states)[k].id >> 16, m->series, time);
        if (m->shiny == 2) { if (!id) kind = 3; continue; } /* all of it adds */
        if (!id || texture_words(m, id, uv, 0) != 0x36 || (uv[1] & 0x600000) != 0x200000) return 0;
    }
    return (int)kind;
}

/* Where on the screen an object can be, from the smallest and the biggest of its corners' numbers. Returns the depth of its middle, 0
 * if some of it is too near to say. */
static RARE SMALL uint32_t light_box(const Model *m, const ObjectCall *o, int *box, uint32_t *near)
{
    uint8_t low[3] = { 255, 255, 255 }, high[3] = { 0, 0, 0 };
    int32_t from[3], to[3];
    uint32_t k, i, j, xy, z;
    for (k = 0; k < m->n_corners; k += 8) for (i = 0; i < (uint32_t)model.poses; i++) for (j = 0; j < 3; j++) {
        const uint64_t eight = KEPT(uint64_t, o->pose[i])[k / 8 * 3 + j];
        uint32_t n = m->n_corners - k < 8 ? m->n_corners - k : 8, h;
        for (h = 0; h < n; h++) {
            uint8_t v = ((const uint8_t *)&eight)[h];
            if (v < low[j]) low[j] = v;
            if (v > high[j]) high[j] = v;
        }
    }
    for (j = 0; j < 3; j++) { from[j] = low[j] * 32 + o->origin[j]; to[j] = high[j] * 32 + o->origin[j]; }
    box[0] = box[1] = 9999; box[2] = box[3] = -9999;
    for (k = 0; k < 8; k++) {
        int x, y;
        gte_point(((uint32_t)(k & 1 ? to[0] : from[0]) & 0xFFFF) | (uint32_t)(k & 2 ? to[1] : from[1]) << 16, (uint32_t)(k & 4 ? to[2] : from[2]), &xy, &z);
        if (z < 200) return 0;
        if (!k || z < *near) *near = z;
        x = (int16_t)xy; y = (int32_t)xy >> 16;
        if (x - 2 < box[0]) box[0] = x - 2;
        if (x + 2 > box[2]) box[2] = x + 2;
        if (y - 2 < box[1]) box[1] = y - 2;
        if (y + 2 > box[3]) box[3] = y + 2;
    }
    gte_point(((uint32_t)((from[0] + to[0]) / 2) & 0xFFFF) | (uint32_t)((from[1] + to[1]) / 2) << 16, (uint32_t)((from[2] + to[2]) / 2), &xy, &z);
    *near = z > *near ? z - *near : 0; /* how much nearer some of it is */
    return z;
}
#endif

static int photo; /* the model that draw has at hand is one of those (Model) */
static RARE int hand_object(int two_bases, uint32_t average, uint32_t screen, int mirror, uint32_t shift, uint32_t mask, uint32_t level_2, const int32_t *water, int turn_it, uint32_t glints)
{
    const uint32_t *r = cpu.r;
    Scene *s = scene_now(r[FP] + TABLE, screen);
    uint32_t loads = loads_at(r[S2], r[S6], r[S1]), time = ram_r32(PAD(P_TIME)), flags = ram_r32(PAD(SECOND ? P_FLAGS_SECOND : P_FLAGS)), far = 0, sum = 0, k;
    Model *m = &models[(r[S2] * 2654435761u >> 25) * 2];
    Pose as_they_were[2];
    ObjectCall o;
    static uint8_t paint_these[sizeof order / sizeof *order];
    int again = 0, some = 0, taken, look = glints == GLOWS ? 2 : glints == FADES ? 4 : glints == VEILS ? 6 : glints & GLASS ? 3 : glints != 0;
    uint32_t faces, need, g0 = 0, g2 = 0, g3 = 0, pose0[2];
    int32_t origin_y = (int16_t)(model.origin_xy >> 16) & ~1, origin_y_m = origin_y, r12 = 0, r22 = 0, r32 = 0;
    uint32_t turns[2][8], as_it_was[8];

    photo = 0;
    if (!s || model.mask != (model.poses == 1 ? SECOND ? 0x03FC03FCu : 0x1FE01FE0u : 0x00FF00FFu)) { n_refused++; return 0; }
    if (turn_it) {
        if ((level_2 & 0xFFFF) || !two_turns(turns[0], mirror == 1, (int32_t)level_2 >> 16) || !two_turns(turns[1], 0, 0)) { n_refused++; return 0; }
        for (k = 0; k < 8; k++) as_it_was[k] = gte_read(32 + (int)k);
    } else if (mirror == 1) {
        int32_t level = (int16_t)(level_2 >> 16);
        origin_y_m = origin_y - level;
        g0 = gte_read(32 + 0); g2 = gte_read(32 + 2); g3 = gte_read(32 + 3);
        r12 = (int16_t)(g0 >> 16); r22 = (int16_t)g2; r32 = (int16_t)(g3 >> 16);
        if ((level_2 & 0xFFFF) || origin_y_m != (int16_t)origin_y_m
            || r12 == -32768 || r22 == -32768 || r32 == -32768) { n_refused++; return 0; }
    }
#define WHERE(w) do { for (k = 0; k < 8; k++) gte_write(32 + (int)k, (w)[k]); } while (0)
#define THAT_ONE(m) ((m)->list == r[S2] && (m)->colors == r[S6] && (m)->table == r[S1] && (m)->series == r[S0] && (m)->shiny == look)
    if (!THAT_ONE(m)) {
        Model *o = BESIDE(models, m), *old = m[1].used < m->used ? m + 1 : m;
        if (THAT_ONE(m + 1)) m++;
        else if (THAT_ONE(o)) m = o;
        else if (THAT_ONE(o + 1)) m = o + 1;
        else {
            if (old->used + 2 >= s->turn) { if (o->used < old->used) old = o; if (o[1].used < old->used) old = o + 1; }
            m = old;
        }
    }
    if (THAT_ONE(m) && water && !m->small) for (k = 0; k < m->n_parts && k < OBJECT_PARTS; k++) if (m->part[k].n_corners > OBJECT_CUT_CORNERS) { m->small = 1; m->loads = ~loads; break; }
    if (!THAT_ONE(m) || m->loads != loads || (m->n_faces && (m->faces == ~0u || !FRESH(m->at)))) { /* ~0: seen, but there was no room left in that picture to prepare it */
        if (!THAT_ONE(m)) { m->small = water != 0; m->apart = 0; }
        m->shiny = (uint8_t)look;
        m->list = r[S2]; m->colors = r[S6]; m->table = r[S1]; m->series = r[S0]; m->loads = loads;
        m->faces = ~0u; m->faces_m = ~0u; m->faces_s = ~0u; m->photo = 0;
        again = walk(m, r[T0], two_bases, 0, ~0u, ~0u, 0);
        if (!again && !m->apart) { m->apart = 1; again = walk(m, r[T0], two_bases, 0, ~0u, ~0u, 0); }
        if (!again && m->small == 1) { m->small = 2; again = walk(m, r[T0], two_bases, 0, ~0u, ~0u, 0); }
        if (!again) m->n_faces = 0; /* too big, or empty */
    }
    taken = m->used == s->turn && !again; /* already in this picture, perhaps with other textures (two kinds of crate): what was handed over then may still have to be read */
    m->used = s->turn;
    need = mirror ? 2u * m->n_faces : m->n_faces;
    photo = m->photo;
    if (!m->n_faces || s->faces + need > OBJECT_FACES || object_given - scene_since() > KEPT_MEMORY / 4) { n_refused++; return 0; }
    if (water) for (k = 0; k < m->n_parts; k++) if (m->part[k].n_corners > OBJECT_CUT_CORNERS) { n_refused++; return 0; }
    s->faces += (int)need;

    if (!(look & 1)) for (k = 0; k < 3; k++) { uint32_t c = gte_read(32 + 21 + (int)k); far |= ((int32_t)c < 0 ? 0 : c > 0xFF0 ? 255 : c >> 4) << (8 * k); }
    if (look != 4 && !(flags & 0xFFFF)) far = m->far; /* no fog, no colour of its */
    if (!again && AGEING(m->at)) {
        m->textures = copied(m->textures, m->n_textures * (uint32_t)sizeof(ObjectTexture));
        m->states = copied(m->states, m->n_textures * (uint32_t)sizeof(State));
        m->faces = copied(m->faces, m->n_faces * (uint32_t)sizeof(ObjectFace));
        m->again_at = copied(m->again_at, m->n_again * (uint32_t)sizeof *repeats);
        m->at = object_given;
    }
    if (mirror && m->faces_m != ~0u && FRESH(m->at_m) && AGEING(m->at_m)) { m->faces_m = copied(m->faces_m, m->n_faces * (uint32_t)sizeof(ObjectFace)); m->at_m = object_given; }
    if (again) {
        m->textures = object_memory(m->n_textures * (uint32_t)sizeof(ObjectTexture));
        m->states = object_memory(m->n_textures * (uint32_t)sizeof(State));
        m->faces = object_memory(m->n_faces * (uint32_t)sizeof(ObjectFace));
        m->faces_m = ~0u;
        m->again_at = object_memory(m->n_again * (uint32_t)sizeof *repeats);
        for (k = 0; k < m->n_again; k++) KEPT(struct Again, m->again_at)[k] = repeats[k];
        m->at = object_given;
        for (k = 0; k < m->n_textures; k++) KEPT(State, m->states)[k].id = (uint32_t)order[k] << 16 | 0xFFFF;
#ifdef LIGHT_LAYER
        m->light = object_hooks.light && (!look || look == 2) && !water && !mirror ? (uint8_t)only_light(m, time) : 0;
#endif
        n_walked++;
    }
#ifdef LIGHT_LAYER
    if (m->light == 1 && !water && !mirror) { /* the first time it is big, for good */
        const Pose was[2] = { pose[0], pose[1] };
        int box[4];
        for (k = 0; k < (uint32_t)model.poses; k++) o.pose[k] = unpacked((int)k, r[GP], m->n_corners, m);
        pose[0] = was[0]; pose[1] = was[1];
        o.origin[0] = (int16_t)model.origin_xy; o.origin[1] = origin_y; o.origin[2] = (int16_t)model.origin_z;
        if (!light_box(m, &o, box, &k) || (box[2] - box[0]) * (box[3] - box[1]) >= LIGHT_BIG) { m->light = 2; again = 1; }
    }
textures:
#endif
    for (k = 0; (k = far == m->far ? unchanged(m, k, time) : k) < m->n_textures; k++) { /* what each shows now, and whether the platform still has it */
        State *st = &KEPT(State, m->states)[k];
        ObjectTexture *t = &KEPT(ObjectTexture, m->textures)[k];
        uint32_t id = st->id, tex = texture(id >> 16, m->series, time), uv[3], tint;
        if (taken == 1) {
            m->textures = copied(m->textures, m->n_textures * (uint32_t)sizeof *t);
            t = &KEPT(ObjectTexture, m->textures)[k];
            taken = 2;
        }
        object_hooks.texture(t, texture_words(m, tex, uv, id >> 16 & FAR_SIDE) | FOR_LAYER(m), uv, far, &tint);
#ifdef LIGHT_LAYER
        if (m->light > 1 && !tint) { m->light = 0; again = 1; m->far = ~far; goto textures; } /* it was not all light: all of it the usual way */
#endif
        if ((id & 0xFFFF) == 0xFFFF) again = 1;
        else if (tint != st->tint) { /* an animated light, for one: its triangles, and no others, are painted again */
            if (!some) memset(paint_these, 0, m->n_textures);
            paint_these[k] = some = 1;
        }
        st->id = (id & 0xFFFF0000) | tex;
        st->tint = tint;
    }
    m->far = far;
    if (!(look & 1)) for (k = 0; k < m->n_colors; k++) sum = (sum << 5 | sum >> 27) ^ mem_r32(m->colors + 4 * k);
    if (sum != m->sum) again = 1;
    m->sum = sum;
    if (again || some) {
        if (taken) m->faces = again ? object_memory(m->n_faces * (uint32_t)sizeof(ObjectFace)) : copied(m->faces, m->n_faces * (uint32_t)sizeof(ObjectFace));
        m->faces_m = ~0u;
        walk(m, r[T0], two_bases, 0, ~0u, m->faces, again ? 0 : paint_these);
        n_painted++;
    }
    if (mirror && (m->faces_m == ~0u || !FRESH(m->at_m) || m->shift != shift || m->mask != mask)) {
        m->faces_m = object_memory(m->n_faces * (uint32_t)sizeof(ObjectFace));
        m->at_m = object_given; m->shift = shift; m->mask = mask;
        walk(m, r[T0], two_bases, shift, mask, m->faces_m, 0);
        n_painted++;
    }

    faces = look & 1 ? polished(m, s->turn, flags & 0xFFFF, glints & ~(uint32_t)GLASS) : m->faces;
    memcpy(as_they_were, pose, sizeof pose);
    for (k = 0; k < (uint32_t)model.poses; k++) o.pose[k] = unpacked((int)k, r[GP], m->n_corners, m);
    if (model.poses == 1) o.pose[1] = o.pose[0];
    pose0[0] = o.pose[0]; pose0[1] = o.pose[1];
    o.textures = m->textures;
    o.origin[0] = (int16_t)model.origin_xy; o.origin[1] = origin_y; o.origin[2] = (int16_t)model.origin_z;
    o.base[0] = (int32_t)ram_r32(PAD(two_bases || mirror || water ? P_BASE_2 : P_BASE)); o.base[1] = look & 1 ? o.base[0] - (look == 1 ? 2 : 10) : (int32_t)ram_r32(PAD(P_BASE_3)); /* of a polished thing, for what is seen from behind */
    o.back = look & 1 ? o.base[0] - o.base[1] : 0;
    o.average = (int32_t)average;
    o.cut = water != 0;
    o.shadow = 0; o.fade = look == 4;
#ifdef LIGHT_LAYER
    o.light = 0;
#endif
    o.level = water ? *water : 0;
    o.up[0] = 0; o.up[1] = 4096; o.up[2] = 0;
    if (turn_it) { o.up[0] = (int16_t)(gte_read(32 + 9) >> 16); o.up[1] = (int16_t)gte_read(32 + 10); o.up[2] = (int16_t)(gte_read(32 + 10) >> 16); }
#ifdef R64_FIRST_GAMES
    o.small = second;
#endif
    o.side = flags & 0x80000000; o.fog = flags & 0xFFFF; o.screen = screen;
    if (mirror) {
        o.origin[1] = origin_y_m;
        o.level -= origin_y - origin_y_m;
        if (!two_bases) o.base[0] = o.base[1]; /* P_BASE_3 for the mirrored pass */
        if (mirror == 1) o.side ^= 0x80000000u;
        else { o.level = -o.level; for (k = 0; k < 3; k++) o.up[k] = (int16_t)-o.up[k]; }
        if (turn_it) WHERE(turns[0]);
        else if (mirror == 1) {
        gte_write(32 + 0, (g0 & 0xFFFFu) | ((uint32_t)(uint16_t)(-r12) << 16));
        gte_write(32 + 2, (g2 & 0xFFFF0000u) | (uint16_t)(-r22));
        gte_write(32 + 3, (g3 & 0xFFFFu) | ((uint32_t)(uint16_t)(-r32) << 16));
        }
        for (k = 0; k < m->n_parts; k++) {
            uint32_t i, ahead = m->part[k].corner / 8 * 24u - (k ? m->part[k - 1].corner / 8 * 24u : 0);
            for (i = 0; i < 2; i++) o.pose[i] += ahead;
            o.faces = m->faces_m + m->part[k].face * (uint32_t)sizeof(ObjectFace);
            o.n_faces = m->part[k].n;
            o.n_corners = m->part[k].n_corners;
            if (!object_hooks.draw(s, &o)) {
                if (turn_it) WHERE(as_it_was);
                else if (mirror == 1) { gte_write(32 + 0, g0); gte_write(32 + 2, g2); gte_write(32 + 3, g3); }
                memcpy(pose, as_they_were, sizeof pose);
                model.packing = r[GP];
                n_refused++;
                return 0;
            }
            s->objects++;
        }
        if (mirror == 1 && !turn_it) { gte_write(32 + 0, g0); gte_write(32 + 2, g2); gte_write(32 + 3, g3); }
        o.pose[0] = pose0[0]; o.pose[1] = pose0[1];
        o.origin[1] = origin_y;
        o.level = water ? *water : 0;
        if (mirror == BOTH_HALVES) for (k = 0; k < 3; k++) o.up[k] = (int16_t)-o.up[k];
        o.base[0] = (int32_t)ram_r32(PAD(P_BASE_2));
        o.side = flags & 0x80000000;
    }
    if (turn_it) WHERE(turns[1]);
#ifdef LIGHT_LAYER
    if (m->light > 1) {
        int box[6], fresh = o.base[0] > 0x7FF; /* a base beyond the end of the table: the game wants it over everything */
        uint32_t near = 0, z = light_box(m, &o, box, &near);
        int32_t slot = o.base[0] - (int32_t)(3 * (z * (uint32_t)average >> 11) >> 6);
        if (!z) { box[0] = box[1] = 0; box[2] = (int)(screen & 0xFFFF); box[3] = (int)(screen >> 16); }
        slot = slot < 0 ? 0 : slot > 0x7FF ? 0x7FF : slot;
        box[4] = (int)z;
        box[5] = 3 * (int)(near * (uint32_t)average >> 11) >> 7; /* half of the way from the middle to the nearest */
        if (z && m->light == 3) fresh |= 2;
        o.light = object_hooks.light(s, -slot, box, &fresh); /* its place in the order, not its depth: of two flashes in one place, one may be for the top of everything */
        if (o.light) for (; fresh; fresh--) { /* 2: its nearer half, and then the other, in the list before */
            const int32_t there = slot + (!(o.light >> 16) ? 0 : fresh == 2 ? box[5] : -box[5]);
            uint32_t out = ram_r32(PAD(P_OUT)), at = r[FP] + TABLE + 4 * (uint32_t)(there < 0 ? 0 : there > 0x7FF ? 0x7FF : there);
            ram_w32(MEM_AT(out), ram_r32(MEM_AT(at)) | 2 << 24); ram_w32(MEM_AT(out + 4), GPU_LIGHT_LIST); ram_w32(MEM_AT(out + 8), (o.light & 0xFFFF) - (o.light >> 16 && fresh == 1));
            PUT(at, out & 0xFFFFFF);
            ram_w32(PAD(P_OUT), out + 12);
        }
    }
#endif
    for (k = 0; k < m->n_parts; k++) {
        uint32_t i, ahead = m->part[k].corner / 8 * 24u - (k ? m->part[k - 1].corner / 8 * 24u : 0);
        for (i = 0; i < 2; i++) o.pose[i] += ahead;
        o.faces = faces + m->part[k].face * (uint32_t)sizeof(ObjectFace);
        o.n_faces = m->part[k].n;
        o.n_corners = m->part[k].n_corners;
        if (!object_hooks.draw(s, &o)) { /* what stops it is the same for all its parts: it can only be the first */
            if (turn_it) WHERE(as_it_was);
            memcpy(pose, as_they_were, sizeof pose);
            model.packing = r[GP];
            n_refused++;
            return 0;
        }
        s->objects++;
    }
    if (turn_it) WHERE(as_it_was);
    s->ahead = ram_r32(ram + s->table) & 0x1FFFFC;
    n_handed++;
    if (r[GP]) for (k = 0; k < (uint32_t)model.poses; k++) ram_w32(PAD(P_LAST + 4 * k), pose[k].last);
    if (SECOND) cpu.r[S7] = ram_r32(PAD(P_OUT));
    cpu.r[RA] = ram_r32(PAD(P_RETURN));
    return 1;
}

/* The model as the registers give it on entering the loop. */
static SMALL void take_model(int poses)
{
    const uint32_t *r = cpu.r;
    int i;
    model.packing = r[GP];
    model.colors = r[S6];
    model.mask = r[T1];
    model.poses = poses;
    model.origin_xy = ram_r32(PAD(P_ORIGIN));
    model.origin_z = ram_r32(PAD(P_ORIGIN + 4));
    for (i = 0; i < 2; i++) {
        pose[i].at = r[S4 + i];
        pose[i].bits = r[i ? SP : T3];
        pose[i].used = (int)r[T4];
        pose[i].last = ram_r32(PAD(P_LAST + 4 * i));
    }
}

/* A command of len words at out, hooked into the table at slot; returns where the next one goes. */
static SMALL uint32_t put_command(uint32_t out, uint32_t slot, const uint32_t *words, uint32_t len)
{
    uint32_t k;
    about_to_fill(MEM_AT(out), 4 + 4 * len);
    PUT(out, mem_r32(slot) | len << 24);
    PUT(slot, out & 0xFFFFFF);
    for (k = 0; k < len; k++) PUT(out + 4 + 4 * k, words[k]);
    return out + 4 + 4 * len;
}

/* The same for a platform that turns the corners itself: an object like any other, but for its triangles, all white, which
 * go to a list of their own; and in the game's, two words that say when to draw it. 0: nothing done. */
static RARE SMALL int sil_list(Model *m, uint32_t edge, uint32_t flags, uint32_t table)
{
    ObjectCall o;
    Scene *s = scene_now(table, edge);
    uint32_t k, i, out = ram_r32(PAD(P_OUT));
    if (!s || s->faces + m->n_faces > OBJECT_FACES || !(o.shadow = object_hooks.shadow(s))) return 0;
    for (k = 0; k < (uint32_t)model.poses; k++) o.pose[k] = unpacked((int)k, cpu.r[GP], m->n_corners, m);
    if (model.poses == 1) o.pose[1] = o.pose[0];
    if (m->faces_s == ~0u || !FRESH(m->at_s)) {
        const Word *from = KEPT(Word, m->faces);
        Word *to;
        m->faces_s = object_memory(m->n_faces * (uint32_t)sizeof(ObjectFace));
        m->at_s = object_given;
        to = KEPT(Word, m->faces_s);
        for (k = 0; k < m->n_faces; k++, from += 5, to += 5) {
            union { uint32_t word; uint16_t half[2]; } how;
            how.word = from[1]; how.half[1] = (uint16_t)((how.half[1] & (FACE_ONE_SIDED | FACE_TURNED)) | FACE_NO_FOG);
            to[0] = from[0]; to[1] = how.word; to[2] = to[3] = to[4] = ~0u;
        }
    }
    o.textures = 0; o.average = 0; o.base[0] = o.base[1] = o.back = 0;
    o.origin[0] = (int16_t)model.origin_xy; o.origin[1] = (int16_t)(model.origin_xy >> 16) & ~1; o.origin[2] = (int16_t)model.origin_z;
    o.side = flags & 0x80000000; o.fog = 0; o.fade = 0; o.screen = edge; o.cut = 0; o.level = 0;
#ifdef LIGHT_LAYER
    o.light = 0; /* left out, what the stack had there made the shadow half as wide, or did not, from one ROM to another */
#endif
    o.up[0] = o.up[1] = o.up[2] = 0;
#ifdef R64_FIRST_GAMES
    o.small = 0;
#endif
    for (k = 0; k < m->n_parts; k++) {
        uint32_t ahead = m->part[k].corner / 8 * 24u - (k ? m->part[k - 1].corner / 8 * 24u : 0);
        for (i = 0; i < 2; i++) o.pose[i] += ahead;
        o.faces = m->faces_s + m->part[k].face * (uint32_t)sizeof(ObjectFace);
        o.n_faces = m->part[k].n;
        o.n_corners = m->part[k].n_corners;
        if (!object_hooks.draw(s, &o)) return 0; /* the first, or none; unpacked is for whoever does it now to ask again */
    }
    s->faces += m->n_faces;
    ram_w32(MEM_AT(out), ram_r32(MEM_AT(table)) | 2 << 24); ram_w32(MEM_AT(out + 4), GPU_SHADOW_LIST); ram_w32(MEM_AT(out + 8), o.shadow);
    PUT(table, out & 0xFFFFFF);
    ram_w32(PAD(P_OUT), out + 12);
    return 1;
}

/* Fast path for SILHOUETTE (the hero's shadow): when the model is already in
 * object_hooks.memory by hand_object (its poses may not be: the shadow comes first, and unpacks them for both), decode straight from the SoA pose blocks, skip colours and
 * textures, keep the ordering table head in a local variable, and write packets of many triangles inline (GPU_SILHOUETTE, r64.h). */
static RARE SMALL int sil_draw(uint32_t edge)
{
    uint32_t sil_xy[OBJECT_CORNERS] __attribute__((uninitialized)); /* skip libdragon's pattern fill on every shadow */
    const uint32_t *r = cpu.r;
    uint32_t list = r[S2], table = r[FP] + 0x20, out = ram_r32(PAD(P_OUT)), head, packet, held;
    uint32_t flags = ram_r32(PAD(P_FLAGS)), ox = model.origin_xy, oz = model.origin_z, k;
    Model *m = &models[(list * 2654435761u >> 25) * 2];
    const uint8_t *base0, *base1;
    const ObjectFace *faces;

    if (!r[T9] || model.mask != (model.poses == 1 ? 0x1FE01FE0u : 0x00FF00FFu)) return 0;
    { /* of its four places, the one seen last: a hero that has just appeared (veiled) has left another, that nobody brings up to date */
        Model *o = BESIDE(models, m), *const four[4] = { m, m + 1, o, o + 1 };
        for (k = 1; k < 4; k++) if (four[k]->list == list && (m->list != list || four[k]->used > m->used)) m = four[k];
    }
    if (m->list != list || ram_r32(MEM_AT(list - 4)) != r[T0] || (uint32_t)(m->n_faces - 1) >= 2046u || m->faces == ~0u || !FRESH(m->at)
        || (m->loads & 0xFFu) != cd_loaded[list >> 16 & 31]) return 0;
    if (object_given - scene_since() > KEPT_MEMORY / 4) return 0;

    if (object_hooks.shadow) {
        const Pose was[2] = { pose[0], pose[1] };
        if (sil_list(m, edge, flags, table)) goto done;
        pose[0] = was[0]; pose[1] = was[1];
    }
    base0 = base1 = object_hooks.memory + unpacked(0, r[GP], m->n_corners, m);
    if (model.poses == 2) base1 = object_hooks.memory + unpacked(1, r[GP], m->n_corners, m);
    faces = KEPT(ObjectFace, m->faces);
    head = ram_r32(MEM_AT(table));
#define PACKET_BEGINS (packet = out, out += 8, held = 0)
#define PACKET_ENDS do { ram_w32(MEM_AT(packet), head | (1 + 3 * held) << 24); ram_w32(MEM_AT(packet + 4), GPU_SILHOUETTE); head = packet & 0xFFFFFFu; } while (0)
    PACKET_BEGINS;
    for (k = 0; k < m->n_parts; k++) {
        uint32_t off = (m->part[k].corner / 8) * 24u, nc = m->part[k].n_corners;
        uint32_t f_end = (uint32_t)m->part[k].face + m->part[k].n, f_i;
        const uint8_t *b0 = base0 + off, *b1 = base1 + off;

        n_corners += nc;
        n_projected += nc;
        gte_shape(b0, b1, nc, ox, oz, sil_xy);

        for (f_i = m->part[k].face; f_i < f_end; f_i++) {
            const ObjectFace *f = &faces[f_i];
            uint32_t a_xy = sil_xy[f->corner[0] >> 2], b_xy = sil_xy[f->corner[1] >> 2], c_xy = sil_xy[f->corner[2] >> 2];
            uint32_t all, some;
            n_triangles++;
            if (f->how & FACE_ONE_SIDED) {
                int32_t ax = (int16_t)a_xy, ay = (int32_t)a_xy >> 16;
                int32_t bx = (int16_t)b_xy, by = (int32_t)b_xy >> 16;
                int32_t cx = (int16_t)c_xy, cy = (int32_t)c_xy >> 16;
                int32_t area = ax * (by - cy) + bx * (cy - ay) + cx * (ay - by);
                int32_t side = (int32_t)((uint32_t)area ^ flags ^ ((f->how & FACE_TURNED) ? 0x80000000u : 0u));
                if (!area || side <= 0) continue;
            }
            all = a_xy & b_xy & c_xy;
            some = (a_xy - edge) | (b_xy - edge) | (c_xy - edge);
            if ((all | ~some) & 0x80008000u) continue;
            n_drawn++;
            { /* one more in the packet at hand (GPU_SILHOUETTE), which hangs in front of the ones before it when it is full */
                uint8_t *op = MEM_AT(out);
#ifdef __mips__
                if ((out & 15) != 4) __asm__ volatile ("cache 0x0D, 0(%0)" : : "r" (((uintptr_t)op + 15) & ~(uintptr_t)15) : "memory"); /* the line that begins here or in the next two words: about_to_fill */
#endif
                ram_w32(op, a_xy);
                ram_w32(op + 4, b_xy);
                ram_w32(op + 8, c_xy);
            }
            out += 12;
            if (++held == IN_PACKET) { PACKET_ENDS; PACKET_BEGINS; }
        }
    }
    if (held) PACKET_ENDS; else out = packet;
    PUT(table, head);
    ram_w32(PAD(P_OUT), out);
done:
    if (r[GP]) {
        ram_w32(PAD(P_LAST), pose[0].last);
        if (model.poses == 2) ram_w32(PAD(P_LAST + 4), pose[1].last);
    }
    cpu.r[RA] = ram_r32(PAD(P_RETURN));
    n_sil_fast++;
    return 1;
}

/* Two commands of places where hardly anything can be seen. Each corner in its own colour up to a distance (8003FA9C),
 * and from there on less and less of it, to none; a triangle with nothing left is not drawn. Always textured. */
static RARE SMALL uint32_t faded(uint32_t *words, const uint32_t *col, const uint32_t *xy, const uint32_t *z, const uint32_t *t)
{
    enum { P_FADED = 0x124 };
    uint32_t c[3], i;
    for (i = 0; i < 3; i++) {
        int32_t near = (int32_t)z[i] - DARK_FROM, left = FADES_IN - near;
        c[i] = col[i];
        if (near <= 0) c[i] = 0;
        else if (left >= 0) {
            gte_write(6, col[i]); gte_write(8, (uint32_t)left * 2);
            gte_command(0x4A780010);
            c[i] = gte_read(22);
        }
        ram_w32(PAD(P_FADED + 4 * i), c[i]);
        words[i * 3] = c[i]; words[i * 3 + 1] = xy[i]; words[i * 3 + 2] = t[i];
    }
    words[0] = (c[0] & 0xFFFFFF) | 0x36000000;
    return c[0] | c[1] | c[2] ? 9 : 0;
}

/* In fog that takes from what is behind too (8003CB24): first the triangle in a grey that is subtracted, more the less
 * fog there is, and then the usual one, in the fog's colour, added. All in one packet. */
static RARE SMALL uint32_t veiled(uint32_t *words, const uint32_t *col, const uint32_t *xy, uint32_t fog, const uint32_t *t)
{
    uint32_t *w = words, i, grey = (0x1000 - fog) >> 5;
    for (i = 0; i < 3; i++) gte_write(20 + (int)i, col[i]);
    gte_write(8, fog);
    gte_command(0x4AF8002A);
    *w++ = 0xE1000A40; *w++ = 0;
    *w++ = 0x22000000 | grey | grey << 8 | grey << 16;
    for (i = 0; i < 3; i++) *w++ = xy[i];
    if (!t) { *w++ = 0xE1000A20; *w++ = 0; }
    for (i = 0; i < 3; i++) {
        *w++ = gte_read(20 + (int)i) | (i ? 0 : t ? 0x36000000 : 0x32000000);
        *w++ = xy[i];
        if (t) *w++ = i == 1 ? (t[i] & ~0x600000u) | 0x200000 : t[i];
    }
    return (uint32_t)(w - words);
}

uint32_t object_colours;
/* Returns 0, having changed nothing, if this call is not one it knows how to do. */
static int draw(uint32_t start)
{
    const uint32_t *r = cpu.r;
    uint32_t emit = r[S3] - start, fetch = r[S7] - start, word = r[T0], list = r[S2], table = r[FP] + TABLE, out = ram_r32(PAD(P_OUT));
    uint32_t flags = ram_r32(PAD(SECOND ? P_FLAGS_SECOND : P_FLAGS)), fog = flags & 0xFFFF, time = ram_r32(PAD(P_TIME)), base = ram_r32(PAD(P_BASE)), color_1 = 0, color_2 = 0, color_3 = 0;
    int32_t average = (int16_t)gte_read(32 + 29); /* ZSF3, a third in the coprocessor's terms */
    Screen a = { 0, 0 }, b = a, c = a;
    uint32_t glints = 0, edge = mem_r32(start + 0xB0) << 16 | (mem_r32(start + 0xB4) & 0xFFFF); /* the screen's far corner, written in the loop's code: Europe's is lower down */
    int i;

#ifdef R64_FIRST_GAMES
    if (second) { /* the routine that fetches corners is in the loop's code, and where the next command goes, in a register */
        int one = mem_r32(start) == SECOND_ONE;
        fetch = one ? ONE_POSE : TWO_POSES;
        emit = emit == (one ? 0x838u : -0x878u) ? NORMAL : emit;
        if (interp_load_reg) return 0;
        ram_w32(PAD(P_OUT), out = r[S7]);
        average = 0x1000;
        edge = SECOND_SCREEN;
    }
#endif
    if (fetch != ONE_POSE && fetch != TWO_POSES) { n_left[LEFT_FETCH]++; return 0; }
    if (emit != NORMAL && emit != TWO_BASES && emit != SILHOUETTE && emit != SHINY && emit != SHINY_2 && emit != GLOWING && emit != FADING && emit != VEILED) {
        for (i = 0; i < 7 && unknown[i].n && unknown[i].at != emit; i++) ;
        unknown[i].at = emit; unknown[i].n++; n_left[LEFT_EMIT]++;
        return 0;
    }
    /* a load still on its way, or two poses that do not start at the same byte of a word (the original would read them wrong) */
    if (interp_load_reg || (fetch == TWO_POSES && ((r[S4] ^ r[S5]) & 3))) { n_left[LEFT_OTHER]++; return 0; }

    take_model(fetch == ONE_POSE ? 1 : 2);
    if (emit == SHINY || emit == SHINY_2) { /* where the table of glints is: an address in two instructions (lui, addiu) */
        uint32_t at = start + (emit == SHINY ? 0xEE8 : 0x1D14);
        glints = (mem_r32(at) << 16) + (uint32_t)(int16_t)mem_r32(at + 4);
    }
    if (emit == GLOWING) glints = GLOWS;
    if (emit == FADING && !SECOND && average == OBJECT_THIRD && !(gte_read(32 + 21) | gte_read(32 + 22) | gte_read(32 + 23))) glints = FADES; /* to black: the only kind seen */
    if (emit == VEILED && fog && !(gte_read(32 + 21) | gte_read(32 + 22) | gte_read(32 + 23))) glints = VEILS; /* the same */
    if (object_hooks.draw && emit != SILHOUETTE && (emit != FADING || glints) && (emit != VEILED || glints || !fog) && hand_object(emit == TWO_BASES, SECOND ? 0x400 : (uint32_t)average, edge, 0, 0, ~0u, 0, 0, 0, emit == SHINY_2 ? glints | GLASS : glints)) return 1;
    if (object_hooks.draw && emit == SILHOUETTE && sil_draw(edge)) return 1;
    for (; object_colours; object_colours--) ram_w32(PAD(P_KEPT + 4 * (object_colours - 1)), mem_r32(model.colors + 4 * (object_colours - 1)));
    if (!++now) { memset(kept_in, 0, sizeof kept_in); now = 1; }

    if (r[T9]) for (;;) {
        int32_t side;
        uint32_t tex, all, some, depth, slot, *w, words[9], len, k;

        if (word & 0x80000000) { /* a new strip: its first three corners */
            if (word == 0xFFFFFFFF) break;
            a = corner(word);                                     color_1 = color(word >> 9 & 0x7F, word & 0x08000000);
            k = mem_r32(list);     b = corner(k);                 color_2 = color(k >> 9 & 0x7F, k & 0x08000000);
            k = mem_r32(list + 4); c = corner(k);                 color_3 = color(k >> 9 & 0x7F, k & 0x08000000);
            list += 8;
        } else if (word >> 16) { /* one more corner; in a fan the first one stays */
            if (!(word & 0x40000000)) { a = b; color_1 = color_2; }
            b = c; color_2 = color_3;
            c = corner(word); color_3 = color(word >> 9 & 0x7F, word & 0x08000000);
        } else { /* other colours for the last two corners */
            color_1 = color_2 = color(word >> 9 & 0x7F, word & 1);
            color_3 = color(word >> 2 & 0x7F, word & 2);
            goto next;
        }

        n_triangles++;
        { /* which way does it face? Most are seen from one side only */
            int32_t ax = (int16_t)a.xy, ay = (int32_t)a.xy >> 16, bx = (int16_t)b.xy, by = (int32_t)b.xy >> 16, cx = (int16_t)c.xy, cy = (int32_t)c.xy >> 16;
            int32_t area = ax * (by - cy) + bx * (cy - ay) + cx * (ay - by);
            side = (int32_t)((uint32_t)area ^ flags ^ word << 2);
            if ((word & 0x10000000) && (!area || side <= 0)) goto next;
            if (SECOND && (!area || !a.z || !b.z || !c.z)) goto next;
        }
        /* outside: every corner left of, above, right of or below the screen. Both coordinates in one subtraction */
        all = a.xy & b.xy & c.xy;
        some = (a.xy - edge) | (b.xy - edge) | (c.xy - edge);
        if (!SECOND && (all | ~some) & 0x80008000u) goto next;
        n_drawn++;

        if (emit == SILHOUETTE) { /* the shape alone, for the shadow: one colour, no depth */
            slot = table;
            words[0] = 0x20204088; words[1] = a.xy; words[2] = b.xy; words[3] = c.xy;
            len = 4;
        } else {
            uint32_t c1 = color_1, c2 = color_2, c3 = color_3;
            if (emit == TWO_BASES) base = ram_r32(PAD((int32_t)(word << 6) > 0 ? P_BASE_2 : P_BASE_3));
            depth = base - ((uint32_t)average * (a.z + b.z + c.z) >> 17);
            slot = table + 4 * ((int32_t)depth < 0 ? 0 : depth >= SLOTS ? SLOTS - 1 : depth);
            if (emit == FADING || (emit == VEILED && fog)) {
                const uint32_t col[3] = { c1, c2, c3 }, xy[3] = { a.xy, b.xy, c.xy }, z[3] = { a.z, b.z, c.z };
                uint32_t many[15], uv[3];
                tex = texture(word, r[S0], time);
                for (k = 0; k < 3; k++) uv[k] = mem_r32(r[S1] + 12 * tex - 12 + 4 * k); /* with no texture, what is before the first: the fading ones read it all the same */
                len = emit == FADING ? faded(many, col, xy, z, uv) : veiled(many, col, xy, fog, tex ? uv : 0);
                if (len) out = put_command(out, slot, many, len);
                goto next;
            }
            if (glints > GLOWS) {
                uint32_t t, uv, code = 0x24000000, blend = 0x600000; /* opaque */
                tex = texture(word, r[S0], time);
                t = r[S1] + 12 * tex - 12; uv = mem_r32(t + 4);
                if (emit == SHINY) {
                    slot -= side < 0 ? 8 : 0;
                    if (!(uv & 0x600000) && side >= 0) { code = 0x26000000; blend = 0x200000; }
                } else { /* glass: both faces are drawn, the far one subtracts */
                    slot -= side < 0 ? 0x28 : 0;
                    if (!(uv & 0x600000)) { code = 0x26000000; blend = side < 0 ? 0x400000 : 0x200000; }
                    else if ((word & 0x10000000) && side < 0) goto next;
                }
                words[0] = code | shine(c1, side, fog, glints); words[1] = a.xy; words[2] = mem_r32(t);
                words[3] = b.xy; words[4] = uv | blend; words[5] = c.xy; words[6] = mem_r32(t + 8);
                len = 7;
                goto link;
            }
            if (fog && !(word & 0x01000000)) {
                gte_write(20, c1); gte_write(21, c2); gte_write(22, c3);
                gte_write(8, fog);
                gte_command(0x4AF8002A); /* DPCT */
                c1 = gte_read(20); c2 = gte_read(21); c3 = gte_read(22);
            }
            tex = texture(word, r[S0], time);
            w = words;
            if (!tex) {
                if (glints) { /* the way to mix goes in a command of its own, before it */
                    words[0] = c1 | 0x32000000; words[1] = a.xy; words[2] = c2; words[3] = b.xy; words[4] = c3; words[5] = c.xy;
                    out = put_command(out, slot, words, 6);
                    words[0] = 0xE1000A20; words[1] = 0;
                    len = 2;
                    goto link;
                }
                *w++ = c1 | 0x30000000; *w++ = a.xy; *w++ = c2; *w++ = b.xy; *w++ = c3; *w++ = c.xy;
            } else {
                uint32_t t = r[S1] + 12 * tex - 12, uv = mem_r32(t + 4);
                if (glints) uv = (uv & ~0x600000u) | 0x200000;
                *w++ = c1 | ((uv & 0x600000) == 0x600000 ? 0x34000000 : 0x36000000); *w++ = a.xy; *w++ = mem_r32(t);
                *w++ = c2; *w++ = b.xy; *w++ = uv;
                *w++ = c3; *w++ = c.xy; *w++ = mem_r32(t + 8);
                if (photo) words[5] |= PHOTOGRAPH;
                else gpu_ready(words, 3);
            }
            len = (uint32_t)(w - words);
        }
    link:
        out = put_command(out, slot, words, len);
    next:
        word = mem_r32(list);
        list += 4;
    }
    ram_w32(PAD(P_OUT), out);
    if (SECOND) cpu.r[S7] = out;
    /* with two poses nobody clears the second one's last corner before the next object */
    if (r[GP]) for (i = 0; i < model.poses; i++) ram_w32(PAD(P_LAST + 4 * i), pose[i].last);
    cpu.r[RA] = ram_r32(PAD(P_RETURN));
    return 1;
}

/* Objects reflected in water: another copy of the loop, entered with the same registers.
 *
 * Each triangle is drawn twice: once mirrored about the water's height, once as it is. Each time it is
 * cut along the water: the part on one side and the part on the other go as separate triangles, with
 * other depths and perhaps another colour, or one of them not at all; that is up to two routines the
 * preparation chooses (scratchpad 0x130 and 0x134). The corners may come turned first (the routines
 * that fetch them use the light matrix), so that height is one coordinate.
 *
 * The original keeps the corners on the screen in the coprocessor's queue, both sets in turns, and one of
 * the routines moves them 3 pixels to the right in the queue itself: the next triangles of the strip see
 * that too. So this keeps that queue as the original does (fs, the one in the coprocessor; os, the other). */
enum { R_ONE_POSE = -0x2B8C, R_TWO_POSES = -0x1B8C, R_ONE_TURNED = -0xB8C, R_TWO_TURNED = 0x474,   /* fetch a corner */
       R_WHITE = 0xB94, R_BLEND = 0xBB8,                                                         /* colour where it is cut */
       R_DARK = 0xD00, R_UNDER = 0xD2C, R_SIDE = 0xD40, R_DIM = 0xD5C,                            /* before each piece */
       R_NORMAL = 0xE30, R_TWO_BASES = 0xE14,                                                      /* the command */
       R_SILHOUETTE = SILHOUETTE - 0x3000, R_GLOWING = GLOWING - 0x3000, R_FADING = FADING - 0x3000, R_VEILED = -0x3164 }; /* no level has these in water: a script could ask for them */
enum { P_DARK = 0x6C, P_SHIFT = 0x128, P_MASK = 0x12C, P_CUT = 0x130, P_PIECE = 0x134, P_LEVEL = 0x124, P_LEVEL_2 = 0x138 };
typedef struct { uint32_t xy, z, col, uv, under, sxy, far; } Rec; /* a corner: as the model has it, colour, texture place, how far under the water, on the screen, and its distance there */

static struct {
    uint32_t word, dark, edge, out, fp, flags, f0, p4, p8, mac, tex[3], w[3], fs[3], fz[3], level, cut, piece, emit, shift, mask, textured, words;
} rf;
static unsigned long n_rcalls, n_rwrong, n_ccalls, n_cwrong, n_rleft, n_mcalls, n_mwrong, n_mleft;
static Rec rec[5]; /* A, B, C, and the two points where the edges cross the water */
enum { A, B, C, X, Y };

static int r_known(int32_t emit) { return emit == R_NORMAL || emit == R_TWO_BASES || emit == R_SILHOUETTE || emit == R_GLOWING || emit == R_FADING || emit == R_VEILED; }

/* The ways to write a command that are not the usual one. 1: written, or nothing to write. */
static RARE SMALL int r_rare_command(const uint32_t *col, uint32_t slot, const uint32_t *t)
{
    uint32_t words[15], len, i, uv[3];
    switch ((int32_t)rf.emit) {
    case R_SILHOUETTE:
        words[0] = 0x20204088; memcpy(words + 1, rf.fs, 12);
        rf.out = put_command(rf.out, rf.fp + 0x20, words, 4);
        return 1;
    case R_FADING: /* it notes the colours where the height of the water and how to darken are, and the next piece finds them there */
        if (!rf.textured) { for (i = 0; i < 3; i++) uv[i] = mem_r32(cpu.r[S1] - 12 + 4 * i); t = uv; }
        len = faded(words, col, rf.fs, rf.fz, t);
        rf.level = ram_r32(PAD(P_LEVEL)); rf.shift = ram_r32(PAD(P_SHIFT)); rf.mask = ram_r32(PAD(P_MASK));
        break;
    case R_VEILED:
        if (!(rf.flags & 0xFFFF)) return 0;
        len = veiled(words, col, rf.fs, rf.flags & 0xFFFF, rf.textured ? t : 0);
        break;
    default:
        return 0;
    }
    if (len) rf.out = put_command(rf.out, slot, words, len);
    return 1;
}

static SMALL void r_command(const uint32_t *col)
{
    uint32_t c1 = col[0], c2 = col[1], c3 = col[2], fog = rf.flags & 0xFFFF, words[9], len, v, slot, look;
    const uint32_t *t = rf.words ? rf.w : rf.tex;
    if (rf.emit == R_TWO_BASES) rf.f0 = (int32_t)(rf.word << 6) > 0 ? rf.p4 : rf.p8;
    v = rf.f0 - (rf.mac >> 17);
    if ((int32_t)v < 0) v = 0;
    v <<= 2;
    slot = rf.fp + ((int32_t)(v - 0x1FFC) > 0 ? 0x1FFC : v) + 0x20;
    if (rf.emit != R_NORMAL && rf.emit != R_TWO_BASES && r_rare_command(col, slot, t)) return;
    if (fog && !(rf.word & 0x01000000)) {
        gte_write(20, c1); gte_write(21, c2); gte_write(22, c3);
        gte_write(8, fog);
        gte_command(0x4AF8002A); /* DPCT */
        c1 = gte_read(20); c2 = gte_read(21); c3 = gte_read(22);
    }
    if (!rf.textured) {
        words[0] = c1 | 0x30000000; words[1] = rf.fs[0]; words[2] = c2; words[3] = rf.fs[1]; words[4] = c3; words[5] = rf.fs[2];
        len = 6;
        if ((int32_t)rf.emit == R_GLOWING) {
            words[0] = c1 | 0x32000000;
            rf.out = put_command(rf.out, slot, words, 6);
            words[0] = 0xE1000A20; words[1] = 0;
            len = 2;
        }
    } else {
        look = (int32_t)rf.emit == R_GLOWING ? (t[1] & ~0x600000u) | 0x200000 : t[1];
        words[0] = c1 | ((look & 0x600000) == 0x600000 ? 0x34000000 : 0x36000000); words[1] = rf.fs[0]; words[2] = t[0];
        words[3] = c2; words[4] = rf.fs[1]; words[5] = look;
        words[6] = c3; words[7] = rf.fs[2]; words[8] = t[2];
        gpu_ready(words, 3);
        len = 9;
    }
    rf.out = put_command(rf.out, slot, words, len);
}

/* One piece: the routine at 0x134 may change its colours or its place first, or drop it. under: of its first corner. */
static SMALL void r_piece(uint32_t under, uint32_t c1, uint32_t c2, uint32_t c3)
{
    uint32_t col[3] = { c1, c2, c3 }, i;
    switch (rf.piece) {
    case R_DARK:
        if ((int32_t)under >= 0) for (i = 0; i < 3; i++) col[i] = (col[i] >> (rf.shift & 31)) & rf.mask;
        break;
    case R_UNDER: /* only what is under the water; in the reflection, darker */
        if ((int32_t)under >= 0) return;
        if ((int32_t)rf.dark >= 0) for (i = 0; i < 3; i++) col[i] = (col[i] >> (rf.shift & 31)) & rf.mask;
        break;
    case R_SIDE:
        if ((int32_t)(under ^ rf.shift) < 0) return;
        break;
    default: /* R_DIM: three quarters of the colour, 3 pixels to the right */
        if ((int32_t)(under ^ rf.shift) < 0) break;
        for (i = 0; i < 3; i++) {
            uint32_t half = col[i] >> 1 & 0x7F7F7F;
            col[i] = (half >> 1 & 0x7F7F7F) + half;
            rf.fs[i] = (rf.fs[i] & 0xFFFF0000) | ((rf.fs[i] + 3) & 0xFFFF);
        }
    }
    r_command(col);
}

static inline uint32_t lerp(uint32_t from, uint32_t to, uint32_t frac) { return (uint32_t)((int32_t)((to - from) * frac) >> 16) + from; }

/* Where the edge from p to q crosses the water. */
static SMALL void r_cross(const Rec *p, const Rec *q, Rec *o)
{
    uint32_t high = p->xy & 0xFFFF0000, dy = (uint32_t)((int32_t)(q->xy - high) >> 16), num = (rf.level << 16) - high, frac, k;
    /* as the processor divides: by zero, and the one quotient that does not fit */
    frac = !dy ? ((int32_t)num >= 0 ? 0xFFFFFFFF : 1) : num == 0x80000000u && dy == 0xFFFFFFFFu ? num : (uint32_t)((int32_t)num / (int32_t)dy);
    if (rf.textured) o->uv = (lerp(p->uv & 255, q->uv & 255, frac) & 255) | (lerp(p->uv >> 8 & 255, q->uv >> 8 & 255, frac) & 255) << 8;
    o->xy = rf.level << 16 | (lerp((uint32_t)(int16_t)p->xy, (uint32_t)(int16_t)q->xy, frac) & 0xFFFF);
    o->z = lerp(p->z, q->z, frac);
    if (rf.cut == R_WHITE) o->col = 0xFFFFFF;
    else for (o->col = 0, k = 0; k < 24; k += 8) o->col |= (lerp(p->col >> k & 255, q->col >> k & 255, frac) & 255) << k;
}

/* The routine at 800403AC (USA): the triangle in the queue, cut along the water. */
static SMALL void r_clip(uint32_t c1, uint32_t c2, uint32_t c3)
{
    /* For each corner alone on its side, A, B or C: the two edges that cross the water (from, to, from, to), and the three
     * pieces: two corners (the second crossing is the third) and the corner whose side decides how the piece looks. */
    static const uint8_t cuts[3][4] = { { A, B, A, C }, { A, B, C, B }, { A, C, B, C } };
    static const uint8_t pieces[3][3][3] = { { { C, Y, C }, { B, C, B }, { Y, A, A } },
                                             { { C, A, A }, { Y, C, C }, { B, Y, B } },
                                             { { B, Y, B }, { A, B, A }, { Y, C, C } } };
    const uint8_t *q;
    int a = (int32_t)rec[A].under >= 0, b = (int32_t)rec[B].under >= 0, c = (int32_t)rec[C].under >= 0, kind, i, p;
    int most = a + b + c >= 2; /* pieces above the water (under >= 0) get the depth base at 0xF8, those below the one at 0xF4 */
    uint32_t a1 = most ? rf.p8 : rf.p4, at = most ? rf.p4 : rf.p8;
    /* kind: 0 whole, 1 A alone, 2 B alone, 3 C alone */
    if (a == b && b == c) kind = 0;
    else if (b == c) kind = 1;
    else if (a == c) kind = 2;
    else kind = 3;
    rf.f0 = a1;
    if (!kind) { rf.words = 0; r_piece(rec[A].under, c1, c2, c3); return; }

    for (i = 0; i < 3; i++) { rec[i].sxy = rf.fs[i]; rec[i].far = rf.fz[i]; }
    rec[A].col = c1; rec[B].col = c2; rec[C].col = c3;
    if (rf.textured) for (i = 0; i < 3; i++) { rf.w[i] = rf.tex[i]; rec[i].uv = rf.tex[i] & 0xFFFF; }
    rf.words = rf.textured;
    q = cuts[kind - 1];
    r_cross(&rec[q[0]], &rec[q[1]], &rec[X]);
    r_cross(&rec[q[2]], &rec[q[3]], &rec[Y]);
    gte_point(rec[Y].xy, rec[Y].z, &rec[Y].sxy, &rec[Y].far);
    gte_point(rec[X].xy, rec[X].z, &rec[X].sxy, &rec[X].far);
    rf.fs[2] = rec[X].sxy; rf.fz[2] = rec[X].far;
    if (rf.textured) rf.w[2] = (rf.w[2] & 0xFFFF0000) | (rec[X].uv & 0xFFFF);
    for (p = 0; p < 3; p++) { /* each with the second crossing as its last corner */
        q = pieces[kind - 1][p];
        if (p == 2) rf.f0 = at;
        for (i = 0; i < 2; i++) {
            rf.fs[i] = rec[q[i]].sxy; rf.fz[i] = rec[q[i]].far;
            if (rf.textured) rf.w[i] = (rf.w[i] & 0xFFFF0000) | (rec[q[i]].uv & 0xFFFF);
        }
        r_piece(rec[q[2]].under, rec[q[0]].col, rec[q[1]].col, rec[X].col);
    }
    for (i = 0; i < 3; i++) { rf.fs[i] = rec[i].sxy; rf.fz[i] = rec[i].far; }
}

/* A drawing of the triangle in the queue. mirrored: the bit of which side is seen and the two depths are swapped,
 * and what is under the water is darker (scratchpad 0x6C: 0 then, -1 for the triangle as it is). */
static SMALL void r_pass(int mirrored, const uint32_t *col)
{
    uint32_t edge = rf.edge, all, some, flags = rf.flags ^ (mirrored > 0 ? 0x80000000u : 0);
    const uint32_t *s = rf.fs;
    if (mirrored >= 0) rf.dark = mirrored ? 0 : 0xFFFFFFFF;
    rf.p4 = ram_r32(PAD(mirrored > 0 ? P_BASE_3 : P_BASE_2)); rf.p8 = ram_r32(PAD(mirrored > 0 ? P_BASE_2 : P_BASE_3));
    if (rf.word & 0x10000000) {
        int32_t y0 = (int32_t)s[0] >> 16, y1 = (int32_t)s[1] >> 16, y2 = (int32_t)s[2] >> 16;
        uint32_t area = (uint32_t)((int64_t)((int16_t)s[0] * (y1 - y2)) + (int16_t)s[1] * (y2 - y0) + (int16_t)s[2] * (y0 - y1));
        if (!area || (int32_t)(area ^ flags ^ rf.word << 2) <= 0) return;
    }
    all = s[0] & s[1] & s[2];
    some = (s[0] - edge) | (s[1] - edge) | (s[2] - edge);
    if ((all | ~some) & 0x80008000u) return;
    rf.mac = (uint32_t)(int16_t)gte_read(32 + 29) * (rf.fz[0] + rf.fz[1] + rf.fz[2]);
    r_clip(col[0], col[1], col[2]);
}

/* A corner fetched and put at the end of the queue (or for a new strip, at place i). */
static inline void r_fetch(uint32_t word, int turn_it, Rec *r)
{
    model_corner(word, turn_it, &r->xy, &r->z);
    r->under = rf.level - (uint32_t)((int32_t)r->xy >> 16);
}

static SMALL void r_push(uint32_t *fs, uint32_t *fz, uint32_t xy, uint32_t z)
{
    fs[0] = fs[1]; fs[1] = fs[2]; fz[0] = fz[1]; fz[1] = fz[2];
    gte_point(xy, z, &fs[2], &fz[2]);
}

static SMALL void r_swap(uint32_t *os, uint32_t *oz) /* the other set of corners into the queue, and the queue's out */
{
    uint32_t i, t;
    for (i = 0; i < 3; i++) { t = rf.fs[i]; rf.fs[i] = os[i]; os[i] = t; t = rf.fz[i]; rf.fz[i] = oz[i]; oz[i] = t; }
}

static inline uint32_t mirrored(uint32_t xy) { return (ram_r32(PAD(P_LEVEL_2)) - (xy & 0xFFFF0000)) | (xy & 0xFFFF); }

/* The reflection loop (mirror 1), or the same loop without the mirrored drawing (mirror 0, 0x2000 bytes before it), which
 * cuts objects standing in the water. Returns 0, having changed nothing, if this call is not one it knows how to do. */
static SMALL int reflect_or_cut(uint32_t start, int mirror)
{
    const uint32_t *r = cpu.r;
    uint32_t base = mirror ? start : start + 0x2000, edge = start + (mirror ? 0x18C : 0xF8);
    int32_t fetch = (int32_t)(r[S7] - base), poses, turn_it, i;
    uint32_t word = r[T0], list = r[S2], time = ram_r32(PAD(P_TIME)), col[3] = { 0, 0, 0 }, os[3] = { 0, 0, 0 }, oz[3] = { 0, 0, 0 }, k;

    rf.cut = ram_r32(PAD(P_CUT)) - base; rf.piece = ram_r32(PAD(P_PIECE)) - base; rf.emit = r[S3] - base;
    poses = fetch == R_ONE_POSE || fetch == R_ONE_TURNED ? 1 : fetch == R_TWO_POSES || fetch == R_TWO_TURNED ? 2 : 0;
    if (!poses || (rf.cut != R_WHITE && rf.cut != R_BLEND) || !r_known((int32_t)rf.emit)
        || (rf.piece != R_DARK && rf.piece != R_UNDER && rf.piece != R_SIDE && rf.piece != R_DIM)
        || interp_load_reg || (poses == 2 && ((r[S4] ^ r[S5]) & 3))) { n_rleft++; return 0; }
    turn_it = fetch == R_ONE_TURNED || fetch == R_TWO_TURNED;

    take_model(poses);
    rf.out = ram_r32(PAD(P_OUT)); rf.fp = r[FP]; rf.flags = ram_r32(PAD(P_FLAGS)); rf.level = ram_r32(PAD(P_LEVEL));
    rf.shift = ram_r32(PAD(P_SHIFT)); rf.mask = ram_r32(PAD(P_MASK));
    rf.edge = mem_r32(edge) << 16 | (mem_r32(edge + 4) & 0xFFFF); /* the screen's far corner, written in the code */
    rf.dark = ram_r32(PAD(P_DARK)); rf.f0 = ram_r32(PAD(P_BASE));

    /* The only kind seen in level 1 and nearly the only one anywhere: the reflection darker, and both times only what is over the
     * water. That is the whole object drawn twice and cut at a height, which the platform can do by itself. */
    if (object_hooks.draw && mirror && rf.piece == R_UNDER && rf.cut == R_BLEND && rf.emit == R_NORMAL && r[T9]
        && (int32_t)rf.level == (int16_t)rf.level && hand_object(0, (uint32_t)(int16_t)gte_read(32 + 29), rf.edge, 1, rf.shift, rf.mask, ram_r32(PAD(P_LEVEL_2)), (const int32_t *)&rf.level, turn_it, 0)) return 1;
    /* Standing in the water: whole, with what is under it darker, or only what is over it. */
    if (object_hooks.draw && !mirror && (rf.emit == R_NORMAL || rf.emit == R_TWO_BASES) && rf.cut == R_BLEND && (rf.piece == R_DARK || (rf.piece == R_SIDE && (int32_t)rf.shift < 0)) && r[T9]
        && (int32_t)rf.level == (int16_t)rf.level && hand_object(rf.emit == R_TWO_BASES, (uint32_t)(int16_t)gte_read(32 + 29), rf.edge, rf.piece == R_DARK ? BOTH_HALVES : 0, rf.shift, rf.mask, 0, (const int32_t *)&rf.level, turn_it, 0)) return 1;
    for (; object_colours; object_colours--) ram_w32(PAD(P_KEPT + 4 * (object_colours - 1)), mem_r32(model.colors + 4 * (object_colours - 1)));

    if (r[T9]) for (;;) {
        uint32_t tex, *f = rf.fs, *fz = rf.fz;
        if (word & 0x80000000) { /* a new strip: three corners, as they are (os) and mirrored (fs) */
            if (word == 0xFFFFFFFF) break;
            for (i = 0, k = word; i < 3; i++, k = mem_r32(list), list += 4) {
                r_fetch(k, turn_it, &rec[i]);
                col[i] = color(k >> 9 & 0x7F, k & 0x08000000);
            }
            list -= 4;
            for (i = 0; i < 3; i++) {
                gte_point(rec[i].xy, rec[i].z, mirror ? &os[i] : &f[i], mirror ? &oz[i] : &fz[i]);
                if (mirror) gte_point(mirrored(rec[i].xy), rec[i].z, &f[i], &fz[i]);
            }
        } else if (word >> 16) { /* one more corner; in a fan the first one stays */
            Rec n;
            if (word & 0x40000000) { f[1] = f[0]; fz[1] = fz[0]; os[1] = os[0]; oz[1] = oz[0]; col[1] = col[0]; }
            else rec[A] = rec[B];
            rec[B] = rec[C];
            r_fetch(word, turn_it, &n);
            col[0] = col[1]; col[1] = col[2]; col[2] = color(word >> 9 & 0x7F, word & 0x08000000);
            rec[C] = n;
            r_push(f, fz, n.xy, n.z);
            if (mirror) {
                r_swap(os, oz);
                r_push(f, fz, mirrored(n.xy), n.z);
            }
        } else { /* other colours for the last two corners */
            col[0] = col[1] = color(word >> 9 & 0x7F, word & 1);
            col[2] = color(word >> 2 & 0x7F, word & 2);
            goto next;
        }
        rf.word = word;
        tex = texture(word, r[S0], time);
        rf.textured = tex != 0;
        if (tex) for (i = 0; i < 3; i++) rf.tex[i] = mem_r32(r[S1] + 12 * tex - 12 + 4 * (uint32_t)i);
        if (!mirror) r_pass(-1, col);
        else {
            r_pass(1, col);
            r_swap(os, oz);
            r_pass(0, col);
        }
    next:
        word = mem_r32(list);
        list += 4;
    }
    ram_w32(PAD(P_OUT), rf.out);
    ram_w32(PAD(P_DARK), rf.dark); ram_w32(PAD(P_BASE), rf.f0); /* as the original leaves them */
    if (r[GP]) for (i = 0; i < poses; i++) ram_w32(PAD(P_LAST + 4 * i), pose[i].last);
    cpu.r[RA] = ram_r32(PAD(P_RETURN));
    return 1;
}

/* One unclipped pass of the mirror loop (8003EC88). */
static SMALL void m_pass(uint32_t word, uint32_t flags, const uint32_t *s, const uint32_t *fz, uint32_t base_off, const uint32_t *col)
{
    uint32_t edge = rf.edge, all, some;
    if (word & 0x10000000) {
        int32_t y0 = (int32_t)s[0] >> 16, y1 = (int32_t)s[1] >> 16, y2 = (int32_t)s[2] >> 16;
        uint32_t area = (uint32_t)((int64_t)((int16_t)s[0] * (y1 - y2)) + (int16_t)s[1] * (y2 - y0) + (int16_t)s[2] * (y0 - y1));
        if (!area || (int32_t)(area ^ flags ^ word << 2) <= 0) return;
    }
    all = s[0] & s[1] & s[2];
    some = (s[0] - edge) | (s[1] - edge) | (s[2] - edge);
    if ((all | ~some) & 0x80008000u) return;
    rf.mac = (uint32_t)(int16_t)gte_read(32 + 29) * (fz[0] + fz[1] + fz[2]);
    rf.f0 = ram_r32(PAD(base_off));
    rf.words = 0;
    r_command(col);
}

/* The third copy of the object loop (8003EC88, 0x1000 bytes before the reflection): draws each triangle
 * mirrored vertically about P_LEVEL_2 (with shifted/masked colours and base P_BASE_3) and then as it is
 * (original colours and base P_BASE_2), without cutting along a water plane. */
static SMALL int mirror_floor(uint32_t start)
{
    const uint32_t *r = cpu.r;
    uint32_t base = start + 0x1000, word = r[T0], list = r[S2], time = ram_r32(PAD(P_TIME));
    uint32_t level_2, edge, col[3] = { 0, 0, 0 }, os[3] = { 0, 0, 0 }, oz[3] = { 0, 0, 0 }, k;
    int32_t fetch = (int32_t)(r[S7] - base), poses, i;

    rf.emit = r[S3] - base;
    poses = fetch == R_ONE_POSE ? 1 : fetch == R_TWO_POSES ? 2 : 0;
    if (!poses || !r_known((int32_t)rf.emit)
        || interp_load_reg || (poses == 2 && ((r[S4] ^ r[S5]) & 3))) { n_mleft++; return 0; }

    take_model(poses);
    rf.shift = ram_r32(PAD(P_SHIFT)); rf.mask = ram_r32(PAD(P_MASK)); level_2 = ram_r32(PAD(P_LEVEL_2));
    edge = mem_r32(start + 0x130) << 16 | (mem_r32(start + 0x134) & 0xFFFF);
    if (object_hooks.draw && (rf.emit == R_NORMAL || rf.emit == R_TWO_BASES) && hand_object(rf.emit == R_TWO_BASES, (uint32_t)(int16_t)gte_read(32 + 29), edge, 1, rf.shift, rf.mask, level_2, 0, 0, 0)) return 1;

    rf.out = ram_r32(PAD(P_OUT)); rf.fp = r[FP]; rf.flags = ram_r32(PAD(P_FLAGS));
    rf.edge = edge; rf.f0 = ram_r32(PAD(P_BASE));
    rf.p4 = ram_r32(PAD(P_BASE_2)); rf.p8 = ram_r32(PAD(P_BASE_3));

    if (r[T9]) for (;;) {
        uint32_t tex, mcol[3], *f = rf.fs, *fz = rf.fz;
        if (word & 0x80000000) {
            if (word == 0xFFFFFFFF) break;
            for (i = 0, k = word; i < 3; i++, k = mem_r32(list), list += 4) {
                model_corner(k, 0, &rec[i].xy, &rec[i].z);
                col[i] = color(k >> 9 & 0x7F, k & 0x08000000);
            }
            list -= 4;
            for (i = 0; i < 3; i++) {
                gte_point(rec[i].xy, rec[i].z, &os[i], &oz[i]);
                gte_point(mirrored(rec[i].xy), rec[i].z, &f[i], &fz[i]);
            }
        } else if (word >> 16) {
            Rec n;
            if (word & 0x40000000) { f[1] = f[0]; fz[1] = fz[0]; os[1] = os[0]; oz[1] = oz[0]; col[1] = col[0]; }
            else rec[A] = rec[B];
            rec[B] = rec[C];
            model_corner(word, 0, &n.xy, &n.z);
            col[0] = col[1]; col[1] = col[2]; col[2] = color(word >> 9 & 0x7F, word & 0x08000000);
            rec[C] = n;
            r_push(os, oz, n.xy, n.z);
            r_push(f, fz, mirrored(n.xy), n.z);
        } else {
            col[0] = col[1] = color(word >> 9 & 0x7F, word & 1);
            col[2] = color(word >> 2 & 0x7F, word & 2);
            goto next;
        }
        rf.word = word;
        tex = texture(word, r[S0], time);
        rf.textured = tex != 0;
        if (tex) for (i = 0; i < 3; i++) rf.tex[i] = mem_r32(r[S1] + 12 * tex - 12 + 4 * (uint32_t)i);
        for (i = 0; i < 3; i++) mcol[i] = (col[i] >> (rf.shift & 31)) & rf.mask;
        m_pass(word, rf.flags ^ 0x80000000u, f, fz, P_BASE_3, mcol);
        r_swap(os, oz);
        m_pass(word, rf.flags, f, fz, P_BASE_2, col);
        r_swap(os, oz);
    next:
        word = mem_r32(list);
        list += 4;
    }
    ram_w32(PAD(P_OUT), rf.out);
    ram_w32(PAD(P_BASE), rf.f0);
    if (r[GP]) for (i = 0; i < poses; i++) ram_w32(PAD(P_LAST + 4 * i), pose[i].last);
    cpu.r[RA] = ram_r32(PAD(P_RETURN));
    return 1;
}

#ifdef R64_FIRST_GAMES
/* The second game's loop for objects standing in the water. The cut is the same; the pieces come in another order, and each
 * is asked by itself which way it faces and how far it is. What is above the water (under >= 0) is darkened. */
enum { P_SECOND_LEVEL = 0x128, P_SECOND_SHIFT = 0x12C, P_SECOND_MASK = 0x130 };
static uint32_t away[5]; /* the distance of the corners of rec */

static RARE void second_piece(const uint8_t *at, uint32_t dark, uint32_t base)
{
    uint32_t col[3], words[9], xy[3], depth = 0, len, i;
    int32_t area;
    for (i = 0; i < 3; i++) {
        if (!away[at[i]]) return;
        depth += away[at[i]]; xy[i] = rec[at[i]].sxy; col[i] = rec[at[i]].col;
    }
    area = (int16_t)xy[0] * (((int32_t)xy[1] >> 16) - ((int32_t)xy[2] >> 16)) + (int16_t)xy[1] * (((int32_t)xy[2] >> 16) - ((int32_t)xy[0] >> 16)) + (int16_t)xy[2] * (((int32_t)xy[0] >> 16) - ((int32_t)xy[1] >> 16));
    if (!area || ((rf.word & 0x10000000) && (int32_t)((uint32_t)area ^ rf.flags ^ rf.word << 2) <= 0)) return;
    if ((int32_t)dark >= 0) for (i = 0; i < 3; i++) col[i] = (col[i] >> (rf.shift & 31)) & rf.mask;
    if ((rf.flags & 0xFFFF) && !(rf.word & 0x01000000)) {
        gte_write(20, col[0]); gte_write(21, col[1]); gte_write(22, col[2]);
        gte_write(8, rf.flags & 0xFFFF);
        gte_command(0x4AF8002A); /* DPCT */
        col[0] = gte_read(20); col[1] = gte_read(21); col[2] = gte_read(22);
    }
    len = rf.textured ? 3 : 2;
    for (i = 0; i < 3; i++) {
        words[i * len] = col[i]; words[i * len + 1] = xy[i];
        if (rf.textured) words[i * len + 2] = (rf.tex[i] & 0xFFFF0000) | (rec[at[i]].uv & 0xFFFF);
    }
    words[0] |= !rf.textured ? 0x30000000 : (rf.tex[1] & 0x600000) == 0x600000 ? 0x34000000 : 0x36000000;
    if (rf.textured) gpu_ready(words, 3);
    depth = base - (depth >> 5);
    rf.out = put_command(rf.out, rf.fp + TABLE + 4 * ((int32_t)depth < 0 ? 0 : depth >= SLOTS ? SLOTS - 1 : depth), words, 3 * len);
}

static RARE int second_cut(uint32_t start)
{
    /* As in r_clip: A, B or C alone on its side; the edges that cross the water; the pieces, all with X at the end. The last
     * is on the other side. Which corner says if a piece is dark: never one of the two new ones. */
    static const uint8_t cuts[3][4] = { { A, B, A, C }, { A, B, C, B }, { A, C, B, C } }, whole[3] = { A, B, C };
    static const uint8_t pieces[3][3][4] = { { { B, C, X, B }, { C, Y, X, C }, { Y, A, X, A } },
                                             { { C, A, X, A }, { Y, C, X, C }, { B, Y, X, B } },
                                             { { A, B, X, A }, { B, Y, X, B }, { Y, C, X, C } } };
    const uint32_t *r = cpu.r;
    uint32_t word = r[T0], list = r[S2], time = ram_r32(PAD(P_TIME)), k, tex;
    int one = mem_r32(start) == SECOND_CUT_ONE, i;

    if (interp_load_reg || r[S3] - start != (one ? 0xC98u : -0x418u) || (!one && ((r[S4] ^ r[S5]) & 3))) { n_rleft++; return 0; }
    take_model(one ? 1 : 2);
    rf.out = r[S7]; rf.fp = r[FP]; rf.flags = ram_r32(PAD(P_FLAGS_SECOND)); rf.level = ram_r32(PAD(P_SECOND_LEVEL));
    rf.shift = ram_r32(PAD(P_SECOND_SHIFT)); rf.mask = ram_r32(PAD(P_SECOND_MASK));
    rf.p4 = ram_r32(PAD(P_BASE_2)); rf.p8 = ram_r32(PAD(P_BASE_3)); rf.f0 = ram_r32(PAD(P_BASE));
    rf.cut = R_BLEND;

    if (r[T9]) for (;;) {
        int a, b, c, kind, most;
        if (word & 0x80000000) {
            if (word == 0xFFFFFFFF) break;
            for (i = 0, k = word; i < 3; i++, k = mem_r32(list), list += 4) {
                r_fetch(k, 0, &rec[i]);
                gte_point(rec[i].xy, rec[i].z, &rec[i].sxy, &away[i]);
                rec[i].col = color(k >> 9 & 0x7F, k & 0x08000000);
            }
            list -= 4;
        } else if (word >> 16) {
            if (!(word & 0x40000000)) { rec[A] = rec[B]; away[A] = away[B]; }
            rec[B] = rec[C]; away[B] = away[C];
            r_fetch(word, 0, &rec[C]);
            gte_point(rec[C].xy, rec[C].z, &rec[C].sxy, &away[C]);
            rec[C].col = color(word >> 9 & 0x7F, word & 0x08000000);
        } else {
            rec[A].col = rec[B].col = color(word >> 9 & 0x7F, word & 1);
            rec[C].col = color(word >> 2 & 0x7F, word & 2);
            goto next;
        }
        rf.word = word;
        tex = texture(word, r[S0], time);
        rf.textured = tex != 0;
        if (tex) for (i = 0; i < 3; i++) rec[i].uv = rf.tex[i] = mem_r32(r[S1] + 12 * tex - 12 + 4 * (uint32_t)i);
        a = (int32_t)rec[A].under >= 0; b = (int32_t)rec[B].under >= 0; c = (int32_t)rec[C].under >= 0;
        most = a + b + c >= 2;
        rf.f0 = most ? rf.p8 : rf.p4;
        if (a == b && b == c) { second_piece(whole, rec[A].under, rf.f0); goto next; }
        kind = b == c ? 0 : a == c ? 1 : 2;
        r_cross(&rec[cuts[kind][0]], &rec[cuts[kind][1]], &rec[X]);
        r_cross(&rec[cuts[kind][2]], &rec[cuts[kind][3]], &rec[Y]);
        gte_point(rec[X].xy, rec[X].z, &rec[X].sxy, &away[X]);
        gte_point(rec[Y].xy, rec[Y].z, &rec[Y].sxy, &away[Y]);
        for (i = 0; i < 3; i++) {
            if (i == 2) rf.f0 = most ? rf.p4 : rf.p8;
            second_piece(pieces[kind][i], rec[pieces[kind][i][3]].under, rf.f0);
        }
    next:
        word = mem_r32(list);
        list += 4;
    }
    ram_w32(PAD(P_OUT), cpu.r[S7] = rf.out);
    ram_w32(PAD(P_BASE), rf.f0);
    if (r[GP]) for (i = 0; i < model.poses; i++) ram_w32(PAD(P_LAST + 4 * i), pose[i].last);
    cpu.r[RA] = ram_r32(PAD(P_RETURN));
    return 1;
}
#endif

/* All that this code leaves behind and the original may leave different: the processor's
 * registers, the scratchpad, the 3D coprocessor. */
typedef struct { uint32_t r[32], hi, lo, gte[64]; uint8_t pad[sizeof scratch]; } Rest;
static void rest_get(Rest *s)
{
    int i;
    memcpy(s->r, cpu.r, sizeof s->r); s->hi = cpu.hi; s->lo = cpu.lo;
    for (i = 0; i < 64; i++) s->gte[i] = gte_read(i);
    memcpy(s->pad, scratch, sizeof scratch);
}
static void rest_put(const Rest *s)
{
    int i;
    memcpy(cpu.r, s->r, sizeof s->r); cpu.hi = s->hi; cpu.lo = s->lo;
    for (i = 0; i < 64; i++) if (i != 15 && i != 28 && i != 29 && i != 31) gte_write(i, s->gte[i]); /* not copies of others */
    memcpy(scratch, s->pad, sizeof scratch);
}

static int reflect(uint32_t start);
static int cut(uint32_t start);

/* Called by the translated code on entering the loop. 1 = done, go on at ra.
 * With native_check the original runs too and the results are compared: the commands, the table,
 * where the next command goes, the kept corners. The commands and the table that stay are the
 * original's; the rest that stays is ours, so if the game still needed something we do not leave,
 * the session would go another way. (Measured: with ours or with the original's in place, main
 * memory ends equal to the last word over the reference session.) */
static int checked(uint32_t start, int (*fn)(uint32_t), unsigned long *n_wrong)
{
    enum { ROOM = 0x18000 };
    static uint32_t ours[ROOM / 4], table[2][SLOTS + 10];
    static Rest before, after;
    static int busy;
    uint32_t first, end, at, a, bad = 0, mine = 0, theirs = 0;

    if (busy) return 0;
    if (!native_check) return fn(start);

    at = cpu.r[FP] + TABLE - 40; /* what is seen from behind goes up to ten places farther, without looking where the table ends */
    for (a = 0; a < SLOTS + 10; a++) table[0][a] = mem_r32(at + 4 * a);
    rest_get(&before);
    first = SECOND ? cpu.r[S7] : ram_r32(PAD(P_OUT));
    if (!fn(start)) return 0;
    end = ram_r32(PAD(P_OUT));
    if (end - first > ROOM) fatal("no room for the check of an object");
    for (a = first; a < end; a += 4) { ours[(a - first) / 4] = mem_r32(a); mem_w32(a, 0xDEADBEEF); }
    for (a = 0; a < SLOTS + 10; a++) { table[1][a] = mem_r32(at + 4 * a); mem_w32(at + 4 * a, table[0][a]); }
    rest_get(&after);
    rest_put(&before);

    busy = 1;
    ram_w32(PAD(P_RETURN), RETURN_TO_HOST);
    interp_run(start, ~0ull);
    interp_flush_load();
    busy = 0;
#define COMPARE(where, x, y) if (!bad && (x) != (y)) { bad = (where); mine = (x); theirs = (y); }
    COMPARE(0x1F800000 + P_OUT, end, ram_r32(PAD(P_OUT)));
    for (a = first; a < end; a += 4) COMPARE(a, ours[(a - first) / 4], mem_r32(a));
    for (a = 0; a < SLOTS + 10; a++) COMPARE(at + 4 * a, table[1][a], mem_r32(at + 4 * a));
    for (a = P_LAST; a < 0x400; a = a == P_LAST + 4 ? P_KEPT : a + 4) COMPARE(0x1F800000 + a, ram_r32(after.pad + a), ram_r32(PAD(a)));
    if (fn != draw) COMPARE(0x1F800000 + P_BASE, ram_r32(after.pad + P_BASE), ram_r32(PAD(P_BASE)));
    if (fn == reflect || fn == cut) COMPARE(0x1F800000 + P_DARK, ram_r32(after.pad + P_DARK), ram_r32(PAD(P_DARK)));
    if (bad && (*n_wrong)++ < 10) printf("native object differs at %08X: %08X, the original says %08X (frame %lu, commands from %08X, table at %08X, object %08X)\n",
                                      (unsigned)bad, (unsigned)mine, (unsigned)theirs, hw_frames, (unsigned)first, (unsigned)at, (unsigned)start);
    rest_put(&after);
    return 1;
}

int native_objects(uint32_t start)
{
    n_calls++;
#ifdef R64_FIRST_GAMES
    second = mem_r32(start + 0xC) == 0xAC680120;
#endif
    return checked(start, draw, &n_wrong);
}
static int reflect(uint32_t start) { return reflect_or_cut(start, 1); }
#ifdef R64_FIRST_GAMES
static int cut(uint32_t start) { return second ? second_cut(start) : reflect_or_cut(start, 0); }
#else
static int cut(uint32_t start) { return reflect_or_cut(start, 0); }
#endif
int native_reflection(uint32_t start) { n_rcalls++; return checked(start, reflect, &n_rwrong); }
int native_cut(uint32_t start)
{
    n_ccalls++;
#ifdef R64_FIRST_GAMES
    second = mem_r32(start + 0xC) == 0xAC680120;
#endif
    return checked(start, cut, &n_cwrong);
}
int native_mirror(uint32_t start) { n_mcalls++; return checked(start, mirror_floor, &n_mwrong); }

void native_objects_report(void)
{
    int i;
    if (!native_on) return;
    printf("native objects: %lu calls, %lu left to the translated loop (%lu another way to fetch corners, %lu another command, %lu other), %s%lu different\n",
           n_calls, n_left[LEFT_FETCH] + n_left[LEFT_EMIT] + n_left[LEFT_OTHER], n_left[LEFT_FETCH], n_left[LEFT_EMIT], n_left[LEFT_OTHER], native_check ? "" : "not compared, ", n_wrong);
    printf("native objects: %lu triangles, %lu drawn; %lu corners, %lu projected\n", n_triangles, n_drawn, n_corners, n_projected);
    if (n_handed + n_refused) printf("native objects: %lu handed over, %lu could not be; %lu models prepared, %lu painted, %lu poses unpacked, %lu KB of memory given out\n", n_handed, n_refused, n_walked, n_painted, n_unpacked, (unsigned long)(object_given >> 10));
    if (n_sil_fast) printf("native objects: %lu silhouettes drawn from cache\n", n_sil_fast);
    for (i = 0; i < 8 && unknown[i].n; i++) printf("native objects: command routine at %+d left %lu times\n", (int)(int32_t)unknown[i].at, unknown[i].n);
    if (n_rcalls + n_ccalls) printf("native reflections: %lu calls, objects cut along the water: %lu calls; %lu left to the translated loops, %s%lu and %lu different\n",
                                    n_rcalls, n_ccalls, n_rleft, native_check ? "" : "not compared, ", n_rwrong, n_cwrong);
    if (n_mcalls) printf("native mirrors: %lu calls, %lu left to the translated loop, %s%lu different\n",
                         n_mcalls, n_mleft, native_check ? "" : "not compared, ", n_mwrong);
}
