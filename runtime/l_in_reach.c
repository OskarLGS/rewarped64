/* Things that ask whether the one they keep an eye on is within reach in height, and answer the script: the band runs from
 * a little under the thing to a good way above it, and a distance asked for goes with it (docs/11, "The code of the level
 * files"). Each also takes the two turn angles the game keeps. The piece is in three level files. Written by hand from
 * piece 0A9CAB4399F5173F. */
#include "stretch.h"

enum { R_WATCHED = 0x54, R_HEIGHT = 0x64, G_TURN = 0xA0, G_TILT = 0xA4,
       BELOW = 0x6400, ABOVE = 0x51400, NEAR = 0x20800 };

/* The two angles the game keeps become the thing's own turn and tilt */
static inline void takes_the_games_turn(uint32_t o)
{
    put(O_TURN, game(G_TURN)); put(O_TURN + 4, game(G_TILT));
}

/* Is the watched one no more than ABOVE over this one's height, and no more than BELOW under it */
static inline int not_above(uint32_t o, uint32_t watched_height) { return !((int32_t)(get(R_HEIGHT) + ABOVE) < (int32_t)watched_height); }
static inline int not_below(uint32_t o, uint32_t watched_height) { return !((int32_t)watched_height < (int32_t)(get(R_HEIGHT) - BELOW)); }

/* Both ways to ask begin by taking the turn. The first leaves the two answers on the stack under BELOW; the second keeps
 * them in the thing's own answer word, and the second says no at once when the first fails */
void reach_asks(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t seen = r32(get(R_WATCHED) + R_HEIGHT);
    takes_the_games_turn(o);
    if (at == 0x000) {
        push3(BELOW, not_above(o, seen), not_below(o, seen));
        GO(0x070);
    }
    push(BELOW);
    put(O_WAIT, not_above(o, seen));
    if (get(O_WAIT)) {
        put(O_WAIT, not_below(o, seen));
        if (get(O_WAIT)) GO(0x230);
    }
    put(O_WAIT, 0);
    GO(0x274);
}

/* The answers come back with a distance: all three have to hold. The first leaves one word for three; the second, with
 * one answer, puts its own word and goes on */
void reach_answers(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t close_enough;
    if (at == 0x078) {
        const uint32_t second = r32(TOP - 4), first = r32(TOP - 8);
        close_enough = !((int32_t)NEAR < (int32_t)r32(TOP));
        w32(TOP - 8, first && second && close_enough);
        stack_moves(-2);
        GO(0x0CC);
    }
    close_enough = !((int32_t)NEAR < (int32_t)pop());
    put(O_WAIT, close_enough);
    GO(0x274);
}

/* Only the turn is taken, and the run is over (the same at 0x124, 0x2EC and 0x33C, and the whole of piece 82E30CC43C450280) */
void turn_of_the_game(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at; (void)base;
    takes_the_games_turn(o);
    DONE;
}
