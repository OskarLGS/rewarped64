/* Things that go through two cycles of pictures by the game's clock, each with a phase of its own, and tilt towards the one
 * they watch as it moves (docs/11, "The code of the level files"). The piece is in two level files. Written by hand from
 * piece B4C2F7575D508863. */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    F_WATCHED = 0x54, F_DEPTH = 0x68, F_HEIGHT = 0x64, F_AT_X = 0x60, F_TILT = 0x70, F_SIDE = 0x74, F_TURN_TO = 0x94, F_TILT_TO = 0x98,
    F_PHASE = 0x140, F_LENGTH = 0x144, F_OPEN = 0x148, F_PHASE_2 = 0x14C, F_LENGTH_2 = 0x150, F_CLOSED = 0x15C, F_PART = 0x160,
    F_HEIGHT_KEPT = 0x164, F_FLAG = 0x168, F_ANSWER_WORD = 0x16C, F_FLOW = 0xF4, F_PEAK = 0xF8, F_WAY = 0xE8, F_SHOWN = 0xEC,
    F_BESIDE = 0xD8, F_NEAR = 0x7D000
};

/* Where it is in a cycle: the clock and its phase taken round the length of the cycle */
static inline uint32_t place_in(uint32_t phase, uint32_t length) { return remainder_of(r32(S_PICTURE) + phase, length); }

/* Of a few pictures, the one it shows: a number of them, 0x100 for each */
static inline void shows(uint32_t o, uint32_t n) { put(F_SHOWN, n << 8); }

/* Where it is in the first cycle: counted from the far end when it is past the open part; the peak, by that share, is its
 * flow. With a flag of its own the second cycle is looked at too (and the one it watches is where it is in depth), and
 * the picture is by which part of it that falls in */
void flap_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t place, depth;
    switch (at) {
    case 0x000: w32(OWN(0), 0); stack_moves(1); __attribute__((fallthrough));
    case 0x1E8:
        place = place_in(get(F_PHASE), get(F_LENGTH));
        put(F_HEIGHT_KEPT, get(F_HEIGHT)); w32(OWN(0), place);
        if (!((int32_t)place < (int32_t)get(F_OPEN))) w32(OWN(0), get(F_LENGTH) - 1 - place);
        put(F_FLOW, divide(r32(OWN(0)) * get(F_PEAK), get(F_OPEN)));
        if (!get(F_FLAG)) GO(0x9C);
    }
    depth = r32(get(F_WATCHED) + F_DEPTH);
    place = place_in(get(F_PHASE_2), get(F_LENGTH_2));
    put(F_DEPTH, depth); w32(OWN(0), place);
    if ((int32_t)place < (int32_t)get(F_CLOSED)) { shows(o, remainder_of(place, PAL(0x14, 0x11))); GO(0x100); }
    place -= get(F_CLOSED); w32(OWN(0), place);
    if ((int32_t)place < PAL(9, 8)) { shows(o, place); GO(0x134); }
    place -= PAL(9, 8); w32(OWN(0), place);
    if ((int32_t)place < (int32_t)get(F_PART)) { shows(o, remainder_of(place, PAL(0x14, 0x11))); GO(0x1A0); }
    place -= get(F_PART); w32(OWN(0), place);
    shows(o, PAL(8, 7) - place);
    GO(0x1D0);
}

/* Where the script goes on, by the answers it gave: most only move on; one looks whether a picture was set; one compares
 * the answer with the way it was waiting for, and two put a word on the stack (the answer word, if there is a flow) */
void flap_goes_on(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x108: case 0x160: case 0x1A8: case 0x1D8: GO(0x1E0);
    case 0x13C: if (get(F_SHOWN)) GO(0x1E0); GO(0x154);
    case 0x24C: GO(0x254);
    case 0x25C: {
        const uint32_t same = get(F_WAY) == r32(TOP);
        stack_moves(-1);
        push(0x6400);
        GO(same ? 0x298 : 0x2F4);
    }
    case 0x2A0: push(get(O_WAIT) ? get(F_ANSWER_WORD) : 0); GO(0x2CC);
    case 0x2FC: push(get(O_WAIT) ? get(F_ANSWER_WORD) : 0); GO(0x328);
    }
    DONE;
}

/* How far round the cycle of the clock a tilt moves (the clock taken round 0x78, in 0x1000ths of it) */
void flap_swings(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    put(F_BESIDE, divide(remainder_of(r32(S_PICTURE), PAL(0x78, 0x64)) << 12, PAL(0x78, 0x64)));
    GO(0x35C);
}

/* The third turn is the answer, by 0x11C of 0x1000; how far the watched one is from here in its first coordinate says which way
 * to turn: by a fixed turn when it is near, else none, and for the tilt by which part of the cycle it is in (or by whether
 * it is higher than the height it kept); the tilt then moves a part of the way to it */
void flap_turns(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t apart;
    switch (at) {
    case 0x364: {
        const uint32_t v = r32(TOP);
        apart = r32(get(F_WATCHED) + F_AT_X) - get(F_AT_X);
        put(F_SIDE, sar(v * 0x11C, 12)); put(F_BESIDE, apart);
        stack_moves(-1);
        if (size_of(apart) <= F_NEAR) {
            put(F_TURN_TO, (int32_t)apart >= 0 ? 0x38E : 0u - 0x38E);
            GO(0x3F8);
        }
        put(F_TURN_TO, 0);
        if (get(F_FLAG)) put(F_TILT_TO, 0);
        else put(F_TILT_TO, (int32_t)get(F_HEIGHT) >= (int32_t)get(F_HEIGHT_KEPT) ? 0u - 0xCC : 0xCC);
        break;
    }
    case 0x400: push(PAL(0x3C00, 0x3200)); GO(0x420);
    case 0x428: put(F_TILT_TO, pop()); break;
    case 0x530: put(0x6C, pop()); DONE;
    }
    {
        /* the tilt is turned towards where it is to be, by a twentieth of the way and at most 0x22 either way */
        const uint32_t from = get(F_TILT);
        uint32_t step = sar(sar((get(F_TURN_TO) << 20) - (from << 20), 20), 4);
        if (!((int32_t)step < PAL(0x22, 0x28))) step = PAL(0x22, 0x28);
        if ((int32_t)step < 1 - PAL(0x22, 0x28)) step = 0u - PAL(0x22, 0x28);
        put(F_BESIDE, step);
        put(F_TILT, from + step);
        push2(get(F_TILT_TO), 0x155);
        GO(0x528);
    }
}
