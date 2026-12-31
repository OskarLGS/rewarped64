/* The big thing that follows a path while it turns toward the hero (docs/11, "The code of the level files"): it moves along
 * the path by the clock, turns toward where it aims, picks what to do by how far the hero is and by which side of the path
 * he is, and every so often changes its pace. The piece is in one level file. Written by hand from piece D3478C2421948AFF.
 *
 * The script's compiler wrote the same few jobs over and over (look where the hero is, look how far, get on to the next
 * picture), so here they are helpers, and the stretches that are copies of one another call the same one. */
#include "disc.h"
#include "stretch.h"

enum {
    O_ON_PATH = 0x150, O_PATH_END = 0x14C, O_PATH_STEP = 0x148, O_PATH_AT = 0xF4, O_PATH_A = 0xF0, O_PATH_B = 0xF8,
    O_PICTURES = 0xEC, O_MORE = 0xD4, O_NEAR = 0xD8, O_HOW = 0xE8, O_PACE_NOW = 0x104, O_FOLLOWED = 0x54, O_MADE_BY = 0x50,
    G_AT_X = 0x94, G_AT_Z = 0x9C, G_ANGLE = 0xA4
};

/* A signed division, as the processor does it, so that nonsense in the registers does not stop the program */
static inline uint32_t divide(uint32_t a, uint32_t b)
{
    if (!b) return (int32_t)a < 0 ? 1u : 0xFFFFFFFFu;
    if (a == 0x80000000u && b == 0xFFFFFFFFu) return a;
    return (uint32_t)((int32_t)a / (int32_t)b);
}
/* Bit n of a word, counting back from the other side for less than none */
static inline uint32_t bit_of(uint32_t n) { return (int32_t)n >= 0 ? 1u << (n & 31) : 1u >> ((0u - n) & 31); }
/* How far the hero is, in angle, from a given one */
static inline uint32_t apart(uint32_t v) { return size_of(sar((game(G_ANGLE) << 20) - (v << 20), 20)); }
static inline uint32_t angle_of(uint32_t a, uint32_t b) { return sar((a << 20) - (b << 20), 20); }
/* Aim at the hero's place on the ground */
static inline void aim(uint32_t o) { const uint32_t g = r32(S_GAME); put(0x9C, r32(g + G_AT_X)); put(0xA4, r32(g + G_AT_Z)); }

/* After a lap of the path: what the path was is put by, and what its maker has takes its place */
static inline void lap_done(uint32_t o)
{
    w32(OWN(0), get(O_PATH_B)); w32(OWN(1), get(O_PATH_A)); stack_moves(2);
    const uint32_t who = get(O_MADE_BY);
    put(O_PATH_B, r32(who + O_PATH_B)); put(O_PATH_A, r32(who + O_PATH_A));
}
/* It turns toward the aim by a little each picture, the two angles each by at most 0x44; returns what the second ends at */
static inline void turn_to_aim(uint32_t o, uint32_t angle, uint32_t *across, uint32_t *eased)
{
    const uint32_t v1 = angle & 0xFFF;
    uint32_t t = sar(angle_of(r32(OWN(3)), get(0x70)), 3);
    w32(OWN(4), 0); w32(OWN(2), v1); w32(OWN(3), t);
    stack_moves(-5);
    if ((int32_t)size_of(t) > PAL(0x44, 0x51)) w32(OWN(3), (int32_t)t >= 0 ? PAL(0x44, 0x51) : 0u - PAL(0x44, 0x51));
    const uint32_t step = r32(OWN(3)), turned = get(0x70) + step, before = get(0x124);
    *eased = before + sar(step * PAL(0x3C, 0x32) - before, 5);
    const uint32_t up = get(0x6C);
    t = sar(angle_of(v1, up), 3);
    put(0x70, turned); put(0x124, *eased); w32(OWN(2), t);
    if ((int32_t)size_of(t) > PAL(0x44, 0x51)) w32(OWN(2), (int32_t)t >= 0 ? PAL(0x44, 0x51) : 0u - PAL(0x44, 0x51));
    *across = up + r32(OWN(2));
}

/* The path, the pace along it, and the look-outs that end each of its stretches */
void chaser_moves(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w, x, y, z;
    const uint32_t s = at >= 0xC80 && at < 0x1000 ? 0xA44 : 0; /* the same code twice */
    switch (at - s) {
    case 0xBA8: aim(o); GO(0xBC8);
    case 0xBD0:
        v = pop(); x = (int32_t)v >= 0x84D000;
        put(O_ON_PATH, v); put(O_MORE, x);
        if (!x) GO(0xC04);
        goto c5c;
    case 0xC0C:
        x = 0x355 < (int32_t)size_of(angle_of(game(G_ANGLE), r32(TOP)));
        put(O_MORE, x);
        stack_moves(-1);
c5c:
        if (get(O_MORE)) GO(0xC74);
        lap_done(o);
        GO(0xCB8);
    case 0x134: put(O_PICTURES, 0); goto begin;
    case 0x000:
begin:
        v = get(O_ON_PATH);
        if ((int32_t)v >= 0x84D000) { put(O_HOW, 0); GO(0x12C); }
        if (get(0x110) && !get(O_PICTURES)) put(O_PICTURES, 0x100);
        if ((int32_t)v >= 0x271000) GO(0x070);
        if ((int32_t)v >= 0x177000) GO(0x0A0);
        GO(0x0B8);
    case 0x078: case 0x0A8: case 0x0C0: GO(0x0CC);
    case 0x0D4:
        v = get(0x110);
        if (v) {
            w = get(O_PICTURES) + 0x100;
            if ((int32_t)w > PAL(0x3C00, 0x3200)) { w = 0; v = 0; }
            put(O_PICTURES, w);
        }
        put(0x110, v);
        goto begin;
    case 0x15C: aim(o); GO(0x17C);
    case 0x184:
        v = pop();
        w = sar(get(0x144) * get(O_PACE_NOW), 16);
        x = sar(w * r32(S_STEP), 10) + get(O_PATH_AT);
        y = get(O_PATH_END);
        put(O_ON_PATH, v); put(O_PATH_STEP, w); put(O_PATH_AT, x);
        if ((int32_t)x >= (int32_t)y) { put(O_PATH_AT, x - (y - 1)); GO(0x1FC); }
        __attribute__((fallthrough));
    case 0x204:
        if ((int32_t)get(O_PATH_AT) >= (int32_t)get(0x114)) { put(0x114, 0x1869F00); put(0x110, get(0x110) + 1); }
        lap_done(o);
        GO(0x274);
    case 0x23C: /* (only the second copy is entered here) */
        lap_done(o);
        GO(0x274 + s);
    case 0x27C:
        w32(OWN(2), 0); stack_moves(1);
        v = get(O_PATH_AT) + (get(O_PATH_STEP) << 1); y = get(O_PATH_END);
        w32(OWN(2), v);
        if ((int32_t)v >= (int32_t)y) w32(OWN(2), v - (y - 1));
        GO(0x2D8 + s);
    case 0x2E0:
        w32(OWN(2), 0); w32(OWN(3), 0); w32(OWN(4), 0); stack_moves(2);
        w32(OWN(5), get(0xA4) - get(0x68)); w32(OWN(6), get(0x9C) - get(0x60)); w32(OWN(7), 0); stack_moves(3);
        GO(0x348 + s);
    case 0x350:
        v = r32(TOP);
        w32(TOP, sar(r32(OWN(5)), 8)); w32(OWN(3), v & 0xFFF); w32(OWN(7), 0u - v);
        GO(0x380 + s);
    case 0x388:
        v = sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(TOP, sar(r32(OWN(6)), 8)); w32(R[S6] - 8, v);
        GO(0x3BC + s);
    case 0x3C4:
        v = sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(OWN(8), r32(R[S6] - 12) - v);
        stack_moves(-2);
        w32(R[S6], get(0x64) - get(0xA0)); stack_moves(1);
        GO(0x41C + s);
    case 0x424:
        turn_to_aim(o, r32(TOP), &x, &y);
        v = r32(R[S6] - 0x10); w = r32(R[S6] - 0x14);
        if (s) { /* the second copy goes along its path by the clock, and stops here */
            z = sar(get(O_PATH_STEP) * r32(S_STEP), 10) + get(O_PATH_AT);
            put(0xF0, v); put(0xF8, w); put(0x6C, x); put(O_PATH_AT, z);
            stack_moves(-5);
            if ((int32_t)z >= (int32_t)get(O_PATH_END)) put(O_PATH_AT, z - (get(O_PATH_END) - 1));
            put(0x74, y);
            GO(0x1004);
        }
        z = (int32_t)get(O_PATH_AT) >= (int32_t)get(0x134);
        put(0xF0, v); put(0xF8, w); put(0x6C, x);
        stack_moves(-5);
        if (!z) goto position;
        put(0x160, get(0x160) + 1);
        w32(OWN(0), 0); w32(OWN(1), 0); stack_moves(2);
        {
            const uint32_t table = R[S3] + 0x1C8, k = get(0x160), before = k - 1, last = get(0x164);
            w32(OWN(0), table); w32(OWN(1), before);
            put(0x13C, r32(sar(((int32_t)before < 0 ? 0 : before) << 8, 6) + table));
            w32(OWN(1), k);
            if ((int32_t)k >= (int32_t)last) w32(OWN(1), last - 1);
            put(0x134, r32(sar(r32(OWN(1)) << 8, 6) + table));
            stack_moves(-2);
            if ((int32_t)k >= (int32_t)last) { push2(get(0x15C) + 2, get(0x158) == 0); GO(0x678); }
        }
        __attribute__((fallthrough));
    case 0x684:
        w = get(0x160) - 1;
        put(0x168, (get(0x130) & bit_of(w)) ? 0x20000 : 0x18000);
        put(0x10C, PAL(0x4B, 0x3E));
        GO(0x6E4);
    case 0x6F4:
        if (get(0x130) & bit_of(get(0x160))) put(0x114, get(0x134) - (uint32_t)((int32_t)(get(O_PATH_STEP) * PAL(0xF, 0xC)) / PAL(0x1E, 0x19)));
        else put(0x114, 0x1869F00);
position:
        v = get(0x13C);
        put(0x154, (get(0x160) << 8) + divide((get(O_PATH_AT) - v) << 8, get(0x134) - v));
        GO(0x7B0);
    case 0x7B8:
        v = r32(TOP); w = get(0x154);
        x = get(0x158) ? (int32_t)v >= (int32_t)w : 0;
        put(0x140, v);
        stack_moves(-1);
        if (x) { w32(R[S6], get(0x15C) + 1); put(0x158, 0); stack_moves(1); GO(0x81C); }
        __attribute__((fallthrough));
    case 0x824:
        x = get(0x158) == 0 ? (int32_t)get(0x140) < (int32_t)get(0x154) : 0;
        if (x) { w32(R[S6], get(0x15C) + 2); put(0x158, 1); stack_moves(1); GO(0x87C); }
        __attribute__((fallthrough));
    case 0x884:
        if (get(0x10C)) {
            v = get(0x168); w = get(0x10C) - 1;
            w32(R[S6] + 4, PAL(0x1999, 0x1EB8)); w32(R[S6], v); put(0x10C, w); stack_moves(2);
            GO(0x8BC);
        }
        w32(R[S6] + 4, PAL(0xCCC, 0xF5C)); w32(R[S6], 0x10000); stack_moves(2);
        GO(0x9EC);
    case 0x8C4:
        v = pop();
        put(O_PACE_NOW, v);
        x = (int32_t)get(O_ON_PATH) < 0x36B000 && !(get(0xDC) & 3);
        put(O_MORE, x);
        if (!x) goto pace;
        w = get(0xDC) & 4;
        if (get(0x130) & bit_of(get(0x160) - 1)) { push2(1, w << 8); GO(0x97C); }
        push2(0, w << 8);
        GO(0x9B8);
    case 0x984: case 0x9C0: goto pace;
    case 0x9F4:
        v = pop();
        put(O_PACE_NOW, v);
pace:
        put(0x74, get(0x124));
        GO(0xA18);
    case 0xA20: case 0x100C:
        v = r32(R[S6] - 4);
        x = (int32_t)v < 0x11800;
        put(O_MORE, x);
        stack_moves(-1);
        if (x) GO(at == 0xA20 ? 0xA50 : 0x103C);
        put(O_MORE, 0);
        goto ends;
    case 0xA58: case 0x1044:
        x = (int32_t)r32(R[S6] - 4) < 0x11800;
        put(O_MORE, x);
        stack_moves(-1);
        put(O_MORE, x);
ends:
        if (get(O_MORE)) w32(get(O_FOLLOWED) + 0x58, o);
        DONE;
    case 0xAD4: goto pictures;
    case 0xB94:
pictures:
        v = get(O_PICTURES);
        if (v) { w = v + 0x100; if ((int32_t)PAL(0x3C00, 0x3200) < (int32_t)w) w = 0; put(O_PICTURES, w); }
        v = get(O_ON_PATH);
        if ((int32_t)v >= 0x271000) GO(0xB30);
        if ((int32_t)v >= 0x177000) GO(0xB60);
        GO(0xB78);
    case 0xB38: case 0xB68: case 0xB80: GO(0xB8C);
    }
}

/* How far it is along, and which way it has to turn: sums over the place of the one it follows */
void chaser_lap(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, who, x;
    switch (at) {
    case 0x12B8: w32(R[S6], o); stack_moves(1); GO(0x12D0);
    case 0x12D8:
        who = get(O_FOLLOWED);
        x = sar(r32(who + 0x60) - get(0x154), 8);
        w32(R[S6], 0u - get(0x164));
        put(0x9C, x); put(0xA4, sar(r32(who + 0x68) - get(0x158), 8));
        stack_moves(1);
        GO(0x1330);
    case 0x1338:
        v = get(0xA4) * r32(TOP);
        w32(R[S6], 0u - get(0x164)); w32(TOP, v);
        stack_moves(1);
        GO(0x1370);
    case 0x1378:
        x = sar(r32(R[S6] - 8) - get(0x9C) * r32(TOP), 4);
        put(O_NEAR, x);
        stack_moves(-2);
        if ((int32_t)x < 0) x = 0;
        x = sar(x, 8);
        v = get(0x13C);
        put(O_NEAR, x);
        if ((int32_t)x >= (int32_t)v) put(O_NEAR, v - 1);
        put(0x140, (get(O_ON_PATH) << 8) + divide(get(O_NEAR) << 8, v));
        DONE;
    }
}

/* Is the hero near, and is the chase over: asked as the script goes along, with the same answers in each of its copies */
void chaser_looks(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, x, y;
    switch (at) {
    case 0x14A8: GO(0x14B0);
    case 0x14B8: v = pop(); put(O_ON_PATH, v); aim(o); GO(0x14E8);
    case 0x14F0: v = r32(TOP); w32(TOP, (int32_t)v >= 0xBB8000); put(O_NEAR, v); GO(0x1514);
    case 0x151C:
        x = 0xABE000 < (int32_t)get(O_NEAR);
        put(O_MORE, x);
        if (x) GO(0x1544);
        put(O_MORE, 0);
        GO(0x15A0);
    case 0x154C: put(O_MORE, (int32_t)apart(r32(TOP)) < 0x356); stack_moves(-1); GO(0x15A0);
    case 0x15A8:
        x = (int32_t)get(O_NEAR) >= 0x190000;
        if (get(O_PATH_END) == get(O_ON_PATH)) GO(x ? 0x15E8 : 0x1600);
        GO(x ? 0x1634 : 0x164C);
    case 0x15F0: case 0x1608: case 0x163C: case 0x1654: DONE;
    case 0x1664: GO(0x166C);
    case 0x1674: case 0x1B5C:
        v = pop();
        x = get(O_PATH_END) == v + 1;
        put(O_ON_PATH, v);
        aim(o);
        if (at == 0x1674) GO(x ? 0x16C4 : 0x17C0);
        GO(x ? 0x1BAC : 0x1CF0);
    case 0x16CC: case 0x1BB4: case 0x1CF8: case 0x1E4C: case 0x21FC: case 0x239C: case 0x2464:
        v = r32(TOP);
        x = (int32_t)apart(v) < 0x356;
        if (at == 0x16CC || at == 0x1E4C) put(O_NEAR, v);
        if (at == 0x239C || at == 0x2464) put(O_NEAR, v);
        stack_moves(-1);
        if (!x) { put(O_HOW, 0); GO(at == 0x16CC ? 0x1784 : at == 0x1BB4 ? 0x1CB4 : at == 0x1CF8 ? 0x1DDC : at == 0x1E4C ? 0x1F3C : at == 0x21FC ? 0x2304 : at == 0x239C ? 0x2438 : 0x2500); }
        if (at == 0x239C || at == 0x2464) {
            mem_w16(o + 0x20, divide(sar(get(0xE4) + 0xFF542000u, 8) << 12, 0xFA0));
            GO(at == 0x239C ? 0x2418 : 0x24E0);
        }
        GO(at == 0x16CC ? 0x171C : at == 0x1BB4 ? 0x1BFC : at == 0x1CF8 ? 0x1D40 : at == 0x1E4C ? 0x1E9C : 0x2244);
    case 0x1724: case 0x1818: case 0x1EDC:
        v = pop();
        put(O_NEAR, v);
        if ((int32_t)v < 0x190000) GO(at == 0x1724 ? 0x175C + 8 : at == 0x1818 ? 0x1858 : 0x1F1C);
        GO(at == 0x1724 ? 0x1750 : at == 0x1818 ? 0x1844 : 0x1F08);
    case 0x17C8:
        x = (int32_t)apart(r32(TOP)) < 0x356;
        stack_moves(-1);
        if (!x) { put(O_HOW, 0); GO(0x1878); }
        GO(0x1810);
    case 0x175C: GO(0x1764);
    case 0x1850: GO(0x1858);
    case 0x1F14: GO(0x1F1C);
    case 0x1B4C: GO(0x1B54);
    case 0x176C: case 0x178C: aim(o); GO(0x16C4);
    case 0x1860: case 0x1880: aim(o); GO(0x17C0);
    case 0x1C84: case 0x1C9C: case 0x1CBC: aim(o); GO(0x1BAC);
    case 0x1DAC: case 0x1DC4: case 0x1DE4: aim(o); GO(0x1CF0);
    case 0x1E20: case 0x1F24: case 0x1F44: aim(o); GO(0x1E44);
    case 0x22EC: case 0x230C: aim(o); GO(0x21F4);
    case 0x21D0: mem_w16(o + 0x20, 0); aim(o); GO(0x21F4);
    case 0x1C04: case 0x1D48: case 0x2284:
        v = pop();
        put(O_NEAR, v);
        if ((int32_t)v >= 0x190000) goto farther;
        GO(at == 0x1C04 ? 0x1C2C : at == 0x1D48 ? 0x1D70 : 0x22AC);
    case 0x1C38: case 0x1D7C: case 0x22B8:
farther:
        v = get(O_NEAR);
        if (at == 0x22B8 || at == 0x2284) { push(0xABE000 < (int32_t)v); GO(0x22E0); }
        if ((int32_t)v >= 0x36B000) {
            if (at == 0x1D7C || at == 0x1D48) GO(0x1DA4);
            push(0xABE000 < (int32_t)v);
            GO(0x1C78);
        }
        GO(at == 0x1C38 || at == 0x1C04 ? 0x1C94 : 0x1DBC);
    case 0x1EA4: case 0x224C:
        v = get(O_PICTURES) + 0x100;
        put(O_PICTURES, (int32_t)v >= PAL(0x3000, 0x2800) ? 0 : v);
        GO(at == 0x1EA4 ? 0x1ED4 : 0x227C);
    case 0x2360:
        if (get(O_PATH_END) == get(O_ON_PATH) || get(O_PATH_END) == get(O_ON_PATH) + 1) GO(0x2394);
        GO(0x245C);
    case 0x2420: case 0x2440: GO(0x2394);
    case 0x24E8: case 0x2508: GO(0x245C);
    }
    (void)y;
}

/* It goes at the hero: which side he is on, from the sum of two products over the way it faces. Two copies; the second also
 * clears its colour when it begins */
void chaser_goes(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const int second = at >= 0x1F58;
    uint32_t who, a, b, c, d, near_, far_, side, before;
    switch (at) {
    case 0x18BC: case 0x1F58:
        if (get(O_IS) & 0x20) { if (second) mem_w16(o + 0x20, 0); put(O_PATH_STEP, 0); }
        w32(OWN(0), 0); w32(OWN(1), 0); stack_moves(2);
        who = get(O_FOLLOWED);
        a = sar(r32(who + 0x60) - get(0x60), 8); b = sar(r32(who + 0x68) - get(0x68), 8);
        put(O_MORE, 0);
        w32(OWN(0), a); w32(OWN(2), 0); w32(OWN(1), b); w32(OWN(3), 0);
        stack_moves(2);
        w32(R[S6], 0u - get(0x70)); stack_moves(1);
        GO(second ? 0x2010 : 0x1970);
    case 0x1978: case 0x2018:
        w32(R[S6], 0u - get(0x70)); stack_moves(1);
        GO(second ? 0x2038 : 0x1998);
    case 0x19A0: case 0x2040:
        a = r32(OWN(2)); b = r32(OWN(1)); c = r32(OWN(3)); d = r32(OWN(0));
        near_ = sar(b * a - d * c, 4);        /* a0 */
        far_ = sar(b * c + d * a, 4);         /* a3 */
        side = r32(get(O_FOLLOWED) + 0x64) - get(0x64);
        before = size_of(side) + size_of(far_);
        put(0xA4, near_); put(0x9C, far_); put(0xA0, side); put(O_NEAR, before);
        stack_moves(-2);
        if ((int32_t)before < 0xED800) {
            const uint32_t x = sar(far_, 8), z = sar(side, 8), sum = x * x + z * z;
            w32(OWN(0), x);
            put(O_NEAR, sum);
            if ((int32_t)sum <= 0x371590) {
                const uint32_t dir = (int32_t)near_ >= 0 ? 1 : 0u - 1;
                const uint32_t was = get(O_PATH_STEP);
                w32(OWN(1), dir);
                if (was && was != dir) put(O_MORE, 1);
                put(O_PATH_STEP, dir);
            } else put(O_PATH_STEP, 0);
        } else put(O_PATH_STEP, 0);
        a = get(O_MORE);
        stack_moves(-2);
        if (second) GO(0x21C4);
        if (!a) DONE;
        GO(0x1B30);
    case 0x1B40: DONE;
    }
}

/* The rest: how it begins, how the hero's distance is kept in step, and its colour from how near he is */
void chaser_ends(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, x;
    switch (at) {
    case 0x2544:
        if (get(O_IS) & 0x20) GO(0x2560);
        aim(o); GO(0x2598);
    case 0x2568: put(O_ON_PATH, pop()); aim(o); GO(0x2598);
    case 0x25A0: v = r32(TOP); w32(TOP, (int32_t)v >= 0xBB8000); put(0xE4, v); GO(0x25C4);
    case 0x25CC: push((int32_t)get(0xE4) < 0xABE000); GO(0x25F4);
    case 0x2658:
        if (!get(0x134)) { aim(o); GO(0x27B4); }
        put(O_PICTURES, 0);
        aim(o); GO(0x2690);
    case 0x2760: case 0x2780: aim(o); GO(0x2690);
    case 0x2884: case 0x28A4: aim(o); GO(0x27B4);
    case 0x2698: case 0x27BC:
        x = (int32_t)r32(R[S6] - 4) < 0xABE000;
        put(O_MORE, x);
        stack_moves(-1);
        if (x) GO(at == 0x2698 ? 0x26C8 : 0x27EC);
        goto beyond;
    case 0x26D0: case 0x27F4:
        x = (int32_t)apart(r32(TOP)) < 0x356;
        stack_moves(-1);
beyond:
        if (at == 0x2698 || at == 0x27BC) x = 0;
        put(O_MORE, x);
        if (!x) { put(O_HOW, 0); GO(at == 0x2698 || at == 0x26D0 ? 0x2778 : 0x289C); }
        v = get(O_PICTURES) + 0x100;
        put(O_PICTURES, (int32_t)v >= PAL(0x2000, 0x1B00) ? 0 : v);
        GO(at == 0x2698 || at == 0x26D0 ? 0x2754 : 0x2878);
    case 0x2AC4: aim(o); GO(0x2AE4);
    case 0x2AEC:
        v = pop();
        put(O_NEAR, v);
        if ((int32_t)v >= 0xBB8000) GO(0x2B1C);
        if (0xABE000 < (int32_t)v) put(0x130, divide(sar(0xBB8000u - v, 8) << 12, 0xFA0));
        else if ((int32_t)v >= 0x190000) put(0x130, 0x1000);
        else if (0xFA000 < (int32_t)v) put(0x130, divide(sar(v + 0xFFF06000u, 8) << 12, 0x960));
        else GO(0x2BD0);
        __attribute__((fallthrough)); /* to the colour */
    case 0x2B24: case 0x2BD8:
        mem_w16(o + 0x20, 0x1000 - get(0x130));
        DONE;
    }
}
