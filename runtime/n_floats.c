/* The small flat pictures that float on the sea (n_surface.c), marking the way and the prizes' places (USA 800452A0, with
 * 800454D4, one of them). Hand-written code of the game's, called from compiled code. */
#include "parts.h"
#include "n_sea.h"

enum { V = 0x1F800000 };

static struct { uint32_t state, next, pictures; Sea sea; int32_t cell_x, cell_z, from_x, from_z, up; uint32_t step; } at;

/* One of them: its picture is one of sixteen, by its place and the time, so that rows of them glitter; far away one more,
 * always the same, fading to nothing. Two kinds, that is colours. It always faces the camera: only its middle is projected. */
static void one(int32_t column, int32_t row, uint32_t kind)
{
    int32_t x = (column - at.cell_x) * 256 + at.from_x, z = (row - at.cell_z) * 256 + at.from_z, y, far, size = 0x5460, wide, tall, slot;
    const int32_t across = x < 0 ? -x : x, along = z < 0 ? -z : z;
    uint32_t high, xy, depth, colour = kind == 1 ? 0x288080 : 0x282880, picture = at.pictures + (((uint32_t)(row * 2 + column) + at.step) & 15) * 16, w[3], place, i;
    far = (across >= along ? across + (along >> 2) : along + (across >> 2)) - 0x1000;
    if (far >= 0x2000) return; /* first of all: a good part of them */
    y = sea_wave(&at.sea, (uint32_t)column, (uint32_t)row, &high);
    y = ((int32_t)high * y >> 7) + at.up;
    gte_point((uint32_t)x % 0x10000 | (uint32_t)y << 17, (uint32_t)z, &xy, &depth);
    if (depth - 1 >= 0xFFFE) { /* behind, or too far, or just at the limit: the original asks the coprocessor's flags */
        int64_t ahead = ((int64_t)(int16_t)gte_read(32 + 3) * (int16_t)x + (int64_t)((int32_t)gte_read(32 + 3) >> 16) * (int16_t)(y * 2) + (int64_t)(int16_t)gte_read(32 + 4) * (int16_t)z) >> 12;
        if (ahead < 0 || ahead > 0xFFFF) return;
    }
    if (far >= 0) {
        far >>= 1;
        gte_write(6, colour); gte_write(8, (uint32_t)far);
        gte_command(0x0780010);
        colour = gte_read(22);
        size = 0x5460 * (0x2000 - far) >> 13;
        picture = at.pictures + 0x100;
    }
    for (i = 0; i < 3; i++) w[i] = r32(picture + 4 + i * 4);
    w32(at.next + 4, 0x2E000000 | colour);
    w32(at.next + 12, w[0]); w32(at.next + 20, w[1]); w32(at.next + 28, w[2]); w32(at.next + 36, w[2] >> 16);
    if ((int32_t)depth <= 0x90) return;
    wide = size / (int32_t)depth; tall = FOR_SCREEN(wide);
    x = (int32_t)(xy & 0xFFFF); y = (int32_t)(xy >> 16);
    if (x - wide >= 0x200 || x + wide < 0) return;
    for (i = 0; i < 4; i++) w32(at.next + 8 + i * 8, (uint32_t)(i & 2 ? y + tall : y - tall) << 16 | ((uint32_t)(i & 1 ? x + wide : x - wide) & 0xFFFF));
    slot = 0x794 - (int32_t)(depth >> 3);
    place = at.state + 0x20 + (uint32_t)(slot < 0 ? 0 : slot) * 4;
    w32(at.next, r32(place) | 0x09000000);
    w32(place, at.next & 0xFFFFFF);
    at.next += 40;
}

/* a0: the clock; a1: the drawing state; a2: the block, with where they are at +130: for each row of cells, where its stretch
 * of a list begins, a list of a column and what there is from it to the next one's, 0 nothing. +134: the pictures. Only
 * those in 96 cells by 96 around the camera. */
int draw_floats(void)
{
    uint32_t block = R[A2], camera = r32(block + 12), x = r32(camera + 0x14) - 0xC000, z = r32(camera + 0x1C) - 0xC000, rows = r32(block + 0x130);
    int32_t left, row, right, last;
    at.sea = sea_now(block); at.state = R[A1]; at.next = r32(at.state + 8); at.pictures = r32(block + 0x134); at.step = R[A0] >> 1;
    left = at.cell_x = (int32_t)x >> 10; row = at.cell_z = (int32_t)z >> 10;
    right = left + 0x60; last = row + 0x60;
    w32(V, R[SP] - 0x40); w32(V + 0x74, R[RA]); w32(V + 0x68, at.step);
    w32(V + 0x60, rows); w32(V + 0x64, at.pictures); w32(V + 0x6C, r32(block + 0xA0));
    SPARE(COMPILED | NO_V0);
    if (right < 0 || last < 0 || left > 0x100 || row > 0xFF) return 1;
    if (left < 0) left = 0;
    if (row < 0) row = 0;
    if (right > 0x100) right = 0x100;
    if (last > 0xFE) last = 0xFE;
    at.from_x = (int32_t)(0xFFFF4000 - (x & 0x3FF)) >> 2; at.from_z = (int32_t)(0xFFFF4000 - (z & 0x3FF)) >> 2;
    at.up = (int32_t)(0 - r32(camera + 0x18)) >> 3;
    gte_write(32 + 5, 0); gte_write(32 + 6, 0); gte_write(32 + 7, 0); gte_write(32 + 21, 0); gte_write(32 + 22, 0); gte_write(32 + 23, 0);
    w32(V + 0x70, SCREEN_CORNER);
    for (; row <= last; row++) {
        uint32_t p = rows + mem_r16(rows + (uint32_t)row * 2), end = rows + mem_r16(rows + (uint32_t)row * 2 + 2), here = mem_r16(p);
        while (p != end) {
            int32_t column = (int32_t)(here & 0xFF), next;
            uint32_t kind = here >> 8;
            p += 2;
            here = mem_r16(p); next = (int32_t)(here & 0xFF);
            if (column > right) break;
            if (!kind || (column < left && next < left)) continue;
            do one(column++, row, kind); while (column <= right && column < next);
            if (column > right) break;
        }
    }
    w32(at.state + 8, at.next);
    return 1;
}
