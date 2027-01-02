/* The rows of video memory that hold textures, without the memory (TEXTURE_CART, docs/06 "The textures stay in the
 * cartridge").
 *
 * Under the pictures the game keeps eight sheets of 256 by 128 pixels (64 KB each: 512 KB), and what it puts there are
 * whole pages of its level files. The cartridge has all of them, uncompressed, at the end of the pack (tools/pack.py,
 * textures). So an upload copies nothing: its first four words are the page's own head, with its name and checksum, and
 * what is written down is which page the sheet is. The pixels are read from the cartridge when a texture is made out of
 * them (gpu_part), by blocks of 8 pixels by 32 rows, 512 bytes, which is how the pack keeps them.
 *
 * What is not a page is written where the original would have it, in a block of memory of its own, asked for at the first
 * pixel and filled with what was there: a few small pictures that move, their palettes; and, where the pictures are drawn
 * in software, the hero's shadow. They go when the sheet gets another page. */
#ifdef TEXTURE_CART
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"
#ifdef N64
#include <libdragon.h>
#endif

enum { SHEETS = 8, BLOCK = 512, BLOCKS = 128, HELD = 32, NO_PAGE = -1 };
static struct { int page; uint8_t **own; } sheet[SHEETS] = { { NO_PAGE, 0 }, { NO_PAGE, 0 }, { NO_PAGE, 0 }, { NO_PAGE, 0 }, { NO_PAGE, 0 }, { NO_PAGE, 0 }, { NO_PAGE, 0 }, { NO_PAGE, 0 } }; /* its page in the cartridge; the blocks that are not as there (0: none is) */
static uint8_t held[HELD][BLOCK] __attribute__((aligned(16))); /* blocks brought, each always to the same place: those of a texture do not get in each other's way */
static int held_is[HELD];                                      /* page * BLOCKS + block + 1 */
enum { ROWS = 16 };
static uint8_t piece[ROWS * 32][16] __attribute__((aligned(16)));   /* the same for palettes, which take a row of pixels: a sheet's row is 32 of these */
static uint32_t piece_is[ROWS * 32];                                /* where it is in the cartridge, plus one */
static const uint8_t nothing[BLOCK] __attribute__((aligned(16)));
static uint16_t line[2][GPU_VRAM_W] __attribute__((aligned(16))); /* what gpu_part gives: texels, colours */
static struct { int y, x, n; } colours_are = { -1, 0, 0 };        /* which ones are in line[1] */
uint32_t tex_ticks;
unsigned tex_blocks, tex_pieces, tex_unknown, tex_own; /* brought: blocks and lines of palettes; pages not known; blocks in memory */

#define SHEET(x, y) (((y) - 256) >> 7 << 2 | (x) >> 8)
#define AT(x, y) (((y) & 127) >> 5 << 5 | ((x) & 255) >> 3)     /* the block, in its sheet */
#define IN(x, y) (((y) & 31) * 16 + ((x) & 7) * 2)              /* the pixel, in its block */

#ifndef N64
static const uint8_t *on_pc(int page, uint32_t at) /* where every texel drawn is asked for: a file would be too slow */
{
    static uint8_t *all[256];
    if (!all[page]) {
        if (!(all[page] = malloc(0x10000))) fatal("no memory for a page of textures");
        pack_texture_bytes((uint32_t)page * 0x10000, all[page], 0x10000);
    }
    return all[page] + at;
}
#endif

static void bring(int page, uint32_t at, uint8_t *to, uint32_t n) /* there and then: whoever asks wants to draw with it */
{
#ifdef N64
    static uint32_t pages_at;
    uint32_t t = C0_COUNT();
    volatile uint32_t *status = PI_STATUS;
    if (!pages_at) pages_at = (dfs_rom_addr("disc.bin") & 0x1FFFFFFF) + pack_textures;
    data_cache_hit_invalidate(to, n);
    disable_interrupts(); /* or the recordings waiting their turn (n64/sound.c) would go in between and be waited for too */
    dma_read_raw_async(to, pages_at + (uint32_t)page * 0x10000 + at, n);
    while (*status & 3) {}
    enable_interrupts();
    tex_ticks += C0_COUNT() - t;
#else
    memcpy(to, on_pc(page, at), n);
#endif
}

static const uint8_t *block(int x, int y)
{
    int s = SHEET(x, y), b = AT(x, y), page = sheet[s].page, i;
    if (sheet[s].own && sheet[s].own[b]) return sheet[s].own[b];
    if (page < 0) return nothing;
    i = (b + (b >> 5) * 8) & (HELD - 1);
    if (held_is[i] != page * BLOCKS + b + 1) {
        held_is[i] = page * BLOCKS + b + 1;
        bring(page, (uint32_t)b * BLOCK, held[i], BLOCK);
        tex_blocks++;
    }
    return held[i];
}

static inline void eight(uint16_t *to, const uint8_t *from) /* pixels: the cartridge has them low byte first */
{
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    typedef uint64_t __attribute__((may_alias)) Eight;
    uint64_t a = ((const Eight *)from)[0], b = ((const Eight *)from)[1];
    ((Eight *)to)[0] = (a & 0x00FF00FF00FF00FF) << 8 | (a >> 8 & 0x00FF00FF00FF00FF);
    ((Eight *)to)[1] = (b & 0x00FF00FF00FF00FF) << 8 | (b >> 8 & 0x00FF00FF00FF00FF);
#else
    memcpy(to, from, 16);
#endif
}

/* n pixels of row y from x on, as if the answer were the whole row: only those are there. Past the right edge it goes on from
 * the left one. Texels and colours (a palette) are kept apart, so that one of each can be at hand. */
const uint16_t *gpu_part(int colours, int y, int x, int n)
{
    uint16_t *to = line[colours];
    int i, end = x + n;
    y &= GPU_VRAM_H - 1;
    if (y < 256) return gpu_row(y);
    if (colours) {
        if (colours_are.y == y && colours_are.x == x && colours_are.n == n) return to;
        colours_are.y = y; colours_are.x = x; colours_are.n = n;
    }
    for (i = x & ~7; i < end; i += 8) {
        int c = i & (GPU_VRAM_W - 1), s = SHEET(c, y), b = AT(c, y);
        if (colours && sheet[s].page >= 0 && !(sheet[s].own && sheet[s].own[b])) { /* sixteen bytes here and there: not the block of each */
            uint32_t at = (uint32_t)(b * BLOCK + IN(0, y)), id = (uint32_t)sheet[s].page * 0x10000 + at + 1;
            int k = ((y + s * 5) & (ROWS - 1)) * 32 + (b & 31);
            if (piece_is[k] != id) { piece_is[k] = id; bring(sheet[s].page, at, piece[k], 16); tex_pieces++; }
            eight(to + c, piece[k]);
        } else eight(to + c, block(c, y) + IN(0, y));
    }
    return to;
}

/* A piece of a texture as it is in the cartridge, bytes in its order, two times eight for each `across` and row: 8 pixels from x on (a multiple
 * of 8), rows from y on. Without going through gpu_part's row: a texture of 2 KB was read, turned, and turned back again. */
void gpu_raw(uint64_t *to, int x, int y, int across, int rows)
{
    typedef uint64_t __attribute__((may_alias)) Eight;
    int i, j;
    for (i = 0; i < across; i++, x += 8) for (j = 0; j < rows; ) {
        const Eight *from = (const Eight *)(const void *)(block(x & (GPU_VRAM_W - 1), y + j) + IN(0, y + j));
        uint64_t *out = to + (j * across + i) * 2;
        do { out[0] = from[0]; out[1] = from[1]; from += 2; out += across * 2; j++; } while (j < rows && (y + j) & 31);
    }
}

uint16_t tex_get(int x, int y)
{
    const uint8_t *p;
    x &= GPU_VRAM_W - 1; y &= GPU_VRAM_H - 1;
    if (y < 256) return gpu_row(y)[x];
#ifndef N64
    { int s = SHEET(x, y), b = AT(x, y); if (sheet[s].page >= 0 && !(sheet[s].own && sheet[s].own[b])) p = on_pc(sheet[s].page, (uint32_t)(b * BLOCK + IN(x, y))); else p = block(x, y) + IN(x, y); }
#else
    p = block(x, y) + IN(x, y);
#endif
    return (uint16_t)(p[0] | p[1] << 8);
}

/* The blocks that the game writes. With the game's memory by pieces (n64/pool.c) they live in places of that: as many as are written, and only
 * while they are (seen: 64 of them, for three seconds). */
#if defined R64_POOL && defined N64
enum { EACH = 4096 / BLOCK, SLABS = SHEETS * BLOCKS / EACH };
static struct { uint8_t *at; uint32_t taken; } slab[SLABS]; /* taken: a bit for each block */
static uint8_t *block_new(void)
{
    int i, k, none = -1;
    for (i = 0; i < SLABS; i++) {
        if (!slab[i].at) { if (none < 0) none = i; continue; }
        for (k = 0; k < EACH; k++) if (!(slab[i].taken >> k & 1)) { slab[i].taken |= 1u << k; return slab[i].at + k * BLOCK; }
    }
    if (none < 0) return 0;
    slab[none].at = guest_lend(); slab[none].taken = 1;
    return slab[none].at;
}
static void block_free(uint8_t *b)
{
    int i;
    for (i = 0; i < SLABS; i++) if (slab[i].at && b >= slab[i].at && b < slab[i].at + 4096) {
        slab[i].taken &= ~(1u << (b - slab[i].at) / BLOCK);
        if (!slab[i].taken) { guest_given_back(slab[i].at); slab[i].at = 0; }
        return;
    }
}
#else
#define block_new() malloc(BLOCK)
#define block_free(b) free(b)
#endif

void tex_set(int x, int y, uint16_t c)
{
    uint8_t *p;
    int s = SHEET(x, y), b = AT(x, y);
    if (!sheet[s].own && !(sheet[s].own = calloc(BLOCKS, sizeof(uint8_t *)))) fatal("no memory for a texture written by the game");
    if (!sheet[s].own[b]) {
        const uint8_t *was = block(x, y);
        if (!(p = block_new())) fatal("no memory for a texture written by the game");
        memcpy(p, was, BLOCK);
        sheet[s].own[b] = p;
        tex_own++;
    }
    p = sheet[s].own[b] + IN(x, y);
    p[0] = (uint8_t)c; p[1] = (uint8_t)(c >> 8);
    colours_are.y = -1;
}

/* Something is about to be put in that rectangle, and head are its first four words: 1 if it is a page the cartridge has, and
 * nothing more need be done with it. */
int tex_page(int x, int y, int w, int h, const uint32_t *head)
{
    int s, b, page;
    if (w != 256 || h != 128 || (x & 255) || (y & 127) || y < 256) return 0;
    s = SHEET(x, y);
    page = pack_texture(head[1], head[3]);
    if (page < 0) { tex_unknown++; return 0; } /* it will be written pixel by pixel over the one before */
    if (sheet[s].own) {
        for (b = 0; b < BLOCKS; b++) if (sheet[s].own[b]) { block_free(sheet[s].own[b]); tex_own--; }
        free(sheet[s].own);
        sheet[s].own = 0;
    }
    sheet[s].page = page;
    colours_are.y = -1;
    return 1;
}

void tex_snap(void) /* a snapshot has them pixel by pixel: what is not as in the cartridge gets its own blocks */
{
    uint16_t *half = malloc(128 * GPU_VRAM_W * 2);
    int down, x, y, k;
    if (!half) fatal("no memory for the textures of a snapshot");
    for (down = 256; down < 512; down += 128) {
        for (y = 0; y < 128; y++) {
            if (!snap_loading) memcpy(half + y * GPU_VRAM_W, gpu_part(0, down + y, 0, GPU_VRAM_W), GPU_VRAM_W * 2);
            snap_u16s(half + y * GPU_VRAM_W, GPU_VRAM_W);
        }
        if (!snap_loading) continue;
        for (x = 0; x < GPU_VRAM_W; x += 256) {
            uint32_t head[4];
            for (k = 0; k < 4; k++) head[k] = half[x + k * 2] | (uint32_t)half[x + k * 2 + 1] << 16;
            if (!tex_page(x, down, 256, 128, head)) tex_unknown--;
            for (y = 0; y < 128; y++) for (k = 0; k < 256; k++)
                if (tex_get(x + k, down + y) != half[y * GPU_VRAM_W + x + k]) tex_set(x + k, down + y, half[y * GPU_VRAM_W + x + k]);
        }
    }
    free(half);
}
#endif
