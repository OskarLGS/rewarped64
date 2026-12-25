/* The game itself (USA 8001166C; a0 the level it begins at): everything made ready, a level entered, and then round and
 * round, once a picture, until something asks to leave: the pause, the level asked for, the pages of the level, the
 * camera, the scenery, the objects, the texts, and the picture finished. In parts (parts.h), with a place at each of its
 * forty-odd calls, so it can go on for ever: nothing of it lives in C. Names are guesses.
 *
 * s0 and s2 come and go; s3 the game's variables, s4 the pictures' record (+8 the one shown, +0xC the one being made), s5
 * the record of how the scenery is drawn, s6 one, s7 the pad, fp the top half of an address. */
#include "parts.h"
#include "n_object.h"

enum {
    PAGES = 0x80061030, PICTURES = 0x80061A78, MADE = PICTURES + 0xC, SHOWN = PICTURES + 8, CAMERA = 0x80065C90, SCENE = 0x800676B0,
    LEVEL_NEXT = 0x80060AC0,  /* the level asked for; -1 none, -2 back to where another was left */
    CAME_BACK = 0x80060928, LEAVE = 0x800608E4, FINE_CLOCK = 0x8003AE8C, WHIRL = 0x800691FC,
    FIRST_SOUND = 0x80060A64, NO_ENTRY = 0x6396347F,
    MARKED = 0x80060A98,      /* what the two objects drawn apart are marked with, this picture */
    ORDERS = 0x20, FREE = 0x2090, TEXTS = 0x209C, /* in a picture: its order table (from +0x20), its room, its lines of text */
    KEPT_LIGHT = 0x1F800040,
    PAUSE = 4, PAUSE_STEP = 0x10, CLOCK_THEN = 0x1E0, SHOWN_THEN = 0x1E4, /* from gp */
    G_ON = GAME + 0x84, G_PAUSE_MENU = GAME + 0x90, G_RECORDED = GAME + 0x204
};
enum { SCENERY = 1, SKY_ONLY = 0x40000000, EFFECTS = 0x20000001 }; /* in G_ON */

/* Is the pause to begin or to end? The start button, or the menu that closed itself, or no controller; not while a
 * recorded game is played nor where the level does not let it: but one already begun may always end. */
static int pause_changes(void)
{
    uint32_t paused = r32(R[GP] + PAUSE);
    if (!(r32(PAD + 4 + 0x24) & 0x800) && !(paused == 1 && !r32(G_PAUSE_MENU)) && (paused || !mem_r8(PAD + 4))) return 0;
    if (!r32(G_RECORDED) && (!r32(GAME + 0x208) || r32(G_ON) & 0x800000) && r32(GAME + 0x188)) return 1;
    return paused != 0;
}

/* The worlds that the scenery is drawn from, eight words each, to the scratchpad: its place, its model
 * and where in the entry's lists it begins. A model that is not in memory yet has the address 0, and the original reads
 * the first bytes of the memory: said here with their other address, the only one that the console reaches in one go. */
static void worlds_listed(void)
{
    uint32_t square = r32(r32(CAMERA + 0xCC) + 0x10), n = r32(square), at = square + 0xC, to = 0x1F800280, model;
    if (n) do {
        model = r32(at + 8);
        if (!PLAIN(model + 0x14)) model = 0x80000000u | (model & 0x1FFFFC);
        w32(to, (r32(at) << 16 & 0xFFFE0000) | mem_r16(at - 4));
        w32(to + 4, r32(at + 4));
        w32(to + 8, r32(at + 0xC) + r32(model + 0x14) * 4);
        w32(to + 0xC, r32(at + 0x10));
        w32(to + 0x10, r32(at + 0x14) + r32(model + 0x10) * 4);
        w32(to + 0x14, r32(at + 0x18)); w32(to + 0x18, r32(at + 0x1C)); w32(to + 0x1C, r32(at + 0x20));
        at += 0x30; to += 0x20;
    } while (--n);
}

static void eight_words(uint32_t to, uint32_t from) { uint32_t i; for (i = 0; i < 32; i += 4) w32(to + i, r32(from + i)); }

/* The order table of the picture being made, to be emptied. */
#define EMPTIED(ret) R[A0] = r32(MADE) + ORDERS; R[A1] = 0x800; CALL(8003AC44, 2, ret)
/* The arguments of the effects' drawing: what to draw, the picture, the scenery's record. */
#define EFFECT(what) R[A0] = (what); R[A1] = r32(MADE); R[A2] = SCENE

uint32_t game_running(uint32_t pc)
{
    uint32_t v, w, i;
    switch (pc) {
    case 0:
        frame_in(0x110, 0xE8, 9);
        R[S0] = R[A0];
        CALL(8002FBD0, 0, 800116A0);
        R[A0] = PAGES; R[A1] = R[S0];
        CALL(80014BC8, 2, 800116B0);
        R[S6] = 1;
        CALL(8002FA1C, 0, 800116B8);
        R[S7] = PAD; R[S3] = GAME; R[S4] = PICTURES; R[S8] = 0x80060000; R[S5] = SCENE;

    picture:
        if (!pause_changes()) w32(R[GP] + PAUSE_STEP, 0);
        else if (!r32(R[GP] + PAUSE)) {
            w32(R[GP] + PAUSE, 1);
            if (!r32(G_PAUSE_MENU)) { /* its menu is an object; the clock is kept, to go on from there */
                R[A0] = GAME + 0x40; R[A1] = 4; R[A2] = 4; R[A3] = 0;
                w32(R[SP] + 0x10, 0); w32(R[SP] + 0x14, 1);
                CALL(8001A42C, 4, 800117B8);
                w32(G_PAUSE_MENU, R[V0]);
                if ((int32_t)R[V0] >= -0xFE) { w32(R[GP] + PAUSE, 0); w32(G_PAUSE_MENU, 0); w32(R[GP] + PAUSE_STEP, 0); } /* no: an error, or none free */
                else {
                    w32(R[GP] + PAUSE_STEP, 1);
                    w32(R[GP] + CLOCK_THEN, r32(FINE_CLOCK));
                    w32(R[GP] + SHOWN_THEN, r32(r32(SHOWN) + 0x10));
                }
            }
            CALL(80018A54, 0, 80011800);
        } else {
            w32(R[GP] + PAUSE, 0);
            v = r32(G_PAUSE_MENU);
            if (v) { /* the menu is told to close, and it ends when it has */
                R[A0] = 0; R[A1] = v; R[A2] = 0xC00; R[A3] = 1;
                w32(R[SP] + 0xE0, 1); w32(R[SP] + 0x10, R[SP] + 0xE0);
                CALL(8001DB38, 4, 80011834);
                w32(R[GP] + PAUSE, 1);
            } else {
                w32(R[GP] + PAUSE_STEP, 0xFFFFFFFF);
                w32(FINE_CLOCK, r32(R[GP] + CLOCK_THEN));
                w32(r32(SHOWN) + 0x10, r32(R[GP] + SHOWN_THEN));
            }
        }
        CALL(80011FB8, 0, 80011870);
        if (r32(HERO) && r32(FIRST_SOUND) != NO_ENTRY) {
            R[A0] = FIRST_SOUND;
            CALL(800308B8, 1, 800118A8);
        }

        /* Another level? The one with no hero to it, once its film is over, goes to 0x3B. */
        R[S2] = 0;
        if (r32(LEVEL_NEXT) == 0xFFFFFFFF) {
            v = r32(GAME + 0xA4);
            if (r32(r32(PAGES + 0x14) + 8) != 2 && (v == 0x200 || v == 0x300 || v == 0x400)) {
                R[A0] = 0x8006088C;
                CALL(80048110, 1, 80011904);
                w32(LEVEL_NEXT, 0x3B);
                w32(GAME + 0x26C, 0);
            }
        }
        if (r32(LEVEL_NEXT) != 0xFFFFFFFF) {
            R[S1] = r32(LEVEL_NEXT);
            R[A0] = 0; R[A1] = 0x2900; R[A2] = 0; R[A3] = 0; /* every object is told */
            w32(R[SP] + 0x10, 0);
            CALL(8001E34C, 4, 80011948);
            if (r32(LEVEL_NEXT) == 0xFFFFFFFE) { R[S1] = r32(0x80065E08); R[S2] = 1; w32(CAME_BACK, 1); }
            else w32(CAME_BACK, 0);
            R[S0] = 2;
            w32(PAGES + 0x24, 2); /* the next two pictures are not drawn */
            R[A0] = PAGES;
            CALL(80015110, 1, 80011990);
            w32(R[GP] + PAUSE, 0);
            w32(0x80060A94, 0);
            v = R[S1];
            if (v == 2 || v == 0x3B || v == 0x3C || v == 0x3A) { w32(GAME + 0x88, r32(GAME + 0xA4)); w32(GAME + 0x344, r32(GAME + 0x74)); }
            if (v != 0x3A) w32(GAME + 0x35C, 0xFFFFFFFF);
            R[A0] = PAGES; R[A1] = v;
            CALL(80014BC8, 2, 800119EC);
            CALL(8002FA1C, 0, 800119F4);
            if (R[S2]) {
                w32(LEVEL_NEXT, 0xFFFFFFFF);
                R[A0] = 0x80065DD8;
                CALL(80030388, 1, 80011A10);
            }
            w32(CAME_BACK, 0);
        }
        R[A0] = 0xFFFFFFFF;
        CALL(80012CBC, 1, 80011A20);

        v = r32(G_ON);
        if (!(v & SKY_ONLY)) {
            if (!r32(R[GP] + PAUSE)) {
                CALL(80028A78, 0, 80011A4C);
            }
            CALL(80018A54, 0, 80011A54);
        } else {
            if (!(v & SCENERY)) {
                EMPTIED(80011A70);
                w32(r32(MADE) + 0xC, 1);
            }
            R[A0] = !r32(R[GP] + PAUSE);
            CALL(8001D16C, 1, 80011A88);
        }

        /* The scenery, or nothing but an empty order table. */
        R[S0] = CAMERA & 0xFFFF0000;
        if (r32(G_ON) & SCENERY && r32(r32(r32(CAMERA + 0xCC) + 0x10)) && r32(CAMERA + 0x144)) {
            R[A0] = CAMERA + 0x20;
            CALL(8004F674, 1, 80011AE0);
            for (i = 0; i < 9; i++) mem_w16(CAMERA + 0x20 + i * 2, mem_r16(CAMERA + 0x20 + i * 2) & 0xFFFC);
            R[S0] = CAMERA + 0x20 + 9 * 2;
            worlds_listed();
            if (r32(SCENE + 0x28) != 0x80041550) { EMPTIED(80011BF0); }
            EFFECT(r32(0x80060AA4)); R[A3] = r32(0x80069034);
            CALL(80040ED8, 4, 80011C0C);
            w32(r32(MADE) + 0xC, 1);
        } else {
            R[A0] = CAMERA + 0x20;
            CALL(8004F674, 1, 80011C20);
            if (!(r32(G_ON) & SKY_ONLY)) {
                EMPTIED(80011C44);
                w32(r32(MADE) + 0xC, 1);
            }
        }
        if (r32(G_ON) & EFFECTS) {
            v = r32(SCENE + 0x88);
            if (v && r32(SCENE + 0x378) & 0x10) { EFFECT(v); CALL(80043050, 3, 80011C98); }
            v = r32(SCENE + 0x98);
            if (v && r32(SCENE + 0x378) & 0x400000) { EFFECT(v); CALL(80043310, 3, 80011CC8); }
            R[S0] = 0x80070000;
            if (r32(SCENE + 0x378) & 0x1000000) {
                EFFECT(r32(0x80069034));
                CALL(80043FFC, 3, 80011CEC);
                v = r32(r32(PAGES + 0x14) + 8);
                if (v != 0xE && v != 0x1C) {
                    EFFECT(r32(0x80069034));
                    CALL(800452A0, 3, 80011D20);
                    if (r32(r32(HERO) + O_STATE) >> 28 == 10) { EFFECT(r32(0x80069034)); CALL(8005D370, 3, 80011D50); }
                }
            }
            if (r32(SCENE + 0x378) & 0x10000000) {
                R[A0] = r32(MADE); R[A1] = SCENE;
                CALL(800435DC, 2, 80011D70);
            }
        }

        if (!(r32(G_ON) & SKY_ONLY)) {
            R[A0] = !r32(R[GP] + PAUSE);
            CALL(8001D16C, 1, 80011D90);
        }
        CALL(80011FC0, 0, 80011D98);
        eight_words(R[SP] + 0xC0, KEPT_LIGHT); /* what the drawing of the objects spoils there */
        R[A1] = r32(MADE); R[A0] = r32(R[A1] + FREE); R[A2] = SCENE;
        CALL(8003F3AC, 3, 80011DD8);
        if (r32(WHIRL) == 0xFFFFFFFF) { /* the two objects with a copy of their own */
            v = r32(GAME + 0x22C);
            if (v) {
                R[A0] = v; R[A1] = r32(v + 0x44); R[A2] = r32(MARKED); R[A3] = 0;
                CALL(8001CD80, 4, 80011E10);
            }
            v = r32(GAME + 0x348);
            if (v) {
                R[A0] = v; R[A1] = r32(v + 0x44); R[A2] = r32(MARKED + 4); R[A3] = 1;
                CALL(8001CD80, 4, 80011E34);
            }
        }
        w32(MARKED + 4, 0); w32(MARKED, 0);
        if (r32(R[GP] + PAUSE)) {
            CALL(80018A54, 0, 80011E58);
        }
        eight_words(KEPT_LIGHT, R[SP] + 0xC0);

        R[S0] = r32(r32(MADE) + TEXTS);
        if (R[S0]) R[S1] = 0x200000;
        while (R[S0]) {
            v = r32(R[S0] + 4);
            w = r32(v + O_DOES);
            w32(R[SP] + 0x10, w & 0x400 ? 0 : w & R[S1] ? 0xFFFFFFFF : 1);
            R[A0] = v; R[A1] = r32(v + O_ANIM); R[A2] = r32(v + 0xEC) >> 8; R[A3] = r32(MADE) + ORDERS;
            CALL(8001C824, 4, 80011EEC);
            R[S0] = r32(R[S0]);
        }
        R[A0] = 0;
        CALL(80016634, 1, 80011F04);
        if (!r32(LEAVE)) goto picture;

        w32(G_ON, 0);
        R[A0] = 0;
        CALL(80016634, 1, 80011F24);
        R[A0] = 0;
        CALL(80016634, 1, 80011F2C);
        R[A0] = PAGES;
        CALL(80015110, 1, 80011F38);
        return frame_out(0x110, 0xE8, 9);
    default:
        return leave_it(pc);
    }
}
