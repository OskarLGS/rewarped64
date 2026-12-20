/* The controller port: a serial line shared by controllers and memory cards.
 *
 * The program selects a slot, then exchanges bytes one at a time: each byte it
 * sends is answered with one byte. After every byte except the last, the device
 * pulses an "acknowledge" line, which the program sees as an interrupt.
 * The first byte says who is spoken to: 0x01 the controller, 0x81 the memory card.
 *
 * A standard digital controller answers like this:
 *     sent      01    42    00    00         00
 *     answer    --    41    5A    buttons    buttons
 * 0x41 says "digital pad, one word of data follows". Buttons are 0 when pressed.
 *
 * A memory card is 128 KB of flash memory in 1024 sectors of 128 bytes, read and
 * written one sector at a time. Reading sector MSB:LSB goes
 *     sent      81  52    00  00  MSB  LSB  00  00  00   00   00 x128  00        00
 *     answer    --  flag  5A  5D  00   MSB  5C  5D  MSB  LSB  data     checksum  47
 * and writing sends the 128 bytes and a checksum after the address instead. The
 * checksum is every address and data byte XORed together. The flag has bit 3 set
 * from the moment a card is inserted until the first write, so that a program can
 * tell the card has been swapped.
 *
 * The acknowledge must arrive a little after the byte, as on the real thing:
 * the game's driver clears the acknowledge flag right after sending and only
 * then waits for it. An instant acknowledge is wiped before anyone looks.
 *
 * ponytail: one digital pad and one card, both in slot 1; no analog modes. */
#include <stdio.h>
#include <string.h>
#include "r64.h"

enum { ACK_DELAY = 300 }; /* instructions between a byte and its acknowledge */
enum { CARD_SIZE = 0x20000, SECTOR = 128 };

uint16_t pad_buttons = 0xFFFF; /* set by the platform; bit clear = pressed */

static uint16_t ctrl, mode, baud;
static uint8_t rx;
static int rx_full, ack_flag, ack_delay;
static int device, step;       /* who answered the first byte (0 nobody, 1 pad, 2 card), and how far we are */
static unsigned long reads_done, card_reads, card_writes;

static uint8_t card[CARD_SIZE];
static const char *card_path;  /* where the card is kept between runs; none = memory only */
static uint8_t card_flag = 0x08, card_cmd, card_sum, card_prev, card_buf[SECTOR];
static unsigned card_sector;

/* An empty, formatted card: a header, 15 free directory entries, an empty bad-sector list. */
static void card_format(void)
{
    int i;
    memset(card, 0, sizeof card);
    card[0] = 'M'; card[1] = 'C'; card[127] = 0x0E;
    for (i = 1; i <= 15; i++) {
        uint8_t *e = card + i * SECTOR;
        e[0] = 0xA0; e[8] = e[9] = 0xFF; e[127] = 0xA0;
    }
    for (i = 16; i <= 35; i++) memset(card + i * SECTOR, 0xFF, 4), memset(card + i * SECTOR + 8, 0xFF, 2);
    memcpy(card + 63 * SECTOR, card, SECTOR);
}

void card_open(const char *path) /* 0 = a fresh card that is never saved */
{
    FILE *f = path ? fopen(path, "rb") : 0;
    card_path = path;
    if (!f || fread(card, 1, CARD_SIZE, f) != CARD_SIZE) card_format();
    if (f) fclose(f);
}

void (*card_written)(unsigned sector, const uint8_t *data); /* for a platform that keeps the card somewhere other than a file */

void card_write_sector(unsigned sector, const uint8_t *data)
{
    FILE *f;
    memcpy(card + (sector & 0x3FF) * SECTOR, data, SECTOR);
    card_flag = 0;
    card_writes++;
    if (card_written) card_written(sector & 0x3FF, data);
    if (card_path && (f = fopen(card_path, "wb"))) { /* ponytail: the whole file each time; it is 128 KB */
        fwrite(card, 1, CARD_SIZE, f);
        fclose(f);
    }
}

const uint8_t *card_sector_ptr(unsigned sector) { card_reads++; return card + (sector & 0x3FF) * SECTOR; }

void pad_report(void)
{
    printf("controller: read completely %lu times; memory card: %lu sectors read, %lu written\n", reads_done, card_reads, card_writes);
}

void sio_tick(int cycles)
{
    if (ack_delay && (ack_delay -= cycles) <= 0) {
        ack_delay = 0;
        ack_flag = 1;
        if (ctrl & 0x1000) hw_raise(7);
    }
}

int sio_next(void) { return ack_delay ? ack_delay : 0x7FFFFFFF; }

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

static int pad_byte(uint8_t v) /* returns 1 if the pad acknowledges */
{
    switch (step++) {
    case 1: if (v != 0x42) { device = 0; return 0; } rx = 0x41; return 1;
    case 2: rx = 0x5A; return 1;
    case 3: rx = (uint8_t)pad_buttons; return 1;
    default: rx = (uint8_t)(pad_buttons >> 8); device = 0; reads_done++; return 0; /* last byte: no acknowledge */
    }
}

static int card_byte(uint8_t v)
{
    static const uint8_t id[] = { 0x5A, 0x5D, 0x5C, 0x5D, 0x04, 0x00, 0x00, 0x80 };
    int n = step++;

    if (n == 1) { /* the command: read, write or identify */
        card_cmd = v; rx = card_flag;
        if (v != 'R' && v != 'W' && v != 'S') { device = 0; return 0; }
        return 1;
    }
    if (card_cmd == 'S') { rx = id[n - 2]; if (n == 9) device = 0; return n < 9; }
    if (n == 2) { rx = 0x5A; return 1; }
    if (n == 3) { rx = 0x5D; return 1; }
    if (n == 4) { rx = 0; card_sector = (unsigned)v << 8; card_sum = v; card_prev = v; return 1; }
    if (n == 5) { rx = card_prev; card_sector |= v; card_sum ^= v; card_prev = v; return 1; }
    if (card_cmd == 'R') {
        const uint8_t *data = card + (card_sector & 0x3FF) * SECTOR;
        if (n == 6) { rx = 0x5C; return 1; }
        if (n == 7) { rx = 0x5D; return 1; }
        if (n == 8) { rx = (uint8_t)(card_sector >> 8); return 1; }
        if (n == 9) { rx = (uint8_t)card_sector; card_reads++; return 1; }
        if (n < 10 + SECTOR) { rx = data[n - 10]; card_sum ^= rx; return 1; }
        if (n == 10 + SECTOR) { rx = card_sum; return 1; }
        rx = 'G'; device = 0; return 0;
    }
    if (n < 6 + SECTOR) { rx = card_prev; card_buf[n - 6] = v; card_sum ^= v; card_prev = v; return 1; }
    if (n == 6 + SECTOR) { rx = card_prev; card_sum ^= v; return 1; } /* now zero if the checksum was right */
    if (n == 7 + SECTOR) { rx = 0x5C; return 1; }
    if (n == 8 + SECTOR) { rx = 0x5D; return 1; }
    rx = card_sum ? 'N' : 'G';
    if (!card_sum && card_sector < 0x400) card_write_sector(card_sector, card_buf);
    device = 0;
    return 0;
}

void sio_write(uint32_t reg, uint32_t v)
{
    int ack = 0;

    switch (reg) {
    case 0x0:
        rx = 0xFF; /* nothing driving the line */
        if (!(ctrl & 0x0002) || (ctrl & 0x2000)) device = 0; /* not selected, or slot 2: nobody there */
        else if (device == 1) ack = pad_byte((uint8_t)v);
        else if (device == 2) ack = card_byte((uint8_t)v);
        else if (v == 0x01 || v == 0x81) { device = v == 0x01 ? 1 : 2; step = 1; ack = 1; }
        rx_full = 1;
        ack_delay = ack ? ACK_DELAY : 0;
        break;
    case 0x8: mode = (uint16_t)v; break;
    case 0xA:
        if (v & 0x40) { ctrl = mode = baud = 0; rx_full = ack_flag = ack_delay = device = 0; break; } /* reset */
        if (v & 0x10) ack_flag = 0;                                                                   /* acknowledge */
        ctrl = (uint16_t)(v & ~0x50u);
        if (!(ctrl & 0x0002)) { device = 0; ack_delay = 0; } /* deselecting ends the conversation */
        break;
    case 0xE: baud = (uint16_t)v; break;
    default: break;
    }
}
