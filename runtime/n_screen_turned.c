/* The picture shown put again into the next one (USA 80016D8C, 80017834): turned about its middle, when the game goes from
 * a level to another, and pushed aside, when it shakes. The words at 0x80061A78 hold the pictures' records: at +8 the one
 * shown, at +0xC the one being made, whose next free place for commands is at +8 and whose order table's front is at
 * +0x201C. Names are guesses from what they do. In parts (parts.h): the game's drawing library is called. */
#include "parts.h"
#include "n_object.h"

/* The original keeps in other registers, on the European disc, where the top edge's middle is and where the right one's, and
 * the vector down the screen. */
#ifdef R64_EUR
#define ACROSS_DOWN R[S5]
#define DOWN_DOWN R[S6]
#define TOP_KEPT(v) w32(R[SP] + 0x14, v)
#define TOP_Y r32(R[SP] + 0x14)
#define RIGHT_KEPT(v) (R[S3] = (v))
#define RIGHT_X R[S3]
#else
#define ACROSS_DOWN R[S3]
#define DOWN_DOWN R[S5]
#define TOP_KEPT(v) (R[S6] = (v))
#define TOP_Y R[S6]
#define RIGHT_KEPT(v) w32(R[SP] + 0x14, v)
#define RIGHT_X r32(R[SP] + 0x14)
#endif

enum { PICTURES = 0x80061A78, SHOWN = PICTURES + 8, MADE = PICTURES + 0xC, SHOWN_AREA = 0x2034, FRONT = 0x201C };

/* n bytes of the picture's room for commands. */
static uint32_t room_for(uint32_t n)
{
    uint32_t p = r32(MADE), at = r32(p + 8);
    w32(p + 8, at + n);
    return at;
}

/* One quarter of the picture as a command with a texture: the middle of the screen and three corners, each with the place
 * of its texture, x in the low byte. */
static void quarter(uint32_t to, uint32_t page, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t x3, uint32_t y3, uint32_t left, uint32_t right, uint32_t from, uint32_t down)
{
    mem_w16(to + 0x16, page);
    mem_w16(to + 0x08, 0x100); mem_w16(to + 0x0A, MIDDLE_LINE);
    mem_w16(to + 0x10, x1); mem_w16(to + 0x12, y1);
    mem_w16(to + 0x18, x2); mem_w16(to + 0x1A, y2);
    mem_w16(to + 0x20, x3); mem_w16(to + 0x22, y3);
    mem_w8(to + 0x0C, left);  mem_w8(to + 0x0D, from);
    mem_w8(to + 0x14, right); mem_w8(to + 0x15, from);
    mem_w8(to + 0x1C, left);  mem_w8(to + 0x1D, down);
    mem_w8(to + 0x24, right); mem_w8(to + 0x25, down);
}

/* Room for a quarter, in s0, half as bright; then which texture page the shown picture's half is. */
#define QUARTER_BEGUN(half, ret) \
    R[S0] = room_for(0x28); \
    mem_w8(R[S0] + 4, 0x80); mem_w8(R[S0] + 5, 0x80); mem_w8(R[S0] + 6, 0x80); \
    R[A0] = 2; R[A1] = 0; R[A2] = (uint32_t)(i16(r32(SHOWN) + SHOWN_AREA) + (half)); R[A3] = 0; \
    CALL(8004F1E4, 4, ret)
/* Made a command of its kind, half see-through, and put in front of all. */
#define QUARTER_PUT(kind_ret, blend_ret, ret) \
    R[A0] = R[S0]; \
    CALL(8004F2F4, 1, kind_ret); \
    R[A0] = R[S0]; R[A1] = 1; \
    CALL(8004F2A4, 2, blend_ret); \
    R[A0] = r32(MADE) + FRONT; R[A1] = R[S0]; \
    CALL(8004F244, 2, ret)

/* The four quarters turned by a0 (4,096 to the turn), a little larger than they are. The saved registers hold what the
 * original keeps in them, sums of the two vectors: (s1, s2) across the turned screen, (s3, s5) down it. */
uint32_t picture_turned(uint32_t pc)
{
    uint32_t s, c;
    switch (pc) {
    case 0:
        frame_in(0x40, 0x18, 9);
        R[S0] = R[A0];
        CALL(8003C2F0, 1, 80016DC0);
        R[S1] = R[V0];
        R[A0] = R[S0];
        CALL(8003C364, 1, 80016DCC);
        s = R[S1] * 67; c = R[V0] * 67; /* 268 dots across, 134 down */
        R[S1] = (uint32_t)((int32_t)(c << 10) >> 20);
        R[S2] = (uint32_t)((int32_t)(s << 10) >> 20);
        ACROSS_DOWN = (uint32_t)((int32_t)(s << 9) >> 20);
        DOWN_DOWN = (uint32_t)((int32_t)(c << 9) >> 20);
        QUARTER_BEGUN(0, 80016E54);
        w32(R[SP] + 0x10, 0x100 - R[S1]); /* where the left edge's middle goes */
        R[S8] = R[S2] + MIDDLE_LINE;
        R[S7] = 0x100 - ACROSS_DOWN; TOP_KEPT(MIDDLE_LINE - DOWN_DOWN); /* and the top edge's */
        quarter(R[S0], R[V0], r32(R[SP] + 0x10), R[S8], R[S7], TOP_Y, R[S7] - R[S1], R[S2] - (DOWN_DOWN - MIDDLE_LINE), 0xFF, 0, PAL(0x77, 0x7F), 0);
        QUARTER_PUT(80016EE4, 80016EF0, 80016F08);
        QUARTER_BEGUN(0, 80016F54);
        s = R[S8];
        R[S8] = ACROSS_DOWN + 0x100; DOWN_DOWN += MIDDLE_LINE; /* the bottom edge's */
        quarter(R[S0], R[V0], r32(R[SP] + 0x10), s, R[S8], DOWN_DOWN, R[S8] - R[S1], R[S2] + DOWN_DOWN, 0xFF, 0, PAL(0x78, 0x80), PAL(0xEF, 0xFF));
        QUARTER_PUT(80016FCC, 80016FD8, 80016FF0);
        QUARTER_BEGUN(0x100, 80017040);
        RIGHT_KEPT(R[S1] + 0x100); R[S4] = MIDDLE_LINE - R[S2]; /* the right edge's */
        ACROSS_DOWN = R[S1] - (ACROSS_DOWN - 0x100);
        quarter(R[S0], R[V0], RIGHT_X, R[S4], R[S7], TOP_Y, ACROSS_DOWN, TOP_Y - R[S2], 0, 0xFF, PAL(0x77, 0x7F), 0);
        QUARTER_PUT(800170C4, 800170D0, 800170E8);
        QUARTER_BEGUN(0x100, 80017138);
        R[S1] += R[S8];
        s = DOWN_DOWN;
        DOWN_DOWN -= R[S2];
        quarter(R[S0], R[V0], RIGHT_X, R[S4], R[S8], s, R[S1], DOWN_DOWN, 0, 0xFF, PAL(0x78, 0x80), PAL(0xEF, 0xFF));
        QUARTER_PUT(800171B0, 800171BC, 800171D4);
        return frame_out(0x40, 0x18, 9);
    default:
        return leave_it(pc);
    }
}

/* The registers again: the picture's left edge, its top (with what is left out above it), the black rectangle's record. */
#ifdef R64_EUR
#define LEFT_EDGE R[S4]
#define TOP_EDGE R[S5]
#define BAR R[S3]
#define BAR_TOP R[S5]
#else
#define LEFT_EDGE R[S5]
#define TOP_EDGE R[S1]
#define BAR R[S4]
#define BAR_TOP R[S3]
#endif

/* A black rectangle, BAR: its record's four corners. */
static void black(uint32_t left, uint32_t top, uint32_t right, uint32_t bottom)
{
    uint32_t to = BAR;
    mem_w16(to + 0x08, left); mem_w16(to + 0x0A, top); mem_w16(to + 0x0C, right); mem_w16(to + 0x0E, top);
    mem_w16(to + 0x10, left); mem_w16(to + 0x12, bottom); mem_w16(to + 0x14, right); mem_w16(to + 0x16, bottom);
    mem_w8(to + 4, 0); mem_w8(to + 5, 0); mem_w8(to + 6, 0);
}
#define BLACK_PUT(kind_ret, ret) \
    R[A0] = BAR; \
    CALL(8004F2D4, 1, kind_ret); \
    R[S0] = PICTURES; \
    R[A0] = r32(MADE) + FRONT; R[A1] = BAR; \
    CALL(8004F244, 2, ret)

/* The next picture drawn pushed aside by a0 steps, 12 dots and a half across and 7 and a half down each, a1 the steps of
 * the one before, and three black bars over what that leaves uncovered. The distance to the screen that the projection
 * takes is then what the level says less what is left over of it, a 24th part of it counted as many times as steps. */
uint32_t picture_pushed(uint32_t pc)
{
    uint32_t to, n, was;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 7);
        R[S6] = n = R[A0];
        was = R[A1];
        LEFT_EDGE = n * 100 >> 3;
        TOP_EDGE = n * 60 >> 3;
        BAR = room_for(0x18);
        to = r32(SHOWN);
        mem_w16(to + SHOWN_AREA + 8, (r32(to) == 1 ? 0x200 : 0) - LEFT_EDGE);
        mem_w16(r32(SHOWN) + SHOWN_AREA + 10, LEFT_ABOVE - TOP_EDGE);
        if (n) {
            LEFT_EDGE = was * 100 >> 3; /* the edges are where the picture shown was */
            TOP_EDGE = was * 60 >> 3;
            R[S2] = LEFT_EDGE + 0x200 - n * 25;
            BAR_TOP = TOP_EDGE - LEFT_ABOVE;
            R[S1] = TOP_EDGE + PAL(0xE4, 0x100);
            black(R[S2], BAR_TOP, LEFT_EDGE + 0x200, R[S1]);
            BLACK_PUT(80017960, 80017978);
            BAR = room_for(0x18);
            black(LEFT_EDGE, R[S1] - R[S6] * 15, R[S2], R[S1]);
            BLACK_PUT(800179D4, 800179E4);
            BAR = room_for(0x18);
            black(LEFT_EDGE, BAR_TOP, LEFT_EDGE + (R[S6] * 9 >> 3), R[S1]);
            BLACK_PUT(80017A3C, 80017A4C);
        }
        CALL(80025C0C, 0, 80017A54);
        n = R[V0];
        n -= (uint32_t)((int32_t)n / 24) * R[S6];
        if (r32(0x80065C90 + 0xC4) != n) {
            w32(0x80065C90 + 0xC4, n);
            R[A0] = n;
            CALL(8004F724, 1, 80017AA0);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x30, 0x10, 7);
    default:
        return leave_it(pc);
    }
}
