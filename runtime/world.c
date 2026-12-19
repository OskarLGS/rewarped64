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
 * It knows the two ways of drawing seen in play: plain, and with a ripple (water). For the
 * others it answers "not mine" and the translated routine runs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r64.h"

int native_on, native_check;
static unsigned long n_calls, n_left, n_wrong;

/* Places inside the routine, from its start. The parameters hold pointers to them: that is
 * how the game chooses an effect. The same in every disc, wherever the routine is. */
enum { LINK_SORTED = 0x678, LINK_BACKDROP = 0x6CC, LINK_FREE = 0x740, TRI = 0x770, TRI_COLOR = 0x890, QUAD = 0x9EC, QUAD_2 = 0x9F4,
       QUAD_COLOR = 0xB64, RIPPLE_TRI = 0xD8C, RIPPLE_TRI_COLOR = 0xE18, RIPPLE_QUAD = 0xE50, RIPPLE_QUAD_COLOR = 0xF00, RIPPLE_SETUP = 0xF44 };
enum { PAD = 0x1F800000, SLOTS = 0x800 };
enum { GTE_TR = 32 + 5, GTE_ZSF3 = 32 + 29, GTE_ZSF4 = 32 + 30 };

typedef struct { uint32_t xy, z, tris, quads, verts, colors, info, coords; } Section; /* a piece of scenery: where it is, and its tables */
typedef struct { uint32_t key, xy, color; uint32_t z; } Corner;                         /* a projected corner */
enum { CORNERS = 1024 };
static Corner corners[CORNERS];
static uint32_t stamp; /* the call number, in the upper half of the key: corners of earlier pictures do not count */

static struct { int on; uint32_t time, phase, amount, color, sine; } ripple;

/* An address in two consecutive instructions (lui, addiu). */
static uint32_t address_at(uint32_t a) { return (mem_r32(a) << 16) + (uint32_t)(int16_t)mem_r32(a + 4); }

/* A corner of the water moves up and down and back and forth along a sine table; which
 * part of the wave it is in depends on where it stands and on the time. */
static void move(uint32_t *xy, uint32_t *z)
{
    int32_t t = (int32_t)(*z + ripple.phase + *xy) >> 2;
    uint32_t o;
    int up, deep;
    t = (t & 0x20) ? -(int32_t)((uint32_t)t + ripple.time) : (int32_t)((uint32_t)t + ripple.time);
    o = (uint32_t)(t & 31) << 7;
    if (!(t & 16)) {
        deep = (int32_t)(mem_r16(ripple.sine - o + 0x800) << 16) >> ripple.amount;
        up = (int32_t)(mem_r16(ripple.sine + o) << 16) >> ripple.amount;
    } else {
        deep = -((int32_t)(mem_r16(ripple.sine + o - 0x800) << 16) >> ripple.amount);
        up = (int32_t)(mem_r16(ripple.sine - o + 0x1000) << 16) >> ripple.amount;
    }
    if (t & 32) { deep = -deep; up = -up; }
    *xy += (uint32_t)up;
    *z += (uint32_t)deep;
}

static const Corner *corner(const Section *s, uint32_t section, uint32_t i)
{
    uint32_t key = stamp | section << 12 | i, a, b, xy, z;
    Corner *c = &corners[(i ^ section << 7) & (CORNERS - 1)];
    if (c->key == key) return c;
    a = mem_r32(s->verts - 4 - 4 * i);  /* y, effects, x, colour: 12 + 4 + 12 + 4 bits */
    b = mem_r16(s->verts + 2 * i);      /* z, colour: 12 + 4 bits */
    xy = (((a & 0xFFF0FFF0u) >> 2) + s->xy) & 0xFFFEFFFFu; /* x and y added in one go, carry and all */
    z = (uint32_t)(int16_t)(((b & 0xFFF0) >> 2) + s->z);
    if (ripple.on && (a & 0x40000)) move(&xy, &z);
    gte_write(0, xy);
    gte_write(1, z);
    gte_command(0x4A180001); /* RTPS */
    c->key = key;
    c->xy = gte_read(14);
    c->z = gte_read(19);
    c->color = ripple.on && ripple.color && (a & 0x80000) ? ripple.color
             : mem_r32(s->colors + ((b & 15) << 2 | (a >> 6 & 0xC00) | (a << 6 & 0x3C0)));
    return c;
}

/* Where a polygon's texture is, for how far it is: its place in the table of texture coordinates. */
static uint32_t texture(const Section *s, uint32_t tex, uint32_t depth, uint32_t detail, uint32_t time)
{
    uint32_t i = tex & 0x7FF, e;
    if (tex & 0x800) {
        e = mem_r32(s->info + 4 * i);
        if (!(e >> 31)) { /* animated: which picture of the series is on now */
            i = (e + (((time >> (e >> 26 & 31)) + (e >> 19)) & (e >> 12 & 0x7F))) & 0x7FF;
            if (!(e & 0x800)) return s->coords + 12 * i - 12;
            e = mem_r32(s->info + 4 * i);
        }
        /* four sizes of the same texture, the smaller ones for farther away */
        i = (e & 0x7FF) + ((e >> (mem_r8(PAD + 0xD0 + (depth >> (detail & 31))) & 31)) & 3);
    }
    return s->coords + 12 * i - 12;
}

/* Returns 0, having changed nothing, if this call is not one it knows how to do. */
static int draw(uint32_t start)
{
    uint32_t list = cpu.r[A0], ctx = cpu.r[A1], par = cpu.r[A2], time = cpu.r[A3];
    uint32_t table = ctx + 0x20, slot = table + 4 * (SLOTS - 1), out, head = 0x00FFFFFF, link, detail, a, i;
    int32_t n = (int16_t)mem_r16(list);
    uint32_t tri = mem_r32(par + 0x18) - start, quad = mem_r32(par + 0x1C) - start, tri_color = mem_r32(par + 0x20) - start, quad_color = mem_r32(par + 0x24) - start;
    Section sec[8];

    link = mem_r32(par + 0x28) - start;
    if (n < 2 || (link != LINK_SORTED && link != LINK_BACKDROP && link != LINK_FREE)) return 0;
    if (tri == TRI && (quad == QUAD || quad == QUAD_2) && tri_color == TRI_COLOR && quad_color == QUAD_COLOR) ripple.on = 0;
    else if (tri == RIPPLE_TRI && quad == RIPPLE_QUAD && tri_color == RIPPLE_TRI_COLOR && quad_color == RIPPLE_QUAD_COLOR && mem_r32(par + 0x14) - start == RIPPLE_SETUP) ripple.on = 1;
    else return 0;

    for (i = 0; i < 64; i++) ((uint32_t *)sec)[i] = mem_r32(PAD + 0x280 + 4 * i);
    /* What later code may expect the routine to have set: no translation, the two depth scales, its tables in the scratchpad. */
    for (i = 0; i < 3; i++) gte_write(GTE_TR + (int)i, 0);
    gte_write(GTE_ZSF3, 0x555);
    gte_write(GTE_ZSF4, 0x400);
    a = mem_r32(par);
    for (i = 0; i < 3; i++) mem_w32(PAD + 0xC0 + 4 * i, (uint32_t)((int32_t)mem_r32(a + 4 * i) >> 8));
    mem_w32(PAD + 0x1C, time);
    mem_w32(PAD + 0x22C, detail = mem_r32(par + 0x30));
    if (ripple.on) {
        mem_w32(PAD + 0xCC, ripple.phase = (uint32_t)((int32_t)mem_r32(PAD + 0xC0) >> 2) + (uint32_t)((int32_t)mem_r32(PAD + 0xC8) >> 2));
        mem_w32(PAD + 0x1A8, ripple.color = mem_r32(par + 0x360) & 0xFFFFFF);
        mem_w32(PAD + 0xF0, i = mem_r32(par + 0x40));
        mem_w32(PAD + 0x60, ripple.amount = mem_r32(par + 0x44));
        ripple.amount &= 31;
        ripple.time = (uint32_t)((int32_t)time >> (i & 31));
        ripple.sine = address_at(start + 0xCBC);
    }
    a = address_at(start + 0x100);
    for (i = 0; i < 8; i++) mem_w32(PAD + 0xD0 + 4 * i, mem_r32(a + 4 * i));
    if (!(stamp += 1u << 15)) { memset(corners, 0, sizeof corners); stamp = 1u << 15; }

    out = mem_r32(ctx + 8);
    mem_w32(slot, head);
    for (; n > 0; n--) { /* from the nearest to the farthest */
        uint32_t item = mem_r16(list + 2 + 2 * (uint32_t)n), number = item >> 13, shape = item >> 11 & 3, v[4], tex, p, q, all, some, depth, at, len, *w, words[12];
        const Section *s = &sec[number];
        const Corner *c[4];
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
            /* copied: a later corner may take this one's place in the cache */
            static Corner mine[4];
            mine[k] = *corner(s, number, v[k]);
            c[k] = &mine[k];
            all &= c[k]->xy;
            some |= c[k]->xy - 0x00D90200u; /* the screen's far corner, both coordinates in one subtraction */
            depth += c[k]->z;
        }
        /* outside: every corner left of, above, right of or below the screen */
        if (((all | ~some) & 0x80008000u)) continue;
        depth = (depth * (corners_n == 4 ? 0x400u : 0x555u)) >> 15;
        at = table + 4 * (depth < 0x770 ? 0x770 - depth : 0);

        /* the command: colour, place and, if textured, texture coordinates of each corner */
        w = words;
        if (!tex) {
            for (k = 0; k < corners_n; k++) { *w++ = c[k]->color; *w++ = c[k]->xy; }
            words[0] |= corners_n == 4 ? 0x38000000u : 0x30000000u;
        } else {
            uint32_t uv[4], t = texture(s, tex, depth, detail, time);
            uv[0] = mem_r32(t); uv[1] = mem_r32(t + 4); uv[2] = mem_r32(t + 8); uv[3] = uv[2] >> 16;
            if (shape == 2) {
                uv[0] = (uv[0] & 0xFFFF0000u) | (uv[1] & 0xFFFF);
                uv[1] = (uv[1] & 0xFFFF0000u) | (uv[2] & 0xFFFF);
                uv[2] = uv[3];
            }
            for (k = 0; k < corners_n; k++) { *w++ = c[k]->color; *w++ = c[k]->xy; *w++ = uv[k]; }
            words[0] |= (corners_n == 4 ? 0x3C000000u : 0x34000000u) | ((uv[1] & 0x600000) == 0x600000 ? 0 : 0x02000000u);
        }
        len = (uint32_t)(w - words);

        /* into the table */
        if (link == LINK_SORTED) { /* the list's order rules: never nearer than the one before. The table is made as we go */
            while (slot > at) { head = slot & 0xFFFFFF; slot -= 4; if (slot != at) mem_w32(slot, head); }
            mem_w32(out, head | len << 24);
            mem_w32(slot, head = out & 0xFFFFFF);
        } else {
            if (link == LINK_BACKDROP) { /* the first section goes behind everything (it looks at the next item's: the original does) */
                if (!(mem_r16(list + 2 * (uint32_t)n) >> 13)) at = table;
                else { if (at < slot) slot = at; at = slot; }
            }
            mem_w32(out, mem_r32(at) | len << 24);
            mem_w32(at, out & 0xFFFFFF);
        }
        for (k = 0; k < len; k++) mem_w32(out + 4 + 4 * k, words[k]);
        out += 4 + 4 * len;
    }
    if (link == LINK_SORTED) while (slot > table) { slot -= 4; mem_w32(slot, (slot + 4) & 0xFFFFFF); }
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
    uint32_t ctx = cpu.r[A1], ra = cpu.r[RA], first, a, bad = 0;

    if (busy) return 0;
    n_calls++;
    if (!native_check) { if (draw(start)) return 1; n_left++; return 0; }

    if (!before) { before = malloc(RAM_SIZE + sizeof scratch); ours = malloc(RAM_SIZE); }
    if (!before || !ours) fatal("no memory for the check");
    memcpy(before, ram, RAM_SIZE); memcpy(before + RAM_SIZE, scratch, sizeof scratch);
    first = mem_r32(ctx + 8);
    if (!draw(start)) { n_left++; return 0; }
    memcpy(ours, ram, RAM_SIZE);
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
    for (a = ctx + 0x20; !bad && a < ctx + 0x20 + 4 * SLOTS; a += 4) if (OURS(a) != mem_r32(a)) bad = a;
    if (bad && n_wrong++ < 10) printf("native scenery differs at %08X: %08X, the original says %08X (frame %lu, commands from %08X, table at %08X)\n",
                                      (unsigned)bad, (unsigned)OURS(bad), (unsigned)mem_r32(bad), hw_frames, (unsigned)first, (unsigned)(ctx + 0x20));
    return 1;
}

void native_report(void)
{
    if (native_on) printf("native scenery: %lu calls, %lu left to the translated routine, %s%lu different\n", n_calls, n_left, native_check ? "" : "not compared, ", n_wrong);
}
