/* Things that rise by a height the script feeds them: from the height they go through three bands (high up they stop, in the
 * middle they set their pace and look from how far up they are, at the bottom they keep their look), then wait out a count
 * by asking the game for a pause, and finally turn by the clock's step and ask for the next call from a light that follows the
 * game's own angle. Written by hand from piece 21526B62366A81E7, in one level file (docs/11, "The code of the level files"). */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    F_HEIGHT = 0x140, F_STAGE = 0xE8, F_COUNT = 0xEC, F_ANSWER = 0xD4, F_FLAGS = 0x120, F_LOOK = 0x94, F_SIDE_PACE = 0x98,
    F_TURNED = 0x70, F_LIFT = 0x118, G_ANGLE = 0xA4
};

static inline uint32_t is_less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
static inline void push_one(uint32_t v) { w32(R[S6], v); stack_moves(1); }
static inline void push_pair(uint32_t low, uint32_t high) { w32(R[S6] + 4, high); w32(R[S6], low); stack_moves(2); }
static inline uint32_t twelve_bits_apart(uint32_t a, uint32_t b) { return sar((a << 20) - (b << 20), 20); }
/* What the top of the stack is turned into: a number made a little different by a share of itself */
static inline void make_it_vary(uint32_t by)
{
    w32(R[S6] - 4, sar(((0xB33 + r32(R[S6] - 4)) * by), 8));
}

/* The three bands of the height: high up it stops, in the middle it sets its pace, at the bottom it keeps its flags */
void riser_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x000: put(F_LIFT, 0x30); GO(0x010);
    case 0x018: case 0x064: case 0x0C8: case 0x10C: case 0x140: GO(0x020);
    case 0x028:
        v = r32(R[S6] - 4);
        put(F_HEIGHT, v);
        stack_moves(-1);
        if (!is_less(0x8CA000, v)) {
            if (is_less(0x4E2000, v)) {
                const uint32_t pace = divide(sar(0x8CA000 - v, 8) << 12, 0x2EE0);
                put(0x80, pace); put(0x78, pace);
                put(F_FLAGS, get(F_FLAGS) & 0xFFFF00FFu);
                GO(0xC0);
            }
            if (is_less(0xFA000, v)) {
                put(F_FLAGS, get(F_FLAGS) & 0xFFFF00FFu);
                GO(0x104);
            }
            put(F_FLAGS, (get(F_FLAGS) & 0xFFFF00FFu) | 0x1A00);
            GO(0x138);
        }
        put(F_STAGE, 0);
        GO(0x05C);
    }
    DONE;
}

/* The waits, in which a count goes down by a step each time the script comes back */
void riser_waits(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x164:
    far_up:
        if (is_less(0x55F000, get(F_HEIGHT))) { put(F_STAGE, 0); GO(0x200); }
        GO(0x22C);
    case 0x198:
        put(F_COUNT, PAL(0x1700, 0x1300));
    counting_down:
        push_one(get(F_COUNT) - 0x100);
        GO(0x1C0);
    case 0x1C8:
        v = get(F_COUNT) - 0x100;
        if (!is_less(v, 0)) goto counting_down;
        goto far_up;
    case 0x208: goto far_up;
    case 0x234: make_it_vary(0x40); GO(0x254);
    case 0x268:
        put(F_COUNT, 0xFFFFFF00u);
    counting_up:
        push_one(get(F_COUNT) + 0x100);
        GO(0x290);
    case 0x298:
        v = get(F_COUNT) + 0x100;
        if (is_less(v, PAL(0x1601, 0x1201))) goto counting_up;
        if (is_less(0x55F000, get(F_HEIGHT))) GO(0x190);
        GO(0x2C0);
    }
    DONE;
}

/* The count and the pace brought into step with what was asked, kept between nothing and a limit */
void riser_steps(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, h, look;
    switch (at) {
    case 0x2C8:
        v = r32(R[S6] - 4);
        stack_moves(-1);
        if (get(F_STAGE) != v) GO(0x2F4);
        goto from_the_height;
    case 0x2FC: put(F_COUNT, 0);
    from_the_height:
        h = get(F_HEIGHT);
        if (!is_less(h, 0x177000)) GO(0x390);
        push_pair(divide((h + 0xFFFA8800u) * 0x1E, 0x578), 0x100);
        GO(0x364);
    case 0x36C:
        v = r32(R[S6] - 4);
        put(F_COUNT, v);
        stack_moves(-1);
        goto clamp;
    case 0x398:
        v = r32(R[S6] - 4) == 0 && remainder_of(r32(S_PICTURE), PAL(0xF, 0xC)) == 0;
        stack_moves(-1);
        if (v) GO(0x3DC);
        goto asks;
    case 0x3E4:
        v = r32(R[S6] - 4);
        stack_moves(-1);
        put(F_SIDE_PACE, v << 8);
    asks:
        push_pair(get(F_SIDE_PACE), 0x100);
        GO(0x41C);
    case 0x424:
        v = r32(R[S6] - 4);
        stack_moves(-1);
    clamp:
        put(F_COUNT, v);
        if (is_less(v, 0)) put(F_COUNT, 0);
        else if (is_less(0x1E00, v)) put(F_COUNT, 0x1E00);
        GO(0x474);
    case 0x47C:
        if (is_less(0x55F000, get(F_HEIGHT))) GO(0x190);
        GO(0x2C0);
    case 0x490: GO(0x498);
    case 0x4A4:
        v = r32(R[S6] - 4);
        look = 0x800 + divide(sar(0xAF000 - v, 8) * PAL(0x800, 0x8E3), 0xAF0);
        put(F_HEIGHT, v);
        put(F_LOOK, look);
        stack_moves(-1);
        if (is_less(PAL(0x1000, 0x10E3), look)) put(F_LOOK, PAL(0x1000, 0x10E3));
        else if (is_less(look, 0x800)) put(F_LOOK, 0x800);
        put(F_TURNED, get(F_TURNED) + sar(get(F_LOOK) * r32(S_STEP), 10));
        GO(0x540);
    }
    DONE;
}

/* The ends: when the height is low enough the call goes on, and the lift is set from how far its turn is from the game's */
void riser_ends(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0x54C:
        v = r32(R[S6] - 4);
        stack_moves(-1);
        if (is_less(v, 0x25800)) { push_one(get(F_TURNED) + 0x400); GO(0x590); }
        goto every_so_often;
    case 0x598:
        if (get(F_ANSWER) != 0) GO(0x5B0);
        /* fall through */
    case 0x5F0:
    every_so_often:
        if (remainder_of(r32(S_PICTURE), PAL(0x36, 0x2D)) == 0) GO(0x614);
        goto lifts;
    case 0x5B8: make_it_vary(0x34); GO(0x5E0);
    case 0x61C: make_it_vary(0x4B); GO(0x644);
    case 0x654:
    lifts:
        v = size_of(twelve_bits_apart(get(F_TURNED), game(G_ANGLE)));
        push_one(0x400 - v);
        GO(0x6A0);
    case 0x6A8:
        v = r32(R[S6] - 4);
        put(F_LIFT, sar(v, 7) + 0x18);
        stack_moves(-1);
        DONE;
    }
    DONE;
}
