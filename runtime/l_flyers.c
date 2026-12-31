/* The scripts of what flies about the hero, turns to him and shoots, and falls when it is hit, and of what rides on it (docs/11,
 * "The code of the level files"): one kind stays where it is, one flies along a path, and one along two, the second again and
 * again. Written by hand from piece 6429C6A8278D5007. */
#include "disc.h"
#include "stretch.h"

enum {
    F_TO = 0x9C,        /* the point it flies to: x, height (or the way it wants to turn), z */
    F_SHOT = 0xE0,      /* when it shot last; when it falls, how high it was a picture ago is at 0xE4 */
    F_ROLLS = 0x138,    /* how fast it leans to a side; how much is O_PITCH */
    F_DOWN = 0x13C,     /* it was hit: 1, it goes up; 2, it falls; 3, it is on the ground */
    F_SIDE = 0x140,     /* the side it was sent to last */
    F_PART = 0x144,     /* a part of the script, for turning to a side; the next, for the other */
    F_ALONG = 0x148, F_BY = 0x14C, F_PACE = 0x150, /* how far along its path; how much a second; and how much it wants to */
    F_HEARD = 0x154,    /* its sound is on */
    F_PAUSE = 0x15C, F_ROUNDS = 0x160,
    F_FIRST = 0x164,    /* how long the first of two paths is; and at 0x168, the second */
    F_UNTIL = 0x16C,    /* where it stops coming back; GONE when it has */
    F_FAR = 0x170,      /* how far from the hero */
    F_MORE = 0x174, F_HIGH = 0x178, F_LAST = 0x17C,
    HIM = 0x54,
    TOO_FAR = 0xABE000, GONE = 0x1869F00,
    LOOKS_FROM = 0x94,  /* of the game's record: where the picture is taken from, x, height, z; and its turn at 0xA4 */
};

/* How it sounds and how it is drawn, by how far it is. Three scripts have the same code, one behind another */
static void by_distance(uint32_t o, uint32_t at, uint32_t base)
{
    const int32_t far = geti(F_FAR);
    switch (at) {
    case 0x068: push(0x100); GO(0x080);
    case 0x088: push(0x200); GO(0x0A0);
    case 0x0A8: push(0x300); GO(0x0C0);
    case 0x0C8: GO(get(F_DOWN) == 2 ? 0x0E8 : 0x100);
    case 0x148: GO(0x150);
    case 0x194: if (get(F_HEARD)) { push(0); put(F_HEARD, 0); GO(0x1C4); } __attribute__((fallthrough));
    case 0x1CC: put(O_ANIM, 0); GO(0x1DC);
    }
    if (far < 0x320000) {
        if (get(F_HEARD)) GO(get(F_DOWN) == 2 ? 0x0E8 : 0x100);
        push(0); put(F_HEARD, 1); GO(0x060);
    }
    if (far < TOO_FAR) {
        if (!get(F_HEARD)) GO(0x150);
        push(0); put(F_HEARD, 0); GO(0x140);
    }
    if (get(F_UNTIL) == GONE) GO(0x188);
    if (get(F_HEARD)) { push(0); put(F_HEARD, 0); GO(0x1C4); }
    put(O_ANIM, 0); GO(0x1DC);
}
void flyer_by_distance(uint32_t at, uint32_t base) { IN_A_SCRIPT; by_distance(o, at, base); }
void flyer_by_distance_2(uint32_t at, uint32_t base) { IN_A_SCRIPT; by_distance(o, at - 0x428, base + 0x428); }
void flyer_by_distance_3(uint32_t at, uint32_t base) { IN_A_SCRIPT; by_distance(o, at - 0x10D8, base + 0x10D8); }

/* Is the hero in reach? How far he is, is on the stack. If he is, the script is asked whether it looks at him */
static int in_reach(uint32_t o)
{
    int is = (int32_t)pop() < 0x2D000;
    if (is) {
        const int32_t his = i32(get(HIM) + O_AT + 4), mine = geti(O_AT + 4);
        is = his < mine + 0x32000 && mine - 0x32000 < his;
    }
    put(O_WAIT, is);
    if (is) push2(0x2D000, 0x80);
    return is;
}
/* He is seen, and it has not shot for a second. He runs: it shoots. Or else it only waits again */
enum { NOT_YET_, SHOOTS, WAITS };
static int shoots(uint32_t o)
{
    if (!get(O_WAIT) || (int32_t)(get(O_SINCE) - get(F_SHOT)) < PAL(30, 25)) return NOT_YET_;
    return i32(get(HIM) + O_PACE) > 0x32000 ? SHOOTS : WAITS;
}

/* The one that stays where it is */
void flyer_stands(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x1F8: GO(0x200);
    case 0x208:
        put(F_FAR, pop());
        if (r32(get(HIM) + O_STATE) & 0x2000) put(F_SHOT, get(O_SINCE));
        else if ((int32_t)(get(O_SINCE) - get(F_SHOT)) >= geti(F_PAUSE)) GO(get(F_MORE) ? 0x288 : 0x2A0);
        __attribute__((fallthrough));
    case 0x290: case 0x2A8: GO(0x2B8);
    case 0x2C0: if (!pop()) GO(0x2DC); __attribute__((fallthrough));
    case 0x2E8: GO(0x2F0);
    case 0x2F8: if (in_reach(o)) GO(0x38C); DONE;
    case 0x394: switch (shoots(o)) { case SHOOTS: GO(0x400); case WAITS: break; default: DONE; } __attribute__((fallthrough));
    case 0x40C: put(F_SHOT, get(O_SINCE)); DONE;
    }
}

/* Towards the hero, and where he is to its side, as its turn's sine and cosine, just worked out, say. If he is in front of it, not
 * too far and not too much to a side, it goes to the other side: true, and the part of the script that does it is on the stack. own:
 * the three words of the stack it has: cosine, sine, and one for sums */
static int turns_away(uint32_t o, uint32_t own)
{
    const uint32_t x = sar(r32(get(HIM) + O_AT) - get(O_AT), 8), z = sar(r32(get(HIM) + O_AT + 8) - get(O_AT + 8), 8);
    const uint32_t cosine = r32(own), sine = r32(own + 4);
    uint32_t v = sar(z * sine + x * cosine, 4), side;
    w32(own + 8, v);
    if ((int32_t)size_of(v) > 0x1F4000) return 0;
    v = sar(z * cosine - x * sine, 4);
    w32(own + 8, v);
    if ((int32_t)size_of(v) > 0xC8000) return 0;
    side = (int32_t)v < 0;
    if (!get(F_SIDE) == !side) return 0;
    push2(get(F_PART) + 1 + side, get(0x50) && get(F_UNTIL) != GONE);
    put(F_SIDE, side);
    return 1;
}
static inline void own_for_turning(uint32_t o, uint32_t own) { w32(own, 0); w32(own + 4, 0); stack_moves(3); w32(own + 8, 0u - get(O_TURN + 4)); }

/* Turned a little to the side it leans to, more and more; the lean swings about the middle, and is damped there */
static void leans(uint32_t o)
{
    uint32_t a = get(O_PITCH), by = get(F_ROLLS), was;
    if (a | by) {
        w32(OWN(0), a);
        stack_moves(1);
        was = a;
        by += (int32_t)was >= 0 ? 0u - PAL(4, 6) : PAL(4, 6);
        a += by;
        if ((int32_t)was >= 0 ? (int32_t)a <= 0 : (int32_t)a >= 0) {
            by -= sar(by, 2);
            if ((int32_t)size_of(by) < PAL(2, 3)) by = a = 0;
        }
        put(F_ROLLS, by); put(O_PITCH, a);
        stack_moves(-1);
    }
    put(O_TURN, get(O_HEADING) + a);
}
/* The eight numbers with which the script makes what flies off it on the ground */
static inline void eight(uint32_t first)
{
    const uint32_t s = R[S6];
    w32(s, first); w32(s + 4, 0); w32(s + 8, 0x3E800); w32(s + 12, 0); w32(s + 16, 0x2000); w32(s + 20, 0); w32(s + 24, 24); w32(s + 28, 2);
    stack_moves(8);
}
/* The end of a picture for the two that fly: hit when it is high, it goes up, falls, and is on the ground, where it rights itself.
 * Both have the same code; at: 0 to begin. looped: the one with two paths */
static void hit_or_not(uint32_t o, uint32_t at, uint32_t base, int looped)
{
    uint32_t v, high;
    switch (at) {
    case 0:
        if (geti(O_AT + 4) > 0x2800 && !get(F_DOWN)) put(F_DOWN, 1);
        v = get(F_DOWN); high = get(O_AT + 4);
        if (!v) break;
        if (v != 1) goto falls;
        if ((int32_t)high < 0x3E800) { push2(0u - 0x155, 0x800); GO(0xD00); }
        put(F_HIGH, high); put(F_DOWN, 2); put(O_SPEED + 4, high - get(0xE4));
        GO(0xD4C);
    case 0xD08: put(O_HEADING, pop()); put(0xE4, get(O_AT + 4)); __attribute__((fallthrough));
    case 0xD54:
falls:
        if (get(F_DOWN) != 2) goto on_the_ground;
        v = get(O_SPEED + 4) - PAL(0x71C, 0xA3D); high = get(F_HIGH) + v;
        put(O_SPEED + 4, v); put(F_HIGH, high);
        if ((int32_t)high <= 0) { put(F_DOWN, 3); GO(0xDC8); }
        put(O_AT + 4, high); put(O_HEADING, get(O_HEADING) + PAL(0x10, 0x13));
        goto on_the_ground;
    case 0xDD4: eight(0x200); GO(0xE28);
    case 0xE30: eight(0x300); GO(0xE84);
    case 0xE8C: put(F_ROLLS, get(F_ROLLS) - PAL(0x2D, 0x36));
on_the_ground:
        if (get(F_DOWN) != 3) break;
        push2(0, 0x2000); GO(0xED8);
    case 0xEE0:
        v = pop();
        put(O_HEADING, v);
        v = v ? v : geti(O_AT + 4) > 0;
        put(O_WAIT, v);
        if (!v) { put(F_DOWN, 0); GO(0xF58); }
        put(O_AT + 4, 0); put(O_HEADING, 0);
        break;
    case 0xF60: break;
    }
    if (looped && geti(F_ALONG) >= geti(F_LAST)) { R[S5] = base - 0xEDC + 0x1E68; return; }
    leans(o);
    DONE;
}
enum { LATER = 0xEDC }; /* where the second's is */

/* A place on its path a little farther on than where it is, but still on it */
static inline void a_place_ahead(uint32_t o, uint32_t ahead, uint32_t length)
{
    const uint32_t v = get(F_ALONG) + ahead;
    w32(OWN(0), (int32_t)v >= (int32_t)length ? length - 1 : v);
}
static inline void way_to_it(uint32_t o) { push2(get(F_TO) - get(O_AT), get(F_TO + 8) - get(O_AT + 8)); }

/* The one that flies along its path, round and round */
void flyer_on_a_path(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x620: GO(0x628);
    case 0x630: put(F_FAR, pop()); push2(get(F_PACE), 0x280); GO(0x658);
    case 0x660:
        v = pop(); put(F_BY, v);
        v = in_a_picture(v) + get(F_ALONG); put(F_ALONG, v);
        if ((int32_t)v >= geti(O_PATH + 8)) { put(F_ROUNDS, get(F_ROUNDS) + get(O_PATH + 8) - v); GO(0x6C4); }
        __attribute__((fallthrough));
    case 0x6CC: w32(OWN(1), 0); stack_moves(2); a_place_ahead(o, sar(get(F_BY) * 0x180, 8), get(O_PATH + 8)); GO(0x738);
    case 0x744: way_to_it(o); GO(0x77C);
    case 0x784: put(0x158, pop()); a_place_ahead(o, get(F_BY), get(O_PATH + 8)); GO(0x7D0);
    case 0x7D8: way_to_it(o); GO(0x810);
    case 0x818: w32(OWN(1), r32(TOP)); push(0x1000); GO(0x83C);
    case 0x844:
        put(O_TURN + 4, r32(TOP)); stack_moves(-3);
        if (geti(F_FAR) > TOO_FAR) goto the_end;
        if (geti(F_FAR) <= 0x4B000) GO(0x894);
        goto turning;
    case 0x89C: if (in_reach(o)) GO(0x930); goto turning;
    case 0x938: switch (shoots(o)) { case SHOOTS: GO(0x9A4); case WAITS: break; default: goto turning; } __attribute__((fallthrough));
    case 0x9B0: put(F_SHOT, get(O_SINCE)); w32(OWN(0), 0); stack_moves(1); GO(0x9D4); /* its lean gets a push, by chance */
    case 0x9DC: w32(OWN(0), pop() + PAL(15, 18)); GO(0x9FC);
    case 0xA04:
        if (pop()) w32(OWN(0), 0u - r32(OWN(0)));
        put(F_ROLLS, get(F_ROLLS) + r32(OWN(0)));
        stack_moves(-1);
turning:
        own_for_turning(o, OWN(0)); GO(0xA88);
    case 0xA94: if (turns_away(o, OWN(0))) GO(get(F_SIDE) ? 0xC5C : 0xBE0); __attribute__((fallthrough));
    case 0xBE8: case 0xC64: stack_moves(-3);
the_end:
        at = 0; __attribute__((fallthrough));
    default: hit_or_not(o, at, base, 0);
    }
}

/* The one with two paths */
void flyer_on_two_paths(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w;
    switch (at) {
    case 0x12D0: push2(get(F_PACE), 0x280); GO(0x12F0);
    case 0x12F8: v = pop(); put(F_BY, v); w32(OWN(0), 0); w32(OWN(1), 0); stack_moves(2); GO(0x1324);
    case 0x132C:
        put(F_FAR, pop());
        v = in_a_picture(get(F_BY)) + get(F_ALONG); put(F_ALONG, v);
        if ((int32_t)v >= geti(F_UNTIL)) { put(F_UNTIL, GONE); GO(0x138C); }
        __attribute__((fallthrough));
    case 0x1394: /* for now the first path is its path; its own is kept in the stack */
        if (geti(F_ALONG) >= geti(F_FIRST)) put(F_ALONG, get(F_ALONG) - get(F_FIRST));
        w32(OWN(2), get(O_PATH + 8)); w32(OWN(3), get(O_PATH)); stack_moves(2);
        put(O_PATH + 8, get(F_FIRST)); put(O_PATH, get(F_FIRST + 4));
        GO(0x13E8);
    case 0x13F0: if (geti(F_FAR) > TOO_FAR) goto its_own_path; own_for_turning(o, OWN(4)); GO(0x144C);
    case 0x1458: if (turns_away(o, OWN(4))) GO(get(F_SIDE) ? 0x1620 : 0x15A4); __attribute__((fallthrough));
    case 0x15AC: case 0x1628:
        stack_moves(-3);
        if (geti(F_FAR) < 0x7D000) goto ahead;
        put(F_TO, game(LOOKS_FROM)); put(F_TO + 8, game(LOOKS_FROM + 8)); /* far: to where the picture is taken from */
        GO(0x167C);
    case 0x1684:
        v = pop() + 0x800; put(F_TO + 4, v);
        w = sar((game(0xA4) + 0x800 - v) << 20, 20); /* angles, of 4,096 parts */
        if ((int32_t)size_of(w) > 0x271) put(F_FAR, TOO_FAR + 1); /* it is not seen */
ahead:
        if (geti(F_FAR) > 0x1F4000) goto far;
        a_place_ahead(o, sar(get(F_BY) * 0x180, 8), get(F_FIRST)); GO(0x175C);
    case 0x1764: way_to_it(o); GO(0x179C);
    case 0x17A4: put(0x158, pop()); if (geti(F_FAR) <= 0x4B000) GO(0x17DC); goto heard;
    case 0x17E4: if (in_reach(o)) GO(0x1878); goto heard;
    case 0x1880: switch (shoots(o)) { case SHOOTS: GO(0x18EC); case WAITS: break; default: goto heard; } __attribute__((fallthrough));
    case 0x18F8: put(F_SHOT, get(O_SINCE)); w32(OWN(4), 0); stack_moves(1); GO(0x191C);
    case 0x1924: w32(OWN(4), pop() + PAL(15, 18)); GO(0x1944);
    case 0x194C:
        if (pop()) w32(OWN(4), 0u - r32(OWN(4)));
        put(F_ROLLS, get(F_ROLLS) + r32(OWN(4)));
        stack_moves(-1);
heard:
        put(O_WAIT, get(O_FALL)); GO(get(O_FALL) ? 0x19B0 : 0x19FC); /* here O_FALL is the voice that says something */
    case 0x19B8: v = get(O_WAIT) != 0xFFFFFFFFu; put(O_WAIT, v); if (!v) GO(0x19FC); goto says;
    case 0x1A1C: put(O_FALL, get(0x12C));
says:
        w32(OWN(1), 0x100);
far:
        a_place_ahead(o, get(F_BY), get(O_PATH + 8)); GO(0x1A6C);
    case 0x1A74: way_to_it(o); GO(0x1AAC);
    case 0x1AB4: put(F_TO + 4, r32(TOP)); push(0x1000); GO(0x1AD8);
    case 0x1AE0: v = pop(); put(O_TURN + 8, v); put(O_TURN + 4, v);
its_own_path:
        v = pop(); w = pop(); put(O_PATH, v); put(O_PATH + 8, w);
        if (!r32(OWN(1)) && get(O_FALL)) GO(0x1B38); /* far away: it is silent */
        goto end_of_two;
    case 0x1B44: put(O_FALL, 0);
end_of_two:
        stack_moves(-2);
        hit_or_not(o, 0, base + LATER, 1);
        return;
    case 0x1E70: leans(o); DONE;
    default: hit_or_not(o, at - LATER, base + LATER, 1);
    }
}

/* What rides on it, or a part of it: drawn as the way it is seen from says, one of sixteen pictures for half a turn, mirrored for
 * the other. Its first argument: which part */
void flyer_seen_from(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w;
    const uint32_t part = r32(ARG(1));
    switch (at) {
    case 0x1FB0:
        v = pop(); put(F_FAR, v);
        if ((int32_t)v < TOO_FAR) GO(0x1FDC);
        put(O_ANIM, 0); GO(0x1FFC);
    case 0x1F9C: case 0x1FE4: case 0x2004: GO(0x1FA8);
    case 0x2018: put(O_TURN, 0); put(O_TURN + 4, 0); put(O_TURN + 8, 0); GO(0x2038);
    case 0x2040:
        w32(OWN(0), game(0));
        if (part == 0x200 || part == 0x300) {
            put(O_SIZE + 8, 0xC00); put(O_SIZE + 4, 0xC00); put(O_SIZE, 0xC00);
            put(O_FLOOR, game(0) == 0x2000 ? 0x4D99 : 0x7F99);
        } else put(O_FLOOR, game(0) == 0x2000 ? 0x7F99 : 0xB199);
        put(F_MORE, r32(get(O_FROM) + 0x118));
        w32(OWN(0), 0); w32(OWN(1), 0); stack_moves(2);
        __attribute__((fallthrough));
    case 0x246C: put(F_DOWN, r32(get(0x50) + F_DOWN)); GO(0x2174);
    case 0x217C:
        if (!get(F_DOWN)) put(O_AT + 4, get(O_FLOOR));
        put(F_TO, game(LOOKS_FROM)); put(F_TO + 4, game(LOOKS_FROM + 4)); put(F_TO + 8, game(LOOKS_FROM + 8));
        GO(0x21C0);
    case 0x21C8:
        v = sar((game(0xA4) - pop()) << 20, 20);
        if ((int32_t)size_of(v) > 0x200) v = (int32_t)v >= 0 ? 0x200 : 0u - 0x200;
        w32(OWN(1), sar(v * 0x80, 8));
        if (part && part != 0x100) GO(0x2298);
        w32(OWN(0), r32(get(O_FROM) + O_TURN + 4));
        goto seen;
    case 0x22A0: v = pop(); w32(OWN(0), v); put(0x158, v);
seen:
        v = (r32(OWN(0)) - (game(0xA4) + 0x800) + r32(OWN(1))) & 0xFFF;
        w = size_of(get(O_SIZE));
        if ((int32_t)v <= 0x400) { put(0x118, 5); put(O_SIZE, w); }
        else if ((int32_t)v <= 0x800) { v = 0x800 - v; put(0x118, 5); put(O_SIZE, 0u - w); }
        else if ((int32_t)v <= 0xC00) { v -= 0x800; put(0x118, 0u - 5); put(O_SIZE, w); }
        else { v = 0x1000 - v; put(0x118, 0u - 5); put(O_SIZE, 0u - w); }
        w32(OWN(0), v);
        put(0x118, (part == 0x100 || part == 0x200 ? 0u - get(0x118) : get(0x118)) + get(F_MORE));
        v = sar(v, 6); if ((int32_t)v > 15) v = 15;
        put(O_STEP_OF, v); /* for a moment only the number: the script puts it by 256 */
        push(v << 8);
        GO(0x2464);
    }
}
