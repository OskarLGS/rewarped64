/* A packed disc (tools/pack.py) read in place of a disc image: only the game's files, and
 * level pages rebuilt from entries that are stored once each, compressed. Tables stay in
 * the file and are looked up there: a cartridge has no seek time, and memory is short.
 * ponytail: one page remembered; the game reads a page's 32 sectors in a row. */
#ifdef N64
#include <libdragon.h>
#include <malloc.h>
#endif
#include "r64.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PAGE = 0x10000 };
static FILE *f;
static uint32_t n_extents, n_pages, n_entries, *extents;
#ifdef R64_OLD_PAGES
static uint8_t page[PAGE + 64] __attribute__((aligned(16))); /* zeros behind: see pack_old.c */
uint32_t pack_old_squeeze(const uint8_t *in, uint32_t n, uint8_t *out);
uint32_t pack_old_fast(const uint8_t *in, uint32_t n, uint8_t *out);
#elif defined R64_POOL && defined N64
#define NO_PAGE_ROOM /* no whole page is ever made: parts of it, below */
#define arrived(end) ((void)0)
#else
static uint8_t page_room[PAGE] __attribute__((aligned(16))), *page = page_room;
#endif
#ifndef NO_PAGE_ROOM
static uint32_t page_no = ~0u;
#endif

enum { PIECE = 2048 };
#ifdef PACK_AHEAD
static uint8_t in_rooms[2][PIECE + 16] __attribute__((aligned(16))), *in_buf = in_rooms[0]; /* the second: of what is unpacked a little at a time (Half) */
#else
static uint8_t in_buf[PIECE + 16] __attribute__((aligned(16)));
#endif

/* ---- Bytes of the pack: at() says from where, get() brings the next ones. On the N64 straight from the cartridge:
 * its library of files, and C's on top of that, copied everything twice more. ---- */
#ifdef N64
static uint32_t rom, pos;
#ifdef R64_POOL
static int list_half;         /* a list is half made (lists_ahead), with in_buf and the tables for itself: whoever wants something else of the pack waits for its end */
static void list_ends(void);
static void at(uint32_t p) { if (list_half) list_ends(); pos = p; }
#else
static void at(uint32_t p) { pos = p; }
#endif
/* Into a buffer that shares no line of the cache with anything else (in_buf, page). RAM and cartridge both even or both odd. */
static void bring(uint8_t *to, uint32_t n)
{
    data_cache_hit_writeback_invalidate(to, n);
    dma_read(to, rom + pos, n);
    pos += n;
}
static uint32_t ahead_n, ahead_pos; /* what is on its way to the half of in_buf not being read (fill) */
static uint8_t *ahead_to;
static const uint8_t *piece(uint32_t n) /* up to PIECE bytes, in in_buf */
{
    uint32_t odd = pos & 1;
    ahead_n = 0;
    pos -= odd;
    bring(in_buf, n + odd);
    return in_buf + odd;
}
static void get(void *to, uint32_t n)
{
    uint8_t *o = to;
    uint32_t k;
    for (; n; n -= k, o += k) { k = n < PIECE ? n : PIECE; memcpy(o, piece(k), k); }
}
#ifndef NO_PAGE_ROOM
/* The end of a page that lies in the cartridge as it is comes while the game's memory is being filled with its start: asked
 * for by pieces of a sector, the next one as soon as the one before is here (arrived). */
static uint32_t here = PAGE, asked, run_end, run_pos;
static void ask(void)
{
    uint32_t end = (asked | (PIECE - 1)) + 1;
    if (end > run_end) end = run_end;
    dma_read_async(page + asked, rom + run_pos, end - asked);
    run_pos += end - asked;
    asked = end;
}
static void arrived(uint32_t end) /* waits until the page is there up to that byte */
{
    if (end > run_end) end = run_end;
    while (here < end) {
        dma_wait();
        here = asked;
        if (asked < run_end) ask();
    }
}
static void come(uint32_t from, uint32_t end) /* the bytes at pos, to that part of the page */
{
    data_cache_hit_writeback_invalidate(page + from, end - from);
    here = asked = from; run_end = end; run_pos = pos;
    ask();
}
static void stored(uint32_t o, uint32_t n) /* n bytes as they are, into the page */
{
    if ((o ^ pos) & 1) get(page + o, n); else bring(page + o, n);
}
#endif
#else
static void at(uint32_t pos) { fseek(f, (long)pos, SEEK_SET); }
static void get(void *to, uint32_t n) { if (fread(to, 1, n, f) != n) fatal("packed disc: short read"); }
static const uint8_t *piece(uint32_t n) { get(in_buf, n); return in_buf; }
static void stored(uint32_t o, uint32_t n) { get(page + o, n); }
#define arrived(end) ((void)0)
#endif
static uint32_t word(void)
{
    uint8_t b[4];
    get(b, 4);
    return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

static void words(uint32_t *to, uint32_t n) /* the next n, in one go: on the N64 each go to the cartridge costs as much as a hundred bytes */
{
    get(to, 4 * n);
    while (n--) to[n] = le_r32((const uint8_t *)(to + n));
}
/* What a page is made of: a recipe says where its entries are. */
typedef struct { uint32_t at, left, n, ids[32]; } Recipe;
typedef struct { uint32_t where, size, next; } Entry; /* size: with the compressor's settings above */
static uint32_t recipe_open(Recipe *r, uint32_t p) /* the length of its table, which comes next in the pack */
{
    uint32_t i;
    at(20 + 16 * n_extents + 4 * p);
    r->at = word();
    at(r->at);
    i = word(); r->left = r->n = i >> 16;
    r->at += 4 + (i & 0xFFFF);
    return i & 0xFFFF;
}
static uint32_t recipe_next(Recipe *r, Entry *e) /* its number */
{
    enum { AT_ONCE = sizeof r->ids / 4 };
    uint32_t k = (r->n - r->left) % AT_ONCE, id;
    if (!k) { uint32_t n = r->left < AT_ONCE ? r->left : (uint32_t)AT_ONCE; at(r->at); words(r->ids, n); r->at += 4 * n; }
    r->left--;
    id = r->ids[k];
    if (id >= n_entries) fatal("packed disc: bad data");
    at(20 + 16 * n_extents + 4 * n_pages + 8 * id);
    words(&e->where, 3);
    return id;
}

/* ---- LZMA, the decoder alone: bits come out of an arithmetic coder,
 * each guessed with a probability that learns; the bits spell literals and "copy n bytes
 * from d bytes back". The output so far is the only history a stream may point into.
 * The coder's state lives in locals and the steps are macros: kept in globals and passed to
 * functions, every bit cost a load and a store, and on the N64 a 64 KB page took a quarter of a second. ---- */
static uint32_t in_left;
static uint32_t list_tables; /* where in the pack those of the draw order lists are (unlist); 0: it has none */
static uint16_t *lists_in;   /* the probs that have them built behind LZMA's own */
enum { N_PROBS = 1846 + (0x300 << 4) }; /* settings with lc + lp up to 4 */
static uint16_t *probs; /* 28 KB, asked for when the first LZMA entry is unpacked: a pack made with fast never needs them,
                         * and on the N64 memory that is always taken pushed the game's memory up a 64 KB step (docs/06) */
enum { IS_MATCH = 0, IS_REP = 192, IS_REP_G0 = 204, IS_REP_G1 = 216, IS_REP_G2 = 228, IS_REP0_LONG = 240,
       POS_SLOT = 432, POS_SPEC = 688, ALIGN = 802, LEN = 818, REP_LEN = 1332, LIT = 1846,
       L_CHOICE = 0, L_CHOICE2 = 1, L_LOW = 2, L_MID = 130, L_HIGH = 258 };

/* The next piece of the stream; zeros past its end (a stream may read a few bytes beyond it). */
#ifdef N64
/* In two halves: while one is unpacked the other one comes, so that the processor does not stand waiting for the cartridge. */
static const uint8_t *fill(const uint8_t **end)
{
    enum { HALF = PIECE / 2 };
    uint32_t odd = pos & 1, n = in_left < HALF - odd ? in_left : HALF - odd;
    uint8_t *to = in_buf;
    if (!n) { memset(in_buf, 0, 8); *end = in_buf + 8; return in_buf; }
    if (ahead_n == n && ahead_pos == pos && (ahead_to == in_buf || ahead_to == in_buf + HALF)) { to = ahead_to; dma_wait(); pos += n; }
    else { pos -= odd; bring(to, n + odd); }
    in_left -= n;
    ahead_n = in_left < HALF ? in_left : HALF;
    if (ahead_n && !(pos & 1)) {
        ahead_to = to == in_buf ? in_buf + HALF : in_buf; ahead_pos = pos;
        data_cache_hit_writeback_invalidate(ahead_to, ahead_n);
        dma_read_async(ahead_to, rom + pos, ahead_n);
    } else ahead_n = 0;
    *end = to + odd + n;
    return to + odd;
}
#else
static const uint8_t *fill(const uint8_t **end)
{
    uint32_t n = in_left < PIECE ? in_left : (uint32_t)PIECE;
    const uint8_t *p;
    if (!n) { memset(in_buf, 0, 8); *end = in_buf + 8; return in_buf; }
    p = piece(n);
    in_left -= n;
    *end = p + n;
    return p;
}
#endif
#define IN() (ip == iend ? (ip = fill(&iend), *ip++) : *ip++)
#define NORM() do { if (range < (1u << 24)) { range <<= 8; code = code << 8 | IN(); } } while (0)
#define BIT(p, b) do { uint16_t *p_ = (p); uint32_t bound_ = (range >> 11) * *p_; \
    if (code < bound_) { range = bound_; *p_ = (uint16_t)(*p_ + ((2048 - *p_) >> 5)); b = 0; } \
    else { range -= bound_; code -= bound_; *p_ = (uint16_t)(*p_ - (*p_ >> 5)); b = 1; } NORM(); } while (0)
#define TREE(p, n, v) do { uint16_t *t_ = (p); uint32_t m_ = 1, b_; int i_; \
    for (i_ = 0; i_ < (n); i_++) { BIT(t_ + m_, b_); m_ = m_ << 1 | b_; } (v) = m_ - (1u << (n)); } while (0)
#define TREE_BACK(p, n, v) do { uint16_t *t_ = (p); uint32_t m_ = 1, v_ = 0, b_; int i_; \
    for (i_ = 0; i_ < (n); i_++) { BIT(t_ + m_, b_); m_ = m_ << 1 | b_; v_ |= b_ << i_; } (v) = v_; } while (0)
#define LENGTH(p, ps, v) do { uint16_t *l_ = (p); uint32_t c_; BIT(l_ + L_CHOICE, c_); \
    if (!c_) TREE(l_ + L_LOW + (ps) * 8, 3, v); \
    else { BIT(l_ + L_CHOICE2, c_); if (!c_) { TREE(l_ + L_MID + (ps) * 8, 3, v); (v) += 8; } else { TREE(l_ + L_HIGH, 8, v); (v) += 16; } } } while (0)

/* An entry unpacked a little at a time (pack_ahead): what the decoder knew where it stopped. */
typedef struct { uint32_t until; /* when to stop, by the processor's clock */
                 int going; uint32_t o, state, rep0, rep1, rep2, rep3, range, code, off, held, bits, nlit; const uint8_t *ip, *iend; } Half;
#ifdef PACK_AHEAD
enum { STRETCH = 256 }; /* bytes between two looks at the clock */
#define LATE(h) ((int32_t)(C0_COUNT() - (h)->until) >= 0)
#else
enum { STRETCH = 1 << 30 };
#define LATE(h) 0
#endif

/* ---- aPLib (tools/pack.py fast): bits say literal or "copy from d back", no probabilities to
 * keep, so it unpacks many times faster than LZMA for a fifth more room. As libdragon reads it. ---- */
static int unaplib(uint8_t *out, uint32_t size, Half *h) /* 0: it goes on another time */
{
    const uint8_t *ip = in_buf, *iend = in_buf;
    uint32_t o = 1, off = 0, n, held = 0, bits = 0, nlit = 3, limit = size;
#define ABIT() (bits ? (--bits, held >> bits & 1) : (held = IN(), bits = 7, held >> 7 & 1))
    if (h && h->going) { o = h->o; off = h->off; held = h->held; bits = h->bits; nlit = h->nlit; ip = h->ip; iend = h->iend; }
    else out[0] = (uint8_t)IN();
    if (h) limit = o;
    for (;;) {
        if (o >= limit) {
            if (o >= size) break;
            if (LATE(h)) { h->going = 1; h->o = o; h->off = off; h->held = held; h->bits = bits; h->nlit = nlit; h->ip = ip; h->iend = iend; return 0; }
            limit = o + STRETCH < size ? o + STRETCH : size;
        }
        if (!ABIT()) { out[o++] = (uint8_t)IN(); nlit = 3; continue; }
        if (!ABIT()) {
            uint32_t g = 1;
            do g = g << 1 | ABIT(); while (ABIT());
            if (g >= nlit) {
                off = (g - nlit) << 8 | IN();
                n = 1; do n = n << 1 | ABIT(); while (ABIT());
                n += off < 128 || off >= 32000 ? 2 : off >= 1280;
            } else { n = 1; do n = n << 1 | ABIT(); while (ABIT()); }
        } else if (!ABIT()) {
            uint32_t cmd = IN();
            if (!cmd) break;
            off = cmd >> 1; n = 2 + (cmd & 1);
        } else {
            uint32_t d = ABIT() << 3; d |= ABIT() << 2; d |= ABIT() << 1; d |= ABIT();
            if (d > o) fatal("packed disc: bad data");
            out[o] = d ? out[o - d] : 0; o++;
            nlit = 3;
            continue;
        }
        if (!off || off > o || o + n > size) fatal("packed disc: bad data");
        for (; n; n--, o++) out[o] = out[o - off];
        nlit = 2;
    }
#undef ABIT
    if (o != size) fatal("packed disc: bad data");
    return 1;
}

/* ---- Draw order lists (tools/lists.py, where the bits of a block are explained): what goes away at each place is known by following the
 * list, so only the changes are read, each number with the codes of its kind. In the room of the probabilities: the list before and the
 * one after where LZMA has its own, which it makes again for each entry, and the tables behind, where they stay. ---- */
enum { T_N, T_HI, T_OUT, T_IN, T_MANY, T_HI2, T_KIND, T_FAR, TABLES, LONGEST_CODE = 12, LARGE = 254, MOST = 2047, LISTS_FROM = LIT + (0x300 << 3) };
typedef struct { uint16_t quick[256]; /* by the next eight bits: value << 4 | length; 0: it is longer */
                 uint16_t first[LONGEST_CODE + 2], past[LONGEST_CODE + 2]; /* of each length, the first code and the one after the last */
                 uint8_t before[LONGEST_CODE + 2], order[256]; /* how many values have shorter codes; the values, in order of code */ } Codes;
typedef char lists_fit[LISTS_FROM + sizeof(Codes) * TABLES / 2 <= N_PROBS && 2 * (MOST + 1) <= LISTS_FROM ? 1 : -1];
static void probs_open(void) /* a pack with draw order lists has no entry with the settings that ask for most (pack.py): 5 KB less */
{
    if (!probs && !(probs = malloc(list_tables ? 2 * LISTS_FROM + sizeof(Codes) * TABLES : 2 * N_PROBS))) fatal("packed disc: no memory");
}

static void lists_open(void) /* the tables, from the lengths of their codes */
{
    Codes *c = (Codes *)(void *)(probs + LISTS_FROM);
    uint32_t t, v, n, k, code, was = 0;
#ifdef N64
    was = pos;
#else
    was = (uint32_t)ftell(f);
#endif
    if (!list_tables) fatal("packed disc: bad data");
    for (t = 0; t < TABLES; t++, c++) {
        uint8_t size[128];
        at(list_tables + 128 * t); get(size, 128);
        memset(c, 0, sizeof *c);
        for (n = 1, k = 0, code = 0; n <= LONGEST_CODE; n++, code <<= 1) {
            c->first[n] = (uint16_t)code; c->before[n] = (uint8_t)k;
            for (v = 0; v < 256; v++) if ((size[v / 2] >> (v & 1 ? 0 : 4) & 15) == n) {
                if (n <= 8) { uint32_t i = code << (8 - n), end = (code + 1) << (8 - n); for (; i < end && i < 256; i++) c->quick[i] = (uint16_t)(v << 4 | n); }
                c->order[k++ & 255] = (uint8_t)v; code++;
            }
            c->past[n] = (uint16_t)code;
        }
    }
    at(was);
    lists_in = probs;
}

typedef struct { uint32_t held, bits; const uint8_t *ip, *iend; } Bits;
static uint32_t taken_bits(Bits *b, uint32_t n) /* the next n, 16 at most */
{
    const uint8_t *ip = b->ip, *iend = b->iend;
    while (b->bits < n) { b->held = b->held << 8 | IN(); b->bits += 8; }
    b->ip = ip; b->iend = iend;
    b->bits -= n;
    return b->held >> b->bits & ((1u << n) - 1);
}
static uint32_t long_code(uint32_t held, uint32_t *bits, const Codes *c) /* one of more than eight bits */
{
    uint32_t n, q;
    for (n = 9; ; n++) {
        if (n > LONGEST_CODE) fatal("packed disc: bad data");
        q = held >> (*bits - n) & ((1u << n) - 1);
        if (q < c->past[n]) break;
    }
    *bits -= n;
    return c->order[(c->before[n] + q - c->first[n]) & 255];
}
#define AT_LEAST(n) do { if (bits < (n)) { const uint8_t *ip = b->ip, *iend = b->iend; do { held = held << 8 | IN(); bits += 8; } while (bits <= 24); b->ip = ip; b->iend = iend; b->held = held; } } while (0)
static __attribute__((noinline)) uint32_t taken_code(Bits *b, const Codes *c) /* the value whose code comes next */
{
    uint32_t held = b->held, bits = b->bits, q;
    AT_LEAST(LONGEST_CODE);
    q = c->quick[held >> (bits - 8) & 255];
    if (q) { b->bits = bits - (q & 15); return q >> 4; }
    q = long_code(held, &bits, c);
    b->bits = bits;
    return q;
}
/* A polygon's name: the high byte by its place in the row, which goes first. It is nearly all that there is in a list: what taken_code and taken_bits
 * do is here again, or each would be three calls; and the row moves by a few places, for which a call to memmove is too much. */
static __attribute__((noinline, optimize("no-tree-loop-distribute-patterns"))) uint32_t taken_name(Bits *b, const Codes *c, uint8_t *row)
{
    uint32_t held = b->held, bits = b->bits, r, q;
    AT_LEAST(LONGEST_CODE + 8);
    q = c->quick[held >> (bits - 8) & 255];
    if (q) { bits -= q & 15; r = q >> 4; } else r = long_code(held, &bits, c);
    bits -= 8; b->bits = bits;
    if (r) { uint8_t h = row[r]; do row[r] = row[r - 1]; while (--r); row[0] = h; }
    return (uint32_t)row[0] << 8 | (held >> bits & 255);
}
typedef struct { uint64_t v; } __attribute__((packed, aligned(2), may_alias)) Four; /* names, wherever they begin */
static __attribute__((noinline)) void names_copied(uint16_t *to, const uint16_t *from, uint32_t n) /* most of a list is as in the point before: what lies between two changes */
{
    for (; n >= 4; n -= 4, to += 4, from += 4) ((Four *)to)->v = ((const Four *)from)->v;
    for (; n; n--) *to++ = *from++;
}

/* part: 0 all of it; 1 begin it, and 2 go on, but only until the clock says lists_until: then 0 is the answer, and all that it needs to go on is in half_way */
static uint32_t lists_until;
static struct { Bits in; uint32_t o, first, last, items, count, table, start; uint16_t *now, *then; uint8_t row[256]; } half_way;
__attribute__((optimize("Os"))) static int unlist(uint8_t *out, uint32_t size, int part) /* small: 4 MB have no room to spare */
{
    Bits in = { 0, 0, in_buf, in_buf };
    uint32_t o = 0, first, last, items, i, k, n, p, v, count, table = 0, start = 0;
    uint16_t *now, *then;
    const Codes *c;
    uint8_t row[256];
    if (lists_in != probs) lists_open();
    c = (const Codes *)(const void *)(probs + LISTS_FROM);
    now = probs; then = probs + MOST + 1;
    if (part == 2) {
        in = half_way.in; o = half_way.o; first = half_way.first; last = half_way.last; items = half_way.items; count = half_way.count; table = half_way.table; start = half_way.start;
        now = half_way.now; then = half_way.then; memcpy(row, half_way.row, sizeof row);
        goto going_on;
    }
    for (i = 0; i < 256; i++) row[i] = (uint8_t)i;
#define TAKE(b, to) ((to) = taken_bits(&in, b))
#define CODE(t, to) ((to) = taken_code(&in, c + (t)))
#define NAME(t, to) ((to) = (uint16_t)taken_name(&in, c + (t), row))
#define PUT(v_) do { uint32_t w_ = (v_); if (o + 2 > size) fatal("packed disc: bad data"); out[o] = (uint8_t)w_; out[o + 1] = (uint8_t)(w_ >> 8); o += 2; } while (0)
#define SET(at_, v_) do { uint32_t a_ = (at_), w_ = (v_); if (a_ + 2 > size) fatal("packed disc: bad data"); out[a_] = (uint8_t)w_; out[a_ + 1] = (uint8_t)(w_ >> 8); } while (0)
#define GOT(at_) (out[at_] | (uint32_t)out[(at_) + 1] << 8)
#define ENTRY() do { if (first) { if (table + 4 > size) fatal("packed disc: bad data"); v = o; SET(table, v); SET(table + 2, 0); table += 4; } } while (0)
#define FULL() do { PUT(count); PUT(0); for (i = 0; i < count; i++) PUT(now[i]); if (count & 1) PUT(0); } while (0)
    TAKE(1, first); TAKE(1, last); TAKE(14, items);
    if (first) {
        if (size < 20) fatal("packed disc: bad data");
        for (; o < 12; o++) { TAKE(8, v); out[o] = (uint8_t)v; }
        TAKE(16, n); PUT(n); PUT(0);
        table = o; o += 4 * (n + 1); start = n + 1; /* so many ends of items to write */
    }
    TAKE(12, count);
    if (count > MOST) fatal("packed disc: bad data");
    for (i = 0; i < count; i++) NAME(T_HI, now[i]);
    if (first) { ENTRY(); FULL(); start--; items--; }
    items -= last;
going_on:
    for (; items; items--) {
        uint32_t head = o, out_at, out_end, in_at, in_end, sw_at, many[3], here, taken, made, left_out, left_in, g;
#ifdef N64
        if (part && (int32_t)(C0_COUNT() - lists_until) >= 0) {
            half_way.in = in; half_way.o = o; half_way.first = first; half_way.last = last; half_way.items = items; half_way.count = count; half_way.table = table; half_way.start = start;
            half_way.now = now; half_way.then = then; memcpy(half_way.row, row, sizeof row);
            return 0;
        }
#endif
        ENTRY(); start -= first;
        for (k = 0; k < 3; k++) { CODE(T_N, many[k]); if (many[k] == LARGE) TAKE(12, many[k]); }
        o += 8;
        out_at = o;
        for (p = 0, k = many[0]; k; k--) { /* room for the names, which are found below */
            n = 0;
            CODE(T_OUT, v);
            if (v == LARGE) { TAKE(12, v); TAKE(4, n); }
            p += v; PUT(n << 12 | p); o += 2 * (n + 1);
        }
        out_end = o; if ((o - head) & 2) PUT(0xFFFF);
        SET(head + 4, (o - head) / 2 - 2);
        in_at = o;
        for (p = 0, k = many[1]; k; k--) {
            CODE(T_IN, v); if (v == LARGE) TAKE(12, v);
            CODE(T_MANY, n);
            p += v; PUT(n << 12 | p);
            for (n++; n; n--) { NAME(T_HI2, v); PUT(v); }
        }
        in_end = o; if ((o - head) & 2) PUT(0xFFFF);
        SET(head + 6, (o - head) / 2 - 2);
        /* the list that follows */
        here = taken = made = left_out = left_in = 0;
        {
            uint32_t next_out = 1u << 20, next_in = 1u << 20, to;
#define NEXT_OUT() do { if (!left_out && out_at < out_end) { g = GOT(out_at); out_at += 2; left_out = (g >> 12) + 1; next_out = (g & 0xFFF) - 1; } else if (left_out) next_out++; else next_out = 1u << 20; } while (0)
#define NEXT_IN() do { if (!left_in) { if (in_at < in_end) { g = GOT(in_at); in_at += 2; left_in = (g >> 12) + 1; next_in = (g & 0xFFF) + taken; } else next_in = 1u << 20; } } while (0)
            NEXT_OUT(); NEXT_IN();
            for (;;) {
                to = next_out < next_in ? next_out : next_in;
                if (to >= 1u << 20) to = count;
                if (to > count || made + to - here > MOST) fatal("packed disc: bad data");
                if (here < to) { names_copied(then + made, now + here, to - here); made += to - here; here = to; }
                if (next_out == here) {
                    if (here >= count) fatal("packed disc: bad data");
                    SET(out_at, now[here]); out_at += 2; here++; taken++; left_out--;
                    if (next_in < 1u << 20) next_in++;
                    NEXT_OUT();
                } else if (next_in == here) {
                    if (made >= MOST) fatal("packed disc: bad data");
                    then[made++] = (uint16_t)GOT(in_at); in_at += 2; left_in--;
                    NEXT_IN();
                } else break;
            }
        }
        count = made;
        { uint16_t *t = now; now = then; then = t; }
        /* who changes places with whom */
        sw_at = o;
        for (p = 0, k = many[2]; k; k--) {
            uint32_t kind;
            CODE(T_KIND, kind); CODE(T_FAR, v); if (v == LARGE) TAKE(11, v);
            if (kind & 64) { p += v; PUT(0x4000 | v << 5 | (kind & 31)); } else { p = (p + v) & 0x7FF; PUT(kind << 11 | p); }
        }
        for (g = 0, i = sw_at; i < o; i += 2) {
            uint32_t w = GOT(i), apart;
            if (w == 0xFFFF) break;
            if (w & 0x8000) { g = w & 0x7FF; apart = w >> 11 & 15; }
            else if (w & 0x4000) { g += w >> 5 & 0x1FF; apart = (w & 31) + 16; }
            else if (w & 0x2000) { g = w & 0x7FF; if (g >= count) fatal("packed disc: bad data"); now[g] ^= w & 0x1800; continue; }
            else { i += 2; g = w & 0xFFF; apart = i < o ? GOT(i) & 0xFFF : 0; }
            if (g + apart + 1 >= count) fatal("packed disc: bad data");
            v = now[g]; now[g] = now[g + apart + 1]; now[g + apart + 1] = (uint16_t)v;
        }
        if ((o - head) & 2) PUT(0xFFFF);
        SET(head, (o - head) / 2 - 2); SET(head + 2, 1);
    }
    if (last) { ENTRY(); start -= first; FULL(); }
    if (first) for (p = o; ; ) {
        if (table + 4 > size) fatal("packed disc: bad data");
        SET(table, p); SET(table + 2, p >> 16); table += 4;
        if (!--start) break;
        TAKE(14, v); p += 4 * v;
    }
    TAKE(8, n);
    for (; n; n--) { TAKE(12, i); TAKE(16, v); SET(2 * i, v); }
    if (o != size) fatal("packed disc: bad data");
    return 1;
#undef TAKE
#undef CODE
#undef NAME
#undef PUT
#undef SET
#undef GOT
#undef ENTRY
#undef FULL
#undef NEXT_OUT
#undef NEXT_IN
}

#ifndef NO_PAGE_ROOM
/* A page of textures, in blocks of 16 bytes by 32 rows (pack.py, in_blocks). */
static void unblock(uint8_t *out)
{
    uint32_t i, b;
    for (i = 0; i < PAGE; i += 512) {
        const uint8_t *block = piece(512);
        for (b = 0; b < 32; b++) memcpy(out + i / 0x4000 * 0x4000 + b * 512 + i % 0x4000 / 32, block + b * 16, 16);
    }
}
#endif

static int unpack_some(uint8_t *out, uint32_t size, uint32_t packed, uint32_t settings, Half *h) /* 0: it goes on another time, with the same */
{
    /* what a byte is guessed from: lc bits of the one before, and its place in groups of 2^lp and 2^pb bytes */
    uint32_t lc = settings ? settings % 9 : 3, lp = settings / 9 % 5, pb = settings ? settings / 45 : 2, n_probs = LIT + (0x300u << (lc + lp));
    uint32_t o = 0, state = 0, rep0 = 0, rep1 = 0, rep2 = 0, rep3 = 0, len, i, b, range, code, limit = size;
    const uint8_t *ip = in_buf, *iend = in_buf;
    if (!h || !h->going) in_left = packed;
    if (settings == 255) return unaplib(out, size, h);
    if (settings == 253) { probs_open(); (void)unlist(out, size, 0); return 1; }
    if (lc + lp > (list_tables ? 3 : 4) || pb > 4) fatal("packed disc: bad data");
    probs_open();
    if (h && h->going) { o = h->o; state = h->state; rep0 = h->rep0; rep1 = h->rep1; rep2 = h->rep2; rep3 = h->rep3; range = h->range; code = h->code; ip = h->ip; iend = h->iend; }
    else {
        for (i = 0; i < n_probs; i++) probs[i] = 1024;
        range = 0xFFFFFFFF; code = 0;
        for (i = 0; i < 5; i++) code = code << 8 | IN();
    }
    if (h) limit = o;
    for (;;) {
        if (o >= limit) {
            if (o >= size) break;
            if (LATE(h)) { h->going = 1; h->o = o; h->state = state; h->rep0 = rep0; h->rep1 = rep1; h->rep2 = rep2; h->rep3 = rep3; h->range = range; h->code = code; h->ip = ip; h->iend = iend; return 0; }
            limit = o + STRETCH < size ? o + STRETCH : size;
        }
        uint32_t ps = o & ((1u << pb) - 1);
        BIT(probs + IS_MATCH + (state << 4) + ps, b);
        if (!b) {
            uint16_t *p = probs + LIT + 0x300 * (((o & ((1u << lp) - 1)) << lc) + (o ? out[o - 1] >> (8 - lc) : 0));
            uint32_t sym = 1;
            if (state >= 7) {
                uint32_t mb = out[o - rep0 - 1];
                do {
                    uint32_t m = (mb >> 7) & 1;
                    mb <<= 1;
                    BIT(p + ((1 + m) << 8) + sym, b);
                    sym = sym << 1 | b;
                    if (m != b) break;
                } while (sym < 0x100);
            }
            while (sym < 0x100) { BIT(p + sym, b); sym = sym << 1 | b; }
            out[o++] = (uint8_t)sym;
            state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
            continue;
        }
        BIT(probs + IS_REP + state, b);
        if (b) {
            BIT(probs + IS_REP_G0 + state, b);
            if (!b) {
                BIT(probs + IS_REP0_LONG + (state << 4) + ps, b);
                if (!b) {
                    if (rep0 >= o) fatal("packed disc: bad data");
                    state = state < 7 ? 9 : 11;
                    out[o] = out[o - rep0 - 1]; o++;
                    continue;
                }
            } else {
                uint32_t d;
                BIT(probs + IS_REP_G1 + state, b);
                if (!b) d = rep1;
                else {
                    BIT(probs + IS_REP_G2 + state, b);
                    if (!b) d = rep2;
                    else { d = rep3; rep3 = rep2; }
                    rep2 = rep1;
                }
                rep1 = rep0; rep0 = d;
            }
            LENGTH(probs + REP_LEN, ps, len);
            state = state < 7 ? 8 : 11;
        } else {
            uint32_t slot;
            rep3 = rep2; rep2 = rep1; rep1 = rep0;
            LENGTH(probs + LEN, ps, len);
            state = state < 7 ? 7 : 10;
            TREE(probs + POS_SLOT + ((len < 4 ? len : 3) << 6), 6, slot);
            if (slot < 4) rep0 = slot;
            else {
                int direct = (int)(slot >> 1) - 1;
                rep0 = (2 | (slot & 1)) << direct;
                if (slot < 14) { uint32_t v; TREE_BACK(probs + POS_SPEC + rep0 - slot, direct, v); rep0 += v; }
                else {
                    uint32_t v = 0;
                    for (direct -= 4; direct > 0; direct--) {
                        range >>= 1;
                        if (code >= range) { code -= range; v = v << 1 | 1; } else v <<= 1;
                        NORM();
                    }
                    rep0 += v << 4;
                    TREE_BACK(probs + ALIGN, 4, v);
                    rep0 += v;
                }
                if (rep0 == 0xFFFFFFFF) break; /* an end mark */
            }
        }
        if (rep0 >= o) fatal("packed disc: bad data");
        for (len += 2; len && o < size; len--, o++) out[o] = out[o - rep0 - 1];
    }
    if (o != size) fatal("packed disc: bad data");
    return 1;
}
static void unpack(uint8_t *out, uint32_t size, uint32_t packed, uint32_t settings) { (void)unpack_some(out, size, packed, settings, 0); }

#ifdef TEXTURE_CART
uint32_t pack_textures;
static struct { uint32_t name, sum; } *sheets; /* 1 KB: kept, because a level's start asks for eight */
static uint32_t n_sheets;
static void textures_open(void)
{
    char mark[4];
    uint32_t index, i;
    fseek(f, -32, SEEK_END); at((uint32_t)ftell(f));
    get(mark, 4);
    if (memcmp(mark, "R64T", 4)) fatal("this pack does not have its textures apart: make it with tools/pack.py <image> <out> nodemo sounds textures");
    pack_textures = word(); index = word(); n_sheets = word();
    if (!(sheets = lasting(n_sheets * sizeof *sheets))) fatal("packed disc: no memory");
    at(index);
    for (i = 0; i < n_sheets; i++) sheets[i].name = word(), sheets[i].sum = word();
}

int pack_texture(uint32_t name, uint32_t sum)
{
    uint32_t i;
    for (i = 0; i < n_sheets; i++) if (sheets[i].sum == sum && sheets[i].name == name) return (int)i;
    return -1;
}

void pack_texture_bytes(uint32_t from, uint8_t *out, uint32_t n)
{
    at(pack_textures + from);
    get(out, n);
}
#endif

#ifdef SOUND_CART
uint32_t pack_sounds;
static uint32_t sound_index, n_sounds;
static void sounds_open(void)
{
    char mark[4];
    fseek(f, -16, SEEK_END); at((uint32_t)ftell(f));
    get(mark, 4);
    if (memcmp(mark, "R64O", 4)) fatal("this pack does not have its recordings apart: make it with tools/pack.py <image> <out> nodemo sounds");
    pack_sounds = word(); sound_index = word(); n_sounds = word();
}

/* The index is in order of sum, and sums are spread evenly: so a guess at the place is a few lines off at most. */
int pack_find(uint64_t sum, uint32_t blocks, uint32_t *first)
{
    enum { AT_ONCE = 16 };
    uint8_t b[16 * AT_ONCE];
    uint32_t hi = (uint32_t)(sum >> 32), i, k, n;
    int back = 0;
    i = (uint32_t)((uint64_t)hi * n_sounds >> 32);
    for (i = i > AT_ONCE / 2 ? i - AT_ONCE / 2 : 0; i < n_sounds; ) {
        n = n_sounds - i < AT_ONCE ? n_sounds - i : AT_ONCE;
        at(sound_index + 16 * i);
        get(b, 16 * n);
        for (k = 0; k < n; k++) {
            uint64_t s = (uint64_t)le_r32(b + 16 * k) << 32 | le_r32(b + 16 * k + 4);
            if (s == sum && le_r32(b + 16 * k + 12) == blocks) { *first = le_r32(b + 16 * k + 8); return 1; }
            if (s > sum) break;
        }
        if (k == 0 && i) { i = i > AT_ONCE ? i - AT_ONCE : 0; back = 1; } /* it is before these */
        else if (k < n || back) return 0;
        else i += n;
    }
    return 0;
}

int pack_sound(uint32_t i, uint64_t *sum, uint32_t *first, uint32_t *blocks)
{
    if (i >= n_sounds) return 0;
    at(sound_index + 16 * i);
    *sum = (uint64_t)word() << 32; *sum |= word(); *first = word(); *blocks = word();
    return 1;
}

void pack_sound_bytes(uint32_t from, uint8_t *out, uint32_t n)
{
    at(pack_sounds + from);
    get(out, n);
}
#endif

int pack_open(FILE *file)
{
    uint8_t magic[4];
    uint32_t i, sectors;
    f = file;
    fseek(f, 0, SEEK_SET);
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "R64P", 4) != 0) return 0; /* not a packed disc */
#ifdef N64
    rom = dfs_rom_addr("disc.bin") & 0x1FFFFFFF;
#endif
    at(4);
    sectors = word(); n_extents = word(); n_pages = word(); n_entries = word();
    extents = malloc(16 * (size_t)n_extents);
    if (!extents) fatal("packed disc: no memory");
    for (i = 0; i < n_extents * 4; i++) extents[i] = word();
    for (i = 0; i < n_extents; i++) if (extents[i * 4 + 2] == 3) list_tables = extents[i * 4 + 3];
#ifdef TEXTURE_CART
    textures_open();
#endif
#ifdef SOUND_CART
    sounds_open();
#endif
#ifdef R64_POOL
    probs_open(); /* 23 KB in one piece: asked for when the first entry came, there could be 31 free and none so long */
#endif
    return (int)sectors;
}

uint32_t pack_built, pack_ticks; /* pages unpacked, and on the N64 the processor ticks it took: for the speed report */
#ifndef NO_PAGE_ROOM
#ifdef NO_TEXELS
static int head_only; /* the page is one of textures, and only its head was brought */
#endif
static void build(uint32_t p, int whole)
{
    Recipe recipe;
    Entry e;
    uint32_t table, o, run = 0, run_at = 0; /* the run: bytes before o that lie one behind another in the pack, still to be brought */
#ifdef N64
    uint32_t t0 = C0_COUNT();
#endif
    arrived(PAGE);
    page_no = p;
    table = recipe_open(&recipe, p);
#ifdef NO_TEXELS
    head_only = 0;
#else
    (void)whole;
#endif
    if (table) get(page, table);
    for (o = table; recipe.left; ) {
        uint32_t where, size, next, settings;
        recipe_next(&recipe, &e);
        where = e.where; next = e.next; settings = e.size >> 24; size = e.size & 0xFFFFFF;
        if (o + size > PAGE) fatal("packed disc: bad data");
        if (settings != 254 && next - where == size) { /* stored as it is: with those before it, if they are neighbours there too */
            if (run && run_at + run != where) { at(run_at); stored(o - run, run); run = 0; }
            if (!run) run_at = where;
            run += size;
        } else {
            if (run) { at(run_at); stored(o - run, run); run = 0; }
            at(where);
            if (settings != 254) unpack(page + o, size, next - where, settings);
#ifdef NO_TEXELS
            else if (!whole) { memset(page, 0, 2048); get(page, 16); head_only = 1; pack_built++; return; }
#endif
            else unblock(page);
        }
        o += size;
    }
    memset(page + o, 0, PAGE - o);
    if (run) {
        at(run_at);
#ifdef N64
        if (!(((o - run) ^ run_at) & 1)) come(o - run, o); else
#endif
        stored(o - run, run);
    }
    pack_built++;
#ifdef N64
    pack_ticks += C0_COUNT() - t0;
#endif
}
#endif

#ifdef R64_POOL
/* ---- A part of a page, for a program that keeps pages by pieces (n64/pool.c). An entry unpacks whole or not at all, so the pack has
 * to be made with cut: 8 KB at most each. The last few are kept, because the next piece wanted is often a neighbour. ---- */
enum { CUT = 8192, SMALL = 2048, BLOCKS_KEPT = 3 };
static uint8_t block_room[BLOCKS_KEPT][CUT] __attribute__((aligned(16))), small_room[SMALL] __attribute__((aligned(16)));
static uint32_t block_is[BLOCKS_KEPT], small_is, block_used[BLOCKS_KEPT], block_now; /* the entry in each, plus one */

int pack_page_of(uint32_t lba)
{
    uint32_t i;
    for (i = 0; i < n_extents; i++) if (lba - extents[i * 4] < extents[i * 4 + 1]) return extents[i * 4 + 2] == 1 && !((lba - extents[i * 4]) & 31) ? (int)(extents[i * 4 + 3] + (lba - extents[i * 4]) / 32) : -1;
    return -1;
}

void pack_page_map(uint32_t p, PackMap *m)
{
    Recipe r;
    Entry e;
    uint32_t o = recipe_open(&r, p), k = 0, next = 0;
    m->table = (uint16_t)o; m->recipe = r.at; m->n = (uint16_t)r.n; m->only_head = 0;
    for (; r.left; k++) {
        uint32_t size;
        recipe_next(&r, &e);
        size = e.size & 0xFFFFFF;
        if (e.size >> 24 == 254) m->only_head = 1;
        for (; next < 16 && next * 4096 < o + size; next++) { m->first[next].k = (uint16_t)k; m->first[next].at = (uint16_t)o; }
        o += size;
    }
    for (; next < 16; next++) { m->first[next].k = (uint16_t)k; m->first[next].at = 0; }
}

#ifdef LOG_BLOCKS /* which entries are unpacked and what each costs: the frame, its number in the pack, microseconds (tools/seen.py, docs/14) */
static void timed(uint32_t id, uint8_t *out, uint32_t size, uint32_t packed, uint32_t settings)
{
    uint32_t t = C0_COUNT();
    unpack(out, size, packed, settings);
    debugf("block %lu %lu %lu\n", hw_frames, id, (C0_COUNT() - t) / 47);
}
#define unpack(...) timed(id, __VA_ARGS__)
#endif
static const uint8_t *whole(uint32_t id, const Entry *e) /* an entry, unpacked */
{
    uint32_t size = e->size & 0xFFFFFF, i, old = 0;
    if (size <= SMALL) {
        if (small_is != id + 1) { small_is = 0; at(e->where); unpack(small_room, size, e->next - e->where, e->size >> 24); small_is = id + 1; }
        return small_room;
    }
    if (size > CUT) fatal("this pack has its entries whole: make it with cut");
    for (i = 0; i < BLOCKS_KEPT; i++) {
        if (block_is[i] == id + 1) { block_used[i] = ++block_now; return block_room[i]; }
        if (block_used[i] < block_used[old]) old = i;
    }
    block_is[old] = 0; at(e->where); unpack(block_room[old], size, e->next - e->where, e->size >> 24);
    block_is[old] = id + 1; block_used[old] = ++block_now;
    return block_room[old];
}
#ifdef LOG_BLOCKS
#undef unpack
#endif

#ifdef N64
/* The lists of the next pages, ahead of time (docs/14). Pages come while the hero walks, in the order that they have on the disc; and one that
 * has lists is wanted at once by several pieces: 60 ms and more in one picture. So what is left over in each picture makes the
 * lists of the pages after the last that came, a little at a time, and leaves them in places of the pool that nobody has wanted in a while. */
#define SMALLER __attribute__((optimize("Os")))
enum { READY = 10, PAGES_ON = 2 };
static struct { uint32_t is, page; uint8_t *half[2]; } ready[READY]; /* is: the entry, plus one; 0: none */
static struct { uint32_t last, end, page, open; Recipe r; } look;    /* the last page that came, where its file ends; the page being looked at; whether r is its recipe */
static struct { uint32_t id, size; int to, room; } half_list;
unsigned lists_made, lists_used;

SMALLER void pack_landed(uint32_t p)
{
    uint32_t i;
    if (p == look.last) return;
    look.last = p;
    for (i = 0; i < n_extents; i++) if (extents[i * 4 + 2] == 1 && p - extents[i * 4 + 3] < extents[i * 4 + 1] / 32) look.end = extents[i * 4 + 3] + extents[i * 4 + 1] / 32;
    if (look.page <= p || look.page > p + PAGES_ON) { look.page = p + 1; look.open = 0; }
}
SMALLER void pack_lists_go(void) /* their places are wanted back */
{
    int i;
    list_half = 0; look.last = look.page = look.end = look.open = 0;
    for (i = 0; i < READY; i++) { if (ready[i].half[0]) guest_given_back(ready[i].half[0]); if (ready[i].half[1]) guest_given_back(ready[i].half[1]); }
    memset(ready, 0, sizeof ready);
}
SMALLER static int list_goes_on(int part) /* 1: it is whole, and in its place */
{
    const int k = half_list.to;
    list_half = 0; /* what it reads is its own */
    if (!unlist(block_room[half_list.room], half_list.size, part)) { list_half = 1; return 0; }
    memcpy(ready[k].half[0], block_room[half_list.room], CUT / 2);
    memcpy(ready[k].half[1], block_room[half_list.room] + CUT / 2, CUT / 2);
    ready[k].is = half_list.id + 1;
    lists_made++;
    return 1;
}
static void list_ends(void) { lists_until = C0_COUNT() + (1u << 30); (void)list_goes_on(2); }
SMALLER static int next_list(void) /* begins one; 0: there is none, or no place for it */
{
    Entry e;
    uint32_t id, i;
    int k, to = -1;
    while (look.page <= look.last + PAGES_ON && look.page < look.end) {
        if (!look.open) { (void)recipe_open(&look.r, look.page); look.open = 1; }
        for (k = 0; k < READY && to < 0; k++) if (!ready[k].is || ready[k].page < look.last) to = k;
        if (to < 0) return 0;
        for (k = 0; k < 2; k++) if (!ready[to].half[k] && !(ready[to].half[k] = guest_lend_idle())) return 0;
        while (look.r.left) {
            id = recipe_next(&look.r, &e);
            if (e.size >> 24 != 253 || (e.size & 0xFFFFFF) <= SMALL) continue;
            for (k = 0; k < READY && ready[k].is != id + 1; k++) {}
            if (k < READY) { ready[k].page = look.page; continue; }
            ready[to].is = 0; ready[to].page = look.page;
            half_list.id = id; half_list.size = e.size & 0xFFFFFF; half_list.to = to;
            for (i = 1, half_list.room = 0; i < BLOCKS_KEPT; i++) if (block_used[i] < block_used[half_list.room]) half_list.room = (int)i;
            block_is[half_list.room] = 0; block_used[half_list.room] = ++block_now;
            probs_open();
            at(e.where); in_left = e.next - e.where;
            return 1;
        }
        look.page++; look.open = 0;
    }
    return 0;
}
SMALLER void pack_lists_ahead(uint32_t ticks) /* called at every picture, with the time that is left in it */
{
    const uint32_t until = C0_COUNT() + ticks;
    int part;
    if (!ticks || !list_tables || !look.last) return;
    while ((int32_t)(C0_COUNT() - until) < 0) {
        part = list_half ? 2 : 1;
        if (part == 1 && !next_list()) return;
        lists_until = until;
        if (!list_goes_on(part)) return;
    }
}
SMALLER static int made_already(uint32_t id, uint32_t from, uint32_t n, uint8_t *to)
{
    uint32_t k, some;
    for (k = 0; k < READY && ready[k].is != id + 1; k++) {}
    if (k == READY) return 0;
    for (; n; n -= some, from += some, to += some) { some = CUT / 2 - from % (CUT / 2); if (some > n) some = n; memcpy(to, ready[k].half[from / (CUT / 2)] + from % (CUT / 2), some); }
    lists_used++;
    return 1;
}
/* A whole piece of the game's memory that is in the cartridge as it is, its words turned round already (pool.c). The cartridge takes 0.8 ms to bring one, and turning it
 * another 0.4: so it comes in four parts, and each is turned while the next one is on its way. */
int pack_turned;
static int whole_piece(uint8_t *out)
{
    enum { PART = 1024, PARTS = 4 };
    uint32_t *w = (uint32_t *)(void *)out, *end;
    int i;
    if (pos & 1) return 0;
    data_cache_hit_invalidate(w, PART * PARTS);
    dma_read_raw_async(w, rom + pos, PART);
    for (i = 1; i <= PARTS; i++) {
        dma_wait();
        if (i < PARTS) dma_read_raw_async(out + i * PART, rom + pos + (uint32_t)i * PART, PART);
        for (end = w + PART / 4; w < end; w += 4) {
            const uint32_t a = w[0], b = w[1], c = w[2], d = w[3];
#define TURNED(x) ((x) << 24 | ((x) & 0xFF00) << 8 | ((x) >> 8 & 0xFF00) | (x) >> 24)
            w[0] = TURNED(a); w[1] = TURNED(b); w[2] = TURNED(c); w[3] = TURNED(d);
#undef TURNED
        }
    }
    pos += PART * PARTS;
    return pack_turned = 1;
}
static void straight(uint8_t *to, uint32_t n) { if (((uint32_t)to ^ pos) & 1) get(to, n); else bring(to, n); } /* n bytes as they are, not by way of in_buf: most of what comes while playing is not compressed */
#else
#define straight get
#endif
uint32_t pack_dear; /* what the parts asked for since it was last set to 0 cost to make, in microseconds, more or less and with no block kept: pool.c weighs with it which pieces to keep */
void pack_part(const PackMap *m, uint32_t from, uint32_t to, uint8_t *out) /* the page's bytes from..to (within 4 KB), and zeros where it has none */
{
    Entry e;
    uint32_t o, k, ids[8], have = 0, first = 0;
    if (m->only_head) { memset(out, 0, to - from); if (from < 16) { at(20 + 16 * n_extents + 4 * n_pages + 8 * (at(m->recipe), word())); at(word() + from); get(out, 16 - from); } return; }
    if (from < m->table) { uint32_t n = (to < m->table ? to : m->table) - from; at(m->recipe - m->table + from); get(out, n); }
    o = m->first[from >> 12].at; k = m->first[from >> 12].k;
    for (; k < m->n && o < to; k++) {
        uint32_t size, a, b, id;
        if (k - first >= have) { have = m->n - k < 8 ? m->n - k : 8; first = k; at(m->recipe + 4 * k); words(ids, have); }
        id = ids[k - first];
        if (id >= n_entries) fatal("packed disc: bad data");
        at(20 + 16 * n_extents + 4 * n_pages + 8 * id); words(&e.where, 3);
        size = e.size & 0xFFFFFF;
        a = o > from ? o : from; b = o + size < to ? o + size : to;
        if (a < b) {
            if (e.next - e.where == size) {
                at(e.where + (a - o)); pack_dear += 40 + (b - a) / 4;
#ifdef N64
                if (b - a == 4096 && whole_piece(out)) return;
#endif
                straight(out + (a - from), b - a);
            }
            else {
                pack_dear += e.size >> 24 == 255 ? 150 + size / 4 + (e.next - e.where) * 3 / 8 : 1000 + size / 4 + (e.next - e.where) * 4;
#ifdef N64
                if (list_half && half_list.id == id) list_ends();
                if (e.size >> 24 != 253 || !made_already(id, a - o, b - a, out + (a - from)))
#endif
                memcpy(out + (a - from), whole(id, &e) + (a - o), b - a);
#ifdef CHECK_LISTS /* the same as made all at once? */
                else { static unsigned same; if (memcmp(out + (a - from), whole(id, &e) + (a - o), b - a)) fatal("list %u made ahead is another", (unsigned)id); if (!(++same & 15)) debugf("lists made ahead: %u parts the same\n", same); }
#endif
            }
        }
        o += size;
    }
    if (o < from) o = from;
    if (o < to) memset(out + (o - from), 0, to - o);
}
#endif
#ifdef NO_PAGE_ROOM
static const uint8_t *sector_of(uint32_t p, uint32_t k, uint8_t *out) /* 2 KB of a page; 0: a page of textures has only its head */
{
    static PackMap map;
    static uint32_t is;
    if (is != p + 1) { pack_page_map(p, &map); is = p + 1; pack_built++; }
    if (map.only_head && k) return 0;
    memset(out, 0, 2048);
    pack_part(&map, k * 2048, k * 2048 + 2048, out);
    return out;
}
#endif

#ifdef NO_SAMPLES
/* A page of sound passes through the game's memory only to be uploaded to the sound chip, and what the game thinks is there
 * stays in the cartridge (spu_cart.c). So only what lies between the recordings is brought, some 400 bytes of 64 KB, and
 * which page it is is written down; when the game uploads it, its recipe says which recordings went up. (docs/08) */
static struct { uint32_t at, page, name, sum; } landed[RAM_SIZE >> 16]; /* by place: two pages in memory cannot start in the same 64 KB. page: plus one, 0 none */
#define IN_RAM(a) ((a) & (RAM_SIZE - 1))
int pack_put_sounds(uint32_t lba, uint32_t to) /* the page that starts at that sector, there; 0: it is not one of sound */
{
    Recipe recipe;
    Entry e;
    uint32_t i, k, n, o = 0, page_is = ~0u;
    for (i = 0; i < n_extents; i++) if (lba - extents[i * 4] < extents[i * 4 + 1]) {
        k = lba - extents[i * 4];
        if (extents[i * 4 + 2] == 1 && k % 32 == 0) page_is = extents[i * 4 + 3] + k / 32;
        break;
    }
    if (page_is == ~0u) return 0;
    arrived(PAGE);
    if (recipe_open(&recipe, page_is) || recipe.n < 2) return 0; /* (pack.py, sounds_apart: no table, and in pieces) */
#ifndef NO_PAGE_ROOM
    page_no = ~0u;
#endif
    while (recipe.left) {
        uint32_t id = recipe_next(&recipe, &e);
        n = e.size & 0xFFFFFF;
        if (o + n > PAGE) fatal("packed disc: bad data");
        if (e.where < pack_sounds) {
#ifdef NO_PAGE_ROOM
            if (e.next - e.where != n) mem_put(to + o, whole(id, &e), n);
            else for (i = 0, at(e.where); i < n; i += PIECE) { uint32_t m = n - i < PIECE ? n - i : PIECE; mem_put(to + o + i, piece(m), m); }
#else
            (void)id;
            at(e.where);
            if (e.next - e.where == n) get(page, n); else unpack(page, n, e.next - e.where, e.size >> 24);
            mem_put(to + o, page, n);
#endif
        }
        o += n;
    }
    i = IN_RAM(to) >> 16;
    landed[i].at = IN_RAM(to); landed[i].page = page_is + 1; landed[i].name = mem_r32(to + 4); landed[i].sum = mem_r32(to + 12);
    pack_built++;
    return 1;
}

void pack_covered(uint32_t from, uint32_t bytes) /* something else is there now */
{
    uint32_t i;
    from = IN_RAM(from);
    for (i = 0; i < sizeof landed / sizeof landed[0]; i++) if (landed[i].page && landed[i].at < from + bytes && from < landed[i].at + PAGE) landed[i].page = 0;
}

/* The recordings in n blocks of the game's memory, which go to the sound chip; -1: it is not one of those pages. */
int pack_uploaded(uint32_t guest, uint32_t n, const PackSound **list)
{
    static PackSound found[96];
    Recipe recipe;
    Entry e;
    uint32_t i = IN_RAM(guest) >> 16, o = 0, size, k, tries;
    int many = 0;
    guest = IN_RAM(guest);
    for (tries = 0; ; tries++, i = (i - 1) % (RAM_SIZE >> 16)) {
        if (tries == 2) return -1;
        if (landed[i].page && guest - landed[i].at < PAGE && mem_r32(0x80000004u + landed[i].at) == landed[i].name && mem_r32(0x8000000Cu + landed[i].at) == landed[i].sum) break;
    }
    guest -= landed[i].at;
    arrived(PAGE);
    recipe_open(&recipe, landed[i].page - 1);
    for (; recipe.left; o += size) {
        PackSound *f = found + many;
        uint8_t last[2], first[2];
        recipe_next(&recipe, &e);
        size = e.size & 0xFFFFFF;
        if (e.where < pack_sounds || o + size <= guest || o >= guest + n * 16) continue;
        if ((o - guest) & 15) fatal("sound: an upload that does not start where the packer thought");
        if (many++ == sizeof found / sizeof found[0]) fatal("sound: too many recordings in a page");
        f->at = (int32_t)(o - guest) / 16; f->blocks = size / 16; f->first = (e.where - pack_sounds) / 16; f->loop = -1;
        at(e.where + size - 16); get(last, 2);
        f->flags = last[1] & 1 ? last[1] & 3 : 0;
        at(e.where); get(first, 2);
        if (first[1] & 4) f->loop = 0;
        else if (last[1] & 2) for (k = 0; k < size && f->loop < 0; ) { /* it goes back to somewhere further on */
            uint32_t bytes = size - k < PIECE ? size - k : (uint32_t)PIECE, j;
            const uint8_t *b;
            at(e.where + k); b = piece(bytes);
            for (j = 0; j < bytes; j += 16) if (b[j + 1] & 4) { f->loop = (int32_t)(k + j) / 16; break; }
            k += bytes;
        }
    }
    *list = found;
    return many;
}
#endif

#ifdef R64_OLD_PAGES
/* A level file of the first game: pages one behind another, some of them compressed (pack_old.c) and so of any length.
 * table: how many, then for each where it starts in the file, how much of it is compressed (0: none) and its recipe;
 * and where the last one ends. */
enum { NOTE_ROOM = 32 };
void pack_page_to(uint32_t recipe, uint32_t to) { if (recipe != page_no) build(recipe, 1); arrived(PAGE); mem_put(to, page, PAGE); }
static void old_sector(uint32_t table, uint32_t from, uint8_t *out)
{
    static uint32_t held = ~0u, held_table, start, end, compressed, recipe;
    static uint8_t *made; /* the compressed page, header and all */
    uint32_t done = 0, n = 0, i;
    while (done < 2048) {
        if (held == ~0u || held_table != table || from < start || from >= end || (!compressed && recipe != page_no)) {
            at(table); n = word();
            for (i = held != ~0u && held_table == table && from >= end ? held + 1 : 0; ; i++) {
                if (i >= n) return; /* past the last page: zeros */
                at(table + 4 + 12 * i);
                start = word(); compressed = word(); recipe = word(); end = word();
                if (from < end) break;
            }
            held = i; held_table = table;
#ifdef N64 /* packing it again only for the game to open it took a third of a second: a note in its place (n_open_page.c) */
            if (compressed) {
                const uint32_t note[5] = { 0x1235, compressed, 0, PACK_NOTE, recipe };
                if (!made && !(made = calloc(1, NOTE_ROOM))) fatal("packed disc: no memory");
                for (i = 0; i < 20; i++) made[i] = (uint8_t)(note[i / 4] >> 8 * (i % 4));
                continue;
            }
#endif
            if (recipe != page_no) build(recipe, 1);
            arrived(PAGE);
            if (compressed) {
                uint32_t size = end - start, used, head[3] = { 0x1235, compressed, 0 };
                if (!made && !(made = malloc(2 * PAGE))) fatal("packed disc: no memory");
                used = pack_old_squeeze(page, compressed, made + 12);
                head[2] = size - 12 - used - (PAGE - compressed);
                if (head[2] > 63) fatal("packed disc: a compressed page came out of another size");
                for (i = 0; i < 12; i++) made[i] = (uint8_t)(head[i / 4] >> 8 * (i % 4));
                memset(made + 12 + used, 0, head[2]);
                memcpy(made + 12 + used + head[2], page + compressed, PAGE - compressed);
            }
        } else {
            n = end - from < 2048 - done ? end - from : 2048 - done;
#ifdef N64
            if (compressed) { if (from - start < NOTE_ROOM) memcpy(out + done, made + from - start, n < NOTE_ROOM - (from - start) ? n : NOTE_ROOM - (from - start)); }
#else
            if (compressed) memcpy(out + done, made + from - start, n);
#endif
            else memcpy(out + done, page + from - start, n);
            done += n; from += n;
        }
    }
}
#endif

/* The 2048 data bytes of a sector; zeros where the pack holds nothing. */
void pack_sector(uint32_t lba, uint8_t *out)
{
    uint32_t i;
    memset(out, 0, 2048);
    for (i = 0; i < n_extents; i++) {
        const uint32_t *x = extents + i * 4;
        uint32_t k = lba - x[0];
        if (k >= x[1]) continue;
        if (x[2] == 0) { at(x[3] + k * 2048); get(out, 2048); }
#ifdef R64_OLD_PAGES
        else if (x[2] == 2) old_sector(x[3], k * 2048, out);
#endif
#ifdef NO_PAGE_ROOM
        else (void)sector_of(x[3] + k / 32, k % 32, out);
#else
        else {
#ifdef NO_TEXELS
            if (head_only) page_no = ~0u;
#endif
            if (x[3] + k / 32 != page_no) build(x[3] + k / 32, 1);
            arrived((k % 32 + 1) * 2048);
            memcpy(out, page + (k % 32) * 2048, 2048);
        }
#endif
        return;
    }
}

#ifdef PACK_AHEAD
/* Pages brought before the game asks for them (docs/08, "The next pages, ahead of time"). Unpacking one takes up to 160 ms, five
 * pictures, and the game wants it at once. But a level is laid out on the disc in the order in which it is walked through, so
 * after page n come the next ones; and there is memory to keep them. So in what is left over of each picture a little more of the next one is
 * unpacked, and those the game had already stay here while there is room, for when the hero has to go back. A wrong guess costs nothing but idle time.
 *
 * One moment is known by heart: every way out of a level goes through the same short scene and from there to the room between levels, which wants a
 * megabyte at once. During the scene its pages are brought. */
/* Where the scene's file is on each disc, and where the room's begins: first sectors. */
#ifdef R64_EUR
enum { SCENE = 97968, SCENE_END = SCENE + 26 * 32, ROOM = 1611 };
#elif defined R64_JPN
enum { SCENE = 97648, SCENE_END = SCENE + 12 * 32, ROOM = 5268 };
#else
enum { SCENE = 6927, SCENE_END = SCENE + 12 * 32, ROOM = 1515 };
#endif
enum { ROOM_PAGES = 14, HELD = 32,
       WORTH = 3 << 10 /* packed bytes: with fewer, a page comes quickly enough when it is asked for */, LEAVE_FREE = 256 << 10 };
#ifdef R64_EUR /* which pages of its file: the first ones always, whatever the corner of the room */
static const uint8_t room_pages[ROOM_PAGES] = { 0, 2, 3, 4, 5, 11, 12, 13, 14, 15, 20, 6, 29, 26 };
#else
static const uint8_t room_pages[ROOM_PAGES] = { 0, 2, 3, 4, 5, 12, 13, 14, 15, 16, 17, 21, 6, 30 };
#endif
static struct { uint32_t is /* the page, plus one */, used; uint8_t *at; } held[HELD];
static int n_held, closed;             /* places with memory; nobody may keep any now (pack_let_go) */
static uint32_t clock_held, last, last_end; /* the last page asked for that was worth it, and the end of its file; 0: none */
static int in_scene;
#define NEXT (n_held > 18 ? (uint32_t)n_held * 2 / 3 : 12) /* pages looked at after the last one: the rest of the room is for those behind */
static struct { uint32_t is; uint8_t *to; Recipe recipe; Entry entry; uint32_t o, pos, in_left; int open; Half half; uint16_t *probs; } coming; /* the one being unpacked; is: plus one */
uint32_t pack_found, pack_missed;      /* pages worth it that were here when asked for, and that were not: for the speed report */

static uint32_t page_at(uint32_t lba, uint32_t *end) /* the page with that sector */
{
    uint32_t i;
    for (i = 0; i < n_extents; i++) if (lba - extents[i * 4] < extents[i * 4 + 1]) break;
    if (i == n_extents || extents[i * 4 + 2] != 1) return ~0u;
    *end = extents[i * 4 + 3] + extents[i * 4 + 1] / 32;
    return extents[i * 4 + 3] + (lba - extents[i * 4]) / 32;
}
static uint32_t worth(uint32_t p) /* how many bytes of it have to be unpacked; those of textures and of sound never are */
{
    static struct { uint32_t is, much; } known[64];
    Recipe r;
    Entry e;
    uint32_t much = 0;
    if (known[p % 64].is == p + 1) return known[p % 64].much;
    recipe_open(&r, p);
    while (r.left) {
        recipe_next(&r, &e);
#ifdef SOUND_CART
        if (e.where >= pack_sounds) { much = 0; break; }
#endif
        if (e.size >> 24 == 254) { much = 0; break; }
        if (e.next - e.where != (e.size & 0xFFFFFF)) much += e.next - e.where;
    }
    known[p % 64].is = p + 1; known[p % 64].much = much;
    return much;
}
static uint32_t room_page(int k) /* the pages of that room, by number */
{
    static uint32_t is[ROOM_PAGES], end;
    if (!is[k]) is[k] = page_at(ROOM + room_pages[k] * 32u, &end) + 1;
    return is[k] - 1;
}
static int soon(uint32_t p)
{
    int k;
    if (in_scene) { for (k = 0; k < ROOM_PAGES; k++) if (room_page(k) == p) return 1; return 0; }
    return last && p > last && p <= last + NEXT && p < last_end;
}
static uint8_t *place_for(uint32_t p) /* the least useful one; 0: all of them are better kept */
{
    heap_stats_t h;
    int i, best = -1;
    if (closed) return 0;
    for (i = 0; i < n_held; i++) if (!held[i].is) { best = i; break; }
    if (best < 0 && n_held < HELD) {
        sys_get_heap_stats(&h);
        if (h.total - h.used >= PAGE + LEAVE_FREE && (held[n_held].at = memalign(16, PAGE))) best = n_held++;
    }
    if (best < 0) for (i = 0; i < n_held; i++) if (!soon(held[i].is - 1) && (best < 0 || held[i].used < held[best].used)) best = i;
    if (best < 0) return 0;
    held[best].is = p + 1; held[best].used = ++clock_held;
    return held[best].at;
}
static int go_on(uint32_t until, int all) /* with the one that is coming; 1: it is whole */
{
    uint8_t *const page_was = page, *const in_was = in_buf;
    uint16_t *const probs_was = probs;
    uint32_t left_was;
    int done = 0;
    arrived(PAGE); /* whatever was on its way to the other one */
    page = coming.to; in_buf = in_rooms[1]; probs = coming.probs; left_was = in_left; in_left = coming.in_left;
    coming.half.until = until;
    while (!done) {
        const uint32_t size = coming.entry.size & 0xFFFFFF, settings = coming.entry.size >> 24, packed = coming.entry.next - coming.entry.where;
        if (coming.open) {
            at(coming.pos);
            if (!unpack_some(page + coming.o, size, packed, settings, all ? (coming.half.until = C0_COUNT() + (1u << 30), &coming.half) : &coming.half)) break;
            coming.open = 0; coming.o += size;
        } else if (!coming.recipe.left) { memset(page + coming.o, 0, PAGE - coming.o); done = 1; }
        else if (!all && LATE(&coming.half)) break;
        else {
            recipe_next(&coming.recipe, &coming.entry);
            if (coming.o + (coming.entry.size & 0xFFFFFF) > PAGE) fatal("packed disc: bad data");
            if (coming.entry.next - coming.entry.where == (coming.entry.size & 0xFFFFFF)) { at(coming.entry.where); stored(coming.o, coming.entry.size & 0xFFFFFF); coming.o += coming.entry.size & 0xFFFFFF; }
            else { coming.open = 1; coming.half.going = 0; coming.pos = coming.entry.where; }
        }
    }
    coming.pos = pos; coming.in_left = in_left; coming.probs = probs;
    page = page_was; in_buf = in_was; probs = probs_was; in_left = left_was;
    if (done) coming.is = 0, pack_built++;
    return done;
}
static int begin_page(uint32_t p)
{
    uint32_t table;
    if (!(coming.to = place_for(p))) return 0;
    coming.is = p + 1; coming.open = 0;
    table = recipe_open(&coming.recipe, p);
    if (table) get(coming.to, table);
    coming.o = table;
    return 1;
}
static const uint8_t *asked_for(uint32_t lba, uint32_t p, uint32_t end) /* the game wants page p, which has that sector: is it here? If it is worth it, it is made here */
{
    int i;
#ifdef N64
    uint32_t t0 = C0_COUNT();
#endif
    if (lba >= SCENE && lba < SCENE_END) in_scene = 1; else in_scene = 0;
    for (i = 0; i < n_held && held[i].is != p + 1; i++) { }
    if (i == n_held) {
        if (page_no == p || worth(p) < WORTH) return 0;
        if (coming.is) { /* half of another: first that one, or its place would hold half a page */
            for (i = 0; i < n_held; i++) if (held[i].is == coming.is) held[i].is = 0;
            coming.is = 0;
        }
        last = p; last_end = end;
        if (!begin_page(p)) return 0;
        for (i = 0; held[i].is != p + 1; i++) { }
        pack_missed++;
    } else if (last != p || held[i].used != clock_held) { if (last != p) pack_found++; last = p; last_end = end; }
    if (coming.is == p + 1) { (void)go_on(0, 1); pack_ticks += C0_COUNT() - t0; }
    held[i].used = ++clock_held;
    return held[i].at;
}
static uint32_t next_one(void) /* the page to bring now, or ~0 */
{
    uint32_t k, i, p;
    if (in_scene) {
        for (k = 0; k < ROOM_PAGES; k++) {
            p = room_page((int)k);
            for (i = 0; i < (uint32_t)n_held && held[i].is != p + 1; i++) { }
            if (i == (uint32_t)n_held) return p;
        }
        return ~0u;
    }
    if (last) for (p = last + 1; p <= last + NEXT && p < last_end; p++) {
        if (worth(p) < WORTH) continue;
        for (i = 0; i < (uint32_t)n_held && held[i].is != p + 1; i++) { }
        if (i == (uint32_t)n_held) return p;
    }
    return ~0u;
}
void pack_ahead(uint32_t ticks) /* called at every picture, with the time that is left in it */
{
    const uint32_t until = C0_COUNT() + ticks;
    uint32_t p;
    if (closed || !ticks) return;
    while ((int32_t)(C0_COUNT() - until) < 0) {
        if (!coming.is && ((p = next_one()) == ~0u || !begin_page(p))) return;
        if (!go_on(until, 0)) return;
    }
}
void pack_let_go(int all) /* 1: somebody else needs the memory, and nothing is kept until it is called with 0 */
{
    if (closed == all) return;
    closed = all;
    if (!all) return;
    arrived(PAGE);
    coming.is = 0;
    while (n_held) { free(held[--n_held].at); held[n_held].is = 0; }
}
#endif

/* ---- The disc, whichever file holds it: a raw image (2352 bytes a sector) or a pack. Read by the drive
 * (cdrom.c) and by the CD library rewritten by hand (n_cd.c), which the N64 uses with no drive at all. ---- */
static FILE *disc;
static uint32_t disc_sectors;
static int packed;

void cd_open(const char *path)
{
    disc = fopen(path, "rb");
    if (!disc) fatal("cannot open disc image %s", path);
    if ((disc_sectors = (uint32_t)pack_open(disc)) != 0) { packed = 1; return; }
    fseek(disc, 0, SEEK_END);
    disc_sectors = (uint32_t)(ftell(disc) / 2352);
}

uint32_t disc_size(void) { return disc_sectors; }

const uint8_t *disc_data(uint32_t lba, uint8_t *raw)
{
    uint32_t i;
    if (!packed) { disc_sector(lba, raw); return raw + 24; }
    for (i = 0; i < n_extents; i++) { /* of a level's page, without copying it */
        const uint32_t *x = extents + i * 4;
        uint32_t k = lba - x[0];
        if (k >= x[1]) continue;
        if (x[2] != 1) break;
#ifdef PACK_AHEAD
        { const uint8_t *here_already = asked_for(lba, x[3] + k / 32, x[3] + x[1] / 32); if (here_already) return here_already + (k % 32) * 2048; }
#endif
#ifdef NO_PAGE_ROOM
        return sector_of(x[3] + k / 32, k % 32, raw);
#else
        if (x[3] + k / 32 != page_no) build(x[3] + k / 32, 0);
#ifdef NO_TEXELS
        if (head_only && k % 32) return 0;
#endif
        arrived((k % 32 + 1) * 2048);
        return page + (k % 32) * 2048;
#endif
    }
    pack_sector(lba, raw);
    return raw;
}

/* A whole sector as the drive reads it. From a pack, data only: the sector's address is made up, its
 * sub-header and error codes are left zero. Past the end of an image, zeros. */
void disc_sector(uint32_t lba, uint8_t *raw)
{
    memset(raw, 0, 2352);
    if (packed) {
        uint32_t a = lba + 150;
        memset(raw + 1, 0xFF, 10);
        raw[12] = (uint8_t)(a / 4500 / 10 << 4 | a / 4500 % 10);
        raw[13] = (uint8_t)(a / 75 % 60 / 10 << 4 | a / 75 % 60 % 10);
        raw[14] = (uint8_t)(a % 75 / 10 << 4 | a % 75 % 10);
        raw[15] = 2;
        pack_sector(lba, raw + 24);
    } else if (disc && lba < disc_sectors) {
        fseek(disc, (long)lba * 2352, SEEK_SET);
        if (fread(raw, 1, 2352, disc) != 2352) fatal("short read from disc image"); /* cannot happen: the size was taken from the file */
    }
}
