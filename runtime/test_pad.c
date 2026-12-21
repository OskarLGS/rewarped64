/* The controller port's side of the conversation with the controller with two motors and sticks,
 * written out byte by byte, and the plain pad, which must not have changed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r64.h"
void fatal(const char *fmt, ...) { printf("fatal: %s\n", fmt); exit(1); }

unsigned long hw_frames;
SNAP_NOTHING
static int acks;
enum { SWAP = 10 }; /* as in pad.c */
void hw_raise(int irq) { if (irq == 7) acks++; }

/* Sends bytes written in hexadecimal and checks the answers: ".." = no matter. */
static void talk(int line, const char *send, const char *want)
{
    char got[64] = "";
    int n = 0, count = (int)(strlen(send) + 1) / 3, ok = 1, i;
    sio_write(0xA, 0);      /* let go of the slot */
    sio_write(0xA, 0x1003); /* select it, interrupt on acknowledge */
    acks = 0;
    for (n = 0; n < count; n++) {
        sio_write(0, (uint32_t)strtoul(send + 3 * n, 0, 16));
        sprintf(got + 3 * n, "%02X ", sio_read(0));
        sio_tick(1000);
    }
    got[3 * n - 1] = 0;
    for (i = 0; want[i]; i++) ok &= want[i] == '.' || want[i] == got[i];
    ok &= strlen(want) == strlen(got) && acks == count - 1; /* every byte is acknowledged but the last */
    if (!ok) { printf("test_pad.c:%d: sent %s\n  answer %s, %d acknowledges\n  wanted %s, %d\n", line, send, got, acks, want, count - 1); exit(1); }
}
#define TALK(send, want) talk(__LINE__, send, want)
#define SWAPPED do { int i; for (i = 0; i < SWAP; i++) TALK("01", "FF"); } while (0) /* nobody in the slot */
#define MOTORS(small, big) do { if (pad_motors[0] != (small) || pad_motors[1] != (big)) { \
    printf("test_pad.c:%d: motors at %d %d\n", __LINE__, pad_motors[0], pad_motors[1]); exit(1); } } while (0)

int main(void)
{
    static const uint8_t sticks[4] = { 0x11, 0x22, 0x33, 0x44 };
    pad_buttons = 0xBFF7; /* start and cross */
    memcpy(pad_sticks, sticks, 4);

    TALK("01 42 00 FF FF", ".. 41 5A F7 BF"); MOTORS(0, 0); /* the plain pad */
    TALK("01 43", ".. FF");                                 /* it does not know the word */

    pad_kind = 1;
    SWAPPED;
    TALK("01 42 00 FF FF", ".. 41 5A F7 BF"); MOTORS(0, 0); /* starts as a plain pad; no motor has been given a byte yet */
    TALK("01 45", ".. FF");                                 /* not in configuration mode */
    TALK("01 43 00 01 00", ".. 41 5A F7 BF");               /* enter it */
    TALK("01 45 00 00 00 00 00 00 00", ".. F3 5A 01 02 00 02 01 00");
    TALK("01 4C 00 00 00 00 00 00 00", ".. F3 5A 00 00 00 04 00 00");
    TALK("01 4C 00 01 00 00 00 00 00", ".. F3 5A 00 00 00 07 00 00");
    TALK("01 46 00 00 00 00 00 00 00", ".. F3 5A 00 00 01 02 00 0A");
    TALK("01 46 00 01 00 00 00 00 00", ".. F3 5A 00 00 01 01 01 14");
    TALK("01 47 00 00 00 00 00 00 00", ".. F3 5A 00 00 02 00 01 00");
    TALK("01 44 00 01 00 00 00 00 00", ".. F3 5A 00 00 00 00 00 00"); /* sticks on */
    TALK("01 4D 00 00 01 FF FF FF FF", ".. F3 5A FF FF FF FF FF FF"); /* motors; answers what it had */
    TALK("01 4D 00 00 01 FF FF FF FF", ".. F3 5A 00 01 FF FF FF FF");
    TALK("01 43 00 00 00 00 00 00 00", ".. F3 5A 00 00 00 00 00 00"); /* leave */
    TALK("01 42 00 FF 80 00 00 00 00", ".. 73 5A F7 BF 11 22 33 44"); MOTORS(1, 0x80);

    TALK("01 43 00 01 00 00 00 00 00", ".. 73 5A F7 BF 11 22 33 44"); MOTORS(1, 0x80); /* what it was doing goes on... */
    TALK("01 4D 00 00 01 FF FF FF FF", ".. F3 5A 00 01 FF FF FF FF"); MOTORS(1, 0x80); /* ...through the same order again */
    TALK("01 4D 00 01 FF FF FF FF FF", ".. F3 5A 00 01 FF FF FF FF"); MOTORS(0, 0x80); /* the small one has no byte any more */
    TALK("01 43 00 00 00 00 00 00 00", ".. F3 5A 00 00 00 00 00 00");
    TALK("01 42 00 40 FF 00 00 00 00", ".. 73 5A F7 BF 11 22 33 44"); MOTORS(0, 0x40);

    TALK("81 53 00 00 00 00 00 00 00 00", ".. 08 5A 5D 5C 5D 04 00 00 80"); MOTORS(0, 0x40);                 /* the card in the same slot is another device */
    pad_kind = 0;
    SWAPPED;
    TALK("01 42 00 00 00", ".. 41 5A F7 BF"); MOTORS(0, 0);  /* pulled out: still */
    pad_kind = 1;
    SWAPPED;
    TALK("01 42 00 FF FF", ".. 41 5A F7 BF"); MOTORS(0, 0);  /* plugged in again: remembers nothing */
    printf("controller port: every answer as written\n");
    return 0;
}
