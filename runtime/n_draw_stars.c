/* Hand-written drawing code (USA 80043310, called from 80011CC0): the stars of the sky, at the level hub and in
 * the opening. Each star is a dot of one pixel (graphics chip command 0x68) in a shade of grey, all hung from
 * one place of the ordering table, followed by a command that sets the drawing mode back.
 *
 * The sky is the same every picture: the stars come from a little random number generator that starts from the
 * same two numbers at every call. For each star it gives three numbers for a direction (the second always made
 * positive, so all stars are above the horizon, and shifted by a parameter), which is scaled to a length of
 * about 4,096 with a cheap estimate of its length (the largest of the three plus a quarter of each other),
 * and a fourth number for its brightness. The 3D coprocessor projects the direction with no translation, so
 * the stars stay put however far the camera moves, and turn with it. A star whose depth the coprocessor had to
 * cut, or that lands below the picture or right of it, is left out (left of it and above it are not: the
 * graphics chip clips those).
 *
 * Arguments: a0 the number of stars less one, a1 the drawing state (its +8 is where the next command goes), a2
 * the parameters (+0x8C added to the second number, +0x90 the shift less 0x14, +0x94 which place of the table).
 *
 * Ours works the directions out once (they never change) and keeps them. It projects each star with gte_point,
 * which leaves no trace in the coprocessor, after dropping those behind the camera with one row of the
 * rotation; only the last four go the coprocessor's own way, so that its queues and registers end as the
 * original leaves them. */
#include <stdlib.h>
#include "r64.h"

static uint32_t at, s6;

/* One more number from the generator: its top byte is the new number. */
static uint32_t next(uint32_t *v0)
{
    uint32_t n;
    *v0 = s6 << 24;
    s6 >>= 8;
    n = at + s6;
    at = at >> 8 | *v0;
    *v0 = at >> 8;
    n = (n + *v0) << 24;
    s6 |= n;
    return n;
}

static uint32_t size(uint32_t v) { return (int32_t)v < 0 ? 0u - v : v; }

/* The sky for one set of parameters, worked out once: every star's direction and its command's colour, and
 * what the original leaves in v0, hi and lo. Kept on the heap (taken on first use: memory is short on the N64). */
typedef struct { uint32_t xy; int16_t z; uint8_t shade; } Star; /* 8 bytes, 4 KB a sky: the depth is at most 4,096 */
static Star *sky;
static int32_t sky_n = -2, sky_room;
static uint32_t sky_shift, sky_t2, sky_v0, sky_hi, sky_lo;

static int make_sky(int32_t n, uint32_t shift, uint32_t t2, uint32_t v0)
{
    uint32_t lo = 0, hi = 0;
    int32_t i;
    if (n + 1 > sky_room) {
        free(sky); sky_room = n + 1; sky_n = -2;
        if (!(sky = malloc((size_t)sky_room * sizeof *sky))) { sky_room = 0; return 0; }
    }
    at = 0x30125400; s6 = 0x493583FE;
    for (i = 0; i <= n; i++) {
        uint32_t x = (uint32_t)((int32_t)next(&v0) >> 20), y = (uint32_t)((int32_t)next(&v0) >> (shift & 31)), z = (uint32_t)((int32_t)next(&v0) >> 20);
        uint32_t big = size(x), mid, small = size(z), q, shade;
        int64_t p;
        y = size(y); mid = y;
        if ((int32_t)(big - mid) <= 0) { uint32_t k = big; big = mid; mid = k; }
        if ((int32_t)(big - small) <= 0) { uint32_t k = big; big = small; small = k; }
        big += (uint32_t)((int32_t)mid >> 2) + (uint32_t)((int32_t)small >> 2);
        /* the processor's division: by zero it gives -1 */
        q = big ? (uint32_t)(0x01000000 / (int32_t)big) : 0xFFFFFFFFu;
        sky[i].xy = ((uint32_t)((int32_t)(x * q) >> 12) & 0xFFFF) | ((uint32_t)((int32_t)(y * q) >> 12) + t2) << 16;
        p = (int64_t)(int32_t)z * (int32_t)q;
        hi = (uint32_t)((uint64_t)p >> 32); lo = (uint32_t)p;
        sky[i].z = (int16_t)((int32_t)lo >> 12);
        shade = next(&v0) >> 24 | 0x40;
        sky[i].shade = (uint8_t)shade;
    }
    sky_n = n; sky_shift = shift; sky_t2 = t2; sky_v0 = v0; sky_hi = hi; sky_lo = lo;
    return 1;
}

int draw_stars(void)
{
    uint32_t *r = cpu.r, fp = r[A1], a2 = r[A2], s7, t2 = mem_r32(a2 + 0x8C), shift = mem_r32(a2 + 0x90) + 0x14;
    uint32_t place = fp + (mem_r32(a2 + 0x94) << 2) + 0x20, *g = gte_reg + 32;
    int32_t n = (int32_t)r[A0], i, r31, r32, r33;

    if ((n != sky_n || shift != sky_shift || t2 != sky_t2) && n >= 0 && !make_sky(n, shift, t2, r[V0])) return NOT_OURS("no memory for the stars");
    s7 = mem_r32(fp + 8);
    mem_w32(0x1F800000, r[SP] - 0x44);
    gte_write(37, 0); gte_write(38, 0); gte_write(39, 0);
    r31 = (int16_t)g[3]; r32 = (int16_t)(g[3] >> 16); r33 = (int16_t)g[4];
    for (i = 0; i <= n; i++) {
        const Star *t = &sky[i];
        uint32_t sxy, depth;
        if (n - i < 4) { /* the last four: the coprocessor's own way, for its queues */
            gte_write(0, t->xy); gte_write(1, (uint32_t)t->z);
            gte_command(0x4A180001);
            if ((int32_t)(gte_read(32 + 31) << 13) < 0) continue; /* depth cut */
            sxy = gte_read(14);
        } else {
            /* no translation: the depth is the third row times the direction. Behind the camera or too far,
             * the coprocessor would have cut it (flag bit 18) and the star is not drawn */
            int64_t m3 = ((int64_t)r31 * (int16_t)t->xy + (int64_t)r32 * ((int32_t)t->xy >> 16) + (int64_t)r33 * (int16_t)t->z) >> 12;
            if (m3 < 0 || m3 > 0xFFFF) continue;
            gte_point(t->xy, (uint32_t)t->z, &sxy, &depth);
        }
        {
            uint32_t k = ~((sxy - SCREEN_CORNER) | sxy);
            if ((int32_t)k < 0 || (int32_t)(k << 16) < 0) continue; /* below the picture, or right of it */
        }
        mem_w32(s7 + 4, 0x68000000 | t->shade * 0x010101u);
        mem_w32(s7, mem_r32(place) | 0x02000000);
        mem_w32(s7 + 8, sxy);
        mem_w32(place, s7 & 0xFFFFFF);
        s7 += 12;
    }
    mem_w32(s7 + 4, 0xE1000A60);
    mem_w32(s7 + 8, 0);
    mem_w32(s7, mem_r32(place) | 0x02000000);
    mem_w32(place, s7 & 0xFFFFFF);
    mem_w32(fp + 8, s7 + 12);
    r[V1] = 0x1F800000;
    if (n >= 0) { r[V0] = sky_v0; cpu.hi = sky_hi; cpu.lo = sky_lo; }
    return 1;
}
