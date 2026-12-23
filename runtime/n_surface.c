/* The two great surfaces of the open levels, hand-written drawing code of the game's: the land under the levels
 * flown over (USA 800435DC) and the sea of those driven on water (80043FFC). Called from the frame's function,
 * once a picture.
 *
 * Both are a square grid that is worked out again every picture around the camera, 48 cells wide and 48 deep, of
 * which only the half towards where the camera looks is walked, row by row, from the farthest to the camera's own. Which of the
 * four halves is told by the camera's turn, in quarters: the rows run along x or along z, and count up or down. A
 * table in the program says which columns each row has (the half is really a wedge). In a row, the cells off the
 * screen before the first one that shows are only skipped, and the next row starts looking where this one found
 * it; the first one off the screen after that ends the row.
 *
 * A corner of the grid is a place (its height out of a map, the same map over and over in all directions), a
 * colour and an amount that goes down to nothing between two distances from the camera. A corner is the end of a
 * row's cells and the beginning of the next row's: the game keeps them, a column each, in the scratchpad.
 *
 * The land (`draw_land`): a cell is 0x400 units, the map has 64 x 64 corners (a word: eight bits of height, a colour),
 * and the picture on a cell is chosen by its place in a pattern of 8 x 8. Far away it must melt into the sky behind
 * it, which the PSX cannot do with one polygon: the cell, its colours already going to black, is drawn adding half of
 * what is there and half of itself, over a flat grey one that has taken away from what is there.
 *
 * The sea (`draw_sea`): a cell is 0x100 units and its corners move: there are 28 tables of 32 x 32 corners, each
 * one shown for eight ticks of the clock and mixed with the next meanwhile. A word is a height, a place in the one
 * texture of the sea, and how much light there is, which is added to what is behind. A map of 256 x 256 cells
 * (the level's coast) says how high the waves are in each cell, whether there is sea in it, and, along the coast,
 * which half of the cell has it.
 *
 * Arguments: the land, a0 the drawing state (+8 is where the next command goes, +20 the ordering table), a1 the
 * game's block (+0 a camera record with its turn at +10, +C the camera's place at +14, +B4 patterns, +B8 the map);
 * the sea, a0 the clock, a1 the drawing state, a2 that block (+9C the height of the sea, +A0..A8 where it leaves which
 * waves it shows, +AC the coast, +B4 its texture, +B8 the 28 tables). */
#include "parts.h"

enum { V = 0x1F800000,                                       /* the scratchpad, and what the game keeps in it, by column: */
       COLOUR = V + 0x60, AMOUNT = V + 0x124, MADE = V + 0x126, SCREEN = V + 0x1E8, DEPTH = V + 0x2AC };
#define EDGES 0x00D90200u                                    /* bottom and right of the picture */

typedef struct { uint32_t xy, z, colour, amount; } Corner;

static struct {
    uint32_t state, next;       /* the drawing state; where the next command goes */
    int along_x, back;          /* which way: rows run along x; rows and columns count down */
    uint32_t cell_x, cell_z;    /* the camera's own cell, in the map */
    int32_t from_x, from_z, up; /* the grid's corner and height, from the camera */
    uint32_t map, patterns;     /* the sea: only the second, its texture */
    uint32_t waves, waves2, mix, coast, place; /* the sea only: two tables, how much of the second, the map, where its texture is */
    uint32_t wedge;             /* the table of the first and last column of each row */
} on;

static Corner kept(uint32_t column)
{
    uint32_t c = column * 4;
    Corner p = { mem_r32(SCREEN + c), mem_r32(DEPTH + c), mem_r32(COLOUR + c), mem_r16(AMOUNT + c) };
    return p;
}

static Corner keep(uint32_t column, Corner p)
{
    uint32_t c = column * 4;
    mem_w16(MADE + c, 0xFFFF);
    mem_w32(SCREEN + c, p.xy); mem_w32(DEPTH + c, p.z); mem_w32(COLOUR + c, p.colour); mem_w16(AMOUNT + c, p.amount);
    return p;
}

/* How far a corner is, on the level: the longer way plus a quarter of the other. */
static int32_t away(int32_t x, int32_t z)
{
    x = x < 0 ? -x : x; z = z < 0 ? -z : z;
    return x >= z ? x + (z >> 2) : z + (x >> 2);
}

static uint32_t towards(uint32_t colour, int32_t amount) /* the coprocessor's mix with the far colour */
{
    gte_write(6, colour); gte_write(8, (uint32_t)amount);
    gte_command(0x0780010);
    return gte_read(22);
}

static Corner land_corner(int32_t column, int32_t row)
{
    int32_t cx = on.along_x ? column : row, cz = on.along_x ? row : column;
    int32_t x = cx * 0x400 + on.from_x, z = cz * 0x400 + on.from_z, far = away(x, z) - 0x4000, faded = 0;
    uint32_t w = mem_r32(on.map + (((uint32_t)cz + on.cell_z) & 63) * 256 + (((uint32_t)cx + on.cell_x) & 63) * 4);
    Corner p;
    gte_point((uint32_t)x % 0x10000 | ((w >> 22 & 0x3FC) + (uint32_t)on.up) << 17, (uint32_t)z, &p.xy, &p.z);
    p.colour = w & 0xFFFFFF;
    if (far >= 0x1000) { p.colour = p.amount = 0; return p; }
    if (far >= 0) { faded = far; p.colour = towards(p.colour, far); }
    p.amount = (uint32_t)(0x1000 - faded) >> 5;
    p.amount |= p.amount << 8;
    return p;
}

/* The place in the ordering table for a cell, from its corners' mean depth. */
static uint32_t slot(uint32_t depths)
{
    int32_t at = 0x770 - (int32_t)(depths >> 5);
    return on.state + 0x20 + (uint32_t)(at < 0 ? 0 : at) * 4;
}

/* Hangs the command just written, of n words, from its place of the table. */
static void hang(uint32_t place, uint32_t n)
{
    mem_w32(on.next, mem_r32(place) | n << 24);
    mem_w32(place, on.next & 0xFFFFFF);
    on.next += 4 + n * 4;
}

static void four_corners(uint32_t command, const Corner *p, const uint32_t *place, uint32_t page_too)
{
    uint32_t at = on.next;
    mem_w32(at + 4, command | p[0].colour); mem_w32(at + 8, p[0].xy); mem_w32(at + 12, place[0]);
    mem_w32(at + 16, p[1].colour); mem_w32(at + 20, p[1].xy); mem_w32(at + 24, place[1] ^ page_too);
    mem_w32(at + 28, p[2].colour); mem_w32(at + 32, p[2].xy); mem_w32(at + 36, place[2]);
    mem_w32(at + 40, p[3].colour); mem_w32(at + 44, p[3].xy); mem_w32(at + 48, place[2] >> 16);
}

/* Corners 0 and 1 are the column behind, 2 and 3 the one ahead; 0 and 2 the row's, 1 and 3 the next row's. */
static void land_cell(const Corner *p, int32_t ahead, int32_t row)
{
    static const struct { int8_t column, row; } moved[4] = { { 0, 0 }, { 1, -1 }, { -1, 1 }, { 0, 0 } }; /* so that it is one same cell whichever way it is walked */
    int way = on.back | !on.along_x << 1;
    uint32_t low = (uint32_t)(ahead + moved[way].column) + (on.along_x ? on.cell_x : on.cell_z), high = (uint32_t)(row + moved[way].row) + (on.along_x ? on.cell_z : on.cell_x);
    uint32_t pattern = on.patterns + (uint32_t)way * 0x400 + (high & 7) * 128 + (low & 7) * 16, place[3], at = slot(p[0].z + p[1].z + p[2].z + p[3].z), i;
    for (i = 0; i < 3; i++) place[i] = mem_r32(pattern + 4 + i * 4);
    if ((p[0].amount & p[1].amount & p[2].amount & p[3].amount & 0xFF) == 0x80) { four_corners(0x3C000000, p, place, 0); hang(at, 12); return; } /* near: solid */
    if (!(p[0].colour | p[1].colour | p[2].colour | p[3].colour)) return; /* nothing left of it */
    four_corners(0x3E000000, p, place, 0x400000); hang(at, 12);
    for (i = 0; i < 4; i++) { mem_w32(on.next + 4 + i * 8, (p[i].amount & 0xFF) * 0x010101 | (i ? 0 : 0x3A000000)); mem_w32(on.next + 8 + i * 8, p[i].xy); }
    hang(at, 8);
    mem_w32(on.next + 4, 0xE1000A40); mem_w32(on.next + 8, 0); hang(at, 2); /* for the grey one: take away */
}

/* What the coast map says of a cell. Its row 255 is not used: the first is read instead. */
static uint32_t coast(uint32_t x, uint32_t z)
{
    x &= 0xFF; z &= 0xFF;
    return mem_r8(on.coast + x + (z == 0xFF ? 0 : z * 256));
}

static Corner sea_corner(int32_t column, int32_t row)
{
    int32_t cx = on.along_x ? column : row, cz = on.along_x ? row : column;
    int32_t x = cx * 0x100 + on.from_x, z = cz * 0x100 + on.from_z, far = away(x, z) - 0x800, height;
    uint32_t mx = (uint32_t)cx + on.cell_x, mz = (uint32_t)cz + on.cell_z, k = ((mz & 31) * 32 + (mx & 31)) * 4, high = on.coast ? coast(mx, mz) & 31 : 16;
    uint32_t a = mem_r32(on.waves + k), b = mem_r32(on.waves2 + k), light;
    Corner p;
    gte_write(32 + 21, b << 4 & 0xFF0); gte_write(32 + 22, b >> 4 & 0xFF0); gte_write(32 + 23, b >> 12 & 0xFF0);
    b = (uint32_t)((int32_t)b >> 24) - (uint32_t)((int32_t)a >> 24);
    height = ((int32_t)a >> 24) * 8 + ((int32_t)(on.mix * b) >> 9);
    a = towards(a, (int32_t)on.mix);
    p.amount = (a + on.place) & 0xFFFF;                      /* here, the place in the texture */
    height = ((int32_t)high * height >> 7) + on.up;
    gte_point((uint32_t)x % 0x10000 | (uint32_t)height << 17, (uint32_t)z, &p.xy, &p.z);
    light = a >> 12 & 0xFF0;
    light = far < 0 ? light >> 5 : far < 0x1000 ? (uint32_t)(0x1000 - far) * light >> 17 : 0;
    p.colour = light * 0x010101;
    return p;
}

static void sea_cell(const Corner *p, int32_t ahead, int32_t row)
{
    static const uint8_t left[5][4] = { { 1, 2, 3, 3 }, { 0, 1, 3, 3 }, { 0, 1, 2, 2 }, { 0, 2, 3, 3 }, { 0, 1, 2, 3 } }; /* the corners there is sea at */
    uint32_t x = on.cell_x + (uint32_t)(on.along_x ? ahead - (on.back ? -1 : 0) : row), z = on.cell_z + (uint32_t)(on.along_x ? row : ahead);
    uint32_t what, light = 0, place[4], depths = p[1].z + p[2].z + p[0].z + p[3].z, at, i;
    const uint8_t *c = left[4];
    int half = 0;
    if (on.along_x) z -= (uint32_t)on.back; else { z -= !on.back; x += !on.back; }
    if (on.coast) {
        what = coast(x, z) & 0xE0;
        if (!what) return; /* no sea in this cell */
        half = (what & 0x80) != 0;
        /* which half is written for a row along x, walked forwards; from the other sides it is another one */
        if (on.along_x) what += on.back ? 0x40 : 0; else what = (on.back ? 0xC0 : 0x80) - what;
        if (half) c = left[what >> 5 & 3];
    }
    for (i = 0; i < 4u - (uint32_t)half; i++) light |= p[c[i]].colour;
    if (!light && !(half && c == left[3])) return; /* the last kind the game never skips */
    at = slot(depths);
    place[0] = mem_r32(V + 0x370) & 0xFFFF0000; place[1] = mem_r32(V + 0x374) & 0xFFFF0000;
    for (i = 0; i < 4u - (uint32_t)half; i++) {
        uint32_t uv = p[c[i]].amount | (i < 2 ? place[i] : 0), w = on.next + 4 + i * 12;
        if (i == 2 && (!half || c == left[2])) uv |= p[3].amount << 16;
        mem_w32(w, p[c[i]].colour | (i ? 0 : half ? 0x36000000 : 0x3E000000)); mem_w32(w + 4, p[c[i]].xy); mem_w32(w + 8, uv);
    }
    hang(at, half ? 9 : 12);
}

/* Is a cell off the screen? The packed places are taken as they are, all at once. */
static int off(const Corner *p)
{
    uint32_t less = (p[0].xy & p[1].xy) & p[2].xy & p[3].xy, more = ~((p[0].xy - EDGES) | (p[1].xy - EDGES) | (p[2].xy - EDGES) | (p[3].xy - EDGES)), k = less | more;
    return ((k | k << 16) & 0x80000000u) != 0;
}

/* The grid, corner by corner and cell by cell. */
#define WALK static inline __attribute__((always_inline)) void
WALK walk(Corner (*corner)(int32_t, int32_t), void (*cell)(const Corner *, int32_t, int32_t), int sea)
{
    int32_t step = on.back ? -1 : 1, row = on.back ? 48 : 0, start = on.back ? 48 : 0, n;
    for (n = 0; n < 25; n++, row += step) {
        uint32_t pair = on.wedge + (uint32_t)(on.back ? n + 1 : n) * 2;
        int32_t column = mem_r8(pair + (uint32_t)on.back), end = mem_r8(pair + 1 - (uint32_t)on.back);
        Corner p[4];
        int shown = 0;
        if (!sea) { column >>= 2; end >>= 2; }
        if ((column - start) * step < 0) {
            if (on.back ? start <= 25 : start >= 23) { start -= step; mem_w16(MADE + (uint32_t)start * 4, 0); }
            column = start;
        }
#define NEAR(c) (mem_r16(MADE + (uint32_t)(c) * 4) ? kept((uint32_t)(c)) : keep((uint32_t)(c), corner(c, row)))
#define FAR_ONE(c) keep((uint32_t)(c), corner(c, row + step))
        p[0] = NEAR(column); p[1] = FAR_ONE(column);
        if (sea) { mem_w16(V + 0x370, p[0].amount); mem_w16(V + 0x374, p[1].amount); }
        while ((end - column) * step > 0) {
            column += step;
            p[2] = NEAR(column); p[3] = FAR_ONE(column);
            if (sea) { mem_w16(V + 0x378, p[2].amount); mem_w32(V + 0x390, p[0].xy); mem_w32(V + 0x394, p[3].colour); mem_w16(V + 0x37A, p[3].amount); }
            else { mem_w32(V + 0x384, p[0].xy); mem_w32(V + 0x388, p[3].colour); mem_w32(V + 0x38C, (p[3].amount & 0xFF) * 0x010101); }
            if (off(p)) { if (shown) break; start = column; }
            else { cell(p, column, row); shown = 1; }
            p[0] = p[2]; p[1] = p[3];
            if (sea) { mem_w16(V + 0x370, p[0].amount); mem_w16(V + 0x374, p[1].amount); }
        }
    }
}

/* What both begin with: which way to walk, where the camera is in the grid, no corner made yet. */
static void begin(uint32_t state, uint32_t block, uint32_t middle_x, uint32_t middle_z, int cell)
{
    uint32_t place = mem_r32(block + 12), turn = mem_r32(mem_r32(block) + 16) + 0x200, x = mem_r32(place + 0x14) - middle_x, z = mem_r32(place + 0x1C) - middle_z, c;
    on.state = state; on.next = mem_r32(state + 8);
    on.back = turn >> 11 & 1; on.along_x = !(turn >> 10 & 1);
    on.cell_x = x >> cell; on.cell_z = z >> cell;
    c = (1u << cell) - 1;
    on.from_x = (int32_t)(-(24u << cell) - (x & c)) >> 2; on.from_z = (int32_t)(-(24u << cell) - (z & c)) >> 2;
    gte_write(32 + 29, 0x555); gte_write(32 + 30, 0x400);
    gte_write(32 + 5, 0); gte_write(32 + 6, 0); gte_write(32 + 7, 0);
    for (c = 0; c <= 0xC0; c += 4) mem_w32(AMOUNT + c, 0);
    mem_w32(V, R[SP] - 0x40);
}

/* The short way (docs/09, "The land and the sea"): a platform whose second processor makes the corners, looks at the cells
 * and draws them by itself gets only what is in `Surface`. Three differences with the above, all meant: every cell
 * in the wedge is looked at, where the game stops a row at the first one off the screen; places on the screen are
 * not cut to whole pixels; and far away the land's cells are really mixed with what is behind. 0: not done. */
static int hand_over(int sea)
{
    static Surface o;
    Scene *s;
    int32_t k, c;
    if (!object_hooks.surface || native_check) return 0;
    s = scene_now(on.state + 0x20, EDGES);
    if (!s) return 0;
    o.sea = sea; o.along_x = on.along_x; o.back = on.back;
    o.from_x = on.from_x; o.from_z = on.from_z; o.up = on.up; o.cell_x = on.cell_x; o.cell_z = on.cell_z;
    o.map = sea ? on.waves : on.map; o.patterns = on.patterns; o.waves = on.waves2; o.mix = on.mix; o.screen = EDGES;
    for (k = 0; k < SURFACE_LINES - 1; k++) {
        uint32_t pair = on.wedge + (uint32_t)(on.back + k) * 2;
        o.row[k][0] = (uint8_t)(mem_r8(pair) >> (sea ? 0 : 2)); o.row[k][1] = (uint8_t)(mem_r8(pair + 1) >> (sea ? 0 : 2));
    }
    if (sea) for (k = 0; k < SURFACE_LINES; k++) { /* what the coast says, line by line, for the corners wanted */
        int32_t from = o.row[k < SURFACE_LINES - 1 ? k : k - 1][0], to = o.row[k < SURFACE_LINES - 1 ? k : k - 1][1], row = on.back ? 48 - k : k;
        uint32_t here = on.coast + ((uint32_t)row + (on.along_x ? on.cell_z : on.cell_x)) % 256 * (on.along_x ? 256 : 1), other = on.along_x ? on.cell_x : on.cell_z;
        if (k) { if (o.row[k - 1][0] < from) from = o.row[k - 1][0]; if (o.row[k - 1][1] > to) to = o.row[k - 1][1]; }
        if (on.along_x && here - on.coast == 255 * 256) here = on.coast; /* the map's last row is not used */
        for (c = from; c <= to; c++) {
            uint32_t i = (other + (uint32_t)c) & 0xFF, b;
            if (!on.coast) { o.coast[k][c] = 16 | 1 << 5; continue; }
            b = mem_r8(here + (on.along_x ? i : i == 255 ? 0 : i * 256));
            if (b & 0x80) b = (b & 31) | 0x80 | ((on.along_x ? b + (on.back ? 0x40 : 0) : (on.back ? 0xC0 : 0x80) - (b & 0xE0)) & 0x60);
            else if (b & 0x60) b = (b & 31) | 1 << 5;
            o.coast[k][c] = (uint8_t)b;
        }
    }
    return object_hooks.surface(s, &o);
}

int draw_land(void)
{
    uint32_t block = R[A1];
    begin(R[A0], block, 0x39000, 0x38000, 12);
    on.up = (int32_t)(0 - mem_r32(mem_r32(block + 12) + 0x18)) >> 3;
    on.map = mem_r32(block + 0xB8); on.patterns = mem_r32(block + 0xB4);
    on.wedge = 0x8005D2E8;
    gte_write(32 + 21, 0); gte_write(32 + 22, 0); gte_write(32 + 23, 0);
    mem_w32(V + 0x370, on.patterns); mem_w32(V + 0x374, on.along_x ? 0x80043C24 : 0x80043BE4);
    mem_w32(V + 0x378, R[RA]); mem_w32(V + 0x37C, on.back ? 0x800439E8 : 0x80043750); mem_w32(V + 0x380, EDGES);
    if (!hand_over(0)) walk(land_corner, land_cell, 0);
    mem_w32(on.state + 8, on.next);
    SPARE(COMPILED | NO_V0);
    return 1;
}

int draw_sea(void)
{
    uint32_t block = R[A2], when = R[A0] % 0xE0, texture = mem_r32(block + 0xB4), wave = block + 0xB8 + (when >> 3) * 4;
    begin(R[A1], block, 0x6400, 0x6000, 10);
    on.up = (int32_t)(mem_r32(block + 0x9C) - mem_r32(mem_r32(block + 12) + 0x18)) >> 3;
    on.waves = mem_r32(wave); on.waves2 = mem_r32(wave + 4); on.mix = (when & 7) << 9;
    on.coast = mem_r32(block + 0xAC); on.patterns = texture; on.place = mem_r32(texture + 4);
    on.wedge = 0x8005D31C;
    mem_w32(block + 0xA0, when & 7); mem_w32(block + 0xA4, on.waves); mem_w32(block + 0xA8, on.waves2);
    mem_w32(V + 0x370, on.place); mem_w32(V + 0x374, (mem_r32(texture + 8) & 0xFF9FFFFF) | 0x200000); mem_w32(V + 0x378, mem_r32(texture + 12));
    mem_w16(V + 0x37C, on.place); mem_w32(V + 0x380, on.along_x ? 0x800446B0 : 0x80044674);
    mem_w32(V + 0x384, R[RA]); mem_w32(V + 0x388, on.back ? 0x80044464 : 0x800441B8); mem_w32(V + 0x38C, EDGES); mem_w32(V + 0x398, on.mix);
    if (!hand_over(1)) walk(sea_corner, sea_cell, 1);
    mem_w32(on.state + 8, on.next);
    SPARE(COMPILED | NO_V0);
    return 1;
}
