/* Things that wait on another object, the one that made them: each keeps at a distance from it, looks whether it is near in
 * height and has waited long enough, leans after it with a spring that settles, and claims the one place the game keeps
 * for the object that stands out (docs/11, "The code of the level files"). The piece is in one level file, and its code
 * comes twice, for two phases of the script, so most of what is here is a helper with two ways in. Written by hand from
 * piece C0E55154A17C0019. */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    O_OWNER = 0x54,
    O_WAITED = 0xE0,          /* the clock when it last waited */
    O_ASKED_EVERY = 0x154,    /* how many pictures between its waits */
    O_LEAN_SPEED = 0x138, O_LEAN = O_PITCH,
    O_SHORT = 0x168, O_LONG = 0x16C, /* the two lengths the script gives, the second as colour and reach */
    O_PUSHED = 0x140, O_COUNT = 0x144, O_MARKER = 0x164, O_MAKER = 0x50, O_HOLDER_SEEN = 0x5C,
    O_STEP_FROM = 0x14C, O_STEP_AT = 0x148, O_STEP_LIMIT = 0xF8,
    G_HOLDER = 0x1E0, G_X = 0x94, G_Z = 0x9C, G_ANGLE = 0xA4,
    HEIGHT_RANGE = 0x32000, NO_MARKER = 0x1869F00, HOLDER_KIND = 0x5B0000
};

/* The script is given the answer that a place is wanted on the stack, and goes on at the stretch after */
#define CONTINUE(place) do { const uint32_t place_ = (place); if (!place_) DONE; GO(place_); } while (0)

/* The one place of the game's that holds the object that stands out. If nothing holds it, this object takes it; if another
 * does, and is of the kind that may be taken from, the script is given three numbers to say whether to do so.
 * Answers whether the script has to go on (the caller says where) or the run is over */
static inline int claim_the_place(uint32_t o)
{
    const uint32_t g = r32(S_GAME), holder = r32(g + G_HOLDER);
    uint32_t contested;
    if (!holder) { w32(g + G_HOLDER, o); return 0; }
    put(O_HOLDER_SEEN, holder);
    contested = holder != o && r32(holder + 0xB4) == HOLDER_KIND;
    put(O_WAIT, contested);
    if (!contested) return 0;
    w32(OWN(0), 0); w32(OWN(1), 0);
    w32(OWN(2), get(O_SHORT) << (get(O_PUSHED) ? 0 : 1));
    stack_moves(3);
    return 1;
}
/* The answer to that: first the sizes are kept, then it takes the place if the second is the greater */
static inline void claim_answered_first(void) { w32(OWN(1), pop()); }
static inline void claim_answered_second(uint32_t o)
{
    const uint32_t v = pop();
    w32(OWN(0), v);
    if (!v) w32(OWN(1), r32(OWN(1)) << 2);
    if ((int32_t)r32(OWN(2)) < (int32_t)r32(OWN(1))) w32(r32(S_GAME) + G_HOLDER, o);
    stack_moves(-3);
}

/* Near in height: under 0x32000 away in the script's number and, in height, within 0x32000 of its owner; each test
 * is also left in the object's temporary word */
static inline int near_in_height(uint32_t o, uint32_t v)
{
    const uint32_t mine = get(O_AT + 4);
    uint32_t theirs;
    put(O_WAIT, (int32_t)v < HEIGHT_RANGE);
    if ((int32_t)v >= HEIGHT_RANGE) return 0;
    theirs = r32(get(O_OWNER) + O_AT + 4);
    put(O_WAIT, (int32_t)theirs < (int32_t)(mine + HEIGHT_RANGE));
    if ((int32_t)theirs >= (int32_t)(mine + HEIGHT_RANGE)) return 0;
    put(O_WAIT, (int32_t)(mine - HEIGHT_RANGE) < (int32_t)theirs);
    return (int32_t)(mine - HEIGHT_RANGE) < (int32_t)theirs;
}
/* 30 pictures at least have passed since it last waited */
static inline int waited_long_enough(uint32_t o) { return (int32_t)(get(O_SINCE) - get(O_WAITED)) >= PAL(0x1E, 0x19); }
/* The owner holds, in a word of its own, more than the range */
static inline int owner_holds_more(uint32_t o) { return HEIGHT_RANGE < (int32_t)r32(get(O_OWNER) + 0x104); }

/* A spring on its lean: the lean moves by its speed, which falls away by four each picture towards the other side, and when
 * the lean crosses over it loses a quarter of its speed, and stops for good under two */
static inline void spring(uint32_t o)
{
    uint32_t lean = get(O_LEAN), speed = get(O_LEAN_SPEED);
    if (!(speed | lean)) return;
    w32(OWN(0), lean);
    stack_moves(1);
    if ((int32_t)lean >= 0) {
        speed -= PAL(4, 6); lean += speed;
        put(O_LEAN, lean); put(O_LEAN_SPEED, speed);
        if ((int32_t)lean < 1) {
            speed -= sar(speed, 2);
            if ((int32_t)size_of(speed) < 2) { speed = 0; lean = 0; }
            put(O_LEAN_SPEED, speed); put(O_LEAN, lean);
        }
    } else {
        speed += PAL(4, 6); lean += speed;
        put(O_LEAN, lean); put(O_LEAN_SPEED, speed);
        if ((int32_t)lean >= 0) {
            speed -= sar(speed, 2);
            if ((int32_t)size_of(speed) < 2) { speed = 0; lean = 0; }
            put(O_LEAN_SPEED, speed); put(O_LEAN, lean);
        }
    }
    stack_moves(-1);
}
/* Where it turns to is its heading and its lean; then the place is claimed, as above */
static inline int turned_and_claimed(uint32_t o)
{
    put(O_TURN, get(O_HEADING) + get(O_LEAN));
    return claim_the_place(o);
}

/* How far it is from its owner ahead and to the side, in a frame turned by the angle the script put in the frame's
 * three variables (cosine, sine, and what it makes): two products of their distances apart. If it is within reach
 * (0x1F4000 ahead, 0xC8000 aside) the script is told which side it is on, once for each; the place to go on at is
 * returned (0 if it is over for now) */
static inline uint32_t reach_of_the_owner(uint32_t o, int own, uint32_t from_front, uint32_t from_behind)
{
    const uint32_t who = get(O_OWNER);
    const uint32_t dz = (r32(who + O_AT + 8) - get(O_AT + 8)), dx = (r32(who + O_AT) - get(O_AT));
    const uint32_t sin_ = r32(OWN(own + 1)), cos_ = r32(OWN(own));
    const uint32_t ahead = sar(sar(dz, 8) * sin_ + sar(dx, 8) * cos_, 4);
    uint32_t aside, says;
    w32(OWN(own + 2), ahead);
    if ((int32_t)size_of(ahead) > 0x1F4000) return 0;
    aside = sar(sar(dz, 8) * cos_ - sar(dx, 8) * sin_, 4);
    w32(OWN(own + 2), aside);
    if ((int32_t)size_of(aside) > 0xC8000) return 0;
    says = get(O_MAKER) && get(O_MARKER) != NO_MARKER;
    if ((int32_t)aside >= 0) {
        if (!get(O_PUSHED)) return 0;
        push2(get(O_COUNT) + 1, says);
        put(O_PUSHED, 0);
        return from_front;
    }
    if (get(O_PUSHED)) return 0;
    push2(get(O_COUNT) + 2, says);
    put(O_PUSHED, 1);
    return from_behind;
}

/* The frame is made ready for how far it is from its owner: the two numbers the angle gives, and the place it is at, cleared, and
 * the angle taken away from the third (the first phase: it asks for the script at 0x768) */
static inline uint32_t frame_set_first(uint32_t o)
{
    w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0u - get(O_TURN + 4));
    stack_moves(3);
    return 0x768;
}
/* The ends of the first phase, as places */
static inline uint32_t after_reach_first(uint32_t o)
{
    stack_moves(-3);
    spring(o);
    return turned_and_claimed(o) ? 0x0B30 : 0;
}

/* Stretches that only hand the script on, for there is nothing to do there */
void attend_goes_on(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x000: GO(0x008);
    case 0x179C: case 0x17E4: case 0x1804: GO(0x17A8);
    case 0x0F4: GO(0x0FC);
    case 0x09C: case 0x0B4: GO(0x0C4);
    case 0x380: GO(0x388);
    }
    (void)o;
}

/* A length is given: kept as both lengths; if the owner has the bit 0x2000 the time is noted and the script goes on at once, else it
 * waits for the time asked and, when that is up, asks the script (when there is something it wants) */
void attend_length_given(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = pop();
    (void)at;
    put(O_LONG, v); put(O_SHORT, v);
    if (r32(get(O_OWNER) + O_STATE) & 0x2000) { put(O_WAITED, get(O_SINCE)); GO(0x0C4); }
    if ((int32_t)(get(O_SINCE) - get(O_WAITED)) >= (int32_t)get(O_ASKED_EVERY)) GO(get(0xE4) ? 0x094 : 0x0AC);
    GO(0x0C4);
}

/* A question to the script, answered: nothing if it says no */
void attend_answered(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (!pop()) GO(0x0E8);
    GO(0x0FC);
}

/* The owner is near in height as told: the script is asked, then (the next stretch) whether it has waited */
void attend_near_first(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (near_in_height(o, pop())) { push2(HEIGHT_RANGE, 0x80); GO(0x198); }
    put(O_WAIT, 0);
    CONTINUE(claim_the_place(o) ? 0x2E4 : 0);
}

/* The answer to that: if it has waited long enough (and the owner holds enough) the script goes on, else the time is
 * noted; either way the place is claimed */
void attend_waited_first(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0x218) put(O_WAITED, get(O_SINCE));
    else if (get(O_WAIT) && waited_long_enough(o)) {
        if (owner_holds_more(o)) GO(0x20C);
        put(O_WAITED, get(O_SINCE));
    }
    CONTINUE(claim_the_place(o) ? 0x2E4 : 0);
}

/* What the script answers about the place: two stretches */
void attend_claim_answered(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x2EC: claim_answered_first(); GO(0x308);
    case 0xB38: claim_answered_first(); GO(0xB54);
    case 0x1708: claim_answered_first(); GO(0x1724);
    default: claim_answered_second(o); DONE; /* 0x310, 0xB5C, 0x172C */
    }
}

/* A length is given to the script's pair of numbers: it is kept in both of them, and the script is given the kind that it
 * will say about it, with the number of pictures it counts */
void attend_kind_given(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = pop();
    (void)at;
    push2(get(0x150), 0x280);
    put(O_LONG, v); put(O_SHORT, v);
    GO(0x3BC);
}

/* A step is given: the picture it is at goes on by that for the clock, and when it is past the limit the rest is taken off a
 * count and the script goes on; if not, the frame's two variables are cleared */
void attend_step_given(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0x3C4) {
        const uint32_t v = r32(TOP), step = get(O_STEP_AT) + in_a_picture(v), limit = get(O_STEP_LIMIT);
        put(O_STEP_FROM, v); put(O_STEP_AT, step);
        stack_moves(-1);
        if ((int32_t)step >= (int32_t)limit) { put(0x158, get(0x158) + (limit - step)); GO(0x428); }
    }
    w32(OWN(0), 0); w32(OWN(1), 0);
    stack_moves(2);
    GO(0x454);
}

/* The step has been taken: where it comes to is kept in the frame, held under the limit */
void attend_step_taken(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t now = get(O_STEP_FROM) + get(O_STEP_AT), limit = get(O_STEP_LIMIT);
    (void)at;
    w32(OWN(0), (int32_t)now < (int32_t)limit ? now : limit - 1);
    GO(0x498);
}

/* How far it still is from the place it was sent to, across and along, goes to the script */
void attend_way_to_go(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    push2(get(0x9C) - get(O_AT), get(0xA4) - get(O_AT + 8));
    GO(0x4D8);
}

/* A number from the script is kept as the frame's second variable and goes back on the stack with a turn's worth of 0x1000 */
void attend_number_kept(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = r32(TOP);
    (void)at;
    w32(OWN(1), v);
    push(0x1000);
    GO(0x504);
}

/* The turn of the first phase is given: it is kept, and the lengths say what is next: far and it springs; not far and the
 * other length says whether it is wanted at once or the owner is looked for (the script asks) */
void attend_turn_given_first(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    put(O_TURN + 4, r32(TOP));
    stack_moves(-3);
    if ((int32_t)get(O_LONG) > 0xABE000) {
        spring(o);
        CONTINUE(turned_and_claimed(o) ? 0xB30 : 0);
    }
    if ((int32_t)get(O_SHORT) > 0x4B000) GO(frame_set_first(o));
    GO(0x564);
}

/* The second time the owner is looked at in height: as the first, but if it is not near the frame is made ready at once */
void attend_near_second(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (near_in_height(o, pop())) { push2(HEIGHT_RANGE, 0x80); GO(0x600); }
    put(O_WAIT, 0);
    GO(frame_set_first(o));
}

/* Whether it has waited: if so and the owner holds enough, the script is asked; if the owner does not hold enough the time
 * is noted and the script goes on with its first variable cleared; if it has not waited the frame is made ready */
void attend_waited_second(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0x608) {
        if (!get(O_WAIT) || !waited_long_enough(o)) GO(frame_set_first(o));
        if (owner_holds_more(o)) GO(0x674);
    }
    put(O_WAITED, get(O_SINCE));
    w32(OWN(0), 0);
    stack_moves(1);
    GO(0x6B4);
}

/* A number is given: it is made a little more and kept as the first variable */
void attend_count_given(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    w32(OWN(0), pop() + PAL(0xF, 0x12));
    GO(0x6DC);
}

/* A side is given (nothing, or the other): the first variable is turned over for the other, and added to its speed round */
void attend_side_given(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (pop()) w32(OWN(0), 0u - r32(OWN(0)));
    put(O_LEAN_SPEED, get(O_LEAN_SPEED) + r32(OWN(0)));
    stack_moves(-1);
    GO(frame_set_first(o));
}

/* How far from its owner, ahead and aside, and which side: the script is asked once for each, and if it has nothing to
 * ask the end of the phase follows (the spring, and the place) */
void attend_reach_first(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0x774) {
        const uint32_t place = reach_of_the_owner(o, 0, 0x8C0, 0x93C);
        if (place) GO(place);
    }
    CONTINUE(after_reach_first(o));
}

/* ---- The second phase of the script: the same things again, with the frame's variables from the fourth ---- */

static inline uint32_t frame_set_second(uint32_t o)
{
    w32(OWN(3), 0); w32(OWN(4), 0); w32(OWN(5), 0u - get(O_TURN + 4));
    stack_moves(3);
    return 0x0EE8;
}
/* The step it is making, kept in the frame, held under the limit */
static inline uint32_t step_taken_second(uint32_t o)
{
    const uint32_t now = get(O_STEP_FROM) + get(O_STEP_AT), limit = get(O_STEP_LIMIT);
    w32(OWN(0), (int32_t)now < (int32_t)limit ? now : limit - 1);
    return 0x145C;
}
/* Something has been asked of the script: if there is nothing it takes a step, if there is it goes on to ask */
static inline uint32_t asked_second(uint32_t o)
{
    const uint32_t v = get(0x114);
    put(O_WAIT, v);
    if (!v) return 0x1400;
    return 0x13B4;
}
/* How near its owner it is by its two lengths: if the first is over 0x1F4000 it takes a step; if the second is over 0x4B000 it
 * asks; else it looks at the owner's height */
static inline uint32_t ranged_second(uint32_t o)
{
    if ((int32_t)get(O_LONG) > 0x1F4000) return step_taken_second(o);
    if ((int32_t)get(O_SHORT) > 0x4B000) return asked_second(o);
    return 0x11D0;
}
/* The steps are over: the two numbers on the stack are kept, and if the step has come to its end the script is asked; if not the
 * spring runs, and the turn and the place follow */
static inline uint32_t after_steps_second(uint32_t o)
{
    const uint32_t a = r32(TOP), b = r32(TOP - 4);
    const int enough = (int32_t)get(O_STEP_AT) >= (int32_t)get(0x174);
    put(0xF0, a); put(0xF8, b);
    stack_moves(-3);
    if (enough) return 0x1520;
    spring(o);
    return turned_and_claimed(o) ? 0x1700 : 0;
}
/* The end of the second phase: the spring, then the turn and the place */
static inline uint32_t after_reach_second(uint32_t o)
{
    stack_moves(-3);
    if ((int32_t)get(O_LONG) >= 0x7D000) {
        put(0x9C, game(G_X)); put(0xA4, game(G_Z));
        return 0x1118;
    }
    return ranged_second(o);
}

/* The colour that goes with how far it is: from 0x9C4000 to 0xABE000 it rises from nothing to 0x1000; beyond that, the script is
 * asked whether it has a marker, or the animation begins again */
void attend_colour(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = get(O_LONG);
    (void)at;
    if ((int32_t)v < 0xABE000) {
        mem_w16(o + O_COLOUR, (int32_t)0x9C4000 < (int32_t)v ? divide(sar(v + 0xFF63C000u, 8) << 12, 0xFA0) : 0);
        GO(0x0C7C);
    }
    if (get(O_MARKER) == NO_MARKER) GO(0x0CB4);
    put(O_ANIM, 0);
    GO(0x0CD0);
}

void attend_animation_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    put(O_ANIM, 0);
    GO(0x0CD0);
}

/* The sizes are asked of the script: its first picture and a size of 0x280 */
void attend_sizes_asked(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    push2(get(0x150), 0x280);
    GO(0x0D0C);
}

/* A speed is given and kept; the frame's first variable is cleared */
void attend_speed_given(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    put(O_STEP_FROM, r32(TOP));
    w32(OWN(0), 0);
    GO(0x0D30);
}

/* The length is given and the speed is added in for the clock; once it reaches the marker's own limit the marker is set;
 * from there, the length is taken off the step it is at while it is more than that, and the limits are changed over, the
 * old ones put in the frame for the script to see */
void attend_length_stepped(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0xD38) {
        const uint32_t v = r32(TOP), step = in_a_picture(get(O_STEP_FROM)) + get(O_STEP_AT);
        put(O_LONG, v); put(O_SHORT, v);
        put(O_STEP_AT, step);
        stack_moves(-1);
        if ((int32_t)step >= (int32_t)get(O_MARKER)) { put(O_MARKER, NO_MARKER); GO(0x0D9C); }
    } else {
        put(0x170, get(O_AT + 4));
        put(0x88, 0);
    }
    {
        const uint32_t length = get(0x15C), step = get(O_STEP_AT);
        if ((int32_t)step >= (int32_t)length) put(O_STEP_AT, step - length);
    }
    w32(OWN(1), get(O_STEP_LIMIT)); w32(OWN(2), get(0xF0));
    stack_moves(2);
    put(O_STEP_LIMIT, get(0x15C)); put(0xF0, get(0x160));
    GO(0x0E08);
}

/* If it has the marker that says it is rising, it is made to rise (to a height) and its height is its own; the second length
 * decides whether the frame is made ready or the step goes on */
void attend_rises(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (get(O_MARKER) == NO_MARKER) {
        const uint32_t speed = get(0x88) + PAL(0x14D55, 0x19000);
        uint32_t height = get(0x170) + in_a_picture(speed);
        put(0x88, speed);
        put(0x170, height);
        if (0x5DC000 < (int32_t)height) { height = 0x5DC000; put(0x170, height); }
        put(O_AT + 4, height);
    }
    if ((int32_t)get(O_LONG) <= 0xABE000) GO(frame_set_second(o));
    CONTINUE(after_steps_second(o));
}

/* How far from its owner, ahead and aside, in the second phase; and what ends the phase if there is nothing to ask */
void attend_reach_second(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0xEF4) {
        const uint32_t place = reach_of_the_owner(o, 3, 0x1040, 0x10BC);
        if (place) GO(place);
    }
    GO(after_reach_second(o));
}

/* An angle is given (the half turn added to both it and the hero's way): kept, and if they lie too far apart the second length
 * is taken to its greatest; then the lengths are looked at */
void attend_angle_given(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = pop() + 0x800;
    (void)at;
    put(0xA0, v);
    if (0x271 < (int32_t)size_of(sar(((game(G_ANGLE) + 0x800) << 20) - (v << 20), 20))) put(O_LONG, 0xABE001);
    GO(ranged_second(o));
}

/* The owner's height, as before, in the second phase; and what comes after */
void attend_near_third(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (near_in_height(o, pop())) { push2(HEIGHT_RANGE, 0x80); GO(0x126C); }
    put(O_WAIT, 0);
    GO(asked_second(o));
}

void attend_waited_third(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0x1274) {
        if (!get(O_WAIT) || !waited_long_enough(o)) GO(asked_second(o));
        if (owner_holds_more(o)) GO(0x12E0);
    }
    put(O_WAITED, get(O_SINCE));
    w32(OWN(3), 0);
    stack_moves(1);
    GO(0x1320);
}

void attend_count_given_second(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    w32(OWN(3), pop() + PAL(0xF, 0x12));
    GO(0x1348);
}

void attend_side_given_second(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (pop()) w32(OWN(3), 0u - r32(OWN(3)));
    put(O_LEAN_SPEED, get(O_LEAN_SPEED) + r32(OWN(3)));
    stack_moves(-1);
    GO(asked_second(o));
}

/* What the script said to the question about the second phase (a number that is not -1 means yes), or that it says nothing */
void attend_asked_answered(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0x13BC) {
        put(O_WAIT, get(O_WAIT) != 0xFFFFFFFFu);
        if (!get(O_WAIT)) GO(0x1400);
    } else put(0x114, get(0x12C));
    GO(step_taken_second(o));
}

void attend_way_to_go_second(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    push2(get(0x9C) - get(O_AT), get(0xA4) - get(O_AT + 8));
    GO(0x149C);
}

void attend_number_kept_second(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = r32(TOP);
    (void)at;
    push(0x1000);
    put(0xA0, v);
    GO(0x14C8);
}

void attend_turn_given_second(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = pop();
    (void)at;
    put(O_TURN + 8, v); put(O_TURN + 4, v);
    CONTINUE(after_steps_second(o));
}

void attend_spring_second(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    spring(o);
    CONTINUE(turned_and_claimed(o) ? 0x1700 : 0);
}

void attend_height_given(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = pop();
    (void)at;
    put(O_SHORT, v);
    if ((int32_t)v < 0xABE000) GO(0x17DC);
    put(O_ANIM, 0);
    GO(0x17FC);
}
