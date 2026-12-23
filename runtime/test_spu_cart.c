/* Checks spu_cart.c without a disc: a cartridge of made-up recordings, uploads of them on top of one another in any
 * order, and next to it the chip's memory as it would have been. Whatever a voice could read must be the same. Built
 * with SOUND_CART (Makefile, test). */
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

enum { BLOCKS = 0x8000, N = 60 };
static uint8_t chip[BLOCKS * 16], cartridge[N * 200 * 16 + SPU_LINE], up[0x1000 * 16];
static struct { uint32_t first, n; uint64_t sum; } rec[N];
Cpu cpu;
int snap_loading;

void fatal(const char *fmt, ...) { printf("FATAL: %s\n", fmt); exit(1); }
void snap_bytes(void *p, size_t n) { memcpy(p, chip, n); }
uint32_t mem_r32_slow(uint32_t a) { (void)a; abort(); }
uint8_t ram[RAM_SIZE];

int pack_sound(uint32_t i, uint64_t *sum, uint32_t *first, uint32_t *n) { if (i >= N) return 0; *sum = rec[i].sum; *first = rec[i].first; *n = rec[i].n; return 1; }
void pack_sound_bytes(uint32_t at, uint8_t *out, uint32_t n) { memcpy(out, cartridge + at, n); }
int pack_find(uint64_t sum, uint32_t n, uint32_t *first)
{
    int i;
    for (i = 0; i < N; i++) if (rec[i].sum == sum && rec[i].n == n) { *first = rec[i].first; return 1; }
    return 0;
}

static uint32_t below(uint32_t n) { return ((uint32_t)rand() >> 4) % n; }

static void read_through(const char *when) /* every block of the chip, as a voice would get to it */
{
    uint32_t b, k;
    CartRun r;
    for (b = 0; b < BLOCKS; b = r.last / 16 + 1) {
        spu_list_no++; spu_mixed_no = spu_list_no - 1;
        rec_enter(b, &r, 1);
        if (r.first != b * 16 || r.last < r.first) fatal("a run that goes nowhere");
        for (k = b; k <= r.last / 16; k++) {
            const uint8_t *is = spu_room + r.place + (k - b) * 16, *should = chip + k * 16;
            uint8_t one[16];
            rec_block(k, one);
            if (memcmp(is, should, 16) || memcmp(one, should, 16)) { printf("%s: block %X is not what was uploaded\n", when, (unsigned)k); exit(1); }
            if ((k == r.last / 16 ? r.flags & 1 : 0) != (should[1] & 1)) { printf("%s: block %X, wrong end\n", when, (unsigned)k); exit(1); }
            if ((should[1] & 1) && (r.flags & 2) != (should[1] & 2)) { printf("%s: block %X, wrong way back\n", when, (unsigned)k); exit(1); }
            if ((k == b && r.mark) != !!(should[1] & 4)) { printf("%s: block %X, wrong loop point\n", when, (unsigned)k); exit(1); }
        }
    }
}

int main(void)
{
    uint32_t i, k, at = 0, turn;
    for (i = 0; i < N; i++) {
        uint64_t h = 0xCBF29CE484222325ull;
        rec[i].first = at; rec[i].n = 1 + below(i % 5 ? 199 : 9);
        for (k = 0; k < rec[i].n; k++) {
            uint8_t *b = cartridge + (at + k) * 16;
            uint32_t j;
            for (j = 0; j < 16; j++) b[j] = (uint8_t)(1 + below(255));
            b[1] = (uint8_t)(k + 1 == rec[i].n ? 1 | below(2) * 2 : 0);
        }
        if (i % 2) cartridge[(at + below(rec[i].n)) * 16 + 1] |= 4;
        for (k = 0; k < rec[i].n * 4; k++) h = (h ^ le_r32(cartridge + at * 16 + k * 4)) * 0x100000001B3ull;
        rec[i].sum = h ^ h >> 32;
        at += rec[i].n;
    }
    rec_init();
    read_through("empty");
    for (turn = 0; turn < 300; turn++) {
        uint32_t n = 0, to;
        while (n < 0x400) { /* recordings, with silence here and there */
            i = below(N);
            memcpy(up + n * 16, cartridge + rec[i].first * 16, rec[i].n * 16); n += rec[i].n;
            k = below(3) * below(20); memset(up + n * 16, 0, k * 16); n += k;
        }
        to = below(12) * 0xA00 + below(3) * 0x111; /* a few places, as the game does: there is room for 640 pieces */
        memcpy(chip + to * 16, up, n * 16);
        if (turn & 1) rec_upload(to, 0, up, n);
        else { memcpy(ram + 0x1000, up, n * 16); rec_upload(to, 0x80001000u, 0, n); }
        if (turn == 100) for (k = 0; k < 8; k++) { chip[0x1000 + k * 2] = chip[0x1001 + k * 2] = 7; rec_poke(0x1000 + k * 2, 0x0707); }
        read_through("after an upload");
    }
    if (spu_crowded) fatal("no room for a line");
    snap_loading = 1;
    rec_snap(); /* the same, found again with nothing but the chip's memory to go by */
    for (i = k = 0; i < BLOCKS; i++) { uint8_t b[16]; rec_block(i, b); k += memcmp(b, chip + i * 16, 16) != 0; }
    if (k * 16 > spu_unheard) fatal("a snapshot: blocks that are neither right nor counted as lost");
    printf("sound from the cartridge checks passed (300 uploads; from a snapshot, %lu of %d bytes not found)\n", spu_unheard, BLOCKS * 16);
    return 0;
}
