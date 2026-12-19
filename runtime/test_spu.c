/* Checks of the sound chip's reverb: a click must come back as an echo, later and quieter,
 * and the echo must die away. This says the structure is sound, not that it matches a console. */
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

void spu_reverb(int in_l, int in_r, int *out_l, int *out_r);
uint32_t mem_r8(uint32_t a) { (void)a; return 0; }
void mem_w8(uint32_t a, uint32_t v) { (void)a; (void)v; }

static void check(int ok, const char *what)
{
    if (!ok) { printf("FAILED: %s\n", what); exit(1); }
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
    return 0;
}
