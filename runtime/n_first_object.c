/* The first game's objects (SCUS-94900, 8003460C): the hand-written loop that draws the triangles of one model,
 * lit by lamps. More than half of the points its first level projects come from here.
 *
 * A corner is six bytes: its place, a byte for each number, and the direction it faces, the same. A triangle is
 * four half-words: where its three corners are, and which of the model's materials it has (the top bit: a flat
 * colour, not lit). A material is a colour with some bits, and with a texture two words more. The three corners are
 * projected; a triangle is left out if any number overflowed, or, unless its material is seen from both sides, if it
 * faces away. Then its colours are worked out, its command written and hung from the ordering table: at the sum
 * of its three depths, or one and a half times the nearest and the farthest.
 *
 * Arguments: a0 the pose (its origin at +8, corners from +0x38), a1 the ordering table, a2 the triangles, a3 the
 * model (how many triangles; materials from +0x14); on the stack, which side is seen, a distance for the depth,
 * where the place of the next command is kept, the table of texture corners, and which of the two depths.
 *
 * A corner belongs to some six triangles, and its light too, so ours works both out once. What the triangle adds
 * is a multiplication by its colour. The last two go the coprocessor's own way, for its registers to end as the
 * original leaves them; its queue of colours, as the last triangle that was coloured left it. */
#include "r64.h"
#ifdef R64_FIRST_GAMES
#include <string.h>

enum { PAD = 0x1F800000, CORNERS = 128 };
typedef struct { uint32_t key, xy, far; int32_t flag; int16_t light[3], lit; } Corner;
static Corner corners[CORNERS];
static uint32_t stamp;

static uint32_t colored(uint32_t material, const int16_t *light)
{
    uint32_t r = (material & 0xFF) * (uint32_t)light[0] >> 12, g = (material >> 8 & 0xFF) * (uint32_t)light[1] >> 12, b = (material >> 16 & 0xFF) * (uint32_t)light[2] >> 12;
    return (material & 0xFF000000u) | (r > 255 ? 255 : r) | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b) << 16;
}

#ifdef R64_FIRST_GAMES
int (*first_object_draw_hook)(uint32_t pose, uint32_t table, uint32_t face, uint32_t model, uint32_t side, uint32_t bias, uint32_t uvs, uint32_t extremes);
#endif
int first_object(void)
{
    uint32_t pose = cpu.r[A0], table = cpu.r[A1], face = cpu.r[A2], model = cpu.r[A3], sp = cpu.r[SP];
    uint32_t side = mem_r32(sp + 0x10), bias = mem_r32(sp + 0x14) << 2, keep = mem_r32(sp + 0x18), uvs = mem_r32(sp + 0x1C), extremes = mem_r32(sp + 0x20);
    uint32_t n = mem_r32(model), out = mem_r32(keep), verts = pose + 0x38, materials = model + 0x14, i, queue[3] = { 0 };
    int32_t ox = (int32_t)mem_r32(pose + 8) - 0x80, oy = (int32_t)mem_r32(pose + 12) - 0x80, oz = (int32_t)mem_r32(pose + 16) - 0x80;
    int queued = 0;
    int16_t probe[3];

    if (n - 1 >= 0x4000 || !gte_light(0, 0, 0, probe)) return 0;
    if (!(++stamp & 0xFFFF)) { memset(corners, 0, sizeof corners); stamp = 1; }
    for (i = 0; i < 16; i++) mem_w32(PAD + 4 * i, i == 15 && native_check ? RETURN_TO_HOST : cpu.r[16 + i]); /* kept here by the original */
    if (!native_check && first_object_draw_hook && first_object_draw_hook(pose, table, face, model, side, bias, uvs, extremes)) {
        cpu.r[V0] = (uint32_t)oy;
        cpu.r[V1] = (uint32_t)oz;
        return 1;
    }

    for (; n; n--, face += 8) {
        uint32_t w0 = mem_r32(face), w1 = mem_r32(face + 4), at[3], xy[3], z[3], color[3], what, material, kind, depth, to;
        int real = n <= 2, flat = w1 >> 31;
        Corner *k[3];
        at[0] = w0 & 0xFFFF; at[1] = w0 >> 16; at[2] = w1 & 0xFFFF;
        what = materials + (w1 >> 16 & 0x7FFF) * 4;
        material = mem_r32(what); kind = material >> 24;
        if (real) {
            if (queued) { for (i = 0; i < 3; i++) gte_write(20 + (int)i, queue[i]); queued = 0; }
            for (i = 0; i < 3; i++) {
                uint32_t a = mem_r16(verts + at[i]), b = mem_r16(verts + at[i] + 2);
                gte_write(2 * (int)i, ((a >> 8) + (uint32_t)oy) << 18 | (((a & 0xFF) + (uint32_t)ox) << 2 & 0xFFFF));
                gte_write(2 * (int)i + 1, ((b & 0xFF) + (uint32_t)oz) << 2);
            }
            gte_command(0x4A280030);
            gte_write(6, material);
            if ((int32_t)gte_read(63) < 0) continue;
            if (!(kind & 0x10)) {
                int32_t area;
                gte_command(0x4B400006);
                area = (int32_t)gte_read(24);
                if (!area || (int32_t)((uint32_t)area ^ side) < 0) continue;
            }
            if (flat) for (i = 0; i < 3; i++) gte_write(20 + (int)i, material);
            else {
                for (i = 0; i < 3; i++) {
                    uint32_t b = mem_r16(verts + at[i] + 2), e = mem_r16(verts + at[i] + 4);
                    gte_write(2 * (int)i, (b & 0xFF00) | e << 24);
                    gte_write(2 * (int)i + 1, e & 0xFF00);
                }
                gte_command(0x4B18043F);
            }
            for (i = 0; i < 3; i++) { xy[i] = gte_read(12 + (int)i); z[i] = gte_read(17 + (int)i); color[i] = gte_read(20 + (int)i); }
        } else {
            for (i = 0; i < 3; i++) {
                uint32_t key = stamp << 16 | at[i];
                k[i] = &corners[at[i] / 2 % CORNERS]; /* three half-words each: neighbours never meet */
                if (k[i]->key != key) {
                    uint32_t a = mem_r16(verts + at[i]), b = mem_r16(verts + at[i] + 2);
                    gte_write(0, ((a >> 8) + (uint32_t)oy) << 18 | (((a & 0xFF) + (uint32_t)ox) << 2 & 0xFFFF));
                    gte_write(1, ((b & 0xFF) + (uint32_t)oz) << 2);
                    gte_command(0x4A180001);
                    k[i]->key = key; k[i]->lit = 0;
                    k[i]->xy = gte_read(14); k[i]->far = gte_read(19); k[i]->flag = (int32_t)gte_read(63);
                }
                xy[i] = k[i]->xy; z[i] = k[i]->far;
                if (k[i]->flag < 0) break;
            }
            if (i < 3) continue;
            if (!(kind & 0x10)) {
                int64_t area = (int64_t)((int32_t)(int16_t)xy[1] - (int16_t)xy[0]) * (((int32_t)xy[2] >> 16) - ((int32_t)xy[0] >> 16))
                             - (int64_t)((int32_t)(int16_t)xy[2] - (int16_t)xy[0]) * (((int32_t)xy[1] >> 16) - ((int32_t)xy[0] >> 16));
                if (!area || (int32_t)((uint32_t)area ^ side) < 0) continue;
            }
            for (i = 0; i < 3; i++) {
                if (flat) { color[i] = material; continue; }
                if (!k[i]->lit || k[i]->key != (stamp << 16 | at[i])) { /* the second: another corner of this triangle took its place */
                    uint32_t b = mem_r16(verts + at[i] + 2), e = mem_r16(verts + at[i] + 4);
                    int16_t light[3];
                    gte_light((int16_t)(b & 0xFF00), (int16_t)(e << 8), (int16_t)(e & 0xFF00), light);
                    if (k[i]->key == (stamp << 16 | at[i])) { memcpy(k[i]->light, light, sizeof light); k[i]->lit = 1; }
                    color[i] = colored(material, light);
                } else color[i] = colored(material, k[i]->light);
            }
            memcpy(queue, color, sizeof queue); queued = 1;
        }

        depth = z[0] + z[1] + z[2];
        if (extremes) {
            uint32_t far = z[0] > z[1] ? z[0] : z[1], near = z[0] < z[1] ? z[0] : z[1];
            if (z[2] > far) far = z[2];
            if (z[2] < near) near = z[2];
            depth = far + near; depth += depth >> 1;
        }
        color[0] &= 0xFFFFFF;
        if (kind & 0x80) {
            uint32_t t = mem_r32(what + 8), palette = mem_r32(mem_r32(what + 4)), corner = uvs + (t >> 22) * 8, corner0 = mem_r32(corner), shift = t >> 20 & 3;
            uint32_t base = ((t & 31) << 2 | (palette & 0x80)) << 8 | (t >> 10 & 0xF8) >> shift;
            mem_w32(out + 0x04, color[0] | ((kind & 0x60) == 0x60 ? 0x34000000u : 0x36000000u));
            mem_w32(out + 0x08, xy[0]);
            mem_w32(out + 0x0C, ((kind & 15) | (t & 0x1FC0) | (palette >> 4 & 0xFFF0)) << 16 | ((corner0 & 0xFFFF) + base));
            mem_w32(out + 0x10, color[1]);
            mem_w32(out + 0x14, xy[1]);
            mem_w32(out + 0x18, (shift << 7 | (palette & 0x1C) | (t >> 18 & 3) | (kind & 0x60)) << 16 | ((corner0 >> 16) + base));
            mem_w32(out + 0x1C, color[2]);
            mem_w32(out + 0x20, xy[2]);
            mem_w16(out + 0x24, (uint16_t)(mem_r16(corner + 4) + base));
            to = table + ((bias - (depth >> 5 << 2)) & 0x1FFC);
            mem_w32(out, mem_r32(to) | 0x09000000u);
            mem_w32(to, out & 0xFFFFFF);
            out += 0x28;
        } else {
            for (i = 0; i < 3; i++) { mem_w32(out + 4 + 8 * i, color[i] | (i ? 0 : 0x30000000u)); mem_w32(out + 8 + 8 * i, xy[i]); }
            depth = bias - (depth >> 3);
            to = table + ((int32_t)depth < 0 ? 0 : depth & 0x1FFC);
            mem_w32(out, mem_r32(to) | 0x06000000u);
            mem_w32(to, out & 0xFFFFFF);
            out += 0x1C;
        }
    }
    mem_w32(keep, out);
    cpu.r[V0] = (uint32_t)oy;
    cpu.r[V1] = (uint32_t)oz;
    return 1;
}
#endif
