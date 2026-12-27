/* The players of small films, in the extra code file (docs/11, "The code of the level files"; what they unpack with is
 * in l_moving_picture.c): there are four at most, with one stretch of memory for all, given from its start on. */
#include "film.h"

enum { /* what they share */
    POOL = 0x800721F0, POOL_MANY = POOL, POOL_PLAYERS = POOL + 0x04, POOL_BLOCK = POOL + 0x08, POOL_LEFT = POOL + 0x0C, POOL_FREE = POOL + 0x10,
    POOL_MASK = POOL + 0x14, POOL_POINTS = POOL + 0x18, POOL_LAST_4K = POOL + 0x1C, POOL_IN_COLOUR = POOL + 0x20,
    ON_SCREEN = POOL + 0x24, /* the player that fills the screen, if there is one */
    THE_LEVEL = 0x80060ABC,
    WENT_WELL = 0u - 255u, NO_MEMORY = 0u - 15u,
};

/* A film that fills the screen: its pictures, one under another, to video memory. 8006EB2C */
uint32_t film_to_video_memory(uint32_t pc)
{
    uint32_t i, from, to, colours;
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        frame_in(0x38, 0x18, 6);
        R[S2] = R[A0];
        R[A0] = 8; R[A1] = 1; CALL(80013B00, 2, 8006EB5C); /* four kinds of things off meanwhile */
        R[A0] = 9; R[A1] = 1; CALL(80013B00, 2, 8006EB68);
        R[A0] = 12; R[A1] = 1; CALL(80013B00, 2, 8006EB74);
        R[A0] = 13; R[A1] = 1; CALL(80013B00, 2, 8006EB80);
        R[S3] = r32(R[S2] + P_HEIGHT);
        R[S5] = r32(R[S2] + P_WIDTH) * R[S3];
        mem_w16(R[SP] + 0x10, 0); mem_w16(R[SP] + 0x12, 0x100); /* the rectangle: x, y, width, height */
        mem_w16(R[SP] + 0x14, r32(R[S2] + P_WIDTH)); mem_w16(R[SP] + 0x16, R[S3]);
        R[S4] = r32(R[S2] + P_LENGTH);
        R[S0] = r32(R[S2] + P_COLOURS);
        for (R[S1] = 0; (int32_t)R[S1] < (int32_t)R[S4]; R[S1] += 0x100) {
            R[A0] = R[S2]; R[A1] = R[S1];
            CALL_AT(0x8006ECF4, 2, 8006EBC4);
            from = r32(R[S2] + P_PICTURE); to = r32(R[S2] + P_IN_COLOUR); colours = R[S0];
            for (i = 0; (int32_t)i < (int32_t)sar(R[S5], 2); i++, from += 4, to += 8) {
                uint32_t four = r32(from);
                w32(to, mem_r16(colours + (four >> 7 & 0x1FE)) << 16 | mem_r16(colours + (four & 0xFF) * 2));
                w32(to + 4, mem_r16(colours + (four >> 24) * 2) << 16 | mem_r16(colours + (four >> 15 & 0x1FE)));
            }
            R[A0] = R[SP] + 0x10; R[A1] = r32(R[S2] + P_IN_COLOUR);
            CALL(8004C8AC, 2, 8006EC54);
            R[A0] = 0;
            CALL(8004C600, 1, 8006EC5C);
            mem_w16(R[SP] + 0x12, mem_r16(R[SP] + 0x12) + R[S3]);
        }
        return frame_out(0x38, 0x18, 6);
    default: return leave_it(pc);
    }
}

/* Copies the first picture of the one that fills the screen to where the next screen is drawn. 8006EC9C */
uint32_t film_on_screen(uint32_t pc)
{
    uint32_t player;
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        player = r32(ON_SCREEN);
        frame_in(0x20, 0x18, 0);
        if (player) {
            mem_w16(R[SP] + 0x10, 0); mem_w16(R[SP] + 0x12, 0x108);
            mem_w16(R[SP] + 0x14, r32(player + P_WIDTH)); mem_w16(R[SP] + 0x16, 0xF0);
            R[A0] = R[SP] + 0x10; R[A1] = (uint32_t)i16(r32(0x80061A80) + 0x2034); R[A2] = 0;
            CALL(8004C96C, 3, 8006ECE4);
        }
        return frame_out(0x20, 0x18, 0);
    default: return leave_it(pc);
    }
}

/* On, or back, to a moment (a1) of the film. Answers what came, a bit each. 8006ECF4 */
uint32_t film_goes_to(uint32_t pc)
{
    uint32_t n;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S2] = R[A0]; R[S3] = R[A1]; R[S1] = 0;
        if (i32(R[S2] + P_CLOCK) < 0) {
            CALL_AT(0x8006EDCC, 1, 8006ED30);
            R[S1] = R[V0];
        }
        R[S0] = (int32_t)R[S3] < 0 ? 0 : sar(R[S3], 8);
        n = sar(r32(R[S2] + P_LENGTH), 8);
        if ((int32_t)R[S0] >= (int32_t)n) { R[S0] = n - 1; R[S3] = (n << 8) - 1; }
        if ((int32_t)(R[S0] - sar(r32(R[S2] + P_CLOCK), 8)) < 0) { /* back: from the start */
            R[A0] = R[S2];
            CALL_AT(0x8006EDCC, 1, 8006ED84);
            R[S1] |= R[V0];
        }
        R[A1] = R[S0] - sar(r32(R[S2] + P_CLOCK), 8);
        if (R[A1]) {
            R[A0] = R[S2];
            CALL_AT(0x8006EE04, 2, 8006EDA4);
            R[S1] |= R[V0];
        }
        R[V0] = R[S1];
        w32(R[S2] + P_CLOCK, R[S3]);
        return frame_out(0x28, 0x10, 4);
    default: return leave_it(pc);
    }
}

/* To its first picture. 8006EDCC */
uint32_t film_from_the_start(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0]; R[A1] = 1;
        w32(R[S0] + P_CLOCK, 0u - 0x100); w32(R[S0] + P_NEXT, 0);
        CALL_AT(0x8006EE04, 2, 8006EDF0);
        w32(R[S0] + P_CLOCK, 0);
        return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* What came (a3) of a player (a0) goes to video memory: a1 and a2 say where. 8006F21C */
uint32_t film_shown(uint32_t pc)
{
    uint32_t picture, colours;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x18, 0);
        picture = R[A3] & CAME_PICTURE ? r32(R[A0] + P_PICTURE) : 0;
        colours = R[A3] & CAME_COLOURS ? r32(R[A0] + P_COLOURS) : 0;
        R[V0] = 1;
        if (picture || colours) {
            R[A0] = 1; R[A3] = colours;
            w32(R[SP] + 0x10, picture); w32(R[SP] + 0x14, 1);
            CALL(80018820, 4, 8006F270);
        }
        return frame_out(0x20, 0x18, 0);
    default: return leave_it(pc);
    }
}

/* A free player with memory for pictures so wide and high, of so many bits a point: its record, or 0. */
static uint32_t player_for(uint32_t wide, uint32_t high, uint32_t depth, uint32_t at_once)
{
    const uint32_t row = depth == 16 ? wide * 2 : depth == 24 ? wide * 3 : depth == 4 ? sar(wide, 1) : wide;
    const uint32_t colours = depth == 16 || depth == 24 ? 0 : depth == 4 ? 0x20 : 0x200;
    const uint32_t picture = (high * row + 15) & ~15u, bytes = picture + ((colours + 15) & ~15u);
    uint32_t p = r32(POOL_PLAYERS), i, free;
    for (i = 0; ; i++, p += PLAYER) {
        if ((int32_t)i >= i32(POOL_MANY)) return 0;
        if (!r32(p + P_USED)) break;
    }
    if (r32(POOL_LEFT) < bytes) return 0;
    free = r32(POOL_FREE);
    w32(p + P_USED, 1);
    w32(p + P_BYTES, bytes);
    w32(p + P_PICTURE, free); w32(p + P_COLOURS, free + picture);
    w32(POOL_FREE, free + bytes); w32(POOL_LEFT, r32(POOL_LEFT) - bytes);
    w32(p + P_MASK, r32(POOL_MASK)); w32(p + P_POINTS, r32(POOL_POINTS));
    w32(p + P_LAST_4K, r32(POOL_LAST_4K)); w32(p + P_IN_COLOUR, r32(POOL_IN_COLOUR));
    w32(p + P_WIDTH, wide); w32(p + P_HEIGHT, high); w32(p + P_DEPTH, depth); w32(p + P_AT_ONCE, at_once);
    w32(p + P_ROW, row); w32(p + P_PICTURE_BYTES, high * row); w32(p + P_COLOUR_BYTES, colours);
    return p;
}
/* 8006F3C4 */
uint32_t film_player(uint32_t pc)
{
    (void)pc;
    R[V0] = player_for(R[A0], R[A1], R[A2], R[A3]);
    return R[RA];
}

/* Begins the film of this name (a0: where it is): its player, or 0. 8006F280 */
uint32_t film_begins(uint32_t pc)
{
    uint32_t how, i, n;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 5);
        R[S4] = R[A0]; R[A1] = R[A2] = 1;
        CALL(800142B4, 3, 8006F2AC);
        R[S3] = R[V0]; R[S1] = 0; how = 0;
        n = r32(R[S3] + 0xC);
        for (i = 0; (int32_t)i < (int32_t)n; i++) {
            uint32_t piece = r32(R[S3] + 0x10 + i * 4), what = mem_r8(piece) >> 6;
            if (!what) how = piece;
            else if (what == PICTURE) R[S1]++;
        }
        R[V0] = 0;
        if (how && R[S1]) {
            R[S2] = mem_r8(how) & 1;
            R[S0] = player_for(mem_r8(how + 1) << 8 | mem_r8(how + 2), (mem_r8(how + 3) & 0x1F) << 8 | mem_r8(how + 4), (mem_r8(how + 3) & 0xE0) >> 3, R[S2]);
            if (R[S0]) {
                w32(R[S0] + P_CLOCK, 0u - 0x100); w32(R[S0] + P_NEXT, 0); w32(R[S0] + P_LENGTH, R[S1] << 8);
                w32(R[S0] + P_NAME, r32(R[S4])); w32(R[S0] + P_FILM, R[S3]);
                if (R[S2]) {
                    w32(ON_SCREEN, R[S0]);
                    R[A0] = R[S0];
                    CALL_AT(0x8006EB2C, 1, 8006F398);
                }
                R[V0] = R[S0];
            }
        }
        return frame_out(0x28, 0x10, 5);
    default: return leave_it(pc);
    }
}

/* A player that is over: its memory is free, and that of those over before it, when none after it is still in use. */
static void over(uint32_t p)
{
    int32_t i;
    if (!r32(p + P_USED)) return;
    w32(p + P_OVER, 1);
    i = i32(POOL_MANY) - 1;
    for (p = r32(POOL_PLAYERS) + (uint32_t)i * PLAYER; i >= 0; i--, p -= PLAYER) {
        if (r32(p + P_USED) != 1) continue;
        if (r32(p + P_OVER) != 1) return;
        w32(p + P_USED, 0); w32(p + P_OVER, 0);
        w32(POOL_FREE, r32(POOL_FREE) - r32(p + P_BYTES));
        w32(POOL_LEFT, r32(POOL_LEFT) + r32(p + P_BYTES));
    }
}
/* 8006F59C */
uint32_t film_player_over(uint32_t pc)
{
    (void)pc;
    SPARE(COMPILED | NO_V0);
    over(R[A0]);
    return R[RA];
}

/* Ends a film, unless it had. 8006F514 */
uint32_t film_ends(uint32_t pc)
{
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        if (r32(R[S0] + P_OVER) != 1) {
            R[A0] = R[S0] + P_NAME; R[A1] = 1;
            CALL(8001440C, 2, 8006F540);
            if (r32(R[S0] + P_AT_ONCE)) {
                R[A0] = 8; R[A1] = 0; CALL(80013B00, 2, 8006F558);
                R[A0] = 9; R[A1] = 0; CALL(80013B00, 2, 8006F564);
                R[A0] = 12; R[A1] = 0; CALL(80013B00, 2, 8006F570);
                R[A0] = 13; R[A1] = 0; CALL(80013B00, 2, 8006F57C);
                w32(ON_SCREEN, 0);
            }
            over(R[S0]);
        }
        return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* When a level begins: the players and their memory, in the two that show films. 8006F64C */
uint32_t film_players_made(uint32_t pc)
{
    uint32_t i, start, skipped;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = 0x80070000; R[S0] = POOL;
        w32(POOL_MANY, 0); w32(POOL_BLOCK, 0); w32(POOL_PLAYERS, 0); w32(ON_SCREEN, 0);
        if (r32(THE_LEVEL) == 2 || r32(THE_LEVEL) == 0x3C) {
            w32(POOL_MANY, 4);
            R[A0] = 4 * PLAYER;
            CALL(800112F8, 1, 8006F6A0);
            w32(POOL_PLAYERS, R[V0]);
            if (!R[V0]) goto none;
            for (i = 0; (int32_t)i < i32(POOL_MANY); i++) { w32(R[V0] + i * PLAYER + P_USED, 0); w32(R[V0] + i * PLAYER + P_OVER, 0); }
            R[S0] = POOL; R[S1] = r32(POOL_MANY) * 0x1200 + 0x4210;
            R[A0] = R[S1];
            CALL(800112F8, 1, 8006F704);
            w32(POOL_BLOCK, R[V0]);
            if (!R[V0]) goto none;
            skipped = (0u - R[V0]) & 15;
            start = R[V0] + skipped;
            w32(POOL_LAST_4K, start); w32(POOL_MASK, start + 0x1000); w32(POOL_POINTS, start + 0x2000); w32(POOL_IN_COLOUR, start + 0x2200);
            w32(POOL_FREE, start + 0x4200); w32(POOL_LEFT, R[S1] - skipped - 0x4200);
        }
        R[V0] = WENT_WELL;
        return frame_out(0x20, 0x10, 2);
none:
        R[V0] = NO_MEMORY;
        return frame_out(0x20, 0x10, 2);
    default: return leave_it(pc);
    }
}

/* And when it ends. 8006F780 */
uint32_t film_players_freed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = POOL;
        w32(POOL_MANY, 0);
        if (r32(POOL_BLOCK)) {
            R[A0] = r32(POOL_BLOCK);
            CALL(8001152C, 1, 8006F7AC);
            w32(POOL_BLOCK, 0);
        }
        if (r32(POOL_PLAYERS)) {
            R[A0] = r32(POOL_PLAYERS);
            CALL(8001152C, 1, 8006F7C8);
            w32(POOL_PLAYERS, 0);
        }
        R[V0] = WENT_WELL;
        return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}
