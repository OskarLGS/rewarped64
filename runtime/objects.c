/* The objects (hero, crates, enemies), drawn by our own code: world.c does it for the scenery.
 *
 * The game prepares each object (its matrix, whether it can be seen, its fog) and then enters
 * one loop that walks the model: a list of 32-bit words, one per corner, that form strips and
 * fans of triangles. For each word it fetches a corner, projects it, and the corner makes a
 * triangle with the two before it. Triangles facing away or off the screen are dropped; the
 * rest become drawing commands hooked into the ordering table.
 *
 * Corners are packed. A model has many poses; a pose is three bytes per corner, or a stream of
 * bits with the differences from one corner to the next, and half of the time the game draws
 * the middle point between two poses. A corner used again later is kept in one of some 80
 * places of the scratchpad. The original keeps it as it is in the model and projects it at
 * every use; ours also keeps the projected one.
 *
 * This replaces that loop, so it starts with the registers the preparation has left:
 * gp = how the corners are packed (0: plain bytes), s4 and s5 = the one or two poses,
 * s2 = the rest of the list and t0 = its first word, s6 = colours, s1 = textures,
 * s0 = animated textures, s7 and s3 = the routines to fetch a corner and to write a command,
 * fp = the drawing block (the ordering table is at +20). Two poses use sp as data as well. If it does not know one of those two
 * routines it answers "not mine" and the translated loop runs. The commands and the table are
 * the same, word for word: with native_check both run at every call and are compared. */
#include <stdio.h>
#include <string.h>
#include "r64.h"

/* A word of a command or of the table: always main memory, so without mem_w32's questions. */
#define PUT(a, v) ram_w32(MEM_AT(a), v)

/* The routines the registers may point to, from the start of the loop. The same in every disc. */
enum { ONE_POSE = 0x474, TWO_POSES = 0x1474, NORMAL = 0x3E30, TWO_BASES = 0x3E14, SILHOUETTE = 0x2F90, SHINY = 0xE14, SHINY_2 = 0x1C40 };
enum { SLOTS = 0x800 };
enum { T3 = 11, T4, S0 = 16, S1, S2, S3, S4, S5, S6, S7, T9 = 25 }; /* the other registers' names are in r64.h */

/* The scratchpad, by offset. Read in place: colours and kept corners share the same stretch. */
#define PAD(o) (scratch + ((o) & 0x3FC))
enum { P_OUT = 0x14, P_TIME = 0x1C, P_RETURN = 0x68, P_FLAGS = 0xE8, P_BASE = 0xF0, P_BASE_2 = 0xF4, P_BASE_3 = 0xF8,
       P_LAST = 0x110, P_ORIGIN = 0x118, P_KEPT = 0x140 };

enum { LEFT_FETCH, LEFT_EMIT, LEFT_OTHER, LEFT_REASONS };
static struct { uint32_t at; unsigned long n; } unknown[8]; /* the command routines it did not know */
static unsigned long n_calls, n_wrong, n_left[LEFT_REASONS], n_corners, n_projected, n_triangles, n_drawn;

typedef struct { uint32_t at, bits, last; int used; } Pose; /* a pose being read: next word, bits in hand, the last corner; used: 0 = none in hand, -31 = 31 */
typedef struct { uint32_t xy, z; } Screen;                  /* a projected corner */

static Pose pose[2];
static struct { uint32_t packing, colors, mask, origin_xy, origin_z; int poses; } model;
static Screen kept[128];          /* the projected side of the kept corners, by place */
static uint32_t kept_in[128], now; /* the call each was projected in: those of earlier objects do not count */

/* The next n bits of a pose, signed. */
static uint32_t take(Pose *p, uint32_t n)
{
    uint32_t v = p->bits;
    int used = p->used + (int)n;
    if (used > 0) {
        uint32_t next = mem_r32(p->at);
        p->at += 4;
        v |= next >> (n - (uint32_t)used);
        p->bits = next << used;
        used -= 32;
    } else p->bits = v << n;
    p->used = used;
    return (uint32_t)((int32_t)v >> (32 - n));
}

/* The next corner of a pose, as bytes x, z, y from the lowest. */
static uint32_t next_corner(Pose *p, uint32_t how)
{
    uint32_t n, x, y, z, last = p->last;
    if (!model.packing) {
        x = mem_r8(p->at) | mem_r8(p->at + 1) << 8 | mem_r8(p->at + 2) << 16;
        p->at += 3;
        return x;
    }
    /* how: for each of x, y, z, how many bits (less one) and what to add to the difference. 8 bits are not a difference */
    n = (how >> 6 & 7) + 1; x = take(p, n); if (n != 8) x += (uint32_t)((int32_t)how >> 25) * 2 + last;
    n = (how >> 3 & 7) + 1; y = take(p, n); if (n != 8) y += (how >> 17) + (last >> 16);
    n = (how & 7) + 1;      z = take(p, n); if (n != 8) z += (how >> 9) + (last >> 8);
    return p->last = (last & 0xFF000000) | (x & 255) | (z & 255) << 8 | (y & 255) << 16;
}

/* The corner that a word of the list asks for, projected. */
static Screen corner(uint32_t word)
{
    uint32_t place = word >> 16 & 0x7F, xy, z;
    uint8_t *in = PAD(P_KEPT + 8 * place), *in_z = PAD(P_KEPT + 4 + 8 * place);

    n_corners++;
    if (word & 0x04000000) {
        if (kept_in[place] == now) return kept[place];
        xy = ram_r32(in);
        z = ram_r32(in_z);
    } else {
        uint32_t how = 0, a, b;
        if (model.packing) { how = mem_r32(model.packing); model.packing += 4; }
        a = next_corner(&pose[0], how);
        if (model.poses == 1) {
            xy = a << 5 & model.mask;
            z = a >> 3 & 0x1FE0;
        } else {
            b = next_corner(&pose[1], how);
            xy = ((a & model.mask) + (b & model.mask)) << 4;
            z = ((a & 0xFF00) + (b & 0xFF00)) >> 4;
        }
        xy = (xy + model.origin_xy) & 0xFFFEFFFFu; /* x and y added in one go, carry and all */
        z += model.origin_z;
        ram_w32(in, xy);
        ram_w32(in_z, z);
    }
    n_projected++;
    gte_write(0, xy);
    gte_write(1, z);
    gte_command(0x4A180001); /* RTPS */
    kept[place].xy = gte_read(14);
    kept[place].z = gte_read(19);
    kept_in[place] = now;
    return kept[place];
}

static uint32_t color(uint32_t i, uint32_t copied) /* the first colours of a model are copied to the scratchpad */
{
    return copied ? ram_r32(PAD(P_KEPT + 4 * i)) : mem_r32(model.colors + 4 * i);
}

/* Which texture a word of the list asks for; 0 = none. */
static uint32_t texture(uint32_t word, uint32_t series, uint32_t time)
{
    uint32_t tex = word & 0xFF, k;
    if (word & 0x100) do { /* animated: which picture of the series is on now. It may be another series */
        k = mem_r32(series + 4 * tex);
        tex = (k + (((time >> (k >> 26 & 31)) + (k >> 19)) & (k >> 12 & 0x7F))) & 0x7FF;
    } while (k & 0x800);
    return tex;
}

/* Polished things. The model gives a direction instead of a colour; turned to face the light it
 * says how much of the far colour to mix in, plus a white glint from a table. side < 0: seen from behind. */
static uint32_t shine(uint32_t direction, int32_t side, uint32_t fog, uint32_t glints)
{
    uint32_t mix, glint = 0, v, sum = 0;
    int32_t z, i;
    for (i = 0; i < 3; i++) gte_write(9 + i, (uint32_t)((int32_t)(int8_t)(direction >> 8 * i) * 32));
    gte_command(0x4A4BE012); /* MVMVA: by the light matrix */
    mix = ((gte_read(9) + 0x1000) * 7 + 0x2000) >> 4;
    z = (int32_t)gte_read(11) >> 3;
    if (side < 0) mix >>= 1;
    mix -= fog;
    gte_write(8, (int32_t)mix < 0 ? 0 : mix);
    gte_command(0x4A780010); /* DPCS */
    z = (z < 0 ? -z : z) - 0x180;
    if (z >= 0) glint = mem_r8(glints + (z < 0x80 ? (uint32_t)z : 0x7F));
    if (side < 0) glint >>= 3;
    v = gte_read(22);
    for (i = 0; i < 24; i += 8) {
        uint32_t one = (v >> i & 255) + glint;
        sum |= (one > 255 ? 255 : one) << i;
    }
    return sum;
}

/* Returns 0, having changed nothing, if this call is not one it knows how to do. */
static int draw(uint32_t start)
{
    const uint32_t *r = cpu.r;
    uint32_t emit = r[S3] - start, fetch = r[S7] - start, word = r[T0], list = r[S2], table = r[FP] + 0x20, out = ram_r32(PAD(P_OUT));
    uint32_t flags = ram_r32(PAD(P_FLAGS)), fog = flags & 0xFFFF, time = ram_r32(PAD(P_TIME)), base = ram_r32(PAD(P_BASE)), color_1 = 0, color_2 = 0, color_3 = 0;
    int32_t average = (int16_t)gte_read(32 + 29); /* ZSF3, a third in the coprocessor's terms */
    Screen a = { 0, 0 }, b = a, c = a;
    uint32_t glints = 0, edge = mem_r32(start + 0xB0) << 16 | (mem_r32(start + 0xB4) & 0xFFFF); /* the screen's far corner, written in the loop's code: Europe's is lower down */
    int i;

    if (fetch != ONE_POSE && fetch != TWO_POSES) { n_left[LEFT_FETCH]++; return 0; }
    if (emit != NORMAL && emit != TWO_BASES && emit != SILHOUETTE && emit != SHINY && emit != SHINY_2) {
        for (i = 0; i < 7 && unknown[i].n && unknown[i].at != emit; i++) ;
        unknown[i].at = emit; unknown[i].n++; n_left[LEFT_EMIT]++;
        return 0;
    }
    /* a load still on its way, or two poses that do not start at the same byte of a word (the original would read them wrong) */
    if (interp_load_reg || (fetch == TWO_POSES && ((r[S4] ^ r[S5]) & 3))) { n_left[LEFT_OTHER]++; return 0; }

    model.packing = r[GP];
    model.colors = r[S6];
    model.mask = r[T1];
    model.poses = fetch == ONE_POSE ? 1 : 2;
    model.origin_xy = ram_r32(PAD(P_ORIGIN));
    model.origin_z = ram_r32(PAD(P_ORIGIN + 4));
    for (i = 0; i < 2; i++) {
        pose[i].at = r[S4 + i];
        pose[i].bits = r[i ? SP : T3];
        pose[i].used = (int)r[T4];
        pose[i].last = ram_r32(PAD(P_LAST + 4 * i));
    }
    if (emit == SHINY || emit == SHINY_2) { /* where the table of glints is: an address in two instructions (lui, addiu) */
        uint32_t at = start + (emit == SHINY ? 0xEE8 : 0x1D14);
        glints = (mem_r32(at) << 16) + (uint32_t)(int16_t)mem_r32(at + 4);
    }
    if (!++now) { memset(kept_in, 0, sizeof kept_in); now = 1; }

    if (r[T9]) for (;;) {
        int32_t side;
        uint32_t tex, all, some, depth, slot, *w, words[9], len, k;

        if (word & 0x80000000) { /* a new strip: its first three corners */
            if (word == 0xFFFFFFFF) break;
            a = corner(word);                                     color_1 = color(word >> 9 & 0x7F, word & 0x08000000);
            k = mem_r32(list);     b = corner(k);                 color_2 = color(k >> 9 & 0x7F, k & 0x08000000);
            k = mem_r32(list + 4); c = corner(k);                 color_3 = color(k >> 9 & 0x7F, k & 0x08000000);
            list += 8;
        } else if (word >> 16) { /* one more corner; in a fan the first one stays */
            if (!(word & 0x40000000)) { a = b; color_1 = color_2; }
            b = c; color_2 = color_3;
            c = corner(word); color_3 = color(word >> 9 & 0x7F, word & 0x08000000);
        } else { /* other colours for the last two corners */
            color_1 = color_2 = color(word >> 9 & 0x7F, word & 1);
            color_3 = color(word >> 2 & 0x7F, word & 2);
            goto next;
        }

        n_triangles++;
        { /* which way does it face? Most are seen from one side only */
            int32_t ax = (int16_t)a.xy, ay = (int32_t)a.xy >> 16, bx = (int16_t)b.xy, by = (int32_t)b.xy >> 16, cx = (int16_t)c.xy, cy = (int32_t)c.xy >> 16;
            int32_t area = ax * (by - cy) + bx * (cy - ay) + cx * (ay - by);
            side = (int32_t)((uint32_t)area ^ flags ^ word << 2);
            if ((word & 0x10000000) && (!area || side <= 0)) goto next;
        }
        /* outside: every corner left of, above, right of or below the screen. Both coordinates in one subtraction */
        all = a.xy & b.xy & c.xy;
        some = (a.xy - edge) | (b.xy - edge) | (c.xy - edge);
        if ((all | ~some) & 0x80008000u) goto next;
        n_drawn++;

        if (emit == SILHOUETTE) { /* the shape alone, for the shadow: one colour, no depth */
            slot = table;
            words[0] = 0x20204088; words[1] = a.xy; words[2] = b.xy; words[3] = c.xy;
            len = 4;
        } else {
            uint32_t c1 = color_1, c2 = color_2, c3 = color_3;
            if (emit == TWO_BASES) base = ram_r32(PAD((int32_t)(word << 6) > 0 ? P_BASE_2 : P_BASE_3));
            depth = base - ((uint32_t)average * (a.z + b.z + c.z) >> 17);
            slot = table + 4 * ((int32_t)depth < 0 ? 0 : depth >= SLOTS ? SLOTS - 1 : depth);
            if (glints) {
                uint32_t t, uv, code = 0x24000000, blend = 0x600000; /* opaque */
                tex = texture(word, r[S0], time);
                t = r[S1] + 12 * tex - 12; uv = mem_r32(t + 4);
                if (emit == SHINY) {
                    slot -= side < 0 ? 8 : 0;
                    if (!(uv & 0x600000) && side >= 0) { code = 0x26000000; blend = 0x200000; }
                } else { /* glass: both faces are drawn, the far one subtracts */
                    slot -= side < 0 ? 0x28 : 0;
                    if (!(uv & 0x600000)) { code = 0x26000000; blend = side < 0 ? 0x400000 : 0x200000; }
                    else if ((word & 0x10000000) && side < 0) goto next;
                }
                words[0] = code | shine(c1, side, fog, glints); words[1] = a.xy; words[2] = mem_r32(t);
                words[3] = b.xy; words[4] = uv | blend; words[5] = c.xy; words[6] = mem_r32(t + 8);
                len = 7;
                goto link;
            }
            if (fog && !(word & 0x01000000)) {
                gte_write(20, c1); gte_write(21, c2); gte_write(22, c3);
                gte_write(8, fog);
                gte_command(0x4AF8002A); /* DPCT */
                c1 = gte_read(20); c2 = gte_read(21); c3 = gte_read(22);
            }
            tex = texture(word, r[S0], time);
            w = words;
            if (!tex) {
                *w++ = c1 | 0x30000000; *w++ = a.xy; *w++ = c2; *w++ = b.xy; *w++ = c3; *w++ = c.xy;
            } else {
                uint32_t t = r[S1] + 12 * tex - 12, uv = mem_r32(t + 4);
                *w++ = c1 | ((uv & 0x600000) == 0x600000 ? 0x34000000 : 0x36000000); *w++ = a.xy; *w++ = mem_r32(t);
                *w++ = c2; *w++ = b.xy; *w++ = uv;
                *w++ = c3; *w++ = c.xy; *w++ = mem_r32(t + 8);
                gpu_ready(words, 3);
            }
            len = (uint32_t)(w - words);
        }
    link:
        about_to_fill(MEM_AT(out), 4 + 4 * len);
        PUT(out, mem_r32(slot) | len << 24);
        PUT(slot, out & 0xFFFFFF);
        for (k = 0; k < len; k++) PUT(out + 4 + 4 * k, words[k]);
        out += 4 + 4 * len;
    next:
        word = mem_r32(list);
        list += 4;
    }
    ram_w32(PAD(P_OUT), out);
    /* with two poses nobody clears the second one's last corner before the next object */
    if (r[GP]) for (i = 0; i < model.poses; i++) ram_w32(PAD(P_LAST + 4 * i), pose[i].last);
    cpu.r[RA] = ram_r32(PAD(P_RETURN));
    return 1;
}

/* All that this code leaves behind and the original may leave different: the processor's
 * registers, the scratchpad, the 3D coprocessor. */
typedef struct { uint32_t r[32], hi, lo, gte[64]; uint8_t pad[sizeof scratch]; } Rest;
static void rest_get(Rest *s)
{
    int i;
    memcpy(s->r, cpu.r, sizeof s->r); s->hi = cpu.hi; s->lo = cpu.lo;
    for (i = 0; i < 64; i++) s->gte[i] = gte_read(i);
    memcpy(s->pad, scratch, sizeof scratch);
}
static void rest_put(const Rest *s)
{
    int i;
    memcpy(cpu.r, s->r, sizeof s->r); cpu.hi = s->hi; cpu.lo = s->lo;
    for (i = 0; i < 64; i++) if (i != 15 && i != 28 && i != 29 && i != 31) gte_write(i, s->gte[i]); /* not copies of others */
    memcpy(scratch, s->pad, sizeof scratch);
}

/* Called by the translated code on entering the loop. 1 = done, go on at ra.
 * With native_check the original runs too and the results are compared: the commands, the table,
 * where the next command goes, the kept corners. The commands and the table that stay are the
 * original's; the rest that stays is ours, so if the game still needed something we do not leave,
 * the session would go another way. (Measured: with ours or with the original's in place, main
 * memory ends equal to the last word over the reference session.) */
int native_objects(uint32_t start)
{
    enum { ROOM = 0x18000 };
    static uint32_t ours[ROOM / 4], table[2][SLOTS + 10];
    static Rest before, after;
    static int busy;
    uint32_t first, end, at, a, bad = 0, mine = 0, theirs = 0;

    if (busy) return 0;
    n_calls++;
    if (!native_check) return draw(start);

    at = cpu.r[FP] + 0x20 - 40; /* what is seen from behind goes up to ten places farther, without looking where the table ends */
    for (a = 0; a < SLOTS + 10; a++) table[0][a] = mem_r32(at + 4 * a);
    rest_get(&before);
    first = ram_r32(PAD(P_OUT));
    if (!draw(start)) return 0;
    end = ram_r32(PAD(P_OUT));
    if (end - first > ROOM) fatal("no room for the check of an object");
    for (a = first; a < end; a += 4) { ours[(a - first) / 4] = mem_r32(a); mem_w32(a, 0xDEADBEEF); }
    for (a = 0; a < SLOTS + 10; a++) { table[1][a] = mem_r32(at + 4 * a); mem_w32(at + 4 * a, table[0][a]); }
    rest_get(&after);
    rest_put(&before);

    busy = 1;
    ram_w32(PAD(P_RETURN), RETURN_TO_HOST);
    interp_run(start, ~0ull);
    interp_flush_load();
    busy = 0;
#define COMPARE(where, x, y) if (!bad && (x) != (y)) { bad = (where); mine = (x); theirs = (y); }
    COMPARE(0x1F800000 + P_OUT, end, ram_r32(PAD(P_OUT)));
    for (a = first; a < end; a += 4) COMPARE(a, ours[(a - first) / 4], mem_r32(a));
    for (a = 0; a < SLOTS + 10; a++) COMPARE(at + 4 * a, table[1][a], mem_r32(at + 4 * a));
    for (a = P_LAST; a < 0x400; a = a == P_LAST + 4 ? P_KEPT : a + 4) COMPARE(0x1F800000 + a, ram_r32(after.pad + a), ram_r32(PAD(a)));
    if (bad && n_wrong++ < 10) printf("native object differs at %08X: %08X, the original says %08X (frame %lu, commands from %08X, table at %08X, object %08X)\n",
                                      (unsigned)bad, (unsigned)mine, (unsigned)theirs, hw_frames, (unsigned)first, (unsigned)at, (unsigned)start);
    rest_put(&after);
    return 1;
}

void native_objects_report(void)
{
    int i;
    if (!native_on) return;
    printf("native objects: %lu calls, %lu left to the translated loop (%lu another way to fetch corners, %lu another command, %lu other), %s%lu different\n",
           n_calls, n_left[LEFT_FETCH] + n_left[LEFT_EMIT] + n_left[LEFT_OTHER], n_left[LEFT_FETCH], n_left[LEFT_EMIT], n_left[LEFT_OTHER], native_check ? "" : "not compared, ", n_wrong);
    printf("native objects: %lu triangles, %lu drawn; %lu corners, %lu projected\n", n_triangles, n_drawn, n_corners, n_projected);
    for (i = 0; i < 8 && unknown[i].n; i++) printf("native objects: command routine at %+d left %lu times\n", (int)(int32_t)unknown[i].at, unknown[i].n);
}
