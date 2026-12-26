/* Checks of the sound chip's reverb: a click must come back as an echo, later and quieter,
 * and the echo must die away. This says the structure is sound, not that it matches a console. */
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

void spu_reverb(int in_l, int in_r, int *out_l, int *out_r);
Cpu cpu; /* the sound chip only touches the program's memory when asked to copy from it */
uint8_t ram[RAM_SIZE];
SNAP_NOTHING
uint32_t mem_r8_slow(uint32_t a) { (void)a; return 0; }
void mem_w8_slow(uint32_t a, uint32_t v) { (void)a; (void)v; }
uint8_t mem_dirty_on;
void mem_dirty_note(uint32_t a) { (void)a; }

static void check(int ok, const char *what)
{
    if (!ok) { printf("FAILED: %s\n", what); exit(1); }
}

/* A sample made by hand: `blocks` blocks of one steady positive level, looping for ever or ending. */
static void upload(uint32_t at, int blocks, int loop)
{
    int b, k;
    spu_write(0x1A6, at >> 3);
    for (b = 0; b < blocks; b++) {
        int last = b == blocks - 1;
        spu_write(0x1A8, (uint32_t)((last ? (loop ? 3 : 1) : 0) | (b == 0 ? 4 : 0)) << 8); /* shift 0, filter 0; flags */
        for (k = 0; k < 7; k++) spu_write(0x1A8, 0x7777);
    }
}

static void start(int v, uint32_t at, uint32_t pitch)
{
    uint32_t r = (uint32_t)v * 16;
    spu_write(r + 0, 0x3FFF); spu_write(r + 2, 0x3FFF); /* full volume, both sides */
    spu_write(r + 4, pitch);
    spu_write(r + 6, at >> 3);
    spu_write(r + 8, 0x000F); spu_write(r + 10, 0x0000); /* envelope: straight to full and stay */
    spu_write(0x188, 1u << v);
}

static int ticks_to_end(int v) /* how long until voice v reports the end of its sample */
{
    int n = 0;
    while (!(spu_read(0x19C) & (1u << v)) && n < 5000) { spu_out_n = 0; spu_tick(1); n++; }
    return n;
}

static int level_after(int ticks) /* left output after so many samples */
{
    spu_out_n = 0;
    while (ticks-- > 0) { spu_out_n = 0; spu_tick(1); }
    return spu_out[0];
}

/* The quick road against the slow one: three voices with different speeds, envelopes that
 * rise, fall and release, one voice that ends, taken in chunks like a frame's. */
static void played(int16_t *out, int slow)
{
    static const uint16_t wave[7] = { 0x1234, 0x9ABC, 0x0F71, 0xE2D4, 0x5A69, 0x8C3B, 0x47F0 };
    int b, k, n = 0, chunk;
    spu_write(0x1AA, 0); spu_write(0x184, 0); spu_write(0x186, 0);
    spu_write(0x180, 0x3000); spu_write(0x182, 0x2800);
    spu_write(0x1A6, 0x3000 >> 3);
    for (b = 0; b < 12; b++) { /* a sample that moves: shift 3, each of the filters in turn, looping */
        spu_write(0x1A8, (uint32_t)(b == 11 ? 3 : 0) << 8 | (uint32_t)(b == 0 ? 4 : 0) << 8 | (uint32_t)(b % 5) << 4 | 3);
        for (k = 0; k < 7; k++) spu_write(0x1A8, wave[(k + b) % 7]);
    }
    for (k = 0; k < 3; k++) {
        static const uint16_t pitch[3] = { 0x1000, 0x0A31, 0x2F03 }, lo[3] = { 0x000F, 0x8F1F, 0x2A85 }, hi[3] = { 0x0000, 0x1FC6, 0x9F4B };
        uint32_t r = (uint32_t)k * 16;
        spu_write(r + 0, 0x3FFF - (uint32_t)k * 0x700); spu_write(r + 2, 0x1000 + (uint32_t)k * 0x900);
        spu_write(r + 4, pitch[k]);
        spu_write(r + 6, (k == 2 ? 0x2000 : 0x3000) >> 3); /* the third one plays the sample that ends */
        spu_write(r + 8, lo[k]); spu_write(r + 10, hi[k]);
    }
    spu_slow = slow;
    spu_write(0x188, 7);
    for (chunk = 0; chunk < 12; chunk++) {
        if (chunk == 6) spu_write(0x18C, 2); /* let one go */
        spu_out_n = 0;
        spu_tick(735);
        memcpy(out + n, spu_out, (size_t)spu_out_n * 2);
        n += spu_out_n;
    }
    spu_slow = 0;
    spu_write(0x18C, 7);
    spu_out_n = 0;
    spu_tick(3000);
    check(n == 12 * 735 * (spu_half ? 1 : 2), "every sample asked for is made");
}

/* The same comparison with everything drawn by lot: speeds, volumes of either sign, envelopes of every
 * kind and rate, voices started and let go at any moment, calls of any length. What the program can
 * read back (levels, voices ended) must agree as well. One run per road, from the same starting point. */
static uint32_t dice;
static uint32_t roll(uint32_t sides) { dice = dice * 1664525u + 1013904223u; return (dice >> 8) % sides; }

enum { QUICK, SLOW, LIST };
#ifndef RUNS
#define RUNS 300
#endif
static SoundList sheet;
#ifndef MIX /* the N64's test puts its second processor here */
#include "spu_list.h"
#define MIX spu_list_mix
#endif

static void take(int16_t *out, int *n, int how) /* what was made so far */
{
    if (how == LIST) { spu_settle(); MIX(&sheet, spu_list_n, spu_out); spu_list_start(&sheet); }
    memcpy(out + *n, spu_out, (size_t)spu_out_n * 2);
    *n += spu_out_n;
    spu_out_n = 0;
}

static uint32_t lot(int16_t *out, int *n, int how, uint32_t seed)
{
    uint32_t seen = 0;
    int turn, k, left, bite;
    dice = seed;
    spu_init();
    spu_slow = how == SLOW;
    if (how == LIST) spu_list_start(&sheet);
    spu_out_n = 0;
    *n = 0;
    for (turn = 0; turn < 150; turn++) {
        uint32_t v = roll(24) * 16;
        spu_write(v + 0, roll(0x8000)); spu_write(v + 2, roll(4) ? roll(0x8000) : 0);
        spu_write(v + 4, roll(5) ? roll(0x3000) : roll(0x10000));
        spu_write(v + 6, (roll(4) ? 0x3000 : 0x2000) >> 3);
        spu_write(v + 8, roll(0x10000) & (roll(2) ? 0xFFFF : 0x83FF)); /* half of them with the quickest of attacks */
        spu_write(v + 10, roll(2) ? roll(0x10000) : roll(0x10000) & 0xFFDF);
        if (roll(3)) spu_write(v < 256 ? 0x188 : 0x18A, 1u << (v / 16 % 16));
        v = roll(24);
        if (!roll(3)) spu_write(v < 16 ? 0x18C : 0x18E, 1u << v % 16);
        bite = roll(4) ? 13 : 200; /* mostly in small bites: voices as wild as these fill a list quickly; a long one fills more than 64 of the mixer's sums */
        for (left = roll(2) ? 1 + (int)roll(12) : 1 + (int)roll(735); left > 0; left -= bite) {
            spu_tick(left < bite ? left : bite);
            if (how == LIST && (bite > 13 || left / bite % 2)) spu_settle(); /* owed for at most two small bites: wild voices would not fit in one list */
            if (spu_list_n > LIST_STRETCHES / 3 || spu_out_n > spu_out_max / 4) take(out, n, how);
        }
        for (k = 0; k < 24; k++) seen = seen * 31 + spu_read((uint32_t)k * 16 + 0xC);
        seen = seen * 31 + (spu_read(0x19C) | spu_read(0x19E) << 16);
    }
    take(out, n, how);
    spu_slow = 0;
    spu_list_start(0);
    spu_write(0x18C, 0xFFFF); spu_write(0x18E, 0xFF);
    return seen;
}

static void lots(void)
{
    static int16_t slow[150 * 735 * 2], quick[150 * 735 * 2];
    uint32_t seed;
    int i, a, b;
    for (seed = 1; seed <= RUNS; seed++) {
        uint32_t same;
        lot(quick, &b, QUICK, seed); /* once for nothing: both roads then start from what a run leaves behind */
        same = lot(slow, &a, SLOW, seed);
        check(lot(quick, &b, QUICK, seed) == same, "whatever the voices do, the program reads the same from both roads");
        check(a == b && !memcmp(slow, quick, (size_t)a * 2), "and both give the same samples");
        spu_half = 1;
        lot(quick, &b, QUICK, seed);
        spu_half = 0;
        for (a /= 2, i = 0; i < b / 2 && !memcmp(quick + i * 2, slow + i * 4, 4); i++) {}
        if (i < b / 2) for (i = 0; i < b / 2 && !memcmp(quick + i * 2, slow + i * 4 + 2, 4); i++) {}
        check(i == b / 2 && abs(i * 2 - a) <= 1, "also at half the rate");
        a = b;
        memcpy(slow, quick, (size_t)b * 2);
        spu_half = 1;
        check(lot(quick, &b, LIST, seed) == same, "nor does it change what the program reads when the mixing is written down in a list");
        spu_half = 0;
        check(spu_list_lost == 0, "everything fits in the list");
        for (i = 0; i < a && quick[i] == slow[i]; i++) {}
        if (i < a) printf("run %u, sample %d: %d against %d\n", (unsigned)seed, i / 2, quick[i], slow[i]);
        check(a == b && i == a, "and the list gives the same samples");
    }
    printf("chance checks passed (%d runs)\n", RUNS);
}

static void roads(void)
{
    static int16_t slow[12 * 735 * 2], quick[12 * 735 * 2];
    int i, b, loud = 0;
    extern unsigned long spu_quick_n;
    unsigned long before;
    upload(0x2000, 10, 0);
    played(quick, 0);            /* once to leave the voices as a run leaves them */
    played(slow, 1);
    before = spu_quick_n;
    played(quick, 0);
    check(spu_quick_n - before >= 12 * 735, "the quick road was taken");
    for (i = 0; i < 12 * 735 * 2; i++) {
        if (slow[i] != quick[i]) { printf("sample %d: %d against %d\n", i / 2, slow[i], quick[i]); check(0, "the quick road gives the slow road's samples"); }
        if (abs(slow[i]) > 2000) loud++;
    }
    check(loud > 2000, "and they are not silence");
    spu_half = 1; /* half the samples: every second one of the same, whichever it starts with */
    played(quick, 0);
    spu_half = 0;
    for (b = 0; b < 2; b++) {
        for (i = 0; i < 12 * 735 && quick[i] == slow[(i / 2 * 2 + b) * 2 + i % 2]; i++) {}
        if (i == 12 * 735) break;
    }
    check(b < 2, "at half the rate the samples are every second one of the full rate's");
    printf("quick road checks passed (%d loud values of %d)\n", loud, 12 * 735 * 2);
}

static void extras(void)
{
    int plain, bent, i, a, b, c, lo = 0, hi = 0, changes = 0, prev = 0;

    spu_init();
    spu_write(0x1AA, 0x3C00); spu_write(0x184, 0); spu_write(0x186, 0); /* no reverb here; the fastest noise, a new value every sample */
    spu_write(0x180, 0x3FFF); spu_write(0x182, 0x3FFF);
    upload(0x1000, 1, 1);   /* a steady tone that never ends */
    upload(0x2000, 10, 0);  /* 280 samples, then the end */

    /* pitch modulation: a loud voice 0 makes voice 1 run nearly twice as fast */
    start(1, 0x2000, 0x1000);
    plain = ticks_to_end(1);
    start(0, 0x1000, 0x1000);
    level_after(50);
    spu_write(0x190, 2);
    start(1, 0x2000, 0x1000);
    bent = ticks_to_end(1);
    spu_write(0x190, 0);
    check(plain >= 278 && plain <= 282, "a 280-sample voice ends after 280 samples");
    check(bent >= 140 && bent <= 165, "pitch modulation by a loud voice nearly doubles the speed");

    /* volume sweep: voice 0's left volume glides up from silence, the right one stays put */
    spu_write(0, 0);
    level_after(10);
    spu_write(0, 0x8028); /* sweep, upwards, linear, about 2,300 samples from nothing to full */
    a = level_after(100); b = level_after(900); c = level_after(2000);
    check(a > 0 && a < b && b < c, "a volume sweep rises steadily");
    check(c > 13000 && spu_out[1] > 13000 && c - spu_out[1] < 200 && spu_out[1] - c < 200, "and ends as loud as the fixed volume beside it");
    spu_write(0, 0x3FFF);

    /* noise: the same voice now hisses: both signs, always changing */
    spu_write(0x194, 1);
    for (i = 0; i < 4000; i++) {
        int s = level_after(1);
        if (s < lo) lo = s;
        if (s > hi) hi = s;
        changes += s != prev;
        prev = s;
    }
    spu_write(0x194, 0);
    check(lo < -8000 && hi > 8000 && changes > 400, "noise swings both ways and keeps changing");
    check(level_after(5) > 13000, "and the tone is back when noise is switched off");
    spu_write(0x18C, 3);
    printf("extras checks passed (voice ends after %d samples plain, %d bent)\n", plain, bent);
}

/* A program that looks at a voice in the same instant it started it must not find it silent (it would take the sound for one
 * that has ended). Let go of, it is. */
static void just_started(void)
{
    upload(0x1000, 2, 1);
    spu_write(0x16, 0x1000 >> 3); spu_write(0x14, 0x1000);
    spu_write(0x18, 0x7F0F); spu_write(0x1A, 0); /* voice 1: the slowest attack */
    spu_write(0x188, 2);
    check(spu_read(0x1C) != 0, "a voice just started is not silent");
    spu_write(0x18C, 2);
    check(spu_read(0x1C) == 0, "a voice let go says 0");
    printf("a voice just started: checks passed\n");
}

int main(void)
{
    /* The "room" setting of the console's sound library: delays in units of 8 bytes, strengths as
     * fractions of 0x8000. Its delay lines do not overlap, which an invented setting easily gets wrong
     * (the first version of this test did, and could not see a broken feedback path). */
    static const uint16_t room[32] = {
        0x007D, 0x005B, 0x6D80, 0x54B8, 0xBED0, 0x0000, 0x0000, 0xBA80, 0x5800, 0x5300,
        0x04D6, 0x0333, 0x03F0, 0x0227, 0x0374, 0x01EF, 0x0334, 0x01B5, 0x0000, 0x0000,
        0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x01B4, 0x0136, 0x00B8, 0x005C, 0x8000, 0x8000 };
    int i, l, r, first = -1, peak = 0, late = 0, total;

    for (i = 0; i < 32; i++) spu_write(0x1C0 + (uint32_t)i * 2, room[i]);
    spu_write(0x1A2, 0xFB28);              /* the ring buffer this setting needs: the last 0x26C0 bytes of sound memory */
    spu_write(0x184, 0x3FFF); spu_write(0x186, 0x3FFF);

    spu_write(0x1AA, 0);                   /* reverb off: the buffer is frozen, so nothing comes back */
    spu_reverb(16000, 16000, &l, &r);
    for (i = 0, total = 0; i < 4000; i++) { spu_reverb(0, 0, &l, &r); total += abs(l) + abs(r); }
    check(total == 0, "a frozen buffer stays silent");

    spu_write(0x1AA, 0x80);
    spu_reverb(16000, 16000, &l, &r);      /* the click */
    for (i = 1; i < 22050 * 6; i++) {      /* six seconds at the reverb's rate */
        spu_reverb(0, 0, &l, &r);
        if (first < 0 && (l || r)) first = i;
        if (abs(l) > peak) peak = abs(l);
        if (i > 22050 * 5 && abs(l) > late) late = abs(l);
    }
    check(first > 800 && first < 1000, "the first echo arrives after about 40 ms (920 steps with this setting)");
    check(peak > 100 && peak < 16000, "the echo is audible and quieter than the click");
    check(late < peak / 20, "the echo dies away");
    printf("reverb checks passed (first echo after %d steps, peak %d, level after five seconds %d)\n", first, peak, late);
    just_started();
    extras();
    roads();
    lots();
    return 0;
}
