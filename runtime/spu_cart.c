/* The sound chip's memory without the memory (SOUND_CART, docs/06 "The recordings stay in the cartridge").
 *
 * The chip has 512 KB, and the game fills them with recordings. All of those are in the cartridge already, left as
 * they are at the end of the pack (tools/pack.py, sounds). So an upload copies nothing: it is cut into pieces, each
 * piece is looked up by a sum of its contents, and what is written down is only which piece of the cartridge the
 * game believes to have at which place of the chip (`from`, `what`). To be played, a recording comes in lines of 512
 * bytes into spu_room, where whoever mixes finds it: when a voice gets to it, and one line ahead of it. A line stays
 * until its room is wanted for another and no list that is still to be mixed uses it.
 *
 * What the chip's flags say (last block, go back, loop point here) is needed at once, when the program asks what a
 * voice is doing, so it is kept with each piece: a piece is cut in two at a loop point, and only its first block can
 * be one, only its last one an end.
 *
 * Addresses here are blocks of 16 bytes unless they say otherwise: the chip has 0x8000. */
#ifdef SOUND_CART
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"
#ifdef N64
#include <libdragon.h>
#define ROOM(place) ((uint8_t *)UncachedAddr(spu_room + (place))) /* the other processor and the cartridge's DMA do not look into our cache */
#else
#define ROOM(place) (spu_room + (place))
#endif

enum { BLOCKS = 0x8000, LINE_BLOCKS = SPU_LINE / 16, PIECES = 640, COPIES = SPU_COPIES / 16 };
/* What a piece is. In the cartridge: the block it starts at there, from the first recording. A copy: its first block among
 * the copies. NOTHING: silence, or bytes nobody plays (the heads of the game's own files, which come along with an upload). */
#define NOTHING  0u
#define CART     0x40000000u
#define COPY     0x80000000u
#define KIND     0xC0000000u
#define MARK     0x20000000u /* its first block is a loop point */
#define END      0x10000000u /* its last block is a recording's last... */
#define REPEAT   0x08000000u /* ...which goes back to the loop point */
#define NUMBER   0x00FFFFFFu

uint8_t spu_room[SPU_LINES * SPU_LINE + SPU_LINE + SPU_COPIES] __attribute__((aligned(16))); /* the lines, one of silence, the copies */
enum { SILENCE = SPU_LINES * SPU_LINE, COPIES_AT = SILENCE + SPU_LINE };
uint32_t spu_list_no = 1, spu_mixed_no; /* the list being written; the last one that nobody reads any more */
uint32_t spu_needs;                     /* the last fetch that the list being written cannot be mixed without */
unsigned long spu_unheard, spu_crowded; /* bytes of uploads not known and with no room for a copy; lines there was no room for */

static uint16_t from[PIECES + 1]; /* where each piece starts, in order; the last one ends at from[pieces] */
static uint32_t what[PIECES];
static int pieces;

static uint32_t held[SPU_LINES];                    /* which line of the cartridge is in each place, plus one */
static uint32_t used[SPU_LINES], fetch[SPU_LINES];  /* the last list that uses it; the number of its fetch */
static uint8_t hint[256];
static uint32_t fetches;

static int find(uint32_t b) /* the piece a block is in */
{
    static int last;
    int lo = 0, hi = pieces - 1;
    if (last < pieces && from[last] <= b) {
        if (b < from[last + 1]) return last;
        if (last + 1 < pieces && b < from[last + 2]) return ++last;
    }
    while (lo < hi) {
        int m = (lo + hi + 1) >> 1;
        if (from[m] <= b) lo = m; else hi = m - 1;
    }
    return last = lo;
}

static void insert(int p, uint32_t b, uint32_t w)
{
    if (pieces == PIECES) fatal("sound: more than %d pieces in the chip's memory", PIECES);
    memmove(from + p + 1, from + p, (size_t)(pieces + 1 - p) * sizeof from[0]);
    memmove(what + p + 1, what + p, (size_t)(pieces - p) * sizeof what[0]);
    from[p] = (uint16_t)b; what[p] = w;
    pieces++;
}

static int cut_at(uint32_t b) /* makes a piece start there, and says which */
{
    int p;
    uint32_t w;
    if (b >= BLOCKS) return pieces;
    p = find(b);
    if (from[p] == b) return p;
    w = what[p];
    what[p] = w & ~(END | REPEAT);
    if ((w & KIND) != NOTHING) w += b - from[p];
    insert(p + 1, b, w & ~MARK);
    return p + 1;
}

static int copy_room(uint32_t n) /* n blocks together that no piece has; -1: there are not */
{
    uint32_t b = 0;
    int p;
    for (p = 0; p < pieces; p++) {
        uint32_t c = what[p] & NUMBER, size = (uint32_t)(from[p + 1] - from[p]);
        if ((what[p] & KIND) != COPY || c >= b + n || c + size <= b) continue;
        b = c + size; p = -1; /* in the way: after it, and look again */
        if (b + n > COPIES) return -1;
    }
    return n <= COPIES ? (int)b : -1;
}

#define WORD(i) (buf ? le_r32(buf + (i) * 4) : mem_r32(guest + (i) * 4))
/* n blocks that are not in the cartridge, from block i of an upload: a copy of them, if there is room. */
static uint32_t copy(uint32_t guest, const uint8_t *buf, uint32_t i, uint32_t n)
{
    int c = copy_room(n);
    uint32_t *o, k;
    if (c < 0) { spu_unheard += n * 16; return NOTHING; }
    o = (uint32_t *)ROOM(COPIES_AT + (uint32_t)c * 16);
    for (k = 0; k < n * 4; k++) le_w32((uint8_t *)&o[k], WORD(i * 4 + k));
    return COPY | (uint32_t)c;
}

/* An upload: from the game's memory, or from a buffer as the chip would have it (buf). Cut as tools/pack.py cut it. */
#ifdef NO_SAMPLES
static __attribute__((noinline)) int by_page(int p, uint32_t to, uint32_t guest, uint32_t n) /* an upload from a page whose recordings were never brought: the cartridge says which they are */
{
    const PackSound *s;
    int many = pack_uploaded(guest, n, &s);
    uint32_t i, j;
    if (many < 0) return 0;
    for (i = 0; ; s++) {
        uint32_t cut = many && s->at < 0 ? (uint32_t)-s->at : 0;
        j = many ? (uint32_t)(s->at + (int32_t)cut) : n;
        if (i < j && (p == 0 || i == 0 || what[p - 1] != NOTHING)) insert(p++, to + i, NOTHING);
        if (!many--) return 1;
        i = j + s->blocks - cut;
        insert(p++, to + j, CART | (s->first + cut) | (i > n ? 0 : (s->flags & 1 ? END : 0) | (s->flags & 2 ? REPEAT : 0)));
        if (i > n) i = n;
        if (s->loop >= (int32_t)cut && j + (uint32_t)s->loop - cut < i) { p = cut_at(to + j + (uint32_t)s->loop - cut); what[p++] |= MARK; }
    }
}
#endif

void rec_upload(uint32_t to, uint32_t guest, const uint8_t *buf, uint32_t n)
{
    uint32_t i, j, k, w = n ? WORD(0) : 0;
    int p, q, table = (w & 0xFFFF) == 0x1234; /* a page of the game's, whole: nobody plays its table */
    p = cut_at(to); q = cut_at(to + n);
    memmove(from + p, from + q, (size_t)(pieces + 1 - q) * sizeof from[0]);
    memmove(what + p, what + q, (size_t)(pieces - q) * sizeof what[0]);
    pieces -= q - p;
#ifdef NO_SAMPLES
    if (!buf && by_page(p, to, guest, n)) return;
#endif
    for (i = 0; i < n; i = j) {
        uint64_t h = 0xCBF29CE484222325ull;
        uint32_t flags = 0, marks = 0, mark = 0, w1, w2, w3, first;
        int sound = 1;
        for (j = i; j < n; ) {
            w = WORD(j * 4); w1 = WORD(j * 4 + 1); w2 = WORD(j * 4 + 2); w3 = WORD(j * 4 + 3);
            if (!(w | w1 | w2 | w3)) {
                if (j == i) { do j++; while (j < n && !(WORD(j * 4) | WORD(j * 4 + 1) | WORD(j * 4 + 2) | WORD(j * 4 + 3))); sound = 0; break; }
                if (!table) break;
            }
            j++;
            if (w2 == 0x0100FFFF) { if (j < n) j++; table = sound = 0; break; } /* the head of one of the game's entries: two blocks */
            if (table) continue;
            h = (h ^ w) * 0x100000001B3ull; h = (h ^ w1) * 0x100000001B3ull; h = (h ^ w2) * 0x100000001B3ull; h = (h ^ w3) * 0x100000001B3ull;
            if ((w & 0x400) && !marks++) mark = j - 1;
            if (w & 0x100) { flags = END | (w & 0x200 ? REPEAT : 0); break; }
        }
        if (!sound || table) {
            if (p == 0 || i == 0 || what[p - 1] != NOTHING) insert(p++, to + i, NOTHING);
            continue;
        }
        h ^= h >> 32;
        w = pack_find(h, j - i, &first) ? CART | first : copy(guest, buf, i, j - i);
        insert(p++, to + i, w | flags);
        if (marks) for (k = mark; k < j; k++) { /* nearly always one, and nearly always the first block */
            if (k == mark || (WORD(k * 4) & 0x400)) { p = cut_at(to + k); what[p++] |= MARK; }
            if (marks == 1) break;
        }
    }
}

/* A word written by hand: the game does it eight times when it starts, to have one block to rest voices on. */
void rec_poke(uint32_t at, uint32_t v) /* at: in bytes */
{
    uint32_t b = at >> 4;
    uint8_t is[16];
    int p;
    rec_block(b, is);
    is[at & 14] = (uint8_t)v; is[(at & 14) + 1] = (uint8_t)(v >> 8);
    p = cut_at(b); cut_at(b + 1);
    p = find(b);
    if ((what[p] & KIND) != COPY) {
        int c = copy_room(1);
        if (c < 0) { spu_unheard += 2; return; }
        what[p] = COPY | (uint32_t)c;
    }
    memcpy(ROOM(COPIES_AT + (what[p] & NUMBER) * 16), is, 16);
    what[p] = (what[p] & (KIND | NUMBER)) | (is[1] & 1 ? END : 0) | (is[1] & 2 ? REPEAT : 0) | (is[1] & 4 ? MARK : 0);
}

void rec_block(uint32_t b, uint8_t *out) /* a block as the chip would have it, there and then */
{
    int p = find(b);
    uint32_t n = (what[p] & NUMBER) + b - from[p];
    if ((what[p] & KIND) == CART) pack_sound_bytes(n * 16, out, 16);
    else if ((what[p] & KIND) == COPY) memcpy(out, ROOM(COPIES_AT + n * 16), 16);
    else memset(out, 0, 16);
}

#ifndef N64
static void spu_fetch(uint32_t place, uint32_t at) { pack_sound_bytes(at, spu_room + place, SPU_LINE); } /* on the N64, n64/sound.c: it takes its time */
#endif

static int line(uint32_t l, int must) /* the place where a line of the cartridge is, or will be; -1: there is no room */
{
    uint32_t s = hint[l & 255], best;
    if (held[s] != l + 1) {
        int k, victim = -1;
        for (s = 0; s < SPU_LINES && held[s] != l + 1; s++) {}
        if (s == SPU_LINES) {
            for (k = 0, best = 0; k < SPU_LINES; k++) { /* the one that has gone unused for longest */
                uint32_t age = spu_list_no - used[k];
                if (age > best && (int32_t)(spu_mixed_no - used[k]) >= 0) best = age, victim = k;
            }
            if (victim < 0) { spu_crowded += must; return -1; }
            s = (uint32_t)victim;
            held[s] = l + 1;
            fetch[s] = ++fetches;
            spu_fetch(s * SPU_LINE, l * SPU_LINE);
        }
        hint[l & 255] = (uint8_t)s;
    }
    used[s] = spu_list_no;
    if (must && (int32_t)(fetch[s] - spu_needs) > 0) spu_needs = fetch[s];
    return (int)s;
}

/* A voice gets to a block: how far it can go from there as one piece of memory (r), and where in spu_room that is.
 * hear: 0 when nothing is mixed from it, and nothing need be brought. */
void rec_enter(uint32_t b, CartRun *r, int hear)
{
    int p = find(b), s = 0;
    uint32_t off = b - from[p], left = (uint32_t)(from[p + 1] - b), n = (what[p] & NUMBER) + off, w = what[p], room;
    r->mark = !off && (w & MARK);
    switch (w & KIND) {
    case CART:
        room = LINE_BLOCKS - n % LINE_BLOCKS;
        s = hear ? line(n / LINE_BLOCKS, 1) : -1;
        r->place = s < 0 ? SILENCE : (uint32_t)s * SPU_LINE + n % LINE_BLOCKS * 16;
        break;
    case COPY: room = left; r->place = COPIES_AT + n * 16; break;
    default: room = LINE_BLOCKS; r->place = SILENCE;
    }
    r->flags = left <= room ? (w & END ? 1 : 0) | (w & REPEAT ? 2 : 0) : 0;
    if (s < 0) r->flags |= 4; /* not here: silence for now, to be asked again each time round a loop */
    if (room > left) room = left;
    r->first = b * 16;
    r->last = (b + room - 1) * 16;
}

void rec_ahead(uint32_t b) /* a voice will soon be there */
{
    int p = find(b);
    if ((what[p] & KIND) == CART) line(((what[p] & NUMBER) + b - from[p]) / LINE_BLOCKS, 0);
}

void rec_still(uint32_t place) /* the list being written goes on using that place */
{
    if (place < SILENCE) used[place / SPU_LINE] = spu_list_no;
}

/* The last block of a run, when what comes after it may no longer be what it was: its flags. */
int rec_flags(uint32_t b)
{
    int p = find(b);
    return b + 1 == from[p + 1] ? (what[p] & END ? 1 : 0) | (what[p] & REPEAT ? 2 : 0) : 0;
}

void rec_init(void)
{
    int k;
    pieces = 1; from[0] = 0; from[1] = BLOCKS; what[0] = NOTHING;
    memset(ROOM(SILENCE), 0, SPU_LINE);
    for (k = 0; k < SPU_LINES; k++) used[k] = 0xC0000000u; /* long ago */
}

#if !defined(N64) || defined(R64_SNAPSHOTS)
/* Snapshots hold the chip's 512 KB as they would be. They are not one upload: they are what many have left on top of one
 * another, and it is not known where each started. So every block that is not silence is looked up as the first of a
 * recording, and the longest that is there whole is taken. What is left are recordings that a later upload has spoilt. */
enum { TABLE = 4096 };
struct first { uint32_t sum, at, n; uint64_t whole; };
#define FIRST(w, i) (((((w(i) * 0x9E3779B1u) ^ w((i) + 1)) * 0x9E3779B1u ^ w((i) + 2)) * 0x9E3779B1u ^ w((i) + 3)) * 0x9E3779B1u)
#define NEXT(e) ((e) == t + TABLE - 1 ? t : (e) + 1)

static int silent(const uint8_t *buf, uint32_t i) { const uint32_t guest = 0; return !(WORD(i * 4) | WORD(i * 4 + 1) | WORD(i * 4 + 2) | WORD(i * 4 + 3)); }

static uint32_t whole(struct first *t, const uint8_t *buf, uint32_t i, uint32_t *at) /* the length of the longest recording that is whole from block i on; 0: none */
{
    const uint32_t guest = 0;
    uint32_t k = FIRST(WORD, i * 4), best = 0, j;
    struct first *e;
    for (e = t + (k >> 20); e->n; e = NEXT(e)) {
        uint64_t h = 0xCBF29CE484222325ull;
        if (e->sum != k || e->n <= best || i + e->n > BLOCKS) continue;
        for (j = i * 4; j < (i + e->n) * 4; j++) h = (h ^ WORD(j)) * 0x100000001B3ull;
        if ((h ^ h >> 32) == e->whole) best = e->n, *at = CART | e->at;
    }
    return best;
}

static void look_through(const uint8_t *buf)
{
    struct first *t = calloc(TABLE, sizeof *t), *e;
    const uint32_t guest = 0;
    uint32_t i, j, k, at, n, best, flags;
    uint64_t sum;
    if (!t) fatal("no memory to load the sound chip's part of a snapshot");
    for (i = 0; pack_sound(i, &sum, &at, &n); i++) {
        uint8_t b[16];
#define OF_B(i) le_r32(b + (i) * 4)
        pack_sound_bytes(at * 16, b, 16);
        k = FIRST(OF_B, 0);
        for (e = t + (k >> 20); e->n; e = NEXT(e)) {}
        e->sum = k; e->at = at; e->n = n; e->whole = sum;
    }
    pieces = 0; from[0] = BLOCKS;
    for (i = 0; i < BLOCKS; i = j) {
        for (j = i; j < BLOCKS && silent(buf, j); j++) {}
        if (j > i) { insert(pieces, i, NOTHING); continue; }
        best = whole(t, buf, i, &at);
        if (best) j = i + best;
        else { /* what is left of a spoilt one: up to its end, silence, or the start of one that is whole */
            do j++; while (j < BLOCKS && !(WORD(j * 4 - 4) & 0x100) && !silent(buf, j) && !whole(t, buf, j, &k));
            at = copy(guest, buf, i, j - i);
        }
        flags = WORD(j * 4 - 4);
        insert(pieces, i, at | (flags & 0x100 ? END : 0) | (flags & 0x100 && flags & 0x200 ? REPEAT : 0));
        for (k = i; k < j; k++) if (WORD(k * 4) & 0x400) what[cut_at(k)] |= MARK;
    }
    free(t);
}
#endif

void rec_snap(void)
{
    uint8_t *all = malloc(BLOCKS * 16);
    uint32_t b;
    if (!all) fatal("no memory to load the sound chip's part of a snapshot");
    if (!snap_loading) for (b = 0; b < BLOCKS; b++) rec_block(b, all + b * 16);
    snap_bytes(all, BLOCKS * 16);
#if !defined(N64) || defined(R64_SNAPSHOTS)
    if (snap_loading) { rec_init(); look_through(all); }
#endif
    free(all);
}

void rec_report(void)
{
    int p, n[3] = { 0, 0, 0 };
    for (p = 0; p < pieces; p++) n[what[p] >> 30]++;
    printf("sound from the cartridge: %d pieces, %d copied; %lu lines brought; %lu bytes not known and not copied, %lu times no room for a line\n",
           n[1] + n[2], n[2], (unsigned long)fetches, spu_unheard, spu_crowded);
}
#endif
