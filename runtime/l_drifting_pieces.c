/* Pieces that drift round the one that made them, pushed about by it and by the turns of the camera (docs/11, "The code of
 * the level files"). Each keeps what it has to do in a few words of its own (0x16C counts it down, 0x174 holds it off), takes
 * the owner's place and speed, and bounces within the room it is given. The piece is in two level files. Written by hand
 * from piece 22D28C5F1805F85A. */
#include "disc.h"
#include "stretch.h"

enum { O_OWNER = 0x54, O_FLAG = 0xD4, O_COUNT = 0x16C, O_HOLD = 0x174, G_ANGLE = 0xA4 };

/* The difference of two angles, of 4,096 to the turn, within half a turn either way */
static inline uint32_t angle_diff(uint32_t a, uint32_t b) { return sar((a << 20) - (b << 20), 20); }


/* The turn that goes with the swing: its pace comes a share of the way to what is aimed at, kept in `slot` (the stack's
 * word or the object's own), and its place along the way is kept within a limit */
static void settle_turn(uint32_t o, uint32_t v, uint32_t slot, int quarter, int masked)
{
    uint32_t a, b, c, t;
    a = sar(angle_diff(r32(slot), get(0x70)), 3);
    b = get(0x70);
    put(0xA4, 0); put(0x9C, v);
    w32(slot, a);
    stack_moves(-5);
    if (PAL(0x22, 0x28) < (int32_t)size_of(a)) w32(slot, (int32_t)a >= 0 ? PAL(0x22, 0x28) : 0u - PAL(0x22, 0x28));
    c = r32(slot);
    t = get(0x74);
    put(0x70, b + c);
    put(0x74, t + sar(c * PAL(0x1E, 0x19) - t, 5));
    b = get(0x6C);
    a = sar(angle_diff(v, b), quarter ? 2 : 3);
    put(0x9C, a);
    if (PAL(0x16, 0x1B) < (int32_t)size_of(a)) put(0x9C, (int32_t)a >= 0 ? PAL(0x16, 0x1B) : 0u - PAL(0x16, 0x1B));
    b += get(0x9C);
    if (masked) b &= 0xFFF;
    w32(R[S6] + 4, 0); w32(R[S6], 0);
    put(0x6C, b);
    stack_moves(2);
}

/* The first few stretches: put in the room, the speed of the owner, and the first turn */
void drift_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, ow, d1, d2, d3;
    switch (at) {
    case 0x000: w32(OWN(0), 0); w32(OWN(1), 0); stack_moves(2); GO(0x024);
    case 0x02C:
        a = 0x200 - r32(TOP);
        w32(OWN(0), a);
        stack_moves(-1);
        if ((int32_t)a >= 0) { if ((int32_t)a < 0x71) w32(OWN(0), 0x71); }
        else if (-0x71 < (int32_t)a) w32(OWN(0), 0xFFFFFF8Fu);
        w32(OWN(0), (game(G_ANGLE) + r32(OWN(0))) & 0xFFF);
        GO(0x0B4);
    case 0x0BC:
        w32(OWN(1), sar(r32(TOP) + 0x64000, 8));
        stack_moves(-1);
        GO(0x0E8);
    case 0x0F0: case 0x138:
        v = at == 0x0F0 ? 0x68 : 0x60;
        a = sar(r32(OWN(1)) * r32(TOP), 4);
        put(v, r32(get(O_OWNER) + v) + a);
        stack_moves(-1);
        GO(at == 0x0F0 ? 0x130 : 0x178);
    case 0x180:
        a = 0x3E800 - r32(TOP);
        ow = get(O_OWNER);
        v = r32(ow + 0x64);
        d1 = v + a;
        put(0x140, a); put(0x64, d1);
        stack_moves(-1);
        if ((int32_t)d1 < 0x190000 || 0x401000 < (int32_t)d1) { put(0x64, v - a); put(0x140, 0u - a); }
        put(0x6C, 0); put(0x70, (game(G_ANGLE) + 0x800) & 0xFFF); put(0x74, 0);
        stack_moves(-2);
        DONE;
    case 0x224:
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0); w32(OWN(3), 0); w32(OWN(4), 0);
        stack_moves(5);
        ow = get(O_OWNER);
        a = (r32(ow + 0x100) & 0x20) == 0 ? r32(ow + 0x108) == 0 : 0;
        put(O_FLAG, a);
        if (!a) goto not_yet;
        a = (int32_t)get(O_COUNT) >= 0;
        put(O_FLAG, a);
        if (!a) goto not_yet;
        v = get(0x114);
        a = (int32_t)v >= 3;
        put(O_FLAG, a);
        if (!a) goto not_yet;
        a = 3 < (int32_t)v;
        put(O_FLAG, a);
        if (!a) {
            a = get(0x178) == 0;
            put(O_FLAG, a);
            if (!a) { put(O_FLAG, 0); goto not_yet; }
        }
        v = get(O_COUNT) - 1;
        put(O_COUNT, v);
        if ((int32_t)v < 1) GO(0x344);
        goto owner_goes;
    not_yet:
        put(O_FLAG, 0);
        v = get(O_COUNT) + 1;
        put(O_COUNT, v);
        if ((int32_t)v >= 0) GO(0x7B8);
        goto done;
    case 0x34C:
        v = r32(TOP);
        stack_moves(-1);
        put(O_COUNT, 0u - v);
    owner_goes:
        ow = get(O_OWNER);
        w32(OWN(2), r32(ow + 0x60) + sar(r32(ow + 0x84), 2));
        w32(OWN(3), r32(ow + 0x64) + sar(r32(ow + 0x88), 2));
        w32(OWN(4), r32(ow + 0x68) + sar(r32(ow + 0x8C), 2));
        GO(0x3C8);
    case 0x3D0:
        w32(OWN(1), r32(TOP));
        stack_moves(-1);
        GO(0x3EC);
    case 0x3F4:
        v = r32(TOP);
        d1 = size_of(angle_diff(r32(OWN(1)), game(G_ANGLE)));
        w32(OWN(0), v);
        stack_moves(-1);
        if (!((int32_t)d1 < 0x201)) goto done;
        d2 = angle_diff(r32(OWN(1)), get(0x70));
        d3 = angle_diff(v, get(0x6C));
        w32(OWN(1), d2); w32(OWN(0), d3);
        if (!((int32_t)size_of(d2) < 0x156)) goto done;
        a = get(0x114) != 3;
        put(O_FLAG, a);
        if (!a) {
            a = (int32_t)get(0x110) <= 0x15E000;
            put(O_FLAG, a);
            if (!a) put(O_FLAG, 0);
        }
        if (!get(O_FLAG)) goto done;
        v = get(0xDC);
        if ((int32_t)(v - get(0x170)) >= PAL(0x4B, 0x3E)) put(O_HOLD, get(0x114) == 3 ? 5 : 6);
        put(0x170, v);
        if ((int32_t)r32(OWN(0)) < -0xA9) w32(OWN(0), 0xFFFFFF56u);
        if ((int32_t)r32(OWN(0)) >= 0xAA) w32(OWN(0), 0xAA);
        if ((int32_t)r32(OWN(1)) < -0xA9) w32(OWN(1), 0xFFFFFF56u);
        if ((int32_t)r32(OWN(1)) >= 0xAA) w32(OWN(1), 0xAA);
        d1 = r32(OWN(0)) + get(0x6C);
        d2 = r32(OWN(1)) + get(0x70);
        w32(R[S6], 0u - d1);
        w32(OWN(0), d1); w32(OWN(1), d2);
        stack_moves(1);
        GO(0x5F4);
    case 0x5FC:
        a = sar(r32(TOP) * PAL(0x215, 0x280), 4);
        w32(TOP, 0u - r32(OWN(0)));
        put(0x8C, a);
        GO(0x62C);
    case 0x634:
        a = sar(r32(TOP) * PAL(0x215, 0x280), 4);
        w32(TOP, sar(get(0x8C), 8));
        put(0x88, a);
        GO(0x664);
    case 0x66C:
        a = sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(R[S6] - 8, sar(get(0x8C), 8));
        put(0x84, a);
        stack_moves(-1);
        GO(0x6A8);
    case 0x6B0:
        a = sar(r32(R[S6] - 8) * r32(TOP), 4);
        v = get(0x84);
        w32(R[S6] + 0xC, get(0x18C)); w32(R[S6] + 8, get(O_HOLD)); w32(R[S6] + 4, a); put(0x8C, a);
        w32(R[S6], get(0x88)); w32(R[S6] - 4, v); w32(R[S6] - 8, 0);
        stack_moves(4);
        GO(0x708);
    case 0x710:
        v = get(O_HOLD);
        if ((int32_t)v > 0) {
            v -= 1;
            a = v == 0;
            put(O_FLAG, a);
            put(O_HOLD, v);
            if (a) {
                a = get(0x114) == 3;
                put(O_FLAG, a);
                if (!a) put(O_FLAG, 0);
            } else put(O_FLAG, 0);
            if (get(O_FLAG)) put(0x178, 1);
        }
        goto done;
    case 0x7C0:
        v = r32(TOP);
        stack_moves(-1);
        put(O_COUNT, v);
    done:
        stack_moves(-5);
        DONE;
    }
}

/* Where it starts from the owner's place, how it is thrown, and each turn of its flight: from the distance to the ground it
 * picks the way (up or down), then the speeds of its three directions and the turn that goes with them */
void drift_pushes(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, ow, t;
    switch (at) {
    case 0xA0C:
        if (get(0xA8) & 0x20) GO(0xA28);
        goto later_a;
    case 0xA30:
        v = r32(TOP);
        stack_moves(-1);
        GO(v ? 0xA4C : 0xA84);
    case 0xA54:
        a = r32(TOP) + 0xC8000;
        put(0x134, a);
        stack_moves(-1);
        goto the_place;
    case 0xA8C:
        a = r32(TOP) + 0x64000;
        stack_moves(-1);
    the_place:
        ow = get(O_OWNER);
        v = r32(ow + 0x64);
        b = get(0x64) - v;
        put(0x134, a); put(0x140, b); put(0x144, v + b); put(0x160, get(0xDC));
    later_a:
        if (get(0xA8) & 0x20) GO(0xB5C);
        GO(0xAF4);
    case 0xAFC:
        put(0x184, r32(TOP));
        stack_moves(-1);
        GO(0xB18);
    case 0xB20: case 0x1270:
        v = r32(TOP);
        a = get(0x60) + get(0x184);
        b = get(0x68) + v;
        stack_moves(-1);
        put(0x188, v); put(0x60, a); put(0x68, b);
        GO(at == 0xB20 ? 0xB5C : 0x12AC);
    case 0xB64:
        put(0x148, r32(TOP));
        w32(OWN(0), 0);
        GO(0xB80);
    case 0xB88:
        put(0x110, r32(TOP));
        stack_moves(1);
        ow = get(O_OWNER);
        a = 0x800 - size_of(angle_diff(r32(ow + 0x70), get(0x70)));
        b = PAL(0x4955, 0x5800) + sar(a * PAL(0xD55, 0x1000), 11);
        w32(OWN(1), a); w32(OWN(2), b);
        w32(R[S6], b); w32(R[S6] + 4, PAL(0xD55, 0x1000));
        stack_moves(2);
        GO(0xC1C);
    case 0xC24:
        put(0x104, r32(TOP));
        stack_moves(-3);
        GO(0xC40);
    case 0xC48:
        v = r32(TOP);
        a = (int32_t)get(0x110) >= (int32_t)get(0x134);
        w32(OWN(0), v);
        put(O_FLAG, a);
        stack_moves(-1);
        if (a) {
            a = (int32_t)size_of(angle_diff(v, get(0x70))) >= 0x400;
            put(O_FLAG, a);
            if (!a) put(O_FLAG, 0);
        } else put(O_FLAG, 0);
        if (!get(O_FLAG)) goto turn;
        GO(get(0x148) ? 0xCDC : 0xCF4);
    case 0xCE4: case 0xCFC:
    turn:
        w32(R[S6], (get(0xDC) << 4) & 0xFFF);
        w32(OWN(0), (game(G_ANGLE) + 0x800) & 0xFFF);
        stack_moves(1);
        GO(0xD40);
    case 0xD48:
        v = r32(TOP);
        a = r32(OWN(0)) + sar(0x9F * v, 12);
        ow = get(O_OWNER);
        t = (r32(ow + 0x100) & 0x20) == 0 ? r32(ow + 0x108) == 0 : 0;
        w32(OWN(0), a);
        stack_moves(-1);
        if (!t) goto its_speeds;
        b = r32(ow + 0x64) + get(0x140);
        put(0x144, b);
        a = (int32_t)get(0xDC) >= (int32_t)get(0x160);
        put(O_FLAG, a);
        if (!a) {
            a = (int32_t)b < 0x190000;
            put(O_FLAG, a);
            if (!a) {
                a = 0x401000 < (int32_t)b;
                put(O_FLAG, a);
                if (!a) put(O_FLAG, 0);
            }
        }
        if (!get(O_FLAG)) goto its_speeds;
        GO(0xE2C);
    case 0xE34:
        put(0x160, get(0xDC) + r32(TOP) + PAL(0x2D, 0x25));
        stack_moves(-1);
        GO(0xE60);
    case 0xE68:
        a = 0x7D000 - r32(TOP);
        ow = get(O_OWNER);
        v = r32(ow + 0x64);
        b = v + a;
        put(0x140, a); put(0x144, b);
        a = (int32_t)b < 0x190000;
        put(O_FLAG, a);
        stack_moves(-1);
        if (!a) {
            a = 0x401000 < (int32_t)b;
            put(O_FLAG, a);
            if (!a) put(O_FLAG, 0);
        }
        if (get(O_FLAG)) {
            a = 0u - get(0x140);
            put(0x140, a); put(0x144, r32(get(O_OWNER) + 0x64) + a);
        }
    its_speeds:
        ow = get(O_OWNER);
        w32(OWN(1), sar(r32(ow + 0x68) - get(0x68), 12));
        w32(OWN(3), 0);
        w32(OWN(2), sar(r32(ow + 0x60) - get(0x60), 8));
        stack_moves(3);
        GO(0xF64);
    case 0xF6C:
        v = r32(TOP);
        a = sar(r32(OWN(1)), 8);
        w32(TOP, a);
        put(0xA0, v & 0xFFF);
        w32(OWN(3), 0u - v);
        GO(0xF9C);
    case 0xFA4:
        a = sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(TOP, sar(r32(OWN(2)), 8));
        w32(R[S6] - 8, a);
        GO(0xFD8);
    case 0xFE0:
        a = r32(R[S6] - 0xC) - sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(OWN(4), a);
        stack_moves(-2);
        w32(R[S6], sar(get(0x64) - get(0x144), 8));
        stack_moves(1);
        GO(0x103C);
    case 0x1044: settle_turn(o, r32(TOP) & 0xFFF, OWN(0), 0, 0); GO(0x1194);
    case 0x11B0:
        if (get(0xA8) & 0x20) {
            const uint32_t g = r32(S_GAME);
            put(0x9C, r32(g + 0x94)); put(0xA4, r32(g + 0x9C));
            GO(0x11E4);
        }
        GO(0x1244);
    case 0x11EC:
        v = r32(TOP);
        ow = get(O_OWNER);
        a = r32(ow + 0x64);
        b = get(0x64) - a;
        stack_moves(-1);
        put(0x150, v); put(0x140, b); put(0x144, a + b); put(0x160, get(0xDC));
        if (get(0xA8) & 0x20) GO(0x12AC);
        GO(0x1244);
    case 0x124C:
        put(0x184, r32(TOP));
        stack_moves(-1);
        GO(0x1268);
    }
}

/* Swinging: the way round to the aim is chosen from the angle of the game's turn, and its three speeds taken from the owner */
void drift_swings(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, c, ow, t;
    switch (at) {
    case 0x12B4:
        put(0x148, r32(TOP));
        GO(0x12CC);
    case 0x12D4:
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0); w32(OWN(3), 0); w32(OWN(4), 0); w32(OWN(5), 0);
        stack_moves(6);
        put(0x9C, game(0x94)); put(0xA4, game(0x9C));
        GO(0x1330);
    case 0x1338:
        v = r32(TOP);
        put(0x5C, get(0x148));
        w32(OWN(0), v + 0x800);
        stack_moves(-1);
        GO(0x1364);
    case 0x136C:
        v = r32(TOP) + 0x800;
        a = size_of(angle_diff(game(G_ANGLE) + 0x800, r32(OWN(0))));
        w32(TOP, 0x155 < (int32_t)a);
        w32(OWN(1), v);
        GO(0x13C4);
    case 0x13D0:
        v = r32(TOP);
        a = size_of(angle_diff(v, r32(OWN(0))));
        b = size_of(angle_diff(game(G_ANGLE) + 0x800, r32(OWN(1))));
        w32(OWN(2), v);
        put(0xD8, a);
        stack_moves(-1);
        t = (int32_t)b < 0x201;
        if (t) t = (int32_t)a >= 0x6AA || (int32_t)a < 0x156;
        put(O_FLAG, t);
        GO(0x1494);
    case 0x149C:
        v = r32(OWN(0));
        w32(OWN(0), (int32_t)v >= (int32_t)r32(OWN(1)) ? v - 0x155 : v + 0x155);
        w32(OWN(3), sar(get(0x150), 8));
        GO(0x14E8);
    case 0x14F0:
        a = sar(r32(OWN(3)) * r32(TOP), 4);
        w32(OWN(4), a + r32(get(O_OWNER) + 0x60));
        stack_moves(-1);
        GO(0x1530);
    case 0x1538:
        a = sar(r32(OWN(3)) * r32(TOP), 4);
        ow = get(O_OWNER);
        b = a + r32(ow + 0x68);
        t = (r32(ow + 0x100) & 0x20) == 0 ? r32(ow + 0x108) == 0 : 0;
        w32(OWN(5), b);
        stack_moves(-1);
        if (!t) goto the_speeds;
        c = r32(ow + 0x64) + get(0x140);
        put(0x144, c);
        t = (int32_t)get(0xDC) >= (int32_t)get(0x160);
        put(O_FLAG, t);
        if (!t) {
            t = (int32_t)c < 0x190000;
            put(O_FLAG, t);
            if (!t) {
                t = 0x401000 < (int32_t)c;
                put(O_FLAG, t);
                if (!t) put(O_FLAG, 0);
            }
        }
        if (!get(O_FLAG)) goto the_speeds;
        GO(0x1620);
    case 0x1628:
        put(0x160, get(0xDC) + r32(TOP) + PAL(0x1E, 0x19));
        stack_moves(-1);
        GO(0x1654);
    case 0x165C:
        a = 0x7D000 - r32(TOP);
        put(0x140, a);
        stack_moves(-1);
        v = get(0x150);
        if ((int32_t)v <= 0x64000) GO(0x16A0);
        if ((int32_t)v >= 0x1C2000) GO(0x16EC);
        GO(0x1720);
    case 0x16A8:
        v = r32(TOP);
        put(0x150, get(0x150) + v);
        stack_moves(-1);
        goto lowers;
    case 0x16F4:
        v = r32(TOP);
        put(0x150, get(0x150) - v);
        stack_moves(-1);
        goto lowers;
    case 0x1728:
        a = 0x7D000 - r32(TOP);
        b = get(0x150) + a;
        stack_moves(-1);
        put(0x150, b);
    lowers:
        ow = get(O_OWNER);
        c = r32(ow + 0x64) + get(0x140);
        put(0x144, c);
        t = (int32_t)c < 0x190000;
        put(O_FLAG, t);
        if (!t) {
            t = 0x401000 < (int32_t)c;
            put(O_FLAG, t);
            if (!t) put(O_FLAG, 0);
        }
        if (get(O_FLAG)) {
            a = 0u - get(0x140);
            put(0x140, a); put(0x144, r32(get(O_OWNER) + 0x64) + a);
        }
    the_speeds:
        ow = get(O_OWNER);
        w32(OWN(6), r32(OWN(5)) - get(0x68));
        w32(OWN(7), r32(OWN(4)) - get(0x60));
        w32(OWN(8), 0);
        stack_moves(3);
        GO(0x1828);
    }
    (void)ow;
}

/* The same flight, in the next kind of body: how high above the ground decides how it rolls, then its speeds in turn */
void drift_goes(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, ow, t;
    switch (at) {
    case 0x1830:
        v = r32(TOP);
        a = sar(r32(OWN(6)), 8);
        w32(TOP, a);
        put(0xA0, v & 0xFFF);
        w32(OWN(8), 0u - v);
        GO(0x1860);
    case 0x1868:
        a = sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(TOP, sar(r32(OWN(7)), 8));
        w32(R[S6] - 8, a);
        GO(0x189C);
    case 0x18A4:
        a = r32(R[S6] - 0xC) - sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(OWN(9), a);
        stack_moves(-2);
        w32(R[S6], get(0x64) - get(0x144));
        stack_moves(1);
        GO(0x18FC);
    case 0x1904: settle_turn(o, r32(TOP) & 0xFFF, o + 0xA0, 0, 0); GO(0x1A54);
    case 0x1A64: case 0x1AA0: case 0x1AD8: case 0x1BD4:
        v = get(0x110);
        if (0x271000 <= (int32_t)v) { put(0x10C, 0); GO(0x1A98); }
        if (0x177000 <= (int32_t)v) { put(0x10C, 0); GO(0x1AD0); }
        a = sar(get(0x74) << 20, 20);
        put(0xD8, a);
        if (0x3F4 < (int32_t)size_of(a)) put(0xD8, (int32_t)a >= 0 ? 0x3F4 : 0xFFFFFC0Cu);
        v = get(0x10C);
        put(0x10C, v + sar(get(0xD8) - v, 3));
        GO(0x1B68);
    case 0x1B70:
        a = (sar(0u - get(0x10C) * PAL(0xB, 0xA), 10) + PAL(0xA, 0x8)) << 8;
        put(0xEC, a);
        if ((int32_t)a < 0) a = 0;
        put(0xEC, a);
        if (PAL(0x1400, 0x1100) < (int32_t)a) put(0xEC, PAL(0x1400, 0x1100));
        GO(0x1BCC);
    case 0x1BF8:
        if (get(0xA8) & 0x20) { put(0x114, get(0x114) + 1); GO(0x1C24); }
        goto check_c78;
    case 0x1C2C:
        v = r32(TOP);
        ow = get(O_OWNER);
        a = (int32_t)r32(ow + 0x88) / PAL(0x1E, 0x19);
        stack_moves(-1);
        put(0x134, v + 0x64000);
        put(0x144, r32(ow + 0x64) + (a << 3));
    check_c78:
        GO((get(0xA8) & 0x20) ? 0x1CFC : 0x1C94);
    case 0x1C9C:
        put(0x184, r32(TOP));
        stack_moves(-1);
        GO(0x1CB8);
    case 0x1CC0:
        v = r32(TOP);
        a = get(0x60) + get(0x184);
        b = get(0x68) + v;
        stack_moves(-1);
        put(0x188, v); put(0x60, a); put(0x68, b);
        GO(0x1CFC);
    case 0x1D04:
        put(0x110, r32(TOP));
        w32(OWN(0), 0); w32(OWN(1), 0);
        stack_moves(1);
        w32(R[S6], (int32_t)get(0x134) >= (int32_t)get(0x110));
        stack_moves(1);
        GO(0x1D50);
    case 0x1D58:
        w32(OWN(2), 0); w32(OWN(3), 0);
        stack_moves(2);
        ow = get(O_OWNER);
        a = 0x800 - size_of(angle_diff(r32(ow + 0x70), get(0x70)));
        b = PAL(0x4955, 0x5800) + sar(a * PAL(0xD55, 0x1000), 11);
        w32(OWN(3), b); w32(OWN(2), a);
        w32(R[S6], b); w32(R[S6] + 4, PAL(0xD55, 0x1000));
        stack_moves(2);
        GO(0x1DE4);
    case 0x1DEC:
        v = r32(TOP);
        ow = get(O_OWNER);
        a = r32(ow + 0x60) + (((int32_t)r32(ow + 0x84) / PAL(0x1E, 0x19)) << 3);
        b = r32(ow + 0x68) + (((int32_t)r32(ow + 0x8C) / PAL(0x1E, 0x19)) << 3);
        t = (r32(ow + 0x100) & 0x20) == 0 ? r32(ow + 0x108) == 0 : 0;
        put(0x104, v);
        w32(OWN(0), a); w32(OWN(1), b);
        stack_moves(-3);
        if (t) put(0x144, r32(ow + 0x64) + (((int32_t)r32(ow + 0x88) / PAL(0x1E, 0x19)) << 3));
        w32(OWN(2), b - get(0x68));
        w32(OWN(3), a - get(0x60));
        stack_moves(3);
        w32(OWN(4), 0);
        GO(0x1EE0);
    }
}

/* The next body's turn: much as before, the colour is chosen by the number the script gave it */
void drift_goes_on(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, ow;
    switch (at) {
    case 0x1EE8:
        v = r32(TOP);
        a = sar(r32(OWN(2)), 8);
        w32(TOP, a);
        put(0xA0, v & 0xFFF);
        w32(OWN(4), 0u - v);
        GO(0x1F18);
    case 0x1F20:
        a = sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(TOP, sar(r32(OWN(3)), 8));
        w32(R[S6] - 8, a);
        GO(0x1F54);
    case 0x1F5C:
        a = r32(R[S6] - 0xC) - sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(OWN(5), a);
        stack_moves(-2);
        w32(R[S6], get(0x64) - get(0x144));
        stack_moves(1);
        GO(0x1FB4);
    case 0x1FBC: settle_turn(o, r32(TOP) & 0xFFF, o + 0xA0, 1, 1); GO(0x2110);
    case 0x212C:
        if (get(0xA8) & 0x20) GO(0x2148);
        goto check_22c4;
    case 0x2150:
        v = r32(TOP);
        ow = get(O_OWNER);
        a = r32(ow + 0x64);
        b = get(0x64) - a;
        put(0x134, v + 0x64000); put(0x140, b); put(0x144, a + b);
        stack_moves(-1);
        GO(0x219C);
    case 0x21A4:
        v = r32(TOP);
        w32(OWN(0), v);
        if (v == 0) GO(0x21CC);
        if (v == 1) GO(0x2224);
        if (v == 2) GO(0x227C);
        goto pop_one;
    case 0x21D4: case 0x222C: case 0x2284:
        w32(TOP, sar((0xE66 + r32(TOP)) << 6, 8));
        GO(at == 0x21D4 ? 0x21F4 : at == 0x222C ? 0x224C : 0x22A4);
    case 0x2204: case 0x225C: case 0x22B4:
    pop_one:
        stack_moves(-1);
    check_22c4:
        if (!(get(0xA8) & 0x20)) GO(0x22E0);
        goto zeros;
    case 0x22E8:
        put(0x184, r32(TOP));
        stack_moves(-1);
        GO(0x2304);
    case 0x230C:
        v = r32(TOP);
        a = get(0x60) + get(0x184);
        b = get(0x68) + v;
        stack_moves(-1);
        put(0x188, v); put(0x60, a); put(0x68, b);
    zeros:
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0); w32(OWN(3), 0);
        w32(OWN(4), 0); w32(OWN(5), 0); w32(OWN(6), 0); w32(OWN(7), 0);
        stack_moves(8);
        GO(0x2394);
    case 0x239C:
        put(0x110, r32(TOP));
        w32(OWN(8), 0); w32(OWN(9), 0);
        stack_moves(1);
        ow = get(O_OWNER);
        a = 0x800 - size_of(angle_diff(r32(ow + 0x70), get(0x70)));
        b = PAL(0x4955, 0x5800) + sar(a * PAL(0xD55, 0x1000), 11);
        w32(OWN(9), b); w32(OWN(8), a);
        w32(R[S6], b); w32(R[S6] + 4, PAL(0xD55, 0x1000));
        stack_moves(2);
        GO(0x2430);
    case 0x2438:
        put(0x104, r32(TOP));
        stack_moves(-3);
        GO(0x2454);
    }
}

/* A further body: it is thrown from the owner's place along the angle the owner faces, and follows its aim from there */
void drift_other(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, c, ow, t;
    switch (at) {
    case 0x245C:
        v = r32(TOP);
        a = (int32_t)get(0x110) >= (int32_t)get(0x134);
        w32(OWN(4), v);
        put(O_FLAG, a);
        stack_moves(-1);
        if (a) {
            a = (int32_t)size_of(angle_diff(v, get(0x70))) >= 0x400;
            put(O_FLAG, a);
            if (!a) put(O_FLAG, 0);
        } else put(O_FLAG, 0);
        GO(0x24D0);
    case 0x24D8: w32(OWN(0), 0x4B0); GO(0x24E8);
    case 0x24F0:
        w32(OWN(1), sar(r32(OWN(0)) * r32(TOP), 4));
        stack_moves(-1);
        GO(0x251C);
    case 0x2524:
        a = sar(r32(OWN(0)) * r32(TOP), 4);
        ow = get(O_OWNER);
        b = r32(ow + 0x60) + a - get(0x60);
        c = r32(ow + 0x68) - r32(OWN(1)) - get(0x68);
        w32(R[S6], c); w32(R[S6] - 4, b);
        w32(OWN(0), a);
        stack_moves(1);
        GO(0x2594);
    case 0x259C:
        a = size_of(angle_diff(r32(TOP), r32(OWN(4))));
        b = r32(S_GAME);
        c = r32(b + 0x94) - get(0x60);
        t = r32(b + 0x9C) - get(0x68);
        w32(R[S6], t); w32(R[S6] - 4, c);
        w32(OWN(5), a);
        stack_moves(1);
        GO(0x2604);
    case 0x260C:
        w32(OWN(6), r32(TOP)); w32(OWN(0), 0xC80);
        stack_moves(-1);
        GO(0x262C);
    case 0x2634:
        w32(OWN(1), sar(r32(OWN(0)) * r32(TOP), 4));
        stack_moves(-1);
        GO(0x2660);
    case 0x2668:
        a = sar(r32(OWN(0)) * r32(TOP), 4);
        b = r32(S_GAME);
        c = r32(b + 0x94) + a - get(0x60);
        t = r32(b + 0x9C) - r32(OWN(1)) - get(0x68);
        w32(R[S6], t); w32(R[S6] - 4, c);
        w32(OWN(0), a);
        stack_moves(1);
        GO(0x26D8);
    case 0x26E0:
        v = r32(OWN(4));
        a = size_of(angle_diff(r32(TOP), v));
        if ((int32_t)r32(OWN(5)) < (int32_t)a) { w32(OWN(6), a); stack_moves(-1); w32(OWN(5), a); }
        else { w32(OWN(6), a); stack_moves(-1); }
        b = get(0x70);
        c = angle_diff(b, v);
        t = r32(OWN(5));
        w32(OWN(7), b);
        put(0xD8, c);
        if ((int32_t)size_of(c) < (int32_t)t) w32(OWN(7), (int32_t)c >= 0 ? v + t : v - t);
        ow = get(O_OWNER);
        t = (r32(ow + 0x100) & 0x20) == 0 ? r32(ow + 0x108) == 0 : 0;
        if (!t) goto its_speeds;
        a = r32(ow + 0x64) + get(0x140);
        put(0x144, a);
        if ((int32_t)a < 0x190000 || 0x401000 < (int32_t)a) GO(0x2808);
        goto its_speeds;
    case 0x2810:
        a = 0x3E800 - r32(TOP);
        ow = get(O_OWNER);
        v = r32(ow + 0x64);
        b = v + a;
        put(0x140, a); put(0x144, b);
        stack_moves(-1);
        if ((int32_t)b < 0x190000 || 0x401000 < (int32_t)b) { put(0x144, v - a); put(0x140, 0u - a); }
    its_speeds:
        ow = get(O_OWNER);
        w32(OWN(8), r32(ow + 0x68) - get(0x68));
        w32(OWN(9), r32(ow + 0x60) - get(0x60));
        w32(OWN(10), 0);
        stack_moves(3);
        GO(0x28C8);
    case 0x28D0:
        v = r32(TOP);
        a = sar(r32(OWN(8)), 8);
        w32(TOP, a);
        put(0xA0, v & 0xFFF);
        w32(OWN(10), 0u - v);
        GO(0x2900);
    case 0x2908:
        a = sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(TOP, sar(r32(OWN(9)), 8));
        w32(R[S6] - 8, a);
        GO(0x293C);
    case 0x2944:
        a = r32(R[S6] - 0xC) - sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(OWN(11), a);
        stack_moves(-2);
        w32(R[S6], get(0x64) - get(0x144));
        stack_moves(1);
        GO(0x299C);
    case 0x29A4: settle_turn(o, r32(TOP) & 0xFFF, OWN(7), 1, 0); GO(0x2AF4);
    case 0x2B10:
        if (get(0xA8) & 0x20) GO(0x2B2C);
        goto check_2b84;
    case 0x2B34:
        v = r32(TOP);
        ow = get(O_OWNER);
        a = r32(ow + 0x64);
        b = get(0x64) - a;
        stack_moves(-1);
        put(0x160, get(0xDC)); put(0x134, v + 0x64000); put(0x150, v + 0x64000); put(0x140, b); put(0x144, a + b);
    check_2b84:
        if (!(get(0xA8) & 0x20)) GO(0x2BA0);
        goto zeros;
    case 0x2BA8:
        put(0x184, r32(TOP));
        stack_moves(-1);
        GO(0x2BC4);
    case 0x2BCC:
        v = r32(TOP);
        a = get(0x60) + get(0x184);
        b = get(0x68) + v;
        stack_moves(-1);
        put(0x188, v); put(0x60, a); put(0x68, b);
    zeros:
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0); w32(OWN(3), 0);
        stack_moves(4);
        GO(0x2C34);
    case 0x2C3C:
        v = r32(TOP);
        w32(TOP, (int32_t)v >= (int32_t)get(0x134));
        put(0x110, v);
        GO(0x2C60);
    case 0x2C68:
        w32(OWN(4), 0); w32(OWN(5), 0);
        stack_moves(2);
        ow = get(O_OWNER);
        a = 0x800 - size_of(angle_diff(r32(ow + 0x70), get(0x70)));
        b = PAL(0x4955, 0x5800) + sar(a * PAL(0xD55, 0x1000), 11);
        w32(OWN(5), b); w32(OWN(4), a);
        w32(R[S6], b); w32(R[S6] + 4, PAL(0xD55, 0x1000));
        stack_moves(2);
        GO(0x2CF4);
    case 0x2CFC:
        put(0x104, r32(TOP));
        stack_moves(-3);
        GO(0x2D18);
    case 0x2D20:
        v = 0u - r32(TOP);
        a = v + sar(angle_diff(game(G_ANGLE) + 0x800, v), 2);
        w32(OWN(0), a); w32(OWN(1), sar(get(0x150), 8));
        stack_moves(-1);
        GO(0x2D7C);
    case 0x2D84:
        a = sar(r32(OWN(1)) * r32(TOP), 4);
        w32(OWN(3), r32(get(O_OWNER) + 0x68) + a);
        stack_moves(-1);
        GO(0x2DC4);
    case 0x2DCC:
        a = sar(r32(OWN(1)) * r32(TOP), 4);
        ow = get(O_OWNER);
        b = r32(ow + 0x60) + a;
        t = (r32(ow + 0x100) & 0x20) == 0 ? r32(ow + 0x108) == 0 : 0;
        w32(OWN(2), b);
        stack_moves(-1);
        if (!t) goto after_2f30;
        c = r32(ow + 0x64) + get(0x140);
        v = ((int32_t)get(0xDC) >= (int32_t)get(0x160)) | ((int32_t)c < 0x190000) | (0x401000 < (int32_t)c);
        put(0x144, c);
        if (!v) goto after_2f30;
        GO(0x2E88);
    case 0x2E90:
        put(0x160, get(0xDC) + r32(TOP) + PAL(0x2D, 0x25));
        stack_moves(-1);
        GO(0x2EBC);
    case 0x2EC4:
        a = 0x3E800 - r32(TOP);
        ow = get(O_OWNER);
        v = r32(ow + 0x64);
        b = v + a;
        put(0x140, a); put(0x144, b);
        stack_moves(-1);
        if ((int32_t)b < 0x190000 || 0x401000 < (int32_t)b) { put(0x144, v - a); put(0x140, 0u - a); }
    after_2f30:
        w32(OWN(4), r32(OWN(3)) - get(0x68));
        w32(OWN(5), r32(OWN(2)) - get(0x60));
        w32(OWN(6), 0);
        stack_moves(3);
        GO(0x2F74);
    case 0x2F7C:
        v = r32(TOP);
        a = sar(r32(OWN(4)), 8);
        w32(TOP, a);
        put(0xA0, v & 0xFFF);
        w32(OWN(6), 0u - v);
        GO(0x2FAC);
    case 0x2FB4:
        a = sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(TOP, sar(r32(OWN(5)), 8));
        w32(R[S6] - 8, a);
        GO(0x2FE8);
    case 0x2FF0:
        a = r32(R[S6] - 0xC) - sar(r32(R[S6] - 8) * r32(TOP), 4);
        w32(OWN(7), a);
        stack_moves(-2);
        w32(R[S6], get(0x64) - get(0x144));
        stack_moves(1);
        GO(0x3048);
    case 0x3050:
        v = r32(TOP);
        w32(R[S6] - 0x14, get(0xE0) << 4);
        put(0xA4, 0); put(0x9C, v & 0xFFF);
        stack_moves(-4);
        GO(0x3088);
    }
}

/* The last of it: the throw's turn by the number it was given, how long it has been, and how near it is to what it aimed at */
void drift_last(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b, c, ow, t, d;
    switch (at) {
    case 0x3090:
        v = r32(TOP);
        a = sar(angle_diff(sar(0x200 * v, 12) + get(0xA0), get(0x70)), 4);
        put(0xA0, a);
        stack_moves(-1);
        if (PAL(0x22, 0x28) < (int32_t)size_of(a)) put(0xA0, (int32_t)a >= 0 ? PAL(0x22, 0x28) : PAL(0xFFFFFFDEu, 0xFFFFFFD8u));
        b = get(0x70) + get(0xA0);
        t = get(0x74);
        c = sar(get(0xA0) * PAL(0x1E, 0x19) - t, 5);
        d = get(0x6C);
        a = sar(angle_diff(get(0x9C), d), 3);
        put(0x70, b); put(0x74, t + c); put(0x9C, a);
        if (PAL(0xF, 0x12) < (int32_t)size_of(a)) put(0x9C, (int32_t)a >= 0 ? PAL(0xF, 0x12) : PAL(0xFFFFFFF1u, 0xFFFFFFEEu));
        put(0x6C, d + get(0x9C));
        w32(R[S6] + 4, 0); w32(R[S6], 0);
        stack_moves(2);
        GO(0x31E8);
    case 0x31F8:
        if (!(get(0xA8) & 0x20)) goto check_3354;
        put(0xAC, 0); put(0x168, 0);
        GO(0x3224);
    case 0x322C: w32(R[S6], 0); stack_moves(1); GO(0x3244);
    case 0x3250: w32(TOP, sar((0xE66 + r32(TOP)) << 6, 8)); GO(0x3270);
    case 0x3284:
        v = r32(TOP);
        stack_moves(-1);
        GO(v ? 0x32EC : 0x32A0);
    case 0x32A8: case 0x32F4:
        w32(TOP, sar((0xE66 + r32(TOP)) * 0x4B, 8));
        GO(at == 0x32A8 ? 0x32D0 : 0x331C);
    case 0x32DC: case 0x3328: GO(0x3330);
    case 0x3338:
        v = r32(TOP);
        put(0x6C, get(0x6C) - v);
        stack_moves(-1);
    check_3354:
        GO((get(0xA8) & 0x20) ? 0x33D8 : 0x3370);
    case 0x3378:
        put(0x184, r32(TOP));
        stack_moves(-1);
        GO(0x3394);
    case 0x339C:
        v = r32(TOP);
        a = get(0x60) + get(0x184);
        b = get(0x68) + v;
        stack_moves(-1);
        put(0x188, v); put(0x60, a); put(0x68, b);
        GO(0x33D8);
    case 0x33E0:
        v = r32(TOP);
        w32(R[S6], PAL(0x155, 0x199)); w32(R[S6] - 4, PAL(0x8555, 0xA000));
        put(0x110, v);
        stack_moves(1);
        GO(0x3408);
    case 0x3410:
        v = r32(TOP);
        d = get(0x6C);
        a = sar(angle_diff(0x31C, d), 3);
        put(0x104, v); put(0x9C, a);
        stack_moves(-1);
        if (PAL(0x13, 0x17) < (int32_t)size_of(a)) put(0x9C, (int32_t)a >= 0 ? PAL(0x13, 0x17) : PAL(0xFFFFFFEDu, 0xFFFFFFE9u));
        a = get(0x168);
        b = a + PAL(5, 6);
        put(0x6C, d + get(0x9C));
        put(0x168, b);
        if (PAL(0x88, 0xA3) < (int32_t)b) put(0x168, PAL(0x88, 0xA3));
        w32(R[S6] + 4, 0); w32(R[S6], 0);
        put(0x74, (get(0x74) + get(0x168)) & 0xFFF);
        stack_moves(2);
        GO(0x34F8);
    case 0x3500:
        if ((int32_t)get(0x64) < 1) GO(0x351C);
        goto flickers;
    case 0x3524: w32(TOP, sar((0xE66 + r32(TOP)) << 6, 8)); GO(0x3544);
    case 0x3558:
    flickers:
        if (get(0xDC) & 1) DONE;
        w32(R[S6] + 0x1C, 1); w32(R[S6] + 0x18, 0x18); w32(R[S6] + 0x14, 0x266); w32(R[S6] + 0x10, 0x1000);
        w32(R[S6] + 0xC, 0); w32(R[S6] + 8, 0xFFF9C000u); w32(R[S6] + 4, 0); w32(R[S6], 0);
        stack_moves(8);
        GO(0x35C0);
    case 0x35C8: DONE;
    case 0x3660: put(0x118, 0xFFFFFFC4u); GO(0x3670);
    case 0x3678: w32(TOP, 0x399 + r32(TOP)); GO(0x3690);
    case 0x36A8: mem_w16(o + 0x34, 0xFF); mem_w16(o + 0x36, 0xFF); mem_w16(o + 0x38, 0xFF); GO(0x36C0);
    case 0x36C8:
        put(0x84, r32(ARG(5)) + r32(TOP));
        stack_moves(-1);
        GO(0x36EC);
    case 0x36F4:
        put(0x88, r32(ARG(4)) + r32(TOP));
        stack_moves(-1);
        GO(0x3718);
    case 0x3720:
        a = r32(ARG(3)) + r32(TOP);
        w32(TOP, get(0xDC));
        put(0x8C, a);
        goto positions;
    case 0x39A8:
        put(0x60, get(0x60) + get(0x84)); put(0x64, get(0x64) + get(0x88)); put(0x68, get(0x68) + get(0x8C));
        if ((int32_t)(get(0xDC) - r32(OWN(0))) < PAL(0xF, 0xC)) goto positions;
        stack_moves(-1);
        DONE;
    positions:
        put(0x9C, get(0x60) + get(0x84)); put(0xA0, get(0x64) + get(0x88)); put(0xA4, get(0x68) + get(0x8C));
        GO(0x3784);
    case 0x378C:
        if (r32(ARG(2))) goto none;
        w32(OWN(1), 0); w32(OWN(2), 0); w32(OWN(3), 0); w32(OWN(4), 0); w32(OWN(5), 0);
        stack_moves(5);
        ow = get(O_OWNER);
        a = get(0x9C) - r32(ow + 0x60);
        w32(OWN(3), a);
        if ((int32_t)size_of(a) > 0xFA000) goto popped;
        b = get(0xA0) - r32(ow + 0x64);
        w32(OWN(4), b);
        if ((int32_t)size_of(b) > 0xFA000) goto popped;
        c = get(0xA4) - r32(ow + 0x68);
        w32(OWN(5), c);
        if ((int32_t)size_of(c) > 0xFA000) goto popped;
        {
            const uint32_t x1 = sar(a, 8), y1 = sar(b, 8), z1 = sar(c, 8);
            const uint32_t x2 = sar(get(0x60) - r32(ow + 0x60), 8);
            const uint32_t y2 = sar(get(0x64) - r32(ow + 0x64), 8);
            const uint32_t z2 = sar(get(0x68) - r32(ow + 0x68), 8);
            const uint32_t x3 = sar(get(0x9C) - get(0x60), 8);
            const uint32_t y3 = sar(get(0xA0) - get(0x64), 8);
            const uint32_t z3 = sar(get(0xA4) - get(0x68), 8);
            const uint32_t s1 = x1 * x1 + y1 * y1 + z1 * z1 + x2 * x2 + y2 * y2 + z2 * z2;
            const uint32_t s2 = x3 * x3 + y3 * y3 + z3 * z3;
            w32(R[S6] + 4, (int32_t)(s1 - s2) <= 0x27100);
            w32(R[S6], r32(ARG(1)));
            w32(OWN(4), y3); w32(OWN(3), x3); w32(OWN(1), s1); w32(OWN(5), z3);
            stack_moves(2);
            w32(OWN(2), s2);
            GO(0x3978);
        }
    case 0x3980:
    popped:
        stack_moves(-5);
    none:
        put(0xE8, 0);
        GO(0x39A0);
    }
}
