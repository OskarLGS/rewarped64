/* What flies, puffs, sparks and fades: the scripts of the small things that other objects leave behind (docs/11, "The code
 * of the level files"). They are born, are given a chance speed, size and turn, show their few pictures and are gone.
 * The piece is in all the level files. Written by hand from piece 3DA5FD489A65704B. */
#include "disc.h"
#include "stretch.h"

enum { NOTHING = 0u - O_NEVER };

/* Half of them come out mirrored: the size gets the sign that chance gave. */
static inline uint32_t signed_by(int minus, uint32_t v) { return minus ? 0u - v : v; }

static inline void same_sizes(uint32_t o, uint32_t v) { put(O_SIZE + 8, v); put(O_SIZE + 4, v); put(O_SIZE, v); }
static inline void not_turned(uint32_t o) { put(O_TURN, 0); put(O_TURN + 4, 0); put(O_TURN + 8, 0); }
static inline void light(uint32_t o, uint32_t v) { mem_w16(o + 0x28, v); mem_w16(o + 0x2A, v); mem_w16(o + 0x2C, v); }
/* The kind of drawing it is, in the low byte of a field with other things in it */
static inline void drawn_as(uint32_t o, uint32_t kind) { put(O_KIND, (get(O_KIND) & ~0xFFu) | kind); }

/* All show their pictures the same way: the next one goes on the stack for the script to show, until the last. */
static inline void next_picture(uint32_t o, uint32_t step) { push(get(O_STEP_OF) + step); }
static inline int more(uint32_t o, uint32_t step, uint32_t end) { return (int32_t)(get(O_STEP_OF) + step) < (int32_t)end; }
/* Some begin at one of three, by the clock, so that they do not all look alike. */
static inline void one_of_three(uint32_t o) { put(O_STEP_OF, (uint32_t)(i32(S_PICTURE) % 3) * 0x100 - 0x300); }

/* One that grows, and after a second fades as well */
void grows_and_fades(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x000: {
        uint32_t size = get(O_SIZE) + get(0x9C);
        put(O_SIZE + 4, size); put(O_SIZE, size);
        if ((int32_t)(get(O_SINCE) - get(0xE0)) < PAL(60, 50)) DONE;
        push3((uint32_t)i16(o + O_COLOUR), 0x1000, 0x199); GO(0x060);
    }
    case 0x068: mem_w16(o + O_COLOUR, pop()); DONE;
    }
}

/* Bits thrown up from a broken thing: moved a little from its middle if asked to, and sent off to any side */
void bit_thrown(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x088: put(0xD8, 0); if (r32(ARG(1)) == NOTHING) GO(0x0B4); GO(0x140);
    case 0x0BC: put(O_AT, get(O_AT) + pop()); GO(0x0E0);
    case 0x0E8: put(O_AT + 4, get(O_AT + 4) + pop()); GO(0x10C);
    case 0x114: put(O_AT + 8, get(O_AT + 8) + pop()); GO(0x150);
    case 0x148: GO(0x150);
    case 0x158: if (pop()) GO(0x1A4); GO(0x174); /* which way it is mirrored */
    case 0x17C: case 0x1AC: {
        uint32_t size = signed_by(at == 0x1AC, 0x666 + pop());
        put(O_SIZE, size); put(O_SIZE + 4, size);
        put(O_TURN, 0); put(O_TURN + 4, 0);
        GO(0x1E8);
    }
    case 0x1F0: put(O_TURN + 8, pop()); put(0x118, 0x18); GO(0x210);
    case 0x218: if (pop()) GO(0x264); GO(0x234);
    case 0x23C: case 0x26C: put(O_SPEED, signed_by(at == 0x26C, 0x7800 + pop())); GO(0x290);
    case 0x298: put(O_SPEED + 4, 0xF000 + pop()); GO(0x2B8);
    case 0x2C0: if (pop()) GO(0x30C); GO(0x2DC);
    case 0x2E4: case 0x314: put(O_SPEED + 8, signed_by(at == 0x314, 0x7800 + pop())); put(O_DOES, 0x02000040); GO(0x344);
    /* and its pictures, from the fourth, until it is told to stop */
    case 0x34C: put(O_STEP_OF, 0x300); break;
    case 0x388: if (!more(o, 0x100, 0xF01)) DONE; break;
    }
    put(O_STEP_OF, get(O_STEP_OF) + 0x100);
    if (get(0xD8)) DONE;
    GO(0x380);
}

/* One that somebody sends off, faster the larger; it slows down on its way and is pulled down while in the air */
void sent_off(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x44C: put(O_TURN, 0); put(O_TURN + 4, 0); GO(0x464);
    case 0x46C: put(O_TURN + 8, pop()); put(0x118, 0x30); put(O_PITCH, 0x32000); GO(0x498);
    case 0x4A0: put(O_HEADING, r32(ARG(2)) + pop()); GO(0x4C4);
    case 0x4CC: put(O_PACE, r32(ARG(1)) + pop()); GO(0x4F0);
    case 0x4F8: if (pop()) GO(0x544); GO(0x514);
    case 0x51C: case 0x54C: {
        uint32_t size = signed_by(at == 0x54C, 0x666 + pop()), larger = sar(size_of(get(O_PACE)), 8);
        size = (int32_t)size < 0 ? size - larger : size + larger;
        put(O_SIZE, size); put(O_SIZE + 4, size_of(size));
        GO(0x5E4);
    }
    case 0x5EC: put(O_SPEED + 4, pop()); put(O_DOES, 0x02001040); GO(0x618);
    case 0x620: put(O_STEP_OF, NOTHING); break;
    case 0x650: if (!more(o, 0x100, 0xF01)) DONE; break;
    case 0x674: if (get(O_IS) & 0x20) DONE; push2(0, 0x11800); GO(0x6AC);
    case 0x6B4: put(O_PACE, pop()); GO(0x6D0);
    case 0x6D8: put(O_SPEED + 4, get(O_SPEED + 4) + in_a_picture(0x32000)); DONE;
    }
    next_picture(o, 0x100); GO(0x648);
}

/* One with the speed it is given: three numbers, and its place too unless there is none */
void sent_at_speed(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x70C: if (r32(ARG(4)) != NOTHING) GO(0x730); __attribute__((fallthrough));
    case 0x738:
        not_turned(o); put(0x118, 0x18);
        put(O_SPEED, r32(ARG(3))); put(O_SPEED + 4, r32(ARG(2))); put(O_SPEED + 8, r32(ARG(1)));
        GO(0x778);
    case 0x780: if (pop()) GO(0x7CC); GO(0x79C);
    case 0x7A4: case 0x7D4: {
        uint32_t size = signed_by(at == 0x7D4, 0x666 + pop());
        put(O_SIZE, size); put(O_SIZE + 4, size_of(size)); put(O_SIZE + 8, 0);
        put(O_DOES, 0x02000040);
        GO(0x824);
    }
    case 0x82C: one_of_three(o); break;
    case 0x870: if (!more(o, 0x300, 0xE01)) DONE; break;
    }
    next_picture(o, 0x300); GO(0x868);
}

/* A puff made to measure: the first argument says, a bit each, whether it is turned by chance (4), grows (1) or shrinks (0x10),
 * and which pictures it has (2, 8, 0x20) or that it takes its turn from who made it (0x40) */
void puff_to_measure(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t how = r32(ARG(1));
    uint32_t v, back;
    switch (at) {
    case 0x894: put(O_TURN, 0); put(O_TURN + 4, 0); if (how & 4) GO(0x8C0); put(O_TURN + 8, 0); goto sizes;
    case 0x8C8: put(O_TURN + 8, pop());
sizes:
        if (how & 0x11) { put(O_REACH, how & 0x10 ? 0x10C : 0xF3); GO(0x92C); } __attribute__((fallthrough)); /* times this at each picture, by 256 */
    case 0x934: if (how & 2) GO(0x950); GO(0x968);
    case 0x958: case 0x970: if (r32(ARG(8)) != NOTHING) GO(0x994); __attribute__((fallthrough));
    case 0x99C:
        v = r32(ARG(3)); /* how bright; less than nothing, in the dark */
        if (v) { mem_w16(o + O_COLOUR, size_of(v)); light(o, (int32_t)v > 0 ? 0xFF : 0); }
        put(0x118, r32(ARG(2)));
        put(O_SPEED, r32(ARG(7))); put(O_SPEED + 4, r32(ARG(6))); put(O_SPEED + 8, r32(ARG(5)));
        GO(0xA18);
    case 0xA20:
        v = r32(ARG(4)) + pop();
        put(O_SIZE + 4, size_of(v)); put(O_SIZE, v); put(O_SIZE + 8, 0); put(O_DOES, 0x02000040);
        if (how & 0x20) { if (how & 8) GO(0xA88); back = 0xB08; goto from_none; }
        if (how & 8) GO(0xB44);
        if (!(how & 0x40)) { back = 0xC7C; goto from_none; }
        v = get(O_FROM);
        put(O_TURN, r32(v + O_TURN)); put(O_TURN + 4, r32(v + O_TURN + 4)); put(O_TURN + 8, r32(v + O_TURN + 8));
        drawn_as(o, 5);
        GO(0xBFC);
    /* its pictures, each way with its own instruction in the script to show them */
    case 0xA90: back = 0xAB8; goto from_none;
    case 0xAC0: back = 0xAB8; if (more(o, 0x100, 0xE01)) goto show; DONE;
    case 0xB10: back = 0xB08; if (more(o, 0x100, 0xF01)) goto show; DONE;
    case 0xC04: back = 0xC2C; goto from_none;
    case 0xC34: back = 0xC2C; if (more(o, 0x100, 0xF01)) goto show; DONE;
    case 0xC84: back = 0xC7C; if (more(o, 0x100, 0xF01)) goto show; DONE;
    case 0xB4C: one_of_three(o); next_picture(o, 0x300); GO(0xB88);
    case 0xB90: if (!more(o, 0x300, 0xE01)) DONE; next_picture(o, 0x300); GO(0xB88);
    case 0xCB0: v = sar(get(O_SIZE) * get(O_REACH), 8); put(O_SIZE + 4, size_of(v)); put(O_SIZE, v); DONE;
    default: return;
    }
from_none:
    put(O_STEP_OF, NOTHING);
show:
    next_picture(o, 0x100); GO(back);
}

/* A dark one that shrinks and fades as it goes */
void dark_puff(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0xCE8: light(o, 0); put(0x118, r32(ARG(1))); drawn_as(o, 2); GO(0xD20);
    case 0xD28: put(O_SPEED, r32(ARG(4)) + pop()); GO(0xD4C);
    case 0xD54: put(O_SPEED + 4, r32(ARG(3)) + pop()); GO(0xD78);
    case 0xD80: put(O_SPEED + 8, r32(ARG(2)) + pop()); GO(0xDA4);
    case 0xDAC: v = 0x147 + pop(); put(O_SIZE + 8, 0); put(O_SIZE + 4, v); put(O_SIZE, v); put(O_DOES, 0x02000040); GO(0xDE4);
    case 0xDF4: push3((uint32_t)i16(o + O_COLOUR), 0x1000, PAL(0x111, 0x147)); GO(0xE1C);
    case 0xE24: mem_w16(o + O_COLOUR, pop()); v = get(O_SIZE) - PAL(0x10, 0x13); put(O_SIZE + 4, v); put(O_SIZE, v); DONE;
    }
}

/* A ring lying on the ground, that stays for ever with one of two sets of pictures */
void flat_ring(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x21DC: put(O_AT + 4, r32(ARG(3))); put(O_ANIM, 0); drawn_as(o, 3); GO(0x220C);
    case 0x2218:
        v = 0x1000 + pop();
        put(O_TURN, 0x400); put(O_SIZE + 4, v); put(O_SIZE, v); put(O_TURN + 8, r32(ARG(2))); put(O_TURN + 4, r32(ARG(2)));
        v = game(0);
        if (v != 0x2700 && v != 0x2100 && v != 0xD00 && v != 0x1900) GO(0x22CC);
        put(0x118, 10); GO(0x22B4); /* in four levels, always in front */
    case 0x22BC: case 0x22D4:
        v = r32(ARG(1)); w32(OWN(0), v); stack_moves(1);
        if (v == 2) GO(0x230C);
        GO(0x233C);
    case 0x2320: GO(0x230C);
    case 0x2350: GO(0x233C);
    }
}

/* Two that open or close by the script's own steps, and one that follows a height */
void opened_by_steps(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x236C: push2(0, 0x3D); GO(0x238C);
    case 0x23EC: push2(0, 0x3D); GO(0x240C);
    case 0x2394: put(O_SIZE, pop()); push2(0, 0x3D); GO(0x23BC);
    case 0x2414: put(O_SIZE, pop()); push2(0, 0x3D); GO(0x243C);
    case 0x23C4: put(O_SIZE + 4, pop()); GO(0x23E0);
    case 0x2444: put(O_SIZE + 4, pop()); GO(0x2460);
    case 0x246C: put(O_AT + 4, pop()); DONE;
    }
}

/* Many at once, all round: a full turn in as many steps as asked for, with a second round while there are few objects about */
void all_round(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    enum { A_STEP = O_REACH, OBJECTS = 0xAC };
    uint32_t v;
    switch (at) {
    case 0x2490: GO(0x2498);
    case 0x24A0: w32(TOP, sar((0xE66 + r32(TOP)) * 0x34, 8)); GO(0x24C8); /* how loud: 0.9 and something, of a fifth */
    case 0x24D8: if ((int32_t)game(OBJECTS) > PAL(0x1D, 0x24)) GO(0x24FC); __attribute__((fallthrough)); /* no room for more */
    case 0x2508: if (r32(ARG(4)) != NOTHING) GO(0x252C); __attribute__((fallthrough));
    case 0x2534:
        v = sar(r32(ARG(2)), 8);
        put(A_STEP, v ? (uint32_t)(0x1000 / (int32_t)v) : ~0u); put(O_TURN + 4, 0); push(0);
        GO(0x2570);
    case 0x2578: case 0x2638: /* one of them: which, towards where (with a little of chance), and how */
        v = get(O_TURN + 4) + pop();
        push(r32(ARG(3))); push3(v, r32(ARG(1)), at == 0x2578 ? 0x100 : 0);
        GO(at == 0x2578 ? 0x25B4 : 0x2674);
    case 0x25BC: case 0x267C:
        put(O_TURN + 4, get(O_TURN + 4) + get(A_STEP));
        v = r32(OWN(0)) + 0x100; w32(OWN(0), v);
        if ((int32_t)v < i32(ARG(2))) GO(at == 0x25BC ? 0x2570 : 0x2630);
        stack_moves(-1);
        if (at == 0x25BC && (int32_t)game(OBJECTS) < PAL(0x17, 0x1C)) { push(0); GO(0x2630); }
        break;
    case 0x26D8: if (!get(0x4C) || (int32_t)game(OBJECTS) > PAL(0x1E, 0x24)) GO(0x270C); break; /* those it made are all gone */
    }
    put(O_ANIM, 0); GO(0x26D0);
}

/* A thing dropped, that falls until it touches the ground; what it leaves there lies flat and fades */
void dropped(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x2718: v = r32(ARG(4)); put(O_AT + 4, v); put(O_FLOOR, v); not_turned(o); GO(0x2744);
    case 0x274C: v = 0x199 + pop(); put(O_SIZE + 8, 0x1000); put(O_SIZE + 4, v); put(O_SIZE, v); put(O_HEADING, r32(ARG(3))); GO(0x2780);
    case 0x2788: if (r32(ARG(2))) GO(0x27A0);
        goto falls;
    case 0x27A8: put(O_SPEED + 4, 0xC8000 + pop());
falls:
        put(O_DOES, 0x4060); GO(0x27D4);
    case 0x27DC: if (!(get(O_IS) & 1) || geti(O_SPEED + 4) >= 0) GO(0x27D4); push2(0x666, r32(ARG(1))); GO(0x282C);
    case 0x2838: put(O_DOES, 0); put(O_TURN, 0x400); drawn_as(o, 3); GO(0x2868);
    case 0x2870: v = pop(); put(O_TURN + 8, v); put(O_TURN + 4, v); GO(0x2890);
    case 0x2898: v = r32(ARG(1)) + pop(); put(O_SIZE + 8, 0x1000); put(O_SIZE + 4, v); put(O_SIZE, v); GO(0x28C8);
    case 0x28D0: if (!pop()) put(O_SIZE, 0u - size_of(get(O_SIZE))); GO(0x2908);
    case 0x2928: push3((uint32_t)i16(o + O_COLOUR), 0x1000, PAL(0x1C7, 0x222)); GO(0x2950);
    case 0x2958: mem_w16(o + O_COLOUR, pop()); DONE;
    }
}

/* Drawn towards a place, a step of the clock for the three ways; it says when a certain one has got above the hero's height */
void drawn_to_a_place(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x2A34: if (get(O_IS) & 0x20) DONE; w32(OWN(0), in_a_picture(get(0x164))); stack_moves(1); GO(0x2A78);
    case 0x2A80: v = get(0x150) + pop(); push2(v, r32(OWN(0))); GO(0x2AB0);
    case 0x2AB8: put(O_AT, pop()); push2(get(0x154), r32(OWN(0))); GO(0x2AE0);
    case 0x2AE8: put(O_AT + 4, pop()); push2(get(0x158), r32(OWN(0))); GO(0x2B10);
    case 0x2B18: put(O_AT + 8, pop()); stack_moves(-1); push(get(0xB4) == 0x90009 && geti(O_AT + 4) >= (int32_t)game(0x1D8)); GO(0x2B74);
    case 0x2B7C: DONE;
    case 0x2BB4: push3((uint32_t)i16(o + O_COLOUR), 0x1000, PAL(0x555, 0x666)); GO(0x2BDC);
    case 0x2BE4: mem_w16(o + O_COLOUR, pop()); DONE;
    }
}

/* A flame or a drop in ten pictures, larger at each */
void ten_pictures(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x2C04: GO(0x2C0C);
    case 0x2C18: put(O_SPEED + 4, sar(0xFFF83000u * pop(), 12)); same_sizes(o, r32(ARG(1))); put(O_TURN, 0); put(O_TURN + 4, 0); GO(0x2C64);
    case 0x2C6C: put(O_TURN + 8, pop()); put(0x118, 0x28); put(O_DOES, i32(S_PICTURE) % PAL(4, 3) ? 0x40 : 0x50); put(O_HEADING, r32(ARG(4))); GO(0x2CC8);
    case 0x2CD0: put(O_STEP_OF, NOTHING); next_picture(o, 0x100); GO(0x2CF8);
    case 0x2D00: if (!more(o, 0x100, 0xA01)) DONE; next_picture(o, 0x100); GO(0x2CF8);
    case 0x2D24: same_sizes(o, get(O_SIZE) + 0x199); put(0x154, sar(get(0x154) * 0x133, 8)); GO(0x2D64);
    case 0x2D6C: push2(0x6400, get(O_DOES) & 0x10); GO(0x2D94);
    case 0x2DA0: if (r32(ARG(5)) != NOTHING) GO(0x2DC4); __attribute__((fallthrough));
    case 0x2DCC:
        put(O_SPEED, r32(ARG(4))); put(O_SPEED + 4, r32(ARG(3))); put(O_SPEED + 8, r32(ARG(2)));
        same_sizes(o, r32(ARG(1))); not_turned(o); put(0x118, 0x28); put(O_DOES, 0x40);
        GO(0x2E24);
    case 0x2E2C: put(O_STEP_OF, NOTHING); next_picture(o, 0x100); GO(0x2E54);
    case 0x2E5C: if (!more(o, 0x100, 0xA01)) GO(0x2E7C); next_picture(o, 0x100); GO(0x2E54);
    case 0x2E88: v = get(O_SIZE) + 0x51; same_sizes(o, v); DONE;
    case 0x2ED0: /* bounces, and loses a tenth of its speed along the ground at each picture */
        if (get(O_IS) & 0x20) put(O_SPEED + 4, 0x32000);
        put(O_SPEED, sar(get(O_SPEED) * 0xE6, 8)); put(O_SPEED + 8, sar(get(O_SPEED + 8) * 0xE6, 8));
        DONE;
    }
}
