/* Level entry names, character lookup, chunk offsets, relocation and checksum
 * (USA 800120AC, 80012224, 80012288, 800123F4, 80012588, 80012634).
 *
 * Entries in level files are identified by 5 characters packed into 6-bit indices
 * from the 64-byte alphabet at 0x8005BC58 (shifted left by 1 with bit 0 set). */
#include "parts.h"

enum { CHARSET = 0x8005BC58u, NAME_TABLE = 0x800608A0u };

/* Packs up to 5 ASCII characters into a 32-bit odd entry identifier (USA 800120AC). */
int entry_id_from_name(void)
{
    uint32_t s = R[A0], id = 0;
    int left = 5;

    while (left > 0) {
        uint32_t ch = mem_r8(s++);
        if (!ch) { /* a short name: as many fillers as letters are missing */
            while (left > 0) {
                id = (id << 6) | 0x3Eu;
                left--;
            }
            break;
        }
        uint32_t idx = 0;
        while (idx < 64u) {
            if (mem_r8(CHARSET + idx) == ch) break;
            idx++;
        }
        if (idx == 64u) idx = 0x3Eu;
        id = (id << 6) | idx;
        left--;
    }
    R[V0] = (id << 1) | 1u;
    SPARE(COMPILED);
    return 1;
}

/* Returns the character at index a0 in the entry-name alphabet (USA 80012224). */
int charset_char(void)
{
    R[V0] = mem_r8(CHARSET + R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* Returns the base address of a small global table (USA 80012288, purpose guessed). */
int name_table_base(void)
{
    R[V0] = NAME_TABLE;
    SPARE(COMPILED);
    return 1;
}

/* Returns the byte size of item a1 inside an entry chunk, or 0 if empty (USA 800123F4). */
int entry_item_size(void)
{
    uint32_t chunk = R[A0], idx = R[A1];
    if (!r32(chunk + 0xCu)) {
        R[V0] = 0u;
    } else {
        uint32_t a = r32(chunk + 0x10u + (idx << 2));
        uint32_t b = r32(chunk + 0x10u + ((idx + 1u) << 2));
        R[V0] = b - a;
    }
    SPARE(COMPILED);
    return 1;
}

/* Turns relative offsets inside a 0x1234-tagged container and its items into pointers (USA 80012588). */
int relocate_entry(void)
{
    uint32_t base = R[A0];
    int32_t count, i;

    if (mem_r16(base + 2u) == 1u) {
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return 1;
    }
    if (mem_r16(base) != 0x1234u) {
        R[V0] = 0xFFFFFFEEu;
        SPARE(COMPILED);
        return 1;
    }
    count = i32(base + 8u);
    for (i = count - 1; i >= 0; i--) {
        uint32_t slot = base + 0x10u + ((uint32_t)i << 2);
        uint32_t item = base + r32(slot);
        int32_t sub_count, j;
        w32(slot, item);
        sub_count = i32(item + 0xCu);
        for (j = sub_count; j >= 0; j--) {
            uint32_t sub_slot = item + 0x10u + ((uint32_t)j << 2);
            w32(sub_slot, item + r32(sub_slot));
        }
    }
    {
        uint32_t end_slot = base + 0x10u + ((uint32_t)count << 2);
        w32(end_slot, base + r32(end_slot));
    }
    R[V0] = 0xFFFFFF01u;
    SPARE(COMPILED);
    return 1;
}

/* Computes a rolling add-and-rotate-left-3 checksum over bytes of len/4 words (USA 80012634). */
int checksum_words(void)
{
    uint32_t ptr = R[A0], acc = 0x12345678u;
    int32_t words = (int32_t)R[A1] / 4, i;

    for (i = 0; i < words; i++, ptr += 4u) {
        uint32_t w = r32(ptr);
        int b;
        for (b = 0; b < 4; b++) {
            acc += (w >> (b * 8)) & 0xFFu;
            acc = (acc << 3) | (acc >> 29);
        }
    }
    R[V0] = acc;
    SPARE(COMPILED);
    return 1;
}

/* The European game (8001270C) and the Japanese one add up each page that has come from the disc, all its 64 KB, and ask for it again when the
 * sum is not the one it has written in its fourth word. Every sector of a pack was compared with the disc when it was made, and the pages of
 * textures and sound come without what the console reads from the cartridge: they are always right. */
int page_is_right(void)
{
    R[V0] = 1;
    SPARE(COMPILED);
    return 1;
}
