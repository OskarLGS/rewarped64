/* Something that is drawn in towards a point of the game's: its place is worked out as an offset from that point, shrunk
 * until it is near enough; how strongly it is pulled comes from the angles it lies at to the hero's way; it takes a speed
 * from what made it, a size by its kind, and goes on by its speed (docs/11, "The code of the level files"). The piece is in
 * three level files. Written by hand from piece 960F84EE8D936856. */
#include "stretch.h"

enum {
    O_WAY = 0x17C, O_TARGET = 0x16C, O_STRENGTH = 0x184, O_ANGLE_DIFF = 0x18C, O_NEARNESS = 0xD8, O_REMEMBERED = 0x9C,
    O_THE_ANGLE = 0x178, O_NARROW = 0x188, O_CLAIMED = 0x198, O_FACTOR = 0x1A0, O_ASKED = 0x19C, O_BY_KIND = 0x194,
    O_LAST_STEP = 0x190, O_MADE_BY = 0x50, O_OWNER = 0x54, O_SHOWN = 0x120,
    G_X = 0x94, G_Y = 0x98, G_Z = 0x9C, G_ANGLE = 0xA4, G_ANGLE_TWO = 0xA0, G_RECORD_BITS = 0x10, G_CLAIM = 0x1A8,
    IS_ON_THE_GROUND = 0x20, STATE_HELD = 0x20, DOES_NOTHING_MORE = 0x100, GAME_CLAIMED = 0x800000
};

static inline uint32_t angle_diff(uint32_t a, uint32_t b) { return sar((a << 20) - (b << 20), 20); }
/* How far from nothing a place of three words is: the sum of the three, each without its sign */
static inline uint32_t spread(uint32_t x, uint32_t y, uint32_t z) { return size_of(x) + size_of(y) + size_of(z); }

/* Begins by working out its offset from the game's point, and is over at once if it lies round the wrong way from the hero's.
 * The offset is shrunk, by eighths while it is very far and by halves while it is far, and added to the point again */
void pull_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t g = r32(S_GAME);
    uint32_t apart, dx, dy, dz;
    (void)at;
    apart = size_of(angle_diff(get(O_WAY), r32(g + G_ANGLE)));
    put(O_STRENGTH, 0); put(O_ANGLE_DIFF, apart);
    if ((int32_t)0x400 < (int32_t)apart) DONE;
    dx = get(O_TARGET) - r32(g + G_X); dy = get(O_TARGET + 4) - r32(g + G_Y); dz = get(O_TARGET + 8) - r32(g + G_Z);
    put(O_AT, dx); put(O_AT + 4, dy); put(O_AT + 8, dz);
    put(O_NEARNESS, spread(dx, dy, dz));
    while ((int32_t)0x3E8000 < (int32_t)get(O_NEARNESS)) {
        const int by = (int32_t)0x7D000 < (int32_t)get(O_NEARNESS) ? 3 : 1;
        put(O_AT, sar(get(O_AT), by)); put(O_AT + 4, sar(get(O_AT + 4), by)); put(O_AT + 8, sar(get(O_AT + 8), by));
        put(O_NEARNESS, spread(get(O_AT), get(O_AT + 4), get(O_AT + 8)));
    }
    put(O_REMEMBERED, r32(g + G_X)); put(O_REMEMBERED + 4, r32(g + G_Y)); put(O_REMEMBERED + 8, r32(g + G_Z));
    put(O_AT, get(O_AT) + r32(g + G_X)); put(O_AT + 4, get(O_AT + 4) + r32(g + G_Y)); put(O_AT + 8, get(O_AT + 8) + r32(g + G_Z));
    GO(0x214);
}

/* Two stretches that end the same way: if no strength has been found it is over, else the script goes on */
void pull_strength(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w;
    if (at == 0x21C) {
        /* A turn it was given: how far round it is from the hero's second angle, doubled, and held at 0x400, and the same for
         * the first one, which it already had; while the first is under 0x400 the script is asked */
        v = pop();
        w = size_of(angle_diff(v, game(G_ANGLE_TWO))) << 1;
        put(O_THE_ANGLE, v);
        put(O_NARROW, (int32_t)0x400 < (int32_t)w ? 0x400 : w);
        w = get(O_ANGLE_DIFF) << 1;
        put(O_ANGLE_DIFF, (int32_t)0x400 < (int32_t)w ? 0x400 : w);
        if ((int32_t)get(O_NARROW) < 0x400) GO(0x2B8);
    } else {
        /* Two numbers multiplied, in 4,096ths, are the strength; from 0x780 on it is a pull of up to 0x100, and 0x20 more, that
         * the game's record keeps for a single claimant, if the one that holds it is not on the ground */
        v = sar(r32(TOP) * r32(TOP - 4), 12);
        put(O_STRENGTH, v);
        stack_moves(-2);
        if ((int32_t)v >= 0x780) {
            v = sar((v - 0x780) * 0x14, 8);
            if ((int32_t)0x100 < (int32_t)v) v = 0x100;
            if ((int32_t)v < 0) v = 0;
            v += 0x20;
            put(O_NEARNESS, v);
            if (!(r32(get(O_OWNER) + O_STATE) & STATE_HELD)) {
                w32(r32(S_GAME) + G_RECORD_BITS, r32(r32(S_GAME) + G_RECORD_BITS) | GAME_CLAIMED);
                w32(r32(S_GAME) + G_CLAIM, v);
                put(O_CLAIMED, 1);
            }
        } else if (get(O_CLAIMED) && !(r32(get(O_OWNER) + O_STATE) & STATE_HELD)) {
            w32(r32(S_GAME) + G_CLAIM, 0);
            put(O_CLAIMED, 0);
        }
    }
    if (!get(O_STRENGTH)) DONE;
    GO(0x3F0);
}

/* A number from the script is kept, and the speed, upwards and across, is made from the offset: its two thirds, taken a
 * little beyond (by a quarter) and divided by twelve; then the run is over */
void pull_speed(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t x, y;
    (void)at; (void)base;
    x = (0u - get(O_AT)) << 1; x += sar(x, 2);
    y = (0u - get(O_AT + 4)) << 1; y += sar(y, 2);
    put(O_LAST_STEP, pop());
    put(O_SPEED + 4, (uint32_t)((int32_t)y / 12));
    put(O_SPEED, (uint32_t)((int32_t)x / 12));
    DONE;
}

/* When it is on the ground it takes the kind 0xFA0 and the script goes on, else it goes on by itself */
void pull_kind(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (get(O_IS) & IS_ON_THE_GROUND) { put(0x118, 0xFA0); GO(0x498); }
    GO(0x650);
}

/* Its picture is kept, apart from the last byte, with 6 put there, and what the script asked for (the number in a word of its
 * own, in hundreds) says what size it has, whether it starts by its kind, and so on */
void pull_size(uint32_t at, uint32_t base)
{
    static const uint16_t size_of_kind[9] = { 0x40E, 0x103, 0x103, 0x207, 0x103, 0x81, 0x103, 0x40E, 0x207 };
    IN_A_SCRIPT;
    const uint32_t asked = get(O_ASKED);
    (void)at;
    put(O_BY_KIND, 0);
    put(O_SHOWN, (get(O_SHOWN) & 0xFFFFFF00u) | 6);
    w32(OWN(0), asked); stack_moves(1);
    if (asked < 0x900 && !(asked & 0xFF)) {
        put(O_SIZE, size_of_kind[asked >> 8]); put(O_SIZE + 4, size_of_kind[asked >> 8]);
        if (asked == 0x100 || asked == 0x200) put(O_BY_KIND, 1);
    }
    stack_moves(-1);
    GO(0x650);
}

/* A number from the script says whether there is a pull: kept, and with none it does nothing more, with one it takes the
 * place and the speed of what made it */
void pull_copies_its_maker(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = pop();
    uint32_t who, i;
    (void)at;
    put(O_STRENGTH, v);
    if (!v) { put(O_DOES, get(O_DOES) | DOES_NOTHING_MORE); DONE; }
    who = get(O_MADE_BY);
    for (i = 0; i < 12; i += 4) { put(O_AT + i, r32(who + O_AT + i)); put(O_SPEED + i, r32(who + O_SPEED + i)); }
    GO(0x6B4);
}

/* It goes on by its speed, as much of it as the factor says (in 256ths), across and up; from the stack a step is kept, and
 * if the kind asked for it the side it is turned to is that step plus a half turn; its colour is what is left of 0x1000
 * when its strength is taken off, and it is back among what is done every picture */
void pull_moves(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = pop(), factor = get(O_FACTOR);
    (void)at; (void)base;
    put(O_LAST_STEP, v);
    put(O_AT, get(O_AT) + sar(get(O_SPEED) * factor, 8));
    put(O_AT + 4, get(O_AT + 4) + sar(get(O_SPEED + 4) * factor, 8));
    if (get(O_BY_KIND)) put(O_TURN + 8, v + 0x200);
    mem_w16(o + O_COLOUR, 0x1000 - get(O_STRENGTH));
    put(O_DOES, get(O_DOES) & ~DOES_NOTHING_MORE);
    DONE;
}
