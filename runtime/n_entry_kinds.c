/* What kind an entry of a level file is, and how many of one kind a level has (USA 80012144, 800122A0, 800122E4).
 * An entry's name (n_entry_names.c) ends in a letter, and that letter says what kind of thing the entry holds; the
 * numbers for the letters are the game's own and their meanings are not known here. */
#include "parts.h"

enum { CHARSET = 0x8005BC58u };

/* The number for each letter A to Z; 0 for a letter that names no kind. */
static const uint8_t KIND_OF_LETTER[26] = {
    0x0C, 0x13, 0x0B, 0x15, 0, 0, 2, 0, 0x10, 0, 0, 6, 0x0D,
    0x0E, 0x14, 0, 0, 0x11, 4, 5, 0x12, 1, 3, 0x0F, 0, 7,
};

/* The kind of the entry whose packed name is a0: the last of its five characters, looked up in the alphabet, a letter. */
static uint32_t kind_of_name(uint32_t id)
{
    uint32_t letter = mem_r8(CHARSET + ((id >> 1) & 0x3Fu)) - 0x41u;
    return letter < 26u ? KIND_OF_LETTER[letter] : 0u;
}

int entry_kind_of_name(void)
{
    R[V0] = kind_of_name(R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* The kind of an entry's record (a0: the entry's address first, its name second): when the entry is not loaded (the first
 * word has a low bit set) from the name, otherwise a number in the entry's own header. */
static uint32_t kind_of_record(uint32_t rec)
{
    uint32_t w = r32(rec);
    return (w & 3u) ? kind_of_name(r32(rec + 4u)) : r32(w + 8u);
}

int entry_kind_of_record(void)
{
    R[V0] = kind_of_record(R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* How many entries of the kind a1 the level index (the header at +0x18 of a0) lists: its records are 8 bytes each from
 * +0x520, as many as the count at +0x404. */
int entry_kind_count(void)
{
    uint32_t header = r32(R[A0] + 0x18u), rec = header + 0x520u, n = 0;
    int32_t i;

    for (i = i32(header + 0x404u) - 1; i >= 0; i--, rec += 8u)
        if (kind_of_record(rec) == R[A1]) n++;
    R[V0] = n;
    SPARE(COMPILED);
    return 1;
}
