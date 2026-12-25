/* Hand-written drawing code (USA 80043050): specks that fly past, as rain or dust would. Each is a line shaded from one colour to another (graphics
 * chip command 0x52), all hung from one place of the ordering table, followed by a command that sets the drawing mode back.
 *
 * Every picture starts the same little random number generator (that of the stars, n_draw_stars.c) from the same two
 * numbers, so a speck always has the same three numbers of eight bits. Two offsets, its two ends, are added to
 * them and what goes over the edge of a box around the camera comes back in at the other side: the game only moves the
 * offsets, and they fly. A speck cut by the edge is left out. The box does not move with the camera, only turns.
 *
 * Arguments: a0 the specks less one, a1 the drawing state (its +8 is where the next command goes), a2 the parameters
 * (+0x0C the camera, +0x64 and +0x6C the ends, +0x74 and +0x78 their colours, +0x7C the last command, +0x84 which
 * place of the table).
 *
 * Ours keeps the specks' numbers, 4 bytes each, and gives them to gte_streaks, which only works out in full the ones that may be
 * seen. The last one goes the coprocessor's own way, for what it leaves in its registers. That needs a camera whose matrix makes
 * nothing much longer and a picture no larger than 512 (gte_streaks_can): the game's camera only turns, and its pictures are of
 * 512 by 216. */
#include <stdlib.h>
#include "r64.h"

static uint32_t *speck, specks_v0;
static int32_t specks_n = -1, specks_room;

static int make_specks(int32_t n)
{
    uint32_t at = 0x30125400, s6 = 0x493583FE, v0 = 0;
    int32_t i;
    int k;
    if (n + 1 > specks_room) {
        free(speck); specks_room = 0; specks_n = -1;
        if (!(speck = malloc((size_t)(n + 1) * sizeof *speck))) return 0;
        specks_room = n + 1;
    }
    for (i = 0; i <= n; i++) {
        uint32_t three[3];
        for (k = 0; k < 3; k++) {
            v0 = s6 << 24;
            s6 >>= 8;
            three[k] = at + s6;
            at = at >> 8 | v0;
            v0 = at >> 8;
            three[k] = (three[k] + v0) << 24;
            s6 |= three[k];
        }
        speck[i] = three[0] >> 24 | three[1] >> 24 << 8 | three[2] >> 24 << 16;
    }
    specks_n = n; specks_v0 = v0;
    return 1;
}

int draw_streaks(void)
{
    enum { LOT = 32 };
    uint32_t *r = cpu.r, fp = r[A1], a2 = r[A2], camera = mem_r32(a2 + 0x0C), s7 = mem_r32(fp + 8), place = fp + (mem_r32(a2 + 0x84) << 2) + 0x20;
    uint32_t one = mem_r32(a2 + 0x74) | 0x52000000, two = mem_r32(a2 + 0x78), last = mem_r32(a2 + 0x7C), xy, z, link, ends[LOT * 2], i;
    int32_t n = (int32_t)r[A0], from;
    Streaks s;

    if (n > 4095 || !gte_streaks_can()) return NOT_OURS("specks fly past in a way that n_draw_streaks.c does not have");
    if (n >= 0 && n != specks_n && !make_specks(n)) return NOT_OURS("no memory for the specks");
    xy = ((mem_r32(camera + 0x14) & 0xFFFF) | mem_r32(camera + 0x18) << 16) & ~0x10000u;
    z = mem_r32(camera + 0x1C);
    s.xy[0] = ((mem_r32(a2 + 0x64) & ~0x10000u) - xy) & ~0x10000u;
    s.xy[1] = ((mem_r32(a2 + 0x6C) & ~0x10000u) - xy) & ~0x10000u;
    s.z[0] = mem_r32(a2 + 0x68) - z;
    s.z[1] = mem_r32(a2 + 0x70) - z;
    s.done = 0; s.tried[0] = gte_read(0); s.tried[1] = gte_read(2);
    mem_w32(0x1F800000, r[SP] - 0x40);
    gte_write(37, 0); gte_write(38, 0); gte_write(39, 0);
    gte_write(4, 0); gte_write(5, 0);
    link = mem_r32(place);
    for (from = 0; from <= n; from += LOT) {
        uint32_t seen = gte_streaks(&s, speck + from, n + 1 - from < LOT ? (uint32_t)(n + 1 - from) : LOT, ends);
        for (i = 0; i < seen; i++, s7 += 20) {
            mem_w32(s7, link | 0x04000000);
            mem_w32(s7 + 4, one);
            mem_w32(s7 + 8, ends[2 * i]);
            mem_w32(s7 + 12, two);
            mem_w32(s7 + 16, ends[2 * i + 1]);
            link = s7 & 0xFFFFFF;
        }
    }
    gte_streaks_end(&s);
    mem_w32(s7 + 4, last);
    mem_w32(s7 + 8, 0);
    mem_w32(s7, link | 0x02000000);
    mem_w32(place, s7 & 0xFFFFFF);
    mem_w32(fp + 8, s7 + 12);
    r[V1] = 0x1F800000;
    if (n >= 0) r[V0] = specks_v0;
    return 1;
}
