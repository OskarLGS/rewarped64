/* The first game's scenery (SCUS-94900, 80035438): its one long hand-written drawing loop, a third of the time
 * inside its first level on the N64 with the coprocessor's part.
 *
 * It walks a list that says which triangles of which pieces of scenery can be seen, from near to far. A triangle
 * is two words: three corners' numbers, a texture's, and a few bits for textures that move. A corner is two words
 * too: its colour and its place, 13 bits for x and y and the third number in the bits left over. The three
 * corners are projected together, the command for the graphics chip is written and hung from the ordering table,
 * at the depth of the three added up, but never nearer than the triangle before. Nothing is left out for being
 * off the screen or facing away.
 *
 * Arguments: a0 the list (how many, then a half-word each, read from the last), a1 the ordering table, a2 a
 * distance added to the depth, a3 what moves the textures; on the stack, where the place of the next command is
 * kept, and the table of texture corners. At 1F800100, 64 bytes for each piece: its place, its triangles, corners
 * and textures, and eight palettes.
 *
 * Most corners belong to several triangles. Ours projects each once and keeps it for the rest of the call. The
 * last two triangles go the coprocessor's own way, so that its registers end as the original leaves them. */
#include "r64.h"
#ifdef R64_FIRST_GAMES
#include <string.h>

enum { PAD = 0x1F800000, PIECES = PAD + 0x100, CORNERS = 64 };
typedef struct { uint32_t key, xy, far; } Corner;
static Corner corners[CORNERS];
static uint32_t stamp;

static uint32_t third(uint32_t a, uint32_t b) { return (a >> 24 << 3 | (b & 6) << 10 | (b & 0x70000) >> 3) & 0xFFFF; }

static const Corner *corner(uint32_t at, uint32_t a, uint32_t b, uint32_t piece)
{
    uint32_t place = at >> 3 & 0x3FFFF, key = stamp << 22 | piece << 18 | place;
    Corner *k = &corners[(place ^ piece << 6) & (CORNERS - 1)];
    if (k->key != key) { k->key = key; gte_point(b & 0xFFF8FFF8u, third(a, b), &k->xy, &k->far); }
    return k;
}

int first_scenery(void)
{
    uint32_t list = cpu.r[A0], table = cpu.r[A1], bias = cpu.r[A2] << 2, moves = cpu.r[A3], sp = cpu.r[SP];
    uint32_t keep = mem_r32(sp + 0x10), uvs = mem_r32(sp + 0x14), out = mem_r32(keep), n = mem_r32(list), slot = 0x1FFC;
    uint32_t piece = 0xFFFF, polys = 0, verts = 0, infos = 0, palettes = moves, last = 0, i;

    if (n - 1 >= 0x4000) return 0;
    if (!(++stamp & 0x3FF)) { memset(corners, 0, sizeof corners); stamp = 1; }
    for (i = 0; i < 16; i++) mem_w32(PAD + 4 * i, i == 15 && native_check ? RETURN_TO_HOST : cpu.r[16 + i]); /* the original keeps every register here; compared, it returns elsewhere */
    mem_w32(PAD + 0xE0, moves);
    if (scene_hooks.make && first_hand_over(list, n, table, bias, moves, uvs, &last, &slot)) { cpu.r[V0] = last; cpu.r[V1] = slot; return 1; }

    for (; n; n--) {
        uint32_t item = mem_r16(list + 2 + 2 * n), w0, w1, at[3], a[3], b[3], info, kind, depth, xy[3], to;
        if (item >> 12 != piece) {
            uint32_t p = PIECES + (item >> 12) * 64;
            piece = item >> 12;
            for (i = 0; i < 3; i++) gte_write(32 + 5 + (int)i, mem_r32(p + 4 + 4 * i));
            polys = mem_r32(p + 0x14); verts = mem_r32(p + 0x18); infos = mem_r32(p + 0x1C);
            palettes = p + 0x20;
        }
        item = polys + (item & 0xFFF) * 8;
        w0 = mem_r32(item); w1 = mem_r32(item + 4);
        last = w0 << 12 | (w1 & 0xFF);
        at[0] = verts + (w1 >> 17 & 0x7FF8); at[1] = verts + (w1 >> 5 & 0x7FF8); at[2] = verts + (w0 >> 17 & 0x7FF8);
        for (i = 0; i < 3; i++) { a[i] = mem_r32(at[i]); b[i] = mem_r32(at[i] + 4); }
        if (n > 2) {
            for (depth = i = 0; i < 3; i++) { const Corner *k = corner(at[i], a[i], b[i], piece); xy[i] = k->xy; depth += k->far; }
        } else {
            for (i = 0; i < 3; i++) { gte_write(2 * (int)i, b[i] & 0xFFF8FFF8u); gte_write(2 * (int)i + 1, third(a[i], b[i])); }
            gte_command(0x4A280030); /* the three at once */
            for (depth = i = 0; i < 3; i++) { xy[i] = gte_read(12 + (int)i); depth += gte_read(17 + (int)i); }
        }
        depth = (bias - (depth >> 5 << 2)) & 0x1FFC;
        if (depth < slot) slot = depth;
        to = table + slot;

        info = infos + (last >> 20) * 4;
        kind = mem_r32(info) >> 24;
        a[0] &= 0xFFFFFF;
        if (kind & 0x80) { /* with a texture */
            uint32_t frames = last & 0x1E, t, palette, corner0, shift, page, base;
            if (frames) info += (((moves >> (last >> 5 & 7)) + (last >> 12 & 31)) & (frames | 1)) * 4;
            t = mem_r32(info + 4);
            palette = mem_r32(palettes + (last >> 15 & 0x1C));
            corner0 = mem_r32(uvs + (t >> 22) * 8);
            shift = t >> 20 & 3;
            page = (shift << 7 | (palette & 0x1C) | (t >> 18 & 3) | (kind & 0x60)) << 16;
            base = ((t & 31) << 2 | (palette & 0x80)) << 8 | (t >> 10 & 0xF8) >> shift;
            mem_w32(out + 0x04, a[0] | ((kind & 0x60) == 0x60 ? 0x34000000u : 0x36000000u));
            mem_w32(out + 0x08, xy[0]);
            mem_w32(out + 0x0C, ((kind & 15) | (t & 0x1FC0) | (palette >> 4 & 0xFFF0)) << 16 | ((corner0 & 0xFFFF) + base));
            mem_w32(out + 0x10, a[1]);
            mem_w32(out + 0x14, xy[1]);
            mem_w32(out + 0x18, page | ((corner0 >> 16) + base));
            mem_w32(out + 0x1C, a[2]);
            mem_w32(out + 0x20, xy[2]);
            mem_w16(out + 0x24, (uint16_t)(mem_r16(uvs + (t >> 22) * 8 + 4) + base));
            mem_w32(out, mem_r32(to) | 0x09000000u);
            mem_w32(to, out & 0xFFFFFF);
            out += 0x28;
        } else {
            for (i = 0; i < 3; i++) { mem_w32(out + 4 + 8 * i, a[i] | (i ? 0 : 0x30000000u)); mem_w32(out + 8 + 8 * i, xy[i]); }
            mem_w32(out, mem_r32(to) | 0x06000000u);
            mem_w32(to, out & 0xFFFFFF);
            out += 0x1C;
        }
    }
    mem_w32(keep, out);
    cpu.r[V0] = last;
    cpu.r[V1] = slot;
    return 1;
}
#endif
