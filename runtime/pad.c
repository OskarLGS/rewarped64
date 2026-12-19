/* The controller port: a serial line shared by controllers and memory cards.
 *
 * The program selects a slot, then exchanges bytes one at a time: each byte it
 * sends is answered with one byte. After every byte except the last, the device
 * pulses an "acknowledge" line, which the program sees as an interrupt.
 *
 * A standard digital controller in slot 1 answers like this:
 *     sent      01    42    00    00         00
 *     answer    --    41    5A    buttons    buttons
 * 0x41 says "digital pad, one word of data follows". Buttons are 0 when pressed.
 *
 * The acknowledge must arrive a little after the byte, as on the real thing:
 * the game's driver clears the acknowledge flag right after sending and only
 * then waits for it. An instant acknowledge is wiped before anyone looks.
 *
 * ponytail: one digital pad, no memory cards (they never acknowledge, which is
 * how an empty slot looks), no analog modes. */
#include <stdio.h>
#include "r64.h"

enum { ACK_DELAY = 300 }; /* instructions between a byte and its acknowledge */

uint16_t pad_buttons = 0xFFFF; /* set by the platform; bit clear = pressed */

static uint16_t ctrl, mode, baud;
static uint8_t rx;
static int rx_full, ack_flag, ack_delay, step;
static unsigned long reads_done;

void pad_report(void)
{
    printf("controller: read completely %lu times\n", reads_done);
}

void sio_tick(int cycles)
{
    if (ack_delay && (ack_delay -= cycles) <= 0) {
        ack_delay = 0;
        ack_flag = 1;
        if (ctrl & 0x1000) hw_raise(7);
    }
}

uint32_t sio_read(uint32_t reg)
{
    switch (reg) {
    case 0x0: rx_full = 0; return rx;
    case 0x4: return 0x05 | (rx_full ? 0x02 : 0) | (ack_flag ? 0x200 : 0); /* always ready to send */
    case 0x8: return mode;
    case 0xA: return ctrl;
    case 0xE: return baud;
    default: return 0;
    }
}

void sio_write(uint32_t reg, uint32_t v)
{
    int ack = 0;

    switch (reg) {
    case 0x0:
        rx = 0xFF; /* nothing driving the line */
        if (!(ctrl & 0x0002) || (ctrl & 0x2000)) step = 0; /* not selected, or slot 2: nobody there */
        else switch (step) {
        case 0: if (v == 0x01) { step = 1; ack = 1; } break;          /* 0x01 addresses a controller, 0x81 a card */
        case 1: if (v == 0x42) { rx = 0x41; step = 2; ack = 1; } else step = 0; break;
        case 2: rx = 0x5A; step = 3; ack = 1; break;
        case 3: rx = (uint8_t)pad_buttons; step = 4; ack = 1; break;
        default: rx = (uint8_t)(pad_buttons >> 8); step = 0; reads_done++; break; /* last byte: no acknowledge */
        }
        rx_full = 1;
        ack_delay = ack ? ACK_DELAY : 0;
        break;
    case 0x8: mode = (uint16_t)v; break;
    case 0xA:
        if (v & 0x40) { ctrl = mode = baud = 0; rx_full = ack_flag = ack_delay = step = 0; break; } /* reset */
        if (v & 0x10) ack_flag = 0;                                                                 /* acknowledge */
        ctrl = (uint16_t)(v & ~0x50u);
        if (!(ctrl & 0x0002)) { step = 0; ack_delay = 0; } /* deselecting ends the conversation */
        break;
    case 0xE: baud = (uint16_t)v; break;
    default: break;
    }
}
