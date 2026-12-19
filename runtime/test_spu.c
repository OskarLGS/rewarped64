/* Checks of the sound chip's reverb: a click must come back as an echo, later and quieter,
 * and the echo must die away. This says the structure is sound, not that it matches a console. */
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

void spu_reverb(int in_l, int in_r, int *out_l, int *out_r);
Cpu cpu; /* the sound chip only touches the program's memory when asked to copy from it */
uint8_t ram[RAM_SIZE];
uint32_t mem_r8_slow(uint32_t a) { (void)a; return 0; }
void mem_w8_slow(uint32_t a, uint32_t v) { (void)a; (void)v; }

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
    extras();
    return 0;
}
