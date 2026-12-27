/* The camera's squares, second part: the corner a square's rows give for a place along it, and walking a distance along a
 * chain of squares (USA 800259A0, 80025CE8). Names are guesses. Neither calls the game: they use the lookups that are
 * ours, as C, and so are whole. */
#include "parts.h"
#include "n_object.h"

int read_property(void);
int property_value(void);
int property_length(void);
int button_group(void), sine(void), cosine(void);
uint32_t row_neighbours(uint32_t pc);

enum { V = 0x80065C90 };

static uint32_t value_of(uint32_t o, uint32_t key, uint32_t sp)
{
    R[A0] = o;
    R[A1] = key;
    R[A2] = 0;
    R[A3] = 0;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, 2);
    w32(sp + 0x18u, 0);
    property_value();
    return R[V0];
}

static uint32_t rows_of(uint32_t o, uint32_t key, uint32_t at, uint32_t sp)
{
    R[A0] = o;
    R[A1] = key;
    R[A2] = at;
    R[A3] = 0;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, 3);
    w32(sp + 0x18u, sp + 0x28u);
    w32(sp + 0x1Cu, 0);
    w32(sp + 0x20u, 0);
    read_property();
    return R[V0];
}

static uint32_t length_of(uint32_t o)
{
    R[A0] = o;
    R[A1] = 0x27F;
    R[A2] = 0;
    R[A3] = 2;
    property_length();
    return R[V0];
}

/* a0: a record (+0 the camera's square, +4 its level entry, +8 which row), a1 and a2 where the two numbers go. The numbers
 * are two shorts of the row 0x142 (one pair, or two pairs blended by the share at VIEW+... of the state at 8005C6D4 or
 * 8005C6BC, 0x400 being all of the second), a 256th each. Which of the two states it is, and whether the row is the
 * square's own or the next one's, depends on bits of the entry's property 0x29. */
static uint32_t corner_of(uint32_t rec, uint32_t *ox, uint32_t *oy)
{
    uint32_t sp = R[SP] - 0x50u, entry = r32(rec + 4u);
    uint32_t flags, s0 = 0, a0, share, row, v0, x, y, own = r32(rec);
    R[SP] = sp;
    if (entry == r32(V + 0xD4u)) {
        flags = r32(V + 0xF0u);
        a0 = r32(V + 0xDCu);
    } else {
        flags = value_of(entry, 0x29, sp);
        s0 = value_of(r32(rec + 4u), 0x173, sp);
        a0 = r32(own + (s0 * 3u + r32(V + 0xFCu) + r32(r32(own + 0x10u) + 0x184u)) * 4u + 0x10u);
    }
    share = r32((flags & 0x2401u ? 0x8005C6D4u : 0x8005C6BCu) + 0xCu);
    row = rows_of(a0, 0x142, r32(rec + 8u), sp);
    if (row == 0) {
        if (r32(rec + 4u) == r32(V + 0xD4u)) a0 = r32(V + 0xD8u);
        else a0 = r32(own + (s0 * 3u + 1u + r32(r32(own + 0x10u) + 0x184u)) * 4u + 0x10u);
        row = rows_of(a0, 0x142, r32(rec + 8u), sp);
    }
    if (flags & 0x240Du) {
        x = (uint32_t)i16(row) << 8;
        y = (uint32_t)i16(row + 2u) << 8;
        v0 = (uint32_t)i16(row + 2u);
        if (share != 0) {
            uint32_t a3 = (uint32_t)i16(row + 4u) << 8, e = (uint32_t)i16(row + 6u) << 8;
            if (share == 0x400u) {
                x = a3;
                y = e;
                v0 = 0x400u;
            } else {
                x += (uint32_t)((int32_t)((a3 - x) * share) >> 10);
                v0 = (uint32_t)((int32_t)((e - y) * share) >> 10);
                y += v0;
            }
        }
    } else {
        v0 = (uint32_t)i16(row);
        x = v0 << 8;
        y = (uint32_t)i16(row + 2u) << 8;
    }
    *ox = x;
    *oy = y;
    R[SP] = sp + 0x50u;
    return v0;
}

int camera_row_corner(void)
{
    uint32_t x, y, out = R[A1], out2 = R[A2];
    R[V0] = corner_of(R[A0], &x, &y);
    w32(out, x);
    w32(out2, y);
    SPARE(COMPILED);
    return 1;
}

/* a0: a list of a1 records of 16 bytes (+0 square, +4 entry, +8 where along its row, +0xC which way it goes: 1 or 2),
 * a2 where the answer goes (the record the end is in, with the place along it), a3 a signed share. First the length of the
 * way is found (the first record to the end of its row, or the length between places in the same entry, and a whole row
 * for each one between, less 2 for each), then, with a negative a3, it is cut down to the most the speed in property 0xC9
 * allows over the share (nothing but the record copied when under 9), and then the place that far along the chain is
 * found, row by row. */
int row_walk_along(void)
{
    uint32_t base = R[A0], n = R[A1], out = R[A2], scale = R[A3], sp = R[SP] - 0x40u;
    uint32_t last = base + n * 16u - 16u, dist, at, rec, limit, pos, kind, i;
    R[SP] = sp;
    if (r32(base + 4u) == r32(last + 4u)) {
        dist = r32(last + 8u) - r32(base + 8u);
        if ((int32_t)dist < 0) dist = 0u - dist;
    } else {
        at = r32(base + 8u);
        if (r32(base + 0xCu) == 2) at = ((length_of(r32(base + 4u)) - 1u) << 8) - at;
        dist = at;
        at = r32(last + 8u);
        if (r32(last + 0xCu) == 1) at = ((length_of(r32(last + 4u)) - 1u) << 8) - at;
        dist += at;
        i = n - 2u;
        if ((int32_t)i > 0) {
            uint32_t p = base + 0x10u;
            do {
                uint32_t len = length_of(r32(p + 4u));
                p += 0x10u;
                i--;
                dist = dist - 2u + ((len - 1u) << 8);
            } while (i != 0);
        }
    }
    if ((int32_t)scale >= 0) {
        dist = (uint32_t)((int32_t)(dist * scale) >> 8);
    } else {
        uint32_t speed = value_of(r32(base + 4u), 0xC9, sp), cut;
        cut = (uint32_t)((int32_t)(dist * speed) >> 8);
        if (!((int32_t)cut >= 9)) {
            uint32_t k;
            for (k = 0; k < 4; k++) w32(out + k * 4u, r32(last + k * 4u));
            R[V0] = 1; /* what the comparison left in v0 */
            R[SP] = sp + 0x40u;
            SPARE(COMPILED);
            return 1;
        }
        if ((int32_t)cut > 0x7D000) cut = 0x7D000u;
        cut = (uint32_t)((int32_t)(cut * PAL(300u, 360u)) / 512000) + PAL(0x64u, 0x78u);
        cut = speed ? (uint32_t)((int32_t)(cut << 16) / (int32_t)speed) : 0u; /* the original stops the program on 0 */
        if ((int32_t)cut < (int32_t)dist) dist = cut;
    }
    rec = base;
    limit = r32(rec + 0xCu) == 2 ? (length_of(r32(rec + 4u)) - 1u) << 8 : 0u;
    pos = r32(rec + 8u);
    for (;;) {
        kind = r32(rec + 0xCu);
        if (kind == 2) {
            uint32_t room = limit - pos;
            if (!((int32_t)room < (int32_t)dist)) {
                pos += dist;
                break;
            }
            dist -= room;
        } else {
            if (!((int32_t)pos < (int32_t)dist)) {
                pos -= dist;
                break;
            }
            dist -= pos;
        }
        rec += 0x10u;
        {
            uint32_t len = (length_of(r32(rec + 4u)) - 1u) << 8;
            if (r32(rec + 0xCu) == 2) {
                limit = len;
                pos = 1;
            } else {
                limit = 0;
                pos = len - 1u;
            }
        }
    }
    w32(out, r32(rec));
    w32(out + 8u, pos);
    w32(out + 4u, r32(rec + 4u));
    R[V0] = r32(rec + 0xCu);
    w32(out + 0xCu, R[V0]);
    R[SP] = sp + 0x40u;
    SPARE(COMPILED);
    return 1;
}

/* Which side of a stretch of a square a place is on (USA 8002616C). a0 is a record as in camera_corner, a1 the place (three
 * numbers), a2 and a3 where the two ends of the stretch are to be written (or 0), a fifth argument the place for the turn
 * (or 0). The ends come from camera_row_corner. The place is taken from the camera's own (the same entry) or from the entry's
 * origin and the row 0x4B, then, unless the entry is of the kind that does not turn, turned by the angle the row 0x173 or the
 * camera has, and the answer is 1 when it is past the far end, -1 when before the near one, else 0. */
int square_side_of_place(void)
{
    uint32_t rec = R[A0], at = R[A1], out1 = R[A2], out2 = R[A3], sp = R[SP] - 0x60u, turn_to = r32(sp + 0x70u);
    uint32_t lo, hi, entry, key, kind, angle, d[3], v0, c, sn, v;
    R[SP] = sp;
    corner_of(rec, &lo, &hi);
    if (out1) w32(out1, lo);
    if (out2) w32(out2, hi);
    entry = r32(rec + 4u);
    key = r32(rec + 8u);
    R[A0] = entry;
    R[A1] = 0x29;
    R[A2] = 0;
    R[A3] = 0;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, 2);
    w32(sp + 0x18u, 0);
    property_value();
    R[A0] = R[V0];
    button_group();
    kind = R[V0];
    if (entry == r32(V + 0xD4u)) {
        d[0] = r32(at) - r32(V + 0x60u);
        d[1] = r32(at + 4u) - r32(V + 0x64u);
        d[2] = r32(at + 8u) - r32(V + 0x68u);
        angle = r32(V + 0x94u);
    } else {
        uint32_t row, org;
        R[A0] = entry;
        R[A1] = 0x4B;
        R[A2] = 0;
        R[A3] = (uint32_t)((int32_t)key >> 8);
        w32(sp + 0x10u, 0);
        w32(sp + 0x14u, 2);
        w32(sp + 0x18u, 0);
        w32(sp + 0x1Cu, 0);
        w32(sp + 0x20u, 0);
        read_property();
        row = R[V0];
        org = r32(r32(entry + 4u) + 0x14u);
        d[0] = r32(at) - ((r32(org) + (uint32_t)i16(row)) << 8);
        d[1] = r32(at + 4u) - ((r32(org + 4u) + (uint32_t)i16(row + 2u)) << 8);
        d[2] = r32(at + 8u) - ((r32(org + 8u) + (uint32_t)i16(row + 4u)) << 8);
        angle = 0;
        if (kind != 2) {
            uint32_t own = r32(rec), n;
            R[A0] = entry;
            R[A1] = 0x173;
            R[A2] = 0;
            R[A3] = 0;
            w32(sp + 0x10u, 0);
            w32(sp + 0x14u, 2);
            w32(sp + 0x18u, 0);
            property_value();
            n = R[V0];
            R[A0] = r32(own + (n * 3u + 1u + r32(r32(own + 0x10u) + 0x184u)) * 4u + 0x10u);
            R[A1] = 0x4B;
            R[A2] = 0;
            R[A3] = (uint32_t)((int32_t)key >> 8) * 2u;
            w32(sp + 0x10u, 0);
            w32(sp + 0x14u, 2);
            w32(sp + 0x18u, 0);
            w32(sp + 0x1Cu, 0);
            w32(sp + 0x20u, 0);
            read_property();
            angle = (uint32_t)i16(R[V0] + 2u);
        }
    }
    if (kind == 2) {
        v = 0u - d[1];
    } else {
        angle = 0u - angle;
        if (turn_to) w32(turn_to, angle);
        R[A0] = angle;
        cosine();
        c = R[V0];
        R[A0] = angle;
        sine();
        sn = R[V0];
        if (kind == 1)
            v = (uint32_t)((int32_t)((uint32_t)((int32_t)d[2] >> 8) * sn) >> 4) + (uint32_t)((int32_t)((uint32_t)((int32_t)d[0] >> 8) * c) >> 4);
        else
            v = (uint32_t)((int32_t)((uint32_t)((int32_t)d[0] >> 8) * sn) >> 4) - (uint32_t)((int32_t)((uint32_t)((int32_t)d[2] >> 8) * c) >> 4);
    }
    v0 = 0;
    if ((int32_t)hi < (int32_t)v) v0 = 1;
    else if ((int32_t)v < (int32_t)lo) v0 = (uint32_t)-1;
    R[V0] = v0;
    R[SP] = sp + 0x60u;
    SPARE(COMPILED);
    return 1;
}

/* ---- Finding a place along a chain of rows by its distance across the square (USA 8002697C and 80027298, with 80026880 and
 * 8002719C that try both ways round). Names are guesses.
 *
 * A square's entry has rows (property 0x4B, three shorts each: sideways, up, forwards, from the entry's origin). A place in
 * the world is turned by an angle (cos and sin given) into a coordinate across the square (or, for a kind of entry without
 * the turn bits, taken from the up number alone). The record says where the camera is along the rows (a1 in 256ths) and
 * which way it goes (+0xC: 2 forwards, else backwards). The search walks the rows from there in that way and says where the
 * coordinate comes to the limit, as a position in 256ths of rows; or, when it never does, the position of the row that came
 * nearest and how near, or -1 when three rows in a row went further away. The second function is the same with "beyond the
 * limit" the other way round (and one comparison written the other way round in its loop, which is kept). */
static int32_t divide(int32_t a, int32_t b) { return b ? (int32_t)((int64_t)a / b) : 0; } /* the original stops the program on 0 */

static uint32_t row_at(uint32_t entry, uint32_t index, uint32_t sp)
{
    R[A0] = entry;
    R[A1] = 0x4B;
    R[A2] = 0;
    R[A3] = index;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, 2);
    w32(sp + 0x18u, 0);
    w32(sp + 0x1Cu, 0);
    w32(sp + 0x20u, 0);
    read_property();
    return R[V0];
}

static uint32_t across(int32_t dx, int32_t dz, uint32_t kind, int32_t c94, int32_t c98)
{
    if (kind == 1) return (uint32_t)(((int32_t)((uint32_t)dz * (uint32_t)c98) >> 4) + ((int32_t)((uint32_t)dx * (uint32_t)c94) >> 4));
    return (uint32_t)(((int32_t)((uint32_t)dx * (uint32_t)c98) >> 4) - ((int32_t)((uint32_t)dz * (uint32_t)c94) >> 4));
}

static uint32_t reach_in(uint32_t rec, uint32_t place, int32_t fp, int32_t c94, int32_t c98, uint32_t kind, uint32_t *out, int mirror, uint32_t sp)
{
    uint32_t entry = r32(rec + 4u), key = r32(rec + 8u), org = r32(r32(entry + 4u) + 0x14u);
    int32_t px = (int32_t)r32(place) >> 8, py = (int32_t)r32(place + 4u) >> 8, pz = (int32_t)r32(place + 8u) >> 8;
    int32_t s3 = (int32_t)key >> 8, last, s5, a3, s0 = 0, s1 = 0, s4, v1, s2;
    uint32_t row, next, frac = key & 0xFFu, s7, x0 = 0, z0 = 0, x1 = 0, z1 = 0, y0 = 0, y1 = 0;
#define FAR(d) (mirror ? (int32_t)(d) < fp : fp < (int32_t)(d))
#define DIFF(x, y) ((int32_t)(mirror ? (uint32_t)(y) - (uint32_t)(x) : (uint32_t)(x) - (uint32_t)(y)))
#define COORD(r) (kind & 5u ? across(px - (i16(r) + (int32_t)r32(org)), pz - (i16((r) + 4u) + (int32_t)r32(org + 8u)), kind, c94, c98) \
                            : (uint32_t)(((i16((r) + 2u) + (int32_t)r32(org + 4u)) - py) << 8))
    last = (int32_t)length_of(entry) - 1;
    row = row_at(entry, (uint32_t)s3, sp);
    if (s3 < last) {
        s5 = s3 + 1;
        next = row + 6u;
    } else {
        s5 = s3;
        next = row;
    }
    if (kind & 5u) {
        int32_t ax = i16(row) + (int32_t)r32(org), az = i16(row + 4u) + (int32_t)r32(org + 8u);
        int32_t bx = i16(next) + (int32_t)r32(org), bz = i16(next + 4u) + (int32_t)r32(org + 8u);
        x0 = (uint32_t)ax; z0 = (uint32_t)az; x1 = (uint32_t)bx; z1 = (uint32_t)bz;
        ax += (int32_t)((uint32_t)(bx - ax) * frac) >> 8;
        az += (int32_t)((uint32_t)(bz - az) * frac) >> 8;
        a3 = (int32_t)across(px - ax, pz - az, kind, c94, c98);
    } else {
        int32_t ay = i16(row + 2u) + (int32_t)r32(org + 4u), by = i16(next + 2u) + (int32_t)r32(org + 4u);
        y0 = (uint32_t)ay; y1 = (uint32_t)by;
        a3 = (int32_t)(((uint32_t)ay + ((uint32_t)((int32_t)((uint32_t)(by - ay) * frac) >> 8)) - (uint32_t)py) << 8);
    }
    if (!FAR(a3)) {
        *out = key;
        return (uint32_t)DIFF(fp, a3);
    }
    s4 = DIFF(a3, fp);
    s7 = key;
    if (r32(rec + 0xCu) == 2) {
        s1 = (int32_t)(kind & 5u ? across(px - (int32_t)x1, pz - (int32_t)z1, kind, c94, c98) : (uint32_t)(((int32_t)y1 - py) << 8));
        if (!FAR(s1)) {
            int32_t q = divide((int32_t)((uint32_t)DIFF(a3, fp) << 8), DIFF(a3, s1));
            *out = key + (uint32_t)((int32_t)((((uint32_t)s5 << 8) - key) * (uint32_t)q) >> 8);
            return 0;
        }
        v1 = DIFF(s1, fp);
        s2 = 0;
        if (v1 < s4) { s4 = v1; s7 = (uint32_t)s5 << 8; }
        for (;;) {
            if (s5 == last) {
                *out = s7;
                return (uint32_t)s4;
            }
            s3 = s5;
            s0 = s1;
            s5 = s3 + 1;
            row = row_at(entry, (uint32_t)((int32_t)((uint32_t)s5 << 8) >> 8), sp);
            s1 = (int32_t)COORD(row);
            if (!FAR(s1)) {
                int32_t q = divide((int32_t)((uint32_t)DIFF(s0, fp) << 8), DIFF(s0, s1));
                *out = ((uint32_t)s3 << 8) + (uint32_t)q;
                return 0;
            }
            v1 = DIFF(s1, fp);
            s2++;
            if (mirror ? v1 <= s4 : v1 < s4) {
                s4 = v1;
                s7 = (uint32_t)s5 << 8;
                s2 = 0;
                continue;
            }
            if (s2 < 3) continue;
            *out = s7;
            return (uint32_t)-1;
        }
    }
    s0 = (int32_t)(kind & 5u ? across(px - (int32_t)x0, pz - (int32_t)z0, kind, c94, c98) : (uint32_t)(((int32_t)y0 - py) << 8));
    if (!FAR(s0)) {
        int32_t q = divide((int32_t)((uint32_t)DIFF(a3, fp) << 8), DIFF(a3, s0));
        *out = key - (uint32_t)((int32_t)((key - ((uint32_t)s3 << 8)) * (uint32_t)q) >> 8);
        return 0;
    }
    v1 = DIFF(s0, fp);
    s2 = 0;
    if (v1 < s4) { s4 = v1; s7 = (uint32_t)s3 << 8; }
    for (;;) {
        s5 = s3;
        if (s3 == 0) {
            *out = s7;
            return (uint32_t)s4;
        }
        s1 = s0;
        s3--;
        row = row_at(entry, (uint32_t)((int32_t)((uint32_t)s3 << 8) >> 8), sp);
        s0 = (int32_t)COORD(row);
        if (!FAR(s0)) {
            int32_t q = divide((int32_t)((uint32_t)DIFF(s1, fp) << 8), DIFF(s1, s0));
            *out = ((uint32_t)s5 << 8) - (uint32_t)q;
            return 0;
        }
        v1 = DIFF(s0, fp);
        s2++;
        if (v1 < s4) {
            s4 = v1;
            s7 = (uint32_t)s3 << 8;
            s2 = 0;
            continue;
        }
        if (s2 < 3) continue;
        *out = s7;
        return (uint32_t)-1;
    }
#undef FAR
#undef DIFF
#undef COORD
}

static uint32_t reach_one(uint32_t rec, uint32_t place, int32_t fp, int32_t c94, int32_t c98, uint32_t kind, uint32_t *out, int mirror)
{
    uint32_t sp = R[SP] - 0x88u, v;
    R[SP] = sp;
    v = reach_in(rec, place, fp, c94, c98, kind, out, mirror, sp);
    R[SP] = sp + 0x88u;
    return v;
}

static int reach_both(int mirror)
{
    uint32_t rec = R[A0], sp = R[SP], dest = r32(sp + 0x18u), a, b, first, second;
    int32_t s0;
    uint32_t place = R[A1], kind = r32(sp + 0x14u), key;
    int32_t fp = (int32_t)R[A2], c94 = (int32_t)R[A3], c98 = (int32_t)r32(sp + 0x10u);
    uint32_t s1 = 2;
    w32(rec + 0xCu, 2);
    s0 = (int32_t)reach_one(rec, place, fp, c94, c98, kind, &first, mirror);
    if (s0 != 0) {
        w32(rec + 0xCu, 1);
        second = 0;
        key = reach_one(rec, place, fp, c94, c98, kind, &second, mirror);
        a = key;
        b = (uint32_t)s0;
        if (!((int32_t)a < 0)) {
            if ((int32_t)b < 0 || (int32_t)a < (int32_t)b) {
                s0 = (int32_t)a;
                first = second;
                s1 = 1;
            }
        }
    }
    w32(rec + 0xCu, s1);
    w32(dest, first);
    R[V0] = (uint32_t)s0;
    SPARE(COMPILED);
    return 1;
}

static int reach_alone(int mirror)
{
    uint32_t sp = R[SP], out;
    w32(sp + 0xCu, R[A3]); /* the original keeps its fourth argument in its caller's frame */
    R[V0] = reach_one(R[A0], R[A1], (int32_t)R[A2], (int32_t)R[A3], (int32_t)r32(sp + 0x10u), r32(sp + 0x14u), &out, mirror);
    w32(r32(sp + 0x18u), out);
    SPARE(COMPILED);
    return 1;
}

int row_reach(void) { return reach_alone(0); }                 /* 8002697C */
int row_reach_mirrored(void) { return reach_alone(1); }        /* 80027298 */
int row_reach_both(void) { return reach_both(0); }             /* 80026880 */
int row_reach_both_mirrored(void) { return reach_both(1); }    /* 8002719C */

/* ---- The squares a square leads to (USA 800284E8). Names are guesses.
 * a0 is a place for records of 16 bytes (+0 a square, +4 its entry, +8 where along its rows, +0xC which way: 2 forwards, 1
 * backwards), a1 the square being left (as in the functions above) and a2 says whether every neighbour counts (nonzero) or only
 * the ones that a mask kept by the game allows (80065D90 for the first row, 5D94 for the last: a bit for each neighbour). The
 * list of neighbours is the entry's property 0x109, taken at the start or at the end, by the way the square goes. For each one
 * wanted the record is made (the entry is looked for by the game's finder, which may leave a case to the original) and the
 * answer is how many were made. */
static uint32_t neighbour_list(uint32_t o, uint32_t at, uint32_t sp)
{
    R[A0] = o;
    R[A1] = 0x109;
    R[A2] = at;
    R[A3] = 0;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, 1);
    w32(sp + 0x18u, 0);
    w32(sp + 0x1Cu, 0);
    w32(sp + 0x20u, 0);
    read_property();
    return R[V0];
}

static uint32_t neighbour_count(uint32_t o, uint32_t at)
{
    R[A0] = o;
    R[A1] = 0x109;
    R[A2] = at;
    R[A3] = 1;
    property_length();
    return R[V0];
}

uint32_t row_neighbours(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, o, at, mask = 0;
        frame_in(0x58, 0x30, 9);
        sp = R[SP];
        R[S2] = R[A0];
        R[FP] = R[A1];
        R[S1] = R[A2];
        R[S0] = 1;
        o = r32(R[FP] + 4u);
        if (r32(R[FP] + 0xCu) == 1) {
            R[S3] = neighbour_list(o, 0, sp);
            if (R[S3] == 0) R[S4] = 0;
            else {
                R[S4] = neighbour_count(o, 0);
                mask = R[S1] ? 0xFFFFu : r32(0x80065D90u);
            }
        } else {
            at = (length_of(o) - 1u) << 8;
            R[S3] = neighbour_list(o, at, sp);
            if (R[S3] == 0) R[S4] = 0;
            else {
                at = (length_of(o) - 1u) << 8;
                R[S4] = neighbour_count(o, at);
                mask = R[S1] ? 0xFFFFu : r32(0x80065D94u);
            }
        }
        w32(sp + 0x28u, mask);
        R[S7] = 1;
        if (R[S4] == 0) {
            R[V0] = 0;
            goto done;
        }
        R[S6] = 0;
        R[S5] = R[S6];
        if ((int32_t)R[S4] <= 0) {
            R[V0] = R[S5];
            goto done;
        }
        R[S1] = R[S3] + R[S7];
        R[S0] = R[S2] + 8u;
        for (;;) {
            if (r32(R[SP] + 0x28u) & R[S7]) {
                R[A0] = r32(r32(R[FP]) + 0x10u) + mem_r8(R[S1] + 1u) * 4u + 0x194u;
                R[A1] = 1;
                R[A2] = 0;
                DEAD(NO_V0);
                CALL(800142B4, 3, 8002867C);
                {
                    uint32_t e = R[V0], a1 = mem_r8(R[S1]), a0;
                    a0 = r32(e + (a1 * 3u + r32(r32(e + 0x10u) + 0x184u)) * 4u + 0x10u);
                    w32(R[S2], e);
                    w32(R[S0] - 4u, a0);
                    if (mem_r8(R[S3]) == 1u) {
                        w32(R[S0] + 4u, 2);
                        w32(R[S0], 0);
                    } else {
                        w32(R[S0] + 4u, 1);
                        w32(R[S0], (length_of(a0) - 1u) << 8);
                    }
                    R[S0] += 0x10u;
                    R[S2] += 0x10u;
                    R[S5] += 1u;
                }
            }
            R[S1] += 4u;
            R[S3] += 4u;
            R[S6] += 1u;
            R[V0] = (int32_t)R[S6] < (int32_t)R[S4];
            R[S7] <<= 1;
            if (R[V0]) continue;
            break;
        }
        R[V0] = R[S5];
    done:
        SPARE(COMPILED);
        return frame_out(0x58, 0x30, 9);
    }
    default:
        return leave_it(pc);
    }
}

/* ---- Where a place is in the chain of squares (USA 80026464). Names are guesses.
 * a0 a list of records of 16 bytes (the last, a0 + 16 * count - 16, is the one looked at, and the answer is put one after the
 * first), a1 the place, a2 the limit, a3 which way round (nonzero: the mirrored search), a fifth argument the turn (angle) and
 * a sixth the count. It looks along the last square's rows (the two ways when there is a single square); if the place is not
 * found in it and there is a single square, it goes through that square's neighbours (the function above makes the list) and
 * keeps the one that does best, copying its record to where the answer goes. Answers the number of records now. */
static uint32_t reach_call(int which, uint32_t rec, uint32_t place, uint32_t limit, uint32_t cos, uint32_t sin, uint32_t kind, uint32_t out, uint32_t sp)
{
    R[A0] = rec;
    R[A1] = place;
    R[A2] = limit;
    R[A3] = cos;
    w32(sp + 0x10u, sin);
    w32(sp + 0x14u, kind);
    w32(sp + 0x18u, out);
    switch (which) {
    case 0: row_reach(); break;
    case 1: row_reach_mirrored(); break;
    case 2: row_reach_both(); break;
    default: row_reach_both_mirrored(); break;
    }
    return R[V0];
}

static uint32_t kind_of(uint32_t o, uint32_t sp)
{
    R[A0] = o;
    R[A1] = 0x29;
    R[A2] = 0;
    R[A3] = 0;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, 2);
    w32(sp + 0x18u, 0);
    property_value();
    R[A0] = R[V0];
    button_group();
    return R[V0];
}

static void copy_record(uint32_t from, uint32_t to)
{
    w32(to, r32(from));
    w32(to + 4u, r32(from + 4u));
    w32(to + 8u, r32(from + 8u));
    w32(to + 0xCu, r32(from + 0xCu));
}

uint32_t row_reach_chain(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, count, base, kind;
        frame_in(0xD0, 0xA8, 9);
        sp = R[SP];
        base = R[A0];
        w32(sp + 0xD0u, R[A0]);
        w32(sp + 0xD4u, R[A1]);
        w32(sp + 0xD8u, R[A2]);
        R[FP] = R[A3];
        R[S0] = 2;
        R[S2] = r32(sp + 0xE0u);
        count = r32(sp + 0xE4u);
        R[S1] = base + count * 16u - 16u;
        w32(sp + 0xA4u, count);
        kind = kind_of(r32(R[S1] + 4u), sp);
        w32(sp + 0xA0u, kind);
        R[S3] = count;
        if (kind != 2) {
            R[A0] = R[S2];
            cosine();
            R[S7] = R[V0];
            R[A0] = R[S2];
            sine();
            R[S6] = R[V0];
        }
        R[S2] = reach_call((R[FP] ? 1 : 0) + (count == 1 ? 2 : 0), R[S1], r32(sp + 0xD4u), r32(sp + 0xD8u), R[S7], R[S6], kind, sp + 0x90u, sp);
        if (R[S3] == 1) {
            uint32_t first = r32(sp + 0xD0u);
            w32(sp + 0xA4u, 2);
            R[S1] += 0x10u;
            w32(first + 0x10u, r32(first));
            w32(first + 0x14u, r32(first + 4u));
            w32(first + 0x1Cu, r32(first + 0xCu));
        }
        w32(R[S1] + 8u, r32(sp + 0x90u));
        if (R[S2] == 0 || R[S3] != 1) goto done;
        R[A0] = sp + 0x20u;
        R[A1] = r32(sp + 0xD0u);
        R[A2] = 0;
        DEAD(NO_V0);
        CALL_OURS(row_neighbours, 800284E8, 3, 80026660);
        sp = R[SP];
        R[S4] = R[V0];
        R[S1] = sp + 0x20u;
        if (R[V0] == 0) goto done;
        R[S4] -= 1u;
        R[S5] = sp + 0x90u;
        R[S3] = sp + 0x28u;
        for (;;) {
            uint32_t v1;
            sp = R[SP];
            R[S0] = kind_of(r32(R[S3] - 4u), sp);
            if (r32(sp + 0xA0u) != R[S0]) {
                if (R[S0] == 0) goto next;
                R[A0] = R[S1];
                R[A1] = r32(sp + 0xD4u);
                R[A2] = sp + 0x94u;
                R[A3] = sp + 0x98u;
                w32(sp + 0x10u, sp + 0x9Cu);
                square_side_of_place();
                R[FP] = R[V0];
                if (R[FP] == 0) {
                    copy_record(R[S1], r32(sp + 0xD0u) + 0x10u);
                    goto done;
                }
                if (R[S0] != 2) {
                    R[A0] = r32(sp + 0x9Cu);
                    cosine();
                    R[S7] = R[V0];
                    R[A0] = r32(sp + 0x9Cu);
                    sine();
                    R[S6] = R[V0];
                }
                if ((int32_t)R[FP] >= 0) v1 = reach_call(0, R[S1], r32(sp + 0xD4u), r32(sp + 0x94u), R[S7], R[S6], R[S0], R[S5], sp);
                else v1 = reach_call(1, R[S1], r32(sp + 0xD4u), r32(sp + 0x98u), R[S7], R[S6], R[S0], R[S5], sp);
            } else {
                v1 = reach_call(R[FP] ? 1 : 0, R[S1], r32(sp + 0xD4u), r32(sp + 0xD8u), R[S7], R[S6], R[S0], R[S5], sp);
            }
            if ((int32_t)R[S2] >= 0 && ((int32_t)v1 < 0 || !((int32_t)v1 < (int32_t)R[S2]))) goto next;
            w32(R[S3], r32(sp + 0x90u));
            copy_record(R[S1], r32(sp + 0xD0u) + 0x10u);
            R[S2] = v1;
        next:
            R[S3] += 0x10u;
            R[S1] += 0x10u;
            R[V0] = R[S4];
            R[S4] -= 1u;
            if (R[V0] == 0) break;
        }
    done:
        R[V0] = r32(R[SP] + 0xA4u);
        SPARE(COMPILED);
        return frame_out(0xD0, 0xA8, 9);
    }
    default:
        return leave_it(pc);
    }
}

/* ---- A square's place and angles at a position along its rows (USA 80028740). Names are guesses.
 * a0 an entry, a1 a position in 256ths of rows, a2 where six words go (place x, y, z from the row's three shorts and the
 * entry's origin, in 256ths, then the three angles of the second row: rows 0x4B, the second taken from the camera's entry
 * the same way as elsewhere), a3 where three more words go, or 0 (the shorts that follow). With a part of a row in the
 * position the place is blended towards the next row's, and the angles eased towards it. All zero for no row. */
int angle_eased(void);

int row_pose(void)
{
    uint32_t entry = R[A0], key = R[A1], out = R[A2], out2 = R[A3], sp = R[SP] - 0x78u, own = r32(entry + 4u), org = r32(own + 0x14u);
    uint32_t row, row2, a0, frac, v0, i, len, here[3], next[3];
    R[SP] = sp;
    row = row_at(entry, (uint32_t)((int32_t)key >> 8), sp);
    if (row == 0) {
        for (i = 0; i < 6; i++) w32(out + i * 4u, 0);
        if (out2) for (i = 0; i < 3; i++) w32(out2 + i * 4u, 0);
        R[V0] = 0;
        R[SP] = sp + 0x78u;
        SPARE(COMPILED);
        return 1;
    }
    if (entry == r32(V + 0xD4u)) {
        a0 = r32(V + 0xD8u);
    } else {
        uint32_t n;
        R[A0] = entry;
        R[A1] = 0x173;
        R[A2] = 0;
        R[A3] = 0;
        w32(sp + 0x10u, 0);
        w32(sp + 0x14u, 2);
        w32(sp + 0x18u, 0);
        property_value();
        n = R[V0];
        a0 = r32(own + (n * 3u + 1u + r32(r32(own + 0x10u) + 0x184u)) * 4u + 0x10u);
    }
    row2 = row_at(a0, (uint32_t)((int32_t)key >> 8) * 2u, sp);
    w32(out, (r32(org) + (uint32_t)i16(row)) << 8);
    w32(out + 4u, (r32(org + 4u) + (uint32_t)i16(row + 2u)) << 8);
    w32(out + 8u, (r32(org + 8u) + (uint32_t)i16(row + 4u)) << 8);
    w32(out + 0xCu, (uint32_t)i16(row2));
    w32(out + 0x10u, (uint32_t)i16(row2 + 2u));
    v0 = (uint32_t)i16(row2 + 4u);
    w32(out + 0x14u, v0);
    if (out2) {
        w32(out2, (uint32_t)i16(row2 + 6u));
        w32(out2 + 4u, (uint32_t)i16(row2 + 8u));
        v0 = (uint32_t)i16(row2 + 0xAu);
        w32(out2 + 8u, v0);
    }
    frac = key & 0xFFu;
    if (frac != 0) {
        uint32_t k;
        R[A0] = entry;
        R[A1] = 0x27F;
        R[A2] = 0;
        R[A3] = 2;
        property_length();
        len = R[V0];
        if ((int32_t)((key >> 8) + 1u) < (int32_t)len) {
            here[0] = (r32(org) + (uint32_t)i16(row + 6u)) << 8;
            here[1] = (r32(org + 4u) + (uint32_t)i16(row + 8u)) << 8;
            here[2] = (r32(org + 8u) + (uint32_t)i16(row + 0xAu)) << 8;
            next[0] = (uint32_t)i16(row2 + 0xCu);
            next[1] = (uint32_t)i16(row2 + 0xEu);
            next[2] = (uint32_t)i16(row2 + 0x10u);
            for (k = 0; k < 3; k++) {
                uint32_t cur = r32(out + k * 4u);
                w32(out + k * 4u, cur + (uint32_t)((int32_t)((here[k] - cur) * frac) >> 8));
            }
            for (k = 0; k < 3; k++) {
                R[A0] = r32(out + 0xCu + k * 4u);
                R[A1] = next[k];
                R[A2] = frac;
                angle_eased();
                w32(out + 0xCu + k * 4u, R[V0]);
                v0 = R[V0];
            }
        } else
            v0 = len;
    }
    R[V0] = v0;
    R[SP] = sp + 0x78u;
    SPARE(COMPILED);
    return 1;
}
