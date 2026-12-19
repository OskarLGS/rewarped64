/* The game's drawing commands on the N64's own graphics hardware (the RDP, through
 * libdragon's rdpq). The game sends flat lists of 2D primitives already sorted back to
 * front, which is what this hardware draws natively: no depth buffer is needed.
 *
 * ponytail: first stage. Polygons and rectangles are drawn in their colours only: no
 * textures, no transparency, no lines. Textures need a cache that turns pieces of the
 * original video memory into textures this hardware can take (4 KB at a time). */
#include <libdragon.h>
#include "r64.h"

static int filling = -1; /* which mode the hardware is in: 1 fill, 0 shaded triangles, -1 unknown */

void draw_begin(surface_t *fb)
{
    rdpq_attach(fb, NULL);
    filling = -1;
}

static int sx11(uint32_t v) { return ((int)(v & 0x7FF) ^ 0x400) - 0x400; }

static void box(int x, int y, int w, int h, uint32_t c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (w <= 0 || h <= 0) return;
    rdpq_set_mode_fill(RGBA32(c & 255, (c >> 8) & 255, (c >> 16) & 255, 255));
    filling = 1;
    rdpq_fill_rectangle(x, y, x + w, y + h);
}

/* A textured primitive's colour multiplies its texture, with 0x80 meaning "as it is". */
static uint32_t lit(uint32_t c, int textured)
{
    uint32_t r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255;
    if (!textured) return c;
    r = r > 127 ? 255 : r * 2; g = g > 127 ? 255 : g * 2; b = b > 127 ? 255 : b * 2;
    return r | g << 8 | b << 16;
}

void draw_command(const uint32_t *f, int n, int off_x, int off_y, int clip_x, int clip_y)
{
    int op = (int)(f[0] >> 24), textured = op & 4;
    (void)n;

    if (op == 0x02) { /* fill: its coordinates are places in video memory, not on the screen */
        box((int)(f[1] & 0x3F0) - clip_x, (int)((f[1] >> 16) & 0x1FF) - clip_y,
            (int)(((f[2] & 0x3FF) + 15) & ~15u), (int)((f[2] >> 16) & 0x1FF), f[0]);
    } else if (op < 0x40) { /* polygon: 3 or 4 corners, each perhaps with a colour and a texture coordinate */
        int corners = (op & 8) ? 4 : 3, i = 0, k;
        uint32_t color = f[0];
        float v[4][6];
        for (k = 0; k < corners; k++) {
            uint32_t c;
            if (k == 0 || (op & 0x10)) color = f[i++];
            c = lit(color, textured);
            v[k][0] = (float)(sx11(f[i]) + off_x - clip_x);
            v[k][1] = (float)(sx11(f[i] >> 16) + off_y - clip_y);
            v[k][2] = (float)(c & 255) / 255.0f; v[k][3] = (float)((c >> 8) & 255) / 255.0f; v[k][4] = (float)((c >> 16) & 255) / 255.0f; v[k][5] = 1.0f;
            i++;
            if (textured) i++;
        }
        if (filling != 0) { rdpq_set_mode_standard(); rdpq_mode_combiner(RDPQ_COMBINER_SHADE); filling = 0; }
        rdpq_triangle(&TRIFMT_SHADE, v[0], v[1], v[2]);
        if (corners == 4) rdpq_triangle(&TRIFMT_SHADE, v[1], v[2], v[3]);
    } else if (op >= 0x60) { /* rectangle */
        static const int sizes[4] = { 0, 1, 8, 16 };
        int i = textured ? 3 : 2, w = sizes[(op >> 3) & 3], h = w;
        if (!w) { w = (int)(f[i] & 0x3FF); h = (int)((f[i] >> 16) & 0x1FF); }
        box(sx11(f[1]) + off_x - clip_x, sx11(f[1] >> 16) + off_y - clip_y, w, h, lit(f[0], textured));
    }
}
