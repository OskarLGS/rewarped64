/* Things that sway about a fixed place in a lane, in a level file (docs/11, "The code of the level files"): they take one of
 * the two slots the level keeps for such things, work out a swing from the picture count, move with it, tell the script
 * when something is near, and sweep through the pictures they show. This is the whole piece, written by hand
 * from piece 259BC2AFDCFE8AB6. */
#include "disc.h"
#include "stretch.h"

enum {
    O_SLOT = 0x160, O_NEAR = 0xD8, O_SWING = 0xDC, O_SHOWN_AT = 0xEC, O_FOLLOWED = 0x54, O_IS_NOW = 0xA8,
    O_HOME_X = 0x170, O_HOME_Y = 0x174, O_PULL = 0x178, O_LIFT = 0x17C,
    SLOT_A = 0xD8, SLOT_B = 0x1E0, SLOT_TELLS = 0xDC, LEVEL_THINGS = 0x58, LEVEL_CLOCK = 0x50,
};

static inline uint32_t remainder_of(uint32_t a, uint32_t b)
{
    if (!b || (a == 0x80000000u && b == 0xFFFFFFFFu)) return b ? 0u : a;
    return (uint32_t)((int32_t)a % (int32_t)b);
}
static inline int32_t magnitude(uint32_t v) { return (int32_t)v < 0 ? (int32_t)(0u - v) : (int32_t)v; }
/* A product kept to 8 bits of fraction */
static inline uint32_t times_256ths(uint32_t a, uint32_t b) { return sar(a * b, 8); }

/* Sums on the numbers kept in the frame: a swing is cut into its place in a turn (12 bits) and what is left of it */
void swayer_arc(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w, x;
    switch (at) {
    case 0x000:
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0);
        stack_moves(3);
        v = get(0x8C); w = get(0x84);
        w32(OWN(3), v); w32(OWN(4), w); w32(OWN(5), 0);
        stack_moves(3);
        GO(0x50);
    case 0x058:
        v = r32(TOP);
        w32(TOP, sar(r32(OWN(3)), 8));
        w32(OWN(1), v & 0xFFF);
        w32(OWN(5), 0u - v);
        GO(0x88);
    case 0x090:
        v = r32(TOP); w = r32(R[S6] - 8);
        x = sar(w * v, 4);
        w32(R[S6] - 4, sar(r32(OWN(4)), 8));
        w32(R[S6] - 8, x);
        GO(0xC4);
    case 0x0CC:
        v = r32(TOP); w = r32(R[S6] - 8);
        x = sar(w * v, 4);
        w32(OWN(6), r32(R[S6] - 12) - x);
        stack_moves(-2);
        GO(0x108);
    case 0x110:
        v = r32(TOP) & 0xFFF;
        put(0x6C, 0u - v);
        w = r32(OWN(1));
        put(0x74, w); put(0x70, w);
        stack_moves(-8);
        DONE;
    }
    DONE;
}

/* What is left in the level's two slots: the first one filled counts, and what the level is told depends on how many */
static inline void tell_the_level(uint32_t level)
{
    if (r32(level + SLOT_A)) w32(level + SLOT_TELLS, r32(level + SLOT_B) ? 0x200 : 0x100);
    else if (r32(level + SLOT_B)) {
        w32(level + SLOT_A, r32(level + SLOT_B)); w32(level + SLOT_B, 0); w32(level + SLOT_TELLS, 0x100);
    } else w32(level + SLOT_TELLS, 0);
}

/* Taking a slot of the level, giving it back, and a bit of the level's word of lanes kept by the script */
void swayer_slots(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t level, v, bits;
    switch (at) {
    case 0x148:
        if (get(O_SLOT)) DONE;
        level = r32(R[FP] + LEVEL_THINGS);
        if (!r32(level + SLOT_A)) { w32(level + SLOT_A, o); put(O_SLOT, 1); }
        else if (!r32(level + SLOT_B)) { w32(level + SLOT_B, o); put(O_SLOT, 1); }
        if (get(O_SLOT)) tell_the_level(level);
        DONE;
    case 0x23C:
        if (!get(O_SLOT)) DONE;
        level = r32(R[FP] + LEVEL_THINGS);
        put(O_SLOT, 0);
        if (r32(level + SLOT_A) == o) w32(level + SLOT_A, 0);
        if (r32(level + SLOT_B) == o) w32(level + SLOT_B, 0);
        tell_the_level(level);
        DONE;
    case 0x31C:
        if (!get(0x154)) GO(0x380);
        GO(0x334);
    case 0x33C:
        level = r32(R[FP] + LEVEL_THINGS);
        v = get(0x154);
        bits = (int32_t)v >= 0 ? 1u << (v & 31) : sar(1, (0u - v) & 31);
        w32(level + 0x1F8, r32(level + 0x1F8) | bits);
        put(0xB8, 0);
        DONE;
    case 0x388:
        DONE;
    }
    DONE;
}

/* Going through the pictures it shows, one after the other until past the last */
static inline void sweep_on(uint32_t o, uint32_t base, uint32_t again, uint32_t done)
{
    const uint32_t next = get(O_SHOWN_AT) + 0x100;
    if ((int32_t)next < 0xB01) { push(next); GO(again); }
    GO(done);
}

void swayer_shows(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x394: put(0xAC, 0x11); GO(0x3A4);
    case 0x3AC:
        put(O_SHOWN_AT, 0xFFFFFF00u);
        push(get(O_SHOWN_AT) + 0x100); GO(0x3D4);
    case 0x3DC: sweep_on(o, base, 0x3D4, 0x3A4); return;
    case 0x770: GO(0x77C);
    case 0x784:
        put(O_SHOWN_AT, 0xFFFFFF00u);
        push(get(O_SHOWN_AT) + 0x100); GO(0x7AC);
    case 0x7B4: sweep_on(o, base, 0x7AC, 0x77C); return;
    }
    DONE;
}

/* The swing: where it is in a turn of 39 pictures sets how far it is from its home, and when it is by what it follows */
void swayer_swings(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w, a, b, c, d, level, near_all;
    int32_t away;
    switch (at) {
    case 0x408:
        if (get(O_IS_NOW) & 0x20) { put(O_HOME_X, get(0x64)); put(O_HOME_Y, get(0x60)); }
        if (!get(O_SLOT)) GO(0x444);
        __attribute__((fallthrough));
    case 0x44C:
        v = get(O_SWING);
        a = (v & 0x1F) << 6;
        put(O_NEAR, a);
        if ((int32_t)a > 0x400) put(O_NEAR, 0x800 - a);
        w = get(O_NEAR) - 0x200;
        b = ((v + 7) & 0x1F) << 6;
        put(0x6C, w); put(O_NEAR, b);
        if ((int32_t)b > 0x400) put(O_NEAR, 0x800 - b);
        away = (int32_t)(get(O_NEAR) - 0x200);
        a = get(O_HOME_X); b = get(0x64);
        put(O_NEAR, (uint32_t)away);
        if (((away > 0) && (int32_t)b < (int32_t)a) || ((away < 0) && (int32_t)a < (int32_t)b) || b == a) GO(0x524);
        GO(0x54C);
    case 0x52C:
        put(O_PULL, 0xA000 + r32(TOP)); stack_moves(-1);
        GO(0x54C);
    case 0x554:
        v = get(O_PULL);
        w = times_256ths(r32(TOP), sar(v, 4));
        a = get(O_HOME_X) + w;
        level = r32(R[FP] + LEVEL_CLOCK);
        b = times_256ths(remainder_of(level, PAL(0x27, 0x20)), PAL(0x6906, 0x7E07));
        put(0x64, a); put(O_NEAR, b);
        stack_moves(-1);
        if ((int32_t)b > 0x800) put(O_NEAR, 0x1000 - b);
        away = (int32_t)(get(O_NEAR) - 0x400);
        c = get(O_HOME_Y); d = get(0x60);
        put(O_NEAR, (uint32_t)away);
        if (((away > 0) && (int32_t)d < (int32_t)c) || ((away < 0) && (int32_t)c < (int32_t)d) || d == c) GO(0x634);
        GO(0x65C);
    case 0x63C:
        put(O_LIFT, 0x5000 + r32(TOP)); stack_moves(-1);
        GO(0x65C);
    case 0x664:
        put(0x60, get(O_HOME_Y) + times_256ths(r32(TOP), sar(get(O_LIFT), 4)));
        stack_moves(-1);
        GO(0x6A4);
    case 0x6AC:
        v = r32(TOP); w = get(0x70);
        level = get(O_FOLLOWED);
        a = r32(level + 0x60); b = r32(level + 0x68); c = r32(level + 0x64);
        near_all = magnitude(get(0x60) - a) < 0x1E000 && magnitude(get(0x68) - b) < 0x1E000 && magnitude(get(0x64) - c) < 0x25800;
        w32(R[S6] - 4, get(0x58) | near_all);
        put(0x94, v); put(0x74, w);
        GO(0x764);
    }
    DONE;
}

/* ---- Second part: the same kind of thing when it is pushed from the one it follows, with a ring of settings ---- */

enum { O_RING_AT = 0x184, O_RING_STEP = 0x188, O_RING_TURN = 0x18C, O_RING_BIG = 0x190, O_RING_FROM = 0x194, O_RING_NOW = 0x198 };

/* Where it starts from: the one it follows is a fixed height above it, and what is between them is kept in the frame */
void pushed_start(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w, x, who, dx, dy, dz;
    switch (at) {
    case 0x7E0:
        if (get(O_IS_NOW) & 0x20) GO(0x7FC);
        goto ring_now;
    case 0x804:
        v = get(O_SWING); who = get(O_FOLLOWED);
        dx = get(0x60) - r32(who + 0x60);
        dy = get(0x64) - (r32(who + 0x64) + 0x12C00);
        dz = get(0x68) - r32(who + 0x68);
        put(0x15C, v); put(0x168, 0x12C00); put(0xAC, 1);
        w32(OWN(1), dx); put(0x9C, dx); put(0xA0, dy);
        w32(OWN(0), dz); put(0xA4, dz); w32(OWN(2), 0);
        stack_moves(3);
        GO(0x890);
    case 0x898:
        v = r32(TOP);
        w32(TOP, sar(r32(OWN(0)), 8));
        put(O_RING_TURN, v & 0xFFF);
        w32(OWN(2), 0u - v);
        GO(0x8C8);
    case 0x8D0:
        v = r32(TOP); w = r32(R[S6] - 8);
        x = sar(w * v, 4);
        w32(R[S6] - 4, sar(r32(OWN(1)), 8));
        w32(R[S6] - 8, x);
        GO(0x904);
    case 0x90C:
        v = r32(TOP); w = r32(R[S6] - 8);
        x = sar(w * v, 4);
        w32(OWN(3), r32(R[S6] - 12) - x);
        stack_moves(-2);
        GO(0x948);
    case 0x950:
        v = r32(TOP) & 0xFFF;
        put(O_NEAR, 0);
        stack_moves(-5);
        put(O_RING_AT, (int32_t)v > 0x800 ? 0 : v);
        GO(0x990);
    case 0x998:
        v = r32(TOP);
        put(O_RING_FROM, v);
        stack_moves(-1);
        if ((int32_t)v < 0x25800) put(O_RING_FROM, 0x25800);
        put(O_RING_NOW, get(O_RING_FROM)); put(O_RING_STEP, get(O_RING_AT)); put(O_RING_BIG, PAL(0x238, 0x2AA));
    ring_now:
        if (!get(O_SLOT)) GO(0x9F0);
        __attribute__((fallthrough));
    case 0x9F8:
        if (get(O_RING_NOW) == get(O_RING_FROM)) GO(0xA1C);
        push2(get(O_RING_NOW), PAL(0x800, 0x999));
        GO(0xA60);
    case 0xA24:
        put(O_RING_NOW, 0x25800 + r32(TOP)); stack_moves(-1);
        push2(get(O_RING_NOW), PAL(0x800, 0x999));
        GO(0xA60);
    }
    DONE;
}

/* The ring: it turns round in steps of a 4096th of a turn, each step asked of the script, and drifts after the one it follows */
void pushed_ring(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, who, a, b, c, d, e, f, g, h;
    switch (at) {
    case 0xA68:
        v = r32(TOP);
        put(O_RING_FROM, v);
        stack_moves(-1);
        if (get(O_RING_AT) == get(O_RING_STEP)) {
            if (!((int32_t)(get(O_SWING) - get(0x15C)) < (int32_t)get(0x164))) GO(0xAC4);
            GO(0xAF4);
        }
        goto push_step;
    case 0xACC:
        v = r32(TOP); put(O_RING_STEP, v - 0x2AA); stack_moves(-1);
        goto push_step;
    case 0xAFC:
        v = r32(TOP); stack_moves(-1); put(O_RING_STEP, v - 0xAA);
    push_step:
        push2(get(O_RING_STEP), 0x200);
        GO(0xB34);
    case 0xB3C:
        v = r32(TOP);
        a = (get(O_RING_TURN) + get(O_RING_BIG)) & 0xFFF;
        w32(R[S6], PAL(9, 11)); w32(R[S6] - 4, PAL(0x9F, 0xBF));
        put(O_RING_AT, v); put(O_RING_TURN, a);
        stack_moves(1);
        GO(0xB7C);
    case 0xB84:
        v = r32(TOP); a = get(0x60); b = get(0x64); c = get(0x68);
        put(O_RING_BIG, v);
        w32(OWN(0), a); w32(OWN(1), b); w32(OWN(2), c);
        stack_moves(2);
        d = get(O_RING_AT); e = get(O_RING_TURN); who = get(O_FOLLOWED);
        f = r32(who + 0x60); g = r32(who + 0x64) + get(0x168); h = r32(who + 0x68);
        w32(R[S6] + 4, 0); w32(R[S6], 0);
        put(0x90, 0u - d); put(0x98, e); put(0x94, e); put(0x9C, f); put(0xA0, g); put(0xA4, h);
        stack_moves(2);
        GO(0xC18);
    case 0xC20:
        who = get(O_FOLLOWED);
        a = get(0x60) + sar(r32(who + 0x84), 3);
        b = get(0x64) + sar(r32(who + 0x88), 5);
        c = get(0x68) + sar(r32(who + 0x8C), 3);
        d = sar(a - r32(OWN(0)), 2); e = sar(b - r32(OWN(1)), 2); f = sar(c - r32(OWN(2)), 2);
        put(0x64, r32(OWN(1)) + e); put(0x68, r32(OWN(2)) + f);
        put(0x84, d); put(0x88, e);
        put(0x60, r32(OWN(0)) + d); put(0x8C, f);
        GO(0xCCC);
    case 0xCD4:
        a = get(O_SWING) - get(0x15C);
        put(O_NEAR, a);
        stack_moves(-3);
        if (!((int32_t)a < (int32_t)get(0x164))) { push2(0x3E800, PAL(0x2EAA, 0x3800)); GO(0xD2C); }
        goto test_near;
    case 0xD34:
        v = r32(TOP); stack_moves(-1); put(0x168, v);
    test_near:
        push(!((int32_t)get(O_NEAR) < (int32_t)get(0x140)));
        GO(0xD6C);
    case 0xD78: GO(0xD84);
    case 0xD8C:
        put(O_SHOWN_AT, 0xFFFFFF00u);
        push(get(O_SHOWN_AT) + 0x100); GO(0xDB4);
    case 0xDBC:
        v = get(O_SHOWN_AT) + 0x100;
        if ((int32_t)v < 0xB01) { push(v); GO(0xDB4); }
        GO(0xD84);
    }
    DONE;
}

/* ---- Third part: where it is pulled to, and the settings it is given at the start ---- */

static inline uint32_t divide(uint32_t a, uint32_t b)
{
    if (!b) return (int32_t)a < 0 ? 1u : 0xFFFFFFFFu;
    if (a == 0x80000000u && b == 0xFFFFFFFFu) return a;
    return (uint32_t)((int32_t)a / (int32_t)b);
}
static inline int32_t gap_of(uint32_t a) { return magnitude(a); }

/* Pulled towards the one it follows or, at a distance, back to where it was: what the sums are made from is kept in the frame */
void ringed_pull(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, c, d, e, who, hold, dx, dz;
    switch (at) {
    case 0x0DE8:
        if (get(O_IS_NOW) & 0x20) GO(0xE04);
        goto frame_start;
    case 0x0E0C:
        if (!get(0xD4)) {
            who = get(O_FOLLOWED); put(0x16C, r32(who + 0x64));
        } else {
            v = get(0xA0); who = get(O_FOLLOWED); a = r32(who + 0x64);
            b = v - a;
            put(0x16C, v); put(O_NEAR, b);
            if ((int32_t)b > 0) { if (0x64000 < (int32_t)b) put(0x16C, a); }
            else if ((int32_t)b < -0x32000) put(0x16C, a);
        }
        put(0x170, get(0x64) - get(0x16C));
        put(0x180, PAL(0x8555, 0xA000));
        hold = get(0x144);
        if (hold) {
            if (get(0x158)) { if ((int32_t)get(0x148) < (int32_t)get(0x60)) hold = 0; }
            else {
                if ((int32_t)get(0x68) < (int32_t)get(0x150)) hold = 0;
                if (0x5DC000 < (int32_t)(get(0x68) - get(0x150))) hold = 0;
            }
        }
        put(0x144, hold);
        if (get(0x158)) {
            if (!hold) {
                who = get(O_FOLLOWED);
                a = r32(who + 0x60) + 0x1F4000; b = r32(who + 0x64); c = r32(who + 0x68) + 0x177000;
                put(0x148, a); put(0x14C, b); put(0x150, c);
            }
        } else if (!hold) {
            who = get(O_FOLLOWED);
            a = r32(who + 0x60); b = r32(who + 0x64); c = r32(who + 0x68) - 0x1F4000;
            put(0x148, a); put(0x14C, b); put(0x150, c);
        }
    frame_start:
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0);
        stack_moves(3);
        d = get(0x148) - get(0x60); e = get(0x150) - get(0x68);
        a = gap_of(d) + gap_of(e);
        w32(R[S6], !((int32_t)(get(0x180) << 1) < (int32_t)a));
        w32(OWN(0), d); w32(OWN(1), e);
        stack_moves(1);
        GO(0x1074);
    case 0x107C:
        goto shrink;
    case 0x1184:
        v = r32(TOP);
        put(0x170, v);
        w32(OWN(0), get(0x16C));
        GO(0x11A0);
    case 0x11A8:
        if (!get(0xD4)) put(0x16C, r32(OWN(0)));
        else {
            v = get(0xA0); a = r32(OWN(0)); b = v - a;
            put(0x16C, v); put(O_NEAR, b);
            if ((int32_t)b > 0) { if (0x64000 < (int32_t)b) put(0x16C, a + 0x2800); }
            else if ((int32_t)b < -0x4B000) put(0x16C, a - 0x2800);
        }
        a = get(0x16C) + get(0x170);
        b = get(0x64);
        c = sar(a - b, 3);
        dx = get(0x60) + get(0x84); dz = get(0x68) + get(0x8C);
        put(0x88, c); put(0x64, b + c); put(0x60, dx); put(0x68, dz);
        stack_moves(-1);
        GO(0x1298);
    }
    DONE;
shrink:
    /* both parts of the pull are brought under 0x8000 by dropping 6 bits at a time, then it is made a direction scaled by a size */
    for (;;) {
        v = r32(OWN(0)); a = r32(OWN(1));
        if (!(gap_of(v) >= 0x8000 || gap_of(a) >= 0x8000)) break;
        w32(OWN(0), sar(v, 6)); w32(OWN(1), sar(a, 6));
    }
    v = r32(OWN(0)); a = r32(OWN(1));
    b = gap_of(v) + gap_of(a);
    c = get(0x180);
    d = divide(sar(c, 8) * v, b) << 8;
    e = divide(sar(c, 8) * a, b) << 8;
    w32(R[S6] - 8, PAL(0x3555, 0x4000)); w32(R[S6] - 12, 0x19000);
    put(0x84, d); put(0x8C, e);
    stack_moves(-1);
    GO(0x117C);
}

/* The settings it is given at the start, and the sweep through its pictures three times over (a third of the way each) */
void ringed_setup(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x12A0: push2(PAL(0x14D55, 0x19000), PAL(0xB1C, 0x1000)); GO(0x12C4);
    case 0x12CC: put(0x180, r32(TOP)); stack_moves(-1); DONE;
    case 0x12EC: push(0); put(0xAC, 0x40); GO(0x130C);
    case 0x1314:
        put(O_SHOWN_AT, 0xFFFFFF00u);
        push(get(O_SHOWN_AT) + 0x100); GO(0x133C);
    case 0x1344:
        v = get(O_SHOWN_AT) + 0x100;
        if ((int32_t)v < 0xB01) { push(v); GO(0x133C); }
        v = r32(OWN(0)) + 0x100;
        w32(OWN(0), v);
        if ((int32_t)v < 0x300) GO(0x130C);
        stack_moves(-1);
        GO(0x1388);
    case 0x1390: put(0xE8, 0); GO(0x13A0);
    }
    DONE;
}

/* The slide it is given, sideways or forwards, and its turning round from what the script answers */
void ringed_slide(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x13AC:
        if (!(get(O_IS_NOW) & 0x20)) GO(0x14DC);
        if (get(0x158)) { put(0x88, 0x64000); put(0x84, 0x271000); GO(0x13F0); }
        put(0x88, 0x64000); put(0x8C, 0xFFD8F000u); GO(0x1474);
    case 0x13F8:
        v = 0x64000 + r32(TOP);
        put(0x8C, 0u - v); stack_moves(-1);
        GO(0x1420);
    case 0x1428:
        v = r32(TOP); stack_moves(-1);
        if (v) put(0x8C, 0u - get(0x8C));
        GO(0x14DC);
    case 0x147C:
        v = 0x64000 + r32(TOP);
        put(0x84, v); stack_moves(-1);
        GO(0x14A0);
    case 0x14A8:
        v = r32(TOP); stack_moves(-1);
        if (v) put(0x84, 0u - get(0x84));
        GO(0x14DC);
    }
    DONE;
}

/* ---- Fourth part: riding on its maker and the push it gives ---- */

/* It sits where what made it sits, a swing of 15 pictures sets how far over it leans, and the push it gives is worked out from
 * how far it is from the middle of the lane */
void swayer_rides(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, c, d, e, f, who;
    switch (at) {
    case 0x1580:
        if (get(O_IS_NOW) & 0x20) { put(0x6C, 0); put(0x70, 0); put(0x74, 0); }
        who = get(0x50);
        a = r32(who + 0x60); b = r32(who + 0x64); c = r32(who + 0x68);
        put(0x60, a); put(0x64, b); put(0x68, c);
        GO(0x15D4);
    case 0x15DC:
        who = get(0x50);
        v = r32(who + 0x118);
        a = divide(0x1000 * remainder_of(r32(R[FP] + 0x50), PAL(0xF, 0xC)), PAL(0xF, 0xC));
        put(0x118, v); put(0x1AC, a);
        stack_moves(-1);
        if (!((int32_t)a < 0x800)) put(0x1AC, 0x1000 - a);
        a = get(0x1AC) + 0x800;
        who = r32(R[FP] + LEVEL_THINGS);
        b = sar(get(0x60) - r32(who + 0x94), 8);
        c = sar(get(0x68) - r32(who + 0x9C), 8);
        d = 0u - r32(who + 0xA4);
        put(0x1B0, 0); put(0x1AC, a); put(0x1B4, 0);
        w32(OWN(0), b); w32(OWN(1), c); w32(OWN(3), 0); w32(OWN(2), d);
        stack_moves(4);
        GO(0x16C8);
    case 0x16D0:
        v = r32(TOP);
        w32(TOP, sar(r32(OWN(0)) * v, 4));
        GO(0x16F4);
    case 0x16FC:
        v = sar(r32(OWN(1)) * r32(TOP), 4);
        a = r32(R[S6] - 8) - v;
        put(O_NEAR, a); w32(OWN(3), a);
        stack_moves(-2);
        if ((int32_t)a >= 0) {
            b = a - 0x12C000; if ((int32_t)b < 0) b = 0;
            put(O_NEAR, b);
            if ((int32_t)b <= 0x15E000) put(0x1B4, divide(sar(0x15E000 - b, 8) * 0xA00, 0x15E0));
            b = a - 0x64000; if ((int32_t)b < 0) b = 0;
            put(O_NEAR, b);
            if ((int32_t)b <= 0x12C000) put(0x1B0, divide(sar(0x12C000 - b, 8) << 10, 0x12C0));
        }
        v = sar(a, 13);
        b = sar(get(0x1AC) * get(0x1B0), 12);
        c = sar(get(0x1AC) * get(0x1B4), 12);
        put(0x118, get(0x118) - v + 0x18);
        put(0x1B0, b); put(0x1B4, c);
        stack_moves(-4);
        if (b | c) GO(0x1880);
        DONE;
    case 0x188C:
        v = r32(TOP); a = 0u - get(0x60); b = a << 1;
        c = divide(b + sar(b, 2), 0xC);
        d = 0u - get(0x64); e = d << 1;
        f = divide(e + sar(e, 2), 0xC);
        stack_moves(-1);
        put(0x1B8, v); put(0x88, f); put(0x84, c);
        DONE;
    }
    DONE;
}

/* ---- Fifth part: copies of the maker (the lean it shows, the picture of the lane's kind) and the slow drift ---- */

static inline void copy_from(uint32_t o, uint32_t who, uint32_t more)
{
    const uint32_t a = r32(who + 0x60), b = r32(who + 0x64), c = r32(who + 0x68);
    uint32_t d = 0, e = 0, f = 0;
    if (more) { d = r32(who + 0x84); e = r32(who + 0x88); f = r32(who + 0x8C); }
    put(0x60, a); put(0x64, b); put(0x68, c);
    if (more) { put(0x84, d); put(0x88, e); put(0x8C, f); }
}

/* What the lane's kind (a hundred times a number from 1 to 8) says it shows, and how far it leans */
void swayer_copies(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, shown;
    switch (at) {
    case 0x1924:
        if (!(get(O_IS_NOW) & 0x20)) { copy_from(o, get(0x50), 1); GO(0x1B34); }
        GO(0x1944);
    case 0x194C:
        a = get(0x1C0);
        put(0x1BC, 0);
        w32(OWN(0), a);
        put(0x120, (get(0x120) & 0xFFFFFF00u) | 6);
        stack_moves(1);
        shown = 0;
        if (!a) shown = 0x40E;
        else switch (a) {
        case 0x100: case 0x200: shown = 0x103; put(0x1BC, 1); break;
        case 0x300: shown = 0x207; break;
        case 0x400: shown = 0x103; break;
        case 0x500: shown = 0x81; break;
        case 0x600: shown = 0x103; break;
        case 0x700: shown = 0x40E; break;
        case 0x800: shown = 0x207; break;
        }
        if (shown) { put(0x78, shown); put(0x7C, shown); }
        stack_moves(-1);
        copy_from(o, get(0x50), 1);
        GO(0x1B34);
    case 0x1B3C:
        put(0x1B0, r32(TOP)); stack_moves(-1);
        GO(0x1B58);
    case 0x1B60:
        v = r32(TOP);
        a = get(0x1B0);
        put(0x1B8, v); put(0x118, r32(get(0x50) + 0x118));
        stack_moves(-1);
        if (a) {
            const uint32_t keep = get(0x1C4);
            const uint32_t x = get(0x60) + sar(get(0x84) * keep, 8);
            const uint32_t y = get(0x64) + sar(get(0x88) * keep, 8);
            put(0x60, x); put(0x64, y);
            if (get(0x1BC)) put(0x74, v + 0x200);
            mem_w16(o + 0x20, 0x1000 - a);
        }
        DONE;
    case 0x1C34:
        if (!(get(O_IS_NOW) & 0x20)) { copy_from(o, get(0x50), 0); GO(0x1CA8); }
        GO(0x1C54);
    case 0x1C5C:
        put(0x78, 0x40E); put(0x7C, 0x40E);
        put(0x120, (get(0x120) & 0xFFFFFF00u) | 6);
        copy_from(o, get(0x50), 0);
        GO(0x1CA8);
    case 0x1CB0:
        v = r32(TOP);
        put(0x1B4, v); put(0x118, r32(get(0x50) + 0x118));
        stack_moves(-1);
        if (v) mem_w16(o + 0x20, 0x1000 - v);
        DONE;
    }
    DONE;
}

/* The slow drift: a speed that eases off a thirtieth at a time towards a wanted one, and moves it along */
void swayer_drifts(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, c, d;
    switch (at) {
    case 0x1D54:
        w32(OWN(0), get(0x60)); w32(OWN(1), get(0x64)); w32(OWN(2), get(0x68));
        stack_moves(3);
        GO(0x1D80);
    case 0x1D88:
        if ((int32_t)get(O_SWING) < (int32_t)get(0x1A4)) goto speed;
        GO(0x1DAC);
    case 0x1DB4:
        a = divide(r32(TOP) + 0x16800, PAL(0x1E, 0x19));
        put(0x1A0, get(0x1A0) + a);
        stack_moves(-1);
        GO(0x1DF4);
    case 0x1DFC:
        v = r32(TOP) + PAL(6, 5);
        a = get(O_SWING) + v;
        stack_moves(-1);
        put(0x1A4, a);
    speed:
        w32(OWN(3), get(0x19C));
        stack_moves(1);
        b = get(0x19C); c = get(0x1A0);
        if (c | (b == 0)) {
            d = c - divide(b, PAL(0x1E, 0x19));
            a = b + d;
            put(0x19C, a); put(0x1A0, d);
            if ((int32_t)r32(OWN(3)) >= 0) { if ((int32_t)a <= 0) put(0x1A0, d - sar(d, 3)); }
            else if ((int32_t)a >= 0) put(0x1A0, d - sar(d, 3));
        }
        put(0x64, get(0x64) + get(0x19C) + 0xF000);
        stack_moves(-1);
        if (get(0x1A8)) GO(0x1F54);
        GO(0x1F14);
    case 0x1F1C:
        v = sar(r32(TOP) * get(0x194), 12);
        stack_moves(-1);
        put(0x60, get(0x60) + v);
        GO(0x1F54);
    case 0x1F5C:
        v = sar(r32(TOP) * get(0x194), 12);
        a = get(0x68) + v;
        b = (get(0x18C) + PAL(0x88, 0xA3)) & 0xFFF;
        w32(R[S6], PAL(0x400, 0x4CC)); w32(R[S6] - 4, get(0x198));
        put(0x68, a); put(0x18C, b);
        stack_moves(1);
        GO(0x1FB8);
    }
    DONE;
}

/* ---- Sixth part: the ends of the drift, and the waiting states ---- */

/* It eases from where it is to where the frame says in four goes, keeping the speed that it gets */
void swayer_ends(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, x, y, z, dx, dy, dz;
    switch (at) {
    case 0x1FC0:
        v = r32(TOP);
        x = r32(OWN(0)); y = r32(OWN(1)); z = r32(OWN(2));
        dx = sar(get(0x60) - x, 2); dy = sar(get(0x64) - y, 2); dz = sar(get(0x68) - z, 2);
        put(0x194, v);
        put(0x64, y + dy); put(0x84, dx); put(0x68, z + dz);
        put(0x88, dy); put(0x60, x + dx); put(0x8C, dz);
        stack_moves(-1);
        GO(0x2038);
    case 0x2044: put(0xAC, 0); GO(0x2054);
    case 0x205C:
        put(O_SHOWN_AT, 0xFFFFFF00u);
        push(get(O_SHOWN_AT) + 0x100); GO(0x2084);
    case 0x208C: sweep_on(o, base, 0x2084, 0x2054); return;
    }
    DONE;
}

/* Waiting for what it follows to come within reach, then for the count to run out */
void swayer_waits(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, who;
    switch (at) {
    case 0x20B8:
        if (get(O_IS_NOW) & 0x20) { put(0xF4, 0); put(0x1A8, 0); }
        if (!get(O_SLOT)) GO(0x20F4);
        __attribute__((fallthrough));
    case 0x20FC:
        who = get(O_FOLLOWED);
        push((int32_t)(get(0x60) - r32(who + 0x60)) < 0x5DC00);
        GO(0x2134);
    case 0x2144: put(0xAC, 0x2805); GO(0x2154);
    case 0x215C:
        put(O_SHOWN_AT, 0xFFFFFF00u);
        push(get(O_SHOWN_AT) + 0x100); GO(0x2184);
    case 0x218C: sweep_on(o, base, 0x2184, 0x2154); return;
    case 0x21B8:
        if (get(O_IS_NOW) & 0x20) {
            a = get(0x1A0);
            put(0x90, 0x1000); put(0x124, 0x800); put(0x1A8, 1); put(0x1A0, a + PAL(0x1955, 0x1E66));
        }
        a = sar(0x580 * r32(R[FP] + 0x54), 10) + get(0xF4);
        b = get(0xF8);
        put(0xF4, a);
        if (!((int32_t)a < (int32_t)b)) put(0xF4, b - 1);
        GO(0x2240);
    case 0x2248:
        v = get(0xF8) - 1;
        push(!((int32_t)get(0xF4) < (int32_t)v));
        GO(0x2278);
    case 0x2284:
        put(0xAC, 0); put(0x1A8, 0); put(0x198, 0x19000);
        GO(0x22A8);
    case 0x22B0:
        put(O_SHOWN_AT, 0xFFFFFF00u);
        push(get(O_SHOWN_AT) + 0x100); GO(0x22D8);
    case 0x22E0: sweep_on(o, base, 0x22D8, 0x22A8); return;
    case 0x230C: GO(0x2314);
    }
    DONE;
}
