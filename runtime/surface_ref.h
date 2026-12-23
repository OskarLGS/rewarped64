/* The land and the sea (Surface in r64.h) worked out in plain C, corner by corner and cell by cell: what
 * n64/rsp_surface.inc does, to draw the same on the PC (scene_ref.h) and to compare its sums on the N64
 * (EXTRA=-DCHECK_SURFACE, draw.c). `cell` gets every cell that shows: its corners (0 and 1 on the side the game
 * begins with, 0 and 2 of the line before), its place in the table, what is in it (Surface.coast; the land: 1), how
 * much is left of the corner with the least, 0x80 being all, and, for the land, where its texture is written. */
typedef struct { uint32_t xy, z, colour, amount, place; } RefCorner;
static uint32_t ref_game(uint32_t a) { return ram_r32(ram + (a & (RAM_SIZE - 1))); }
static void ref_cells_of(const Surface *o, void (*cell)(const Surface *o, RefCorner *p, int slot, uint32_t what, uint32_t least, uint32_t w))
{
    static RefCorner line[2][SURFACE_COLUMNS];
    int k, c, i, n = o->sea ? 32 : 64, size = o->sea ? 0x100 : 0x400;
    for (k = 0; k < SURFACE_LINES; k++) {
        int r = o->back ? 48 - k : k;
        for (c = 0; c <= 48; c++) {
            RefCorner *p = &line[k & 1][c];
            int cx = o->along_x ? c : r, cz = o->along_x ? r : c, x = o->from_x + cx * size, z = o->from_z + cz * size, y, ax = x < 0 ? -x : x, az = z < 0 ? -z : z, left;
            uint32_t at = (((o->cell_z + (uint32_t)cz) & (uint32_t)(n - 1)) * (uint32_t)n + ((o->cell_x + (uint32_t)cx) & (uint32_t)(n - 1))) * 4, a = ref_game(o->map + at);
            left = (o->sea ? 0x1800 : 0x5000) - (ax > az ? ax + az / 4 : az + ax / 4);
            left = left < 0 ? 0 : left > 0x1000 ? 0x1000 : left;
            if (o->sea) {
                uint32_t b = ref_game(o->waves + at), light;
                int m = (int)o->mix, mixed[4];
                for (i = 0; i < 4; i++) {
                    int va = (int)(a >> 8 * i & 255), vb = (int)(b >> 8 * i & 255);
                    if (i == 3) { va = (int8_t)va; vb = (int8_t)vb; }
                    mixed[i] = (va * 4096 + (vb - va) * m) >> 9; /* times 8 */
                }
                y = (mixed[3] * (o->coast[k][c] & 31) >> 7) + o->up;
                light = (uint32_t)(mixed[2] * left) >> 16;
                p->colour = light * 0x010101;
                p->place = ((uint32_t)mixed[0] >> 3 | (uint32_t)mixed[1] >> 3 << 8) + (ref_game(o->patterns + 4) & 0xFFFF);
                p->place &= 0xFFFF;
                p->amount = light;
            } else {
                y = (int)(a >> 22 & 0x3FC) + o->up;
                p->colour = 0;
                for (i = 0; i < 24; i += 8) p->colour |= ((a >> i & 255) * (uint32_t)left >> 12) << i;
                p->amount = (uint32_t)left >> 5;
            }
            gte_point(((uint32_t)x & 0xFFFF) | (uint32_t)y << 17, (uint32_t)z, &p->xy, &p->z);
        }
        if (k) for (c = o->row[k - 1][0]; c < o->row[k - 1][1]; c++) {
            int behind = c + o->back, ahead = c + !o->back, slot;
            RefCorner p[4];
            uint32_t all = ~0u, some = 0, left = 0, z = 0, what = o->sea ? o->coast[k - (o->along_x ? !o->back : o->back)][c + o->along_x] >> 5 : 1, least = 0x80;
            uint32_t along = (o->along_x ? o->cell_x : o->cell_z) + (uint32_t)(c + o->along_x), across = (o->along_x ? o->cell_z : o->cell_x) + (uint32_t)(o->back ? r + !o->along_x : r - o->along_x);
            p[0] = line[~k & 1][behind]; p[1] = line[k & 1][behind]; p[2] = line[~k & 1][ahead]; p[3] = line[k & 1][ahead];
            for (i = 0; i < 4; i++) { all &= p[i].xy; some |= p[i].xy - o->screen; left |= p[i].amount; if (p[i].amount < least) least = p[i].amount; z += p[i].z; }
            if (((all | ~some) & 0x80008000u) || !left || !what) continue;
            slot = 0x770 - (int)(z >> 5);
            cell(o, p, slot < 0 ? 0 : slot, what, least, o->patterns + (uint32_t)(o->back + !o->along_x * 2) * 0x400 + (across & 7) * 128 + (along & 7) * 16);
        }
    }
}
static const uint8_t ref_halves[4][3] = { { 1, 2, 3 }, { 0, 1, 3 }, { 0, 1, 2 }, { 0, 2, 3 } };
