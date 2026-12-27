/* What an object does by itself every picture (USA 8001E78C): the hero walks where the pad says, everybody turns to
 * where he is heading, moves at his speed, collides, follows his path, falls, lands, carries what stands on him, and
 * puts the boxes he is touched by in their list. What of all this an object does is a bit each in O_DOES; an object
 * with none only gets its picture and its matrix brought up to date.
 *
 * It calls a good deal of the game. What is written by hand already is called as C; three functions are not yet (the
 * collisions with the level, 8002AA94, and two of a ride), so this is a function in parts (parts.h): the game's own
 * stack frame, 0x80 bytes, with s2 the object, s7 where it was before, fp what goes to the drawing, s5 what stands on
 * it and s6 what had happened to it before. In the frame, 0x18 is how far it goes and 0x28 where it started. */
#include "parts.h"
#include "n_object.h"
#include "n_math.h"

int32_t follow_path(uint32_t o, int32_t along, uint32_t out);
void turned_by_camera(int32_t v[3]);
void turned_place(int32_t v[3], uint32_t place, uint32_t angles, uint32_t scales);
uint32_t touch_box(uint32_t o, int32_t which);

/* Speeds count for a step of the clock, which is longer when pictures take longer; never more than a tenth of a second. */
int32_t clock_step(void) { uint32_t t = r32(r32(CLOCK) + 0x18); return t <= LONGEST_STEP ? (int32_t)t : LONGEST_STEP; }
static int32_t times(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }
static int32_t per_step(int32_t v) { return times(v, clock_step()) / SPEED_PARTS; }
static int32_t limit(int32_t v, int32_t most) { return v < most ? v < -most ? -most : v : most; }
static void set_bits(uint32_t at, uint32_t bits) { w32(at, r32(at) | bits); }

/* An angle brought towards another at a speed (8001FAC8), by the shorter way. For an object that asks for it (a bit of
 * O_DOES) more slowly as it gets there. O_IS says whether it arrived, and which way it turns. */
static uint32_t turned_towards(uint32_t from, uint32_t to, int32_t speed, uint32_t o)
{
    int32_t step = per_step(speed), way = (int32_t)((to - from) << 20) >> 20, left = way < 0 ? -way : way;

    if (o && r32(o + O_DOES) & 0x20000000 && left < step * 4)
        step = left < step ? step / 8 : left < step * 2 ? step / 4 : left < step * 3 ? step / 2 : step * 3 / 4;
    if (left < step) {
        if (o) set_bits(o + O_IS, 0x800);
        return to;
    }
    if (left == 0x800 && (int32_t)to >= 0x800) way = -way; /* half a turn is the same either way */
    if (o) w32(o + O_IS, way < 0 ? r32(o + O_IS) | 8 : r32(o + O_IS) & ~8u);
    return (way < 0 ? from - (uint32_t)step : from + (uint32_t)step) & 0xFFF;
}

/* The same always the way the speed says, however long (8001FC40). */
static uint32_t turned_by(uint32_t from, uint32_t to, int32_t speed, uint32_t o)
{
    int32_t step = per_step(speed), way = (int32_t)((to - from) << 20) >> 20;

    if (way && ((step ^ way) < 0 || (way < 0 ? -way : way) >= (step < 0 ? -step : step))) return (from + (uint32_t)step) & 0xFFF;
    if (o) set_bits(o + O_IS, 0x800);
    return to;
}

/* How the hero walks: six numbers for each thing he may be doing or wearing. */
enum { GAIN, FASTEST, SLOWS, LOSES, STOPS, TURNS, WALKS = 0x8005C380, IN_THE_AIR = 0x8005C488, AIR_MOST = 0x8005C4BC, STARTED = 0x8006AED8 };
static int32_t walk_number(uint32_t walk, int which) { return i32(walk + (uint32_t)which * 4); }

static uint32_t walk_of(uint32_t o)
{
    uint32_t state = r32(o + O_STATE), ride = state >> 28, five = r32(o + O_MODE) == 5, slow = r32(o + O_IS) & 0x2000, w = 0;

    if (state & 0x10) return WALKS + 3 * 24;
    if (state & 8) {
        if (state & 0x80000) return WALKS + (ride == 3 || five ? 14 : 8) * 24;
        if (slow) return WALKS + 6 * 24;
        return WALKS + (ride == 3 ? 18 : ride == 2 ? 2 : ride == 11 ? 20 : ride == 12 ? 22 : five ? 24 : 2) * 24;
    }
    if (!(state & 4)) return WALKS;
    w = ride == 2 ? five ? 4 : 10 : ride == 4 ? 15 : state & 0x200000 ? 9 : state & 0x80000 ? ride == 3 || five ? 14 : 7 : slow ? 5
      : ride == 11 ? 19 : ride == 12 ? 21 : ride == 3 ? five ? 23 : 17 : five ? 4 : 1;
    return WALKS + w * 24;
}

/* The hero pushed about while he is in the air, or slides (8001E4BC): the pad adds to his speed, and does not set it. */
static void pushed(uint32_t o, uint32_t walk)
{
    int32_t v[3], push = i32(PAD + 0x40), fast, most = walk_number(walk, FASTEST);
    uint32_t way = r32(PAD + 0x3C), none = r32(PAD + 0x44), sliding = r32(o + O_IS) & 0x2000000, i;

    if (push < 0x99 || !(r32(o + O_DOES) & 0x80)) none = 8, push = 0;
    else w32(o + O_HEADING, turned_towards(r32(o + O_HEADING), (r32(0x80065DA4) + way) & 0xFFF, walk_number(walk, TURNS), 0));
    push = times(push, per_step(walk_number(walk, GAIN))) >> 8;
    v[0] = times(sine_of(way) >> 4, push) >> 8;
    v[1] = 0;
    v[2] = times(cosine_of(way) >> 4, push) >> 8;
    turned_by_camera(v);
    for (i = 0; i < 3; i += 2) {
        uint32_t at = o + O_SPEED + i * 4;
        int32_t s = i32(at) + v[i];
        if (none == 8 || !sliding) s = times(s, sliding ? walk_number(walk, SLOWS) : 0xC7) >> 8;
        w32(at, limit(s, most));
    }
    /* his pace is what he really went, from where he was in the last picture */
    v[0] = (i32(o + O_AT) - i32(STARTED)) >> 6;
    v[2] = (i32(o + O_AT + 8) - i32(STARTED + 8)) >> 6;
    fast = times((int32_t)root_of((uint32_t)(times(v[0], v[0]) + times(v[2], v[2]))), A_SECOND * 0x100);
    if (fast < 0x6400) { if (none != 8) fast = 0x6400; }
    else if (most < fast) fast = most;
    w32(o + O_PACE, fast);
}

/* Walking: the heading goes to where the pad says and the pace up or down; the speed is the pace along the heading. */
static void walked(uint32_t o, uint32_t walk)
{
    int32_t push = PAL(i32(PAD + 0x40), times(i32(PAD + 0x40), 69) / 64), pace = i32(o + O_PACE), off;
    uint32_t heading = r32(o + O_HEADING), state = r32(o + O_STATE), want;

    if (r32(PAD + 0x44) != 8) {
        want = (r32(0x80065DA4) + r32(PAD + 0x3C)) & 0xFFF;
        off = (int32_t)want - (int32_t)heading;
        if (off < 0) off = -off;
        if (off > 0x800) off = 0x1000 - off;
        w32(o + 0x16C, want);
        if (state & 8 ? 1 : pace <= 0x100 || off <= 0x400) {
            int32_t gain = per_step(walk_number(walk, GAIN));
            int turns = (state & 0x80000) != 0;
            if (state & 8) {
                gain = times(gain, cosine_of((uint32_t)off) >> 6) >> 6; /* less, the more he has to turn */
                pace += gain;
                if (pace > 0x100 && !turns) {
                    if (off < 0x7C8) turns = 1;
                    else { /* right back: he brakes first */
                        pace -= per_step(walk_number(walk, LOSES));
                        if (pace < 0) pace = 0;
                        want = heading;
                    }
                }
            } else pace += gain;
            if (turns) want = turned_towards(heading, want, walk_number(walk, TURNS), 0);
            w32(o + O_HEADING, heading = want);
        } else {
            pace = walk_number(walk, SLOWS) ? pace - per_step(walk_number(walk, LOSES)) : 0;
            if (pace < 0) pace = 0;
        }
        if (walk_number(walk, FASTEST) < pace) pace = walk_number(walk, FASTEST);
    } else {
        push = 0x100;
        if (!(r32(o + O_IS) & 0x2000000) && walk != WALKS + 7 * 24 && walk != WALKS + 14 * 24) {
            pace -= times(walk_number(walk, STOPS) / SPEED_PARTS, clock_step());
            if (pace < 0) pace = 0;
        }
    }
    w32(o + O_PACE, pace);
    push = times(push, pace) >> 8;
    w32(o + O_SPEED, times(sine_of(heading) >> 4, push) >> 8);
    w32(o + O_SPEED + 8, times(cosine_of(heading) >> 4, push) >> 8);
}

static void limit_speed(uint32_t o, int32_t most) { uint32_t i; for (i = 0; i < 3; i++) w32(o + O_SPEED + i * 4, limit(i32(o + O_SPEED + i * 4), most)); }

static void hero_steered(uint32_t o)
{
    uint32_t state = r32(o + O_STATE), air = r32(o + O_IS) & 0x2000000, ride = state >> 28;

    if (air || (r32(G_TIME) - r32(o + 0x170) < PAL(11, 9) && !(state & 0x282000))) {
        if (!(state & 0x282000)) { w32(R[GP] + 0xAC, IN_THE_AIR); pushed(o, IN_THE_AIR); return; }
        limit_speed(o, i32(AIR_MOST));
        return;
    }
    if (!(r32(o + O_DOES) & 0x80) || ride == 1 || (ride >= 8 && ride < 11)) return;
    if (r32(GAME + 0xA4) == 0x100) walked(o, walk_of(o));
}

/* Farther than x, y or z from another place (80031BD0)? Noted in O_IS. */
static int outside(uint32_t o, uint32_t a, uint32_t b, int32_t x, int32_t y, int32_t z)
{
    int32_t most[3], i, d;
    most[0] = x; most[1] = y; most[2] = z;
    for (i = 0; i < 3; i++) {
        d = (int32_t)(r32(a + (uint32_t)i * 4) - r32(b + (uint32_t)i * 4));
        if (most[i] < d || d < -most[i]) {
            if (o) set_bits(o + O_IS, 0x8000);
            return 1;
        }
    }
    return 0;
}

static void copy3(uint32_t to, uint32_t from) { w32(to, r32(from)); w32(to + 4, r32(from + 4)); w32(to + 8, r32(from + 8)); }

/* The ride of the one kind of level where he bounces on the water's waves instead of standing on them. Answers 0
 * when he is down and stays down. */
static int bounced(uint32_t o)
{
    int32_t t = clock_step(), pull = (int32_t)((uint32_t)(t * 125) << 12) / PICTURE_TIME, gap = i32(o + O_FLOOR) - i32(o + O_AT + 4), v, d;
    uint32_t now = r32(G_TIME);

    if (i32(o + 0x17C) >= 0 && i32(o + O_SPEED + 4) < -pull && now - r32(o + O_LANDED) >= 2) { /* a new blow: how hard goes by how he leans */
        v = ((int32_t)(r32(o + O_TURN) << 20) >> 20) / 4;
        v = v >= 0x71 ? 0x71 : v < -0x2D ? -0x2D : v;
        d = i32(o + O_SPEED + 4);
        w32(o + O_FALL, d);
        w32(o + 0x17C, times(d, (v < 0 ? -v : v) + 0x80) >> 8);
        w32(o + 0x178, 0);
    } else if (gap < pull / A_SECOND) {
        v = times(gap, times(i32(o + O_PACE), PAL(44, 36)) / 2048000);
        w32(o + 0x17C, 0);
        w32(o + O_SPEED + 4, (uint32_t)times(v, PICTURE_TIME) / (uint32_t)t);
        return 0;
    }
    v = i32(o + 0x17C) + PAL(0x1D292, 0x22FE8);
    w32(o + 0x17C, v);
    set_bits(o + O_IS, 1);
    w32(o + O_LANDED, now);
    d = i32(o + 0x178) + v / A_SECOND;
    if (d > 0) d = 0;
    w32(o + 0x178, d);
    d += i32(o + O_FLOOR);
    if (i32(o + O_AT + 4) < d) w32(o + O_AT + 4, d);
    if (v > 0) w32(o + O_SPEED + 4, (uint32_t)times(v / A_SECOND, PAL(22, 18) * PICTURE_TIME) / (uint32_t)t);
    return 1;
}

/* What the script interpreter keeps in the scratchpad, put back after others have used it (8001AB64): five numbers
 * its handlers read often, and the table of the handlers. */
void scripts_ready(void)
{
    uint32_t i;
    w32(0x1F800050, r32(GAME + 0x19C));
    w32(0x1F800054, clock_step());
    w32(0x1F800058, GAME + 0x60);
    for (i = 0; i < 0x148; i += 4) w32(0x1F800060 + i, r32(0x8005D120 + i));
    w32(0x1F80005C, 0x1F800060);
}

/* Room for the collisions with the level in the scratchpad (8002D8E0): where its three parts go, and one of them filled. */
static void collisions_ready(void)
{
    uint32_t i, gp = R[GP];
    w32(gp + 0x264, 0x1F800100); w32(gp + 0x260, 0x1F800180); w32(gp + 0x268, 0x1F800380);
    for (i = 0; i < 0x80; i += 4) w32(0x1F800380 + i, r32(0x8005C884 + i));
}

enum { FRAME = 0x80, SAVED = 0x58, WENT = 0x18, WAS = 0x28, NORMAL = 0x38, PLACE = 0x48, FLOOR_ROOM = 0x800676B0 };
enum { S0_ = 1u << 16, S1_ = 1u << 17, S3_ = 1u << 19, S4_ = 1u << 20 };

uint32_t object_movement(uint32_t pc)
{
#define o R[S2]
    uint32_t i, d, sp = R[SP];

    switch (pc) {
    case 0:
        frame_in(FRAME, SAVED, 9);
        sp = R[SP];
        o = R[A0]; R[S7] = R[A1]; R[S8] = R[A2];
        if (!r32(o + O_DOES)) {
            w32(o + O_IS, r32(o + O_IS) & 0xF8CA207E);
            R[A0] = o; R[A1] = o + O_SIZE;
            if (!object_frame_now()) {
                CALL(8001B0BC, 2, 8001E7EC);
            }
            R[A0] = o; R[A1] = R[S8];
            if (!object_box(o, R[S8])) {
                CALL(8001B630, 2, 8001E7F8);
            }
            w32(o + O_CARRIED, 0);
            break;
        }
        R[S6] = r32(o + O_IS);
        R[S5] = r32(o + O_CARRIED);
        if (o == r32(HERO)) {
            hero_steered(o);
            copy3(STARTED, o + O_AT);
            d = r32(o + O_RECORD); /* what had happened to him in the last eight pictures */
            for (i = 7; i; i--) w32(d + 0x4C + i * 4, r32(d + 0x48 + i * 4));
            w32(d + 0x4C, R[S6]);
        }
        i = r32(o + O_IS);
        w32(o + O_IS, i & ((i & 1) && !(r32(o + O_STATE) & 8) ? 0xF8CA207E : 0xFACA207E));
        d = r32(o + O_DOES);
        if (d & 1) w32(o + O_TURN + 4, turned_towards(r32(o + O_TURN + 4), r32(o + O_HEADING), i32(o + O_TURNING), o));
        if (d & 0x80000) w32(o + O_TURN + 4, turned_by(r32(o + O_TURN + 4), r32(o + O_HEADING), i32(o + O_TURNING), o));
        if (d & 0x2000) w32(o + O_TURN, turned_towards(r32(o + O_TURN), r32(o + O_PITCH), i32(o + 0x124), 0));
        R[A0] = o; R[A1] = o + O_SIZE;
        if (!object_frame_now()) {
            DEAD(S0_ | S1_ | S3_ | S4_);
            CALL(8001B0BC, 2, 8001F0F8);
        }
        R[A0] = o; R[A1] = R[S8];
        if (!object_box(o, R[S8])) {
            DEAD(S0_ | S1_ | S3_ | S4_);
            CALL(8001B630, 2, 8001F104);
        }
        w32(o + O_CARRIED, 0);
        sp = R[SP];
        d = r32(o + O_DOES);
        if (d & 0x40) { /* he moves */
            copy3(sp + WAS, o + O_AT);
            for (i = 0; i < 3; i++) w32(sp + WENT + i * 4, per_step(i32(o + O_SPEED + i * 4)));
            if (!(d & 8)) for (i = 0; i < 3; i++) w32(o + O_AT + i * 4, r32(o + O_AT + i * 4) + r32(sp + WENT + i * 4));
            else {
                w32(o + 0x11C, 0xFF);
                w32(0x1F80005C, 0x8005D120);
                if (r32(o + O_STATE) >> 28 == 10) { /* over water: how high it is there, and the way it slopes, for the ride to lean */
                    R[S3] = r32(r32(o + O_REACH) + 0x10);
                    R[S0] = FLOOR_ROOM;
                    R[A0] = sp + NORMAL; R[A1] = o; R[A2] = FLOOR_ROOM; R[A3] = sp + WENT;
                    DEAD(S1_ | S4_);
                    CALL(80044CA0, 4, 8001F27C);
                    w32(o + O_FLOOR, R[V0]);
                    w32(FLOOR_ROOM + 0x348, r32(HERO));
                    R[A0] = FLOOR_ROOM;
                    CALL(8005D968, 1, 8001F294);
                    {
                        int32_t x = i32(R[SP] + NORMAL), y = i32(R[SP] + NORMAL + 4), z = i32(R[SP] + NORMAL + 8), ax = (x < 0 ? -x : x) >> 8, az = (z < 0 ? -z : z) >> 8;
                        w32(R[S3] + 4, angle_of(x, z));
                        w32(R[S3], 0x400 - angle_of(y, (int32_t)(root_of((uint32_t)(times(ax, ax) + times(az, az))) << 8)));
                        w32(R[S3] + 8, 0);
                        x = i32(o + 0x13C);
                        if (i32(o + O_FLOOR) < x) w32(o + O_FLOOR, x);
                        w32(r32(o + O_REACH), r32(o + O_FLOOR));
                        w32(o + 0x13C, 0x80000000);
                    }
                } else {
                    collisions_ready();
                    R[A0] = o; R[A1] = sp + WENT; R[A2] = 0x80067E40;
                    DEAD(S0_ | S1_ | S3_ | S4_);
                    CALL(8002AA94, 3, 8001F360);
                    if ((R[S6] & 0x2000000) && (R[S6] & 1) && !(r32(o + O_IS) & 1)) set_bits(o + O_IS, 0x2000000);
                }
                scripts_ready();
            }
            sp = R[SP];
            d = r32(o + O_DOES);
            if (d & 0x8000) {
                follow_path(o, 0, sp + PLACE);
                w32(o + O_FLOOR, r32(sp + PLACE + 4));
                if (r32(o + O_IS) & 0x200) copy3(o + O_AT, sp + WAS); /* he went off it: back */
            }
            if (d & 0x1000) limit_speed(o, i32(o + O_PITCH));
            if ((d & 0x4000) && i32(o + O_FLOOR) >= i32(o + O_AT + 4) && !(r32(o + O_STATE) >> 28 == 10 && bounced(o))) {
                set_bits(o + O_IS, 1); /* on the ground */
                w32(o + O_AT + 4, r32(o + O_FLOOR));
                w32(o + O_LANDED, r32(G_TIME));
                if (i32(o + O_SPEED + 4) < 0) { w32(o + O_FALL, r32(o + O_SPEED + 4)); w32(o + O_SPEED + 4, 0); }
            }
        }
        d = r32(o + O_DOES);
        if ((d & 0x200000) && R[S5] && (R[S6] & 0x4000)) { /* who stands on it goes with it, and round with it */
            uint32_t rider = R[S5], was = R[S7];
            int32_t v[3], x = (int32_t)((r32(o + O_TURN) - r32(was + 12)) << 20) >> 20, y = (int32_t)((r32(o + O_TURN + 4) - r32(was + 16)) << 20) >> 20;
            for (i = 0; i < 3; i++) {
                uint32_t to = r32(rider + O_AT + i * 4) + r32(o + O_AT + i * 4) - r32(was + i * 4);
                w32(rider + O_AT + i * 4, to);
                v[i] = (int32_t)(to - r32(o + O_AT + i * 4));
                w32(sp + WENT + i * 4, v[i]);
            }
            w32(sp + WAS, x); w32(sp + WAS + 4, y); w32(sp + WAS + 8, r32(o + O_TURN + 8));
            if (x || y) {
                w32(sp + 0x10, 0); w32(sp + 0x14, rider + O_AT);
                turned_place(v, o + O_AT, sp + WAS, 0);
                for (i = 0; i < 3; i++) w32(rider + O_AT + i * 4, v[i]);
                w32(rider + O_HEADING, r32(rider + O_HEADING) + (uint32_t)y);
            }
        }
        if (d & 0x20) { /* it falls, down to a speed */
            int32_t v = i32(o + O_SPEED + 4) - ((clock_step() * 125) << 15) / SPEED_PARTS;
            w32(o + O_SPEED + 4, v < (int32_t)0xFFD12000 ? (int32_t)0xFFD12000 : v);
        }
        if (d & 0x10) { /* it can be touched, if the hero is near */
            uint32_t box = GAME + 0x384;
            w32(sp + 0x10, r32(box + 4)); w32(sp + 0x14, r32(box + 8));
            if (!outside(o, o + O_AT, r32(HERO) + O_AT, i32(box), i32(box + 4), i32(box + 8))) {
                uint32_t anim = r32(o + O_ANIM), n = 1;
                if (anim && mem_r8(anim) == 1) n = r32(r32(r32(o + O_RECORD) + 0x20) + 0x14);
                for (i = 0; (int32_t)i < (int32_t)n; i++) touch_box(o, (int32_t)i);
            }
        }
        break;
    default:
        return leave_it(pc);
    }
    SPARE(COMPILED | NO_V0);
    return frame_out(FRAME, SAVED, 9);
#undef o
}

/* Two of these that others call. */
int far_from_place(void) { uint32_t sp = R[SP]; SPARE(NO_V1); R[V0] = (uint32_t)outside(R[A0], R[A1], R[A2], (int32_t)R[A3], i32(sp + 0x10), i32(sp + 0x14)); return 1; }
int script_tables_ready(void) { scripts_ready(); SPARE(NO_V0 | NO_V1); return 1; }
