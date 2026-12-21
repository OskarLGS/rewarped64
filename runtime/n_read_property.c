/* Reading one property of something in a level file (its position along a path, its colours, a list of
 * numbers...). The properties live in one or more sets linked one to the next; each set has a sorted table of
 * 8-byte headers (the property's number, where its values are, a size and kind, how many keys it has), searched
 * by halves. A property can hold one row of values or one per key, each key placed along a scale (time or
 * distance, 8.8 fixed point), and each row its own length or a common one.
 *
 * The caller asks, in its fifth argument (how), for one of four things:
 *   0  the row of the key the position falls in (keys are looked up by halves too),
 *   1  the same, but only if the position is exactly on a key,
 *   2  the row whose number is given (third argument),
 *   any other: the values between that key and the next, blended by where the position falls between them,
 *      written to a buffer, element by element according to the property's kind (bytes, halves or words,
 *      signed or not, alone or in threes); copied as they are on the last key, or when the next key's row
 *      has another length.
 * It answers the address of the row (or of the buffer), or 0. The row's length goes back through a pointer,
 * and so does the header found.
 *
 * Compiled code, so v1, hi and lo are handed back as the original leaves them: the last value it happened to
 * put there. Nothing here calls anything. */
#include "r64.h"

static uint32_t hi, lo;
static uint32_t mult(uint32_t a, uint32_t b) { int64_t x = (int64_t)(int32_t)a * (int32_t)b; hi = (uint32_t)(x >> 32); return lo = (uint32_t)x; }
static int32_t h16(uint32_t a) { return (int16_t)mem_r16(a); }

/* blend one element: a + (b - a) * t / 256, rounded */
static uint32_t blend(int32_t a, int32_t b, uint32_t t) { return (uint32_t)((((int32_t)mult((uint32_t)(b - a), t) >> 7) + 1) >> 1) + (uint32_t)a; }

/* the length of the rows before row k: one length for all of them, or one each */
static uint32_t before(uint32_t lengths, uint32_t each, uint32_t k)
{
    uint32_t n = 0, i;
    if (!lengths) return mult(each, k);
    for (i = 0; i < k; i++) n += mem_r16(lengths + 2 * i);
    return n;
}

int read_property(void)
{
    uint32_t sp = cpu.r[SP], set = cpu.r[A0], id = cpu.r[A1], at = cpu.r[A2], first = cpu.r[A3];
    uint32_t length_out = mem_r32(sp + 0x10), how = mem_r32(sp + 0x14), dst = mem_r32(sp + 0x18), wanted = mem_r32(sp + 0x1C), header_out = mem_r32(sp + 0x20);
    uint32_t v0 = 0, v1 = cpu.r[V1], e = 0, lengths, keys, values, nkeys, size, length = 0, k = 0, n, kind;
    int32_t low, high, mid, pos;

    hi = cpu.hi; lo = cpu.lo;
    for (; set; set = mem_r32(set + 8)) { /* the header, by halves, in each set in turn */
        high = h16(set + 0xC) - 1;
        if (high < 0) continue;
        for (low = 0; low <= high; ) {
            v1 = (uint32_t)(mid = (low + high) >> 1);
            e = set + 0x10 + (uint32_t)mid * 8;
            if (h16(e) == (int32_t)id) goto found;
            if (h16(e) < (int32_t)id) low = mid + 1; else high = mid - 1;
        }
    }
    goto out;

found:
    if (header_out) mem_w32(header_out, e);
    lengths = set + 0xC + mem_r16(e + 2);
    nkeys = mem_r16(e + 6);
    size = mem_r8(e + 5);
    if (mem_r8(e + 4) & 0x40) keys = lengths + nkeys * 2; /* a length for every row */
    else { keys = lengths + 2; length = mem_r16(lengths); lengths = 0; }
    if (mem_r8(e + 4) & 0x20) values = keys + nkeys * 2; /* keys placed along the scale */
    else { values = keys; keys = 0; }
    values = (values + 3) & ~3u;
    v1 = (uint32_t)-4;

    if (how == 2) {
        if ((int32_t)at >= (int32_t)nkeys) goto out;
        k = at;
        goto row;
    }
    if (!keys) goto out;
    pos = (int32_t)at >> 8;
    if (pos < h16(keys)) goto out;
    high = (int32_t)nkeys - 1; /* the key the position falls in: past the last one, the last one */
    if (pos < h16(keys + (uint32_t)high * 2)) {
        for (low = 0;;) {
            v1 = (uint32_t)(mid = (low + high) >> 1);
            if (pos < h16(keys + (uint32_t)mid * 2)) { high = mid; continue; }
            low = mid;
            if (pos < h16(keys + (uint32_t)mid * 2 + 2)) break;
            low++;
        }
    } else low = high;
    k = (uint32_t)low;
    if (how == 0) goto row;
    if (how == 1) { if (h16(keys + k * 2) == pos) goto row; goto out; }

    /* the values between key k and the next */
    if (lengths) length = mem_r16(lengths + k * 2);
    n = wanted ? wanted : length;
    if ((int32_t)length < (int32_t)(first + n)) goto out;
    if (length_out) mem_w32(length_out, length);
    v1 = first + ((int32_t)k > 0 ? before(lengths, length, k) : 0);
    if (v1) values += mult(v1, size);
    v0 = dst;
    if (k == nkeys - 1 || (lengths && length != mem_r16(lengths + k * 2 + 2))) goto copy;
    {
        uint32_t next = values + mult(length, size), t;
        int32_t k0 = h16(keys + k * 2), k1 = h16(keys + k * 2 + 2), span = (k1 << 8) - (k0 << 8), along = (int32_t)at - (k0 << 8);
        v1 = (uint32_t)k0;
        if (!along) goto copy;
        v1 = mem_r8(e + 4);
        along <<= 8; /* the original divides as the processor does: a zero span would stop the game there */
        if (!span) { lo = along < 0 ? 1 : 0xFFFFFFFFu; hi = (uint32_t)along; }
        else if ((uint32_t)along == 0x80000000u && span == -1) { lo = (uint32_t)along; hi = 0; }
        else { lo = (uint32_t)(along / span); hi = (uint32_t)(along % span); }
        t = lo;
        kind = v1 & 0x1F;
        v1 = kind - 1;
        if (v1 >= 19) goto out;
        v1 = 0x800104E0u + 4 * v1; /* the original jumps through a table of the kinds */
        switch (kind) {
        case 1: case 17:
            for (; n; n--, values++, next++, dst++) {
                int32_t a = kind == 1 ? (int32_t)mem_r8(values) : (int8_t)mem_r8(values), b = kind == 1 ? (int32_t)mem_r8(next) : (int8_t)mem_r8(next);
                mem_w8(dst, blend(a, b, t)); v1 = 0;
            }
            break;
        case 2: case 18:
            for (; n; n--, values += 2, next += 2, dst += 2) {
                int32_t a = kind == 2 ? (int32_t)mem_r16(values) : h16(values), b = kind == 2 ? (int32_t)mem_r16(next) : h16(next);
                mem_w16(dst, blend(a, b, t)); v1 = 0;
            }
            break;
        case 3: case 4: case 5: case 19:
            for (; n; n--, values += 4, next += 4, dst += 4) { mem_w32(dst, blend((int32_t)mem_r32(values), (int32_t)mem_r32(next), t)); v1 = 0; }
            break;
        case 6:
            for (; n; n--, values += 6, next += 6, dst += 6) {
                mem_w16(dst, blend(h16(values), h16(next), t));
                mem_w16(dst + 2, blend(h16(values + 2), h16(next + 2), t));
                mem_w16(dst + 4, blend(h16(values + 4), h16(next + 4), t)); v1 = 0;
            }
            break;
        case 7:
            for (; n; n--, values += 12, next += 12, dst += 12) {
                mem_w32(dst, blend((int32_t)mem_r32(values), (int32_t)mem_r32(next), t));
                mem_w32(dst + 4, blend((int32_t)mem_r32(values + 4), (int32_t)mem_r32(next + 4), t));
                mem_w32(dst + 8, blend((int32_t)mem_r32(values + 8), (int32_t)mem_r32(next + 8), t)); v1 = 0;
            }
            break;
        }
        goto out;
    }
copy: /* key k's values as they are */
    for (n = mult(n, size); n; n--) { mem_w8(dst++, mem_r8(values++)); v1 = 0; }
    goto out;

row: /* the address of row k */
    if (lengths) length = mem_r16(lengths + k * 2);
    if ((int32_t)first >= (int32_t)length) goto out;
    if (length_out) mem_w32(length_out, length);
    v1 = first + ((int32_t)k > 0 ? before(lengths, length, k) : 0);
    if (v1) values += mult(v1, size);
    v0 = values;

out:
    cpu.r[V0] = v0; cpu.r[V1] = v1; cpu.hi = hi; cpu.lo = lo;
    return 1;
}
