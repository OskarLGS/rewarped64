/* What the European disc of the third game does with another number (docs/11, "The other two discs"): it shows 25 pictures a second where
 * the USA one shows 30, of 256 lines and not 216. Addresses are not here: tools/handfor.py puts those in. */
#ifndef DISC_H
#define DISC_H
#ifdef R64_EUR
#define PAL(usa, europe) (europe)
#else
#define PAL(usa, europe) (usa)
#endif
#if defined R64_EUR || defined R64_JPN
#define LATER_DISC 1 /* the two discs that came after the USA one have some things of their own */
#define HELD_WORDS 18 /* one bit for each page of a level file: theirs are longer */
#else
#define LATER_DISC 0
#define HELD_WORDS 8
#endif
#define PAST_HELD (4 * (HELD_WORDS - 8)) /* how much further what comes after them is, in a saved game's record */
#define A_SECOND PAL(30, 25) /* pictures */
#define PICTURE_TIME PAL(34, 41) /* thousandths of a second: two frames */
#define LONGEST_STEP (3 * PICTURE_TIME) /* that a step of the clock counts for */
#define SPEED_PARTS (A_SECOND * PICTURE_TIME) /* 1,020 or 1,025: speeds are for a second */
#define TALL PAL(0xD8, 0x100) /* lines of the picture that are seen */
#define MIDDLE_LINE (TALL / 2)
#define SCREEN_CORNER ((uint32_t)(TALL + 1) << 16 | 0x200) /* past its bottom and its right */
#define FOR_SCREEN(v) PAL((v) * 160 >> 8, (v) * 192 >> 8) /* a height for the screen, whose dots are not square */
#define LEFT_ABOVE PAL(0xC, 0) /* lines left out above */
#endif
