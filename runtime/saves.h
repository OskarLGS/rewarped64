/* The games kept in the memory card (l_card_errands.c, l_card_files.c, l_saves.c; docs/11, "The code of the level files"):
 * the record with everything about them, and the small things all of them do with it. */
#ifndef SAVES_H
#define SAVES_H
#include "parts.h"
#include "disc.h"
#include "n_object.h"

enum {
    SAVES = 0x80060908,       /* points at the record; 0 when it is not there */
    C_ERRAND = 0x00,          /* what is being done with the card: see below */
    C_FLAGS = 0x04,
    C_SLOTS = 0x08,           /* slots looked at, of the card's fifteen */
    C_CHOSEN = 0x0C,          /* the one to write to */
    C_PATIENCE = 0x10, C_WAITED = 0x14, /* pictures: how many to wait, and how many so far */
    C_ASKED = 0x18,           /* the card has to be asked first if it is there */
    C_TRIES = 0x1C,
    C_FILES = 0x20, C_FILE = 0x24, /* how many the card has, and the one whose turn it is */
    C_SLOT = 0x28, SLOT = 0x4C,    /* the slots: */
        S_OURS = 0x00,        /* this game's own file */
        S_ICONS = 0x04, S_FILE = 0x08, S_TITLE = 0x0C,
    C_LIST = 0x49C, FILE_ = 0x28,  /* the card's list of files, as the kernel gives it: first the name */
    C_GAMES = 0x6F4, GAME_KEPT = LATER_DISC ? 0x590 : 0x58C, /* the four games kept, and all of a file of ours */
        K_MARK = 0x00, MARK_OF_OURS = LATER_DISC ? 7 : 6,
        K_EMPTY = 0x04, K_NAME = 0x0C, K_WHICH = 0x28,
        K_SUM = 0x24, K_SALT = 0x278, /* of the first: the sum of them all, and a number at random that goes into it */
        K_VALUES = 0x78, VALUES = 0x80, /* words: the script's variables that are kept */
        TIMES_OF_HALF = LATER_DISC ? 0x2C0 : 0x2BC, K_TIMES = TIMES_OF_HALF,      /* the best times; those of the last levels, as much farther */
    C_ALL = 0x1D74,
    BLOCK_ = 0x80, BLOCKS = 45, /* a file is written and read by blocks */
};
enum { /* errands */
    NONE = 0, LOOK = 1, IDLE = 2, FORMAT = 3, NEW_CARD = 4, READ_FILES = 5, WRITE = 6, WRITE_NEW = 7, WRITE_OVER = 8,
};
enum { /* C_FLAGS */
    F_BUSY = 0x01, F_FAILED = 0x02, F_NO_CARD = 0x04, F_NOT_FORMATTED = 0x08, F_CHANGED = 0x10, F_FULL = 0x40, F_LOADED = 0x80,
    F_NOT_NOW = F_BUSY | F_NO_CARD | F_NOT_FORMATTED,
};
enum { /* the program's variables */
    FLAGS_TOLD = 0x80068FE4,  /* C_FLAGS where the scripts see it */
    VALUES_NOW = 0x8006C2D8, NAME_NOW = 0x8005C014, NAME_SHOWN = 0x80068F54, TIMES_NOW = 0x8006B0E8,
    WHICH_NOW = 0x80069174,   /* the game being played: which of the kept it is */
    G_PICTURES = GAME + 0x1A0, G_ICON = GAME + 0x1A4,
    THE_CARD = 0x8006EA9C,    /* its name as a device */
    IS_OURS = 0x8006EAE0,     /* how the names of this game's files begin */
};

#define saves() r32(SAVES)
static inline uint32_t errand(void) { return r32(saves() + C_ERRAND); }
static inline uint32_t flags(void) { return r32(saves() + C_FLAGS); }
static inline void flags_on(uint32_t f) { uint32_t c = saves(); f |= r32(c + C_FLAGS); w32(c + C_FLAGS, f); w32(FLAGS_TOLD, f); }
static inline void flags_off(uint32_t f) { uint32_t c = saves(); w32(c + C_FLAGS, r32(c + C_FLAGS) & ~f); }
static inline void now(uint32_t e)
{
    uint32_t c = saves();
    w32(c + C_ERRAND, e);
    if ((int32_t)e >= 0 && ((int32_t)e < 2 || e == NEW_CARD)) w32(c + C_ASKED, 1);
    if (e == NONE) flags_off(F_BUSY); else flags_on(F_BUSY);
}
static inline void wait_for(uint32_t pictures) { uint32_t c = saves(); w32(c + C_WAITED, 0); w32(c + C_PATIENCE, pictures); }
/* One picture more; is it enough? */
static inline int waited(void) { uint32_t c = saves(), n = r32(c + C_WAITED); w32(c + C_WAITED, n + 1); return (int32_t)n >= i32(c + C_PATIENCE); }
static inline int still_waiting(void) { uint32_t c = saves(); return i32(c + C_WAITED) < i32(c + C_PATIENCE); }
static inline void nothing_known(uint32_t f) { uint32_t c = saves(); w32(c + C_SLOTS, 0); w32(c + C_WAITED, 0); flags_on(f); }
static inline void from_nothing(uint32_t f) { nothing_known(0); now(NONE); flags_off(0xDF); flags_on(f); }
static inline uint32_t slot(uint32_t n) { return saves() + C_SLOT + n * SLOT; }
static inline void no_titles(void) { uint32_t n; for (n = 0; n < 15; n++) if (saves()) mem_w8(slot(n) + S_TITLE, 0); }
static inline uint32_t kept(uint32_t n) { return saves() + C_GAMES + n * GAME_KEPT; }
#endif
