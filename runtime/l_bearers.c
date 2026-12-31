/* Things that bear companions: up to four small things (kept as pointers in the object) that are put in place beside it
 * when it is made and carried along whenever it moves (docs/11, "The code of the level files"). Which companions it gets
 * is decided by flags of the game's record that the script's argument names, and by a few flags it keeps itself. Written by
 * hand from piece 90A67B2C32623DDF. */
#include "disc.h"
#include "stretch.h"

enum {
    B_ARGUMENT = 0x1A0, B_PLAIN = 0x1A4, B_ARGUMENT_2 = 0x1A8,      /* what the script gave it; B_PLAIN: no extras */
    B_LAST_X = 0x184, B_LAST_Z = 0x188,                              /* where it stood when it last moved its companions */
    B_BEHIND = 0x174, B_PAIR_A = 0x178, B_PAIR_B = 0x17C, B_AHEAD = 0x180, /* the companions */
    B_NEEDS_BEHIND = 0x18C, B_KIND_LEFT = 0x190, B_KIND_RIGHT = 0x194, B_NEEDS_AHEAD = 0x198,
    B_COUNT = 0x19C, B_ANSWER = 0xD4, B_HOW_MANY = 0xD8, B_WORKING_ON = 0x5C,
    G_FLAGS_A = 0x234, G_FLAGS_B = 0xB8, G_FLAGS_C = 0x2BC, G_FLAGS_D = 0x2C4, /* each a pair of words: 64 flags */
    ASKS_FOR_HEIGHT = PAL(0xFFFFFCEFu, 0xFFFFFBA4u)                                    /* the question the script is asked about the ground */
};

static inline void push4(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    const uint32_t s = R[S6];
    w32(s, a); w32(s + 4, b); w32(s + 8, c); w32(s + 12, d);
    stack_moves(4);
}
static inline uint32_t bit_of(uint32_t n) { return (int32_t)n >= 0 ? 1u << (n & 31) : 1u >> ((0u - n) & 31); }

/* Flag number n of a pair of words of the game's record, kept in the object's answer cell as the original does */
static inline uint32_t flag_asked(uint32_t o, uint32_t first_word, uint32_t n)
{
    const uint32_t v = (int32_t)n < 0x20 ? game(first_word) & bit_of(n) : game(first_word + 4) & bit_of(n - 0x20);
    put(B_ANSWER, v);
    return v;
}

/* It is made: where it is, which it asks the script for, and which companions it will need; then the script is asked about
 * the first: whether the flag that goes with its argument is set */
static inline void is_made(uint32_t o)
{
    const uint32_t a5 = r32(ARG(5)), a4 = r32(ARG(4)), a3 = r32(ARG(3)), a2 = r32(ARG(2)), a1 = r32(ARG(1));
    const uint32_t kind = (get(0x120) & 0xFFFFFF00u) | 6;
    put(0x68, 0); put(B_PLAIN, a3); put(B_ARGUMENT_2, a2); put(B_ARGUMENT, a1);
    w32(R[S6] + 12, 0x243); w32(R[S6] + 8, 0x706); w32(R[S6] + 4, a4); put(B_LAST_Z, a4); put(0x64, a4);
    w32(R[S6], a5); put(B_LAST_X, a5); put(0x60, a5);
    put(0x118, 0x60); put(B_BEHIND, 0); put(0x120, kind); put(B_PAIR_A, 0); put(B_PAIR_B, 0); put(B_AHEAD, 0);
    put(B_NEEDS_BEHIND, 0); put(B_KIND_LEFT, 0);
    stack_moves(4);
    put(B_KIND_RIGHT, 0); put(B_NEEDS_AHEAD, 0);
}

/* The ordinary end of a first look: its tallies cleared and the script asked what it holds */
static inline void asks_what_it_holds(uint32_t o)
{
    uint32_t i;
    for (i = 0; i < 6; i++) w32(OWN(i), 0);
    stack_moves(6);
    put(B_COUNT, 0); put(B_HOW_MANY, r32(ARG(2)));
}

/* The kinds of the argument that never have the first companion */
static inline uint32_t is_a_plain_kind(uint32_t k) { return k == 0x2600 || k == 0x2500 || k == 0x2700 || k == 0x2100 || k == 0x1F00; }

void bearer_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, k;
    switch (at) {
    case 0x000: is_made(o); GO(0x0C0);
    case 0x0C8: push4(get(O_AT) - 0x3C00, get(O_AT + 4), get(B_PLAIN), r32(ARG(2))); GO(0x100);
    case 0x108:
        mem_w16(o + 0x2E, 0x0E07); mem_w16(o + 0x30, 0xFC1D); mem_w16(o + 0x32, 0x06A2);
        v = sar(r32(ARG(2)), 8);
        w32(OWN(0), v);
        stack_moves(1);
        v = flag_asked(o, G_FLAGS_A, v);
        stack_moves(-1);
        if (v) {
            if (get(B_PLAIN)) { asks_what_it_holds(o); GO(0x334); }
            push4(0xC800 + r32(ARG(2)), get(O_AT) - 0x1200, get(O_AT + 4), 0x20);
            GO(0x210);
        }
        k = r32(ARG(2));
        if (get(B_PLAIN) && !is_a_plain_kind(k)) { push4(0xC800 + k, get(O_AT) - 0x1200, get(O_AT + 4), 0x20); GO(0x2C8); }
        asks_what_it_holds(o);
        GO(0x334);
    case 0x218: case 0x2D0:
        put(B_BEHIND, get(B_ANSWER));
        asks_what_it_holds(o);
        GO(0x334);
    }
    DONE;
}

/* Which of the pair and the one ahead it gets, from flags of the record that the argument's place in them names */
static inline void counts_one(uint32_t o, uint32_t word, uint32_t n, uint32_t cell)
{
    w32(OWN(6), n);
    stack_moves(1);
    if (flag_asked(o, word, n)) {
        put(B_COUNT, get(B_COUNT) + 1);
        if (!get(B_PLAIN)) w32(R[S7] + cell, 1);
    } else if (get(B_PLAIN)) w32(R[S7] + cell, 1);
    stack_moves(-1);
}

/* What it needs of the pair, taken from the answer the script left, then the ahead one's kind from three more flags */
void bearer_pair(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, how_many, w;
    switch (at) {
    case 0x33C: {
        v = get(B_ANSWER);
        w32(OWN(0), v);
        if (v) {
            const uint32_t then = v + 0xFFFED400u;
            w32(OWN(3), then);
            counts_one(o, G_FLAGS_B, sar(then, 8), 0x20);
        }
        counts_one(o, G_FLAGS_B, sar(r32(ARG(2)), 8), 0x1C);
        {
            const uint32_t first = r32(R[S7] + 0x20), second = r32(R[S7] + 0x1C);
            w32(OWN(1), 0); w32(OWN(2), 0);
            if (second ? first : 0) { w32(OWN(2), PAL(0xFFFFF600u, 0xFFFFF426u)); w32(OWN(1), PAL(0x800, 0x97B)); }
            mem_w16(o + 0x2E, 0x0E56); mem_w16(o + 0x30, 0x03E3); mem_w16(o + 0x32, 0x05EF);
            if (second) {
                push4(0x12C00 + r32(ARG(2)), get(O_AT) + 0x1600, get(O_AT + 4) + r32(OWN(1)), 0x20);
                GO(0x5DC);
            }
        }
        goto second_tally;
    }
    case 0x5E4:
        put(B_PAIR_A, get(B_ANSWER));
    second_tally:
        if (r32(R[S7] + 0x20)) {
            push4(r32(OWN(0)), get(O_AT) + 0x1600, get(O_AT + 4) + r32(OWN(2)), 0x20);
            GO(0x644);
        }
        goto how_many;
    case 0x64C:
        put(B_PAIR_B, get(B_ANSWER));
    how_many:
        put(B_HOW_MANY, 0);
        w32(OWN(0), sar(r32(ARG(2)), 8));
        stack_moves(-5);
        v = flag_asked(o, G_FLAGS_C, r32(OWN(0)));
        stack_moves(-1);
        if (v) put(B_HOW_MANY, get(B_HOW_MANY) + 1);
        w32(OWN(0), sar(r32(ARG(2)), 8));
        stack_moves(1);
        v = flag_asked(o, G_FLAGS_D, r32(OWN(0)));
        stack_moves(-1);
        if (v) put(B_HOW_MANY, get(B_HOW_MANY) + 2);
        mem_w16(o + 0x2E, 0x0D4E); mem_w16(o + 0x30, 0); mem_w16(o + 0x32, 0x08E4);
        how_many = get(B_HOW_MANY);
        if (!how_many) {
            if (get(B_PLAIN)) goto the_far_one;
            GO(0x9C8);
        }
        if (get(B_PLAIN)) GO(0x9C8);
        w32(OWN(0), how_many);
        stack_moves(1);
        w = how_many == 1 ? 0x19000 : how_many == 2 ? 0x1F400 : 0x25800;
        push4(w + r32(ARG(2)), get(O_AT) + 0x4200, get(O_AT + 4), 0x20);
        GO(how_many == 1 ? 0x860 : how_many == 2 ? 0x8D0 : 0x930);
    the_far_one:
        push4(0x19000 + r32(ARG(2)), get(O_AT) + 0x4200, get(O_AT + 4), 0x20);
        GO(0x9A8);
    case 0x868: case 0x8D8: case 0x938:
        v = get(B_ANSWER);
        stack_moves(-1);
        put(B_AHEAD, v);
        GO(0x9C8);
    case 0x9B0:
        put(B_AHEAD, get(B_ANSWER));
        GO(0x9C8);
    }
    DONE;
}

/* The script's own loop: it asks for nothing and does nothing, over and over */
void bearer_waits(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    put(O_ANIM, 0);
    GO(0x9E0);
}

/* A companion is put at the offset place, and its height is asked of the script, which leaves it on the stack */
static inline void put_beside(uint32_t who, uint32_t x, uint32_t z, uint32_t o)
{
    put(B_WORKING_ON, who);
    w32(R[S6] + 4, ASKS_FOR_HEIGHT); w32(R[S6], z);
    w32(who + 0x60, x);
    stack_moves(2);
}
static inline void height_given(uint32_t o)
{
    const uint32_t v = r32(TOP);
    stack_moves(-1);
    w32(get(B_WORKING_ON) + 0x64, v);
}

/* Whenever anything about it changed (it moved, or a flag of its own is set) its companions are brought along */
void bearer_follows(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t x, z, who, a, b;
    switch (at) {
    case 0xBE4:
        x = get(O_AT); z = get(O_AT + 4);
        if (!((x != get(B_LAST_X)) | (z != get(B_LAST_Z)) | (get(B_KIND_RIGHT) != 0) | (get(B_KIND_LEFT) != 0)
              | (get(B_NEEDS_AHEAD) != 0) | (get(B_NEEDS_BEHIND) != 0))) DONE;
        who = get(B_BEHIND);
        put(B_LAST_X, x); put(B_LAST_Z, z);
        if (who) {
            put(B_WORKING_ON, who);
            if (get(B_NEEDS_BEHIND)) {
                w32(R[S6] + 4, ASKS_FOR_HEIGHT); w32(R[S6], z - PAL(0x2E00, 0x3684));
                w32(who + 0x60, x - 0x1200);
                stack_moves(2);
                GO(0xC98);
            }
            w32(who + 0x60, x - 0x1200); w32(who + 0x64, z);
        }
        goto ahead;
    case 0xCA0:
        height_given(o);
    ahead:
        who = get(B_AHEAD);
        if (who) {
            put(B_WORKING_ON, who);
            if (get(B_NEEDS_AHEAD)) {
                w32(R[S6] + 4, ASKS_FOR_HEIGHT); w32(R[S6], get(O_AT + 4) - PAL(0x2E00, 0x3684));
                w32(who + 0x60, get(O_AT) + 0x4200);
                stack_moves(2);
                GO(0xD28);
            }
            w32(who + 0x60, get(O_AT) + 0x4200); w32(who + 0x64, get(O_AT + 4));
        }
        goto pair;
    case 0xD30:
        height_given(o);
    pair:
        if (!(get(B_PAIR_B) | get(B_PAIR_A))) DONE;
        w32(OWN(0), 0); w32(OWN(1), 0);
        stack_moves(2);
        if (get(B_PLAIN)) {
            a = 0; b = 0;
            if (get(B_KIND_LEFT)) {
                if (get(B_KIND_RIGHT)) { a = PAL(0xFFFFDA00u, 0xFFFFD2F7u); b = PAL(0xFFFFC800u, 0xFFFFBDA2u); }
                else if (get(B_COUNT)) { a = PAL(0xFFFFDA00u, 0xFFFFD2F7u); b = PAL(0xFFFFF600u, 0xFFFFF426u); }
                else { a = PAL(0xFFFFD200u, 0xFFFFC97Cu); b = 0; }
            } else if (get(B_KIND_RIGHT)) {
                if (get(B_COUNT)) { a = PAL(0x800, 0x97B); b = PAL(0xFFFFC800u, 0xFFFFBDA2u); }
                else { a = 0; b = PAL(0xFFFFD200u, 0xFFFFC97Cu); }
            } else if (get(B_PAIR_A) && get(B_PAIR_B)) { a = PAL(0x800, 0x97B); b = PAL(0xFFFFF600u, 0xFFFFF426u); }
            w32(OWN(0), a); w32(OWN(1), b);
        } else if ((int32_t)get(B_COUNT) < 2) { w32(OWN(0), 0); w32(OWN(1), 0); }
        else { w32(OWN(0), PAL(0x800, 0x97B)); w32(OWN(1), PAL(0xFFFFF600u, 0xFFFFF426u)); }
        who = get(B_PAIR_A);
        if (who) {
            x = get(O_AT) + 0x1600; z = get(O_AT + 4) + r32(OWN(0));
            put_beside(who, x, z, o);
            GO(0xF58);
        }
        goto last;
    case 0xF60:
        height_given(o);
    last:
        who = get(B_PAIR_B);
        if (who) {
            x = get(O_AT) + 0x1600; z = get(O_AT + 4) + r32(OWN(1));
            put_beside(who, x, z, o);
            GO(0xFC8);
        }
        goto finish;
    case 0xFD0:
        height_given(o);
    finish:
        stack_moves(-2);
        DONE;
    }
    DONE;
}
