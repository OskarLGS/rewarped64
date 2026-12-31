/* The scenery, drawn by our own code instead of the game's (docs/09-drawing-natively.md).
 *
 * The game has one long hand-written routine that turns a level's scenery into drawing
 * commands, and it is a third of the work inside a level. It walks a list, prepared by the
 * level's makers for every position of the camera, that says which polygons can be seen and
 * in what order. For each one it fetches the corners, projects them with the 3D coprocessor,
 * drops the polygon if it falls outside the screen, chooses its texture, writes the command
 * for the graphics chip and hooks it into the "ordering table", an array of 2,048 linked
 * lists from far to near that the chip then follows.
 *
 * This does the same from the same data and leaves the same commands and the same table in
 * memory, word for word: native_check compares both at every call. It is quicker because it
 * projects each corner once (neighbouring polygons share them; the original projects each
 * 2.4 times) and because it is written for the host and not translated.
 *
 * It knows the five ways of drawing the game sets up: plain, with a ripple (water), dark, lit
 * by two lamps, and glittering water. For anything else, and for an empty list, it answers
 * "not mine" and the translated routine runs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r64.h"

/* A word of a command or of the table: always main memory, so without mem_w32's questions. */
#define PUT(a, v) ram_w32(MEM_AT(a), v)

/* The effects stay out of the main loop, which has to fit in the N64's 16 KB instruction cache. */
#define RARE __attribute__((noinline))

int native_on;
#ifndef R64_SMALL
int native_check;
#endif
static unsigned long n_calls, n_left, n_wrong;

/* Places inside the routine, from its start. The parameters hold pointers to them: that is
 * how the game chooses an effect. The same in every disc, wherever the routine is. */
enum { LINK_SORTED = 0x678, LINK_BACKDROP = 0x6CC, LINK_FREE = 0x740 };
enum { PLAIN, RIPPLE, GLITTER, DARK, LAMPS, EFFECTS };
static const struct { uint32_t setup, tri, quad, tri_color, quad_color; } effects[EFFECTS] = {
    { 0, 0x770, 0x9F4, 0x890, 0xB64 }, /* its setup does nothing */
    { 0xF44, 0xD8C, 0xE50, 0xE18, 0xF00 },
    { 0x212C, 0x19F8, 0x1B0C, 0x1ABC, 0x1C04 },
    { 0xF80, 0x770, 0x9F4, 0x1770, 0x188C },
    { 0xFB0, 0x770, 0x9EC, 0x2020, 0x2098 },
};
enum { PAD = 0x1F800000, SLOTS = 0x800 };
#ifdef R64_FIRST_GAMES
/* The second game has an earlier copy of the same routine (docs/12): the same data, in smaller units; fewer
 * parameters, and other effects. The third game's build knows nothing of it: there SECOND is a plain 0. */
enum { FOG = EFFECTS, TREMBLE, TINT, FLASH, GLOW, SECOND_EFFECTS };
static const struct { uint32_t setup, tri, quad, tri_color, quad_color; } second_effects[SECOND_EFFECTS] = {
    [PLAIN] = { 0, 0x5C4, 0x844, 0x6EC, 0x9BC },
    [RIPPLE] = { 0xB40, 0xC5C, 0xD20, 0xCE8, 0xDD0 },
    [GLITTER] = { 1, 1, 1, 1, 1 }, /* it has none */
    [DARK] = { 0x1EF8, 0x5C4, 0x844, 0x1F28, 0x2044 },
    [LAMPS] = { 0xE14, 0x5C4, 0x83C, 0x1028, 0x10AC },
    [FOG] = { 0x1B40, 0x5C4, 0x844, 0x1B78, 0x1C28 },
    [TREMBLE] = { 0x1D00, 0x1D18, 0x1DEC, 0x1DD0, 0x1ED8 },
    [TINT] = { 0x2B24, 0x5C4, 0x844, 0x2B54, 0x2BA8 },
    [FLASH] = { 0x3B40, 0x5C4, 0x844, 0x3B4C, 0x3C58 },
    [GLOW] = { 0x2C14, 0x5C4, 0x83C, 0x2FEC, 0x3064 }, /* the third game's LAMPS */
};
static int second;
static struct { uint32_t color[3]; int32_t from, amount; } far; /* what FOG, TINT and FLASH take a colour towards; from: how far that starts */
#if defined R64_SMALL && defined R64_SECOND_GAME
#define SECOND 1 /* its own program on the console: no need to ask */
#else
#define SECOND second
#endif
#ifdef R64_SMALL
#define THIRD 0 /* the console's program for the first two games */
#else
#define THIRD (!second)
#endif
#define LISTED(effect) (second ? (effect) != LAMPS && (effect) != FLASH && (effect) != GLOW : (effect) != DARK) /* may it go as a list? */
#else
#define SECOND 0
#define THIRD 1
#define LISTED(effect) ((effect) != DARK) /* no level has it */
#endif
#define TABLE (SECOND ? 0x18 : 0x20) /* the ordering table, in the picture's structure */
#define UNITS (SECOND ? 0 : 2) /* places in the level's data, to the right */
/* How far a polygon is: the third game asks the coprocessor for the average, the second adds the last three corners up. */
#define AVERAGE(sum, n) (SECOND ? (sum) >> 5 : ((sum) * ((n) == 4 ? 0x400u : 0x555u)) >> 15)
enum { GTE_TR = 32 + 5, GTE_FAR = 32 + 21, GTE_ZSF3 = 32 + 29, GTE_ZSF4 = 32 + 30 };
enum { MARK_A = 0x40000, MARK_B = 0x80000 }; /* two bits of a corner, whose meaning depends on the effect */

typedef struct { uint32_t xy, z, tris, quads, verts, colors, info, coords; } Section; /* a piece of scenery: where it is, and its tables */
typedef struct { uint32_t key, xy, color; uint32_t z; } Corner;                         /* a projected corner */
enum { CORNERS = 1024 };
static Corner corners[CORNERS];
static uint32_t stamp; /* the call number, in the upper half of the key: corners of earlier pictures do not count */

static struct { int on; uint32_t time, phase, amount, color, sine; } ripple; /* on: RIPPLE, GLITTER or 0 */
static int32_t darkness;                                                    /* of the marked corners, 0 to 4,096 */
static struct { uint32_t xy; int32_t z; } lamps[2];

/* An address, or any other 32-bit constant, in two consecutive instructions (lui, addiu). */
static uint32_t address_at(uint32_t a) { return (mem_r32(a) << 16) + (uint32_t)(int16_t)mem_r32(a + 4); }

/* A corner of the water moves up and down and back and forth along a sine table; which
 * part of the wave it is in depends on where it stands and on the time. Returns the height
 * of the wave there, before scaling. */
static int32_t move(uint32_t *xy, uint32_t *z)
{
    int32_t t = (int32_t)(*z + ripple.phase + *xy) >> (SECOND ? 4 : 2);
    uint32_t o;
    int up, deep, high;
#ifdef R64_FIRST_GAMES
    if (ripple.on == TREMBLE) { *xy += (uint32_t)mem_r8(PAD + 0x100 + (((*xy >> 16) + ripple.phase + *xy) >> 4 & 15)) << 16; return 0; } /* only up and down, by a table of sixteen */
#endif
    t = (t & 0x20) ? -(int32_t)((uint32_t)t + ripple.time) : (int32_t)((uint32_t)t + ripple.time);
    o = (uint32_t)(t & 31) << 7;
    if (!(t & 16)) {
        deep = (int32_t)(mem_r16(ripple.sine - o + 0x800) << 16) >> ripple.amount;
        high = (int16_t)mem_r16(ripple.sine + o);
    } else {
        deep = -((int32_t)(mem_r16(ripple.sine + o - 0x800) << 16) >> ripple.amount);
        high = (int16_t)mem_r16(ripple.sine - o + 0x1000);
    }
    up = (int32_t)((uint32_t)high << 16) >> ripple.amount;
    if (t & 32) { deep = -deep; up = -up; }
    *xy += (uint32_t)up;
    *z += (uint32_t)deep;
    return high;
}

/* A colour taken towards another: t = 0 leaves it as it is, 4,096 gives the other one. It is
 * the coprocessor's "depth cue" command, with its rounding, and t may go past the end: the
 * original lets it. The other colour has 4 more bits per component. */
static RARE uint32_t blend(uint32_t color, uint32_t r, uint32_t g, uint32_t b, int32_t t)
{
    uint32_t other[3], out = color & 0xFF000000;
    int i;
    other[0] = r; other[1] = g; other[2] = b;
    for (i = 0; i < 3; i++) {
        int32_t c = (int32_t)(color >> (8 * i) & 0xFF);
        c = (c * 65536 + ((int32_t)other[i] - 16 * c) * t) >> 16;
        out |= (uint32_t)(c < 0 ? 0 : c > 255 ? 255 : c) << (8 * i);
    }
    return out;
}

/* Where a corner is: its packed words plus the place of its piece of scenery. */
static uint32_t corner_xy(const Section *s, uint32_t a) { return (((a & 0xFFF0FFF0u) >> UNITS) + s->xy) & 0xFFFEFFFFu; } /* x and y added in one go, carry and all */
static uint32_t corner_z(const Section *s, uint32_t b) { return (uint32_t)(int16_t)(((b & 0xFFF0) >> UNITS) + s->z); }

static const Corner *corner(const Section *s, uint32_t section, uint32_t i)
{
    uint32_t key = stamp | section << 12 | i, a, b, xy, z, color;
    Corner *c = &corners[(i ^ section << 7) & (CORNERS - 1)];
    if (c->key == key) return c;
    a = mem_r32(s->verts - 4 - 4 * i);  /* y, effects, x, colour: 12 + 4 + 12 + 4 bits */
    b = mem_r16(s->verts + 2 * i);      /* z, colour: 12 + 4 bits */
    xy = corner_xy(s, a);
    z = corner_z(s, b);
    color = mem_r32(s->colors + ((b & 15) << 2 | (a >> 6 & 0xC00) | (a << 6 & 0x3C0)));
    if (ripple.on == RIPPLE || (SECOND && ripple.on)) {
        if (a & MARK_A) move(&xy, &z);
        if ((a & MARK_B) && ripple.color) color = ripple.color;
    } else if (ripple.on && (a & (MARK_A | MARK_B)) != MARK_B) { /* glitter: the crest of the wave shines, also in water that stays still */
        uint32_t moved_xy = xy, moved_z = z;
        int32_t high = move(&moved_xy, &moved_z);
        if (a & MARK_A) { xy = moved_xy; z = moved_z; }
        if (!(a & MARK_B)) color = blend(color, ripple.color >> 16 & 0xFF0, ripple.color >> 8 & 0xFF0, ripple.color & 0xFF0, high);
    }
    gte_point(xy, z, &c->xy, &c->z);
    c->key = key;
    c->color = color;
    return c;
}

/* Where a corner is before it is projected, as corner() finds it. */
static void corner_place(const Section *s, uint32_t i, uint32_t *xy, uint32_t *z)
{
    uint32_t a = mem_r32(s->verts - 4 - 4 * i);
    *xy = corner_xy(s, a); *z = corner_z(s, mem_r16(s->verts + 2 * i));
    if (ripple.on && (a & MARK_A)) move(xy, z); /* waves move it (glitter too, see corner) */
}

/* A dark place. Corners with the first mark lose light by an amount that comes and goes with
 * time. If a polygon has none, and its first corner has the second mark, it fades with
 * distance, the near side being the dark one: black up to 150, full colour from 332 on.
 * Returns 0 if that leaves nothing to see. */
static RARE int in_the_dark(const Section *s, const uint32_t *v, Corner *c, unsigned n)
{
    uint32_t marks[4], any = 0;
    unsigned k;
    for (k = 0; k < n; k++) any |= marks[k] = mem_r32(s->verts - 4 - 4 * v[k]);
    if (any & MARK_A) {
        for (k = 0; k < n; k++) if (marks[k] & MARK_A) c[k].color = blend(c[k].color, 0, 0, 0, darkness);
        return 1;
    }
    if (!(marks[0] & MARK_B)) return 1;
    for (any = k = 0; k < n; k++) {
        if (c[k].z <= 150) c[k].color = 0;
        else if (c[k].z <= 332) c[k].color = blend(c[k].color, 0, 0, 0, (int32_t)(332 - c[k].z) << 5);
        any |= c[k].color;
    }
    return any != 0;
}

/* Two lamps in the dark: a corner is as bright as it is near to them. Only the lamps that
 * reach the polygon's first corner count for the rest. The second mark adds some light of its
 * own; the first alone is a corner always lit. Returns 0 if no lamp reaches it and no corner
 * is marked: then the original draws a black patch with no texture. */
static RARE int by_lamplight(const Section *s, const uint32_t *v, Corner *c, unsigned n)
{
    uint32_t marks[4], any = 0;
    int near[2] = { 0, 0 };
    unsigned k, l;
    for (k = 0; k < n; k++) any |= marks[k] = mem_r32(s->verts - 4 - 4 * v[k]);
    /* The original keeps the last colour in its work memory on top of a piece of the table of
     * texture sizes, and then reads the table. */
    mem_w32(PAD + (SECOND ? 0xC8 : 0xDC), c[n - 1].color);
    for (k = 0; k < n; k++) {
        uint32_t xy = corner_xy(s, marks[k]);
        int32_t z = (int32_t)corner_z(s, mem_r16(s->verts + 2 * v[k])), light = 0;
        for (l = 0; l < 2; l++) {
            uint32_t d = xy - lamps[l].xy; /* again both in one go */
            int32_t far = abs(z - lamps[l].z) + abs((int32_t)d >> 16) + abs((int16_t)d);
            if (!k) near[l] = far <= (SECOND ? 5600 : 2100);
            if (near[l] && far < (SECOND ? 4800 : 1300)) light += (SECOND ? 4800 : 1300) - far;
        }
        if (!k && !near[0] && !near[1] && !(any & (MARK_A | MARK_B))) return 0;
        if (!SECOND) light *= 4;
        if (marks[k] & MARK_B) light += 0x4CB;
        else if (marks[k] & MARK_A) continue;
        if (!light) c[k].color = 0;
        else if (light < 0x1000) c[k].color = blend(c[k].color, 0, 0, 0, 0x1000 - light);
    }
    return 1;
}

#ifdef R64_FIRST_GAMES
/* Black up to 600, the corner's own colour from there plus reach on. Returns 0 if nothing is left to see. */
static int near_is_black(Corner *c, unsigned n, int32_t reach)
{
    uint32_t any = 0;
    unsigned k;
    for (k = 0; k < n; k++) {
        int32_t d = (int32_t)c[k].z - 600;
        if (d <= 0) c[k].color = 0;
        else if (d <= reach) c[k].color = blend(c[k].color, far.color[0], far.color[1], far.color[2], (reach - d) << 5);
        any |= c[k].color;
    }
    return any != 0;
}

/* How much light a lamp gives there, by the three distances added up. */
static int32_t lamp_reaches(int l, uint32_t xy, int32_t z)
{
    uint32_t d = xy - lamps[l].xy;
    int32_t light = 4896 - abs(z - lamps[l].z);
    if (light < 0 || (light -= abs((int32_t)d >> 16)) < 0) return 0;
    light -= 800 + abs((int16_t)d);
    return light < 0 ? 0 : light;
}

/* The second game's two lamps give their own colour, in a place with another. Done with the coprocessor's own
 * commands: a corner with only the first mark takes the last colour that came out of it, whichever that was. */
static void second_lamps(const Section *s, const uint32_t *marks, const uint32_t *v, Corner *c, unsigned n)
{
    unsigned k;
    int i;
    for (k = 0; k < n; k++) {
        uint32_t color = c[k].color, at = 0;
        int32_t dark;
        mem_w32(PAD + 0xC8, color);
        if (marks[k] & MARK_B) at = 0x1FC;
        else if (!(marks[k] & MARK_A)) {
            uint32_t xy = corner_xy(s, marks[k]);
            int32_t z = (int32_t)corner_z(s, mem_r16(s->verts + 2 * v[k])), light = lamp_reaches(0, xy, z) + lamp_reaches(1, xy, z);
            dark = 0x1000 - light;
            if (light && dark > 0) {
                for (i = 0; i < 3; i++) gte_write(GTE_FAR + i, mem_r32(PAD + 0x1F0 + 4 * (uint32_t)i));
                gte_write(6, mem_r32(PAD + 0x90));
                gte_write(8, (uint32_t)dark);
                gte_command(0x4A780010);
            } else for (i = 0; i < 3; i++) gte_write(9 + i, mem_r32(PAD + (light ? 0x208 : 0x1F0) + 4 * (uint32_t)i));
            gte_write(8, 0);
            gte_write(6, color);
            gte_command(0x4A680029);
        }
        if (at) {
            for (i = 0; i < 3; i++) gte_write(GTE_FAR + i, mem_r32(PAD + at + 4 * (uint32_t)i));
            gte_write(8, mem_r32(PAD + 0x214));
            gte_write(6, color);
            gte_command(0x4A780010);
        }
        c[k].color = gte_read(22);
    }
}

/* What the second game's effects do to the colours. 0: nothing left to see; 2: a black patch without texture. */
static RARE int second_shades(int effect, const Section *s, const uint32_t *v, Corner *c, unsigned n)
{
    uint32_t marks[4], any = 0, all = ~0u;
    unsigned k;
    int faded = 0;
    if (effect <= RIPPLE) return 1;
    if (effect == GLOW) return by_lamplight(s, v, c, n) ? 1 : 2;
    for (k = 0; k < n; k++) { marks[k] = mem_r32(s->verts - 4 - 4 * v[k]); any |= marks[k]; all &= marks[k]; }
    switch (effect) {
    case DARK: /* the third game's, with the marks changed over */
        if (!(any & MARK_B)) return !(marks[0] & MARK_A) || near_is_black(c, n, 728);
        for (k = 0; k < n; k++) if (marks[k] & MARK_B) c[k].color = blend(c[k].color, 0, 0, 0, darkness);
        return 1;
    case TREMBLE: return !(all & MARK_B) || near_is_black(c, n, 928);
    case LAMPS: second_lamps(s, marks, v, c, n); return 1;
    case FOG:
        for (any = k = 0; k < n; k++) {
            int32_t d = (int32_t)c[k].z - far.from;
            if ((faded = d >= 0)) c[k].color = blend(c[k].color, far.color[0], far.color[1], far.color[2], (int16_t)((uint32_t)d << (far.amount & 31)));
            any |= c[k].color;
        }
        return faded && !any ? 2 : 1;
    case TINT:
        for (k = 0; k < n; k++) if (marks[k] & MARK_B) c[k].color = blend(c[k].color, far.color[0], far.color[1], far.color[2], (int16_t)far.amount);
        return 1;
    default: /* FLASH: towards white, or a grey */
        for (k = 0; k < n; k++) { uint32_t to = marks[k] & MARK_A ? 0xFF0 : 0x200; c[k].color = blend(c[k].color, to, to, to, (int16_t)far.amount); }
        return 1;
    }
}

/* Its set_up. The colours of the parameters are 24 bits, red at the top. */
static RARE void second_set_up(int effect, uint32_t start, uint32_t par, uint32_t time)
{
    uint32_t i, a, color = mem_r32(par + 0xA8);
    ripple.on = effect == RIPPLE || effect == TREMBLE ? effect : 0;
    ripple.color = 0;
    if (effect == RIPPLE) {
        mem_w32(PAD + 0xCC, ripple.phase = mem_r32(PAD + 0xC0) + mem_r32(PAD + 0xC8));
        mem_w32(PAD + 0x1A8, ripple.color = color & 0xFFFFFF);
        mem_w32(PAD + 0xF0, i = mem_r32(par + 0x30));
        mem_w32(PAD + 0x60, a = mem_r32(par + 0x34));
        ripple.amount = a & 31;
        ripple.time = (uint32_t)((int32_t)time >> (i & 31));
        ripple.sine = address_at(start + 0xB8C);
    }
    if (effect == TREMBLE) mem_w32(PAD + 0xCC, ripple.phase = mem_r32(PAD + 0xC0) + mem_r32(PAD + 0xC4));
    if (effect == DARK) {
        darkness = (int32_t)(time << 7 & 0xFFF);
        if (darkness > 0x800) darkness = 0x1000 - darkness;
        mem_w32(PAD + 0x84, (uint32_t)darkness);
    }
    if (effect == FOG) {
        color = mem_r32(par + 0x9C);
        mem_w32(PAD + 8, (uint32_t)(far.amount = (int32_t)mem_r32(par + 0xA0)));
        mem_w32(PAD + 0x10, (uint32_t)(far.from = (int32_t)mem_r32(par + 0xA4)));
    }
    if (effect == TINT) mem_w32(PAD + 0x214, (uint32_t)(far.amount = (int32_t)mem_r32(par + 0xAC)));
    if (effect == FLASH) mem_w32(PAD + 0x90, (uint32_t)(far.amount = (int32_t)mem_r32(par + 0x3C)));
    if (effect == FOG || effect == TINT || effect == DARK || effect == GLOW) for (i = 0; i < 3; i++) gte_write(GTE_FAR + (int)i, effect == DARK || effect == GLOW ? 0 : color >> (16 - 8 * i) & 0xFF0);
    for (i = 0; i < 3; i++) far.color[i] = gte_read(GTE_FAR + (int)i);
    if (effect == LAMPS) {
        a = mem_r32(par + 0x38);
        for (i = 0; i < 3; i++) { mem_w32(PAD + 0x1F0 + 4 * i, a >> (16 - 8 * i) & 0xFF0); mem_w32(PAD + 0x1FC + 4 * i, color >> (16 - 8 * i) & 0xFF0); }
        mem_w32(PAD + 0x90, a = mem_r32(par + 0x3C));
        for (i = 0; i < 3; i++) mem_w32(PAD + 0x208 + 4 * i, a << 4 >> 8 * i & 0xFF0);
        mem_w32(PAD + 0x214, mem_r32(par + 0xAC));
    }
    if (effect == LAMPS || effect == GLOW) for (i = 0; i < 2; i++) {
        mem_w32(PAD + 0x7C + 12 * i, lamps[i].xy = mem_r32(par + 0x40 + 8 * i));
        mem_w32(PAD + 0x80 + 12 * i, a = mem_r32(par + 0x44 + 8 * i));
        lamps[i].z = (int32_t)a;
    }
}
#endif

/* What each effect gets ready once per picture, left also where the original leaves it: the
 * scratchpad and the coprocessor's far colour. */
static RARE void set_up(int effect, uint32_t start, uint32_t par, uint32_t time)
{
    uint32_t i, a;
    ripple.on = effect == RIPPLE || effect == GLITTER ? effect : 0;
    if (ripple.on) {
        int32_t x = (int32_t)mem_r32(PAD + 0xC0), z = (int32_t)mem_r32(PAD + 0xC8);
        ripple.phase = effect == RIPPLE ? (uint32_t)(x >> 2) + (uint32_t)(z >> 2) : (uint32_t)((int32_t)((uint32_t)x + (uint32_t)z) >> 2);
        mem_w32(PAD + 0xCC, ripple.phase);
        ripple.color = mem_r32(par + 0x360);
        if (effect == RIPPLE) mem_w32(PAD + 0x1A8, ripple.color &= 0xFFFFFF);
        mem_w32(PAD + 0xF0, i = mem_r32(par + 0x40));
        mem_w32(PAD + 0x60, ripple.amount = mem_r32(par + 0x44));
        ripple.amount &= 31;
        ripple.time = (uint32_t)((int32_t)time >> (i & 31));
        ripple.sine = address_at(start + 0xCBC);
    }
    if (effect >= GLITTER) for (i = 0; i < 3; i++) gte_write(GTE_FAR + (int)i, effect == GLITTER ? ripple.color >> (16 - 8 * i) & 0xFF0 : 0);
    if (effect == DARK) {
        darkness = (int32_t)(time << 7 & 0xFFF);
        if (darkness > 0x800) darkness = 0x1000 - darkness;
        mem_w32(PAD + 0x84, (uint32_t)darkness);
    }
    if (effect == LAMPS) for (i = 0; i < 2; i++) {
        a = mem_r32(par + 0x50 + 8 * i);
        lamps[i].xy = ((uint32_t)((int32_t)a >> 2) & 0xFFFF3FFF) | (a & 0x8000 ? 0xC000 : 0); /* both halves divided by four */
        lamps[i].z = (int32_t)mem_r32(par + 0x54 + 8 * i) >> 2;
        mem_w32(PAD + 0x7C + 12 * i, lamps[i].xy);
        mem_w32(PAD + 0x80 + 12 * i, (uint32_t)lamps[i].z);
    }
}

/* Where a polygon's texture is, for how far it is: its place in the table of texture coordinates. e: the entry of one that changes. */
static uint32_t shown(const Section *s, uint32_t e, uint32_t depth, uint32_t detail, uint32_t time)
{
    uint32_t i;
    if (!(e >> 31)) { /* animated: which picture of the series is on now */
        i = (e + (((time >> (e >> 26 & 31)) + (e >> 19)) & (e >> 12 & 0x7F))) & 0x7FF;
        if (!(e & 0x800)) return s->coords + 12 * i - 12;
        e = mem_r32(s->info + 4 * i);
    }
    /* four sizes of the same texture, the smaller ones for farther away */
    i = (e & 0x7FF) + ((e >> (mem_r8(PAD + 0xD0 + (depth >> (detail & 31))) & 31)) & 3);
    return s->coords + 12 * i - 12;
}
static inline uint32_t texture(const Section *s, uint32_t tex, uint32_t depth, uint32_t detail, uint32_t time)
{
    return tex & 0x800 ? shown(s, mem_r32(s->info + 4 * (tex & 0x7FF)), depth, detail, time) : s->coords + 12 * (tex & 0x7FF) - 12;
}

/* From here to draw: the scenery for a platform that does the geometry itself (see Scene in r64.h).
 *
 * The same few hundred polygons are seen picture after picture: 1 to 4 in each are new. So what can be
 * known of a polygon without knowing where the camera is gets worked out once, into a record. What is
 * left for each picture: how far its middle is, which decides its place in the table and the size of its
 * texture. Polygons that change by themselves (water, textures in motion) get a record for the occasion. */
enum { FIXED, SIZES, SERIES, MOVING, WAVED /* the second game's: in the water (waved) */ }; /* kinds: one record for ever; one per size of the texture; one per picture of an animated texture, as if they were sizes (THIRD); one for the occasion */
typedef struct {        /* two lines of the N64's data cache: finding a polygon again and placing it reads nothing else */
    uint32_t key;       /* which piece of scenery, texture size, shape and number */
    uint32_t info;      /* SIZES, SERIES: the texture's entry; FIXED: what make answered */
    uint32_t used;      /* the last picture it was in, or a few more (AHEAD): then it need not be written in each; of the record of one size, see last_seen */
    uint8_t kind, size; /* size: the one it had the last time, from 1; 0: none yet. SERIES: which picture of the series */
    uint16_t sub;       /* the record to draw: its own, or that size's. Of a record of one size: the polygon it belongs to */
    uint16_t x, y, z;   /* the sums of its corners' places, divided by 4 (STEP): each is a multiple of 4, from 0 to 0x3FFC */
    uint16_t reach;     /* how far from their middle the farthest of them is, x, y and z added up, times the number of corners. 0xFFFF: too much to say */
    uint32_t what;      /* of the record to draw: what make answered */
    uint8_t waves : 1,  /* some corner moves with them (THIRD) */
        own : 3,        /* SIZES: the size of the texture that its own record is dressed for, from 1; 0: for none, it only keeps the corners */
        marks : 4;      /* ANY_A... */
    uint8_t left;       /* SIZES, own 0: the picture in which its own record was no longer drawn, the low 8 bits: those before may still be reading it */
#ifdef R64_FIRST_GAMES
    uint16_t top;       /* the second game's: the highest of its corners' numbers, of 12 bits, sign aside (its x, y and z may be below 0) */
#endif
} __attribute__((aligned(16))) Known;
static Known known[SCENE_KEPT];
static struct { uint32_t tables[6], loads, name, used; } pieces[16];
enum { AHEAD = 8 };
static uint32_t picture = 2, names; /* pictures: the last two may still be waiting to be drawn */
static Scene *scenes;
static int scenes_in, scenes_out;
static uint32_t passing;            /* the next record for one picture */
static int effect_now;              /* THIRD: the effect of the picture at hand, whose corners the platform moves and lights */
static SceneEffect scene_effects[3] __attribute__((aligned(16)));
#ifdef R64_FIRST_GAMES
/* The second game's effects that change colours by how far a corner is or by the time. Most polygons keep theirs in
 * most pictures, and with them their record; the others get one for the occasion, with the colours worked out here. */
enum { ANY_A = 1, ANY_B = 2, ALL_B = 4, FIRST_A = 8 };
static int shading, unseen; /* the effect, if it is one of those; the last record made has nothing left to see */
static Corner shade[4];     /* the corners of the polygon at hand: how far */
static int shaded(unsigned marks, uint32_t n)
{
    uint32_t k, nearest = ~0u, farthest = 0;
    for (k = 0; k < n; k++) { if (shade[k].z < nearest) nearest = shade[k].z; if (shade[k].z > farthest) farthest = shade[k].z; }
    switch (shading) {
    case DARK: return marks & ANY_B || (marks & FIRST_A && nearest <= 600 + 728);
    case TREMBLE: return marks & ALL_B && nearest <= 600 + 928;
    case FOG: return (int32_t)farthest >= far.from;
    default: return marks & ANY_B; /* TINT */
    }
}
/* The same known beforehand, from how near and how far any of its corners may be: does the effect leave it as it is? */
static inline int untouched(unsigned marks, int32_t nearest, int32_t farthest)
{
    if (!shading) return 1;
    if (shading == FOG) return farthest < far.from;
    if (shading == TREMBLE) return !(marks & ALL_B) || nearest > 600 + 928;
    return !(marks & ANY_B) && (shading != DARK || !(marks & FIRST_A) || nearest > 600 + 728);
}
#endif

/* Found by its table, not by turn: the game has two tables and now and then fills one that it never draws
 * (entering a level). By turn, every list after that one would have waited for the wrong table. */
Scene *scene_at(uint32_t addr)
{
    int i;
    for (i = scenes_in - 1; i >= scenes_out; i--) if (addr - scenes[i % 3].table < 4 * SLOTS) { scenes_out = i; return &scenes[i % 3]; }
    return 0;
}
void scene_done(void) { scenes_out++; }
/* After a snapshot is loaded: no polygon is known, and a list on its way is dropped (one picture without its scenery). */
void scene_forget(void) { memset(known, 0, sizeof known); memset(pieces, 0, sizeof pieces); scenes_out = scenes_in; }
/* A new list, empty. */
static Scene *begin(uint32_t table, uint32_t screen)
{
    Scene *sc;
    int i;
    if (!scenes) {
        scenes = calloc(3, sizeof *scenes);
        if (!scenes) fatal("no memory for the scenery's lists");
        for (i = 0; i < 3; i++) if (!(scenes[i].items = lasting(SCENE_MAX * 4))) fatal("no memory for the scenery's lists");
    }
    if (scenes_in - scenes_out == 2) { scenes_out++; if (scene_hooks.dropped) scene_hooks.dropped(); } /* never drawn: the game changed its mind */
    sc = &scenes[scenes_in++ % 3];
    picture++;
    sc->table = table & (RAM_SIZE - 1);
    sc->screen = screen;
    sc->first = sc->end = SCENE_MAX;
    sc->begun = sc->objects = sc->faces = 0;
    sc->slot = -1;
    sc->turn = picture;
    sc->effect = 0;
#ifdef R64_FIRST_GAMES
    sc->centred = 0;
#endif
    sc->since = object_given;
    return sc;
}
/* For the objects. Where there is no scenery, or it goes as commands, they start the list themselves:
 * the scenery, when there is any, always comes before them. */
Scene *scene_now(uint32_t table, uint32_t screen)
{
    Scene *s = scenes_in > scenes_out ? &scenes[(scenes_in - 1) % 3] : 0;
    if (s && !s->begun && s->table == (table & (RAM_SIZE - 1))) return s;
    return scene_hooks.make ? begin(table, screen) : 0;
}
uint32_t scene_since(void) { return scenes_in > scenes_out ? scenes[scenes_out % 3].since : object_given; }

/* A name for a piece of scenery that lasts while its tables are the same and nothing is loaded over them. */
static uint32_t name_of(const Section *s)
{
    const uint32_t *t = &s->tris;
    uint32_t loads = (uint32_t)effect_now; /* the records are not the same */
    int i, old = 0;
#ifdef R64_FIRST_GAMES
    if (second && ripple.on) loads = ripple.color << 4 | (uint32_t)ripple.on;
#endif
    for (i = 0; i < 6; i++) loads = loads * 31 + cd_loaded[t[i] >> 16 & 31] + cd_loaded[(t[i] + 0x3FFF) >> 16 & 31];
    for (i = 0; i < 16; i++) {
        if (pieces[i].name && pieces[i].loads == loads && !memcmp(pieces[i].tables, t, sizeof pieces[i].tables)) { pieces[i].used = picture; return pieces[i].name; }
        if (pieces[i].used < pieces[old].used) old = i;
    }
    memcpy(pieces[old].tables, t, sizeof pieces[old].tables);
    pieces[old].loads = loads;
    pieces[old].used = picture;
    return pieces[old].name = ++names;
}

/* A polygon of the list: its corners' numbers and its texture's. */
static uint32_t take_apart(const Section *s, uint32_t shape, uint32_t i, uint32_t *v)
{
    uint32_t p, q;
    if (shape == 0) { p = mem_r32(s->tris - 4 - 4 * i); q = mem_r16(s->tris + 2 * i); }
    else { p = mem_r32(s->quads + 8 * i); q = mem_r32(s->quads + 8 * i + 4); }
    v[0] = p >> 20; v[1] = p >> 8 & 0xFFF;
    if (shape == 0) v[2] = q >> 4;
    else { v[2] = q >> 20; v[3] = q >> 8 & 0xFFF; }
    if (shape == 2) { v[0] = v[1]; v[1] = v[2]; v[2] = v[3]; } /* the second half of a four-sided one */
    return (p << 4 | (q & 15)) & 0xFFF;
}

/* Its command but for the places: as draw writes it, with the texture coordinates at t (0: no texture). */
static void dress(uint32_t *w, const uint32_t *colors, uint32_t t, uint32_t shape)
{
    uint32_t n = shape == 3 ? 4 : 3, k, uv[4];
    if (!t) {
        for (k = 0; k < n; k++) { *w++ = colors[k]; *w++ = 0; }
        w[-2 * (int)n] |= n == 4 ? 0x38000000u : 0x30000000u;
        return;
    }
    uv[0] = mem_r32(t); uv[1] = mem_r32(t + 4); uv[2] = mem_r32(t + 8); uv[3] = uv[2] >> 16;
    if (shape == 2) {
        uv[0] = (uv[0] & 0xFFFF0000u) | (uv[1] & 0xFFFF);
        uv[1] = (uv[1] & 0xFFFF0000u) | (uv[2] & 0xFFFF);
        uv[2] = uv[3];
    }
    for (k = 0; k < n; k++) { w[3 * k] = colors[k]; w[3 * k + 1] = 0; w[3 * k + 2] = uv[k]; }
    w[0] |= (n == 4 ? 0x3C000000u : 0x34000000u) | ((uv[1] & 0x600000) == 0x600000 ? 0 : 0x02000000u);
}

/* Writes a polygon's record. moving: with the water where it is now; below 0, the second game's, where it is when still, with
 * the corners' two marks in the low bits of z, for waved. Returns what make does. */
static RARE uint32_t record(SceneRecord *out, const Section *s, uint32_t shape, const uint32_t *v, uint32_t t, int moving)
{
    uint32_t words[12], colors[4], n = shape == 3 ? 4 : 3, k, xy, z;
    SceneRecord r;
    memset(&r, 0, sizeof r);
    r.quad = n == 4;
    for (k = 0; k < 4; k++) {
        uint32_t c = v[k < n ? k : n - 1], a = mem_r32(s->verts - 4 - 4 * c), b = mem_r16(s->verts + 2 * c), color;
        color = mem_r32(s->colors + ((b & 15) << 2 | (a >> 6 & 0xC00) | (a << 6 & 0x3C0)));
        xy = (a & 0xFFF0FFF0u) >> UNITS; z = (b & 0xFFF0) >> UNITS;
        if (THIRD) {
            if (effect_now) z |= a >> 18 & 3; /* MARK_A, MARK_B */
            if (moving && ripple.on == RIPPLE && (a & MARK_B) && ripple.color) color = ripple.color;
        } else if (SECOND && moving < 0) {
            z |= a >> 18 & 3;
            if ((a & MARK_B) && ripple.color) color = ripple.color;
        } else if (moving && (!SECOND || ripple.on)) { /* the wave depends on the place: there and back */
            if (a & MARK_A) {
                xy = corner_xy(s, a); z = corner_z(s, b);
                move(&xy, &z);
                xy = ((xy & 0xFFFF0000u) - (s->xy & 0xFFFF0000u)) | ((xy - s->xy) & 0xFFFF);
                z -= s->z;
            }
            if ((a & MARK_B) && ripple.color) color = ripple.color;
        }
        r.x[k] = (int16_t)xy; r.y[k] = (int16_t)(xy >> 16); r.z[k] = (int16_t)z;
        colors[k] = color;
    }
#ifdef R64_FIRST_GAMES
    unseen = 0;
    if (shading && moving > 0) {
        for (k = 0; k < n; k++) shade[k].color = colors[k];
        k = (uint32_t)second_shades(shading, s, v, shade, n);
        unseen = !k;
        if (k == 2) t = 0;
        for (k = 0; k < n; k++) colors[k] = shade[k].color;
    }
#endif
    dress(words, colors, t, shape);
    k = scene_hooks.make(&r, words, (int)n);
    if (THIRD && effect_now > RIPPLE && scene_hooks.raw) scene_hooks.raw(&r, k, words, (int)n);
    for (n = 0; n < sizeof r / 8; n++) ((uint64_t __attribute__((may_alias)) *)out)[n] = ((const uint64_t __attribute__((may_alias)) *)&r)[n];
    return k;
}

#ifdef R64_FIRST_GAMES
#define MOVES (waving || shading)
#define SECOND_ROOM 96 /* it looks past the end of the table of sizes for what is very far */
#else
#define MOVES waving
#define SECOND_ROOM 32
#endif

/* The place of a polygon among the known ones, or one to write it in. 0 if all it may have are in pictures
 * still being drawn. */
/* When it was last needed. While a polygon keeps the size of its texture, only the polygon's own entry is touched, and that
 * of the size counts as used with it. */
static uint32_t last_seen(const Known *e)
{
    const Known *of = &known[e->sub];
    return (e->key >> 13 & 7) && of->sub == e - known && of->used > e->used ? of->used : e->used;
}
/* Not in its two places: in the next two, or whichever of the four has been out of the picture longest. */
static RARE Known *new_place(Known *e, uint32_t key)
{
    Known *o = &known[(e - known) ^ 2], *old = e;
    uint32_t seen, oldest;
    if (o->key == key) return o;
    if (o[1].key == key) return o + 1;
    oldest = last_seen(e);
    if ((seen = last_seen(e + 1)) < oldest) { oldest = seen; old = e + 1; }
    if (oldest + 2 >= picture) { /* only then: what is in the first two is found sooner */
        if ((seen = last_seen(o)) < oldest) { oldest = seen; old = o; }
        if ((seen = last_seen(o + 1)) < oldest) { oldest = seen; old = o + 1; }
        if (oldest + 2 >= picture) return 0;
    }
    memset(old, 0, sizeof *old);
    return old;
}
/* The same, but only if it is there already. */
static Known *there(uint32_t key)
{
    Known *e = &known[((key * 2654435761u >> 16) * (SCENE_KEPT / 2) >> 16) * 2], *o = &known[(e - known) ^ 2];
    return e->key == key ? e : e[1].key == key ? e + 1 : o->key == key ? o : o[1].key == key ? o + 1 : 0;
}
static inline Known *look_up(uint32_t key)
{
    Known *e = &known[((key * 2654435761u >> 16) * (SCENE_KEPT / 2) >> 16) * 2]; /* with 4,096 the 11 bits at the top; and it can be any multiple of 4 */
    if (e->key == key) return e;
    if (e[1].key == key) return e + 1;
    return new_place(e, key);
}

/* The second game leaves the first corner of four out of the average, and its corners go four times as far. */
#define COUNTED(n) (SECOND ? 3 : (n))
#define STEP (SECOND ? 16 : 4)
/* What the place of a polygon in the table is worked out from: see Known. */
static RARE void measure(Known *e, const Section *s, const uint32_t *v, uint32_t n)
{
    int32_t at[3][4], sum[3] = { 0, 0, 0 }, reach = 0, top = 0, i;
    uint32_t k;
#ifdef R64_FIRST_GAMES
    const int four = n == 4;
#endif
    v += n - COUNTED(n); n = COUNTED(n);
    for (k = 0; k < n; k++) {
        uint32_t a = mem_r32(s->verts - 4 - 4 * v[k]);
        at[0][k] = (int32_t)(a >> 4 & 0xFFF); at[1][k] = (int32_t)(a >> 20); at[2][k] = (int32_t)(mem_r16(s->verts + 2 * v[k]) >> 4 & 0xFFF);
        if (SECOND) for (i = 0; i < 3; i++) at[i][k] = (at[i][k] ^ 0x800) - 0x800; /* times 16 they fill 16 bits: the upper half is what is below 0 */
        for (i = 0; i < 3; i++) { sum[i] += at[i][k]; if (abs(at[i][k]) > top) top = abs(at[i][k]); }
    }
#ifdef R64_FIRST_GAMES
    if (SECOND && four) { /* the corner that does not count: how far it is matters to the fog */
        uint32_t a = mem_r32(s->verts - 4 - 4 * v[-1]);
        int32_t c[3] = { (int32_t)(a >> 4 & 0xFFF), (int32_t)(a >> 20), (int32_t)(mem_r16(s->verts + 2 * v[-1]) >> 4 & 0xFFF) };
        for (i = 0; i < 3; i++) { c[i] = (c[i] ^ 0x800) - 0x800; if (abs(c[i]) > top) top = abs(c[i]); reach += abs(c[i] * 3 - sum[i]) * STEP; }
    }
#endif
    for (k = 0; k < n; k++) {
        int32_t far = 0;
        for (i = 0; i < 3; i++) far += abs(at[i][k] * (int32_t)n - sum[i]) * STEP;
        if (far > reach) reach = far;
    }
    e->x = (uint16_t)sum[0]; e->y = (uint16_t)sum[1]; e->z = (uint16_t)sum[2];
    e->reach = (uint16_t)(reach > 0xFFFF ? 0xFFFF : reach);
#ifdef R64_FIRST_GAMES
    e->top = (uint16_t)top;
#else
    (void)top;
#endif
}

/* The corners of a polygon whose record keeps them, in the scenery's place. */
static inline void kept_corners(const Known *e, const Section *s, uint32_t n, uint32_t *xy, uint32_t *z, const SceneEffect *waves)
{
    const uint64_t __attribute__((may_alias)) *q = (const uint64_t *)(const void *)&scene_hooks.records[e - known];
    union { uint64_t q[3]; int16_t h[12]; } r;
    uint32_t k;
    r.q[0] = q[0]; r.q[1] = q[1]; r.q[2] = q[2];
    for (k = 0; k < n; k++) {
        xy[k] = (((uint32_t)(uint16_t)r.h[4 + k] << 16 | (uint16_t)r.h[k]) + s->xy) & 0xFFFEFFFFu; /* as corner_xy */
        z[k] = (uint32_t)(int16_t)((THIRD ? r.h[8 + k] & ~3 : r.h[8 + k]) + s->z);
        if (THIRD && waves && (r.h[8 + k] & 1)) {
            const int16_t *w = waves->wave[(xy[k] + z[k] + (uint32_t)waves->phase) >> 2 & 63];
            xy[k] += (uint32_t)w[0]; z[k] += (uint32_t)w[1];
        }
    }
}

#ifdef R64_FIRST_GAMES
/* The second game's water. Its polygons change in every picture, but only in where the marked corners are: colours, textures
 * and marks are in a record of its own that is never drawn. So one for the picture is that one with those corners moved, and
 * the game's memory is not looked at. */
static void waved_corners(const Known *e, const Section *s, uint32_t n, uint32_t *xy, uint32_t *z)
{
    const uint64_t __attribute__((may_alias)) *q = (const uint64_t *)(const void *)&scene_hooks.records[e - known];
    union { uint64_t q[3]; int16_t h[12]; } r;
    uint32_t k;
    r.q[0] = q[0]; r.q[1] = q[1]; r.q[2] = q[2];
    for (k = 0; k < n; k++) {
        xy[k] = (((uint32_t)(uint16_t)r.h[4 + k] << 16 | (uint16_t)r.h[k]) + s->xy) & 0xFFFEFFFFu;
        z[k] = (uint32_t)(int16_t)((r.h[8 + k] & ~3) + s->z);
        if (r.h[8 + k] & 1) move(&xy[k], &z[k]);
    }
}
/* xy, z: its corners, as waved_corners left them. */
static void waved(SceneRecord *out, Known *e, const Section *s, uint32_t shape, uint32_t item, const uint32_t *xy, const uint32_t *z, uint32_t depth, uint32_t detail, uint32_t time)
{
    SceneRecord *own = &scene_hooks.records[e - known];
    const uint64_t __attribute__((may_alias)) *q = (const uint64_t *)(const void *)own;
    uint64_t __attribute__((may_alias)) *to = (uint64_t *)(void *)out;
    union { uint64_t q[sizeof(SceneRecord) / 8]; SceneRecord r; } c;
    uint32_t t = e->info ? shown(s, e->info, depth, detail, time) : 0, now = 1 + (e->info ? 1 + (t - s->coords) / 12 : 0), k;
    if (e->reach != now || !scene_hooks.still(e->what)) { /* another texture, or its own has lost its place */
        uint32_t v[4], tex = take_apart(s, shape, item, v);
        if (!e->info && tex) t = s->coords + 12 * tex - 12;
        e->what = record(own, s, shape, v, t, -1);
        e->reach = (uint16_t)now;
    }
    for (k = 0; k < sizeof c / 8; k++) c.q[k] = q[k];
    for (k = 0; k < 4; k++) {
        uint32_t from = shape == 3 || k < 3 ? k : 2;
        if (c.r.z[k] & 1) { c.r.x[k] = (int16_t)(xy[from] - s->xy); c.r.y[k] = (int16_t)((xy[from] >> 16) - (s->xy >> 16)); c.r.z[k] = (int16_t)(z[from] - s->z); }
        else c.r.z[k] &= ~3;
    }
    for (k = 0; k < sizeof c / 8; k++) to[k] = c.q[k];
}
#endif

/* An effect of the third game, for whoever draws the list: the waves as a table, for there are only 64 ways of being in them. */
static RARE const SceneEffect *effect_of(void)
{
    SceneEffect *f = &scene_effects[(scenes_in - 1) % 3];
    int i, most = 0;
    f->kind = effect_now == LAMPS ? SCENE_LAMPS : effect_now == GLITTER ? SCENE_WAVES | SCENE_SHINE : SCENE_WAVES;
    f->phase = (int16_t)ripple.phase;
    if (effect_now == LAMPS) for (i = 0; i < 2; i++) { f->lamp[i][0] = (int16_t)lamps[i].xy; f->lamp[i][1] = (int16_t)(lamps[i].xy >> 16); f->lamp[i][2] = (int16_t)lamps[i].z; f->lamp[i][3] = 0; }
    else for (i = 0; i < 64; i++) {
        uint32_t xy = 0x4000, z = 4 * (uint32_t)i - ripple.phase - 0x4000, z0 = z; /* a place that is there in the wave */
        int32_t high = move(&xy, &z) * 8;
        f->wave[i][0] = (int16_t)(xy - 0x4000); f->wave[i][1] = (int16_t)(z - z0);
        f->wave[i][2] = (int16_t)(effect_now != GLITTER ? 0 : high > 0x7FFF ? 0x7FFF : high < -0x8000 ? -0x8000 : high);
        f->wave[i][3] = 0;
    }
    for (i = 0; i < 4; i++) {
        int c = effect_now == GLITTER && i < 3 ? (int)(ripple.color >> (16 - 8 * i) & 0xFF0) * 8 : i == 3 ? most : 0;
        if (c > most) most = c;
        f->far[i] = f->far[i + 4] = (int16_t)c;
    }
    return f;
}

#define FAR_OFF ((int64_t)1 << 62)
static RARE int hand_over(const Section *sec, uint32_t list, int32_t n, uint32_t table, uint32_t screen, uint32_t detail, uint32_t time, int backdrop)
{
    uint32_t sizes[SECOND_ROOM], names_now[8], slot = SLOTS - 1, i, k;
    int pos = SCENE_MAX, waving = ripple.on != 0, behind = 0;
    int64_t middle[8][2]; /* of each piece of scenery: how far it is, times the corners that count (of three, of four), before the coprocessor's shift. FAR_OFF: not one for the short way */
    uint32_t held = 0;  /* the last texture found in its place: often the next polygon's too */
    int32_t steep;
    Scene *sc;
    uint32_t *items, pic, records_at; uint16_t *slots; int (*still)(uint32_t); /* here, not where they are: other data keeps taking their place in the cache */
#ifdef R64_FIRST_GAMES
    uint32_t slot_before;
    int32_t room[8], centre[8]; /* its middle again, in 32 bits: divided by 16, as its polygons' (STEP) */
#define ROOM (!second || e->top <= room[number])
#define CALM(least, most) (!shading || (calm = untouched(e->marks, (least) / 3, (most) / 3)))
#else
#define ROOM 1
#define CALM(least, most) 1
#endif

    int32_t r31 = (int16_t)gte_read(32 + 3), r32 = (int32_t)gte_read(32 + 3) >> 16, r33 = (int16_t)gte_read(32 + 4), tz = (int32_t)gte_read(32 + 7);

    if (n > (backdrop ? SCENE_MAX / 2 : SCENE_MAX)) return 0;
    sc = begin(table, screen);
    if (THIRD && effect_now) sc->effect = effect_of();
    items = sc->items; slots = sc->slots; pic = picture; records_at = scene_hooks.records_at; still = scene_hooks.still;
    for (i = 0; i < 5; i++) sc->view[i] = (int32_t)gte_read(32 + (int)i);
    sc->view[5] = (int32_t)gte_read(32 + 26); sc->view[6] = (int32_t)gte_read(32 + 24); sc->view[7] = (int32_t)gte_read(32 + 25);
    for (i = 0; i < 8; i++) {
        names_now[i] = 0;
        sc->place[i][0] = (int16_t)sec[i].xy; sc->place[i][1] = (int16_t)(sec[i].xy >> 16); sc->place[i][2] = (int16_t)sec[i].z; sc->place[i][3] = 0;
    }
    for (i = 0; i < (SECOND ? SECOND_ROOM : 32); i++) sizes[i] = mem_r8(PAD + 0xD0 + i) & 31;
    steep = abs(r31) > abs(r32) ? abs(r31) : abs(r32);
    if (abs(r33) > steep) steep = abs(r33);
    for (i = 0; i < 8; i++) { /* corners go from 0 to 0x3FFC: with these nothing goes round, and what x carries into y is cut off again. (Of the second game's, which go four times as far and to both sides, room says to which number that is so) */
        const int16_t *p = sc->place[i];
#ifdef R64_FIRST_GAMES
        int32_t most = abs(p[0]) > abs(p[1]) ? abs(p[0]) : abs(p[1]);
        room[i] = (0x7FFF - (most > abs(p[2]) ? most : abs(p[2]))) >> 4;
#endif
        middle[i][0] = middle[i][1] = FAR_OFF;
        if ((SECOND || (p[0] <= 0x4000 && p[1] <= 0x4000 && p[2] <= 0x4000)) && !(p[1] & 1)) {
            int64_t m = (int64_t)(r31 * p[0]) + r32 * p[1] + r33 * p[2] + ((int64_t)tz << 12);
            middle[i][0] = m * COUNTED(3); middle[i][1] = m * COUNTED(4);
#ifdef R64_FIRST_GAMES
            centre[i] = (int32_t)(middle[i][0] >> 4);
            if (SECOND && (middle[i][0] >> 4 > 0x3FFFFFFF || middle[i][0] >> 4 < -0x3FFFFFFF)) middle[i][0] = middle[i][1] = FAR_OFF;
#endif
        }
    }

    for (; n > 0; n--) { /* from the nearest to the farthest */
        uint32_t item = mem_r16(list + 2 + 2 * (uint32_t)n), number = item >> 13, key, depth, at, v[4], where;
        const Section *s = &sec[number];
        Known *e;
        uint32_t corners_n = (item >> 11 & 3) == 3 ? 4 : 3, xy[4], z[4], moving_tex = 0, was;
        int here = 0; /* are its corners in xy and z? */
#ifdef R64_FIRST_GAMES
        int calm = 0; /* the effect does not reach it, and that is known without its corners' depths */
#endif
        int back = THIRD && backdrop && !(mem_r16(list + 2 * (uint32_t)n) >> 13); /* the first piece of scenery goes behind everything (it looks at the next item's: the original does) */

        if (!names_now[number]) names_now[number] = name_of(s) << 16;
        key = names_now[number] | (item & 0x1FFF);
        e = look_up(key);
        if (!e || e->key != key) { /* new */
            static Known once;
            uint32_t tex = take_apart(s, item >> 11 & 3, item & 0x7FF, v), marks = 0, t = 0;
            if (!e) e = &once;
            for (k = 0; k < corners_n; k++) marks |= mem_r32(s->verts - 4 - 4 * v[k]);
            e->kind = FIXED; e->info = 0;
            if (tex & 0x800) {
                e->info = mem_r32(s->info + 4 * (tex & 0x7FF));
                e->kind = e->info >> 31 ? SIZES : THIRD && e != &once && !(e->info & 0x20800) && names < 2048 ? SERIES : MOVING; /* (of 32 pictures at most, and without sizes) */
            } else if (tex) t = s->coords + 12 * tex - 12;
            if (THIRD) {
                e->waves = waving && (marks & MARK_A);
                if (ripple.on == RIPPLE && ripple.color && (marks & MARK_B)) e->kind = MOVING;
            } else if (waving && (marks & (SECOND && !ripple.color ? MARK_A : MARK_A | MARK_B))) {
#ifdef R64_FIRST_GAMES
                if (second && e != &once && (e->info || !(tex & 0x800))) {
                    e->kind = WAVED; e->reach = 0;
                    record(&scene_hooks.records[e - known], s, item >> 11 & 3, v, 0, -1); /* its corners; the rest when the texture is known */
                } else
#endif
                e->kind = MOVING;
            }
#ifdef R64_FIRST_GAMES
            if (shading) {
                uint32_t all = ~0u;
                for (k = 0; k < corners_n; k++) all &= mem_r32(s->verts - 4 - 4 * v[k]);
                e->marks = (uint8_t)((marks & MARK_A ? ANY_A : 0) | (marks & MARK_B ? ANY_B : 0) | (all & MARK_B ? ALL_B : 0) | (mem_r32(s->verts - 4 - 4 * v[0]) & MARK_A ? FIRST_A : 0));
            }
#endif
            e->key = e == &once ? 0 : key;
            e->size = 0; e->sub = (uint16_t)(e - known); e->own = 0; e->left = (uint8_t)(pic - 128);
            if (e != &once && e->kind != MOVING && e->kind != WAVED) measure(e, s, v, corners_n);
            if (e->kind == FIXED) {
                if (e == &once) e->kind = MOVING; /* no place to keep it */
                else e->what = e->info = record(&scene_hooks.records[e - known], s, item >> 11 & 3, v, t, 0);
            } else if ((e->kind == SIZES && e != &once) || e->kind == SERIES) { /* it keeps the corners, for the depth; dressed for the first size that is wanted (below). A SERIES' is never drawn: each picture has one */
                SceneRecord *r = &scene_hooks.records[e - known];
                for (k = 0; k < 4; k++) {
                    uint32_t c = v[k < corners_n ? k : corners_n - 1], a = mem_r32(s->verts - 4 - 4 * c);
                    r->x[k] = (int16_t)((a & 0xFFF0) >> UNITS); r->y[k] = (int16_t)((a & 0xFFF00000u) >> (16 + UNITS)); r->z[k] = (int16_t)((mem_r16(s->verts + 2 * c) & 0xFFF0) >> UNITS | (THIRD && effect_now ? a >> 18 & 3 : 0));
                }
            }
        }
        was = e->used;
        if (e->size && was + 2 < pic && !e->own) { e->size = 0; e->sub = (uint16_t)(e - known); } /* so long ago that its size's record may have been given away */
        if (was < pic) e->used = pic + AHEAD;

        /* Its place in the table, as the game works it out: from the depths of its corners, so that
         * what the game puts in the table itself (the reflections in water) goes in front or behind
         * as it does there. From its middle instead, one in six went a place or two too far. Only
         * the depth: the whole projection, with its division, only where it matters (below). */
#ifdef R64_FIRST_GAMES
        if (second && e->kind == WAVED) { v[0] = ~0u; waved_corners(e, s, corners_n, xy, z); }
        else
#endif
        if (e->kind != MOVING && e->key) {
            v[0] = ~0u; /* not taken apart */
            if (back && e->kind == FIXED) { depth = 0; goto behind_all; }
            if (!(THIRD && e->waves) && middle[number][corners_n - 3] != FAR_OFF && ROOM) {
                /* The short way: the coprocessor cuts each corner's depth to a whole number and the game adds those up. The sum
                 * of all of them before cutting is one sum instead of four, and more than theirs by 3 at most: nine times
                 * in ten that is the same place. (Nor may any of them be cut for being behind the camera or too far.) */
                int32_t spread = (steep * e->reach >> 12) + 8, counted = (int32_t)COUNTED(corners_n), most, least;
#ifdef R64_FIRST_GAMES
                if (SECOND) most = (centre[number] + r31 * (int16_t)e->x + r32 * (int16_t)e->y + r33 * (int16_t)e->z) >> 8;
                else
#endif
                most = (int32_t)((middle[number][corners_n - 3] + STEP * (int64_t)(r31 * e->x + r32 * e->y + r33 * e->z)) >> 12);
                least = most - counted + 1;
                if (e->reach != 0xFFFF && least > spread && most + spread < 0x30000 && CALM(least - spread, most + spread)) {
                    uint32_t nearest = AVERAGE((uint32_t)least, corners_n);
                    depth = AVERAGE((uint32_t)most, corners_n);
                    if (depth == nearest || ((depth < 0x770 ? 0x770 - depth : 0) >= slot && (e->kind == FIXED || depth >> (detail & 31) == nearest >> (detail & 31)))) goto placed;
                }
            }
            kept_corners(e, s, corners_n, xy, z, sc->effect); /* its corners are in its record: no need to look in the game's memory again */
        } else {
            moving_tex = take_apart(s, item >> 11 & 3, item & 0x7FF, v);
            for (k = 0; k < corners_n; k++) corner_place(s, v[k], &xy[k], &z[k]);
        }
        here = 1;
        for (depth = k = 0; k < corners_n; k++) { /* the depth RTPS gives (SZ3), with the matrix's last row in hand: no division */
            int64_t m3 = tz + (((int64_t)(r31 * (int16_t)xy[k]) + r32 * ((int32_t)xy[k] >> 16) + r33 * (int16_t)z[k]) >> 12);
            depth += m3 < 0 ? 0 : m3 > 0xFFFF ? 0xFFFF : (uint32_t)m3;
#ifdef R64_FIRST_GAMES
            shade[k].z = m3 < 0 ? 0 : m3 > 0xFFFF ? 0xFFFF : (uint32_t)m3;
#endif
        }
#ifdef R64_FIRST_GAMES
        if (second && corners_n == 4) depth -= shade[0].z;
#endif
        depth = AVERAGE(depth, corners_n);
    placed:
        at = depth < 0x770 ? 0x770 - depth : 0;
#ifdef R64_FIRST_GAMES
        slot_before = slot;
#endif
        if (at < slot && !back) { /* the list's order rules: never nearer than the one before. The game leaves out what is off the screen, and that does not count */
            uint32_t all = 15;
            if (!here) kept_corners(e, s, corners_n, xy, z, sc->effect);
            for (k = 0; k < corners_n && all; k++) all &= gte_sides(xy[k], z[k], screen & 0xFFFF, screen >> 16); /* one corner on the screen is enough */
            if (all & 16) { /* too near to tell that way */
                uint32_t some = 0;
                if (v[0] == ~0u) take_apart(s, item >> 11 & 3, item & 0x7FF, v);
                for (all = 0xFFFFFFFF, k = 0; k < corners_n; k++) { const Corner *c = corner(s, number, v[k]); all &= c->xy; some |= c->xy - screen; }
                all = (all | ~some) & 0x80008000u;
            }
            if (all) continue;
            slot = at;
        } /* nearer: off the screen or not, it does not change the order, and what is off the screen is not seen */
    behind_all:

#ifdef R64_FIRST_GAMES
        if (shading && !calm && e->kind != MOVING && shaded(e->marks, corners_n)) goto once_only;
        if (e->kind == WAVED) {
            where = SCENE_KEPT + passing;
            passing = (passing + 1) % SCENE_PASSING;
            waved(&scene_hooks.records[where], e, s, item >> 11 & 3, item & 0x7FF, xy, z, depth, detail, time);
            goto written;
        }
#endif
        if (e->kind == SIZES || e->kind == SERIES) {
            uint32_t info = e->info, size = 1 + (e->kind == SIZES ? info >> sizes[(depth >> (detail & 31)) & (SECOND ? 127 : 31)] & 3 : ((time >> (info >> 26 & 31)) + (info >> 19)) & (info >> 12 & 0x1F));
            if (e->size != size) { /* not the one of the picture before */
                Known *r = 0;
                uint32_t sized;
                if (e->size && known[e->sub].sub == e - known && known[e->sub].used < was) known[e->sub].used = was; /* that one is on its own from here on */
                e->size = 0; e->sub = (uint16_t)(e - known);
                sized = e->kind == SIZES ? key | size << 13 : key | 7 << 13 | (size - 1) << 27; /* (names are below 2048 where there are SERIES) */
                if (e->own) { e->own = 0; e->left = (uint8_t)pic; }
                else if (e->kind == SIZES && e->key && (uint8_t)(pic - e->left) > 3 && !(r = there(sized))) { /* nobody is reading its own record: that one, and the polygon has one place and not two */
                    take_apart(s, item >> 11 & 3, item & 0x7FF, v);
                    e->own = size & 7; e->size = (uint8_t)size;
                    e->what = record(&scene_hooks.records[e - known], s, item >> 11 & 3, v, s->coords + 12 * ((info & 0x7FF) + size - 1) - 12, 0);
                    goto dressed;
                }
                if (!r) r = look_up(sized);
                if (!r) {
#ifdef R64_FIRST_GAMES
                    if (calm) for (k = 0; k < 4; k++) shade[k].z = shading == FOG ? 0 : 0xFFFF; /* any that the effect leaves as it is */
#endif
                    goto once_only;
                }
                if (r->key != sized) {
                    take_apart(s, item >> 11 & 3, item & 0x7FF, v);
                    r->key = sized;
                    r->kind = FIXED;
                    r->info = record(&scene_hooks.records[r - known], s, item >> 11 & 3, v, s->coords + 12 * ((info & 0x7FF) + size - 1) - 12, 0);
                }
                r->used = pic;
                r->sub = (uint16_t)((e->key ? e : r) - known);
                e->size = (uint8_t)size; e->sub = (uint16_t)(r - known); e->what = r->info;
            dressed:;
            }
        }
        if (e->kind == MOVING) {
            uint32_t tex;
        once_only:
            tex = v[0] == ~0u ? take_apart(s, item >> 11 & 3, item & 0x7FF, v) : moving_tex; /* taken apart above already, most likely */
            where = SCENE_KEPT + passing;
            passing = (passing + 1) % SCENE_PASSING;
            record(&scene_hooks.records[where], s, item >> 11 & 3, v, tex ? texture(s, tex, depth, detail, time) : 0, MOVES);
#ifdef R64_FIRST_GAMES
            if (unseen) { slot = slot_before; continue; }
#endif
        } else {
            where = e->sub;
            if (e->what != held && !still(e->what)) { /* its texture has lost its place: again */
                uint32_t size = e->size, tex = take_apart(s, item >> 11 & 3, item & 0x7FF, v), t = tex ? s->coords + 12 * tex - 12 : 0;
                if (size) t = s->coords + 12 * ((mem_r32(s->info + 4 * (tex & 0x7FF)) & 0x7FF) + size - 1) - 12;
                e->what = record(&scene_hooks.records[where], s, item >> 11 & 3, v, t, 0);
                if (!e->own) known[where].info = e->what; /* (in its own is the texture's entry) */
            }
            held = e->what;
        }
        if (THIRD && backdrop && (back || !slot)) { items[behind++] = (records_at + where * (uint32_t)sizeof(SceneRecord)) | number; continue; } /* in the farthest place, which is first in the list: kept at its other end for now */
#ifdef R64_FIRST_GAMES
    written:
#endif
        pos--;
        items[pos] = (records_at + where * (uint32_t)sizeof(SceneRecord)) | number | (slot & 7) << 3 | slot >> 3 << 24;
        slots[pos] = (uint16_t)slot;
    }
    for (k = 0; k < (uint32_t)behind; k++) { items[--pos] = items[k]; slots[pos] = 0; } /* the last one is drawn first */
    sc->first = pos;
    /* the game's own table, empty, for the objects (the game does it itself where there is a backdrop) */
    if (!backdrop) {
        uint8_t *to = MEM_AT(table);
        uint32_t next = (table + 4) & 0xFFFFFF;
        about_to_fill(to, 4 * SLOTS);
        for (i = 0; i < SLOTS; i += 4, to += 16, next += 16) { ram_w32(to, next); ram_w32(to + 4, next + 4); ram_w32(to + 8, next + 8); ram_w32(to + 12, next + 12); }
        ram_w32(to - 4, 0x00FFFFFF);
    }
    return 1;
}

#ifdef R64_FIRST_GAMES
/* The same for the first game (n_first_scenery.c says what its list and its triangles are). Two differences. It
 * turns a corner and then adds where the piece is, already turned; the list wants the piece's place before
 * turning, so that is turned back, once a piece. And it leaves nothing out, so neither does this. */
static uint32_t first_record(SceneRecord *out, const uint32_t *at, uint32_t w0, uint32_t info, uint32_t moves, uint32_t palettes, uint32_t uvs)
{
    uint32_t words[9], last = w0, kind = mem_r32(info) >> 24, k, n;
    SceneRecord r;
    memset(&r, 0, sizeof r);
    for (k = 0; k < 4; k++) {
        uint32_t a = mem_r32(at[k < 3 ? k : 2]), b = mem_r32(at[k < 3 ? k : 2] + 4);
        r.x[k] = (int16_t)(b & 0xFFF8); r.y[k] = (int16_t)(b >> 16 & 0xFFF8);
        r.z[k] = (int16_t)(a >> 24 << 3 | (b & 6) << 10 | (b & 0x70000) >> 3);
        if (k < 3) words[k * (kind & 0x80 ? 3 : 2)] = a & 0xFFFFFF;
    }
    if (kind & 0x80) {
        uint32_t frames = last & 0x1E, t, palette, corner0, shift, base;
        if (frames) info += (((moves >> (last >> 5 & 7)) + (last >> 12 & 31)) & (frames | 1)) * 4;
        t = mem_r32(info + 4);
        palette = mem_r32(palettes + (last >> 15 & 0x1C));
        corner0 = mem_r32(uvs + (t >> 22) * 8);
        shift = t >> 20 & 3;
        base = ((t & 31) << 2 | (palette & 0x80)) << 8 | (t >> 10 & 0xF8) >> shift;
        words[0] |= (kind & 0x60) == 0x60 ? 0x34000000u : 0x36000000u;
        words[2] = ((kind & 15) | (t & 0x1FC0) | (palette >> 4 & 0xFFF0)) << 16 | ((corner0 & 0xFFFF) + base);
        words[5] = (shift << 7 | (palette & 0x1C) | (t >> 18 & 3) | (kind & 0x60)) << 16 | ((corner0 >> 16) + base);
        words[8] = (uint16_t)(mem_r16(uvs + (t >> 22) * 8 + 4) + base);
    } else words[0] |= 0x30000000u;
    k = scene_hooks.make(&r, words, 3);
    for (n = 0; n < sizeof r / 8; n++) ((uint64_t __attribute__((may_alias)) *)out)[n] = ((const uint64_t __attribute__((may_alias)) *)&r)[n];
    return k;
}

/* What the short way needs: see Known. Places are multiples of 8 here, on both sides of 0. */
static RARE void first_measure(Known *e, const SceneRecord *r)
{
    const int16_t *at[3] = { r->x, r->y, r->z };
    int32_t sum[3], reach = 0, i, k;
    for (i = 0; i < 3; i++) sum[i] = (at[i][0] + at[i][1] + at[i][2]) / 8;
    for (k = 0; k < 3; k++) {
        int32_t far = 0;
        for (i = 0; i < 3; i++) far += abs(at[i][k] / 8 * 3 - sum[i]);
        if (far > reach) reach = far;
    }
    e->x = (uint16_t)sum[0]; e->y = (uint16_t)sum[1]; e->z = (uint16_t)sum[2];
    e->reach = (uint16_t)(reach > 0xFFFF ? 0xFFFF : reach);
}

int first_hand_over(uint32_t list, uint32_t n, uint32_t table, uint32_t bias, uint32_t moves, uint32_t uvs, uint32_t *last, uint32_t *lowest)
{
    enum { PIECES = PAD + 0x100 };
    Section sec[8];
    uint32_t names_now[8] = { 0 }, piece = 8, slot = SLOTS - 1, held = 0, i, k;
    int32_t m[9], tz = 0, steep;
    int pos = SCENE_MAX;
    Scene *sc;
    uint32_t *items, pic, records_at, name = 0; uint16_t *slots; int (*still)(uint32_t);
    int32_t tz3 = 0;
    int near_enough = 0;

    if (n > SCENE_MAX) return 0;
    for (i = 0; i < 9; i++) m[i] = (int16_t)(gte_read(32 + (int)i / 2) >> 16 * (i & 1));
    steep = abs(m[6]) > abs(m[7]) ? abs(m[6]) : abs(m[7]);
    if (abs(m[8]) > steep) steep = abs(m[8]);
    sc = begin(table, 0);
    sc->centred = 1;
    for (i = 0; i < 5; i++) sc->view[i] = (int32_t)gte_read(32 + (int)i);
    sc->view[5] = (int32_t)gte_read(32 + 26);
    items = sc->items; slots = sc->slots; pic = picture; records_at = scene_hooks.records_at; still = scene_hooks.still; /* here, not where they are: as in hand_over */
    for (; n; n--) {
        uint32_t item = mem_r16(list + 2 + 2 * n), number = item >> 12 & 7, key, where, poly, w0, at[3], depth = 0;
        const Section *s;
        Known *e;
        if (number != piece) {
            uint32_t p = PIECES + number * 64;
            piece = number;
            tz = (int32_t)mem_r32(p + 12);
            tz3 = 3 * tz;
            near_enough = abs(tz) < 0x100000; /* or the short way's sum may not fit */
            if (!names_now[number]) {
                float t[3], c0, c1, c2, whole;
                Section *f = &sec[number];
                for (i = 0; i < 3; i++) t[i] = (float)(int32_t)mem_r32(p + 4 + 4 * i) * 4096.0f;
                c0 = (float)m[4] * (float)m[8] - (float)m[5] * (float)m[7]; c1 = (float)m[5] * (float)m[6] - (float)m[3] * (float)m[8]; c2 = (float)m[3] * (float)m[7] - (float)m[4] * (float)m[6];
                whole = (float)m[0] * c0 + (float)m[1] * c1 + (float)m[2] * c2;
                if (whole == 0.0f) whole = 1.0f;
                for (i = 0; i < 3; i++) { /* the inverse of the rotation, a row at a time */
                    uint32_t a = (i + 1) % 3, b = (i + 2) % 3; /* columns */
                    float v = t[0] * ((float)m[3 + a] * (float)m[6 + b] - (float)m[3 + b] * (float)m[6 + a])
                            + t[1] * ((float)m[6 + a] * (float)m[b] - (float)m[6 + b] * (float)m[a])
                            + t[2] * ((float)m[a] * (float)m[3 + b] - (float)m[b] * (float)m[3 + a]);
                    v /= whole;
                    sc->place[number][i] = (int16_t)(v < 0 ? v - 0.5f : v + 0.5f);
                }
                sc->place[number][3] = 0;
                f->xy = f->z = f->quads = f->colors = 0;
                f->tris = mem_r32(p + 0x14); f->verts = mem_r32(p + 0x18); f->info = mem_r32(p + 0x1C); f->coords = uvs;
                names_now[number] = name_of(f) << 16;
            }
            name = names_now[number];
        }
        key = name | (item & 0xFFF);
        e = look_up(key);
        if (e && e->key == key && e->kind == FIXED) {
            const uint64_t __attribute__((may_alias)) *q;
            union { uint64_t q[3]; int16_t h[12]; } r;
            where = (uint32_t)(e - known);
            if (e->used < pic) e->used = pic + AHEAD;
            if (n > 1 && near_enough && e->reach != 0xFFFF) { /* the short way, as in hand_over: one sum instead of three, 2 more than theirs at most */
                int32_t spread = (steep * e->reach >> 9) + 8, most = tz3 + ((m[6] * (int16_t)e->x + m[7] * (int16_t)e->y + m[8] * (int16_t)e->z) >> 9);
                if (most - 2 > spread && most + spread < 0x30000) {
                    uint32_t near = (bias - ((uint32_t)(most - 2) >> 5 << 2)) & 0x1FFC, at = (bias - ((uint32_t)most >> 5 << 2)) & 0x1FFC;
                    if ((near == at || (near > at && at / 4 >= slot)) && (e->info == held || still(e->info))) { held = e->info; depth = (uint32_t)most; goto placed; }
                }
            }
            q = (const uint64_t *)(const void *)&scene_hooks.records[where];
            r.q[0] = q[0]; r.q[1] = q[1]; r.q[2] = q[2];
            for (k = 0; k < 3; k++) { int32_t z = tz + ((m[6] * r.h[k] + (int64_t)(m[7] * r.h[4 + k]) + m[8] * r.h[8 + k]) >> 12); depth += z < 0 ? 0 : z > 0xFFFF ? 0xFFFF : (uint32_t)z; }
            if (n > 1 && (e->info == held || still(e->info))) { held = e->info; goto placed; }
        }
        {
            const int16_t *x, *y, *zz;
            uint32_t w1, info;
            s = &sec[number];
            poly = s->tris + (item & 0xFFF) * 8;
            w1 = mem_r32(poly + 4);
            w0 = mem_r32(poly);
            w0 = w0 << 12 | (w1 & 0xFF);
            *last = w0;
            at[0] = s->verts + (w1 >> 17 & 0x7FF8); at[1] = s->verts + (w1 >> 5 & 0x7FF8); at[2] = s->verts + (mem_r32(poly) >> 17 & 0x7FF8);
            info = s->info + (w0 >> 20) * 4;
            if (e && !(mem_r32(info) >> 31 && (w0 & 0x1E))) {
                where = (uint32_t)(e - known);
                e->key = key; e->kind = FIXED; e->used = picture + AHEAD;
                e->info = held = first_record(&scene_hooks.records[where], at, w0, info, moves, PIECES + number * 64 + 0x20, uvs);
            } else { /* its texture moves, or no place to keep it */
                where = SCENE_KEPT + passing;
                passing = (passing + 1) % SCENE_PASSING;
                first_record(&scene_hooks.records[where], at, w0, info, moves, PIECES + number * 64 + 0x20, uvs);
            }
            if (e && where < SCENE_KEPT) first_measure(e, &scene_hooks.records[where]);
            x = scene_hooks.records[where].x; y = scene_hooks.records[where].y; zz = scene_hooks.records[where].z;
            for (depth = k = 0; k < 3; k++) { int32_t z = tz + ((m[6] * x[k] + (int64_t)(m[7] * y[k]) + m[8] * zz[k]) >> 12); depth += z < 0 ? 0 : z > 0xFFFF ? 0xFFFF : (uint32_t)z; }
        }
    placed:
        k = ((bias - (depth >> 5 << 2)) & 0x1FFC) / 4;
        if (k < slot) slot = k;
        pos--;
        items[pos] = (records_at + where * (uint32_t)sizeof(SceneRecord)) | number | (slot & 7) << 3 | slot >> 3 << 24;
        slots[pos] = (uint16_t)slot;
    }
    sc->first = pos;
    *lowest = slot * 4;
    return 1;
}
#endif

/* A picture with no scenery in it: the list has only its end, and all there is to do is to empty the table. */
static RARE int nothing_to_draw(uint32_t list, uint32_t ctx, uint32_t time)
{
    int i;
    for (i = 0; i < 3; i++) gte_write(GTE_TR + i, 0);
    gte_write(GTE_ZSF3, 0x555);
    gte_write(GTE_ZSF4, 0x400);
    mem_w32(PAD + 0x1C, time);
    mem_w32(PAD + 0x9C, list + 4);
    for (i = 1; i < SLOTS; i++) PUT(ctx + TABLE + 4 * (uint32_t)(i - 1), (ctx + TABLE + 4 * (uint32_t)i) & 0xFFFFFF);
    PUT(ctx + TABLE + 4 * (SLOTS - 1), 0x00FFFFFF);
    return 1;
}

/* Returns 0, having changed nothing, if this call is not one it knows how to do. */
static int draw(uint32_t start)
{
    uint32_t list = cpu.r[A0], ctx = cpu.r[A1], par = cpu.r[A2], time = cpu.r[A3];
    uint32_t table = ctx + TABLE, slot = table + 4 * (SLOTS - 1), out, head = 0x00FFFFFF, link, detail, screen, a, i;
    int32_t n = (int16_t)mem_r16(list);
    uint32_t ways = par + (SECOND ? 0x10 : 0x14), setup = mem_r32(ways) - start, tri = mem_r32(ways + 4) - start, quad = mem_r32(ways + 8) - start;
    uint32_t tri_color = mem_r32(ways + 12) - start, quad_color = mem_r32(ways + 16) - start;
    int effect;
    Section sec[8];
#ifdef R64_FIRST_GAMES
    int patch;
#define PATCH patch
#else
#define PATCH 0
#endif

    link = SECOND ? LINK_SORTED : mem_r32(par + 0x28) - start;
    if (n == 1 && !SECOND) return nothing_to_draw(list, ctx, time);
    if (n < 2 || (link != LINK_SORTED && link != LINK_BACKDROP && link != LINK_FREE)) return 0;
    for (effect = 0; ; effect++) {
#ifdef R64_FIRST_GAMES
        if (second) {
            if (effect == SECOND_EFFECTS) return 0;
            if (tri == second_effects[effect].tri && quad == second_effects[effect].quad && tri_color == second_effects[effect].tri_color &&
                quad_color == second_effects[effect].quad_color && (effect == PLAIN || setup == second_effects[effect].setup)) break;
            continue;
        }
#endif
        if (effect == EFFECTS) return 0;
        if (tri == effects[effect].tri && quad == effects[effect].quad && tri_color == effects[effect].tri_color &&
            quad_color == effects[effect].quad_color && (effect == PLAIN || setup == effects[effect].setup)) break;
    }

    for (i = 0; i < 64; i++) ((uint32_t *)sec)[i] = mem_r32(PAD + 0x280 + 4 * i);
    /* What later code may expect the routine to have set: no translation, the two depth scales, its tables in the scratchpad. */
    for (i = 0; i < 3; i++) gte_write(GTE_TR + (int)i, 0);
    if (!SECOND) {
        gte_write(GTE_ZSF3, 0x555);
        gte_write(GTE_ZSF4, 0x400);
    }
    a = mem_r32(par);
    for (i = 0; i < 3; i++) mem_w32(PAD + 0xC0 + 4 * i, (uint32_t)((int32_t)mem_r32(a + 4 * i) >> 8));
    mem_w32(PAD + 0x1C, time);
#ifdef R64_FIRST_GAMES
    if (second) { detail = 6; second_set_up(effect, start, par, time); }
    else
#endif
    {
        mem_w32(PAD + 0x22C, detail = mem_r32(par + 0x30));
        set_up(effect, start, par, time);
    }
    a = address_at(start + (SECOND ? 0xE0 : 0x100));
    for (i = 0; i < 8; i++) mem_w32(PAD + 0xD0 + 4 * i, mem_r32(a + 4 * i));
    if (!(stamp += 1u << 15)) { memset(corners, 0, sizeof corners); stamp = 1u << 15; }

    screen = address_at(start + (SECOND ? 0x144 : 0x164)); /* its far corner, y and x: the European picture is taller */
#ifdef R64_FIRST_GAMES
    shading = second && effect > RIPPLE ? effect : 0;
#endif
    effect_now = THIRD ? effect : 0;
    if (scene_hooks.make && (link == LINK_SORTED || (THIRD && link == LINK_BACKDROP)) && LISTED(effect) && hand_over(sec, list, n, table, screen, detail, time, link == LINK_BACKDROP)) return 1;
    out = mem_r32(ctx + 8);
    PUT(slot, head);
    for (; n > 0; n--) { /* from the nearest to the farthest */
        uint32_t item = mem_r16(list + 2 + 2 * (uint32_t)n), number = item >> 13, shape = item >> 11 & 3, v[4], tex, p, q, all, some, depth, at, len, *w, words[12];
        static Corner c[4]; /* copied: a later corner may take the place of an earlier one in the cache */
        const Section *s = &sec[number];
        unsigned k, corners_n = shape == 3 ? 4 : 3;

        i = item & 0x7FF;
        if (shape == 0) { p = mem_r32(s->tris - 4 - 4 * i); q = mem_r16(s->tris + 2 * i); }
        else { p = mem_r32(s->quads + 8 * i); q = mem_r32(s->quads + 8 * i + 4); }
        v[0] = p >> 20; v[1] = p >> 8 & 0xFFF;
        if (shape == 0) v[2] = q >> 4;
        else { v[2] = q >> 20; v[3] = q >> 8 & 0xFFF; }
        if (shape == 2) { v[0] = v[1]; v[1] = v[2]; v[2] = v[3]; } /* the second half of a four-sided one */
        tex = (p << 4 | (q & 15)) & 0xFFF;

        all = 0xFFFFFFFF; some = 0; depth = 0;
        for (k = 0; k < corners_n; k++) {
            c[k] = *corner(s, number, v[k]);
            all &= c[k].xy;
            some |= c[k].xy - screen; /* both coordinates in one subtraction */
            if (!SECOND || k >= corners_n - 3) depth += c[k].z;
        }
        /* outside: every corner left of, above, right of or below the screen */
        if (((all | ~some) & 0x80008000u)) continue;
        depth = AVERAGE(depth, corners_n);
        at = table + 4 * (depth < 0x770 ? 0x770 - depth : 0);

        /* the command: colour, place and, if textured, texture coordinates of each corner */
        w = words;
#ifdef R64_FIRST_GAMES
        patch = 0;
        if (second) { int seen = second_shades(effect, s, v, c, corners_n); if (!seen) continue; patch = seen == 2; }
        else
#endif
        if (effect == DARK && !in_the_dark(s, v, c, corners_n)) continue;
        if (PATCH || (!SECOND && effect == LAMPS && !by_lamplight(s, v, c, corners_n))) {
            *w++ = corners_n == 4 ? 0x28000000u : 0x20000000u;
            for (k = 0; k < corners_n; k++) *w++ = c[k].xy;
        } else if (!tex) {
            for (k = 0; k < corners_n; k++) { *w++ = c[k].color; *w++ = c[k].xy; }
            words[0] |= corners_n == 4 ? 0x38000000u : 0x30000000u;
        } else {
            uint32_t uv[4], t = texture(s, tex, depth, detail, time);
            uv[0] = mem_r32(t); uv[1] = mem_r32(t + 4); uv[2] = mem_r32(t + 8); uv[3] = uv[2] >> 16;
            if (shape == 2) {
                uv[0] = (uv[0] & 0xFFFF0000u) | (uv[1] & 0xFFFF);
                uv[1] = (uv[1] & 0xFFFF0000u) | (uv[2] & 0xFFFF);
                uv[2] = uv[3];
            }
            for (k = 0; k < corners_n; k++) { *w++ = c[k].color; *w++ = c[k].xy; *w++ = uv[k]; }
            words[0] |= (corners_n == 4 ? 0x3C000000u : 0x34000000u) | ((uv[1] & 0x600000) == 0x600000 ? 0 : 0x02000000u);
            gpu_ready(words, (int)corners_n);
        }
        len = (uint32_t)(w - words);

        /* into the table */
        about_to_fill(MEM_AT(out), 4 + 4 * len);
        if (link == LINK_SORTED) { /* the list's order rules: never nearer than the one before. The table is made as we go */
            while (slot > at) { head = slot & 0xFFFFFF; slot -= 4; if (slot != at) PUT(slot, head); }
            PUT(out, head | len << 24);
            PUT(slot, head = out & 0xFFFFFF);
        } else {
            if (link == LINK_BACKDROP) { /* the first section goes behind everything (it looks at the next item's: the original does) */
                if (!(mem_r16(list + 2 * (uint32_t)n) >> 13)) at = table;
                else { if (at < slot) slot = at; at = slot; }
            }
            PUT(out, mem_r32(at) | len << 24);
            PUT(at, out & 0xFFFFFF);
        }
        for (k = 0; k < len; k++) PUT(out + 4 + 4 * k, words[k]);
        out += 4 + 4 * len;
    }
    if (link == LINK_SORTED) while (slot > table) { slot -= 4; PUT(slot, (slot + 4) & 0xFFFFFF); }
    mem_w32(ctx + 8, out);
    return 1;
}

/* Called by the translated code at the start of the routine. 1 = done, return to the caller.
 * With native_check, the original runs too, on the same memory, and the results are compared:
 * the commands, the table, and where the next command goes. The original's are kept. */
int native_world(uint32_t start)
{
    static uint8_t *before, *ours;
    static int busy;
    uint32_t gte[64];
    uint32_t ctx = cpu.r[A1], ra = cpu.r[RA], first, a, bad = 0;

    if (busy) return 0;
#ifdef R64_FIRST_GAMES
    second = mem_r32(start + 0x4C) == 0x84990000; /* where the third game's sets the depth scales up */
#endif
    n_calls++;
    if (!native_check) { if (draw(start)) return 1; n_left++; return 0; }

    if (!before) { before = malloc(RAM_SIZE + sizeof scratch); ours = malloc(RAM_SIZE); }
    if (!before || !ours) fatal("no memory for the check");
    memcpy(gte, gte_reg, sizeof gte);
    memcpy(before, ram, RAM_SIZE); memcpy(before + RAM_SIZE, scratch, sizeof scratch);
    first = mem_r32(ctx + 8);
    if (!draw(start)) { n_left++; return 0; }
    memcpy(ours, ram, RAM_SIZE);
    memcpy(gte_reg, gte, sizeof gte);
    memcpy(ram, before, RAM_SIZE); memcpy(scratch, before + RAM_SIZE, sizeof scratch);
    busy = 1;
    cpu.r[RA] = RETURN_TO_HOST;
    interp_run(start, ~0ull);
    interp_flush_load();
    cpu.r[RA] = ra;
    busy = 0;
#define OURS(x) ram_r32(ours + ((x) & (RAM_SIZE - 1)))
    if (OURS(ctx + 8) != mem_r32(ctx + 8)) bad = ctx + 8;
    for (a = first; !bad && a < mem_r32(ctx + 8); a += 4) if (OURS(a) != mem_r32(a)) bad = a;
    for (a = ctx + TABLE; !bad && a < ctx + TABLE + 4 * SLOTS; a += 4) if (OURS(a) != mem_r32(a)) bad = a;
    if (bad && n_wrong++ < 10) printf("native scenery differs at %08X: %08X, the original says %08X (frame %lu, commands from %08X, table at %08X)\n",
                                      (unsigned)bad, (unsigned)OURS(bad), (unsigned)mem_r32(bad), hw_frames, (unsigned)first, (unsigned)(ctx + TABLE));
    return 1;
}

void native_report(void)
{
    if (native_on) printf("native scenery: %lu calls, %lu left to the translated routine, %s%lu different\n", n_calls, n_left, native_check ? "" : "not compared, ", n_wrong);
}
