/* A packed disc (tools/pack.py) read in place of a disc image: only the game's files, and
 * level pages rebuilt from entries that are stored once each, compressed. Tables stay in
 * the file and are looked up there: a cartridge has no seek time, and memory is short.
 * ponytail: one page remembered; the game reads a page's 32 sectors in a row. */
#include "r64.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PAGE = 0x10000 };
static FILE *f;
static uint32_t n_extents, n_pages, n_entries, *extents;
static uint8_t page[PAGE];
static uint32_t page_no = ~0u;

static void at(uint32_t pos) { fseek(f, (long)pos, SEEK_SET); }
static uint32_t word(void)
{
    uint8_t b[4];
    if (fread(b, 1, 4, f) != 4) fatal("packed disc: short read");
    return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

/* ---- LZMA, the decoder alone: bits come out of an arithmetic coder,
 * each guessed with a probability that learns; the bits spell literals and "copy n bytes
 * from d bytes back". The output so far is the only history a stream may point into. ---- */
static uint8_t in_buf[2048];
static uint32_t in_pos, in_len, in_left, rc_range, rc_code;
static uint16_t probs[1846 + (0x300 << 4)]; /* settings with lc + lp up to 4 */
enum { IS_MATCH = 0, IS_REP = 192, IS_REP_G0 = 204, IS_REP_G1 = 216, IS_REP_G2 = 228, IS_REP0_LONG = 240,
       POS_SLOT = 432, POS_SPEC = 688, ALIGN = 802, LEN = 818, REP_LEN = 1332, LIT = 1846,
       L_CHOICE = 0, L_CHOICE2 = 1, L_LOW = 2, L_MID = 130, L_HIGH = 258 };

static uint32_t in(void)
{
    if (in_pos == in_len) {
        in_len = in_left < sizeof in_buf ? in_left : (uint32_t)sizeof in_buf;
        if (!in_len) return 0; /* a stream may read a few bytes past its end */
        if (fread(in_buf, 1, in_len, f) != in_len) fatal("packed disc: short read");
        in_left -= in_len; in_pos = 0;
    }
    return in_buf[in_pos++];
}
static uint32_t bit(uint16_t *p)
{
    uint32_t bound = (rc_range >> 11) * *p, b;
    if (rc_code < bound) { rc_range = bound; *p = (uint16_t)(*p + ((2048 - *p) >> 5)); b = 0; }
    else { rc_range -= bound; rc_code -= bound; *p = (uint16_t)(*p - (*p >> 5)); b = 1; }
    if (rc_range < (1u << 24)) { rc_range <<= 8; rc_code = rc_code << 8 | in(); }
    return b;
}
static uint32_t tree(uint16_t *p, int n)
{
    uint32_t m = 1;
    int i;
    for (i = 0; i < n; i++) m = m << 1 | bit(p + m);
    return m - (1u << n);
}
static uint32_t tree_back(uint16_t *p, int n)
{
    uint32_t m = 1, v = 0, b;
    int i;
    for (i = 0; i < n; i++) { b = bit(p + m); m = m << 1 | b; v |= b << i; }
    return v;
}
static uint32_t length(uint16_t *p, uint32_t ps)
{
    if (!bit(p + L_CHOICE)) return tree(p + L_LOW + ps * 8, 3);
    if (!bit(p + L_CHOICE2)) return 8 + tree(p + L_MID + ps * 8, 3);
    return 16 + tree(p + L_HIGH, 8);
}
static void unpack(uint8_t *out, uint32_t size, uint32_t packed, uint32_t settings)
{
    /* what a byte is guessed from: lc bits of the one before, and its place in groups of 2^lp and 2^pb bytes */
    uint32_t lc = settings ? settings % 9 : 3, lp = settings / 9 % 5, pb = settings ? settings / 45 : 2, n_probs = LIT + (0x300u << (lc + lp));
    uint32_t o = 0, state = 0, rep0 = 0, rep1 = 0, rep2 = 0, rep3 = 0, len, i;
    in_pos = in_len = 0; in_left = packed;
    if (packed == size) { if (fread(out, 1, size, f) != size) fatal("packed disc: short read"); return; }
    if (lc + lp > 4 || pb > 4) fatal("packed disc: bad data");
    for (i = 0; i < n_probs; i++) probs[i] = 1024;
    rc_range = 0xFFFFFFFF; rc_code = 0;
    for (i = 0; i < 5; i++) rc_code = rc_code << 8 | in();
    while (o < size) {
        uint32_t ps = o & ((1u << pb) - 1);
        if (!bit(probs + IS_MATCH + (state << 4) + ps)) {
            uint16_t *p = probs + LIT + 0x300 * (((o & ((1u << lp) - 1)) << lc) + (o ? out[o - 1] >> (8 - lc) : 0));
            uint32_t sym = 1;
            if (state >= 7) {
                uint32_t mb = out[o - rep0 - 1];
                do {
                    uint32_t m = (mb >> 7) & 1, b;
                    mb <<= 1;
                    b = bit(p + ((1 + m) << 8) + sym);
                    sym = sym << 1 | b;
                    if (m != b) break;
                } while (sym < 0x100);
            }
            while (sym < 0x100) sym = sym << 1 | bit(p + sym);
            out[o++] = (uint8_t)sym;
            state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
            continue;
        }
        if (bit(probs + IS_REP + state)) {
            if (!bit(probs + IS_REP_G0 + state)) {
                if (!bit(probs + IS_REP0_LONG + (state << 4) + ps)) {
                    if (rep0 >= o) fatal("packed disc: bad data");
                    state = state < 7 ? 9 : 11;
                    out[o] = out[o - rep0 - 1]; o++;
                    continue;
                }
            } else {
                uint32_t d;
                if (!bit(probs + IS_REP_G1 + state)) d = rep1;
                else {
                    if (!bit(probs + IS_REP_G2 + state)) d = rep2;
                    else { d = rep3; rep3 = rep2; }
                    rep2 = rep1;
                }
                rep1 = rep0; rep0 = d;
            }
            len = length(probs + REP_LEN, ps);
            state = state < 7 ? 8 : 11;
        } else {
            uint32_t slot;
            rep3 = rep2; rep2 = rep1; rep1 = rep0;
            len = length(probs + LEN, ps);
            state = state < 7 ? 7 : 10;
            slot = tree(probs + POS_SLOT + ((len < 4 ? len : 3) << 6), 6);
            if (slot < 4) rep0 = slot;
            else {
                int direct = (int)(slot >> 1) - 1;
                rep0 = (2 | (slot & 1)) << direct;
                if (slot < 14) rep0 += tree_back(probs + POS_SPEC + rep0 - slot, direct);
                else {
                    uint32_t v = 0;
                    for (direct -= 4; direct > 0; direct--) {
                        rc_range >>= 1;
                        if (rc_code >= rc_range) { rc_code -= rc_range; v = v << 1 | 1; } else v <<= 1;
                        if (rc_range < (1u << 24)) { rc_range <<= 8; rc_code = rc_code << 8 | in(); }
                    }
                    rep0 += v << 4;
                    rep0 += tree_back(probs + ALIGN, 4);
                }
                if (rep0 == 0xFFFFFFFF) break; /* an end mark */
            }
        }
        if (rep0 >= o) fatal("packed disc: bad data");
        for (len += 2; len && o < size; len--, o++) out[o] = out[o - rep0 - 1];
    }
    if (o != size) fatal("packed disc: bad data");
}

int pack_open(FILE *file)
{
    uint32_t i, sectors;
    f = file;
    at(0);
    if (word() != 0x50343652) return 0; /* "R64P" */
    sectors = word(); n_extents = word(); n_pages = word(); n_entries = word();
    extents = malloc(16 * (size_t)n_extents);
    if (!extents) fatal("packed disc: no memory");
    for (i = 0; i < n_extents * 4; i++) extents[i] = word();
    return (int)sectors;
}

static void build(uint32_t p)
{
    uint32_t recipe, table, n, i, o;
    at(20 + 16 * n_extents + 4 * p);
    recipe = word();
    at(recipe);
    i = word(); table = i & 0xFFFF; n = i >> 16;
    memset(page, 0, sizeof page);
    if (fread(page, 1, table, f) != table) fatal("packed disc: short read");
    for (i = 0, o = table; i < n; i++) {
        uint32_t e, where, size, next, settings;
        at(recipe + 4 + table + 4 * i);
        e = word();
        if (e >= n_entries) fatal("packed disc: bad data");
        at(20 + 16 * n_extents + 4 * n_pages + 8 * e);
        where = word(); size = word(); next = word();
        settings = size >> 24; size &= 0xFFFFFF;
        if (o + size > PAGE) fatal("packed disc: bad data");
        at(where);
        unpack(page + o, size, next - where, settings);
        o += size;
    }
    page_no = p;
}

/* The 2048 data bytes of a sector; zeros where the pack holds nothing. */
void pack_sector(uint32_t lba, uint8_t *out)
{
    uint32_t i;
    memset(out, 0, 2048);
    for (i = 0; i < n_extents; i++) {
        const uint32_t *x = extents + i * 4;
        uint32_t k = lba - x[0];
        if (k >= x[1]) continue;
        if (x[2] == 0) { at(x[3] + k * 2048); if (fread(out, 1, 2048, f) != 2048) fatal("packed disc: short read"); }
        else {
            if (x[3] + k / 32 != page_no) build(x[3] + k / 32);
            memcpy(out, page + (k % 32) * 2048, 2048);
        }
        return;
    }
}
