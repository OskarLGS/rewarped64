/* An experiment of the trace program (docs/14, "The experiment that decides"): the game believes that its 20 or 21 places
 * for level pages are there, 64 KB each, and only a pool of pieces of 4 KB is.
 *
 *   R64_POOL=<KB>[,<ahead>[,<spoil>]]   with R64_CD=direct and a raw disc image, on Linux
 *   R64_POOL_LOG=<file>                 a line for each frame (tools/pool.py adds it up)
 *   R64_POOL_TOUCHES=<file>             a line for each piece brought: the frame, the sector and the byte in it that was asked for (tools/seen.py)
 *   R64_POOL_OPENS=<file>               a line for each piece's first touch in each frame, there or not: the frame, the piece, which words of the disc its first and last are, whether to write (tools/poolsim.py)
 *   R64_POOL_SLOTS=800611B8             where the game keeps its list of places: this, on the European disc; 80061458, on the Japanese
 *
 * A piece that is not in the pool has no permissions and is full of rubbish. The game's first touch ends in a signal; then
 * the piece longest without use is taken away, and the wanted one is made again: what the disc says, and over it the words
 * the game had written there, which were put apart when it was taken away. A page that is read from the disc is not
 * written to memory at all: we note which sectors are there, and the pieces come when they are touched.
 *
 * R64_EVEN=1, with or without a pool, makes the pages start at a multiple of 4 KB (n_level_entered.c), so that a piece of memory
 * is a piece of the page. ahead: 0 brings one piece; 1 also its neighbour, which would come out of the same compressed block of 8 KB; 2 also, once
 * a frame, the block after the last one that was missing. spoil: 1 forgets the words written, 2 one word in every hundred:
 * then the game must end in another state, or this measures nothing.
 *
 * The pages of textures and sound are apart: on the N64 what they hold is never in this memory (r64.h, NO_TEXELS and
 * NO_SAMPLES), so only their first piece uses the pool. The others are opened for one frame and counted apart. */
#if defined __linux__ && defined __x86_64__
#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <ucontext.h>
#include <unistd.h>
#include "r64.h"
#include "trace_pool.h"

enum { PIECE = 4096, WORDS = PIECE / 4, ALL = RAM_SIZE / PIECE, RUBBISH = 0xDB };
static uint32_t SLOTS = 0x80061058u;
static const uint8_t *disc;
static size_t disc_long;
static uint32_t word_of[RAM_SIZE / 4]; /* what the disc put in each word of memory last: which word of its data plus one, 0 nothing. (The pages do not start at a multiple of 4 KB, unless R64_EVEN) */
static uint32_t base, first, end; /* where the pages' places start; and the pieces that are wholly theirs. The same: no pool */
static uint32_t limit, ahead, spoil;
static struct Piece {
    uint8_t in, apart, dirty, open; /* in the pool; opened for this frame only; written since it came; touched in this frame */
    uint32_t n, inside;             /* words written by the game, put apart; of those, addresses in the same page */
    uint32_t bits[WORDS / 32], word[WORDS];
    uint64_t used;
} piece[ALL];
static uint64_t now;
static uint32_t in_pool, last_missing;
static FILE *out, *touches, *opens;
static struct { uint32_t brought, blocks, changed, apart, touched, sectors, early; } f; /* this frame */
static uint64_t brought, taken, taken_changed, words_back;
static uint32_t most_kept, most_live;

static uint32_t page_at(uint32_t a) { return 0x80000000u + base + (a - base) / 0x10000 * 0x10000; } /* the start of the page that has that place */

static uint32_t disc_word(uint32_t p, uint32_t i) /* what the disc says is in that word of the piece */
{
    uint32_t w = word_of[p * WORDS + i];
    return w-- ? le_r32(disc + (size_t)(w / 512) * 2352 + 24 + w % 512 * 4) : 0;
}

/* How many compressed blocks of 8 KB of the page it touches: two for some, if the pages do not start at a multiple of 4 KB. */
static uint32_t blocks(uint32_t p) { return 1 + ((p * PIECE - base) % 0x2000 > PIECE); }

static void give(uint32_t p, int how) { if (mprotect(ram + p * PIECE, PIECE, how)) { perror("mprotect"); abort(); } }

/* What is kept of a piece: a list of places and words, or a map of bits and the words, the shorter. */
static uint32_t room(const struct Piece *q) { return !q->n ? 0 : 6 * q->n < WORDS / 8 + 4 * q->n ? 4 + 6 * q->n : 4 + WORDS / 8 + 4 * q->n; }

static void take(uint32_t p) /* away */
{
    struct Piece *q = piece + p;
    const uint32_t *is = (const uint32_t *)(ram + p * PIECE);
    uint32_t i, page = page_at(p * PIECE);
    give(p, PROT_READ | PROT_WRITE);
    if (q->dirty) {
        q->n = q->inside = 0;
        memset(q->bits, 0, sizeof q->bits);
        for (i = 0; i < WORDS; i++) if (is[i] != disc_word(p, i)) {
            q->bits[i / 32] |= 1u << i % 32; q->word[i] = is[i];
            q->n++; q->inside += is[i] - page < 0x10000;
        }
        if (!q->apart) f.changed += blocks(p), taken_changed++;
    }
    if (!q->apart) in_pool--, taken++;
    memset(ram + p * PIECE, RUBBISH, PIECE);
    give(p, PROT_NONE);
    q->in = q->apart = q->dirty = q->open = 0;
}

static void fill(uint32_t p)
{
    struct Piece *q = piece + p;
    uint32_t i, *to = (uint32_t *)(ram + p * PIECE);
    static uint32_t every;
    give(p, PROT_READ | PROT_WRITE);
    for (i = 0; i < WORDS; i++) to[i] = disc_word(p, i);
    if (q->n && spoil != 1) for (i = 0; i < WORDS; i++) if (q->bits[i / 32] >> i % 32 & 1) { if (spoil == 2 && ++every % 100 == 0) continue; to[i] = q->word[i]; words_back++; }
    q->in = 1; q->dirty = 0;
}

static int in_cartridge(uint32_t p) /* a piece wholly of a page of textures or sound, and not its first */
{
    uint32_t at = page_at(p * PIECE) & (RAM_SIZE - 1), h;
    if (p * PIECE < at + 2048 || !word_of[at / 4] || !word_of[at / 4 + 1]) return 0;
    h = disc_word(at / PIECE, at % PIECE / 4);
    return (h & 0xFFFF) == 0x1234 && (h >> 16 == 1 || (h >> 16 >= 3 && h >> 16 <= 5));
}

static void bring(uint32_t p, uint64_t used)
{
    while (in_pool >= limit) { /* the one longest unused */
        uint32_t i, old = 0;
        for (i = first; i < end; i++) if (piece[i].in && !piece[i].apart && (!old || piece[i].used < piece[old].used)) old = i;
        take(old);
    }
    fill(p);
    piece[p].used = used;
    in_pool++; f.brought++; brought++;
}

static void also(uint32_t p, uint64_t used) /* one nobody has asked for yet */
{
    if (p < first || p >= end || piece[p].in || in_cartridge(p)) return;
    bring(p, used); f.early++;
    give(p, PROT_NONE); /* so that its first touch is seen */
}

static void touch(int sig, siginfo_t *info, void *context)
{
    uint32_t p = (uint32_t)((uint8_t *)info->si_addr - ram) / PIECE;
    int write = ((ucontext_t *)context)->uc_mcontext.gregs[REG_ERR] >> 1 & 1;
    struct Piece *q = piece + p;
    if ((uint8_t *)info->si_addr < ram || p < first || p >= end) { signal(sig, SIG_DFL); return; } /* a real mistake: again, and this time it ends */
    now++;
    if (!q->in) {
        if (in_cartridge(p)) { fill(p); q->apart = 1; f.apart++; }
        else {
            uint32_t w = word_of[(uint32_t)((uint8_t *)info->si_addr - ram) / 4];
            if (touches && w) fprintf(touches, "touch %lu %u %u\n", hw_frames, (unsigned)((w - 1) / 512), (unsigned)((w - 1) % 512 * 4));
            bring(p, now); f.blocks += blocks(p); last_missing = p;
            if (ahead) also((p * PIECE - base) % 0x2000 < PIECE ? p + 1 : p - 1, now - 1);
        }
    }
    if (opens && (!q->open || (write && !q->dirty)) && !q->apart) fprintf(opens, "%lu %u %u %u %d\n", hw_frames, (unsigned)p, (unsigned)word_of[p * WORDS], (unsigned)word_of[p * WORDS + WORDS - 1], write);
    if (!q->open) { q->open = 1; f.touched += !q->apart; }
    q->used = now;
    q->dirty |= (uint8_t)write;
    give(p, q->dirty ? PROT_READ | PROT_WRITE : PROT_READ);
}

/* The CD library's way into memory (n_cd.c): 1, it is done. */
static int landed(uint32_t to, uint32_t lba, uint32_t size)
{
    uint32_t at = to & (RAM_SIZE - 1), end_at = at + size, p, i, k;
    static const uint8_t *data;
    if (size != 2048 || at % 4 || end_at > RAM_SIZE) return 0;
    if ((size_t)(lba + 1) * 2352 > disc_long) fatal("the pool: a sector that the image does not have");
    data = disc + (size_t)lba * 2352 + 24;
    for (; at < end_at; at = k) {
        p = at / PIECE; k = (p + 1) * PIECE < end_at ? (p + 1) * PIECE : end_at;
        if (p >= first && p < end && piece[p].in) { i = f.changed; taken_changed -= piece[p].dirty && !piece[p].apart; take(p); f.changed = i; } /* (nobody needs what it was) */
        for (i = at / 4; i < k / 4; i++) {
            word_of[i] = lba * 512 + (i - (end_at - 2048) / 4) + 1;
            if (p < first || p >= end) memcpy(ram + i * 4, data + (i * 4 - (end_at - 2048)), 4);
            else if (piece[p].bits[i % WORDS / 32] >> i % 32 & 1) {
                piece[p].bits[i % WORDS / 32] &= ~(1u << i % 32); piece[p].n--;
                piece[p].inside -= piece[p].word[i % WORDS] - page_at(p * PIECE) < 0x10000;
            }
        }
    }
    if (end_at / PIECE > first && end_at / PIECE <= end) f.sectors++;
    return 1;
}

void pool_whole(void)
{
    uint32_t p;
    for (p = first; p < end; p++) { if (!piece[p].in) { fill(p); piece[p].in = 0; } give(p, PROT_READ | PROT_WRITE); }
}

void pool_go_on(void)
{
    uint32_t p;
    for (p = first; p < end; p++) { if (!piece[p].in) memset(ram + p * PIECE, RUBBISH, PIECE); piece[p].open = 0; give(p, PROT_NONE); }
}

void pool_step(void)
{
    uint32_t from = mem_r32(SLOTS + 4), n = mem_r32(SLOTS), p, i, kept = 0, live = 0, inside = 0, held = 0;
    if (n > 32 || !n || from % 4 || from >> 24 != 0x80) n = from = 0;
    from &= RAM_SIZE - 1;
    if (from != base || (from + n * 0x10000) / PIECE != end) { /* the game laid out its memory */
        pool_whole();
        memset(piece, 0, sizeof piece);
        base = from; first = (from + PIECE - 1) / PIECE; end = (from + n * 0x10000) / PIECE; in_pool = end - first;
        for (p = first; p < end; p++) { piece[p].in = piece[p].dirty = 1; piece[p].used = 0; }
        for (p = first; p < end; p++) if (in_pool > limit || in_cartridge(p)) take(p);
        printf("pool: frame %lu, %u places for pages at %08X, %u KB of pieces\n", hw_frames, (unsigned)n, 0x80000000u + base, (unsigned)limit * 4);
    }
    if (first == end) return;
    if (ahead > 1 && f.blocks) { /* once a frame, the block after the last one missed, in the same page */
        uint32_t next = last_missing + ((last_missing * PIECE - base) % 0x2000 < PIECE ? 2 : 1);
        if (next + 1 < end && page_at(next * PIECE) == page_at(last_missing * PIECE) && !piece[next].in && !in_cartridge(next)) { also(next, now); also(next + 1, now); }
    }
    for (p = first; p < end; p++) {
        uint32_t slot = SLOTS + 8 + (p * PIECE - base) / 0x10000 * 0x2C - 4;
        int used = mem_r16(slot + 4) != 1;
        if (piece[p].apart) take(p);
        if (piece[p].in) continue; /* its writes are in it */
        i = room(piece + p);
        kept += i; if (used) live += i, inside += 4 * piece[p].inside;
    }
    for (i = 0; i < n; i++) held += mem_r16(SLOTS + 8 + i * 0x2C) != 1;
    if (kept > most_kept) most_kept = kept;
    if (live > most_live) most_live = live;
    if (out) fprintf(out, "%lu %X %u %u %u %u %u %u %u %u %u %u %u\n", hw_frames, (unsigned)mem_r32(0x80060ABCu), (unsigned)f.brought, (unsigned)f.blocks, (unsigned)f.changed,
                     (unsigned)f.apart, (unsigned)f.touched, (unsigned)f.sectors, (unsigned)f.early, (unsigned)kept, (unsigned)live, (unsigned)inside, (unsigned)held);
    memset(&f, 0, sizeof f);
    for (p = first; p < end; p++) piece[p].open = 0;
    mprotect(ram + first * PIECE, (end - first) * PIECE, PROT_NONE);
}

void pool_open(const char *asked, const char *image)
{
    struct sigaction a = { 0 };
    struct stat s;
    int d = open(image, O_RDONLY);
    if (sscanf(asked, "%u,%u,%u", &limit, &ahead, &spoil) < 1 || (limit /= 4) < 8) fatal("R64_POOL=<KB>[,<ahead>[,<spoil>]]");
    if (!cd_direct) fatal("the pool wants R64_CD=direct");
    if (d < 0 || fstat(d, &s) || s.st_size % 2352) fatal("the pool wants a raw disc image");
    disc_long = (size_t)s.st_size;
    disc = mmap(0, disc_long, PROT_READ, MAP_PRIVATE, d, 0);
    if (disc == MAP_FAILED) fatal("cannot map %s", image);
    a.sa_sigaction = touch; a.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigaction(SIGSEGV, &a, 0);
    cd_landing = landed;
    if (getenv("R64_POOL_SLOTS")) SLOTS = (uint32_t)strtoul(getenv("R64_POOL_SLOTS"), 0, 16);
    if (getenv("R64_POOL_TOUCHES") && !(touches = fopen(getenv("R64_POOL_TOUCHES"), "w"))) fatal("cannot write the pool's touches");
    if (getenv("R64_POOL_OPENS") && !(opens = fopen(getenv("R64_POOL_OPENS"), "w"))) fatal("cannot write what the pool opens");
    if (getenv("R64_POOL_LOG") && !(out = fopen(getenv("R64_POOL_LOG"), "w"))) fatal("cannot write the pool's log");
}

void pool_report(void)
{
    printf("pool: %llu pieces brought, %llu taken away (%llu of them written since they came), %llu words of the game's put back; kept apart at most %u bytes, %u in pages in use\n",
           (unsigned long long)brought, (unsigned long long)taken, (unsigned long long)taken_changed, (unsigned long long)words_back, (unsigned)most_kept, (unsigned)most_live);
    if (out) fclose(out);
    if (touches) fclose(touches);
    if (opens) fclose(opens);
    pool_whole(); first = end = 0; cd_landing = 0;
}
#else
#include "r64.h"
#include "trace_pool.h"
void pool_open(const char *asked, const char *image) { (void)asked; (void)image; fatal("R64_POOL is for Linux"); }
void pool_step(void) { }
void pool_whole(void) { }
void pool_go_on(void) { }
void pool_report(void) { }
#endif
