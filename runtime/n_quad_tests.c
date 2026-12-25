/* Two tests with a four-cornered shape (USA 80030F88, 8003116C), neither run in any recorded game.
 * Names and meanings are guesses from what the functions read and write. */
#include "parts.h"

/* What the processor's divide gives (the original stops on a zero divisor or the one overflow; ours answers 0 and wraps). */
static int32_t quotient(int32_t a, int32_t b)
{
    if (b == 0) return 0;
    if (b == -1) return (int32_t)(0u - (uint32_t)a);
    return a / b;
}

/* The height, at a place along the x axis (a0), of the straight line through the two places where a level line (a1, on
 * the third coordinate) crosses a shape of four corners: the corners are three words each from a2 (x, height, level).
 * An edge is crossed when the level lies between its ends, the ends included; the first crossing found is kept and the
 * second gives the line; the answer is 0xC4653601 when there are not two (80030F88). */
int height_on_crossing_line(void)
{
    int32_t x = (int32_t)R[A0], level = (int32_t)R[A1];
    uint32_t base = R[A2], from = base, to = 0;
    int32_t t0, a3, i, k = 0, first_t = 0, first_a3 = 0, a1, x1 = 0, y1 = 0, x2, y2;
    uint32_t first_from = 0, first_to = 0;

    for (i = 0; i < 4; i++) {
        int cross;
        to = base + (uint32_t)((i + 1) & 3) * 12u;
        t0 = (int32_t)((uint32_t)level - r32(from + 8u));
        a3 = (int32_t)(r32(to + 8u) - (uint32_t)level);
        if (t0 > 0) cross = a3 >= 0;
        else if (a3 <= 0) cross = 1;
        else cross = t0 == 0;
        if (cross) {
            if (!k) {
                k = 1;
                first_t = t0; first_a3 = a3; first_from = from; first_to = to;
            } else {
                a1 = (int32_t)((uint32_t)first_t + (uint32_t)first_a3);
                if (a1 == 0) a1 = 1;
                a1 = quotient((int32_t)((uint32_t)first_t << 12), a1);
                {
                    int32_t px = (int32_t)r32(first_from);
                    int32_t dx = (int32_t)(r32(first_to) - (uint32_t)px), dy = (int32_t)(r32(first_to + 4u) - r32(first_from + 4u));
                    x1 = ((int32_t)((uint32_t)a1 * (uint32_t)dx) >> 12) + px;
                    y1 = ((int32_t)((uint32_t)a1 * (uint32_t)dy) >> 12) + (int32_t)r32(first_from + 4u);
                }
                a1 = (int32_t)((uint32_t)t0 + (uint32_t)a3);
                if (a1 == 0) a1 = 1;
                a1 = quotient((int32_t)((uint32_t)t0 << 12), a1);
                {
                    int32_t px = (int32_t)r32(from), py = (int32_t)r32(from + 4u);
                    int32_t dx = (int32_t)(r32(to) - (uint32_t)px), dy = (int32_t)(r32(to + 4u) - (uint32_t)py);
                    x2 = ((int32_t)((uint32_t)a1 * (uint32_t)dx) >> 12) + px;
                    y2 = ((int32_t)((uint32_t)a1 * (uint32_t)dy) >> 12) + py;
                }
                a1 = (int32_t)((uint32_t)x2 - (uint32_t)x1);
                if (a1 == 0) a1 = 1;
                a1 = quotient((int32_t)(((uint32_t)x - (uint32_t)x1) << 12), a1);
                R[V0] = (uint32_t)(((int32_t)((uint32_t)a1 * (uint32_t)(y2 - y1)) >> 12) + y1);
                SPARE(COMPILED);
                return 1;
            }
        }
        from = to;
    }
    R[V0] = 0xC4653601u;
    SPARE(COMPILED);
    return 1;
}

/* Whether the point a0 (x, y) is inside the four-cornered shape a1 (corners of two words, x then y), by the crossings of
 * the shape's edges with the horizontal line through the point: 0 outside the box round the corners, 1 when the box
 * is flat; else the crossings are listed (an edge ending on the line gives its end; one lying on it, both), sorted, the
 * doubles at the two ends taken away, and the point is in when between the first and second, the third and fourth...
 * (8003116C) */
int point_in_quad(void)
{
    uint32_t p = R[A0], q = R[A1], sp = R[SP] - 0x20u, at, e;
    int32_t minx, maxx, miny, maxy, px, py, count = 0, i, x0, y0, x1, y1, swapped, t0;
    uint32_t t1;
    int small;

    minx = maxx = (int32_t)r32(q);
    miny = maxy = (int32_t)r32(q + 4u);
    for (i = 1; i < 4; i++) {
        int32_t x = (int32_t)r32(q + 8u * i), y = (int32_t)r32(q + 8u * i + 4u);
        if (x < minx) minx = x;
        if (maxx < x) maxx = x;
        if (y < miny) miny = y;
        if (maxy < y) maxy = y;
    }
    px = (int32_t)r32(p);
    py = (int32_t)r32(p + 4u);
    R[V0] = 0;
    if (px < minx || maxx < px || py < miny || maxy < py) goto done;
    R[V0] = 1;
    if (minx == maxx || miny == maxy) goto done;

    at = sp;
    x0 = (int32_t)r32(q);
    y0 = (int32_t)r32(q + 4u);
    for (i = 0; i < 4; i++) {
        t1 = q + (uint32_t)((i + 1) & 3) * 8u;
        x1 = (int32_t)r32(t1);
        y1 = (int32_t)r32(t1 + 4u);
        if (y0 == py) {
            if (y1 == y0) { w32(at, (uint32_t)x1); at += 4; count++; }
            w32(at, (uint32_t)x0); at += 4; count++;
        } else if (y1 == py) {
            w32(at, (uint32_t)x1); at += 4; count++;
        } else if (y0 < y1) {
            if (!(y1 < py) && !(py < y0)) {
                int32_t f = quotient((int32_t)((uint32_t)(py - y0) << 12), y1 - y0);
                w32(at, (uint32_t)(((int32_t)((uint32_t)f * (uint32_t)(x1 - x0)) >> 12) + x0)); at += 4; count++;
            }
        } else {
            if (!(py < y1) && !(y0 < py)) {
                int32_t f = quotient((int32_t)((uint32_t)(py - y1) << 12), y0 - y1);
                w32(at, (uint32_t)(((int32_t)((uint32_t)f * (uint32_t)(x0 - x1)) >> 12) + x1)); at += 4; count++;
            }
        }
        x0 = x1; y0 = y1;
    }
    t0 = count;
    do {
        swapped = 0;
        for (i = 0; i < t0 - 1; i++) {
            int32_t a = (int32_t)r32(sp + 4u * i), b = (int32_t)r32(sp + 4u * i + 4u);
            if (b < a) { swapped = 1; w32(sp + 4u * i, (uint32_t)b); w32(sp + 4u * i + 4u, (uint32_t)a); }
        }
    } while (swapped);

    /* the doubles at the start: successive entries equal to the first take a place each; then at the end, equal to the last */
    at = sp;
    if (t0 >= 2) {
        e = r32(sp);
        for (;;) {
            if (r32(at + 4u) != e) { small = t0 < 3; goto after_start; }
            t0--;
            at += 4;
            if (t0 < 2) break;
        }
    }
    small = t0 < 3;
after_start:
    if (!small) {
        uint32_t v = at + (uint32_t)t0 * 4u - 8u;
        uint32_t last = r32(v + 4u);
        for (;;) {
            if (r32(v) != last) break;
            t0--;
            if (t0 < 3) break;
            v -= 4;
        }
    }
    if (t0 == 1) {
        R[V0] = (uint32_t)px == r32(at);
        goto done;
    }
    for (;;) {
        if (!(px < (int32_t)r32(at)) && !((int32_t)r32(at + 4u) < px)) { R[V0] = 1; goto done; }
        t0 -= 2;
        at += 8;
        if (t0 <= 0) break;
    }
    R[V0] = 0;
done:
    SPARE(COMPILED);
    return 1;
}

/* A box cut by a horizontal plane (80030AD8): a0 is the height of the plane, a1 the box's corners (three words each), a2
 * where the cut goes, answered is how many segments it made. First the edges of four faces, each of four corners given by
 * a table of the program (three edges from a corner to the next), are looked at for where they cross the plane (strictly
 * between the ends; the place is found in 256ths and kept with a mark). Then each of six faces, by a second table of
 * its four edge numbers, makes one segment of the plane's cut: two marked edges give the two places; a corner lying on
 * the plane gives itself (two corners in a row on the plane, one segment along the edge, once). A face with one crossing
 * and a corner on the plane makes a segment between those; a face with only a corner on it ends the whole thing with one
 * segment of that corner twice. */
int box_cut_by_plane(void)
{
    uint32_t level = R[A0], box = R[A1], out = R[A2];
    uint32_t sp = R[SP] - 0xD0u, tab, t4 = sp + 0x10u, t5, t1, t2, v, i, k;
    int32_t t0, a3, frac, f, count = 0, t6, face;
    uint32_t cross, vert, prev, ent;

    tab = 0x8005C824u;
    for (f = 0; f < 4; f++) {
        for (i = 0; i < 4; i++) { w32(sp + 4u * i, box + r32(tab) * 12u); tab += 4; }
        t1 = r32(sp);
        t5 = t4 + 4u;
        for (k = 0; k < 3; k++) {
            t2 = r32(sp + 4u + 4u * k);
            w32(t5, 0);
            t0 = (int32_t)r32(t1 + 4u);
            a3 = (int32_t)r32(t2 + 4u);
            if (a3 < t0) {
                if ((int32_t)level > a3 && (int32_t)level < t0) {
                    frac = quotient((int32_t)(((uint32_t)level - (uint32_t)a3) << 8), (int32_t)((uint32_t)t0 - (uint32_t)a3));
                    v = r32(t1); i = r32(t2);
                    w32(t4, (uint32_t)(((int32_t)((v - i) * (uint32_t)frac) >> 8)) + i);
                    v = r32(t1 + 8u); i = r32(t2 + 8u);
                    w32(t5, 1u);
                    w32(t5 + 4u, (uint32_t)(((int32_t)((v - i) * (uint32_t)frac) >> 8)) + i);
                }
            } else if (t0 < (int32_t)level && (int32_t)level < a3) {
                frac = quotient((int32_t)(((uint32_t)level - (uint32_t)t0) << 8), (int32_t)((uint32_t)a3 - (uint32_t)t0));
                v = r32(t2); i = r32(t1);
                w32(t4, (uint32_t)(((int32_t)((v - i) * (uint32_t)frac) >> 8)) + i);
                v = r32(t2 + 8u); i = r32(t1 + 8u);
                w32(t5, 1u);
                w32(t5 + 4u, (uint32_t)(((int32_t)((v - i) * (uint32_t)frac) >> 8)) + i);
            }
            t5 += 12; t4 += 12;
            t1 = t2;
        }
    }

    tab = 0x8005C824u;
    w32(sp + 0xA8u, 0); w32(sp + 0xA4u, 0); w32(sp + 0xA0u, 0);
    for (face = 0; face < 6; face++) {
        uint32_t bytes = 0x8005C904u + 4u * (uint32_t)face;
        for (i = 0; i < 4; i++) { w32(sp + 4u * i, box + r32(tab) * 12u); tab += 4; }
        cross = 0; vert = 0;
        for (t6 = 0; t6 < 4; t6++) {
            int32_t e = (int8_t)mem_r8(bytes + (uint32_t)t6);
            ent = sp + 0x10u + (uint32_t)e * 12u;
            t1 = r32(sp + 4u * (uint32_t)t6);
            if (r32(ent + 4u) == 1u) {
                if (cross == 0) { cross = ent; continue; }
                w32(out, r32(cross)); w32(out + 4u, level); w32(out + 8u, r32(cross + 8u));
                out += 12;
                w32(out, r32(ent)); w32(out + 4u, level); w32(out + 8u, r32(ent + 8u));
                count++;
                out += 12;
                goto face_done;
            }
            if (r32(t1 + 4u) != level) continue;
            if (vert == 0) { vert = t1; continue; }
            prev = r32(sp + 4u * (uint32_t)((t6 - 1) & 3));
            if (r32(prev + 4u) == level) {
                uint32_t mark = sp + 0xA0u + (uint32_t)(int32_t)(int8_t)mem_r8(bytes + (uint32_t)((t6 - 1) & 3));
                if (mem_r8(mark) != 0) goto face_done;
                mem_w8(mark, 1u);
            }
            w32(out, r32(vert)); w32(out + 4u, r32(vert + 4u)); w32(out + 8u, r32(vert + 8u));
            out += 12;
            w32(out, r32(t1)); w32(out + 4u, r32(t1 + 4u)); w32(out + 8u, r32(t1 + 8u));
            out += 12;
            count++;
            goto face_done;
        }
        if (cross != 0) {
            w32(out, r32(cross)); w32(out + 4u, level); w32(out + 8u, r32(cross + 8u));
            count++;
            out += 12;
            w32(out, r32(vert)); w32(out + 4u, r32(vert + 4u)); w32(out + 8u, r32(vert + 8u));
            out += 12;
        } else if (vert != 0) {
            w32(out, r32(vert)); w32(out + 4u, r32(vert + 4u)); w32(out + 8u, r32(vert + 8u));
            w32(out + 12u, r32(vert)); w32(out + 16u, r32(vert + 4u)); w32(out + 20u, r32(vert + 8u));
            R[V0] = 1;
            SPARE(COMPILED);
            return 1;
        }
    face_done:;
    }
    R[V0] = (uint32_t)count;
    SPARE(COMPILED);
    return 1;
}
