/* The lists of what can be seen (USA 80039E3C and 8003A234). For each place along its paths a zone of a level knows
 * which of its polygons can be seen and in what order to draw them, and since the list hardly changes from a place to
 * the next, the level only keeps the changes. The first function goes forwards, from the list of one place to the
 * next one's; the second one backwards.
 *
 * A list is a number of entries (16 bits), two bytes of nothing, and the entries. The changes (a0) are three lists one
 * after the other: what to take out, what to put in (the other way round when going backwards), and which entries change
 * places or the way they are drawn; their ends are the first four numbers. In the first two the changes come in groups: a place, how many, and the entries. The
 * third is of numbers packed in several ways, by their top bits.
 *
 * Hand-written in the original, with its copying unrolled in all the ways two places can be aligned; ours copies one
 * entry after another. It leaves its caller's registers in the scratchpad: ours too, since that is compared. */
#include "parts.h"

/* The first game's (docs/12): inside a group, the top bit of an entry says that its place is one further than the
 * other's; and no change of the way an entry is drawn. */
#ifndef R64_FIRST_GAMES
#define OLD 0
#elif !defined R64_SMALL
static int old;
#define OLD old
#elif defined R64_OLD_PAGES
#define OLD 1
#else
#define OLD 0
#endif

typedef struct { uint32_t at, end, place; int32_t n; uint32_t entry; } Group; /* the place of an ended one is past any list */

static void next(Group *g)
{
    int in_the_middle = OLD;
    if (--g->n <= 0) {
        in_the_middle = 0;
        uint32_t head = mem_r16(g->at);
        g->at += 2;
        g->n = 0; g->place = 0xFFFF00;
        if (!((int32_t)g->at < (int32_t)g->end) || head == 0xFFFF) return;
        g->place = head & 0xFFF; g->n = (int32_t)(head >> 12) + 1;
    }
    g->entry = mem_r16(g->at);
    if (in_the_middle) g->place += g->entry >> 15;
    g->at += 2;
}

/* from: the list as it is; to: the one that is made. */
static uint32_t changed(uint32_t changes, uint32_t from, uint32_t to, int back)
{
    uint32_t split = changes + mem_r16(changes + 4) * 2 + 4, n = 0;
    Group first = { changes + 8, split, 0, 0, 0 }, second = { split, changes + mem_r16(changes + 6) * 2 + 4, 0, 0, 0 }, in = back ? first : second, out = back ? second : first;
    int32_t i = 0, taken = 0, put = 0, count = (int32_t)mem_r16(from), until_in, until_out, run;

    from += 4; to += 4;
    next(&out); next(&in);
    while (i < count || in.n > 0 || out.n > 0) {
        until_out = (int32_t)out.place - i + (back ? taken : -1); /* the places are of the list before, or of the one after */
        until_in = (int32_t)in.place - i + taken - (back ? put + 1 : 0);
        if (i < count && out.n > 0 && !until_out) { taken++; i++; next(&out); continue; }
        if (in.n > 0 && !until_in) { mem_w16(to + n++ * 2, OLD ? in.entry & 0x7FFF : in.entry); put++; next(&in); continue; }
        if (i >= count) continue;
        run = until_out < until_in ? until_out : until_in;
        if (run >= count - i - 1) run = count - i - 1;
        if (run < 2) run = 1;
        for (; run; run--) mem_w16(to + n++ * 2, mem_r16(from + (uint32_t)i++ * 2));
    }
    return n;
}

static void swapped(uint32_t list, uint32_t a, uint32_t apart)
{
    uint32_t p = list + 4 + a * 2, q = p + (apart + 1) * 2, v = mem_r16(p);
    mem_w16(p, mem_r16(q)); mem_w16(q, v);
}
static void drawn_otherwise(uint32_t list, uint32_t what) { uint32_t p = list + 4 + (what & 0x7FF) * 2; mem_w16(p, mem_r16(p) ^ (what & 0x1800)); }

static void registers_kept(void) { uint32_t i; for (i = 0; i < 16; i++) w32(0x1F800000 + i * 4, R[S0 + i]); }

int list_forwards(void)
{
    uint32_t changes = R[A0], to = R[A2], at = changes + mem_r16(changes + 6) * 2 + 4, end = changes + mem_r16(changes) * 2 + 4, w, a = 0, n;

    registers_kept();
    n = changed(changes, R[A1], to, 0);
    for (; (int32_t)at < (int32_t)end; ) {
        w = mem_r16(at);
        at += 2;
        if (w == 0xFFFF) break;
        if (w & 0x8000) swapped(to, a = w & 0x7FF, w >> 11 & 15);
        else if (w & 0x4000) swapped(to, a += w >> 5 & 0x1FF, (w & 0x1F) + 16); /* counted from the one before */
        else if (!OLD && (w & 0x2000)) { a = w & 0x7FF; drawn_otherwise(to, w); }
        else { swapped(to, a = w & 0xFFF, mem_r16(at) & 0xFFF); at += 2; }
    }
    mem_w16(to, n);
    R[V0] = n;
    SPARE(COMPILED);
    return 1;
}

int list_backwards(void)
{
    uint32_t changes = R[A0], from = R[A1], first = changes + mem_r16(changes + 6) * 2 + 4, at = changes + mem_r16(changes) * 2 + 2, w, before, n;

    registers_kept();
    while ((int32_t)at >= (int32_t)first) { /* the same from the last to the first, before the rest */
        w = mem_r16(at);
        at -= 2;
        if (w == 0xFFFF) continue;
        if (w & 0x8000) swapped(from, w & 0x7FF, w >> 11 & 15);
        else if (w & 0x4000) {
            before = mem_r16(at);
            before = before & (OLD ? 0x8000 : 0xE000) ? before & 0x7FF : mem_r16(at - 2) & 0xFFF;
            swapped(from, before + (w >> 5 & 0x1FF), (w & 0x1F) + 16);
        } else if (!OLD && (w & 0x2000)) drawn_otherwise(from, w);
        else { swapped(from, mem_r16(at) & 0xFFF, w & 0xFFF); at -= 2; }
    }
    n = changed(changes, from, R[A2], 1);
    mem_w16(R[A2], n);
    R[V0] = n;
    SPARE(COMPILED);
    return 1;
}

#ifdef R64_FIRST_GAMES
#ifdef R64_SMALL
#define AS_OLD(call) return call
#else
#define AS_OLD(call) int done; old = 1; done = call; old = 0; return done
#endif
int first_list_forwards(void) { AS_OLD(list_forwards()); }
int first_list_backwards(void) { AS_OLD(list_backwards()); }
#endif
