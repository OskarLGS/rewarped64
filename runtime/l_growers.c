/* Things that grow up to a size they hold (0x140), beginning from nothing at their owner's place, a little above it, and
 * turned as the game keeps its turn (docs/11, "The code of the level files"). The script brings the size towards the goal
 * by steps and the colour with it. The piece is in one level file. Written by hand from piece D91C568554F53F51. */
#include "disc.h"
#include "stretch.h"

enum { G_OWNER = 0x50, G_WATCHED = 0x54, G_WHEN = 0x118, G_GOAL = 0x140, G_LAST = 0x144, G_ABOVE = 0x19000, G_GROW_TIME = 0x12C,
       G_START_GOAL = 0x4800, G_TURN = 0xA0, G_TILT = 0xA4, ON_THE_GROUND = 0x20 };

/* Turned as the game's own angles say, the tilt being given twice */
static inline void takes_the_games_turn(uint32_t o)
{
    put(O_TURN + 4, game(G_TILT)); put(O_TURN + 8, game(G_TILT)); put(O_TURN, game(G_TURN));
}

/* If it is on the ground (0x20 of its state) it begins: no size, its goal, its time, and the place of the one it watches, higher by
 * a little. Then the script is asked to bring its size from 0x600 and the goal */
void grower_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (get(O_IS) & ON_THE_GROUND) {
        const uint32_t watched = get(G_WATCHED);
        put(G_WHEN, G_GROW_TIME);
        put(O_SIZE, 0); put(O_SIZE + 4, 0); put(O_SIZE + 8, 0);
        put(G_GOAL, G_START_GOAL); put(G_LAST, 0);
        put(O_AT, r32(watched + O_AT)); put(O_AT + 4, r32(watched + O_AT + 4) + G_ABOVE); put(O_AT + 8, r32(watched + O_AT + 8));
    }
    push2(get(G_GOAL), 0x600);
    takes_the_games_turn(o);
    GO(0xB0);
}

/* Each answer from the script becomes the size, on every axis; and the next bringing of it goes on, with 0x155 and 0x1000.
 * The same two stretches are in piece 72121C92EEDC731B, 0x474 further on */
void grower_sized(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = r32(TOP), further = at > 0x400 ? 0x474 : 0;
    if (at - further == 0xB8) {
        w32(TOP, 0x1000); push(PAL(0x155, 0x199));
        put(O_SIZE + 8, v); put(O_SIZE + 4, v); put(O_SIZE, v);
        GO(0xE8 + further);
    }
    /* the second answer is the colour; if the size has got to the goal the script goes on, else the run is over */
    {
        const uint32_t same = get(G_GOAL) == get(O_SIZE);
        mem_w16(o + O_COLOUR, v);
        put(G_LAST, v);
        stack_moves(-1);
        if (!same) DONE;
        GO(0x12C + further);
    }
}

/* Once it is there, the goal is cleared and the run is over */
void grower_is_there(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at; (void)base;
    put(G_GOAL, 0);
    DONE;
}

/* Turned as the game turns, and put where its owner is */
void grower_follows(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t owner = get(G_OWNER);
    (void)at; (void)base;
    takes_the_games_turn(o);
    put(O_AT, r32(owner + O_AT)); put(O_AT + 4, r32(owner + O_AT + 4)); put(O_AT + 8, r32(owner + O_AT + 8));
    DONE;
}

/* The same beginning for a grower that is put exactly where its watched one is, turned the other way round, and
 * asked for its size from 0x1000 (in piece 72121C92EEDC731B) */
void grower_begins_on_it(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (get(O_IS) & ON_THE_GROUND) {
        const uint32_t watched = get(G_WATCHED);
        put(G_WHEN, G_GROW_TIME);
        put(O_SIZE, 0); put(O_SIZE + 4, 0); put(O_SIZE + 8, 0);
        put(G_GOAL, G_START_GOAL); put(G_LAST, 0);
        put(O_AT, r32(watched + O_AT)); put(O_AT + 4, r32(watched + O_AT + 4)); put(O_AT + 8, r32(watched + O_AT + 8));
    }
    push2(get(G_GOAL), 0x1000);
    put(O_TURN + 8, game(G_TILT)); put(O_TURN + 4, game(G_TILT)); put(O_TURN, 0u - game(G_TURN));
    GO(0x524);
}
