/* The scripts of the boxes that stand in every level, alone or in piles, to be broken (docs/11, "The code of the level
 * files"): how one is made, by what the level's file asks of it; what it does at each picture, falling, standing on
 * another, holding the hero up; and how it is shown when several of them take turns. Written by hand from piece 9960B547BA8BF882. */
#include "disc.h"
#include "stretch.h"

enum {
    C_KIND = 0xB4,      /* which part of the script it follows: the numbers below */
    C_WAS_AT = 0x130,   /* its height at the last picture */
    C_LIFTS = 0x13C, C_BY_HOW = 0x50, /* two of the speeds it was made with, kept */
    C_EACH = 0x14C, C_WITH = 0x150,   /* a part of the script to run at each picture, and a number for it */
    C_ASKED = 0x10C,    /* what the level's file asks for, a bit each */
    C_SHOWS = 0x104,    /* what is inside, by 256 */
    C_PLACE = 0x164,    /* where it was put: the height, and 0x168 */
};
enum { K_CHANGING_1 = 0x220008, K_CHANGING_2 = 0x220009, K_SETTLED = 0x22000A };
enum { SHOWS_1 = 0x6100, SHOWS_0 = 0x6400, SHOWS_2 = 0x6500, SHOWS_3 = 0x6600 }; /* what is inside, of those that change */
enum { NOT_THERE = 0x2B4, HERO_HEIGHT = 0x1D8 }; /* of the game's record */

static inline uint32_t parent_flags(uint32_t o) { return r32(get(0x54) + O_STATE); }
static inline void which_picture(uint32_t o, uint32_t group) { put(0xE4, group); put(O_STEP_OF, 0); }
static inline void with(uint32_t o, uint32_t bits) { put(O_DOES, get(O_DOES) | bits); }
static inline void without(uint32_t o, uint32_t bits) { put(O_DOES, get(O_DOES) & ~bits); }
static inline uint32_t top(void) { return r32(TOP); }

/* One of a cloud of them, each at its own height and moment, about the hero; it turns as it goes by */
void crate_of_a_cloud(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w;
    switch (at) {
    case 0x000:
        v = (sar(get(0x150), 8) + sar(get(0x168), 8) + game(0x13C)) << 6;
        if (((get(0x150) << 2) + get(0x168)) & 0x2000) v = 0u - v; /* every other one, the other way */
        w32(OWN(0), v); stack_moves(1);
        GO(0x080);
    case 0x08C:
        v = r32(OWN(1)); w = r32(OWN(2));
        put(O_AT, get(0x150) + (v << 1)); put(O_AT + 8, get(0x168) + (w << 1)); put(O_AT + 4, get(0x164) - (v << 2));
        put(O_TURN, sar(w, 5));
        stack_moves(-1); /* two for its own variables, and those and the first one gone */
        DONE;
    case 0x2C4: GO(0x2CC);
    case 0x2D4: v = pop(); put(0x16C, v); put(O_FLOOR, v - 0xA000); put(O_AT + 4, v - 0xA000); GO(0x300);
    case 0x30C: push((get(O_SINCE) + (uint32_t)((int32_t)(get(O_AT) + get(O_AT + 8)) / 2000)) << 6); GO(0x34C);
    case 0x354:
        stack_moves(1);
        w = r32(OWN(0)); v = game(HERO_HEIGHT) - (0xA000 + (w << 2));
        put(O_AT + 4, v);
        if ((int32_t)v < geti(O_FLOOR)) { push2(0, 0x800); GO(0x3BC); }
        push2(sar(w, 5), 0x800); GO(0x404);
    case 0x3C4: put(O_AT + 4, get(O_FLOOR)); __attribute__((fallthrough));
    case 0x40C: v = pop(); put(O_TURN, v); stack_moves(-1); DONE;
    }
}

/* Its switches: a number of the script's, put on or taken off, by something its owner says */
void crate_switches(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, whose;
    switch (at) {
    case 0x114: v = parent_flags(o) & 0x02000000; if (v) without(o, get(C_WITH)); else with(o, get(C_WITH)); DONE;
    case 0x178:
        whose = parent_flags(o);
        if (whose & 0x80010) without(o, get(C_WITH)); else with(o, get(C_WITH));
        v = game(0);
        if ((v != 0x1C00 && v != 0xE00) || !get(O_CARRIED)) DONE;
        push(get(C_KIND) == 0x220000 && !(get(O_STATE) & 2));
        GO(0x260);
    case 0x268: DONE;
    }
}

/* Each picture. It has landed: it stands still, and sounds if it fell from high enough. Somebody is on it: he goes up with it. */
void crate_each_picture(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, who;
    switch (at) {
    case 0x430:
        if ((get(O_IS) & 1) && geti(O_SPEED + 4) < 0 && get(O_AT + 4) == get(O_FLOOR)) {
            without(o, get(C_LIFTS) ? 0x08000060 : 0x60);
            put(O_SPEED + 4, 0); put(O_TURN, 0);
            if (get(O_FALL)) GO(0x4E4);
        }
        __attribute__((fallthrough));
    case 0x550:
        if ((get(O_DOES) & 0x20) && !(get(C_ASKED) & 0x10000)) put(O_TURN, get(O_TURN) - get(O_ALONG)); /* falling, it turns */
        if (!get(O_CARRIED)) goto nobody;
        if ((get(O_IS) & 0x80000) && (parent_flags(o) & 0x2000)) {
            v = get(C_KIND);
            if (v == 0x220004) GO(0x62C);
            if (v != 0x22001C) GO(0x644);
        }
        __attribute__((fallthrough));
    case 0x634: case 0x64C:
        v = get(O_AT + 4); who = get(O_CARRIED);
        if (((int32_t)(v - get(C_WAS_AT)) > 0 || geti(O_SPEED + 4) > 0) /* it goes up */
            && (int32_t)size_of(get(O_AT) - r32(who + O_AT)) <= 0xC800 && (int32_t)size_of(get(O_AT + 8) - r32(who + O_AT + 8)) <= 0xC800 && (int32_t)v < i32(who + O_AT + 4)) {
            v += in_a_picture(get(O_SPEED + 4)) + 0x19000; /* its top, where it will be */
            w32(OWN(0), v);
            if (i32(who + O_AT + 4) < (int32_t)v) w32(who + O_AT + 4, v);
            stack_moves(0);
        }
        without(o, 0x100);
        if (get(C_ASKED) & 1) GO(0x794);
        __attribute__((fallthrough));
    case 0x79C:
nobody:
        if (!(get(O_IS) & 0x20)) GO(0x7BC);
        __attribute__((fallthrough));
    case 0x7C4: put(C_WAS_AT, get(O_AT + 4)); DONE;
    case 0x4EC: w32(TOP, sar((0xE66 + top()) * 0x3A, 8)); GO(0x514);
    case 0x524: push(get(O_FALL)); put(0x5C, get(C_LIFTS)); GO(0x548);
    }
}

/* Those that change what they hold, from one thing to the next, until time is up for them: then they settle for the last */
void crate_that_changes(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, since, before;
    switch (at) {
    case 0x928:
        v = get(C_SHOWS); w32(OWN(0), v); stack_moves(1);
        if (v == SHOWS_1) GO(0x970);
        if (v == SHOWS_3) GO(0xA7C);
        goto drop_one;
    case 0x978: stack_moves(1); GO(0x98C);
    case 0x998:
        since = r32(OWN(1)); before = pop(); v = pop();
#ifdef R64_EUR
        before += 0x300; v |= get(C_ASKED) & 0x02000000;
#endif
        if (v || (since && (int32_t)before >= (int32_t)since)) {
            if (get(C_KIND) == K_CHANGING_1) { put(C_KIND, K_SETTLED); GO(0xA08); }
            goto settled_1;
        }
        stack_moves(-1);
        goto drop_one;
    case 0xA10: which_picture(o, 2);
settled_1:
        put(C_SHOWS, game(NOT_THERE) ? 0 : SHOWS_2);
        stack_moves(-1);
        goto drop_one;
    case 0xA84: w32(OWN(2), 0); stack_moves(2); push(0x400); GO(0xAB0);
    case 0xAB8:
        since = r32(OWN(1));
        w32(OWN(2), get(0xD8));
        v = since && (int32_t)game(0x248) < (int32_t)since && !game(NOT_THERE);
        if (!v) {
            /* Sixteen levels where it settles for another reason. The compiler of the scripts ran out of registers here: it put the
             * answer for the first of them (0x1C00) in the stack and took back the word before, which is whatever the script left. */
            uint32_t s = R[S6], level = game(0) >> 8;
            const uint32_t others = 1u << 0x0E | 1u << 0x11 | 1u << 0x0A | 1u << 0x14 | 1u << 0x15 | 1u << 0x05 | 1u << 0x1F | 1u << 0x17 | 1u << 0x13 | 1u << 0x0D | 1u << 0x19;
            const uint32_t far = 1u << 0x05 | 1u << 0x00 | 1u << 0x07 | 1u << 0x01; /* 0x25, 0x20, 0x27, 0x21 */
            int one = !(game(0) & 0xFF) && (level < 0x20 ? others >> level & 1 : level < 0x40 && (far >> (level - 0x20) & 1));
            w32(s + 4, game(0) == 0x1C00);
            v = (one || r32(s)) && (parent_flags(o) & 0x02000000) && i32(OWN(2)) >= 0x200;
#ifdef R64_EUR
            v = v || ((get(C_ASKED) & 0x02000000) && !game(NOT_THERE));
#endif
        }
        put(O_WAIT, v);
        if (!v) goto drop_three;
        if (get(C_KIND) == K_CHANGING_2) { put(C_KIND, K_SETTLED); GO(0xD34); }
        goto settled_2;
    case 0xD3C: which_picture(o, 2);
settled_2:
        put(C_SHOWS, game(NOT_THERE) ? 0 : SHOWS_2);
drop_three:
        stack_moves(-2);
drop_one:
        stack_moves(-1);
        DONE;
    }
}

/* How one of those begins, by the part of the script it is in: its pictures and what it holds; and if the level says that the
 * things in them were taken already, what is shown instead */
void crate_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w;
    switch (at) {
    case 0xDA4:
        if (r32(ARG(2)) & 0x400000) { w = get(O_FROM); v = r32(w + O_PATH); put(0xF8, r32(w + 0xF8)); put(O_PATH, v); }
        v = get(C_KIND);
        GO(v == 0x220002 ? 0xDFC : v == K_SETTLED ? 0xE44 : v == K_CHANGING_2 ? 0xF30 : v == K_CHANGING_1 ? 0xF78 : 0xFA8);
    case 0xE04: which_picture(o, 0); put(0xD8, SHOWS_0); break;
    case 0xE4C: which_picture(o, 2); GO(0xE64);
    case 0xE6C: stack_moves(1); GO(0xE80);
    case 0xE88: w32(TOP, !top()); GO(0xEA0);
    case 0xEA8:
        w = pop(); v = pop();
        put(0xD8, v && r32(OWN(0)) && (int32_t)w < i32(OWN(0)) ? SHOWS_1 : SHOWS_2);
        stack_moves(-1);
        break;
    case 0xF38: which_picture(o, 3); put(0xD8, SHOWS_3); break;
    case 0xF80: which_picture(o, 1); put(0xD8, SHOWS_1); break;
    case 0xFB0: which_picture(o, 0); put(0xD8, SHOWS_0); break;
    case 0x1004:
        stack_moves(2);
        v = get(0xD8);
        if (!r32(ARG(3))) w32(OWN(0), v);
        if ((int32_t)v <= SHOWS_1 || v == SHOWS_0 || v == SHOWS_2) { w32(ARG(3), 0); put(0xD8, 0); GO(0x1070); }
        goto instead;
    case 0x1078: which_picture(o, 0);
instead:
        v = r32(OWN(1));
        if (v) { w = r32(ARG(2)) | 4; w32(ARG(3), v); w32(ARG(2), w); }
        v = r32(ARG(3)); w32(OWN(2), v); stack_moves(1);
        if (v == 0x6F00) GO(0x10E4);
        if (v == 0x7000) GO(0x111C);
        if (v == 0x7100) GO(0x1154);
        if (v == SHOWS_3) GO(0x118C);
        goto dropped;
    case 0x10EC: which_picture(o, 4); goto dropped;
    case 0x1124: which_picture(o, 5); goto dropped;
    case 0x115C: which_picture(o, 6); goto dropped;
    case 0x1194: which_picture(o, 3); put(C_KIND, K_CHANGING_2);
dropped:
        stack_moves(-3);
        goto made;
    case 0x11EC: case 0x11FC: GO(0x11F4);
    }
    if (game(NOT_THERE)) { w32(OWN(0), r32(ARG(3))); GO(0xFFC); }
made:
    push(get(0xD8)); GO(0x11E0);
}

/* One is made: what the level's file asks for, bit after bit */
void crate_made(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w;
    switch (at) {
    case 0x13CC:
        put(C_EACH, 0);
        v = get(0x188); put(C_SHOWS, v ? v : r32(ARG(1)));
        v = get(0x18C); w = get(0x190);
        put(C_ASKED, v); put(0x144, w);
        if (!(v & 0x04000000)) put(0x148, w);
        put(O_DOES, v & 0x4000 ? 0x04104014 : 0x04114014);
        GO(0x1454);
    case 0x1460:
        if (!get(0x118)) put(0x118, 0x20);
        put(0x128, 0u - 0x2800);
        v = game(0);
        if (v == 0x1C00 || v == 0xE00) {
            v = get(C_KIND) - 0x220000;
            if (v >= 32 || !(1u << v & (1u << 0x05 | 1u << 0x07 | 1u << 0x18 | 1u << 0x17 | 1u << 0x1B | 1u << 0x19 | 1u << 0x1C))) {
                put(C_WITH, get(O_DOES) & 0x08030000); GO(0x1568);
            }
        }
        goto asked;
    case 0x1570: put(C_EACH, pop());
asked:
        v = get(C_ASKED);
        if (!v) goto speed;
        if (v & 0x1000) GO(0x15A8);
        goto colour;
    case 0x15B0: put(O_STEP_OF, 0);
colour:
        v = get(C_ASKED);
        if (v & 0x800000) with(o, 0x40000000);
        push(v & 1);
        GO(0x15FC);
    case 0x1604:
        w = pop(); v = pop();
        if (v && !w) with(o, 0x100);
        if (get(C_ASKED) & 0x800) { put(0x150, get(O_AT)); put(0x164, get(O_AT + 4)); put(0x168, get(O_AT + 8)); GO(0x1678); }
        goto turning;
    case 0x1680: put(C_EACH, pop());
turning:
        if (get(C_ASKED) & 8) { put(0x164, get(O_AT + 4)); GO(0x16B8); }
        goto switched;
    case 0x16C0: put(O_TURN + 8, pop()); GO(0x16DC);
    case 0x16E4: put(O_TURN, pop()); put(O_KIND, (get(O_KIND) & 0xFFFF00FF) | 0xA00);
switched:
        if (get(C_ASKED) & 0x01000000) { put(C_WITH, get(O_DOES) & 0x08030000); GO(0x1744); }
        goto path;
    case 0x174C: put(C_EACH, pop());
path:
        if (get(C_ASKED) & 0x400000) { w = get(O_FROM); v = r32(w + O_PATH); put(0xF8, r32(w + 0xF8)); put(O_PATH, v); GO(0x1794); }
        goto large;
    case 0x179C: put(C_EACH, pop()); put(C_WITH, get(O_FROM));
large:
        if (get(C_ASKED) & 0x20000) {
            if (!(game(0x1DC) & 0x01000000)) GO(0x1830);
            put(O_SIZE + 8, 0x1999); put(O_SIZE + 4, 0x1999); put(O_SIZE, 0x1999); /* 1.6 times as large */
            GO(0x1800);
        }
        goto touched;
    case 0x180C: case 0x1838: put(C_EACH, pop());
touched:
        if (get(C_ASKED) & 0x10000) {
            if (game(0x78) & 0x800) GO(0x1884);
            put(O_KIND, (get(O_KIND) & 0xFFFF00FF) | 0xE00);
        }
        __attribute__((fallthrough));
    case 0x188C:
speed:
        put(C_BY_HOW, 0); put(C_LIFTS, 0);
        v = get(O_AT + 4); put(C_WAS_AT, v); put(O_FLOOR, v);
        GO(0x18DC);
    case 0x18E4: v = pop() + 5; put(0x140, 0); put(O_ALONG, v); if (get(O_PATH)) GO(0x1918); __attribute__((fallthrough));
    case 0x1920:
        v = get(O_SPEED); w = get(O_SPEED + 4);
        w32(OWN(0), v); w32(OWN(1), w); stack_moves(2);
        if (!(get(C_ASKED) & 0x80080)) { put(O_SPEED, 0); put(O_SPEED + 4, 0); GO(0x1970); }
        goto ready;
    case 0x1978: put(C_LIFTS, r32(OWN(0))); put(C_BY_HOW, r32(OWN(1)));
ready:
        v = get(C_ASKED);
        if (!(get(C_BY_HOW) | (v & 0x8000))) with(o, 0x20000);
        if (!(get(C_LIFTS) | (v & 0x2000))) with(o, 0x08000000);
        put(O_IS, get(O_IS) | 0x80000);
        stack_moves(-2);
        if (v & 0x1002) GO(0x1A18);
        DONE;
    case 0x1A20: if (pop()) GO(0x1A3C); GO(0x1A54);
    case 0x1A44: case 0x1A5C: DONE;
    }
}
