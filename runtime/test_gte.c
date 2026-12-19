/* Checks the 3D coprocessor against cases worked out by hand. Run with `make test`. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "r64.h"

void log_once(uint32_t key, const char *fmt, ...) { (void)key; (void)fmt; }
void fatal(const char *fmt, ...) { printf("fatal: %s\n", fmt); exit(1); }

static int failures;

static void expect(const char *what, uint32_t got, uint32_t want)
{
    if (got != want) { printf("FAIL %s: got %08X, want %08X\n", what, got, want); failures++; }
}

enum { C = 32 }; /* control registers start here */

int main(void)
{
    /* Identity rotation, object 1000 units in front of the camera, screen distance 500:
     * everything is halved on screen (500 / 1000). */
    gte_write(C + 0, 0x1000); gte_write(C + 2, 0x1000); gte_write(C + 4, 0x1000);
    gte_write(C + 7, 1000);          /* translation Z */
    gte_write(C + 26, 500);          /* H */
    gte_write(C + 24, 160 << 16);    /* screen centre X */
    gte_write(C + 25, 120 << 16);    /* screen centre Y */
    gte_write(0, (50u << 16) | 100); /* vertex 0 = (100, 50, 0) */
    gte_write(1, 0);
    gte_command(0x00080001 | 0x00100000); /* RTPS, sf = 1 */
    expect("RTPS depth", gte_read(19), 1000);
    expect("RTPS screen X", gte_read(14) & 0xFFFF, 160 + 50);
    expect("RTPS screen Y", gte_read(14) >> 16, 120 + 25);
    expect("RTPS flags", gte_read(C + 31), 0);

    /* A vertex behind the screen plane cannot be divided: the flag must say so. */
    gte_write(C + 7, 100);
    gte_command(0x00180001);
    expect("RTPS divide overflow flag", gte_read(C + 31) & (1u << 17), 1u << 17);

    /* NCLIP: twice the signed area of the screen triangle (0,0) (10,0) (0,10). */
    gte_write(12, 0); gte_write(13, 10); gte_write(14, 10u << 16);
    gte_command(0x00000006);
    expect("NCLIP", gte_read(24), 100);

    /* AVSZ3: average of three depths with ZSF3 = 0x1000 / 3. */
    gte_write(17, 300); gte_write(18, 600); gte_write(19, 900);
    gte_write(C + 29, 0x1000 / 3);
    gte_command(0x0000002D);
    expect("AVSZ3", gte_read(7), 599); /* 1800 * 1365 / 4096 */

    /* MVMVA: rotation matrix times vertex 0, plus translation. */
    gte_write(C + 5, 7); gte_write(C + 6, 8); gte_write(C + 7, 9);
    gte_command(0x00080012); /* sf = 1, matrix = rotation, vector = V0, add translation */
    expect("MVMVA X", gte_read(9), 107);
    expect("MVMVA Y", gte_read(10), 58);
    expect("MVMVA Z", gte_read(11), 9);

    /* Leading zero count. */
    gte_write(30, 0x00010000);
    expect("LZCR", gte_read(31), 15);

    printf(failures ? "%d GTE checks failed\n" : "GTE checks passed\n", failures);
    return failures != 0;
}
