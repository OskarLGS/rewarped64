/* Things that keep to a band of distance from the one that made them, turn to face it, and spend time in each band
 * (docs/11, "The code of the level files"). The piece is in one level file, and the script it belongs to comes in several
 * copies that share some of their stretches, so most of what is here is a body that is reached from more than one place;
 * the place it goes on at is counted from where the body began in the copy it is in. Written by hand from piece
 * 353A0D1527F76590. */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    F_OWNER = 0x54,
    F_REACHED = 0x110, F_REACHED_COUNT = 0x144, F_CLOSE = 0x114, F_CLOSE_COUNT = 0x140,
    F_DISTANCE = 0x14C, F_BAND = 0x158, F_WAITS = 0x154, F_WAITS_GIVEN = 0x12C,
    F_RANGE = 0x16C, F_LAP = 0x134, F_WAY = 0x70, F_WAY_NOW = 0x74, F_LEAN = 0x9C,
    G_X = 0x94, G_Z = 0x9C, G_ANGLE = 0xA4,
    O_WAITED = 0xE0, IS_ASKED = 0x20
};

/* Where a body that begins at `from` in its copy goes on is counted from there: this is the place of the copy's first body
 * that has the same code, so `d` is how far the copy is from the first */
#define CONTINUE(place) do { const uint32_t place_ = (place); if (!place_) DONE; GO(place_); } while (0)

/* It goes round a track of length F_RANGE: every picture it moves on by its lap (a step's share of it), and past the end it
 * starts again from there */
static void moved_on(uint32_t o)
{
    const uint32_t along = get(O_ALONG) + sar(get(F_LAP) * r32(S_STEP), 10), range = get(F_RANGE);
    put(O_ALONG, along);
    if (!((int32_t)along < (int32_t)range)) put(O_ALONG, along - range);
}
/* Where it will be after one more lap, put in a place of the frame that the script reads */
static void lap_to_frame(uint32_t o)
{
    uint32_t sum;
    w32(OWN(0), 0);
    stack_moves(1);
    sum = get(O_ALONG) + get(F_LAP);
    w32(OWN(0), sum);
    if (!((int32_t)sum < (int32_t)get(F_RANGE))) w32(OWN(0), sum - get(F_RANGE));
}

/* Eight numbers the script is handed, the first of them what to do and the rest what to show */
static void eight_words(uint32_t first)
{
    static const uint32_t rest[7] = { 0, 0, 0, 0x4000, 0x266, 0x18, 1 };
    const uint32_t s = R[S6];
    uint32_t i;
    for (i = 0; i < 7; i++) w32(s + 4 + 4 * i, rest[i]);
    w32(s, first);
    stack_moves(8);
}

/* The waits: two are counted down by what was put in them (F_CLOSE, F_REACHED), and a third kind of ask is made every eighth
 * picture while they run. Each goes on to the next when it has nothing to say */
static uint32_t fifth_wait(uint32_t o, uint32_t d) /* at 0x9AC of the first copy: are both over */
{
    const uint32_t first = (int32_t)get(F_CLOSE_COUNT) < 1, second = (int32_t)get(F_REACHED_COUNT) < 1;
    push(first ? second : first);
    return d + 0x9E4;
}
static uint32_t heading_wait(uint32_t o); /* what the fourth copy does instead of the fifth wait */
static uint32_t fourth_wait(uint32_t o, uint32_t d, int fourth_copy) /* 0x920 */
{
    if (!((int32_t)get(F_REACHED_COUNT) < 1) || (get(O_SINCE) & 7) != 4) return fourth_copy ? heading_wait(o) : fifth_wait(o, d);
    eight_words(0x600);
    return d + 0x9A0;
}
static uint32_t third_wait(uint32_t o, uint32_t d, int fourth_copy) /* 0x89C */
{
    if (!((int32_t)get(F_CLOSE_COUNT) < 1) || (get(O_SINCE) & 7)) return fourth_wait(o, d, fourth_copy);
    eight_words(0x500);
    return d + 0x914;
}
static uint32_t second_wait(uint32_t o, uint32_t d) /* 0x7C4 */
{
    const uint32_t by = get(F_REACHED);
    uint32_t left;
    if (!by) return third_wait(o, d, 0);
    left = get(F_REACHED_COUNT) - by;
    put(F_REACHED_COUNT, left);
    if (!((int32_t)left < 1)) { put(F_REACHED, 0); return d + 0x830; }
    put(F_REACHED_COUNT, 0);
    push(0x600);
    return d + 0x810;
}
static uint32_t first_wait(uint32_t o, uint32_t d) /* 0x6EC */
{
    const uint32_t by = get(F_CLOSE);
    uint32_t left;
    if (!by) return second_wait(o, d);
    left = get(F_CLOSE_COUNT) - by;
    put(F_CLOSE_COUNT, left);
    if (!((int32_t)left < 1)) { put(F_CLOSE, 0); return d + 0x758; }
    put(F_CLOSE_COUNT, 0);
    push(0x500);
    return d + 0x738;
}

/* Which band the distance is in: 0 near, 1 far, 2 very far. A band that is the one it was in changes nothing */
static uint32_t band_kept(uint32_t o, uint32_t d) /* 0xD0 */
{
    const uint32_t band = r32(OWN(0));
    put(F_BAND, band);
    if (band) { w32(TOP, band); return d + 0x190; }
    return d + 0xEC;
}
static uint32_t band_taken(uint32_t o, uint32_t d) /* 0x24 */
{
    const uint32_t v = r32(TOP);
    uint32_t band, was;
    put(F_DISTANCE, v);
    w32(OWN(0), 0);
    band = (int32_t)v >= 0x6D6000 ? 2 : (int32_t)v >= 0x3E8000 ? 1 : 0;
    w32(OWN(0), band);
    was = get(F_BAND);
    if (was == band) { w32(TOP, was); return d + 0x190; }
    if (was) return band_kept(o, d);
    return d + 0xC8;
}

static uint32_t waits_asked(uint32_t o, uint32_t d);

/* Whether the script has a question for it at all, by the 0x20 bit of what happened to it, and what is asked of it */
void follow_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x00: if (get(O_IS) & IS_ASKED) GO(0x1C); GO(0x1AC);
    case 0xD1C: if (get(O_IS) & IS_ASKED) GO(0xD38); GO(0xF08);
    case 0x198: put(O_DOES, 0x40010); GO(at + 0x14);
    case 0xEF8: put(O_DOES, 0); GO(at + 0x10);
    }
    DONE;
}

/* The band, and the four amounts the script asks for by it */
void follow_band(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x24: case 0xD40: case 0x1320: CONTINUE(band_taken(o, at - 0x24));
    case 0xD0: case 0xDEC: case 0x13CC: CONTINUE(band_kept(o, at - 0xD0));
    case 0xF8: case 0xE14: case 0x13F4: case 0x1928: push(0x100); GO(at + 0x18);
    case 0x118: case 0xE34: case 0x1414: case 0x1948: push(0x200); GO(at + 0x18);
    case 0x138: case 0xE54: case 0x1434: case 0x1968: push(0x300); GO(at + 0x18);
    case 0x158: case 0xE74: case 0x1454: case 0x1988: push(0x400); GO(at + 0x18);
    case 0x178: case 0xE94: case 0x1474: w32(TOP, get(F_BAND)); GO(at + 0x18);
    }
    DONE;
}

/* The distance is given: it is kept and what is left on the stack is whether it is past the far band; later, how it
 * compares with the middle band */
void follow_distance(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x1B4: case 0xF10: {
        const uint32_t v = r32(TOP);
        w32(TOP, (int32_t)v >= 0x3E8000);
        put(F_DISTANCE, v);
        GO(at + 0x24);
    }
    case 0x1E0: {
        if ((int32_t)get(F_DISTANCE) >= 0xC8000) {
            const uint32_t g = r32(S_GAME);
            put(F_LEAN, r32(g + G_X)); put(0xA4, r32(g + G_Z));
            GO(at + 0x40);
        }
        GO(waits_asked(o, at - 0x1E0));
    }
    case 0x228: {
        const uint32_t g = r32(S_GAME), here = r32(g + G_ANGLE), given = r32(TOP);
        w32(TOP, 0x355 < (int32_t)size_of(sar((here << 20) - (given << 20), 20)));
        GO(at + 0x40);
    }
    }
    DONE;
}

/* What it is asked while it waits for the owner: a wait count given (kept, and if it is above nothing the script is asked
 * for it) and the answer to that */
static uint32_t after_waits(uint32_t o, uint32_t d); /* at 0x314 of the first copy */
static uint32_t waits_asked(uint32_t o, uint32_t d)   /* at 0x270 */
{
    const uint32_t v = get(F_WAITS);
    put(O_WAIT, (int32_t)v > 0);
    if ((int32_t)v > 0) { push(v); return d + 0x29C; }
    put(O_WAIT, 0);
    return d + 0x2E8;
}
void follow_waits(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x270: GO(waits_asked(o, at - 0x270));
    case 0x2A4: {
        put(O_WAIT, get(O_WAIT) != 0xFFFFFFFFu);
        if (!get(O_WAIT)) { put(O_WAIT, 0); GO(at + 0x44); }
        CONTINUE(after_waits(o, at - 0x2A4));
    }
    case 0x308: put(F_WAITS, get(F_WAITS_GIVEN)); CONTINUE(after_waits(o, 0));
    }
    DONE;
}

/* Far enough on its track, it only moves on; otherwise the way to the owner is worked out, turned by its own way, and the
 * script is asked to turn it, with seven numbers for that in the frame */
static uint32_t after_waits(uint32_t o, uint32_t d)
{
    uint32_t owner, dx, dy, dz, i;
    if ((int32_t)get(F_DISTANCE) > 0xA2800) { moved_on(o); return first_wait(o, d); }
    for (i = 0; i < 5; i++) w32(OWN(i), 0);
    stack_moves(5);
    owner = get(F_OWNER);
    dx = r32(owner + O_AT) - get(O_AT); dy = r32(owner + O_AT + 4) - get(O_AT + 4); dz = r32(owner + O_AT + 8) - get(O_AT + 8);
    w32(R[S6], 0u - get(F_WAY));
    put(F_LEAN, dx); put(0xA0, dy); put(0xA4, dz);
    w32(OWN(0), sar(dx, 8)); w32(OWN(2), sar(dz, 8));
    stack_moves(1);
    return d + 0x3DC;
}

/* The turn that was asked for has come back in three numbers of the frame; each is turned again by the next, a sixteenth at a
 * time (a rotation that the script cannot do by itself), and from the last a place is made for the owner to be found by */
void follow_turns(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t a, b, c, e, ab, ac;
    switch (at) {
    case 0x3E4: push(0u - get(F_WAY)); GO(at + 0x20);
    case 0x40C:
        a = r32(OWN(3)); b = r32(OWN(2)); c = r32(OWN(4)); e = r32(OWN(0));
        ab = sar(b * a - e * c, 4); ac = sar(b * c + e * a, 4);
        put(0xA4, ab); put(F_LEAN, ac);
        w32(OWN(1), sar(get(0xA0), 8)); w32(OWN(2), sar(ab, 8));
        GO(at + 0x78);
    case 0x490:
        a = r32(OWN(3)); b = r32(OWN(2)); c = r32(OWN(4)); e = r32(OWN(1));
        ab = sar(b * a - e * c, 4); ac = sar(b * c + e * a, 4);
        { const uint32_t was = get(F_LEAN); put(0xA4, ab); put(0xA0, ac); w32(OWN(0), sar(was, 8)); w32(OWN(1), sar(ac, 8)); }
        GO(at + 0x78);
    }
    DONE;
}

/* The last turn is in: is what is found in front of the owner, to its side and within reach; if so the owner is told it
 * is carried by this one. Then it moves on, and the waits are looked at */
void follow_found(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t a = r32(OWN(3)), b = r32(OWN(0)), c = r32(OWN(4)), e = r32(OWN(1)), ab, ac, v3, v0, was;

    ab = sar(b * a - e * c, 4); ac = sar(b * c + e * a, 4);
    put(O_WAIT, !(0x3E800 < (int32_t)ac));
    put(F_LEAN, ab); put(0xA0, ac);
    stack_moves(-5);
    if (!get(O_WAIT)) goto none;
    put(O_WAIT, (int32_t)ac >= -0x6400);
    if (!get(O_WAIT)) goto none;
    v3 = get(0xA4);
    put(O_WAIT, !(0x3E800 < (int32_t)v3));
    if (!get(O_WAIT)) goto zero;
    put(O_WAIT, (int32_t)v3 >= -0x19000);
    if (get(O_WAIT)) goto settled;
zero:
    put(O_WAIT, 0);
settled:
    if (get(O_WAIT)) goto kept;
    put(O_WAIT, !(0x25800 < (int32_t)size_of(ab)));
    if (!get(O_WAIT)) goto no;
    put(O_WAIT, !(0x64000 < (int32_t)v3));
    if (!get(O_WAIT)) goto no;
    put(O_WAIT, (int32_t)v3 >= -0x96000);
    if (get(O_WAIT)) goto again;
no:
    put(O_WAIT, 0);
again:
    if (get(O_WAIT)) goto kept;
    put(O_WAIT, 0);
kept:
    v0 = get(O_WAIT);
    if (v0) goto yes;
none:
    v0 = 0;
yes:
    was = v0;
    put(O_WAIT, was);
    if (was) w32(get(F_OWNER) + O_CARRIED, o);
    moved_on(o);
    GO(first_wait(o, at - 0x514));
}

/* The waits, begun and ended: an amount is put in each and counted down; what the script is asked after is a number of
 * its own, the amount made over to a frame of eight words, or whether both waits are over */
void follow_waits_run(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x748: put(F_CLOSE, 0); GO(at + 0x10);
    case 0x820: put(F_REACHED, 0); GO(at + 0x10);
    case 0x760: case 0x838: case 0x1C6C: case 0x23D4: w32(TOP, sar((r32(TOP) + 0x800) << 6, 8)); GO(at + 0x20);
    case 0x794: case 0x86C: {
        const uint32_t v = r32(TOP), s = R[S6];
        w32(s + 4, 0); w32(s, v); w32(s - 4, at == 0x794 ? 0x500 : 0x600);
        stack_moves(2);
        GO(at + 0x28);
    }
    case 0x7C4: CONTINUE(second_wait(o, 0));
    case 0x89C: CONTINUE(third_wait(o, 0, 0));
    case 0x91C: CONTINUE(fourth_wait(o, at - 0x91C, 0));
    case 0x9A8: CONTINUE(fifth_wait(o, at - 0x9A8));
    case 0xEB8: CONTINUE(fifth_wait(o, at - 0x9AC));
    case 0x9EC: lap_to_frame(o); GO(at + 0x50);
    }
    DONE;
}

/* How far it is along the track and where it stands from the owner, given to the script as a pair of numbers; the heading that
 * comes back is kept; and the turn it makes towards it, a little each picture and never more than a limit */
void follow_heading(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0xA48: case 0x1098: case 0x15B4: {
        const uint32_t s = R[S6];
        w32(s + 4, get(0xA4) - get(0x68)); w32(s, get(F_LEAN) - get(O_AT));
        stack_moves(2);
        GO(at + 0x38);
    }
    case 0xA88: case 0x10D8: case 0x15F4: put(O_HEADING, r32(TOP)); stack_moves(-1); GO(at + 0x1C);
    case 0xAAC: case 0x10FC: case 0x1618: {
        const uint32_t v = r32(TOP), turn = get(F_WAY);
        uint32_t side = sar(sar((get(O_HEADING) << 20) - (turn << 20), 20), 3), aside, sum, now, t0, step;
        put(F_LEAN, v); put(0xA0, side);
        stack_moves(-2);
        if (PAL(0x22, 0x28) < (int32_t)size_of(side)) put(0xA0, (int32_t)side >= 0 ? PAL(0x22, 0x28) : PAL(0xFFFFFFDEu, 0xFFFFFFD8u));
        aside = get(0xA0);
        sum = turn + aside;
        t0 = get(F_WAY_NOW);
        step = t0 + sar(aside * PAL(0x1E, 0x19) - t0, 5);
        now = get(O_TURN);
        t0 = sar((v << 20) - (now << 20), 20);
        t0 = sar(t0, 4);
        put(F_WAY, sum); put(F_WAY_NOW, step); put(F_LEAN, t0);
        if (PAL(0x16, 0x1B) < (int32_t)size_of(t0)) put(F_LEAN, (int32_t)t0 >= 0 ? PAL(0x16, 0x1B) : PAL(0xFFFFFFEAu, 0xFFFFFFE5u));
        put(O_TURN, now + get(F_LEAN));
        DONE;
    }
    }
    DONE;
}

/* The second copy: how far the owner is when it has been looked at, at the end of a wait, and the answer is kept as a band */
static uint32_t laps(uint32_t o, uint32_t at)
{
    moved_on(o);
    lap_to_frame(o);
    return at + 0x94;
}
static uint32_t held_band(uint32_t o) /* 0xFD0 of the second copy */
{
    if (!get(O_WAIT)) return laps(o, 0xFF8);
    put(F_BAND, 0x64);
    return 0xFF0;
}
void follow_near(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0xF3C: {
        const uint32_t g = r32(S_GAME), x = r32(g + G_X), z = r32(g + G_Z);
        const uint32_t near = (int32_t)get(F_DISTANCE) < 0xC8000;
        put(F_LEAN, x); put(0xA4, z); put(O_WAIT, near);
        if (!near) GO(at + 0x40);
        CONTINUE(held_band(o));
    }
    case 0xF84: {
        const uint32_t g = r32(S_GAME), here = r32(g + 0xA4), given = r32(TOP);
        const uint32_t near = (int32_t)size_of(sar((here << 20) - (given << 20), 20)) < 0x356;
        put(O_WAIT, near);
        stack_moves(-1);
        if (!near) put(O_WAIT, 0);
        CONTINUE(held_band(o));
    }
    case 0xFF8: case 0x1514: CONTINUE(laps(o, at));
    }
    DONE;
}

/* The third copy: the same, with its own ways in. The one that says where the wait is kept, and the asks, are the same */
void follow_third(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x12FC: if (get(O_IS) & IS_ASKED) GO(0x1318); GO(0x14E4);
    case 0x14DC: GO(0x14E4);
    case 0x1494: {
        const uint32_t first = (int32_t)get(F_CLOSE_COUNT) < 1, second = (int32_t)get(F_REACHED_COUNT) < 1;
        push(first ? second : first);
        put(O_DOES, 0);
        GO(at + 0x40);
    }
    case 0x14EC: {
        const uint32_t v = r32(TOP);
        w32(TOP, (int32_t)v < 0x3E8000);
        put(F_DISTANCE, v);
        GO(at + 0x20);
    }
    }
    DONE;
}

/* The fourth copy begins with a number of its own: the owner's place is taken and stood for, and the first of its asks
 * is made at once */
static uint32_t held_in_a_band(uint32_t o, uint32_t band) /* the table the band stands for is picked from the object's own */
{
    put(0x15C, R[S3] + (band == 1 ? PAL(0xE8, 0xEC) : band == 2 ? PAL(0xC8, 0xCC) : band == 3 ? 0x8C : 0x60));
    stack_moves(-1);
    return 0x1C64;
}
static uint32_t no_table(uint32_t o)
{
    put(0x15C, 0);
    stack_moves(-1);
    return 0x1C64;
}
static uint32_t heading_wait(uint32_t o) /* 0x1E5C: turn to the owner's way, count up the turn, and ask for the wobble */
{
    const uint32_t turn = get(F_WAY), yaw = get(O_HEADING), here = get(O_TURN);
    uint32_t side = sar(sar((yaw << 20) - (turn << 20), 20), 3), aside, ease, t, count;
    put(0xA0, side);
    if (PAL(0x22, 0x28) < (int32_t)size_of(side)) put(0xA0, (int32_t)side >= 0 ? PAL(0x22, 0x28) : 0u - PAL(0x22, 0x28));
    aside = get(0xA0);
    t = sar((0x18Eu << 20) - (here << 20), 20);
    t = sar(t, 4);
    put(F_WAY, turn + aside); put(F_LEAN, t);
    if (PAL(0x16, 0x1B) < (int32_t)size_of(t)) put(F_LEAN, (int32_t)t >= 0 ? PAL(0x16, 0x1B) : 0u - PAL(0x16, 0x1B));
    ease = here + get(F_LEAN);
    count = get(0x10C) + 1;
    put(O_TURN, ease); put(0x10C, count);
    if (PAL(0x16, 0x1B) < (int32_t)count) put(0x10C, PAL(0x16, 0x1B));
    t = (get(F_WAY_NOW) + get(0x10C)) & 0xFFF;
    w32(R[S6] + 4, 0x2800); w32(R[S6], 0x12C000);
    put(F_WAY_NOW, t);
    stack_moves(2);
    return 0x1FB4;
}

/* The fourth copy: how it stands to the owner, from the start of its script */
void follow_fourth(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x176C: {
        uint32_t sum;
        if (!(get(O_IS) & IS_ASKED)) CONTINUE(third_wait(o, 0x1D50 - 0x89C, 1));
        w32(OWN(0), get(O_AT)); w32(OWN(1), get(O_AT + 4)); w32(OWN(2), get(O_AT + 8));
        stack_moves(3);
        w32(OWN(3), 0);
        stack_moves(1);
        sum = get(O_ALONG) + divide(get(F_LAP), PAL(0x1E, 0x19));
        w32(OWN(3), sum);
        if (!((int32_t)sum < (int32_t)get(F_RANGE))) w32(OWN(3), sum - get(F_RANGE));
        GO(0x1800);
    }
    case 0x1810: {
        const uint32_t third = r32(R[S6] - 0xC), second = r32(R[S6] - 0x10), first = r32(R[S6] - 0x14);
        put(O_DOES, 0x40010); put(F_LAP, r32(TOP) * PAL(0x1E, 0x19));
        put(0x68, third); put(0x64, second); put(0x60, first);
        put(F_DISTANCE, 0); w32(OWN(0), 0);
        stack_moves(-4);
        w32(OWN(0), 0);
        if (get(F_BAND) == 0) { stack_moves(-1); GO(0x19BC); }
        put(F_BAND, 0);
        GO(0x191C);
    }
    case 0x1900: {
        const uint32_t band = r32(OWN(0));
        put(F_BAND, band);
        if (band) { stack_moves(-1); GO(0x19BC); }
        GO(0x191C);
    }
    case 0x19A8: stack_moves(-1); GO(0x19BC);
    case 0x19C4: {
        const uint32_t v = r32(TOP), g = r32(S_GAME);
        put(F_DISTANCE, v); put(0x10C, 0); put(0x5C, r32(g + 0x2C));
        stack_moves(-1);
        GO(at + 0x30);
    }
    case 0x19FC: {
        const uint32_t v = get(0xD8);
        w32(OWN(0), v); put(0x148, v); put(0x160, 0);
        stack_moves(1);
        if (r32(OWN(0))) GO(held_in_a_band(o, r32(OWN(0))));
        if (get(0x148)) GO(no_table(o));
        put(0x5C, r32(r32(S_GAME) + 0x1B8));
        w32(R[S6], 0);
        stack_moves(1);
        GO(0x1A64);
    }
    case 0x1A6C: {
        uint32_t v, bit, count;
        const uint32_t g = r32(S_GAME);
        if (r32(get(F_OWNER) + O_STATE) & 0x20) GO(no_table(o));
        w32(OWN(1), 0);
        stack_moves(1);
        w32(OWN(2), sar(r32(r32(S_GAME)), 8));
        stack_moves(1);
        v = r32(OWN(2));
        if ((int32_t)v < 0x20) {
            count = v;
            bit = 1u << (count & 31);
            if ((int32_t)count < 0) bit = sar(1, (0u - count) & 31);
            put(O_WAIT, r32(g + 0x234) & bit);
        } else {
            count = v - 0x20;
            bit = 1u << (count & 31);
            if ((int32_t)count < 0) bit = sar(1, (0u - count) & 31);
            put(O_WAIT, r32(g + 0x238) & bit);
        }
        v = get(O_WAIT);
        w32(OWN(1), v);
        stack_moves(-1);
        if (v) { push(0); GO(0x1B64); }
        {
            const uint32_t here = r32(r32(S_GAME));
            if (0xC800 + here == 0) { stack_moves(-1); GO(no_table(o)); }
            w32(R[S6] + 4, 0); w32(R[S6], 0xC800 + here);
            stack_moves(2);
            GO(0x1BB8);
        }
    }
    case 0x1B6C: stack_moves(-1); GO(no_table(o));
    case 0x1BC0: stack_moves(-1); GO(no_table(o));
    }
    DONE;
}

/* The rest of the fourth copy: a table the object looks up one place after another, the turns it makes, and the waits */
void follow_tables(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x1CA0: GO(pop() ? 0x1D0C : 0x1CBC);
    case 0x1CC4: case 0x1D14: w32(TOP, sar((r32(TOP) + 0x800) * 0x4B, 8)); GO(at + 0x28);
    case 0x1CFC: case 0x1D4C: CONTINUE(third_wait(o, 0x1D50 - 0x89C, 1));
    case 0x1DD0: CONTINUE(fourth_wait(o, 0x1D50 - 0x89C, 1));
    case 0x1E5C: CONTINUE(heading_wait(o));
    case 0x1FBC: {
        const uint32_t v = r32(TOP), s = R[S6];
        w32(s + 4, sar(v * r32(S_STEP), 10)); w32(s, 0); w32(s - 4, 0);
        put(F_LAP, v);
        stack_moves(2);
        GO(at + 0x40);
    }
    case 0x2004: case 0x2078: {
        const uint32_t v = get(O_SINCE) & 0xF;
        if (at == 0x2004 && v != 8) goto second;
        if (at == 0x2004) { eight_words(0x500); GO(0x2070); }
    second:
        if (v) goto third;
        eight_words(0x600);
        GO(0x20DC);
    }
    case 0x20E4: third:
        push(!(0x32000 < (int32_t)get(O_AT + 4)));
        GO(0x2110);
    }
    DONE;
}

/* The end of the fourth copy: a list of moves the object walks through one place after another, the turn it takes after
 * each, and what is put in place when the walk has begun and ended */
void follow_moves(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x2118: {
        uint32_t list, step, here, next;
        if (!get(0x15C)) DONE;
        if (!((int32_t)(get(O_SINCE) - get(O_WAITED)) >= PAL(0xF, 0xC))) DONE;
        w32(OWN(0), 0); put(O_WAITED, get(O_SINCE)); w32(OWN(1), 0);
        stack_moves(2);
        step = get(0x160); list = get(0x15C);
        here = r32(sar(step, 6) + list);
        w32(OWN(0), here);
        if ((int32_t)here < 0) { put(0x15C, 0); stack_moves(-2); DONE; }
        next = step + 0x100;
        w32(OWN(1), r32(sar(next, 6) + list));
        w32(OWN(2), get(O_AT));
        put(0x160, next + 0x100);
        w32(OWN(3), get(O_AT + 4)); w32(OWN(4), get(O_AT + 8)); w32(OWN(5), get(O_TURN));
        w32(OWN(6), get(O_TURN + 4)); w32(OWN(7), get(O_TURN + 8));
        stack_moves(6);
        GO(0x21F0);
    }
    case 0x21F8: {
        const uint32_t v = pop();
        if (v) { put(0xD8, 0x500); GO(at + 0x24); }
        put(0xD8, 0x600);
        GO(0x2254);
    }
    case 0x2224: case 0x225C: {
        const uint32_t v = r32(TOP), turn = at == 0x2224 ? 0x400 + v : 0xFFFFFC00u - v;
        if (at == 0x2224) put(O_TURN + 4, turn);
        stack_moves(-1);
        put(O_TURN, 0); put(O_TURN + 8, 0); put(O_TURN + 4, turn);
        GO(0x228C);
    }
    case 0x2294: w32(R[S6] + 4, 0); w32(R[S6], 0); stack_moves(2); GO(at + 0x20);
    case 0x22BC: {
        const uint32_t dx = get(0x9C) - get(O_AT), dy = get(0xA0) - get(O_AT + 4), dz = get(0xA4) - get(O_AT + 8);
        const uint32_t s = R[S6];
        put(0x9C, dx); put(0xA0, dy); put(0xA4, dz);
        if (!dy) put(0xA0, 1);
        w32(s + 0x10, dz); w32(s + 0xC, get(0xA0)); w32(s + 8, dx); w32(s + 4, r32(OWN(1))); w32(s, r32(OWN(0)));
        stack_moves(5);
        GO(0x2338);
    }
    case 0x2340: {
        const uint32_t s = R[S6];
        put(O_TURN + 8, r32(s - 4)); put(O_TURN + 4, r32(s - 8)); put(O_TURN, r32(s - 0xC));
        put(O_AT + 8, r32(s - 0x10)); put(O_AT + 4, r32(s - 0x14)); put(O_AT, r32(s - 0x18));
        stack_moves(-6);
        stack_moves(-2);
        DONE;
    }
    case 0x23B0: if (get(O_IS) & IS_ASKED) GO(0x23CC);
        goto late_wait;
    case 0x2430: late_wait: {
        const uint32_t late = (int32_t)(get(O_SINCE) - get(O_WAITED)) >= PAL(0x24, 0x1E), none = get(0x4C) == 0;
        if (late && none) GO(0x2470);
        DONE;
    }
    case 0x2410: w32(R[S6], 0); stack_moves(1); GO(at + 0x18);
    case 0x247C: DONE;
    case 0x26A0:
        put(0x80, 0xA00); put(0x7C, 0xA00); put(O_SIZE, 0xA00); put(O_TURN, 0); put(O_TURN + 4, 0); put(O_TURN + 8, 0);
        GO(at + 0x30);
    case 0x26D8: {
        const uint32_t v = r32(get(O_FROM) + 0x118);
        put(0x114, v); w32(OWN(0), 0); w32(OWN(1), 0);
        stack_moves(2);
        GO(at + 0x38);
    }
    case 0x295C: GO(0x2710);
    case 0x2718: {
        const uint32_t g = r32(S_GAME);
        put(0x9C, r32(g + 0x94)); put(0xA0, r32(g + 0x98)); put(0xA4, r32(g + 0x9C));
        GO(at + 0x28);
    }
    }
    DONE;
}

/* It faces the owner by the last of the walk: how far round it must turn, held at 0x200 of a stretch, becomes its turn
 * to the owner's way; where that falls round the circle (in quarters of 0x400) says which way it faces its size and which
 * picture of its animation it steps to */
void follow_faces(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t g, given, turn, spin, theirs, own, round, picture, held;
    (void)at;
    g = r32(S_GAME);
    given = r32(TOP);
    turn = sar((r32(g + G_ANGLE) << 20) - (given << 20), 20);
    w32(OWN(1), turn);
    stack_moves(-1);
    if (0x200 < (int32_t)size_of(turn)) w32(OWN(1), (int32_t)turn >= 0 ? 0x200 : 0xFFFFFE00u);
    spin = sar(0x80 * r32(OWN(1)), 8);
    own = get(O_FROM);
    theirs = r32(own + O_TURN + 4);
    round = (theirs + (0u - (r32(g + G_ANGLE) + 0x800)) + spin) & 0xFFF;
    w32(OWN(1), spin);
    put(O_TURN, r32(own + O_TURN + 8));
    w32(OWN(0), round);
    if ((int32_t)round < 0x401) {
        put(0x118, 5);
        put(O_SIZE, size_of(get(O_SIZE)));
    } else if ((int32_t)round < 0x801) {
        const uint32_t s = size_of(get(O_SIZE));
        put(0x118, 5);
        w32(OWN(0), 0x800 - round);
        put(O_SIZE, 0u - s);
    } else if ((int32_t)round < 0xC01) {
        const uint32_t s = size_of(get(O_SIZE));
        w32(OWN(0), round - 0x800);
        put(O_SIZE, s);
        put(0x118, 0xFFFFFFFBu);
    } else {
        const uint32_t s = size_of(get(O_SIZE));
        w32(OWN(0), 0x1000 - round);
        put(O_SIZE, 0u - s);
        put(0x118, 0xFFFFFFFBu);
    }
    picture = get(0x114);
    held = sar(r32(OWN(0)), 7);
    put(0x118, get(0x118) + picture);
    put(O_STEP_OF, held);
    if (7 < (int32_t)held) put(O_STEP_OF, 7);
    w32(R[S6], 0x700 - (get(O_STEP_OF) << 8));
    stack_moves(1);
    GO(0x2954);
}
