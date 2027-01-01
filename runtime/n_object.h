/* An object of the game: where in its record each thing is, for the functions rewritten by hand that move it. */
enum {
    O_RECORD = 0x08,   /* its second record: what its picture is now (n_object_frame.c), and its matrix */
    O_CARRIED = 0x58,  /* an object standing on it */
    O_AT = 0x60,       /* where it is: x, y, z */
    O_TURN = 0x6C,     /* the way it is turned: sideways, about the vertical, tilt */
    O_SIZE = 0x78,     /* three scales */
    O_SPEED = 0x84,    /* x, y, z, for each 1,020th... of the clock's step (per_step, n_movement.c) */
    O_TURNING = 0x90,  /* how fast it turns to its heading */
    O_HEADING = 0x94, O_PITCH = 0x98,
    O_ASIDE = 0xA0,    /* how far from the path it follows */
    O_IS = 0xA8,       /* what happened to it, a bit each: on the ground, against something, arrived... */
    O_DOES = 0xAC,     /* what has to be done for it every picture, a bit each */
    O_PLACE = 0xC0, O_TOP = 0xBC, O_EVERY = 0xC8, /* its script: where it is, its stack's top, and the part run every picture */
    O_WAIT = 0xD4, O_SINCE = 0xDC, O_ANIM = 0xE8, O_PATH = 0xF0, O_ALONG = 0xF4, O_FLOOR = 0xFC,
    O_STATE = 0x100,   /* of the hero: bits, and in the top four what he rides or wears */
    O_PACE = 0x104, O_MODE = 0x108, O_LANDED = 0x110, O_FALL = 0x114, O_KIND = 0x120,
    O_REACH = 0x134,   /* how far from the path it may go */
};
enum {
    GAME = 0x80068E98,          /* the game's own variables, most of them */
    G_TIME = GAME + 0x54,       /* pictures so far */
    G_TURN_OF = GAME + 0x50,    /* the object whose turn it is */
    G_FLAGS = GAME + 0x84,      /* what is switched on: a bit for each kind of object to move, another to draw */
    HERO = 0x80060A90,
    CLOCK = 0x80061A7C,         /* points at a record with, at 0x18, how much of the clock the last picture took */
    PAD = 0x80065BC8,           /* the pad as the game reads it: the way asked for (0x3C), how much (0x40), 8 for none (0x44) */
};

/* What a level page's going away needs to know of it, kept from when it came (n_page_finish.c): its number, and the records of its items,
 * which are between `first` and `last`; for those of the kind that has something to do when it goes, where their word with the flag is, in
 * the page. look: there is more to it than that, the page has to be read. */
enum { FINISHED_PAGES = 24 /* the game has 22 places at most */, FLAGS_MOST = 8 /* and that, what one page has on the three discs */ };
typedef struct { uint32_t page, first, last; uint16_t items; uint8_t look, n_flags; uint16_t flag[FLAGS_MOST]; } FinishedPage;
extern FinishedPage finished_pages[FINISHED_PAGES];

/* The game's functions keep their caller's registers s0, s1... one after the other in the stack, and ra last. */
static inline __attribute__((always_inline)) void frame_in(uint32_t size, uint32_t at, uint32_t n)
{
    uint32_t i, sp = R[SP] -= size;
#pragma GCC unroll 9
    for (i = 0; i < n; i++) w32(sp + at + i * 4, R[i == 8 ? S8 : S0 + i]);
    w32(sp + at + n * 4, R[RA]);
}
static inline __attribute__((always_inline)) uint32_t frame_out(uint32_t size, uint32_t at, uint32_t n) /* answers ra, where to go on */
{
    uint32_t i, sp = R[SP];
#pragma GCC unroll 9
    for (i = 0; i < n; i++) R[i == 8 ? S8 : S0 + i] = r32(sp + at + i * 4);
    R[SP] = sp + size;
    return R[RA] = r32(sp + at + n * 4);
}
int object_box(uint32_t o, uint32_t out); /* n_object_box.c; 0 = left to the original, nothing touched */
int object_frame_now(void); /* n_object_frame.c; the same */
int32_t clock_step(void);
