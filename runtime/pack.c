/* A packed disc (tools/pack.py) read in place of a disc image: only the game's files, and
 * level pages rebuilt from entries that are stored once each, compressed. Tables stay in
 * the file and are looked up there: a cartridge has no seek time, and memory is short.
 * ponytail: one page remembered; the game reads a page's 32 sectors in a row. */
#ifdef N64
#include <n64sys.h>
#endif
#include "r64.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PAGE = 0x10000 };
static FILE *f;
static uint32_t n_extents, n_pages, n_entries, *extents;
#ifdef R64_OLD_PAGES
static uint8_t page[PAGE + 64]; /* zeros behind: see pack_old.c */
uint32_t pack_old_squeeze(const uint8_t *in, uint32_t n, uint8_t *out);
uint32_t pack_old_fast(const uint8_t *in, uint32_t n, uint8_t *out);
#else
static uint8_t page[PAGE];
#endif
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
 * from d bytes back". The output so far is the only history a stream may point into.
 * The coder's state lives in locals and the steps are macros: kept in globals and passed to
 * functions, every bit cost a load and a store, and on the N64 a 64 KB page took a quarter of a second. ---- */
static uint8_t in_buf[2048];
static uint32_t in_left;
enum { N_PROBS = 1846 + (0x300 << 4) }; /* settings with lc + lp up to 4 */
static uint16_t *probs; /* 28 KB, asked for when the first LZMA entry is unpacked: a pack made with fast never needs them,
                         * and on the N64 memory that is always taken pushed the game's memory up a 64 KB step (docs/06) */
enum { IS_MATCH = 0, IS_REP = 192, IS_REP_G0 = 204, IS_REP_G1 = 216, IS_REP_G2 = 228, IS_REP0_LONG = 240,
       POS_SLOT = 432, POS_SPEC = 688, ALIGN = 802, LEN = 818, REP_LEN = 1332, LIT = 1846,
       L_CHOICE = 0, L_CHOICE2 = 1, L_LOW = 2, L_MID = 130, L_HIGH = 258 };

/* The next piece of the stream; zeros past its end (a stream may read a few bytes beyond it). */
static const uint8_t *fill(const uint8_t **end)
{
    uint32_t n = in_left < sizeof in_buf ? in_left : (uint32_t)sizeof in_buf;
    if (!n) { memset(in_buf, 0, 8); *end = in_buf + 8; return in_buf; }
    if (fread(in_buf, 1, n, f) != n) fatal("packed disc: short read");
    in_left -= n;
    *end = in_buf + n;
    return in_buf;
}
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

/* ---- aPLib (tools/pack.py fast): bits say literal or "copy from d back", no probabilities to
 * keep, so it unpacks many times faster than LZMA for a fifth more room. As libdragon reads it. ---- */
static void unaplib(uint8_t *out, uint32_t size)
{
    const uint8_t *ip = in_buf, *iend = in_buf;
    uint32_t o = 1, off = 0, n, held = 0, bits = 0, nlit = 3;
#define ABIT() (bits ? (--bits, held >> bits & 1) : (held = IN(), bits = 7, held >> 7 & 1))
    out[0] = (uint8_t)IN();
    while (o < size) {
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
}

static void unpack(uint8_t *out, uint32_t size, uint32_t packed, uint32_t settings)
{
    /* what a byte is guessed from: lc bits of the one before, and its place in groups of 2^lp and 2^pb bytes */
    uint32_t lc = settings ? settings % 9 : 3, lp = settings / 9 % 5, pb = settings ? settings / 45 : 2, n_probs = LIT + (0x300u << (lc + lp));
    uint32_t o = 0, state = 0, rep0 = 0, rep1 = 0, rep2 = 0, rep3 = 0, len, i, b, range, code;
    const uint8_t *ip = in_buf, *iend = in_buf;
    in_left = packed;
    if (settings == 254) { /* a page of textures, in blocks of 16 bytes by 32 rows (pack.py, in_blocks) */
        for (i = 0; i < size; i += 512) {
            uint8_t block[512];
            if (fread(block, 1, 512, f) != 512) fatal("packed disc: short read");
            for (b = 0; b < 32; b++) memcpy(out + i / 0x4000 * 0x4000 + b * 512 + i % 0x4000 / 32, block + b * 16, 16);
        }
        return;
    }
    if (packed == size) { if (fread(out, 1, size, f) != size) fatal("packed disc: short read"); return; }
    if (settings == 255) { unaplib(out, size); return; }
    if (lc + lp > 4 || pb > 4) fatal("packed disc: bad data");
    if (!probs && !(probs = malloc(sizeof *probs * N_PROBS))) fatal("packed disc: no memory");
    for (i = 0; i < n_probs; i++) probs[i] = 1024;
    range = 0xFFFFFFFF; code = 0;
    for (i = 0; i < 5; i++) code = code << 8 | IN();
    while (o < size) {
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
}

#ifdef TEXTURE_CART
uint32_t pack_textures;
static struct { uint32_t name, sum; } *sheets; /* 1 KB: kept, because a level's start asks for eight */
static uint32_t n_sheets;
static void textures_open(void)
{
    char mark[4];
    uint32_t index, i;
    fseek(f, -32, SEEK_END);
    if (fread(mark, 1, 4, f) != 4 || memcmp(mark, "R64T", 4)) fatal("this pack does not have its textures apart: make it with tools/pack.py <image> <out> nodemo sounds textures");
    pack_textures = word(); index = word(); n_sheets = word();
    if (!(sheets = malloc(n_sheets * sizeof *sheets))) fatal("packed disc: no memory");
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
    if (fread(out, 1, n, f) != n) fatal("packed disc: short read");
}
#endif

#ifdef SOUND_CART
uint32_t pack_sounds;
static uint32_t sound_index, n_sounds;
static void sounds_open(void)
{
    char mark[4];
    fseek(f, -16, SEEK_END);
    if (fread(mark, 1, 4, f) != 4 || memcmp(mark, "R64O", 4)) fatal("this pack does not have its recordings apart: make it with tools/pack.py <image> <out> nodemo sounds");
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
        if (fread(b, 16, n, f) != n) fatal("packed disc: short read");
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
    if (fread(out, 1, n, f) != n) fatal("packed disc: short read");
}
#endif

int pack_open(FILE *file)
{
    uint8_t magic[4];
    uint32_t i, sectors;
    f = file;
    at(0);
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, "R64P", 4) != 0) return 0; /* not a packed disc */
    sectors = word(); n_extents = word(); n_pages = word(); n_entries = word();
    extents = malloc(16 * (size_t)n_extents);
    if (!extents) fatal("packed disc: no memory");
    for (i = 0; i < n_extents * 4; i++) extents[i] = word();
#ifdef TEXTURE_CART
    textures_open();
#endif
#ifdef SOUND_CART
    sounds_open();
#endif
    return (int)sectors;
}

uint32_t pack_built, pack_ticks; /* pages unpacked, and on the N64 the processor ticks it took: for the speed report */
static void build(uint32_t p)
{
    uint32_t recipe, table, n, i, o;
#ifdef N64
    uint32_t t0 = C0_COUNT();
#endif
    at(20 + 16 * n_extents + 4 * p);
    recipe = word();
    at(recipe);
    i = word(); table = i & 0xFFFF; n = i >> 16;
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
    memset(page + o, 0, PAGE - o);
    page_no = p;
    pack_built++;
#ifdef N64
    pack_ticks += C0_COUNT() - t0;
#endif
}

#ifdef R64_OLD_PAGES
/* A level file of the first game: pages one behind another, some of them compressed (pack_old.c) and so of any length.
 * table: how many, then for each where it starts in the file, how much of it is compressed (0: none) and its recipe;
 * and where the last one ends. */
enum { NOTE_ROOM = 32 };
void pack_page_to(uint32_t recipe, uint32_t to) { if (recipe != page_no) build(recipe); mem_put(to, page, PAGE); }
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
            if (recipe != page_no) build(recipe);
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
        if (x[2] == 0) { at(x[3] + k * 2048); if (fread(out, 1, 2048, f) != 2048) fatal("packed disc: short read"); }
#ifdef R64_OLD_PAGES
        else if (x[2] == 2) old_sector(x[3], k * 2048, out);
#endif
        else {
            if (x[3] + k / 32 != page_no) build(x[3] + k / 32);
            memcpy(out, page + (k % 32) * 2048, 2048);
        }
        return;
    }
}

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
        if (x[3] + k / 32 != page_no) build(x[3] + k / 32);
        return page + (k % 32) * 2048;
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
