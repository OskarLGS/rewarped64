/* The page compression of the first game, made again to the byte (docs/12). Its disc has some level pages
 * compressed, and the game undoes them itself. A packed disc keeps their contents once, like those of any
 * other page, so what the game expects to read has to be put together again when it asks.
 *
 * A stream of literals (a count up to 127, then the bytes) and copies (two bytes: 1, 12 bits of distance,
 * 3 of length: 3 to 9 bytes, or 64). Nothing written says how the original program chose among equal
 * copies; every page of the disc comes out right with this: the places of the last 4,095 bytes in a binary
 * tree, ordered by the 64 bytes that follow each; the first longest found on the way down is the copy (any
 * length from 9 to 63 counts as 9); a place whose 64 bytes are all equal takes the old one's node; and a
 * place that leaves the window is replaced by the one that follows it in order. */
#include "r64.h"
#ifdef R64_OLD_PAGES
#include <stdlib.h>
#include <string.h>

enum { WINDOW = 4096, LOOK = 64, ROOT = WINDOW + 1 }; /* node of a place: its last 12 bits + 1; 0: nobody */
typedef struct { uint16_t up, less, more; } Node;
static Node *tree;
static uint32_t *place_of;
static const uint8_t *text;
static uint32_t text_end, copy_from;

static void put_instead(uint32_t old, uint32_t new)
{
    Node *up = &tree[tree[old].up];
    if (new) tree[new].up = tree[old].up;
    if (up->more == old) up->more = (uint16_t)new; else up->less = (uint16_t)new;
}
static void take_over(uint32_t old, uint32_t new) /* with the old one's children */
{
    put_instead(old, new);
    tree[new] = tree[old];
    if (tree[new].less) tree[tree[new].less].up = (uint16_t)new;
    if (tree[new].more) tree[tree[new].more].up = (uint16_t)new;
    tree[old].up = 0;
}
static void forget(uint32_t n)
{
    if (!tree[n].up) return;
    if (!tree[n].more || !tree[n].less) { put_instead(n, tree[n].more ? tree[n].more : tree[n].less); tree[n].up = 0; return; }
    {
        uint32_t next = tree[n].more;
        while (tree[next].less) next = tree[next].less;
        forget(next);
        take_over(n, next);
    }
}
/* Puts a place in the tree and returns the length of the copy that would start there. */
static uint32_t remember(uint32_t at)
{
    uint32_t n = (at & (WINDOW - 1)) + 1, q = tree[ROOT].more, best = 0, limit = text_end - at < LOOK ? text_end - at : LOOK;
    place_of[n] = at;
    tree[n].less = tree[n].more = 0;
    if (!q) { tree[ROOT].more = (uint16_t)n; tree[n].up = ROOT; return 0; }
    for (;;) {
        const uint8_t *a = text + at, *b = text + place_of[q];
        uint32_t i = 0, len;
        uint16_t *way;
        while (i < limit && a[i] == b[i]) i++;
        len = i < LOOK && i > 9 ? 9 : i;
        if (len > best) {
            best = len; copy_from = place_of[q];
            if (len == LOOK) { take_over(q, n); return LOOK; }
        }
        way = i == limit || a[i] > b[i] ? &tree[q].more : &tree[q].less;
        if (!*way) { *way = (uint16_t)n; tree[n].up = (uint16_t)q; return best; }
        q = *way;
    }
}

/* The first n bytes of a page, compressed to out (n + n / 127 + 1 at most). Returns how many. The page is followed
 * by 64 zeros: the original program looked that far past its end too, and it shows in twelve pages. */
uint32_t pack_old_squeeze(const uint8_t *in, uint32_t n, uint8_t *out)
{
    uint32_t i = 0, o = 0, k, found;
    uint8_t *count = 0;
    if (!tree && (!(tree = malloc((ROOT + 1) * sizeof *tree)) || !(place_of = malloc((WINDOW + 1) * sizeof *place_of)))) fatal("no memory to compress a page");
    memset(tree, 0, (ROOT + 1) * sizeof *tree);
    text = in; text_end = 0x10000 + LOOK;
    found = remember(0);
    while (i < n) {
        uint32_t len = found < n - i ? found : n - i;
        if (len < LOOK && len > 9) len = 9;
        if (len < 3) {
            if (!count || *count == 127) { count = &out[o++]; *count = 0; }
            ++*count; out[o++] = in[i];
            len = 1;
        } else {
            uint32_t back = i - copy_from;
            out[o++] = (uint8_t)(0x80 | back >> 5);
            out[o++] = (uint8_t)(back << 3 | (len == LOOK ? 7 : len - 3));
            count = 0;
        }
        for (k = 0; k < len && ++i < n; k++) {
            if (i >= WINDOW) forget((i & (WINDOW - 1)) + 1);
            found = remember(i);
        }
    }
    return o;
}
#endif
