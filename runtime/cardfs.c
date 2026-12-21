/* Files on a memory card, as the console's kernel offers them to programs.
 *
 * A card has 16 blocks of 8 KB. Block 0 is the directory: its sectors 1 to 15 describe
 * blocks 1 to 15, one sector each:
 *     +0x00  state: 0x51 first block of a file, 0x52 middle, 0x53 last, 0xA0 free
 *     +0x04  file size in bytes (first block only)
 *     +0x08  number of the file's next block, counted from 0, or 0xFFFF
 *     +0x0A  file name (first block only)
 *     +0x7F  every other byte of the sector XORed together
 * A file is a chain of whole blocks. Programs name them "bu00:NAME" for the card in
 * slot 1 and read and write them in multiples of one sector.
 *
 * The layout is the real one, so a card written here opens in other emulators and the
 * other way round.
 *
 * ponytail: slot 1 only, four files open at most, no bad-sector handling. */
#include <string.h>
#include "r64.h"

enum { SECTOR = 128, BLOCK_BYTES = 8192, MAX_OPEN = 4 };

static struct { int used, first; uint32_t pos, size; } open_files[MAX_OPEN];
static char find_pattern[32];
static int find_next;

void cardfs_snap(void)
{
    int i;
    snap_tag("FILE");
    for (i = 0; i < MAX_OPEN; i++) { SNAP(open_files[i].used); SNAP(open_files[i].first); SNAP(open_files[i].pos); SNAP(open_files[i].size); }
    snap_bytes(find_pattern, sizeof find_pattern); SNAP(find_next);
}

static void get_entry(int block, uint8_t *e) { memcpy(e, card_sector_ptr((unsigned)block), SECTOR); }

static void put_entry(int block, uint8_t *e)
{
    int i;
    e[127] = 0;
    for (i = 0; i < 127; i++) e[127] ^= e[i];
    card_write_sector((unsigned)block, e);
}

static const char *card_name(const char *path) /* 0 unless the path is on the card in slot 1 */
{
    return strncmp(path, "bu00:", 5) ? 0 : path + 5;
}

static int matches(const char *pattern, const char *name)
{
    for (; *pattern; pattern++, name++) {
        if (*pattern == '*') return 1;
        if (*pattern != '?' && *pattern != *name) return 0;
    }
    return *name == 0;
}

/* Directory search. Returns the block of the next file that matches, or 0. */
static int find(char name[21], uint32_t *size)
{
    uint8_t e[SECTOR];
    for (; find_next <= 15; find_next++) {
        get_entry(find_next, e);
        if (e[0] != 0x51 || !matches(find_pattern, (char *)e + 10)) continue;
        memcpy(name, e + 10, 20); name[20] = 0;
        memcpy(size, e + 4, 4); *size = LE32(*size);
        return find_next++;
    }
    return 0;
}

int cardfs_first(const char *path, char name[21], uint32_t *size)
{
    const char *p = card_name(path);
    if (!p) return 0;
    strncpy(find_pattern, p, sizeof find_pattern - 1);
    find_next = 1;
    return find(name, size);
}

int cardfs_next(char name[21], uint32_t *size) { return find(name, size); }

static int lookup(const char *name, uint32_t *size)
{
    char found[21];
    strncpy(find_pattern, name, sizeof find_pattern - 1);
    find_next = 1;
    return find(found, size);
}

static void erase_chain(int block)
{
    uint8_t e[SECTOR];
    while (block >= 1 && block <= 15) {
        int next;
        get_entry(block, e);
        next = e[8] | e[9] << 8;
        memset(e, 0, SECTOR);
        e[0] = 0xA0; e[8] = e[9] = 0xFF;
        put_entry(block, e);
        block = next == 0xFFFF ? 0 : next + 1;
    }
}

int cardfs_erase(const char *path)
{
    const char *p = card_name(path);
    uint32_t size;
    int block = p ? lookup(p, &size) : 0;
    if (!block) return 0;
    erase_chain(block);
    return 1;
}

/* mode: 1 read, 2 write, 0x200 create a file of (mode >> 16) blocks. Returns a file number or -1. */
int cardfs_open(const char *path, uint32_t mode)
{
    const char *p = card_name(path);
    uint32_t size = 0;
    int fd, block, i;

    for (fd = 0; fd < MAX_OPEN && open_files[fd].used; fd++) ;
    if (!p || fd == MAX_OPEN) return -1;
    block = lookup(p, &size);
    if (mode & 0x200) {
        int want = (int)(mode >> 16), chain[15], n = 0;
        uint8_t e[SECTOR];
        if (block || want < 1 || want > 15) return -1; /* it exists already, or a silly size */
        for (i = 1; i <= 15 && n < want; i++) {
            get_entry(i, e);
            if ((e[0] & 0xF0) == 0xA0) chain[n++] = i;
        }
        if (n < want) return -1; /* card full */
        size = (uint32_t)want * BLOCK_BYTES;
        for (i = 0; i < n; i++) {
            int next = i + 1 < n ? chain[i + 1] - 1 : 0xFFFF;
            memset(e, 0, SECTOR);
            e[0] = i == 0 ? 0x51 : i + 1 < n ? 0x52 : 0x53;
            e[8] = (uint8_t)next; e[9] = (uint8_t)(next >> 8);
            if (i == 0) { uint32_t le = LE32(size); memcpy(e + 4, &le, 4); strncpy((char *)e + 10, p, 20); }
            put_entry(chain[i], e);
        }
        block = chain[0];
    }
    if (!block) return -1;
    open_files[fd].used = 1; open_files[fd].first = block; open_files[fd].pos = 0; open_files[fd].size = size;
    return fd;
}

int cardfs_close(int fd)
{
    if (fd < 0 || fd >= MAX_OPEN || !open_files[fd].used) return -1;
    open_files[fd].used = 0;
    return fd;
}

int cardfs_seek(int fd, int32_t offset, int whence)
{
    if (fd < 0 || fd >= MAX_OPEN || !open_files[fd].used) return -1;
    open_files[fd].pos = (uint32_t)(whence == 1 ? (int32_t)open_files[fd].pos + offset : offset);
    return (int)open_files[fd].pos;
}

/* Reads or writes whole sectors at the file's position. Returns the bytes done, or -1. */
int cardfs_rw(int fd, uint32_t buf, uint32_t len, int write) /* buf: an address in the program's memory */
{
    uint32_t done;
    if (fd < 0 || fd >= MAX_OPEN || !open_files[fd].used || !mem_byte(buf) || (len % SECTOR) || (open_files[fd].pos % SECTOR)) return -1;
    for (done = 0; done < len && open_files[fd].pos < open_files[fd].size; done += SECTOR, open_files[fd].pos += SECTOR) {
        uint8_t e[SECTOR];
        int block = open_files[fd].first, hops = (int)(open_files[fd].pos / BLOCK_BYTES);
        unsigned sector;
        while (hops-- > 0) { /* walk the chain to the block that holds this position */
            get_entry(block, e);
            block = (e[8] | e[9] << 8) + 1;
            if (block < 1 || block > 15) return -1;
        }
        sector = (unsigned)block * 64 + (open_files[fd].pos % BLOCK_BYTES) / SECTOR;
        if (write) { mem_get(e, buf + done, SECTOR); card_write_sector(sector, e); }
        else mem_put(buf + done, card_sector_ptr(sector), SECTOR);
    }
    return (int)done;
}
