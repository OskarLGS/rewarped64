/* CD-ROM drive replacement: answers the drive commands the CD library sends and
 * serves sectors from a raw disc image (2352 bytes per sector).
 *
 * Works at the hardware register level so the original library runs unmodified.
 * ponytail: data track only, no audio, no error conditions, and much faster than
 * a real drive. The N64 port will want to replace the library calls instead. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r64.h"

enum { ACK_DELAY = 5000, DONE_DELAY = 20000 }; /* in instructions */
int cd_sector_delay = 15000; /* between sectors: about ten times faster than the real drive; a cartridge can set it lower (the game must still get time to take each sector) */
enum { INT_DATA = 1, INT_DONE = 2, INT_ACK = 3, INT_ERROR = 5 };

typedef struct { int delay; uint8_t irq, n, bytes[8]; } Response;

static FILE *disc;
static uint32_t disc_sectors;
static int packed; /* the file is a packed disc (pack.c), not an image */
static uint8_t index_reg, int_enable = 0x1F /* as the BIOS leaves it */, int_flag, stat = 0x02 /* motor on */, mode;
static uint8_t param[16], nparam, resp[8], nresp, rpos;
static uint8_t sector[2352];
static const uint8_t *data;
static int data_len, data_pos, reading, read_delay;
static uint32_t seek_lba, read_lba;
static Response queue[8];
static int qhead, qcount;

static uint8_t bcd(uint32_t v) { return (uint8_t)((v / 10) << 4 | v % 10); }
static uint32_t unbcd(uint8_t v) { return (v >> 4) * 10u + (v & 15); }

void cd_open(const char *path)
{
    disc = fopen(path, "rb");
    if (!disc) fatal("cannot open disc image %s", path);
    if ((disc_sectors = (uint32_t)pack_open(disc)) != 0) { packed = 1; return; }
    fseek(disc, 0, SEEK_END);
    disc_sectors = (uint32_t)(ftell(disc) / 2352);
}

static void respond(int delay, int irq, const uint8_t *bytes, int n)
{
    Response *q;
    if (qcount == 8) fatal("CD response queue full");
    q = &queue[(qhead + qcount++) & 7];
    q->delay = delay; q->irq = (uint8_t)irq; q->n = (uint8_t)n;
    memcpy(q->bytes, bytes, (size_t)n);
}

static void deliver(int irq, const uint8_t *bytes, int n)
{
    memcpy(resp, bytes, (size_t)n);
    nresp = (uint8_t)n; rpos = 0;
    int_flag = (uint8_t)irq;
    if (int_flag & int_enable) hw_raise(2);
}

static void msf(uint32_t lba, uint8_t *out)
{
    lba += 150;
    out[0] = bcd(lba / 4500); out[1] = bcd(lba / 75 % 60); out[2] = bcd(lba % 75);
}

static unsigned long commands, sectors_read;
static uint8_t last_command;

void cd_report(void)
{
    printf("CD: %lu commands (last %02X), %lu sectors read, interrupt flag %02X, enable %02X, %d responses waiting\n",
           commands, last_command, sectors_read, int_flag, int_enable, qcount);
}

void cd_snap(void)
{
    int i, at = data ? (int)(data - sector) : -1;
    snap_tag("CD  ");
    SNAP(index_reg); SNAP(int_enable); SNAP(int_flag); SNAP(stat); SNAP(mode);
    snap_bytes(param, sizeof param); SNAP(nparam); snap_bytes(resp, sizeof resp); SNAP(nresp); SNAP(rpos);
    snap_bytes(sector, sizeof sector);
    SNAP(at); SNAP(data_len); SNAP(data_pos); SNAP(reading); SNAP(read_delay); SNAP(seek_lba); SNAP(read_lba);
    for (i = 0; i < 8; i++) { SNAP(queue[i].delay); SNAP(queue[i].irq); SNAP(queue[i].n); snap_bytes(queue[i].bytes, sizeof queue[i].bytes); }
    SNAP(qhead); SNAP(qcount); SNAP(commands); SNAP(sectors_read); SNAP(last_command);
    snap_bytes(cd_loaded, sizeof cd_loaded);
    if (snap_loading) data = at < 0 ? 0 : sector + at;
}

static void command(uint8_t c)
{
    uint8_t b[8] = { stat };
    int second = 0; /* commands that answer twice: acknowledge, then done */

    if (commands++ < 64) /* the start of the conversation is the useful part of a trace */
        printf("CD command %02X (%d parameters: %02X %02X %02X), status %02X\n", c, nparam, param[0], param[1], param[2], stat);
    last_command = c;

    switch (c) {
    case 0x01: case 0x0B: case 0x0C: case 0x0D: break;      /* Getstat, Mute, Demute, Setfilter */
    case 0x02:                                               /* Setloc */
        seek_lba = (unbcd(param[0]) * 60 + unbcd(param[1])) * 75 + unbcd(param[2]) - 150;
        break;
    case 0x06: case 0x1B:                                    /* ReadN, ReadS */
        read_lba = seek_lba; reading = 1; read_delay = cd_sector_delay;
        if (getenv("R64_CDLOG")) printf("cdlog %lu %u\n", hw_frames, (unsigned)read_lba); /* which sector, when: tools map it to a file */
        stat |= 0x20;
        break;
    case 0x08: case 0x09:                                    /* Stop, Pause */
        reading = 0; stat &= ~0x20; second = 1;
        break;
    case 0x0A:                                               /* Init */
        reading = 0; mode = 0; stat = 0x02; second = 1;
        break;
    case 0x0E: mode = param[0]; break;                       /* Setmode */
    case 0x0F: b[1] = mode; respond(ACK_DELAY, INT_ACK, b, 5); goto done; /* Getparam */
    case 0x10: respond(ACK_DELAY, INT_ACK, sector + 12, 8); goto done;    /* GetlocL: last sector header */
    case 0x11:                                               /* GetlocP */
        b[0] = 1; b[1] = 1; msf(read_lba - 150, b + 2); msf(read_lba, b + 5);
        respond(ACK_DELAY, INT_ACK, b, 8); goto done;
    case 0x13: b[1] = 1; b[2] = 1; respond(ACK_DELAY, INT_ACK, b, 3); goto done; /* GetTN: one track */
    case 0x14: {                                             /* GetTD */
        uint8_t t[3];
        msf(param[0] ? 0 : disc_sectors, t);
        b[1] = t[0]; b[2] = t[1];
        respond(ACK_DELAY, INT_ACK, b, 3); goto done;
    }
    case 0x15: case 0x16: read_lba = seek_lba; second = 1; break; /* SeekL, SeekP */
    case 0x19:                                               /* Test 0x20: controller version */
        b[0] = 0x94; b[1] = 0x09; b[2] = 0x19; b[3] = 0xC0;
        respond(ACK_DELAY, INT_ACK, b, 4); goto done;
    case 0x1A:                                               /* GetID: licensed data disc */
        respond(ACK_DELAY, INT_ACK, b, 1);
        b[0] = 0x02; b[1] = 0; b[2] = 0x20; b[3] = 0; memcpy(b + 4, "SCEA", 4);
        respond(DONE_DELAY, INT_DONE, b, 8); goto done;
    case 0x1E: second = 1; break;                            /* ReadTOC */
    default:
        log_once(0xCD000000 | c, "CD command %02X not implemented", c);
        b[0] = stat | 1; b[1] = 0x40;
        respond(ACK_DELAY, INT_ERROR, b, 2); goto done;
    }
    respond(ACK_DELAY, INT_ACK, b, 1);
    if (second) { b[0] = stat; respond(DONE_DELAY, INT_DONE, b, 1); }
done:
    nparam = 0;
}

void cd_tick(int cycles)
{
    if (int_flag) return; /* the previous response has not been acknowledged yet */
    if (qcount) {
        Response *q = &queue[qhead];
        if ((q->delay -= cycles) <= 0) {
            qhead = (qhead + 1) & 7; qcount--;
            deliver(q->irq, q->bytes, q->n);
        }
    } else if (reading && (read_delay -= cycles) <= 0) {
        uint8_t s = stat;
        memset(sector, 0, sizeof sector);
        if (packed) { /* data only: the sector's address is made up, its sub-header and error codes are left zero */
            memset(sector + 1, 0xFF, 10);
            msf(read_lba, sector + 12);
            sector[15] = 2;
            pack_sector(read_lba, sector + 24);
        } else if (disc && read_lba < disc_sectors) {
            fseek(disc, (long)read_lba * 2352, SEEK_SET);
            if (fread(sector, 1, sizeof sector, disc) != sizeof sector) log_once(0xCDEE0000, "short read from disc image");
        }
        read_lba++;
        sectors_read++;
        read_delay = cd_sector_delay;
        deliver(INT_DATA, &s, 1);
    }
}

int cd_next(void)
{
    return int_flag ? 0x7FFFFFFF : qcount ? queue[qhead].delay : reading ? read_delay : 0x7FFFFFFF;
}

uint32_t cd_read(int reg)
{
    switch (reg) {
    case 0: return index_reg | (nparam ? 0 : 8) | 0x10 | (rpos < nresp ? 0x20 : 0) | (data_pos < data_len ? 0x40 : 0);
    case 1: return rpos < nresp ? resp[rpos++] : 0;
    case 2: return data_pos < data_len ? data[data_pos++] : 0;
    default: return 0xE0 | ((index_reg & 1) ? int_flag : int_enable);
    }
}

void cd_write(int reg, uint32_t v)
{
    if (reg == 0) { index_reg = v & 3; return; }
    switch (reg << 4 | index_reg) {
    case 0x10: command((uint8_t)v); break;
    case 0x20: if (nparam < 16) param[nparam++] = (uint8_t)v; break;
    case 0x21: int_enable = v & 0x1F; break;
    case 0x30: /* request: bit 7 makes the sector just read available */
        if (!(v & 0x80)) data_len = 0;
        else if (data_pos >= data_len) { /* asking again mid-sector must not rewind it */
            if (mode & 0x20) { data = sector + 12; data_len = 2340; } /* whole sector */
            else { data = sector + 24; data_len = 2048; }
            data_pos = 0;
        }
        break;
    case 0x31:
        int_flag &= ~(v & 0x1F);
        if (v & 0x40) nparam = 0;
        break;
    default: break; /* audio volume registers */
    }
}

uint8_t cd_loaded[32];
void cd_dma(uint32_t addr, uint32_t bytes)
{
    cd_loaded[(addr & (RAM_SIZE - 1)) >> 16]++;
    if (bytes) cd_loaded[((addr + bytes - 1) & (RAM_SIZE - 1)) >> 16]++;
    uint32_t have = data_pos < data_len ? (uint32_t)(data_len - data_pos) : 0;
    if (have > bytes) have = bytes;
    /* the usual case in one go: a stretch of the sector into plain memory */
    if (have && MEM_FAST(addr) && MEM_WRITABLE && (addr & (RAM_SIZE - 1)) + have <= RAM_SIZE) {
        mem_put(addr, data + data_pos, have);
        addr += have; data_pos += (int)have; bytes -= have;
    }
    while (bytes--) mem_w8(addr++, data_pos < data_len ? data[data_pos++] : 0);
}
