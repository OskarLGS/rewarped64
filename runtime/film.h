/* The player of small films (l_moving_picture.c, l_film_player.c): its record and what all of them share. */
#ifndef FILM_H
#define FILM_H
#include "parts.h"
#include "n_object.h"

enum { /* the player's record */
    P_CLOCK = 0x00, P_LENGTH = 0x04, /* in pictures, by 256 */
    P_USED = 0x08, P_OVER = 0x0C, P_BYTES = 0x10, /* how much memory it took */
    P_NEXT = 0x14, P_WIDTH = 0x18, P_HEIGHT = 0x1C, P_DEPTH = 0x20,
    P_AT_ONCE = 0x24, /* one that fills the screen: unpacked whole to video memory at the start */
    P_ROW = 0x28, P_PICTURE_BYTES = 0x2C, P_COLOUR_BYTES = 0x30,
    P_PICTURE = 0x34, P_COLOURS = 0x38, P_MASK = 0x3C, P_POINTS = 0x40, P_LAST_4K = 0x44, /* places to unpack to */
    P_IN_COLOUR = 0x48, /* and to put its points as colours */
    P_NAME = 0x4C,
    P_FILM = 0x50, /* 0xC: how many pieces; 0x10: their addresses */
    PLAYER = 0x54, /* bytes */
};
enum { COLOURS = 1, PICTURE = 2 }; /* what a piece is: the top two bits of its first byte; 0, the first, how the film is */
enum { CAME_COLOURS = 0x200, CAME_PICTURE = 0x100 };

static inline uint32_t sar(uint32_t v, int by) { return (uint32_t)((int32_t)v >> by); }
#endif
