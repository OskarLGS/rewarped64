/* N64 RSP bridge for the first game's lit objects (SCUS-94900, 8003460C, rsp_first_obj.S).
 * Caches each model's faces and material records in object_hooks.memory, uploads the current
 * pose transposed in groups of 8 corners (8x, 8y, 8z, 8nx, 8ny, 8nz), and chains the object's
 * triangles into the shared ready buffer that rsp_scene.S draws alongside the scenery. */
#include <libdragon.h>
#include "r64.h"

#ifdef R64_FIRST_GAMES
DEFINE_RSP_UCODE(rsp_first_obj);
static uint32_t first_obj_overlay;
static uint8_t *ready_buf;
static uint32_t ready_stride;
static void (*view_of_fn)(int16_t *v, const int32_t *view, uint32_t screen);
static void (*tex_fn)(ObjectTexture *o, uint32_t code, const uint32_t *uv, uint32_t far, uint32_t *tint);

/* Must match rsp_first_obj.S layout exactly (32 bytes per texture, 8 bytes per face). */
typedef struct {
    uint32_t st[3];
    uint16_t tag, how;
    uint32_t flat_rgba;
    uint16_t rgb_x16[2]; /* r*16, g*16 */
    uint32_t tile;
    uint16_t b_x16, flags; /* bit0: textured, bit1: flat, bit2: one-sided, bit3: alpha 127 */
} FirstTex;

typedef struct {
    uint16_t c0, c1, c2, tex; /* corner indices * 4, texture index */
} FirstFace;

typedef struct {
    int16_t view[16];          /* 0x00 */
    int16_t origin[4];         /* 0x20: ox*4, oy*4, oz*4, 0 */
    int16_t lm[9];             /* 0x28 */
    int16_t cm[9];             /* 0x3A */
    int16_t bg[4];             /* 0x4C: br, bg, bb, 0 */
    uint32_t base;             /* 0x54: bias >> 2 */
    uint32_t side;             /* 0x58 */
    uint32_t pose_at;          /* 0x5C */
    uint32_t faces_at;         /* 0x60 */
    uint32_t tex_at;           /* 0x64 */
    uint32_t lights_at;        /* 0x68 */
    uint32_t heads_at;         /* 0x6C */
    uint32_t records_at;       /* 0x70 */
    uint32_t n_eights;         /* 0x74 */
    uint32_t n_faces;          /* 0x78 */
    uint32_t first;            /* 0x7C */
    int16_t tr[4];             /* 0x80: tx, ty, tz, 0 */
    uint32_t pad[6];           /* 0x88..0x9F */
} FirstObjBlock;

static uint32_t paint_flat(uint32_t mat, uint32_t code, uint32_t tint)
{
    uint32_t r = mat & 255, g = mat >> 8 & 255, b = mat >> 16 & 255, a = 255;
    int bl = tint & 1, how = tint >> 2 & 3, twice = tint >> 1 & 1;
    if (code & 4) {
        if (!(bl && twice)) { r = r > 127 ? 255 : r * 2; g = g > 127 ? 255 : g * 2; b = b > 127 ? 255 : b * 2; }
        if (bl && (how == 1 || how == 3)) {
            uint32_t h0 = (tint >> 4 & 127) * 2, h1 = tint >> 11 & 255, h2 = tint >> 19 & 255;
            r = r * h0 / 255; g = g * h1 / 255; b = b * h2 / 255;
        }
    }
    if (bl) {
        if (how == 0) a = 127;
        else {
            a = r > g ? (r > b ? r : b) : (g > b ? g : b);
            if (how == 2) { r = g = b = 0; if (code & 4) a = a > 127 ? 255 : a * 2; }
            else if (a) {
                uint32_t k = 65280 / a;
                r = r * k >> 8; g = g * k >> 8; b = b * k >> 8;
                r += (255 - r) / 4; g += (255 - g) / 4; b += (255 - b) / 4;
                if (how == 3) a >>= 2;
            }
        }
    }
    return r << 24 | g << 16 | b << 8 | a;
}

static int first_obj_draw(uint32_t pose, uint32_t table, uint32_t face_src, uint32_t model,
                          uint32_t side, uint32_t bias, uint32_t uvs, uint32_t extremes)
{
    uint32_t n = mem_r32(model), verts = pose + 0x38, mats = model + 0x14, i, max_c = 0;
    int32_t ox = (int32_t)mem_r32(pose + 8) - 0x80, oy = (int32_t)mem_r32(pose + 12) - 0x80, oz = (int32_t)mem_r32(pose + 16) - 0x80;
    uint32_t tex_map[256], n_tex = 0, faces_off, tex_off, pose_off, lights_off, block_off, at, n_eights;
    static int16_t tex_head[512];
    static uint8_t tex_gen[512], gen;
    static FirstFace faces[1024];
    static FirstTex texs[256];
    Scene *s;
    int32_t view[8];
    int dx, dy;
    static FirstObjBlock block __attribute__((aligned(16)));
    uint8_t *mem = object_hooks.memory;

    if (!first_obj_overlay || !mem || extremes || n == 0 || n > 1024 || !ready_buf) return 0;
    for (i = 0; i < 3; i++) {
        int32_t tr = (int32_t)gte_read(32 + 5 + (int)i), bg = (int32_t)gte_read(32 + 13 + (int)i);
        if (tr != (int16_t)tr || bg != (int16_t)bg) return 0;
        block.tr[i] = (int16_t)tr;
        block.bg[i] = (int16_t)bg;
    }
    block.tr[3] = block.bg[3] = 0;
    /* Check if any scene is open on this table (or start one if none). */
    s = scene_now(table, 0);
    if (!s || s->faces + (int)n > OBJECT_FACES) return 0;
    s->centred = 1;

    if (!(++gen)) { memset(tex_gen, 0, sizeof tex_gen); gen = 1; }
    /* Build faces & unique textures (material_idx + flat bit) */
    for (i = 0; i < n; i++) {
        uint32_t w0 = mem_r32(face_src + 8 * i), w1 = mem_r32(face_src + 8 * i + 4);
        uint32_t c0 = (w0 & 0xFFFF) / 6, c1 = (w0 >> 16) / 6, c2 = (w1 & 0xFFFF) / 6;
        uint32_t mat_idx = w1 >> 16 & 0x7FFF, flat = w1 >> 31;
        uint32_t key = mat_idx << 1 | flat, h = (key * 2654435761u) >> 23, ti;
        if (c0 >= 480 || c1 >= 480 || c2 >= 480) return 0;
        if (c0 + 1 > max_c) max_c = c0 + 1;
        if (c1 + 1 > max_c) max_c = c1 + 1;
        if (c2 + 1 > max_c) max_c = c2 + 1;
        while (tex_gen[h] == gen && tex_map[tex_head[h]] != key) h = (h + 1) & 511;
        if (tex_gen[h] == gen) ti = (uint32_t)tex_head[h];
        else {
            uint32_t what = mats + mat_idx * 4, mat = mem_r32(what), kind = mat >> 24, tint = 0;
            uint32_t uv[3] = { 0, 0, 0 }, code = 0x30;
            ObjectTexture ot;
            FirstTex *ft;
            if (n_tex >= 256) return 0;
            ti = n_tex++;
            tex_gen[h] = gen;
            tex_head[h] = (int16_t)ti;
            tex_map[ti] = key;
            ft = &texs[ti];
            if (kind & 0x80) {
                uint32_t t = mem_r32(what + 8), pal = mem_r32(mem_r32(what + 4)), corner = uvs + (t >> 22) * 8;
                uint32_t corner0 = mem_r32(corner), shift = t >> 20 & 3;
                uint32_t base = ((t & 31) << 2 | (pal & 0x80)) << 8 | (t >> 10 & 0xF8) >> shift;
                code = (kind & 0x60) == 0x60 ? 0x34 : 0x36;
                uv[0] = ((kind & 15) | (t & 0x1FC0) | (pal >> 4 & 0xFFF0)) << 16 | ((corner0 & 0xFFFF) + base);
                uv[1] = (shift << 7 | (pal & 0x1C) | (t >> 18 & 3) | (kind & 0x60)) << 16 | ((corner0 >> 16) + base);
                uv[2] = (uint16_t)(mem_r16(corner + 4) + base);
            }
            tex_fn(&ot, code, uv, mat & 0xFFFFFF, &tint);
            if (!flat && (tint & 1) && (tint >> 2 & 3) != 0) return 0; /* lit additive/subtractive: C fallback */
            ft->st[0] = ot.st[0]; ft->st[1] = ot.st[1]; ft->st[2] = ot.st[2];
            ft->tag = ot.tag; ft->how = ot.how; ft->tile = ot.tile;
            ft->flat_rgba = flat ? paint_flat(mat, code, tint) : 0;
            ft->rgb_x16[0] = (uint16_t)((mat & 255) << 4);
            ft->rgb_x16[1] = (uint16_t)((mat >> 8 & 255) << 4);
            ft->b_x16 = (uint16_t)((mat >> 16 & 255) << 4);
            ft->flags = (uint16_t)((kind & 0x80 ? 1 : 0) | (flat ? 2 : 0) | (!(kind & 0x10) ? 4 : 0) | ((tint & 1) && (tint >> 2 & 3) == 0 ? 8 : 0));
        }
        faces[i].c0 = (uint16_t)(c0 * 4);
        faces[i].c1 = (uint16_t)(c1 * 4);
        faces[i].c2 = (uint16_t)(c2 * 4);
        faces[i].tex = (uint16_t)ti;
    }

    n_eights = (max_c + 7) / 8;
    pose_off = object_memory(n_eights * 64);
    faces_off = object_memory(n * sizeof(FirstFace));
    tex_off = object_memory(n_tex * sizeof(FirstTex));
    lights_off = object_memory(n_eights * 64);
    block_off = object_memory(sizeof block);

    /* Transpose pose into groups of 8 corners: 8x, 8y, 8z, 8nx, 8ny, 8nz (48 bytes used of 64).
     * Stage in cached stack memory and flush as 12 words to uncached RDRAM. */
    for (i = 0; i < n_eights; i++) {
        uint8_t tmp[48] __attribute__((aligned(4)));
        uint32_t *dst = (uint32_t *)(void *)(mem + pose_off + i * 64);
        const uint32_t *src = (const uint32_t *)(const void *)tmp;
        uint32_t j;
        for (j = 0; j < 8; j++) {
            uint32_t ci = i * 8 + j;
            if (ci < max_c) {
                uint32_t a = mem_r16(verts + ci * 6), b = mem_r16(verts + ci * 6 + 2), e = mem_r16(verts + ci * 6 + 4);
                tmp[0 + j] = (uint8_t)(a & 255);
                tmp[8 + j] = (uint8_t)(a >> 8);
                tmp[16 + j] = (uint8_t)(b & 255);
                tmp[24 + j] = (uint8_t)(b >> 8);
                tmp[32 + j] = (uint8_t)(e & 255);
                tmp[40 + j] = (uint8_t)(e >> 8);
            } else {
                tmp[0 + j] = tmp[8 + j] = tmp[16 + j] = tmp[24 + j] = tmp[32 + j] = tmp[40 + j] = 0;
            }
        }
        for (j = 0; j < 12; j++) dst[j] = src[j];
    }
    memcpy(mem + faces_off, faces, n * sizeof(FirstFace));
    memcpy(mem + tex_off, texs, n_tex * sizeof(FirstTex));

    for (i = 0; i < 5; i++) view[i] = (int32_t)gte_read(32 + (int)i);
    gpu_drawing_offset(&dx, &dy);
    view[5] = (int32_t)gte_read(32 + 26);
    view[6] = (dx + (int32_t)gte_read(32 + 24) / 65536) * 65536;
    view[7] = (dy + (int32_t)gte_read(32 + 25) / 65536) * 65536;
    view_of_fn(block.view, view, 0x00F00200);
    block.origin[0] = (int16_t)(ox * 4);
    block.origin[1] = (int16_t)(oy * 4);
    block.origin[2] = (int16_t)(oz * 4);
    block.origin[3] = 0;
    for (i = 0; i < 5; i++) {
        uint32_t w = gte_read(32 + 8 + (int)i);
        if (i < 4) { block.lm[2 * i] = (int16_t)w; block.lm[2 * i + 1] = (int16_t)(w >> 16); }
        else block.lm[8] = (int16_t)w;
    }
    for (i = 0; i < 5; i++) {
        uint32_t w = gte_read(32 + 16 + (int)i);
        if (i < 4) { block.cm[2 * i] = (int16_t)w; block.cm[2 * i + 1] = (int16_t)(w >> 16); }
        else block.cm[8] = (int16_t)w;
    }
    block.base = bias >> 2;
    block.side = side;
    at = PhysicalAddr(mem);
    block.pose_at = at + pose_off;
    block.faces_at = at + faces_off;
    block.tex_at = at + tex_off;
    block.lights_at = at + lights_off;
    block.heads_at = PhysicalAddr(ready_buf + (s->turn & 1) * ready_stride);
    block.records_at = block.heads_at + 0x800 * 2;
    block.n_eights = n_eights;
    block.n_faces = n;
    block.first = !s->objects;
    memcpy(mem + block_off, &block, sizeof block);

    s->objects++;
    s->faces += (int)n;
    rspq_write(first_obj_overlay, 0, at + block_off);
    return 1;
}

void first_obj_init(uint8_t *ready, uint32_t stride,
                    void (*vo)(int16_t *, const int32_t *, uint32_t),
                    void (*tf)(ObjectTexture *, uint32_t, const uint32_t *, uint32_t, uint32_t *))
{
    ready_buf = ready;
    ready_stride = stride;
    view_of_fn = vo;
    tex_fn = tf;
    first_obj_overlay = rspq_overlay_register(&rsp_first_obj);
    first_object_draw_hook = first_obj_draw;
}
#endif
