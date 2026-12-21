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
 * The controller with two motors and two sticks (pad_kind 1) speaks the same language with more words.
 * The first two bytes of the answer are its kind and 0x5A; then come 2 or 6 bytes each way:
 *     0x41  buttons                                as the digital pad, how it starts
 *     0x73  buttons, right stick x y, left x y     once its sticks are on
 *     0xF3  anything                               in configuration mode
 * Command 0x43 with a 1 enters configuration mode and with a 0 leaves it. Only there does it answer
 * 0x44 (sticks on or off), 0x45, 0x46, 0x47, 0x4C (questions about itself, with fixed answers) and
 * 0x4D, which says what each byte the program sends along with a reading is for: 0 the small motor
 * (lowest bit: on), 1 the big motor (its strength), 0xFF nothing. Until then no motor moves.
 * The platform may change pad_kind at any time: the slot then stays empty for a moment, as when somebody
 * swaps controllers. Without that the game goes on as before: both start as 0x41, and it only asks a
 * controller what it can do when it appears.
 *
 * ponytail: one controller and one card, both in slot 1. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r64.h"

enum { ACK_DELAY = 300,   /* instructions between a byte and its acknowledge. Recordings depend on it */
       DUAL_DELAY = 100 }; /* for the controller with motors, whose conversations are longer: the game waits for each one, and on the N64 that shows */
enum { SWAP = 10 };       /* conversations without answer when the controller is changed for another */
enum { CARD_SIZE = 0x20000, SECTOR = 128 };

uint16_t pad_buttons = 0xFFFF; /* set by the platform; bit clear = pressed */

int pad_kind;                  /* 0: the digital pad; 1: the one with two motors and sticks */
uint8_t pad_sticks[4] = { 128, 128, 128, 128 }; /* set by the platform: right x, right y, left x, left y; 0 = left or up */
uint8_t pad_motors[2];         /* for the platform: the small motor (0 or 1) and the big one (0-255), as last asked */
int pad_log;                   /* print every conversation that differs from the last one of its command */

static uint16_t ctrl, mode, baud;
static uint8_t rx;
static int rx_full, ack_flag, ack_delay;
static int device, step;       /* who answered the first byte (0 nobody, 1 pad, 2 card), and how far we are */
static unsigned long reads_done, card_reads, card_writes, motor_reads[2]; /* motor_reads: how many readings asked each motor to move */

static uint8_t *card;         /* its contents, from card_open on; none if the platform keeps them */
static const char *card_path;  /* where the card is kept between runs; none = memory only */
static uint8_t card_flag = 0x08, card_cmd, card_sum, card_prev, card_buf[SECTOR];
static unsigned card_sector;

/* For a platform that keeps the card somewhere other than here (the N64, in the cartridge). With card_fetch
 * set nothing of the card is in memory: what it returns is good until the next sector is asked for. */
const uint8_t *(*card_fetch)(unsigned sector);
void (*card_written)(unsigned sector, const uint8_t *data);

static const uint8_t *card_get(unsigned sector) { sector &= 0x3FF; return card_fetch ? card_fetch(sector) : card + sector * SECTOR; }
static void card_put(unsigned sector, const uint8_t *data)
{
    sector &= 0x3FF;
    if (!card_fetch) memcpy(card + sector * SECTOR, data, SECTOR);
    if (card_written) card_written(sector, data);
}

/* An empty, formatted card: a header (and its copy), 15 free directory entries, an empty bad-sector list. */
static void card_format(void)
{
    uint8_t e[SECTOR];
    unsigned i;
    for (i = 0; i < CARD_SIZE / SECTOR; i++) {
        memset(e, 0, SECTOR);
        if (i == 0 || i == 63) e[0] = 'M', e[1] = 'C', e[127] = 0x0E;
        else if (i <= 15) e[0] = 0xA0, e[8] = e[9] = 0xFF, e[127] = 0xA0;
        else if (i <= 35) memset(e, 0xFF, 4), e[8] = e[9] = 0xFF;
        card_put(i, e);
    }
}

void card_open(const char *path) /* 0 = a fresh card that is never saved, or the platform's own */
{
    FILE *f = path ? fopen(path, "rb") : 0;
    card_path = path;
    if (card_fetch) {
        const uint8_t *e = card_fetch(0);
        if (e[0] != 'M' || e[1] != 'C') card_format();
    } else {
        if (!card && !(card = malloc(CARD_SIZE))) fatal("no memory for the memory card");
        if (!f || fread(card, 1, CARD_SIZE, f) != CARD_SIZE) card_format();
    }
    if (f) fclose(f);
}

void card_write_sector(unsigned sector, const uint8_t *data)
{
    FILE *f;
    card_put(sector, data);
    card_flag = 0;
    card_writes++;
    if (card_path && (f = fopen(card_path, "wb"))) { /* ponytail: the whole file each time; it is 128 KB */
        fwrite(card, 1, CARD_SIZE, f);
        fclose(f);
    }
}

const uint8_t *card_sector_ptr(unsigned sector) { card_reads++; return card_get(sector); }

void pad_report(void)
{
    printf("controller: read completely %lu times; memory card: %lu sectors read, %lu written\n", reads_done, card_reads, card_writes);
    if (pad_kind) printf("vibration: the small motor asked for in %lu readings, the big one in %lu\n", motor_reads[0], motor_reads[1]);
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

static struct { uint8_t cmd, kind, config, config_next, sticks_on, use[6], reply[6], sent[6]; } dual; /* use: what 0x4D said */

static void pad_plugged_in(void)
{
    memset(&dual, 0, sizeof dual);
    memset(dual.use, 0xFF, sizeof dual.use);
    pad_motors[0] = pad_motors[1] = 0;
}

static void dual_log(int size)
{
    static uint8_t last[256][6], seen[256];
    int i;
    if (seen[dual.cmd] && !memcmp(last[dual.cmd], dual.sent, (size_t)size)) return;
    seen[dual.cmd] = 1;
    memcpy(last[dual.cmd], dual.sent, (size_t)size);
    printf("pad, frame %lu: as %02X, command %02X:", hw_frames, dual.kind, dual.cmd);
    for (i = 0; i < size; i++) printf(" %02X", dual.sent[i]);
    printf("\n");
}

static int dual_byte(uint8_t v) /* the same for the controller with two motors */
{
    uint8_t *reply = dual.reply, *use = dual.use, cmd = dual.cmd;
    int i = step++ - 3, size = dual.kind == 0x41 ? 2 : 6;

    if (i == -2) {
        if (v != 0x42 && v != 0x43 && (!dual.config || v < 0x40 || v > 0x4F)) { device = 0; return 0; }
        dual.cmd = v;
        dual.config_next = dual.config;
        rx = dual.kind = dual.config ? 0xF3 : dual.sticks_on ? 0x73 : 0x41;
        memset(reply, 0, sizeof dual.reply);
        if (v == 0x42 || !dual.config) {
            reply[0] = (uint8_t)pad_buttons; reply[1] = (uint8_t)(pad_buttons >> 8);
            memcpy(reply + 2, pad_sticks, 4);
        } else if (v == 0x45) { reply[0] = 1; reply[1] = 2; reply[2] = dual.sticks_on; reply[3] = 2; reply[4] = 1; } /* 2 modes, 2 motors */
        else if (v == 0x47) { reply[2] = 2; reply[4] = 1; }
        return 1;
    }
    if (i == -1) { rx = 0x5A; return 1; }
    if (i == 0 && cmd == 0x46) memcpy(reply + 2, v ? "\1\1\1\x14" : "\1\2\0\x0A", 4); /* what each motor is, one question per motor */
    if (i == 0 && cmd == 0x4C) reply[3] = v ? 7 : 4;                                     /* its kinds of answer: 0x4x and 0x7x */
    dual.sent[i] = v;
    rx = reply[i];
    if (cmd == 0x42 && use[i] == 0) pad_motors[0] = v & 1;
    if (cmd == 0x42 && use[i] == 1) pad_motors[1] = v;
    if (cmd == 0x43 && i == 0) dual.config_next = v == 1;
    if (cmd == 0x44 && i == 0 && v < 2) dual.sticks_on = v;
    if (cmd == 0x4D) { rx = use[i]; use[i] = v; } /* answers with what it had */
    if (i < size - 1) return 1;
    dual.config = dual.config_next; /* the last byte */
    if (cmd == 0x42) { reads_done++; motor_reads[0] += pad_motors[0] != 0; motor_reads[1] += pad_motors[1] != 0; }
    if (cmd == 0x4D) /* a motor nobody drives any more stops; the game says the same thing over and over, and the others must go on */
        for (i = 0; i < 2; i++) if (!memchr(use, i, sizeof dual.use)) pad_motors[i] = 0;
    if (pad_log && cmd != 0x43) dual_log(size); /* this game enters and leaves configuration mode for ever */
    device = 0;
    return 0;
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
        if (n == 6) { rx = 0x5C; return 1; }
        if (n == 7) { rx = 0x5D; return 1; }
        if (n == 8) { rx = (uint8_t)(card_sector >> 8); return 1; }
        if (n == 9) { rx = (uint8_t)card_sector; card_reads++; memcpy(card_buf, card_get(card_sector), SECTOR); return 1; }
        if (n < 10 + SECTOR) { rx = card_buf[n - 10]; card_sum ^= rx; return 1; }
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

static int kind, gone; /* the controller in the slot (it does not change halfway through a conversation), and for how many more conversations it is empty */

void pad_snap(void)
{
    uint8_t b[SECTOR];
    unsigned i;
    snap_tag("PAD ");
    SNAP(ctrl); SNAP(mode); SNAP(baud); SNAP(rx); SNAP(rx_full); SNAP(ack_flag); SNAP(ack_delay); SNAP(device); SNAP(step);
    SNAP(kind); SNAP(gone);
    SNAP(dual.cmd); SNAP(dual.kind); SNAP(dual.config); SNAP(dual.config_next); SNAP(dual.sticks_on);
    snap_bytes(dual.use, sizeof dual.use); snap_bytes(dual.reply, sizeof dual.reply); snap_bytes(dual.sent, sizeof dual.sent);
    snap_bytes(pad_motors, sizeof pad_motors);
    SNAP(card_flag); SNAP(card_cmd); SNAP(card_sum); SNAP(card_prev); snap_bytes(card_buf, sizeof card_buf); SNAP(card_sector);
    for (i = 0; i < CARD_SIZE / SECTOR; i++) { /* the card. A platform that keeps it itself keeps its own */
        if (!snap_loading) memcpy(b, card_get(i), SECTOR);
        snap_bytes(b, SECTOR);
        if (snap_loading && !card_fetch && card) memcpy(card + i * SECTOR, b, SECTOR);
    }
}

void sio_write(uint32_t reg, uint32_t v)
{
    int ack = 0;

    switch (reg) {
    case 0x0:
        rx = 0xFF; /* nothing driving the line */
        if (!(ctrl & 0x0002) || (ctrl & 0x2000)) device = 0; /* not selected, or slot 2: nobody there */
        else if (device == 1) ack = kind ? dual_byte((uint8_t)v) : pad_byte((uint8_t)v);
        else if (device == 2) ack = card_byte((uint8_t)v);
        else if (v == 0x01 || v == 0x81) {
            device = v == 0x01 ? 1 : 2; step = 1; ack = 1;
            if (device == 1 && kind != pad_kind) { kind = pad_kind; gone = SWAP; pad_plugged_in(); }
            if (device == 1 && gone) { gone--; device = 0; ack = 0; }
        }
        rx_full = 1;
        ack_delay = ack ? device == 1 && kind ? DUAL_DELAY : ACK_DELAY : 0;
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
