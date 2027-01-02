/* All of the game's 2 MB by pieces of 4 KB, for a console with 4 MB (docs/14, "The level pages by pieces"). make POOL=<KB>.
 *
 * The game believes that its memory is there, with 20 or 21 places of 64 KB for the pages of the level files. In truth there
 * are PLACES pieces, and a piece gets one of them when it is touched:
 *
 *   the program's (below PIECES_END)   from the executable in the cartridge; it can go again while nobody has written it
 *   the level pages'                   made from the pack (pack.c, pack_part) and what the game had written there put back;
 *                                      it can always go: what is not as in the pack is put apart then (chunks)
 *   the rest (heap, stack)             zeros, and it stays until the game empties its heap (guest_emptied)
 *
 * The one that goes is the one longest unused, and of those the cheapest to make again (vacate): every few frames the level pages'
 * pieces are closed (guest_picture), and the first touch of each opens it again and says so. guest_lo is the table of all this as the processor wants it, two
 * pieces an entry; guest_refill (mem.S) copies from it to the processor's own 32 entries, and what is closed or missing there
 * ends in guest_piece. */
#include <libdragon.h>
#include <malloc.h>
#include <string.h>
#include "r64.h"
#include "sound.h"
#ifdef R64_POOL

__asm__(".globl ram\nram = 0x40000000"); /* 80000000 + GUEST_HOME (guest.c) */
enum { PIECE = 0x1000, ALL = RAM_SIZE / PIECE, LOW = PIECES_END / PIECE, PLACES = R64_POOL / 4 & ~1, PAGE = 0x10000, MOST_SLOTS = 21,
       OPEN = 2, WRITE = 4, ANY = 0x19, /* of an entry: valid; may be written; kept in the cache, for everybody */ NONE = 0xFFFF, LENT = 0xFFFF /* in holds: guest_lend */ };
#ifdef COUNT_REFILLS /* and after it, how many times each two pieces were fetched: guest_refills_say */
uint32_t guest_lo[ALL * 2] __attribute__((aligned(4096)));
#else
uint32_t guest_lo[ALL] __attribute__((aligned(8)));
#endif
static uint8_t *places;
static uint16_t place_of[ALL];                /* plus one; 0: it is not there */
static uint8_t written[ALL];
static uint16_t apart[ALL];                   /* its first chunk of words put apart, plus one */
static struct { uint16_t piece; } holds[PLACES]; /* plus one; 0: free */
static uint32_t used[PLACES], now = 1;        /* the frame of its first touch since they were last closed; this frame */
static uint16_t cheap[PLACES];                /* how willingly it goes: 12,288 over the milliseconds it costs to make, plus three */
extern uint32_t pack_dear;                    /* pack.c */
static uint32_t since, closed_at;             /* pieces brought since the last time they were closed; when that was */
static uint32_t kept = NONE;                  /* a piece that may not go just now */
static uint32_t program_at, program, program_end;
static uint32_t slots_at, n_slots;            /* the level pages' places: where in memory, how many */
static struct { uint16_t is; PackMap map; } slot[MOST_SLOTS]; /* the page in it, plus one: 0 none we know */
uint32_t guest_pieces, guest_most, guest_brought, guest_away, guest_apart, guest_apart_most, guest_opened, guest_ticks, guest_stays, guest_tidied, guest_own;

/* What the game wrote and the pack does not have. In 42 level files up to 25,000 words, which would be 150 KB; but 19 in 20 of them
 * are what was there plus a number that a few before had added too (where its page is, which texture it got). So a piece's
 * are a line of bytes, in chunks: for each word one byte, how many words after the last (five bits, 0: the next two bytes
 * say it) and which of the last five numbers was added (three bits); 5: another, in the next two bytes; 6: in four; 7: the end. */
enum { ROOM = 62, CHUNKS = 40 * 16, RECENT = 5, SHORT = 5, LONG, END }; /* 40 KB; 35 if every written piece were away */
typedef struct { uint16_t next; uint8_t b[ROOM]; } Chunk;
static Chunk *chunks;
static uint16_t chunk_free; /* plus one */

static uint32_t *at_place(uint32_t p) { return (uint32_t *)(void *)(places + (place_of[p] - 1u) * PIECE); }
static int of_pages(uint32_t p) { return n_slots && p * PIECE + PIECE > slots_at && p * PIECE < slots_at + n_slots * PAGE; }

static void entry(uint32_t p) /* its line in the table; and if the processor has it among its own, there too */
{
    guest_lo[p] = place_of[p] ? (((uint32_t)places & 0x1FFFFFFF) / PIECE + place_of[p] - 1u) << 6 | ANY | OPEN | (written[p] ? WRITE : 0) : 1;
    p &= ~1u;
    C0_WRITE_ENTRYHI((uint32_t)ram + p * PIECE);
    __asm__ volatile("nop; nop; tlbp; nop; nop; nop");
    if ((int32_t)C0_INDEX() < 0) return;
    C0_WRITE_ENTRYLO0(guest_lo[p]);
    C0_WRITE_ENTRYLO1(guest_lo[p + 1]);
    __asm__ volatile("nop; nop; tlbwi; nop; nop; nop");
}

#ifdef CHECK_POOL /* on a console with 8 MB: each piece that goes is also kept whole, and when it comes back it is compared */
static uint8_t *whole_of[ALL];
static uint8_t whole_good[ALL];
static void check_gone(uint32_t p)
{
    if (!whole_of[p] && !(whole_of[p] = malloc(PIECE))) return;
    memcpy(whole_of[p], at_place(p), PIECE); whole_good[p] = 1;
}
static void check_back(uint32_t p)
{
    static int said;
    const uint32_t *was = (const uint32_t *)(void *)whole_of[p], *is = at_place(p);
    uint32_t i, n = 0, first = 0;
    if (!whole_good[p]) return;
    for (i = 0; i < PIECE / 4; i++) if (is[i] != was[i] && !n++) first = i;
    if (n && said++ < 40) debugf("POOL: piece %06X came back with %u words changed, the first at %06X: %08X, was %08X\n", (unsigned)(p * PIECE), (unsigned)n, (unsigned)(p * PIECE + first * 4), (unsigned)is[first], (unsigned)was[first]);
}
#endif

static void forget(uint32_t p) /* what was put apart of it */
{
    uint32_t c = apart[p];
    while (c) {
        uint32_t next = chunks[c - 1].next;
        chunks[c - 1].next = chunk_free; chunk_free = (uint16_t)c;
        c = next; guest_apart--;
    }
    apart[p] = 0;
}

static void drop(uint32_t p) /* its contents are nobody's any more */
{
#ifdef CHECK_POOL
    whole_good[p] = 0;
#endif
    forget(p);
    if (!place_of[p]) return;
    holds[place_of[p] - 1].piece = 0;
    place_of[p] = 0; written[p] = 0; guest_pieces--;
    entry(p);
}

static void emptied(uint32_t *to) /* zeros in all of a piece, telling the cache not to read first what was there */
{
    uint32_t *const end = to + PIECE / 4;
    for (; to < end; to += 4) {
        __asm__ volatile("cache 0xD, 0(%0)\n\tsd $0, 0(%0)\n\tsd $0, 8(%0)" : : "r"(to) : "memory"); /* create dirty exclusive */
    }
}
extern int pack_turned; /* pack.c: it did it itself */
static inline uint32_t turned(uint32_t w) { return w << 24 | (w & 0xFF00) << 8 | (w >> 8 & 0xFF00) | w >> 24; } /* (the compiler's own is a call for each word) */
/* What the cartridge says is in it: the parts of one or two pages (they do not start at a multiple of 4 KB). Zeros elsewhere. */
static void made(uint32_t p, uint32_t *to)
{
    uint32_t from = p * PIECE, end = from + PIECE, k = from > slots_at ? (from - slots_at) / PAGE : 0, i;
    if (from < slots_at || end > slots_at + k * PAGE + PAGE || !slot[k].is) emptied(to); /* not all of it one page's */
    pack_turned = 0;
    for (; k < n_slots && slots_at + k * PAGE < end; k++) {
        uint32_t base = slots_at + k * PAGE, a = from > base ? from : base, b = end < base + PAGE ? end : base + PAGE;
        if (slot[k].is) pack_part(&slot[k].map, a - base, b - base, (uint8_t *)to + (a - from));
    }
    if (!pack_turned) for (i = 0; i < PIECE / 4; i++) to[i] = turned(to[i]);
}

static uint32_t same_again(uint32_t *recent, uint32_t k, uint32_t more) /* the k-th, or a new one, to the front */
{
    for (; k; k--) recent[k] = recent[k - 1];
    return recent[0] = more;
}

static uint32_t chunk_at, chunk_n; /* where the line of bytes is being written: the chunk, plus one, and the byte in it */
static int say(uint32_t p, uint32_t byte)
{
    if (!chunk_at || chunk_n == ROOM) {
        uint32_t next = chunk_free;
        if (!next) return 0;
        chunk_free = chunks[next - 1].next; chunks[next - 1].next = 0;
        if (chunk_at) chunks[chunk_at - 1].next = (uint16_t)next; else apart[p] = (uint16_t)next;
        chunk_at = next; chunk_n = 0;
        if (++guest_apart > guest_apart_most) guest_apart_most = guest_apart;
    }
    chunks[chunk_at - 1].b[chunk_n++] = (uint8_t)byte;
    return 1;
}

static int put_apart(uint32_t p) /* the words that are not as the cartridge says; 0: no room */
{
    static uint32_t was[PIECE / 4] __attribute__((aligned(16)));
    const uint32_t *is = at_place(p);
    uint32_t recent[RECENT] = { 0 }, i, k, more, gap, last = ~0u;
    int ok = 1;
    made(p, was);
    forget(p);
    chunk_at = 0;
    for (i = 0; i < PIECE / 4; i++) if (is[i] != was[i]) {
        more = is[i] - was[i]; gap = i - last; last = i;
        for (k = 0; k < RECENT && recent[k] != more; k++) {}
        if (k == RECENT) k = more + 0x8000 < 0x10000 ? SHORT : LONG;
        ok &= say(p, (gap < 32 ? gap : 0) | k << 5);
        if (gap >= 32) ok &= say(p, gap >> 8) & say(p, gap & 255);
        if (k == LONG) ok &= say(p, more >> 24) & say(p, more >> 16 & 255);
        if (k >= RECENT) ok &= say(p, more >> 8 & 255) & say(p, more & 255);
        same_again(recent, k < RECENT ? k : RECENT - 1, more);
    }
    if (last != ~0u) ok &= say(p, END << 5);
    if (!ok) forget(p);
    return ok;
}

static uint32_t put_back(uint32_t p, uint32_t *to, uint32_t only) /* to 0: nothing is written, and the answer is how much was added to the word `only` */
{
    uint32_t recent[RECENT] = { 0 }, c = apart[p], n = 0, i = ~0u, b, k, more;
#define HEAR() (n == ROOM ? (c = chunks[c - 1].next, n = 1, chunks[c - 1].b[0]) : chunks[c - 1].b[n++])
    if (!c) return 0;
    while (b = HEAR(), (k = b >> 5) != END) {
        if (b & 31) i += b & 31; else { b = HEAR(); i += b << 8 | HEAR(); }
        if (k < RECENT) more = recent[k];
        else {
            more = 0;
            if (k == LONG) { more = HEAR(); more = more << 8 | HEAR(); }
            more = more << 8 | HEAR(); more = more << 8 | HEAR();
            if (k == SHORT) more = (uint32_t)(int32_t)(int16_t)more;
            k = RECENT - 1;
        }
        more = same_again(recent, k, more);
        if (to) to[i] += more; else if (i >= only) return i == only ? more : 0;
    }
#undef HEAR
    return 0;
}

uint32_t guest_changed(uint32_t a) /* for a word that is 0 in the cartridge: what the game wrote there, without bringing its piece (n_page_slots.c) */
{
    const uint32_t p = (a & (RAM_SIZE - 1)) / PIECE;
    return place_of[p] ? at_place(p)[a % PIECE / 4] : put_back(p, 0, a % PIECE / 4);
}

/* An even piece only goes to an even place: see guest.c. */
static uint32_t vacate(uint32_t odd, uint32_t from) /* a free place, whoever had it; from: for whom, for the message */
{
    static uint32_t hand[2]; /* of those equally old, the first from here on: always the same one would be wanted back at once */
    uint32_t i, k, best, most;
again:
    best = NONE; most = 0;
    for (i = 0, k = hand[odd] * 2 + odd; i < PLACES / 2; i++, k = k + 2 < PLACES ? k + 2 : odd) {
        uint32_t old = holds[k].piece, age;
        if (!old) { best = k; break; }
        if (old == LENT) continue;
        old--;
        if (old == kept) continue;
        if (old < LOW ? written[old] : !of_pages(old)) continue;
        if (used[k] == ~0u) continue;
        /* so many frames for each millisecond that it would cost: with the frames alone, what is dear went as soon as what is nearly free (docs/14, "Which piece goes") */
        age = now - used[k] + 1;
        age = (age < 0xFFFF ? age : 0xFFFF) * cheap[k];
        if (used[k] >= closed_at) age = 0; /* in use: if they all are, by turns, or the cheapest would come and go again and again within one long picture */
        if (best == NONE || age > most) best = k, most = age;
    }
    if (best == NONE) fatal("no place for the piece %06X of the game's memory: %u to stay, %u chunks of words apart", (unsigned)from, (unsigned)guest_stays, (unsigned)guest_apart);
    if (holds[best].piece) {
        uint32_t old = holds[best].piece - 1u;
        if (written[old] && !put_apart(old)) { used[best] = ~0u; goto again; } /* no room for its words: it stays */
#ifdef CHECK_POOL
        check_gone(old);
#endif
        holds[best].piece = 0; place_of[old] = 0; written[old] = 0; guest_pieces--; guest_away++;
        entry(old);
    }
    hand[odd] = best / 2 + 1 < PLACES / 2 ? best / 2 + 1 : 0;
    return best;
}

/* Something of ours needs memory for a while: a place of the pool, 4 KB, until it is given back. */
void *guest_lend(void)
{
    static uint32_t odd;
    uint32_t k = vacate(odd ^= 1, 0);
    holds[k].piece = LENT;
    guest_pieces++;
    return places + k * PIECE;
}
/* The same, if there is one that is free, or whose piece nobody has wanted in two seconds and can go as it is. */
void *guest_lend_idle(void)
{
    uint32_t k, p, age, most = 0, best = NONE;
    for (k = 0; k < PLACES; k++) {
        if (!holds[k].piece) { best = k; break; }
        if (holds[k].piece == LENT || used[k] == ~0u) continue;
        p = holds[k].piece - 1u;
        if (written[p] || p == kept || (p >= LOW && !of_pages(p)) || now - used[k] <= 120) continue;
        age = now - used[k];
        age = (age < 0xFFFF ? age : 0xFFFF) * cheap[k];
        if (age > most) most = age, best = k;
    }
    if (best == NONE) return 0;
    if (holds[best].piece) { p = holds[best].piece - 1u; holds[best].piece = 0; place_of[p] = 0; guest_pieces--; guest_away++; entry(p); }
    holds[best].piece = LENT;
    if (++guest_pieces > guest_most) guest_most = guest_pieces;
    return places + best * PIECE;
}
void guest_given_back(void *place)
{
    uint32_t k = (uint32_t)((uint8_t *)place - places) / PIECE;
    holds[k].piece = 0;
    guest_pieces--;
}

/* The same for many in a row: once. Who is there and may go, goes; the rest move to other places. Past the cache. 0: there is no room. */
static uint32_t room_n, room_at;
void *guest_lend_room(uint32_t bytes)
{
    uint32_t n = (bytes + PIECE - 1) / PIECE, k, to, p, stay = 0, run = 0, end;
    n += n & 1; /* it begins at an even place */
    pack_lists_go();
    for (k = 0; k < PLACES; k++) stay += holds[k].piece && (holds[k].piece == LENT || (holds[k].piece > LOW ? !of_pages(holds[k].piece - 1u) : written[holds[k].piece - 1u]));
#ifdef LOG_TILES
    { uint32_t lent = 0; for (k = 0; k < PLACES; k++) lent += holds[k].piece == LENT; debugf("room asked: %lu places; %lu stay, %lu of them lent, of %u; frame %lu\n", n, stay, lent, PLACES, hw_frames); }
#endif
    if (room_n || stay + n + 16 > PLACES) return 0;
    for (k = PLACES; k && run < n; k--) { /* the last ones in a row of which none is lent: what is lent cannot be moved */
        if (holds[k - 1].piece == LENT) run = 0;
        else if (run || !(k & 1)) run++;
    }
    if (run < n) return 0;
    room_at = k; room_n = n; end = k + n;
    for (k = room_at; k < end; k++) if (holds[k].piece) used[k] = ~0u; /* not a place to move to */ else holds[k].piece = LENT, guest_pieces++;
    for (k = room_at; k < end; k++) if (holds[k].piece != LENT) {
        p = holds[k].piece - 1u;
        to = vacate(k & 1, p * PIECE);
        memcpy(places + to * PIECE, places + k * PIECE, PIECE);
        holds[to].piece = (uint16_t)(p + 1); used[to] = now; cheap[to] = cheap[k]; place_of[p] = (uint16_t)(to + 1);
        guest_pieces++; /* one more place in use: the old one stays taken */
        holds[k].piece = LENT;
        entry(p);
    }
    data_cache_hit_writeback_invalidate(places + room_at * PIECE, n * PIECE);
    return UncachedAddr(places + room_at * PIECE);
}
void guest_room_back(void)
{
    uint32_t k;
    for (k = room_at; k < room_at + room_n; k++) { holds[k].piece = 0; used[k] = 0; guest_pieces--; }
    room_n = 0;
}

static void bring(uint32_t p)
{
    uint32_t i, best, from = p * PIECE, to = from + PIECE, *w;
    best = vacate(p & 1, from);
    holds[best].piece = (uint16_t)(p + 1); place_of[p] = (uint16_t)(best + 1); written[p] = 0; used[best] = now;
    if (++guest_pieces > guest_most) guest_most = guest_pieces;
    guest_brought++;
    w = at_place(p);
    pack_dear = p < LOW ? 900 : 100;
    if (p < LOW) {
        guest_own++;
        if (from < program) from = program;
        if (to > program_end) to = program_end;
        data_cache_hit_invalidate(w, PIECE);
        if (from < to) dma_read((uint8_t *)w + from % PIECE, program_at + (from - program), to - from);
        for (i = 0; i < PIECE; i += 4) w[i / 4] = p * PIECE + i >= from && p * PIECE + i < to ? turned(w[i / 4]) : 0;
    } else if (of_pages(p)) {
#ifdef LOG_PIECES /* which pieces come while playing and what each costs: the frame, the page of the pack and its 4 KB, microseconds (tools/pack.py, seen=) */
        uint32_t t = C0_COUNT(), k = from > slots_at ? (from - slots_at) / PAGE : 0;
        made(p, w);
        t = (C0_COUNT() - t) / 47;
        if (k < n_slots && slot[k].is) debugf("piece %lu %u %lu %lu\n", hw_frames, slot[k].is - 1u, from > slots_at ? (from - slots_at) % PAGE : 0, t);
        else debugf("piece %lu - 0 %lu\n", hw_frames, t);
#else
        made(p, w);
#endif
        (void)put_back(p, w, 0);
#ifdef CHECK_POOL
        check_back(p);
#endif
    } else {
        emptied(w);
        written[p] = 1; guest_stays++;
    }
    cheap[best] = (uint16_t)(12288000 / (3000 + pack_dear));
}

static void close_all(void) /* the pieces that may go, to see which are wanted from now on: the level pages', and the program's that nobody has written */
{
    uint32_t k, p;
    closed_at = now; since = 0;
    for (k = 0; k < PLACES; k++) if (holds[k].piece && holds[k].piece != LENT && ((p = holds[k].piece - 1u) < LOW ? !written[p] : of_pages(p))) guest_lo[p] &= ~(uint32_t)OPEN;
    C0_WRITE_ENTRYLO0(1); C0_WRITE_ENTRYLO1(1);
    for (k = 1; k < 32; k++) {
        C0_WRITE_ENTRYHI(0x60000000 + k * 0x2000);
        C0_WRITE_INDEX(k);
        __asm__ volatile("nop; nop; tlbwi; nop; nop");
    }
}

/* From the exception, with interrupts as they were (mem.S). why: 1 a write where only reading was allowed, 2 or 3 it is closed or not there (3: to write) */
void guest_piece(uint32_t a, uint32_t why)
{
    uint32_t p = (a - (uint32_t)ram) / PIECE, t = C0_COUNT();
    if (!place_of[p]) {
        if (++since > PLACES / 4) now++, close_all(); /* a picture as long as a level coming in: what is not wanted any more has to be told in the middle too */
        bring(p);
    } else guest_opened++;
    used[place_of[p] - 1] = now;
    if (why != 2) written[p] = 1;
    entry(p);
    guest_ticks += C0_COUNT() - t;
}

/* A new frame. Closing them costs an exception for each one in use, some 50 a picture and 15 microseconds each; what it is good for is choosing who
 * goes, so while hardly any piece comes it is done seldom: who has not been touched since then is still older than who has. */
enum { SELDOM = 8, SOME = 4 };
void guest_picture(void)
{
    now++;
    if (now - closed_at >= SELDOM || since >= SOME) close_all();
}

int guest_idle(void) /* there is time left in this picture: a written piece that has rested for a while is put apart now, and then it can go at once. 0: there is none */
{
    uint32_t k, p, best = NONE;
    for (k = 0; k < PLACES; k++) if (holds[k].piece && holds[k].piece != LENT && written[p = holds[k].piece - 1u] && p >= LOW && of_pages(p) && now - used[k] > SELDOM * 2 && used[k] != ~0u && (best == NONE || used[k] < used[best])) best = k;
    if (best == NONE || guest_pieces < PLACES - 8) return 0;
    p = holds[best].piece - 1u;
    if (!put_apart(p)) { used[best] = ~0u; return 1; }
    written[p] = 0; guest_tidied++;
    entry(p);
    return 1;
}

void guest_slots(uint32_t at, uint32_t n) /* the game has just asked for that many places for pages, there: nothing in them yet */
{
    uint32_t p;
    if (n > MOST_SLOTS) fatal("%u places for pages", (unsigned)n);
    pack_lists_go();
    sound_level_begins();
    slots_at = at & (RAM_SIZE - 1); n_slots = n;
    memset(slot, 0, sizeof slot);
    for (p = slots_at / PIECE; of_pages(p); p++) {
        if (p * PIECE >= slots_at && (p + 1) * PIECE <= slots_at + n * PAGE) drop(p);
        else if (!place_of[p]) bring(p), written[p] = 1, entry(p); /* shared with the heap */
    }
}

void guest_emptied(uint32_t at, uint32_t size) /* the game's heap, all of it, starts again from nothing */
{
    uint32_t p, from = at & (RAM_SIZE - 1), end = from + size;
    pack_lists_go();
    n_slots = 0;
    for (p = 0; p < ALL; p++) if (p * PIECE >= from && (p + 1) * PIECE <= end) drop(p); else forget(p);
}

/* A whole page comes to one of the places. page: its number in the pack, or -1: something else is going to be written there. 0: it is not one of them. */
int guest_lands(uint32_t to, int page)
{
    uint32_t p, k, base = to & (RAM_SIZE - 1), i;
    if (!n_slots || base < slots_at || (base - slots_at) % PAGE || (k = (base - slots_at) / PAGE) >= n_slots) return 0;
    for (p = base / PIECE; p * PIECE < base + PAGE; p++) {
        if (p * PIECE >= base && (p + 1) * PIECE <= base + PAGE) drop(p);
        else { /* shared with another place, or with the heap: as it is now, before this one changes. Bringing the last must not send
                * the first away: its words apart would be of the page that was here, and be added to the new one's */
            if (!place_of[p]) bring(p);
            if (kept == NONE) kept = p;
        }
    }
    kept = NONE;
    slot[k].is = 0;
    if (page >= 0) { pack_page_map((uint32_t)page, &slot[k].map); slot[k].is = (uint16_t)(page + 1); pack_landed((uint32_t)page); }
    for (p = base / PIECE; p * PIECE < base + PAGE; p++) if (place_of[p]) { /* those: the new page's part, over it */
        uint32_t a = p * PIECE > base ? p * PIECE : base, b = (p + 1) * PIECE < base + PAGE ? (p + 1) * PIECE : base + PAGE, *w = at_place(p) + a % PIECE / 4;
        if (page >= 0) pack_part(&slot[k].map, a - base, b - base, (uint8_t *)w); else memset(w, 0, b - a);
        for (i = 0; i < (b - a) / 4; i++) w[i] = turned(w[i]);
        written[p] = 1; used[place_of[p] - 1] = now;
        entry(p);
    }
    return 1;
}

/* For our page of options: the page of the pack, of those there, that has two words at `at` (its address, or 0); and whether the game has
 * something of its own in the piece at `a`. */
uint32_t guest_page_with(uint32_t at, uint32_t first, uint32_t second)
{
    static uint16_t looked[MOST_SLOTS];
    static uint8_t has[MOST_SLOTS];
    uint32_t k, base;
    for (k = 0; k < n_slots; k++) if (slot[k].is) {
        base = 0x80000000u + slots_at + k * PAGE;
        if (looked[k] != slot[k].is) { looked[k] = slot[k].is; has[k] = mem_r32(base + at) == first && mem_r32(base + at + 4) == second; }
        if (has[k]) return base;
    }
    return 0;
}
int guest_heap_at(uint32_t a)
{
    uint32_t p = (a & (RAM_SIZE - 1)) / PIECE;
    return place_of[p] && !(n_slots && p * PIECE >= slots_at && (p + 1) * PIECE <= slots_at + n_slots * PAGE);
}

int guest_program(uint32_t load, uint32_t size)
{
    uint32_t i, n;
    program = load & (RAM_SIZE - 1); program_end = program + size;
    program_at = dfs_rom_addr("game.exe") + 0x800;
    if (program >= PIECES_END || program_end > RAM_SIZE || (program & 3) || (size & 3)) return 1;
    n = program_end > PIECES_END ? program_end - PIECES_END : 0; /* what lies past the program's pieces is written once and for all */
    program_end -= n;
    for (i = 0; i < n; i += 4) ram_w32(ram + PIECES_END + i, __builtin_bswap32(io_read(program_at + program_end - program + i)));
    return 0;
}

int pieces_open(void)
{
    uint32_t i;
    if (!(places = memalign(PIECE * 2, PLACES * PIECE)) || !(chunks = malloc(CHUNKS * sizeof *chunks))) fatal("no memory for the game's");
    for (i = 0; i < ALL; i++) guest_lo[i] = 1;
    for (i = 0; i < CHUNKS; i++) chunks[i].next = (uint16_t)(i + 1 < CHUNKS ? i + 2 : 0);
    chunk_free = 1;
    return 0;
}

/* A snapshot has the pages in memory as they were. The pack says the same but for what the game had written, so only that has to be
 * written (snapshot.c, which compares): first the places take the pages that the game's own table says (n_page_slots.c). */
#ifdef R64_EUR
enum { TABLE = 0x80061190u };
#elif defined R64_JPN
enum { TABLE = 0x80061430u };
#else
enum { TABLE = 0x80061030u };
#endif
enum { FIRST_SECTOR = TABLE + 0x20, HERE = 0x14 };
void guest_from_snapshot(void)
{
    uint32_t n = mem_r32(TABLE + 0x28), at = mem_r32(TABLE + 0x2C), i;
    if (!n || n > MOST_SLOTS || at % 4 || at >> 24 != 0x80) return;
    guest_slots(at, n);
    for (i = 0; i < n; i++) if (mem_r16(TABLE + i * 0x2C + 0x30) == HERE) guest_lands(at + i * PAGE, pack_page_of(mem_r32(FIRST_SECTOR) + (mem_r32(TABLE + i * 0x2C + 0x40) >> 1) * 32));
}
int guest_skips(uint32_t a) /* that word of the snapshot is of no page, or of what is never in memory */
{
    uint32_t k = (a - slots_at) / PAGE;
    return n_slots && a >= slots_at && k < n_slots && (!slot[k].is || (slot[k].map.only_head && a - slots_at - k * PAGE >= 2048));
}

#ifdef COUNT_REFILLS
void guest_refills_say(void) /* since the last time: by kind, and the pairs that came most */
{
    uint32_t i, k, best, all = 0, kind[3] = { 0 }, *n = guest_lo + ALL;
    for (i = 0; i < ALL; i += 2) { all += n[i]; kind[i < LOW ? 0 : of_pages(i) ? 1 : 2] += n[i]; }
    debugf("  entries fetched: %lu; the program's %lu, the level pages' %lu, the rest %lu; most:", all, kind[0], kind[1], kind[2]);
    for (k = 0; k < 24; k++) {
        for (best = i = 0; i < ALL; i += 2) if (n[i] > n[best]) best = i;
        debugf(" %03lX:%lu", best, n[best]); n[best] = 0;
    }
    debugf("\n");
    memset(n, 0, ALL * 4);
}
#endif

uint32_t guest_physical(const void *place) { fatal("%p has no fixed place", place); return 0; }
#endif
