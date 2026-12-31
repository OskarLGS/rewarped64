/* Things that tally flags of the game (two words of 32, counted bit by bit) against a number they hold and, by that and the
 * clock, say where the script goes on, look at the one they watch, turn it by half a turn and set the game's timing marks
 * (docs/11, "The code of the level files"). The piece is in one level file. Written by hand from piece 72121C92EEDC731B. */
#include "disc.h"
#include "stretch.h"

enum { Q_WATCHED = 0x54, Q_CARRIED = 0x58, Q_TARGET = 0x144, Q_PHASE = 0x140, Q_LOOKS = 0x148, Q_STARTED = 0xE0, Q_NOW = 0xDC,
       Q_MARK_X = 0x9C, Q_MARK_Z = 0xA4, WATCHER_OPEN = 0x80, ASKED_AGAIN = 0x2000000, SEEN = 0x800000,
       G_FLAGS_A = 0x234, G_FLAGS_B = 0x238, G_FLAGS_C = 0x258, G_PICKED = 0x110, G_BITS = 0x10, G_TIMING = 0x1A8 };

/* A stretch ends where the helper below says; 0 is that the run is over */
#define GO_OR_DONE(place) do { const uint32_t place_ = (place); if (!place_) DONE; GO(place_); } while (0)

/* One bit, named by a number: 1 shifted left by it, or for a negative number 1 shifted right by its size (so 1 or 0) */
static inline uint32_t bit_of(uint32_t n)
{
    return (int32_t)n >= 0 ? 1u << (n & 31) : (uint32_t)((int32_t)1 >> ((0u - n) & 31));
}

/* Counts into the thing's answer word the bits of `flags` named by the run's counter, which goes up from where it is to 32 */
static void counts_bits(uint32_t o, uint32_t flags)
{
    do {
        if (flags & bit_of(r32(OWN(0)))) put(O_WAIT, get(O_WAIT) + 1);
        w32(OWN(0), r32(OWN(0)) + 1);
    } while ((int32_t)r32(OWN(0)) < 0x20);
}

/* The one it watches may have its eye open and something may carry this one: then its two places are taken from it (and the
 * script goes on, at `then`); else the run is over */
static uint32_t looks_at_watched(uint32_t o, uint32_t then)
{
    const uint32_t watched = get(Q_WATCHED), eye = r32(watched + O_DOES) & WATCHER_OPEN;
    if (!(get(Q_CARRIED) ? eye : 0)) return 0;
    put(Q_MARK_X, r32(watched + O_AT)); put(Q_MARK_Z, r32(watched + O_AT + 8));
    return then;
}

/* What follows an answer: a yes goes on in the script, a no looks at the watched one */
static uint32_t answered(uint32_t o) { return get(O_WAIT) ? 0x1F8 : looks_at_watched(o, 0x24C); }

/* It begins by looking: if the colour is to be set (a bit of what happened to it), it is; then, only at the phase of the
 * clock it was waiting for, it counts the flags of the game and the answer is whether there are enough of them */
void tally_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t phase_right;
    (void)at;
    if (get(O_IS) & 0x20) mem_w16(o + O_COLOUR, 0x4CC);
    put(O_WAIT, get(Q_LOOKS));
    if (get(Q_LOOKS)) {
        phase_right = (get(Q_NOW) & 0xF) == get(Q_PHASE);
        put(O_WAIT, phase_right);
        if (phase_right) {
            push(0);
            put(O_WAIT, 0);
            counts_bits(o, game(G_FLAGS_A));
            w32(TOP, 0);
            counts_bits(o, game(G_FLAGS_B));
            put(O_WAIT, !((int32_t)get(O_WAIT) < (int32_t)get(Q_TARGET)));
            stack_moves(-1);
            if (get(O_WAIT)) goto settled;
        }
    }
    put(O_WAIT, 0);
settled:
    if (!get(O_WAIT)) { push(game(G_PICKED)); GO(0x184); }
    GO(0x1F8);
}

/* The answers of two questions are joined: the first, if the second is yes; else the game's own flag in 0x2000000 */
void tally_asks_again(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t first = r32(TOP), second = r32(TOP - 4), answer = second ? first : 0;
    (void)at;
    put(O_WAIT, answer);
    stack_moves(-2);
    if (!answer) {
        put(O_WAIT, game(G_FLAGS_C) & ASKED_AGAIN);
    }
    GO_OR_DONE(answered(o));
}

/* The answer is taken (the first of these begins by it): then the watched one is looked at; the run goes on at `then` or is over */
void tally_looks(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0x3C4) {
        mem_w16(o + O_COLOUR, r32(TOP));
        stack_moves(-1);
    }
    GO_OR_DONE(looks_at_watched(o, at == 0x3C4 ? 0x420 : 0x24C));
}

/* Nothing but the end of a run */
void tally_nothing(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at; (void)base;
    DONE;
}

/* Turned by half a turn (of 4,096): what the script left on the stack, put right round; and 0x12C000 is left on it */
void tally_turns_round(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t turned = (r32(TOP) + 0x800) & 0xFFF;
    w32(TOP, turned);
    push(0x12C000);
    GO(at == 0x254 ? 0x284 : 0x458);
}

/* How long it has waited, in the game's time: under 3 and a bit is set in the game's flags, and the script asked about the
 * mark; else the game's mark is cleared. Either way the script is then asked whether it is 0x15 or more */
void tally_waits(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t gone = get(Q_NOW) - get(Q_STARTED), g = r32(S_GAME);
    if (at == 0x310) {
        if ((int32_t)gone < PAL(3, 2)) {
            w32(g + G_BITS, r32(g + G_BITS) | SEEN);
            GO(0x350);
        }
        w32(g + G_TIMING, 0);
    } else {
        w32(g + G_TIMING, pop() + 0x40);
    }
    push(!((int32_t)(get(Q_NOW) - get(Q_STARTED)) < PAL(0x15, 0x11)));
    GO(0x3B8);
}
