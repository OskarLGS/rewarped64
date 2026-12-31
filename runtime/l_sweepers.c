/* Things that sweep round a cycle of four parts (docs/11, "The code of the level files"): through the first they turn back
 * half a turn, through the second they run up to a speed, through the third they turn forward again and through the fourth
 * they ease off. At the end of each picture they try the place of the one they watch, and steer by what is found there, a
 * little each time. The piece comes twice in one level file, the second copy with a few more stretches (it asks the script
 * at the end of the first and the third part, and has a smaller step at the end), so the stretches are the same and the
 * place each goes on at is that of the first copy, moved on by how far the second has got. Written by hand from pieces
 * C3BC25E2CFC7141A and FCF1A6851F5F62FA. */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    W_WATCHED = 0x54, W_HEADING = 0x94, W_TURN_TO = 0x70, W_CYCLE_START = 0x140, W_CYCLE_LENGTH = 0x144, W_FIRST = 0x148,
    W_SECOND = 0x154, W_PEAK = 0xF8, W_KEPT_FLOW = 0xF4, W_REACH = 0x134, W_FOUND = 0x150, W_FLOOR = 0xA0,
    W_SPEED_X = 0x84, W_SPEED_Z = 0x8C, W_BITS_NOW = 0xA8, W_PROBING = 0x8004, W_BOTH_BITS = 5,
    W_TIME = 0x118
};

/* In the second copy a place of the first is further on by this much: nothing before the first extra stretch, 0x10 up to the
 * third part, and 0x34 after it */
static inline uint32_t further(int second, uint32_t place) { return place + (!second ? 0 : place < 0xE4 ? 0 : place < 0x240 ? 0x10 : 0x34); }

/* Turned half a turn from where it was: by a negative half turn at all times, since the two angles differ by 0x800 whatever they are */
static inline uint32_t half_a_turn_back(void) { return 0u - 0x800; }

/* The end of each way through: if the one it watches reaches, the thing makes a try of its place, keeping what it is in a
 * frame of the stack (its heading, its bits, its place and its flow), and goes where the watched one is; if not, 0x6400
 * is put on the stack for the script */
static void sweeps_end(uint32_t o, uint32_t base, int second)
{
    const uint32_t reach = get(W_REACH);
    uint32_t watched;
    stack_moves(-2);
    if (!reach) { push(0x6400); GO(further(second, 0x5C8)); }
    w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), get(W_HEADING));
    stack_moves(3);
    w32(OWN(3), get(W_HEADING)); w32(OWN(4), get(W_BITS_NOW)); w32(OWN(5), get(O_DOES)); w32(OWN(6), get(O_AT));
    w32(OWN(7), get(O_AT + 4)); w32(OWN(8), get(O_AT + 8)); w32(OWN(9), get(W_KEPT_FLOW));
    stack_moves(7);
    watched = get(W_WATCHED);
    put(O_DOES, W_PROBING);
    put(O_AT, r32(watched + O_AT)); put(O_AT + 4, r32(watched + O_AT + 4)); put(O_AT + 8, r32(watched + O_AT + 8));
    GO(further(second, 0x3C4));
}

/* What it does at a way through of the cycle: its place in the cycle, from the clock and its own start, decides the part */
static void sweeps(uint32_t o, uint32_t base, int second)
{
    uint32_t p, first, rest, heading, v, peak;
    if (get(O_IS) & 0x20) DONE;
    p = remainder_of(r32(S_PICTURE) + get(W_CYCLE_START), get(W_CYCLE_LENGTH));
    w32(OWN(0), p); w32(OWN(1), 0);
    stack_moves(2);
    first = get(W_FIRST); rest = get(W_SECOND); peak = get(W_PEAK);
    if ((int32_t)p >= 0 && (int32_t)p <= (int32_t)first) {
        heading = get(W_HEADING);
        w32(OWN(1), p); w32(OWN(2), heading + divide(p * half_a_turn_back(), first));
        stack_moves(1);
        put(W_TURN_TO, r32(OWN(2))); put(O_DOES, get(O_DOES) & ~(uint32_t)W_BOTH_BITS);
        if (second) GO(0xEC);
        stack_moves(-1);
    } else if ((int32_t)p >= (int32_t)first && (int32_t)p <= (int32_t)(first + rest)) {
        v = p - first;
        w32(OWN(1), v); w32(OWN(2), divide(v * (peak - 0x100), (first + rest) - first));
        stack_moves(1);
        put(O_DOES, get(O_DOES) | W_BOTH_BITS);
        GO(further(second, 0x17C));
    } else if ((int32_t)p >= (int32_t)(first + rest) && (int32_t)p <= (int32_t)(first + (first + rest))) {
        v = p - (first + rest); heading = get(W_HEADING);
        w32(OWN(1), v); w32(OWN(2), heading + divide(v * half_a_turn_back(), (first + (first + rest)) - (first + rest)));
        stack_moves(1);
        put(W_TURN_TO, r32(OWN(2))); put(O_DOES, get(O_DOES) & ~(uint32_t)W_BOTH_BITS);
        if (second) { push(get(W_PEAK) - 0x100); GO(0x26C); }
        stack_moves(-1);
    } else if ((int32_t)p >= (int32_t)(first + (first + rest)) && (int32_t)p <= (int32_t)get(W_CYCLE_LENGTH)) {
        v = p - (first + (first + rest));
        w32(OWN(1), v); w32(OWN(2), (peak - 0x100) + divide(v * (0u - (peak - 0x100)), get(W_CYCLE_LENGTH) - (first + (first + rest))));
        stack_moves(1);
        put(O_DOES, get(O_DOES) | W_BOTH_BITS);
        GO(further(second, 0x2F0));
    }
    sweeps_end(o, base, second);
}

/* The first copy: the whole of it */
void sweeper_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    sweeps(o, base, 0);
}

/* The second copy: the first and third parts end by asking the script something (the third also puts a number on the
 * stack first), and a few places go on from there */
void sweeper_begins_asking(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    sweeps(o, base, 1);
}

/* What the script answered; the stack is made shorter, and some turn the heading half a turn; then the way through ends.
 * In the first copy these are at 0x184 and 0x2F8, in the second at 0xF4, 0x194, 0x274 and 0x32C */
void sweeper_goes_on(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const int second = at != 0x184 && at != 0x2F8;
    if (at == 0x2F8 || at == 0x32C) put(W_HEADING, get(W_HEADING) + 0x800);
    stack_moves(-1);
    sweeps_end(o, base, second);
}

/* The thing, at the watched one's place, turns a quarter (0x400) and the script is asked how that looked; and, when it
 * comes back, what the thing was is put back (moved on by its speed), and, if the picture it found is far from where it
 * has been (more than 0x2800), the script is asked, else it goes where its own speed is */
static void goes_on_by_its_speed(uint32_t o, uint32_t base, int second)
{
    push2(get(W_FLOOR), in_a_picture(second ? PAL(0x19000, 0x1E000) : 0x32000));
    GO(further(second, 0x544));
}
void sweeper_tries(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const int second = at >= 0x400;
    if (at == 0x3CC || at == 0x400) {
        const uint32_t heading = get(W_HEADING);
        w32(OWN(0), heading); put(W_HEADING, heading + 0x400);
        GO(further(second, 0x3E8));
    }
    {
        const uint32_t s = R[S6], flow = r32(s - 4), z = r32(s - 8), y = r32(s - 0xC), x = r32(s - 0x10), does = r32(s - 0x14),
                       bits = r32(s - 0x18), heading = r32(s - 0x1C);
        const uint32_t x_now = x + get(W_SPEED_X), z_now = z + get(W_SPEED_Z), apart = size_of(get(W_FOUND) - get(W_FLOOR));
        put(W_KEPT_FLOW, flow); put(O_AT + 4, y); put(O_DOES, does); put(W_BITS_NOW, bits); put(W_HEADING, heading);
        put(O_AT, x_now); put(O_AT + 8, z_now);
        stack_moves(-7);
        if ((int32_t)0x2800 < (int32_t)apart) GO(further(second, 0x47C));
        goes_on_by_its_speed(o, base, second);
    }
}

/* The way found, as an angle from the heading, is followed a little: by up to 0x200 either way, and only if within 0x2AA */
void sweeper_steers(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const int second = at == 0x4B8;
    const uint32_t found = r32(TOP), heading = get(W_HEADING), diff = sar((found << 20) - (heading << 20), 20);
    uint32_t turn = diff;
    w32(OWN(1), diff);
    stack_moves(-1);
    if ((int32_t)size_of(diff) < 0x2AA) {
        if ((int32_t)diff < -0x200) turn = 0u - 0x200;
        else if (0x200 < (int32_t)diff) turn = 0x200;
        w32(OWN(1), turn);
        put(W_HEADING, heading + turn);
    }
    goes_on_by_its_speed(o, base, second);
}

/* What the script found is kept within the reach (0x134 either way): over it, the heading goes back to what it was and the
 * found one is the reach; then the three variables are dropped and 0x6400 is put on the stack */
void sweeper_limits(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const int second = at == 0x580;
    const uint32_t v = r32(TOP), reach = get(W_REACH);
    put(W_FOUND, v);
    stack_moves(-1);
    if ((int32_t)v < (int32_t)(0u - reach)) { put(W_HEADING, r32(OWN(2))); put(W_FOUND, 0u - reach); }
    else if ((int32_t)reach < (int32_t)v) { put(W_FOUND, reach); put(W_HEADING, r32(OWN(2))); }
    stack_moves(-3);
    push(0x6400);
    GO(further(second, 0x5C8));
}

/* The copy's last stretch: a time is set from one of two, by how far a place of the game is beyond the one it holds */
void sweeper_sets_its_time(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at; (void)base;
    put(W_TIME, get((int32_t)(game(0x9C) - get(0x68)) < (int32_t)get(0x160) ? 0x158 : 0x15C));
    DONE;
}
