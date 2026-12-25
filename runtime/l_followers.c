/* Things that keep to a band of distance from the one that made them, turn to face it, and spend time in each band
 * (docs/11, "The code of the level files"). The piece is in one level file, and the script it belongs to comes in several
 * copies that share some of their stretches, so most of what is here is a body that is reached from more than one place;
 * the place it goes on at is counted from where the body began in the copy it is in. Written by hand from piece
 * 353A0D1527F76590. */
#include "stretch.h"

enum {
    F_OWNER = 0x54,
    F_REACHED = 0x110, F_REACHED_COUNT = 0x144, F_CLOSE = 0x114, F_CLOSE_COUNT = 0x140,
    F_DISTANCE = 0x14C, F_BAND = 0x158, F_WAITS = 0x154, F_WAITS_GIVEN = 0x12C,
    F_RANGE = 0x16C, F_LAP = 0x134, F_WAY = 0x70, F_WAY_NOW = 0x74, F_LEAN = 0x9C,
    G_X = 0x94, G_Z = 0x9C, G_ANGLE = 0xA4,
    IS_ASKED = 0x20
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
static uint32_t fourth_wait(uint32_t o, uint32_t d) /* 0x920 */
{
    if (!((int32_t)get(F_REACHED_COUNT) < 1) || (get(O_SINCE) & 7) != 4) return fifth_wait(o, d);
    eight_words(0x600);
    return d + 0x9A0;
}
static uint32_t third_wait(uint32_t o, uint32_t d) /* 0x89C */
{
    if (!((int32_t)get(F_CLOSE_COUNT) < 1) || (get(O_SINCE) & 7)) return fourth_wait(o, d);
    eight_words(0x500);
    return d + 0x914;
}
static uint32_t second_wait(uint32_t o, uint32_t d) /* 0x7C4 */
{
    const uint32_t by = get(F_REACHED);
    uint32_t left;
    if (!by) return third_wait(o, d);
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
    case 0x178: case 0xE94: w32(TOP, get(F_BAND)); GO(at + 0x18);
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
    case 0x760: case 0x838: w32(TOP, sar((r32(TOP) + 0x800) << 6, 8)); GO(at + 0x20);
    case 0x794: case 0x86C: {
        const uint32_t v = r32(TOP), s = R[S6];
        w32(s + 4, 0); w32(s, v); w32(s - 4, at == 0x794 ? 0x500 : 0x600);
        stack_moves(2);
        GO(at + 0x28);
    }
    case 0x7C4: CONTINUE(second_wait(o, 0));
    case 0x89C: CONTINUE(third_wait(o, 0));
    case 0x91C: CONTINUE(fourth_wait(o, at - 0x91C));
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
    case 0xAAC: case 0x10FC: {
        const uint32_t v = r32(TOP), turn = get(F_WAY);
        uint32_t side = sar(sar((get(O_HEADING) << 20) - (turn << 20), 20), 3), aside, sum, now, t0, step;
        put(F_LEAN, v); put(0xA0, side);
        stack_moves(-2);
        if (0x22 < (int32_t)size_of(side)) put(0xA0, (int32_t)side >= 0 ? 0x22 : 0xFFFFFFDEu);
        aside = get(0xA0);
        sum = turn + aside;
        t0 = get(F_WAY_NOW);
        step = t0 + sar(aside * 0x1E - t0, 5);
        now = get(O_TURN);
        t0 = sar((v << 20) - (now << 20), 20);
        t0 = sar(t0, 4);
        put(F_WAY, sum); put(F_WAY_NOW, step); put(F_LEAN, t0);
        if (0x16 < (int32_t)size_of(t0)) put(F_LEAN, (int32_t)t0 >= 0 ? 0x16 : 0xFFFFFFEAu);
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
