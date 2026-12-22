/* Checks of the graphics chip's short cuts against its long roads: whatever is drawn, and
 * whatever a platform with graphics hardware is told, must not depend on the road taken.
 *   - packets handed over whole (gpu_packet) against the same words one by one (gpu_gp0);
 *   - triangles of one colour, filled by rows, against the road that works every pixel out. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r64.h"

int hw_pal;
SNAP_NOTHING
void log_once(uint32_t key, const char *fmt, ...) { (void)key; (void)fmt; }

static uint32_t seed = 1;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }

static uint64_t told; /* everything the platform has been told, in one number */
static unsigned long n_told;
static void tell(uint32_t v) { told = (told ^ v) * 1099511628211ull; }
static void on_draw(const uint32_t *w, int n, int ox, int oy, int cx, int cy)
{
    int i;
    for (i = 0; i < n; i++) tell(w[i]);
    tell((uint32_t)n); tell((uint32_t)ox); tell((uint32_t)oy); tell((uint32_t)cx); tell((uint32_t)cy);
    n_told++;
}
static void on_written(int x, int y, int w, int h) { tell((uint32_t)x); tell((uint32_t)y); tell((uint32_t)w); tell((uint32_t)h); n_told++; }

static void restart(void) /* the chip as it was switched on, with something to see in its memory */
{
    static const uint32_t words[] = { 0x02204060, 0, 511u << 16 | 0x3FF, 0x02602010, 511u << 16, 1u << 16 | 0x3FF,
                                      0xE1000000, 0xE2000000, 0xE3000000, 0xE4000000 | 511 << 10 | 1023, 0xE5000000, 0xE6000000 };
    unsigned i;
    void (*draw)(const uint32_t *, int, int, int, int, int) = gpu_draw;
    gpu_draw = 0;
    gpu_gp1(0);
    for (i = 0; i < sizeof words / 4; i++) gpu_gp0(words[i]);
    gpu_draw = draw;
    told = 1469598103934665603ull;
}

static uint64_t picture(void)
{
    const uint16_t *v = gpu_vram();
    uint64_t h = told;
    int i;
    for (i = 0; i < GPU_VRAM_W * GPU_VRAM_H; i++) h = (h ^ v[i]) * 1099511628211ull;
    return h;
}

/* A stream of commands, good ones for the most part, cut into packets with no regard for where
 * commands begin: many are split, some are nonsense, some packets are empty. */
enum { WORDS = 3000, MAX_PACKET = 255 };
static uint32_t stream[WORDS];
static int n_words;

static uint32_t place(void) { return (rnd() % 300) << 16 | rnd() % 600; }
static void add(uint32_t w) { if (n_words < WORDS) stream[n_words++] = w; }

static void compose(void)
{
    static const uint8_t ops[] = { 0x20, 0x28, 0x22, 0x24, 0x2C, 0x2E, 0x30, 0x38, 0x34, 0x3C, 0x40, 0x50, 0x48, 0x58, 0x60, 0x64, 0x68, 0x74,
                                   0x02, 0x80, 0xA0, 0xC0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0x00, 0x01, 0x77, 0xFF };
    n_words = 0;
    while (n_words < WORDS) {
        uint32_t op = ops[rnd() % sizeof ops], k, n = 0;
        uint32_t color = op << 24 | (rnd() & 0xFFFFFF);
        if (rnd() % 60 == 0) { add(rnd()); continue; } /* not a command at all */
        if (op == 0xE3) { add(op << 24 | (rnd() % 400) << 10 | rnd() % 100); continue; }
        if (op == 0xE4) { add(op << 24 | (100 + rnd() % 400) << 10 | (100 + rnd() % 900)); continue; }
        if (op == 0xE5) { add(op << 24 | (rnd() % 100) << 11 | rnd() % 100); continue; }
        if (op == 0xE6) { add(op << 24 | (rnd() % 4 ? 0 : rnd() & 3)); continue; }
        add(color);
        if (op >= 0xE0 || op < 2) continue;
        if (op == 0x02) { add(place()); add((rnd() % 40) << 16 | rnd() % 90); continue; }
        if (op == 0x80) { add(place()); add(place()); add((1 + rnd() % 30) << 16 | (1 + rnd() % 30)); continue; }
        if (op == 0xA0) { uint32_t w = 1 + rnd() % 20, h = 1 + rnd() % 9; add(place()); add(h << 16 | w); for (k = 0; k < (w * h + 1) / 2; k++) add(rnd()); continue; }
        if (op == 0xC0) { add(place()); add(2u << 16 | 2); continue; }
        if (op >= 0x40 && op < 0x60) {
            n = (op & 8) ? 2 + rnd() % 5 : 2;
            for (k = 0; k < n; k++) { if (k && (op & 0x10)) add(rnd() & 0xFFFFFF); add(place()); }
            if (op & 8) add(0x55555555);
            continue;
        }
        if (op >= 0x60) { add(place()); if (op & 4) add(rnd()); if (!(op >> 3 & 3)) add((rnd() % 40) << 16 | rnd() % 40); continue; }
        n = (op & 8) ? 4 : 3;
        for (k = 0; k < n; k++) {
            if (k && (op & 0x10)) add(rnd() & 0xFFFFFF);
            add(place());
            if (op & 4) add(rnd());
        }
    }
}

static uint64_t play(uint32_t cuts, int whole)
{
    int at = 0, i;
    restart();
    seed = cuts; /* both roads cut the stream at the same places */
    while (at < n_words) {
        int n = rnd() % 5 ? (int)(rnd() % 14) : (int)(rnd() % (MAX_PACKET + 1));
        if (n > n_words - at) n = n_words - at;
        if (whole) gpu_packet(stream + at, n);
        else for (i = 0; i < n; i++) gpu_gp0(stream[at + i]);
        at += n;
    }
    return picture();
}

static void check(int ok, const char *what, uint32_t at)
{
    if (!ok) { printf("FAILED: %s (seed %08X)\n", what, (unsigned)at); exit(1); }
}

int main(void)
{
    int round, k;

    for (round = 0; round < 60; round++) {
        uint32_t s = seed;
        uint64_t a, b;
        gpu_draw = round & 1 ? on_draw : 0;       /* a platform with its own graphics hardware, or none */
        gpu_written = round & 1 ? on_written : 0;
        gpu_gp1(0x05000000u | (uint32_t)(round % 3) * 100 << 10); /* moves the line under which drawing is for a texture */
        compose();
        a = play(s | 1, 0);
        b = play(s | 1, 1);
        check(a == b, "a packet handed over whole does what its words do one by one", s);
        seed = s + 77;
        for (k = 0; k < 9; k++) rnd();
    }
    check(n_told > 10000, "and the platform was told things", 0);
    gpu_draw = 0; gpu_written = 0;

    /* One colour against almost one colour: a difference in the lowest bits, which no pixel shows,
     * sends the same triangle down the road that mixes the corners' colours at every pixel. */
    for (round = 0; round < 1500; round++) {
        static uint16_t filled[GPU_VRAM_W * GPU_VRAM_H];
        uint32_t s = seed, color = (rnd() & 0xF8F8F8), range = 1u << (2 + rnd() % 9), p[3], op = 0x30000000u | (rnd() & 1) << 25;
        uint32_t clip0 = (rnd() % 200) << 10 | rnd() % 300, clip1 = (200 + rnd() % 312) << 10 | (300 + rnd() % 724), mask = rnd() % 4 ? 0 : rnd() & 3, off = (rnd() & 0x3FFFFF) % 4 ? 0 : rnd() & 0x3FFFFF, mode = (rnd() & 3) << 5;
        int pass;
        for (k = 0; k < 3; k++) p[k] = (rnd() % range) << 16 | (rnd() % range);
        if (rnd() % 8 == 0) p[1] = p[0] + (rnd() % range);                                       /* a flat side */
        if (rnd() % 8 == 0) for (k = 0; k < 3; k++) p[k] = (p[k] - (range / 2 << 16 | range / 2)) & 0x07FF07FF; /* over the edges */
        for (pass = 0; pass < 3; pass++) {
            restart();
            gpu_gp0(0xE1000000 | mode); gpu_gp0(0xE6000000 | mask);
            gpu_gp0(0xE3000000 | clip0); gpu_gp0(0xE4000000 | clip1); gpu_gp0(0xE5000000 | off);
            if (pass == 2) { gpu_gp0((op & 0xEF000000u) | color); for (k = 0; k < 3; k++) gpu_gp0(p[k]); } /* as a command with one colour */
            else for (k = 0; k < 3; k++) { gpu_gp0(k ? color | (uint32_t)(pass && k == 1) : op | color); gpu_gp0(p[k]); }
            if (!pass) memcpy(filled, gpu_vram(), sizeof filled);
            else check(!memcmp(filled, gpu_vram(), sizeof filled), pass == 1 ? "a triangle filled by rows has the pixels of the long road" : "and so has one whose command has one colour", s);
        }
    }
    printf("graphics checks passed (%lu things told to the platform)\n", n_told);
    return 0;
}
