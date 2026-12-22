/* The first game's faded/vertex-coloured objects (SCUS-94900, 80034B08): the big head in the title menu and
 * similar models. Same layout as first_object (8003460C), but each corner carries its own 3-byte RGB colour instead
 * of a normal, and the material's low 3 bytes fade each channel toward black (< 0x80) or white (>= 0x80) with DPCS.
 * Two-sided triangles (kind & 0x10) facing away drop bit 0x20 and push depth back by 0x30. */
#include "r64.h"
#ifdef R64_FIRST_GAMES
#include <string.h>

enum { PAD = 0x1F800000, CORNERS = 128 };
typedef struct { uint32_t key, xy, far; int32_t flag; } Corner;
static Corner corners[CORNERS];
static uint32_t stamp;

static inline uint32_t fade_ch(uint32_t v, uint32_t w)
{
    int32_t ir0 = (int32_t)(w < 0x80 ? 0x7F - w : w - 0x80) << 5;
    int32_t fc = w < 0x80 ? 0 : 0xFF0;
    int32_t c = (int32_t)v << 4;
    return ir0 ? (uint32_t)(c + (((fc - c) * ir0) >> 12)) >> 4 : v;
}

static void run_dpcs(uint32_t material, const uint32_t rgb[3][3], uint32_t color[3])
{
    uint32_t i;
    if (color) color[0] = color[1] = color[2] = 0;
    for (i = 0; i < 3; i++) {
        uint32_t w = material >> (8 * i) & 0xFF, fc = w < 0x80 ? 0 : 0xFF0, ir0 = (w < 0x80 ? 0x7F - w : w - 0x80) << 5, res;
        gte_write(32 + 21, fc); gte_write(32 + 22, fc); gte_write(32 + 23, fc);
        gte_write(8, ir0);
        gte_write(6, rgb[0][i] | rgb[1][i] << 8 | rgb[2][i] << 16);
        gte_command(0x4A780010);
        res = gte_read(22);
        if (color) {
            color[0] |= (res & 0xFF) << (8 * i);
            color[1] |= (res >> 8 & 0xFF) << (8 * i);
            color[2] |= (res >> 16 & 0xFF) << (8 * i);
        }
    }
}

int (*first_object_fade_draw_hook)(uint32_t pose, uint32_t table, uint32_t face, uint32_t model, uint32_t side, uint32_t bias, uint32_t uvs, uint32_t shift);

int first_object_fade(void)
{
    uint32_t pose = cpu.r[A0], table = cpu.r[A1], face = cpu.r[A2], model = cpu.r[A3], sp = cpu.r[SP];
    uint32_t side = mem_r32(sp + 0x10), bias = mem_r32(sp + 0x14) << 2, keep = mem_r32(sp + 0x18), uvs = mem_r32(sp + 0x1C), shift = mem_r32(sp + 0x20);
    uint32_t s_shift = shift & 31, ch = 0xFFu >> s_shift, mask = ch | ch << 8 | ch << 16;
    uint32_t n = mem_r32(model), out = mem_r32(keep), verts = pose + 0x38, materials = model + 0x14, i;
    int32_t ox = (int32_t)mem_r32(pose + 8) - 0x80, oy = (int32_t)mem_r32(pose + 12) - 0x80, oz = (int32_t)mem_r32(pose + 16) - 0x80;
    uint32_t saved_fc[3], last_rgb[3][3] = { { 0 } }, last_mat = 0;
    int last_fast = 0;

    if (n - 1 >= 0x4000) return 0;
    if (!(++stamp & 0xFFFF)) { memset(corners, 0, sizeof corners); stamp = 1; }
    for (i = 0; i < 16; i++) mem_w32(PAD + 4 * i, i == 15 && native_check ? RETURN_TO_HOST : cpu.r[16 + i]);
    if (!native_check && first_object_fade_draw_hook && first_object_fade_draw_hook(pose, table, face, model, side, bias, uvs, shift)) {
        cpu.r[V0] = (uint32_t)oy;
        cpu.r[V1] = (uint32_t)oz;
        return 1;
    }
    mem_w32(PAD + 0xEC, shift);
    mem_w32(PAD + 0xF0, mask);
    for (i = 0; i < 3; i++) { saved_fc[i] = gte_read(32 + 21 + (int)i); mem_w32(PAD + 0xE0 + 4 * i, saved_fc[i]); }

    for (; n; n--, face += 8) {
        uint32_t w0 = mem_r32(face), w1 = mem_r32(face + 4), at[3], xy[3], z[3], color[3], what, material, kind, depth, to, back = 0;
        uint32_t rgb[3][3];
        int real = n <= 2;
        at[0] = w0 & 0xFFFF; at[1] = w0 >> 16; at[2] = w1 & 0xFFFF;
        what = materials + (w1 >> 16 & 0x7FFF) * 4;
        material = mem_r32(what); kind = material >> 24;

        if (real) {
            int32_t area;
            for (i = 0; i < 3; i++) {
                uint32_t a = mem_r16(verts + at[i]), b = mem_r16(verts + at[i] + 2);
                gte_write(2 * (int)i, ((a >> 8) + (uint32_t)oy) << 18 | (((a & 0xFF) + (uint32_t)ox) << 2 & 0xFFFF));
                gte_write(2 * (int)i + 1, ((b & 0xFF) + (uint32_t)oz) << 2);
                rgb[i][0] = b >> 8;
            }
            gte_command(0x4A280030);
            if ((int32_t)gte_read(63) < 0) continue;
            gte_command(0x4B400006);
            area = (int32_t)gte_read(24);
            if (!area || (int32_t)((uint32_t)area ^ side) < 0) {
                if (!(kind & 0x10)) continue;
                kind &= ~0x20u; back = 0x30;
            }
            for (i = 0; i < 3; i++) {
                uint32_t e = mem_r16(verts + at[i] + 4);
                rgb[i][1] = e & 0xFF; rgb[i][2] = e >> 8;
            }
            run_dpcs(material, rgb, color);
            last_fast = 0;
            for (i = 0; i < 3; i++) { xy[i] = gte_read(12 + (int)i); z[i] = gte_read(17 + (int)i); }
        } else {
            int64_t area;
            for (i = 0; i < 3; i++) {
                uint32_t key = stamp << 16 | at[i];
                Corner *k = &corners[at[i] / 2 % CORNERS];
                if (k->key != key) {
                    uint32_t a = mem_r16(verts + at[i]), b = mem_r16(verts + at[i] + 2);
                    gte_write(0, ((a >> 8) + (uint32_t)oy) << 18 | (((a & 0xFF) + (uint32_t)ox) << 2 & 0xFFFF));
                    gte_write(1, ((b & 0xFF) + (uint32_t)oz) << 2);
                    gte_command(0x4A180001);
                    k->key = key; k->xy = gte_read(14); k->far = gte_read(19); k->flag = (int32_t)gte_read(63);
                }
                xy[i] = k->xy; z[i] = k->far;
                if (k->flag < 0) break;
            }
            if (i < 3) continue;
            area = (int64_t)((int32_t)(int16_t)xy[1] - (int16_t)xy[0]) * (((int32_t)xy[2] >> 16) - ((int32_t)xy[0] >> 16))
                 - (int64_t)((int32_t)(int16_t)xy[2] - (int16_t)xy[0]) * (((int32_t)xy[1] >> 16) - ((int32_t)xy[0] >> 16));
            if (!area || (int32_t)((uint32_t)area ^ side) < 0) {
                if (!(kind & 0x10)) continue;
                kind &= ~0x20u; back = 0x30;
            }
            for (i = 0; i < 3; i++) {
                uint32_t b = mem_r16(verts + at[i] + 2), e = mem_r16(verts + at[i] + 4);
                last_rgb[i][0] = b >> 8; last_rgb[i][1] = e & 0xFF; last_rgb[i][2] = e >> 8;
                color[i] = fade_ch(last_rgb[i][0], material & 0xFF)
                         | fade_ch(last_rgb[i][1], material >> 8 & 0xFF) << 8
                         | fade_ch(last_rgb[i][2], material >> 16 & 0xFF) << 16;
            }
            last_mat = material;
            last_fast = 1;
        }

        if (shift) for (i = 0; i < 3; i++) color[i] = (color[i] >> s_shift) & mask;
        depth = z[0] + z[1] + z[2];
        if (kind & 0x80) {
            uint32_t t = mem_r32(what + 8), palette = mem_r32(mem_r32(what + 4)), corner = uvs + (t >> 22) * 8, corner0 = mem_r32(corner), shift_t = t >> 20 & 3;
            uint32_t base = ((t & 31) << 2 | (palette & 0x80)) << 8 | (t >> 10 & 0xF8) >> shift_t;
            mem_w32(out + 0x04, color[0] | ((kind & 0x60) == 0x60 ? 0x34000000u : 0x36000000u));
            mem_w32(out + 0x08, xy[0]);
            mem_w32(out + 0x0C, ((kind & 15) | (t & 0x1FC0) | (palette >> 4 & 0xFFF0)) << 16 | ((corner0 & 0xFFFF) + base));
            mem_w32(out + 0x10, color[1]);
            mem_w32(out + 0x14, xy[1]);
            mem_w32(out + 0x18, (shift_t << 7 | (palette & 0x1C) | (t >> 18 & 3) | (kind & 0x60)) << 16 | ((corner0 >> 16) + base));
            mem_w32(out + 0x1C, color[2]);
            mem_w32(out + 0x20, xy[2]);
            mem_w16(out + 0x24, (uint16_t)(mem_r16(corner + 4) + base));
            to = table + ((bias - ((depth >> 5 << 2) + back)) & 0x1FFC);
            mem_w32(out, mem_r32(to) | 0x09000000u);
            mem_w32(to, out & 0xFFFFFF);
            out += 0x28;
        } else {
            for (i = 0; i < 3; i++) { mem_w32(out + 4 + 8 * i, color[i] | (i ? 0 : 0x30000000u)); mem_w32(out + 8 + 8 * i, xy[i]); }
            depth = bias - ((depth >> 3) + back);
            to = table + ((int32_t)depth < 0 ? 0 : depth & 0x1FFC);
            mem_w32(out, mem_r32(to) | 0x06000000u);
            mem_w32(to, out & 0xFFFFFF);
            out += 0x1C;
        }
    }
    if (last_fast) {
        /* Replay the last drawn fast-path triangle's DPCS so RGBC/RGB0..2 match the original if n<=2 were culled. */
        uint32_t saved_ir0 = gte_read(8), saved_flag = gte_read(63);
        uint32_t saved_mac[3] = { gte_read(25), gte_read(26), gte_read(27) };
        uint32_t saved_ir[3] = { gte_read(9), gte_read(10), gte_read(11) };
        run_dpcs(last_mat, last_rgb, 0);
        gte_write(8, saved_ir0);
        for (i = 0; i < 3; i++) { gte_write(9 + (int)i, saved_ir[i]); gte_write(25 + (int)i, saved_mac[i]); }
        gte_write(63, saved_flag);
    }
    for (i = 0; i < 3; i++) gte_write(32 + 21 + (int)i, saved_fc[i]);
    mem_w32(keep, out);
    cpu.r[V0] = (uint32_t)oy;
    cpu.r[V1] = (uint32_t)oz;
    return 1;
}
#endif
