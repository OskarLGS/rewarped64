/* Drawing a list of objects (USA 8003F3AC). What each object is to be drawn as was written down when it had its turn
 * (n_queue_for_drawing.c); here, once the whole picture is known, every record of the list goes through three functions
 * whose addresses it carries: one that works out where the object is for the camera, one for what some need besides
 * (hardly ever anything), and the one that draws it. In front of the last, scale_to_fit makes the numbers small enough.
 *
 * All of it is hand-written code of the game's, some thirty small pieces that jump to one another and keep what they
 * share in the scratchpad (from 0x1F800000, v1) and in whatever register is at hand: sp itself is the record, gp the
 * object. Nearly all the objects take one of three ways through them, and those are done here from end to end:
 *
 *   - a model, one frame or two to blend: is any corner of its box on the screen? Then its colours, its lists and the
 *     rest are put where the loop that draws triangles wants them, and that loop is ours already (objects.c);
 *   - a flat picture that faces the camera, or several around one place: four corners and one command each;
 *   - a model standing in water. If any of it is under, it goes to the loop that cuts it along the water (objects.c),
 *     which wants its corners upright first, by a matrix of their own, and the camera's turn apart.
 *
 * Some have besides a fog worked out here: the light that ripples over the floor of a place, or that of two lamps in the dark.
 *
 * Those are all that the game's own tables can put in a record. One with any other function in it would go by the original's
 * three, one after the other, on the PC: that, and the loop when ours leaves an object to it, make this a function in parts
 * (parts.h). Neither happens (docs/11 says why of each case), so the N64 carries none of the original's pieces, and would stop
 * there with a message. */
#include "parts.h"
#include "n_object.h"
#include "n_math.h"

int scale_to_fit(void);
int place_lit_object(void); /* n_camera_place.c */

enum { PAD_AT = 0x1F800000, OURS = 0x8003F4C0 };
enum { /* the scratchpad */
    P_STACK = 0, P_LIST = 0xC, P_BACK_2 = 0x5C, P_HALVED = 0xEC, P_WATER = 0x124, P_CUT = 0x130, P_PIECE = 0x134, P_WATER_2 = 0x138, P_OUT = 0x14, P_TIME = 0x1C, P_CAMERA = 0x20, P_FROM = 0x34, P_GIVEN = 0x60, P_BACK = 0x64, P_RETURN = 0x68,
    P_FOG = 0xE8, P_BASE = 0xF0, P_BASE_2 = 0xF4, P_BASE_3 = 0xF8, P_HIGH = 0xFC, P_LAST = 0x110, P_BOX = 0x118, P_COLORS = 0x140,
};
enum { /* a record */
    D_NEXT = 0, D_PLACE = 4, D_BESIDES = 8, D_DRAW = 0xC, D_OBJECT = 0x10, D_MATRIX = 0x14, D_TIME = 0x18, D_FOG = 0x1C, D_FAR = 0x20,
    D_SEEN = 0x24, D_LIGHT = 0x28, D_EMIT = 0x2C, D_FRAME = 0x30, D_FRAME_2 = 0x34, D_FACES = 0x38, D_PALETTE = 0x3C, D_TEXTURES = 0x40, D_SERIES = 0x44, D_LAMPS = 0x50, D_PACKING = 0x60, D_TURNS = 0x64, D_LEAN = 0x68, D_STRETCH = 0x6C,
    /* a flat picture's */
    D_PICTURE = 0x24, D_WIDE = 0x28,
};
#define pad(o) r32(PAD_AT + (o))
#define to_pad(o, v) w32(PAD_AT + (o), v)

/* Where the object is and how it is turned, for the camera (8003D054 for models, 8003D078 for flat pictures, which are
 * not turned by the camera; and 80042058). Left in the coprocessor. Answers how far ahead it is. */
static int32_t moved(uint32_t rec, uint32_t o, uint32_t higher)
{
    int32_t v[3], out[3];
    uint32_t fog = r32(rec + D_FOG), i, j;

    for (i = 0; i < 3; i++) v[i] = i32(o + O_AT + i * 4);
    if (fog & 0x40000000) { /* a model: its frames may have been made around another place */
        uint32_t a = r32(rec + D_FRAME) + 8, b = r32(rec + D_FRAME_2) + 8, stretch = r32(rec + D_STRETCH);
        for (i = 0; i < 3; i++) {
            int32_t off = i == 2 ? i32(a + 4) : i16(a + i * 2);
            if (fog & 0x20000000) {
                off += i == 2 ? i32(b + 4) : i16(b + i * 2);
                off = (i ? off : (int16_t)off) >> 1;
            }
            if (off) v[i] += (int32_t)((uint32_t)off * (uint32_t)((int32_t)(r32(o + O_SIZE + i * 4) * r32(stretch + i * 4)) >> 12)) >> 4;
        }
    }
    v[1] += (int32_t)higher;
    to_pad(P_HIGH, v[1]);
    for (i = 0; i < 3; i++) v[i] = (v[i] >> 8) - i32(PAD_AT + P_FROM + i * 4);
    for (i = 0; i < 3; i++) {
        uint32_t at = PAD_AT + P_CAMERA + i * 6;
        out[i] = 0;
        for (j = 0; j < 3; j++) out[i] += (int32_t)((int64_t)v[j] * i16(at + j * 2) >> 12);
        gte_reg[32 + 5 + i] = (uint32_t)out[i];
    }
    return out[2];
}

static int32_t fits(int32_t v) { return v < -0x8000 ? -0x8000 : v > 0x7FFF ? 0x7FFF : v; } /* as the coprocessor's answers */
static void read_matrix(int32_t *m, uint32_t from) { uint32_t i; for (i = 0; i < 9; i++) m[i] = i16(from + i * 2); }
static void to_coprocessor(const int32_t *m, uint32_t at)
{
    uint32_t i;
    for (i = 0; i < 4; i++) gte_reg[at + i] = (uint32_t)(uint16_t)m[i * 2] | (uint32_t)m[i * 2 + 1] << 16;
    gte_reg[at + 4] = (uint32_t)m[8];
}
/* a by b, in a. */
static void by(int32_t *a, const int32_t *b)
{
    uint32_t i, j;
    for (i = 0; i < 3; i++, a += 3) {
        int32_t x = a[0], y = a[1], z = a[2];
        for (j = 0; j < 3; j++) a[j] = fits((int32_t)(((int64_t)(x * b[j]) + y * b[3 + j] + z * b[6 + j]) >> 12));
    }
}
/* For the screen, which is wider than it is tall and looks the other way (80041FD8). */
static void unturned(int32_t *m)
{
    uint32_t i;
    for (i = 3; i < 9; i++) m[i] = i < 6 ? -(m[i] * 160 >> 8) : -m[i];
    to_coprocessor(m, 32);
}
static int32_t placed(uint32_t rec, uint32_t o, int flat, uint32_t higher)
{
    int32_t m[9], cam[9];
    read_matrix(m, r32(rec + D_MATRIX));
    if (flat) unturned(m);
    else {
        read_matrix(cam, PAD_AT + P_CAMERA);
        by(cam, m);
        to_coprocessor(cam, 32);
    }
    return moved(rec, o, higher);
}

/* Always at the same place before the camera, as what is written on the screen (8003E67C); and, if lit, with its two
 * lamps turned against its own turn, so that they stay where they are (8003D3AC). */
static int32_t on_screen(uint32_t rec, uint32_t o, int lit)
{
    int32_t m[9], ahead = (int32_t)gte_read(32 + 26);
    int near = (int32_t)(r32(rec + D_FOG) << 1) < 0;
    if (lit) {
        uint32_t i, angle = 0 - r32(o + 0x70);
        int32_t s = sine_of(angle), c = cosine_of(angle);
        for (i = 0; i < 2; i++) {
            int32_t x = i16(rec + D_LAMPS + i * 8), y = i16(rec + D_LAMPS + 2 + i * 8), z = i16(rec + D_LAMPS + 4 + i * 8);
            gte_write(32 + 8 + (int)i * 3, (uint32_t)(uint16_t)fits((c * x + s * z) >> 12) | (uint32_t)y << 16);
            gte_write(32 + 9 + (int)i * 3, (uint32_t)fits((c * z - s * x) >> 12));
        }
    }
    read_matrix(m, r32(rec + D_MATRIX));
    unturned(m);
    if (near) ahead *= 16;
    gte_write(32 + 5, (uint32_t)(i32(o + O_AT) >> (near ? 4 : 8)));
    gte_write(32 + 6, (uint32_t)-(i32(o + O_AT + 4) >> (near ? 4 : 8)));
    gte_write(32 + 7, (uint32_t)ahead);
    return ahead;
}

/* The ways to place that hardly any level uses: a model lit by two lamps that stay where they are (8003CE70), one drawn higher
 * than it stands (8003CFFC), and the usual three in places where what is far away sinks into the fog (8003CFA8, 8003EBE0
 * and 8003EC34): beyond a distance, so much more fog for every so many steps, and its colour. */
#define RARE_PLACE(place) ((place) == 0x8003CE70u || (place) == 0x8003CFFCu || (place) == 0x8003CFA8u || (place) == 0x8003EBE0u || (place) == 0x8003EC34u)
static __attribute__((noinline)) int32_t placed_rarely(uint32_t rec, uint32_t o, uint32_t place)
{
    int32_t ahead, far;
    if (place == 0x8003CFFCu) return placed(rec, o, 0, r32(rec + D_LAMPS));
    if (place != 0x8003CE70u) {
        to_pad(P_RETURN, 0x8003F4A0u);
        to_pad(P_BACK, place + 12);
    }
    if (place == 0x8003CE70u || place == 0x8003EC34u) {
        R[RA] = pad(P_BACK); /* it notes where it goes back to, as the original */
        place_lit_object();
        ahead = (int32_t)gte_read(32 + 7);
        if (place == 0x8003CE70u) return ahead;
    } else ahead = placed(rec, o, place == 0x8003EBE0u, 0);
    if ((far = ahead - i32(PAD_AT + 0x10)) >= 0) {
        far = (int32_t)((uint32_t)far << (pad(8) & 31)) + i16(rec + D_FOG);
        if (place != 0x8003EC34u) w32(rec + D_FAR, pad(4));
        mem_w16(rec + D_FOG, (uint32_t)(far > 0x1000 ? 0x1000 : far));
    }
    return ahead;
}

/* Columns p and q of m mixed by a turn. */
static void turn(int32_t *m, int p, int q, uint32_t angle)
{
    int32_t s, c, i, a, b;
    if (!angle) return;
    s = sine_of(angle); c = cosine_of(angle);
    if (p == 1) s = -s;
    for (i = 0; i < 3; i++, m += 3) {
        a = m[p]; b = m[q];
        m[p] = fits((a * c - b * s) >> 12);
        m[q] = fits((a * s + b * c) >> 12);
    }
}
static void turns(int32_t *m, uint32_t angles)
{
    if (!angles) return;
    turn(m, 0, 2, r32(angles + 4)); turn(m, 1, 2, r32(angles)); turn(m, 0, 1, r32(angles + 8));
}

/* An object to be cut along the water (8003F7B4): how it is turned in the world, in the light matrix, so that the water is a
 * height; and how the camera is, for after. */
static void upright(uint32_t rec, uint32_t o)
{
    int32_t m[9], own[9];
    uint32_t lean = r32(rec + D_LEAN), n = pad(P_HALVED), i;
    for (i = 0; i < 9; i++) m[i] = i & 3 ? 0 : 0x1000;
    if (lean) { turn(m, 0, 1, 0 - r32(lean + 8)); turn(m, 1, 2, 0 - r32(lean)); turn(m, 0, 2, 0 - r32(lean + 4)); }
    read_matrix(own, r32(rec + D_MATRIX));
    by(m, own);
    turns(m, r32(rec + D_TURNS));
    if (n) for (i = 0; i < 9; i++) m[i] = m[i] * (0x1000 >> (n & 31)) >> 12;
    to_coprocessor(m, 32 + 8);
    read_matrix(m, r32(pad(P_GIVEN) + 0x10));
    turns(m, lean);
    unturned(m);
    moved(rec, o, 0);
    for (i = 0; i < 3; i++) gte_write(32 + 5 + (int)i, (uint32_t)((int32_t)gte_read(32 + 5 + (int)i) >> (n & 31)));
}

/* The fog of what stands where the light ripples: by its place and the time (8003FA00). */
static void ripples(uint32_t rec, uint32_t o)
{
    uint32_t block = pad(P_GIVEN);
    int32_t where = (int32_t)(r32(o + O_AT) + r32(o + O_AT + 8)) >> 12, far = i32(PAD_AT + P_TIME) >> (r32(block + 0x40) & 31), v;
    w32(rec + D_FAR, r32(block + 0x360));
    where = where & 0x20 ? -(where + far) : where + far;
    v = i16(where & 16 ? 0x8005C91Cu + 0x1000 - (uint32_t)(where & 31) * 128 : 0x8005C91Cu + (uint32_t)(where & 31) * 128) >> 2; /* the table of sines */
    v += v >> 1;
    mem_w16(rec + D_FOG, (uint32_t)(v < 0 ? -v : v));
}

/* The fog of what stands in the dark between two lamps (8003E520): none near one of them, all of it away from both; the
 * hero is always seen a little. How near is counted along the three axes, one after the other, and all in the sixteen bits
 * of a pair, so that what the lower one lacks is taken from the upper. */
static __attribute__((noinline)) uint32_t lamps(uint32_t rec, uint32_t o, uint32_t block)
{
    enum { HERO_AT = 0x80060A90, REACH = 0x23F0, EDGE = 0x320 };
    int32_t v[3], light[2], fog;
    uint32_t i;

    for (i = 0; i < 3; i++) v[i] = (i32(o + O_AT + i * 4) >> 8) - i32(PAD_AT + P_FROM + i * 4);
    for (i = 0; i < 2; i++) {
        uint32_t off = ((uint32_t)v[1] << 16 | (uint16_t)v[0]) - r32(block + 0x50 + i * 8);
        int32_t ahead = v[2] - i32(block + 0x54 + i * 8), up = (int32_t)off >> 16, across = (int16_t)off, left;
        left = REACH - (ahead < 0 ? -ahead : ahead);
        if (left >= 0) left -= up < 0 ? -up : up;
        if (left >= 0) left -= EDGE + (across < 0 ? -across : across);
        light[i] = left < 0 ? 0 : left;
    }
    w32(rec + D_FAR, 0);
    for (i = 0; i < 3; i++) gte_write(32 + 21 + (int)i, 0);
    fog = 0x1000 - (light[0] + light[1]);
    fog = (fog < 0 ? 0 : fog) + i16(rec + D_FOG);
    if (fog > 0x1000) fog = 0x1000;
    if (r32(HERO_AT) == o && fog > 0xC00) fog = 0xC00;
    mem_w16(rec + D_FOG, (uint32_t)fog);
    return (uint32_t)light[1];
}
int fog_from_lamps(void) { R[V0] = lamps(R[SP], R[GP], R[A2]); return 1; }

static void far_colour(uint32_t c)
{
    gte_write(32 + 21, c >> 16 & 0xFF0); gte_write(32 + 22, c >> 8 & 0xFF0); gte_write(32 + 23, c & 0xFF0);
}

/* A flat picture (8003D524). */
static void picture(uint32_t rec, uint32_t table, uint32_t pic, const uint16_t *edges)
{
    static const uint8_t corners[4] = { 1, 3, 0, 2 }; /* bit 0, up or down; bit 1, left or right */
    uint32_t out = pad(P_OUT), i, sum = 0, slot, colour = r32(pic), fog = r32(rec + D_FOG) & 0xFFFF;

    for (i = 0; i < 4; i++) {
        uint32_t at, z;
        gte_point(edges[corners[i] >> 1] | (uint32_t)edges[2 + (corners[i] & 1)] << 16, 0, &at, &z);
        w32(out + 8 + i * 8, at);
        sum += z;
    }
    w32(out + 0xC, r32(pic + 4)); w32(out + 0x14, r32(pic + 8)); w32(out + 0x1C, r32(pic + 0xC)); w32(out + 0x24, r32(pic + 0xC) >> 16);
    slot = pad(P_BASE) - (gte_read(62) * sum >> 17);
    slot = (int32_t)slot < 0 ? 0 : slot > 0x7FF ? 0x7FF : slot;
    slot = table + 0x20 + slot * 4;
    w32(out, r32(slot) | 0x09000000);
    w32(slot, out & 0xFFFFFF);
    if (fog) {
        gte_write(6, colour); gte_write(8, fog);
        far_colour(r32(rec + D_FAR));
        gte_command(0x4A780010);
        colour = gte_read(22);
    }
    w32(out + 4, colour);
    to_pad(P_OUT, out + 0x28);
}

/* As many as its list says, one behind another, for the moment of the animation it is in (8003E3AC). */
static void pictures(uint32_t rec, uint32_t table)
{
    uint32_t list = r32(rec + D_PICTURE), n = r32(list + 8), i;
    list += 12 + r32(rec + D_EMIT) * 24 * n;
    do {
        uint16_t edges[4];
        for (i = 0; i < 4; i++) edges[i] = (uint16_t)mem_r16(list + 0x10 + (i >> 1) * 2 + (i & 1) * 4);
        picture(rec, table, list, edges);
        list += 24;
    } while ((int32_t)--n > 0);
}

/* The ways to draw, for one frame or two, and what each does about water. piece is the low half of the address of the routine that looks at each
 * piece of a triangle cut: 0988, all of it, darker under the water; 09C8, only what is over it; 09B4, that and its reflection; 09E4, what is
 * under it paler and a little aside. seen, upright and ready: where the original's calls come back. */
enum { DRY, WET, MIRRORED, FROM_BELOW, /* wet, the water as high as the camera, more or less */
       EDGED, /* always cut, with a white line along the water */ ON_A_MIRROR /* never cut */ };
static const struct { uint16_t draw; uint8_t two, water; uint16_t piece, seen, upright, ready; } ways[] = {
    { LOW(8003FC50), 0, DRY, 0, LOW(8003FC6C), 0, LOW(8003FC7C) }, { LOW(8003F2FC), 1, DRY, 0, LOW(8003F318), 0, LOW(8003F328) },
    { LOW(8003E6D0), 0, WET, LOW(80040988), LOW(8003E72C), LOW(8003E73C), LOW(8003E74C) }, { LOW(8003D788), 1, WET, LOW(80040988), LOW(8003D7E4), LOW(8003D7F4), LOW(8003D804) },
    { LOW(8003DA2C), 0, FROM_BELOW, LOW(800409C8), 0, LOW(8003DA70), LOW(8003DA80) }, { LOW(8003D8F8), 1, FROM_BELOW, LOW(800409C8), 0, LOW(8003D93C), LOW(8003D94C) },
    { LOW(8003D954), 0, MIRRORED, LOW(800409B4), LOW(8003D9B4), LOW(8003D9C4), LOW(8003D9D4) }, { LOW(8003D80C), 1, MIRRORED, LOW(800409B4), LOW(8003D86C), LOW(8003D87C), LOW(8003D88C) },
    { LOW(8003F36C), 0, EDGED, LOW(800409E4), LOW(8003D730), 0, LOW(8003D740) }, { LOW(8003D748), 1, EDGED, LOW(800409E4), LOW(8003D8E0), 0, LOW(8003D8F0) },
    { LOW(80040BBC), 0, EDGED, LOW(800409C8), LOW(8003D730), 0, LOW(8003D740) }, { LOW(8003E39C), 1, EDGED, LOW(800409C8), LOW(8003D8E0), 0, LOW(8003D8F0) },
    { LOW(8003D32C), 0, ON_A_MIRROR, LOW(800409B4), LOW(8003DC70), 0, LOW(8003DC80) }, { LOW(8003D36C), 1, ON_A_MIRROR, LOW(800409B4), LOW(8003F340), 0, LOW(8003F350) },
};
enum { WAYS = sizeof ways / sizeof *ways };
#define CODE(low) (((low) < 0x8000 ? 0x80040000u : 0x80030000u) | (low))

/* Is any corner of the box, 0x1FE0 a side, on the screen and not too near (8003DEF4)? */
static int seen(void)
{
    static const uint8_t corners[8] = { 0, 1, 3, 2, 6, 4, 5, 7 }; /* bits: x, y, z; in the order that finds one soonest */
    uint32_t xy = pad(P_BOX), z = pad(P_BOX + 4), i;
    for (i = 0; i < 8; i++) {
        uint32_t c = corners[i], at, far;
        gte_point((c & 1 ? (xy + 0x1FE0) & 0xFFFEFFFF : xy) + (c & 2 ? 0x1FE00000 : 0), c & 4 ? z + 0x1FE0 : z, &at, &far);
        if (at >> 16 < 0xD8 && (at & 0xFFFF) < 0x200 && far >= 0xC8) return 1;
    }
    return 0;
}

#ifndef R64_SMALL
/* The colours of the model where the original's loop wants them (ours does it itself, if it needs them). */
static void colours_copied(uint32_t from, uint32_t n) { uint32_t i; for (i = 0; i < n; i++) to_pad(P_COLORS + i * 4, r32(from + i * 4)); }
#endif

uint32_t drawn_list(uint32_t pc)
{
    uint32_t rec, o, i, a, b, place, draw, light, look, two, way, water, besides, turned, loop, seen_at, ready_at, local;

    switch (pc) {
    case 0:
        R[SP] -= 0x44;
        a = R[SP];
        for (i = 0; i < 8; i++) w32(a + 0x10 + i * 4, R[S0 + i]);
        w32(a + 0x30, R[24]); w32(a + 0x34, R[25]); w32(a + 0x38, R[GP]); w32(a + 0x3C, R[FP]); w32(a + 0x40, R[RA]);
        R[V1] = PAD_AT;
        to_pad(P_STACK, a);
        to_pad(P_LIST, R[A0]);
        R[FP] = R[A1];
        b = R[A2];
        to_pad(P_GIVEN, b);
        to_pad(P_OUT, r32(R[FP] + 8));
        to_pad(4, r32(b + 0x358)); to_pad(8, r32(b + 0x358)); to_pad(0x10, r32(b + 0x35C));
        b = r32(b + 0xC);
        for (i = 0; i < 32; i += 4) to_pad(P_CAMERA + i, r32(b + i));

        while ((rec = pad(P_LIST))) {
            place = r32(rec + D_PLACE); draw = r32(rec + D_DRAW);
            R[SP] = rec;
            R[S6] = place; R[S7] = draw;
            R[GP] = o = r32(rec + D_OBJECT);
            to_pad(P_TIME, r32(rec + D_TIME));
            to_pad(P_LIST, r32(rec + D_NEXT));
            light = r32(rec + D_LIGHT); look = r32(rec + D_SEEN);
            besides = r32(rec + D_BESIDES);
            turned = 0;
            for (way = 0; way < WAYS && draw != CODE(ways[way].draw); way++) {}
            if (way < WAYS && ways[way].water >= WET && ways[way].water <= MIRRORED) turned = r32(o + 0x6C) | r32(rec + D_TURNS) | r32(rec + D_LEAN);
            local = besides == 0x8003E370u ? r32(pad(P_GIVEN) + 0x2C) : 0x8003F518u; /* the place's own, for what brings no fog */
            if ((besides != 0x8003F518u && besides != 0x8003FA80u && besides != 0x8003E370u)
                || (local != 0x8003F518u && local != 0x8003FA00u && local != 0x8003E520u && !(r32(rec + D_FOG) & 0xFFFF)) /* only asked for what brings no fog */
                || (place != 0x8003D054u && place != 0x8003D09Cu && place != 0x8003D078u && place != 0x8003D030u && place != 0x8003E67Cu && place != 0x8003D3ACu && place != 0x8003D0C0u && !RARE_PLACE(place))
                || (draw != 0x8003D524u && draw != 0x8003E3ACu && (way == WAYS || (light != 0x8003E078u && light != 0x8003FC40u && light != 0x8003E040u && light != 0x8003D0E4u) || (look != 0x8003DEF4u && look != 0x8003E034u)))) {
#ifdef R64_SMALL
                fatal("an object asks to be drawn in a way that n_draw_list.c does not have: %08X %08X %08X %08X", (unsigned)place, (unsigned)besides, (unsigned)draw, (unsigned)light);
#else
                b = r32(rec + D_MATRIX);
                for (i = 0; i < 5; i++) { R[i < 3 ? T0 + i : 8 + i] = r32(b + i * 4); gte_write(32 + (int)i, r32(b + i * 4)); }
                native_also = 1u << T0 | 1u << T1 | 1u << T2 | 1u << 11 | 1u << 12;
                SPARE(COMPILED | 0x3F0000u); /* s0 to s5: what drew the last one left things there */
                CALL_AT(R[S6], 0, 8003F4A0);
                scale_to_fit();
                R[A2] = pad(P_GIVEN);
                R[24] = r32(R[SP] + D_BESIDES);
                CALL_AT(R[24], 0, 8003F4B8);
                CALL_AT(R[S7], 0, 8003F4C0);
                continue;
#endif
            }
            to_pad(P_BACK, 0x8003F4A0u); /* (where the originals keep their return addresses) */
            i = (uint32_t)(place == 0x8003E67Cu || place == 0x8003D3ACu ? on_screen(rec, o, place == 0x8003D3ACu) : RARE_PLACE(place) ? placed_rarely(rec, o, place)
                         : placed(rec, o, place == 0x8003D078u || place == 0x8003D030u || place == 0x8003D0C0u, 0));
            scale_to_fit();
            if (besides != 0x8003F518u) {
                to_pad(P_WATER, r32(rec + 0x54)); to_pad(P_WATER + 4, r32(rec + 0x58)); to_pad(P_WATER + 8, r32(rec + 0x5C));
                if (local != 0x8003F518u && !(r32(rec + D_FOG) & 0xFFFF)) {
                    if (local == 0x8003FA00u) ripples(rec, o);
                    else if (local == 0x8003E520u) lamps(rec, o, pad(P_GIVEN));
                }
            }
            if (way == WAYS) {
                if ((int32_t)i <= 0) continue;
                if (draw == 0x8003D524u) {
                    uint16_t edges[4];
                    a = 200u << (r32(rec + D_WIDE) & 31);
                    edges[1] = edges[3] = (uint16_t)a; edges[0] = edges[2] = (uint16_t)(0 - a);
                    picture(rec, R[FP], r32(rec + D_PICTURE), edges);
                } else pictures(rec, R[FP]);
                continue;
            }
            two = ways[way].two; water = ways[way].water;
            to_pad(P_RETURN, OURS);
            a = r32(rec + D_FRAME); b = r32(rec + D_FRAME_2);
            if (two) {
                mem_w16(PAD_AT + P_BOX, (uint32_t)((i16(a) + i16(b)) >> 1));
                mem_w16(PAD_AT + P_BOX + 2, (uint32_t)((i16(a + 2) + i16(b + 2)) >> 1));
                to_pad(P_BOX + 4, (int32_t)(r32(a + 4) + r32(b + 4)) >> 1);
            } else { to_pad(P_BOX, r32(a)); to_pad(P_BOX + 4, r32(a + 4)); }
            i = r32(rec + D_FOG);
            if (light == 0x8003D0E4u) { far_colour(0); i = 0; } /* it fades by its distance instead, each corner by its own (objects.c) */
            to_pad(P_FOG, i);
            if (light != 0x8003FC40u && light != 0x8003D0E4u) { /* (that one only notes the fog: the colours are there already) */
                gte_write(6, 0);
                if ((i & 0xFFFF) || light == 0x8003E040u) far_colour(r32(rec + D_FAR));
            }
            loop = 0;
            seen_at = CODE(ways[way].seen); ready_at = CODE(ways[way].ready);
            if (water) { /* how high the water is for the object's corners, and is any of it under? */
                int32_t level;
                to_pad(P_PIECE, 0x80040000u | ways[way].piece); to_pad(P_CUT, water == EDGED ? 0x8004081Cu : 0x80040840u);
                loop = 0x8003DC88u;
                if (water == FROM_BELOW) {
                    uint32_t camera = r32(pad(P_GIVEN)), lean = r32(rec + D_LEAN);
                    to_pad(P_WATER + 4, ~0u);
                    w32(lean, 0x400 - r32(camera + 0xC)); w32(lean + 4, 0x800 + r32(camera + 0x10)); w32(lean + 8, r32(camera + 0x14));
                    level = (0x429 >> (pad(P_HALVED) & 31)) - (int32_t)gte_read(32 + 7);
                    turned = 1;
                } else if (turned) {
                    level = (int32_t)(pad(P_WATER) - (r32(o + O_AT + 4) << 4)) >> 12;
                    if (water == MIRRORED) { loop = 0x8003FC88u; to_pad(P_WATER_2, (uint32_t)level << 17); }
                    else if (level + 0x16A < 0) loop = 0;
                } else {
                    int32_t high = (int32_t)(pad(P_WATER) - (pad(P_HIGH) << 4)), size = i16(r32(rec + D_MATRIX) + 0x18);
                    int over;
                    level = size ? high / size : high < 0 ? 1 : -1;
                    over = level - i16(PAD_AT + P_BOX + 2) < 0; /* all of it out of the water */
                    if (water == WET) { if (over) loop = 0; else { seen_at = two ? 0x8003D8E0u : 0x8003D730u; ready_at = two ? 0x8003D8F0u : 0x8003D740u; } }
                    else if (water == EDGED) { to_pad(P_BASE, pad(P_BASE_2)); to_pad(P_BASE_3, pad(P_BASE_2)); }
                    else {
                        to_pad(P_WATER_2, (uint32_t)level << 17);
                        if (water == ON_A_MIRROR || over) {
                            seen_at = two ? 0x8003F340u : 0x8003DC70u; ready_at = two ? 0x8003F350u : 0x8003DC80u;
                            loop = (int32_t)(((uint32_t)level << 17) - 0x1FE00000u) < 0 ? 0x8003EC88u : 0;
                        } else { loop = 0x8003FC88u; seen_at = two ? 0x8003D6CCu : 0x8003D314u; ready_at = two ? 0x8003D6DCu : 0x8003D324u; }
                    }
                }
                to_pad(P_WATER, (uint32_t)level);
                if (!loop && water == WET) { seen_at = CODE(ways[two].seen); ready_at = CODE(ways[two].ready); } /* as if it were not in the water */
            }
            if (loop && loop != 0x8003EC88u) w32(o + O_IS, r32(o + O_IS) | 0x800000);
            else {
                w32(o + O_IS, r32(o + O_IS) & 0xFF7FFFFF);
                to_pad(P_BASE, pad(P_BASE_2));
            }
            if (water != FROM_BELOW) {
                if (look == 0x8003DEF4u) to_pad(P_BACK, seen_at);
                if (look == 0x8003DEF4u && !seen()) continue; /* some are drawn without asking */
            }
            if (loop && turned) { to_pad(P_BACK_2, CODE(ways[way].upright)); upright(rec, o); }

            R[S4] = a + r32(a + 0x18);
            if (two) R[S5] = b + r32(b + 0x18);
            R[S3] = r32(rec + D_EMIT);
            i = r32(rec + D_FACES);
            R[S2] = i + 8;
            R[T0] = r32(i + 4); R[25] = R[T0] + 1;
            R[S6] = r32(rec + D_PALETTE); R[S1] = r32(rec + D_TEXTURES); R[S0] = r32(rec + D_SERIES);
            R[GP] = r32(rec + D_PACKING);
            R[S7] = (two ? 0x8003E0FC : 0x8003D0FC) + (loop && turned ? 0x2000 : 0);
            R[T1] = two ? 0x00FF00FF : 0x1FE01FE0; R[T2] = 0xFFFEFFFF;
            R[11] = R[12] = 0;
            to_pad(P_LAST, 0);
            if (two) R[SP] = 0;
#ifdef R64_SMALL
            (void)ready_at;
#else
            if (native_check) {
                colours_copied(R[S6], r32(R[S2] - 8));
                native_also = 1u << T0 | 1u << T1 | 1u << T2 | 1u << 11 | 1u << 12 | 1u << 25;
                if (!two) SPARE(COMPILED | 1u << S5);
                R[RA] = ready_at;
                native_stopped = 0;
                return loop ? loop : 0x8003CC88u;
            }
#endif
#ifdef N64
            interp_until_tick = kept_countdown;
#endif
            object_colours = r32(R[S2] - 8);
            i = (uint32_t)(!loop ? native_objects(0x8003CC88u) : loop == 0x8003DC88u ? native_cut(loop) : loop == 0x8003EC88u ? native_mirror(loop) : native_reflection(loop));
            object_colours = 0;
#ifdef N64
            kept_countdown = interp_until_tick;
#endif
            if (!i) {
#ifdef R64_SMALL
                fatal("an object asks for triangles that objects.c does not have: %08X %08X %08X", (unsigned)loop, (unsigned)R[S3], (unsigned)R[S7]);
#else
                colours_copied(R[S6], r32(R[S2] - 8));
                R[RA] = ready_at;
                if (loop) return loop;
                i = GAME(8003CC88);
                if (i != OURS) return i;
#endif
            }
        }
        a = pad(P_STACK);
        w32(R[FP] + 8, pad(P_OUT));
        for (i = 0; i < 8; i++) R[S0 + i] = r32(a + 0x10 + i * 4);
        R[24] = r32(a + 0x30); R[25] = r32(a + 0x34); R[GP] = r32(a + 0x38); R[FP] = r32(a + 0x3C);
        R[SP] = a + 0x44;
#ifndef R64_SMALL
        native_also = 0;
#endif
        SPARE(COMPILED | NO_V0);
        return R[RA] = r32(a + 0x40);
    default:
        return leave_it(pc);
    }
}
