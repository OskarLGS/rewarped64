/* Things that are thrown and fall: the first stretches set where they rest from the game's record and the objects they carry
 * (and what to ask for from the pause), the middle ones put their speed and place in step with what holds them, and the falling
 * stretch speeds them up by a pull a picture, bounces them with half the speed back when they reach the ground, and keeps
 * their look. Written by hand from piece BF9FCD355FB0BC49, in eight level files (docs/11, "The code of the level files"). */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    F_CARRIER = 0x58, F_FLOOR = 0xFC, F_SINCE = 0xDC, F_FROM = 0x148, F_PLACE = 0x14C, F_UP = 0x150, F_HOLD = 0x160,
    F_WANTS = 0x168, F_SPEED_Y = 0x158, F_PLACE_Y = 0x154, F_PULL_OF = 0x15C, F_SHAKE = 0xF4, F_SHAKE_LEN = 0xF8,
    F_DRIFT_X = 0x9C, F_DRIFT_Z = 0xA4, F_WAIT = 0xE4, F_KEPT = 0x140, F_REST = 0xD8,
    G_CEILING = 0x1D8, G_SKY = 0x13C, Q_PLACE_X = 0x60, Q_PLACE_Z = 0x68, Q_LIMIT = 0x114
};

static inline uint32_t is_less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
static inline void push_one(uint32_t v) { w32(R[S6], v); stack_moves(1); }
static inline void push_pair(uint32_t low, uint32_t high) { w32(R[S6] + 4, high); w32(R[S6], low); stack_moves(2); }

/* Setting up: how long it has gone on, where the ceiling leaves it, and what it asks for from its carrier */
void bouncer_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, low;
    switch (at) {
    case 0x000: push_one(get(F_SINCE) << 6); GO(0x020);
    case 0x028:
        stack_moves(1);
        a = game(G_CEILING) - (0x2800 + (r32(OWN(0)) << 2));
        put(0x64, a);
        if (is_less(a, get(F_FLOOR))) put(0x64, get(F_FLOOR));
        stack_moves(-1);
        GO(0x084);
    case 0x0B4:
        if (get(O_IS) & 0x20) {
            v = get(F_CARRIER) ? get(F_SINCE) : 0;
            put(F_FROM, v); put(F_UP, 0);
        }
        GO(0x104);
    case 0x10C:
        v = get(F_FROM);
        a = v ? !is_less(get(F_SINCE) - v, get(F_HOLD)) : 0;
        low = a | (get(F_CARRIER) ? get(F_PLACE) : 0);
        push_one(low ? get(F_WANTS) : 0);
        GO(0x178);
    case 0x180:
        push_pair(0, in_a_picture(get(0x16C)));
        GO(0x1B4);
    case 0x1BC:
        put(F_PLACE, r32(R[S6] - 4));
        stack_moves(-1);
        GO(0x1D8);
    }
    DONE;
}

/* How it is put in step with what it rides on: its drift is the way its carrier moved the last picture */
void bouncer_looks(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, who, a, floor_of, t;
    switch (at) {
    case 0x1E4:
        who = get(F_CARRIER);
        if (who && (get(O_IS) & 0x4000)) {
            w32(OWN(0), r32(who + Q_PLACE_X)); w32(OWN(1), get(0x64)); w32(OWN(2), r32(who + Q_PLACE_Z));
            stack_moves(3);
            push_pair(r32(OWN(0)), in_a_picture(0x32000));
            GO(0x268);
        }
        push_pair(get(0x60), in_a_picture(0x25800));
        GO(0x3E8);
    case 0x270:
        v = r32(R[S6] - 4);
        w32(R[S6], in_a_picture(0x32000)); w32(R[S6] - 4, r32(OWN(2)));
        put(F_DRIFT_X, v);
        stack_moves(1);
        GO(0x2B0);
    case 0x2B8:
        v = r32(R[S6] - 4);
        w32(R[S6] - 4, 0);
        put(F_DRIFT_Z, v);
        GO(0x2D0);
    case 0x2D8:
        w32(R[S6] - 4, is_less(0x1B800, r32(R[S6] - 4)));
        GO(0x2F8);
    case 0x300:
        if (get(F_WANTS) != 0 && get(F_FROM) == 0) {
            who = get(F_CARRIER);
            a = get(0x178);
            floor_of = r32(who + Q_LIMIT);
            put(F_SPEED_Y, is_less(a, floor_of) ? floor_of : a);
            t = get(F_SPEED_Y);
            if (!is_less(t, 0xFFFB5000u)) put(F_SPEED_Y, 0xFFFB5000u);
            v = sar(get(F_SPEED_Y) * 0x99, 8);
            put(F_FROM, get(F_SINCE));
            put(F_SPEED_Y, v);
        }
        stack_moves(-3);
        GO(0x450);
    case 0x3F0:
        v = r32(R[S6] - 4);
        w32(R[S6], in_a_picture(0x25800)); w32(R[S6] - 4, get(0x68));
        put(F_DRIFT_X, v);
        stack_moves(1);
        GO(0x430);
    case 0x438:
        v = r32(R[S6] - 4);
        stack_moves(-1);
        put(F_DRIFT_Z, v);
        GO(0x450);
    }
    DONE;
}

/* The leaving ones: whether it waits at all, what comes of the turn asked for, and the angle it is given */
void bouncer_ends(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x45C:
        if (get(F_WAIT) == 0) DONE;
        GO(0x474);
    case 0x47C:
        put(O_TURN, divide(r32(R[S6] - 4), 0x28A));
        stack_moves(-1);
        GO(0x4A4);
    case 0x4AC:
        put(0x74, r32(R[S6] - 4));
        stack_moves(-1);
        DONE;
    }
    DONE;
}

/* The fall: faster by a pull each picture, put on by the speed; when it reaches the ground going down it comes back at half
 * the speed the other way. Then it follows the carrier's place with a shake that wears off, or goes by pace alone */
void bouncer_falls(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t speed, place, pull, t, a, b, steps, x, z, c;
    switch (at) {
    case 0x4C8:
        speed = get(F_SPEED_Y) + in_a_picture(0x1F4000);
        place = get(F_PLACE_Y) + in_a_picture(speed);
        put(F_SPEED_Y, speed); put(F_PLACE_Y, place);
        if (!is_less(place, 0) && !is_less(speed, 0)) { place = 0; put(F_SPEED_Y, divide(speed, 0xFFFFFFFEu)); }
        put(F_PLACE_Y, place);
        put(0x64, get(0x88) + get(F_PLACE) + place);
        GO(0x568);
    case 0x574:
        w32(OWN(0), get(0x60)); w32(OWN(1), get(0x68));
        stack_moves(2);
        pull = get(F_PULL_OF);
        if (is_less(pull, 0)) {
            t = get(F_SHAKE) + in_a_picture(0u - pull);
            put(F_SHAKE, remainder_of(t, get(F_SHAKE_LEN) - 0x100));
            GO(0x5E8);
        }
        steps = in_a_picture(pull);
        if (is_less(0x100, get(F_SHAKE_LEN))) {
            push_pair(get(F_SHAKE_LEN) + (steps - 0x100), steps);
            GO(0x65C);
        }
        a = sar(get(0x84), 8) + (sar(get(0x8C), 8) + game(G_SKY));
        a <<= 6;
        b = 0x600 - divide(get(0x88) - get(0x64), 0x64);
        w32(OWN(2), a); w32(OWN(3), b);
        stack_moves(2);
        if (((get(0x84) + get(0x8C)) & 0x2000) != 0) w32(OWN(2), 0u - r32(OWN(2)));
        GO(0x720);
    case 0x5F0: case 0x668:
        put(0x60, get(0x84)); put(0x68, get(0x8C));
        goto carried_on;
    case 0x728:
        c = r32(R[S6] - 4);
        put(0x60, get(0x84) + sar(c * r32(OWN(3)), 8));
        stack_moves(-1);
        GO(0x760);
    case 0x768:
        c = r32(R[S6] - 4);
        a = get(0x8C) + sar(c * r32(OWN(3)), 8);
        stack_moves(-3);
        put(0x68, a);
    carried_on:
        x = get(F_DRIFT_X) + (get(0x60) - r32(OWN(0)));
        z = get(F_DRIFT_Z) + (get(0x68) - r32(OWN(1)));
        put(F_DRIFT_X, x); put(F_DRIFT_Z, z);
        stack_moves(-2);
        DONE;
    }
    DONE;
}

/* The small ones: the rest it comes to, and the look's half-word asked for by a number that must not be nothing */
void bouncer_small(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x894: put(0x98, get(F_REST)); put(F_KEPT, 0); DONE;
    case 0x8B0:
        if (is_less(get(F_PLACE), 0xFFF83000u)) DONE;
        w32(R[S6] + 8, PAL(0x111, 0x147)); w32(R[S6] + 4, 0);
        w32(R[S6], (uint32_t)(int32_t)(int16_t)mem_r16(o + 0x20));
        stack_moves(3);
        GO(0x8F8);
    case 0x900:
        v = r32(R[S6] - 4);
        mem_w16(o + 0x20, v);
        stack_moves(-1);
        if ((int16_t)mem_r16(o + 0x20) == 0) put(F_KEPT, 0);
        DONE;
    }
    DONE;
}
