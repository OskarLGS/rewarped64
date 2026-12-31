/* Small things that are flung out from the place of the one they follow and are carried by a pace that eases in three
 * directions, in three copies of the script: they are counted in the game's tally while they live, start from the
 * follower's own pace and look, and are put in place a step at a time by the clock's step (docs/11, "The code of the level
 * files"). Written by hand from piece 7DBCE0A36C919860, in one level file. */
#include "disc.h"
#include "stretch.h"
#include "stretch_divide.h"

enum {
    F_FOLLOWED = 0x54, F_MAKER = O_FROM, F_KIND = 0x120, F_AGE = 0xDC, F_ANSWER = 0xD4, F_SAME_AS = 0xE8,
    F_SPIN = 0xEC, F_SHARE = 0xE4, F_SHARE_OF = 0xD8,
    G_TALLIES = 0x1F8, T_ALIVE = 0x13C,      /* in the game's record: where a count of what lives is kept, and its word */
    G_SCENE = 0x248,
    O_PACE_OF_FOLLOWED = 0x104
};

static inline uint32_t is_less(uint32_t a, uint32_t b) { return (int32_t)a < (int32_t)b; }
static inline void push_one(uint32_t v) { w32(R[S6], v); stack_moves(1); }
static inline void push_pair(uint32_t low, uint32_t high) { w32(R[S6] + 4, high); w32(R[S6], low); stack_moves(2); }
static inline uint32_t kind_five(uint32_t o) { return (get(F_KIND) & 0xFFFFFF00u) | 5; }
static inline void counted_in(uint32_t o, uint32_t how_much)
{
    const uint32_t tally = game(G_TALLIES);
    put(0x5C, tally);
    w32(tally + T_ALIVE, r32(tally + T_ALIVE) + how_much);
}
/* How far the one it follows is from it, in the first two directions; the third is nothing. Kept in the frame */
static inline void gap_to_followed(uint32_t o)
{
    const uint32_t who = get(F_FOLLOWED);
    w32(OWN(0), r32(who + 0x60) - get(0x60)); w32(OWN(1), r32(who + 0x64) - get(0x64)); w32(OWN(2), 0);
    stack_moves(3);
}
/* The step along one direction: the pace taken from the stack and its share by the clock's step added to the place */
static inline uint32_t stepped(uint32_t place, uint32_t pace) { return place + in_a_picture(pace); }
/* The spin keeps its place in a cycle of a given length, moving on by 0x100 each time */
static inline void spin_on(uint32_t o, uint32_t length) { put(F_SPIN, remainder_of(get(F_SPIN) + 0x100, length)); }

/* It counts itself in, it is given its colour, and it starts: a kind, a pace away from the one it follows if it is far off
 * to one side, and a look that depends on the game's scene */
void scatter_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t t, x, who_x, scene;
    switch (at) {
    case 0x000: counted_in(o, 0x100); GO(0x02C);
    case 0x040: mem_w16(o + 0x28, 0x80); mem_w16(o + 0x2A, 0x80); mem_w16(o + 0x2C, 0x80); GO(0x058);
    case 0x060:
        who_x = r32(get(F_MAKER) + 0x60);
        x = get(0x60);
        put(0x84, 0); put(0x88, 0); put(F_KIND, kind_five(o)); put(0x8C, 0x96000);
        if (is_less(who_x + 0x19000, x)) put(0x84, 0x177000);
        if (is_less(x, who_x + 0xFFFE7000u)) put(0x84, 0xFFE89000u);
        scene = game(G_SCENE);
        t = 4 - sar(scene, 9);
        put(F_SHARE, t);
        if (is_less(t, 2)) put(F_SHARE, 2);
        put(0x98, 0x177000); put(O_TURN, 0); put(O_TURN + 4, 0); put(O_TURN + 8, 0);
        GO(0x154);
    }
    DONE;
}

/* The first script: it is put in place against the one it follows; at its end it is let go from the tally */
void scatter_flies(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, who, a, tally;
    switch (at) {
    case 0x15C:
    begins_again:
        who = get(F_FOLLOWED);
        gap_to_followed(o);
        w32(R[S6], 0xA00);
        {
            const uint32_t near_in_front = is_less(r32(who + 0x68) + 0xFFFCE000u, get(0x68));
            put(F_ANSWER, near_in_front);
            stack_moves(1);
            put(F_ANSWER, near_in_front && is_less(size_of(r32(OWN(0))), 0x19000) && is_less(size_of(r32(OWN(1))), 0x19000));
        }
        GO(0x244);
    case 0x24C: push_one(0x96000); GO(0x268);
    case 0x270: push_pair(r32(OWN(0)), in_a_picture(0x177000)); GO(0x2A8);
    case 0x2B0:
        v = r32(TOP);
        a = stepped(get(0x60), v);
        w32(R[S6], in_a_picture(0x177000)); w32(R[S6] - 4, r32(R[S7] + 0x10));
        put(0x84, v); put(0x60, a);
        stack_moves(1);
        GO(0x308);
    case 0x310:
        v = r32(TOP);
        a = stepped(get(0x64), v);
        who = get(F_FOLLOWED);
        put(0x88, v); put(0x64, a);
        put(0x68, stepped(get(0x68), get(0x8C) + r32(who + O_PACE_OF_FOLLOWED)));
        spin_on(o, 0xA00);
        stack_moves(-4);
        GO(0x394);
    case 0x39C:
        who = get(F_FOLLOWED);
        if (!is_less(r32(who + 0x68) + 0xC800, get(0x68))) goto begins_again;
        push_one(get(F_AGE));
        goto moves_a_step;
    case 0x478:
        if (is_less(get(F_AGE) - r32(OWN(0)), PAL(6, 5))) goto moves_a_step;
        tally = game(G_TALLIES);
        put(0x5C, tally);
        w32(tally + T_ALIVE, r32(tally + T_ALIVE) - 0x100);
        stack_moves(-1);
        DONE;
    moves_a_step:
        who = get(F_FOLLOWED);
        put(0x60, stepped(get(0x60), get(0x84)));
        put(0x64, stepped(get(0x64), get(0x88)));
        put(0x68, stepped(get(0x68), get(0x8C) + r32(who + O_PACE_OF_FOLLOWED)));
        spin_on(o, 0xA00);
        GO(0x470);
    }
    DONE;
}

/* The second script: the same, with a pace of its own kept in the three directions, and a share that counts down every tenth
 * picture */
void scatter_flies_again(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, who, a, left;
    switch (at) {
    case 0x6BC: GO(0x6C4);
    case 0x6DC:
        who = get(F_FOLLOWED);
        put(0x84, 0); put(0x88, 0); put(F_KIND, kind_five(o)); put(0x8C, 0x32000 + r32(who + O_PACE_OF_FOLLOWED));
        put(0xAC, 0x100040); put(0x124, 0xA);
        put(O_TURN, 0); put(O_TURN + 4, 0); put(O_TURN + 8, 0); put(F_SHARE, 0); put(F_SHARE_OF, 0x20);
        goto in_front;
    case 0x7C4: push_pair(r32(OWN(0)), in_a_picture(0xFA000)); GO(0x7FC);
    case 0x804:
        v = r32(TOP);
        a = stepped(get(0x60), v);
        w32(R[S6], in_a_picture(0xFA000)); w32(R[S6] - 4, r32(R[S7] + 0x10));
        put(0x84, v); put(0x60, a);
        stack_moves(1);
        GO(0x85C);
    case 0x864:
        v = r32(TOP);
        a = stepped(get(0x64), v);
        left = get(F_SHARE_OF);
        put(0x88, v); put(0x64, a);
        put(F_SHARE, remainder_of(get(F_SHARE) + 1, left));
        stack_moves(-4);
        if (!remainder_of(r32(S_PICTURE), PAL(10, 8))) {
            put(F_SHARE_OF, left - 1);
            if (is_less(left - 1, 1)) put(F_SHARE_OF, 1);
        }
        push_one(r32(get(F_MAKER) + 0x100) & 0x20);
        GO(0x914);
    case 0x920:
        v = pop();
        if (get(F_SAME_AS) == v) goto spin_now;
        GO(0x94C);
    case 0x954: put(F_SPIN, 0xFFFFFF00u);
    spin_now:
        put(F_SPIN, remainder_of(get(F_SPIN) + 0x100, 0x3D00));
        GO(0x980);
    case 0x988:
        who = get(F_FOLLOWED);
        if (!is_less(r32(who + 0x68), get(0x68))) goto in_front;
        GO(0x9B0);
    in_front:
        who = get(F_FOLLOWED);
        gap_to_followed(o);
        push_one(0x19000);
        GO(0x7BC);
    }
    DONE;
}

/* The third script: the same pace is taken once from the follower, then everything it does is put aside to the script's own
 * questions; the game's own three words are what it takes for its look */
void scatter_flies_third(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t who, g;
    switch (at) {
    case 0xCB4: GO(0xCBC);
    case 0xCD0: put(0x80, 0x1000); put(0x7C, 0x1000); put(0x78, 0x1000); GO(0xCE8);
    case 0xCF0:
        who = get(F_FOLLOWED);
        w32(R[S6], 0x1F4000);
        put(F_KIND, kind_five(o));
        put(0x84, r32(who + 0x60) - get(0x60)); put(0x88, r32(who + 0x64) - get(0x64)); put(0x8C, r32(who + 0x68) - get(0x68));
        stack_moves(1);
        GO(0xD68);
    case 0xD70:
        who = get(F_FOLLOWED);
        put(0xAC, 0x40);
        put(0x8C, get(0x8C) + r32(who + O_PACE_OF_FOLLOWED));
        goto takes_a_look;
    case 0xDC4: put(O_TURN + 4, pop()); GO(0xDE0);
    case 0xDE8:
        if (get(F_SAME_AS) == pop()) goto spin_now_too;
        GO(0xE14);
    case 0xE1C: put(F_SPIN, 0xFFFFFF00u);
    spin_now_too:
        put(F_SPIN, remainder_of(get(F_SPIN) + 0x100, 0xB00));
        GO(0xE48);
    case 0xE50:
        who = get(F_FOLLOWED);
        if (!is_less(r32(who + 0x68) + 0x64000, get(0x68))) goto takes_a_look;
        DONE;
    takes_a_look:
        g = r32(S_GAME);
        put(0x9C, r32(g + 0x94)); put(0xA0, r32(g + 0x98)); put(0xA4, r32(g + 0x9C));
        GO(0xDBC);
    }
    DONE;
}
