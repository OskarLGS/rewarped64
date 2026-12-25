/* The small pieces of the graphics library that fill in or link the commands for the graphics chip (USA 8004F1A4,
 * 8004F1E4, 8004F224, 8004F244, 8004F284, 8004F2A4, 8004F2D4, 8004F2F4, 8004F314). None of them touches the chip itself:
 * they work on records in main memory. A command starts with a word whose top byte says how many words follow and whose
 * low three bytes are the address of the next command in the list; the code of the command is in the byte at +7.
 * Names and meanings are guesses from what the functions read and write. */
#include "parts.h"

/* Writes a1 (a byte) over a2 bytes from a0. Answers -1, as the loop of the original ends (USA 8004F1A4). */
int bytes_filled(void)
{
    uint32_t at = R[A0], n = R[A2];
    uint32_t i;
    for (i = 0; i < n; i++) mem_w8(at + i, R[A1]);
    R[V0] = 0xFFFFFFFFu;
    if (n) R[V1] = 0xFFFFFFFFu;
    return 1;
}

/* The word that says which texture page a picture is read from: a0 colour depth (2 bits) and a1 how it is blended
 * (2 bits) go to bits 7 and 5; a2 is the page's left edge (bits 0 to 3 from the multiples of 64) and a3 its top edge
 * (bit 4 from 256, bit 11 from 512) (USA 8004F1E4). */
int texture_page_word(void)
{
    uint32_t tp = R[A0], blend = R[A1], x = R[A2], y = R[A3];
    uint32_t low = (y & 0x100u) >> 4;
    R[V1] = low;
    R[V0] = (tp & 3u) << 7 | (blend & 3u) << 5 | low | (x & 0x3FFu) >> 6 | (y & 0x200u) << 2;
    return 1;
}

/* The word that says where a palette is: a0 is its left edge in video memory (in sixteens), a1 its row (USA 8004F224). */
int palette_word(void)
{
    R[V0] = (R[A1] << 6 | ((uint32_t)((int32_t)R[A0] >> 4) & 0x3Fu)) & 0xFFFFu;
    return 1;
}

/* Puts the command a1 after the one at a0 in a list: a1 takes over the link a0 had, a0 now links to a1 (USA 8004F244).
 * Answers what the two words end up as, v1 for a1's and v0 for a0's. */
int command_linked(void)
{
    uint32_t a = R[A0], b = R[A1], first;
    first = (r32(b) & 0xFF000000u) | (r32(a) & 0x00FFFFFFu);
    w32(b, first);
    R[V1] = first;
    R[V0] = (r32(a) & 0xFF000000u) | (b & 0x00FFFFFFu);
    w32(a, R[V0]);
    return 1;
}

/* Marks the command at a0 as the last of its list: its link becomes 0xFFFFFF (USA 8004F284). */
int command_ends_list(void)
{
    R[V1] = 0x00FFFFFFu;
    R[V0] = r32(R[A0]) | 0x00FFFFFFu;
    w32(R[A0], R[V0]);
    return 1;
}

/* Turns the blending of the command at a0 (bit 1 of its code byte at +7) on or off, as a1 says (USA 8004F2A4). */
int command_blending(void)
{
    uint32_t code = mem_r8(R[A0] + 7u);
    R[V0] = R[A1] ? code | 2u : code & 0xFDu;
    mem_w8(R[A0] + 7u, R[V0]);
    return 1;
}

/* Two commands' kinds: 3 words with code 0x28, and 9 words with code 0x2C (USA 8004F2D4, 8004F2F4). */
int command_is_flat_quad(void)
{
    mem_w8(R[A0] + 3u, 5);
    mem_w8(R[A0] + 7u, 0x28);
    R[V0] = 0x28;
    return 1;
}

int command_is_shaded_quad(void)
{
    mem_w8(R[A0] + 3u, 9);
    mem_w8(R[A0] + 7u, 0x2C);
    R[V0] = 0x2C;
    return 1;
}

/* Makes the command at a0 one that copies a rectangle of video memory: a1 is the rectangle (x, y, then its width and
 * height as two halves at +4 and +6), a2 and a3 where it goes. A rectangle with nothing in it makes a command of no
 * words (USA 8004F314). */
int copy_command(void)
{
    uint32_t cmd = R[A0], rect = R[A1], words = 5;
    if (!mem_r16(rect + 4u) || !mem_r16(rect + 6u)) words = 0; /* the halves are tested as they come */
    w32(cmd + 4u, 0x01000000u);
    w32(cmd + 8u, 0x80000000u);
    mem_w8(cmd + 3u, words);
    w32(cmd + 0x10u, R[A3] << 16 | (R[A2] & 0xFFFFu));
    w32(cmd + 0xCu, r32(rect));
    R[V0] = r32(rect + 4u);
    w32(cmd + 0x14u, R[V0]);
    R[V1] = R[A2] & 0xFFFFu;
    return 1;
}
