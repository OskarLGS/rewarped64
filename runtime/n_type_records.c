/* What an object's kind keeps in its record (the record the object points at, +0x10): lists of references to other records,
 * and a flag that says the kind has been set up (USA 80021330, 80021474, 800214B8, 80021530, 8002157C). Names are guesses. */
#include "parts.h"
#include "n_object.h"

int type_lists_object(void);
int type_mark_in_use(void);

/* Does the list of references in the record of a0's kind (a count at +0x190, then the words from +0x194) hold the one that a1
 * points at (a word at +4)? A reference is either the address of a record (even), or a name (odd) that is the word itself. */
int type_lists_object(void)
{
    uint32_t rec = r32(R[A0] + 0x10u), want = r32(R[A1] + 4u), i;
    int32_t n = i32(rec + 0x190u);

    SPARE(COMPILED);
    R[V0] = 0;
    for (i = 0; (int32_t)i < n; i++) {
        uint32_t e = r32(rec + 0x194u + i * 4u);
        if (e & 1 ? e == want : r32(e + 4u) == want) { R[V0] = 1; break; }
    }
    return 1;
}

/* The first time a kind is used: the game's three counters (at 0x378, 0x37C, 0x380 of its variables) start again, and the
 * kind's flag word (+0x2BC) says so, so that this is done once. */
int type_mark_in_use(void)
{
    uint32_t rec = r32(R[A0] + 0x10u), w = r32(rec + 0x2BCu);

    SPARE(COMPILED);
    if (!(w & 1)) {
        w32(GAME + 0x378u, 0);
        w32(GAME + 0x380u, 0);
        w32(GAME + 0x37Cu, 0x19000u);
        w = r32(rec + 0x2BCu) | 1u;
        w32(rec + 0x2BCu, w);
    } else w &= 1u;
    R[V0] = w;
    return 1;
}

/* An object's kind is set up with the object code's list of records: the first record of each group of three has the object
 * as its owner (+4); the other two have it as owner and the first as the one before (+8). The records that come after the
 * groups have the object as owner. Then, if the game asks for it (the word at 80065D5C is a record), and that record lists
 * this object, the kind is marked. */
int type_link_records(void)
{
    uint32_t o = R[A0], rec = r32(o + 0x10u), a1, k, i, other;
    int32_t groups = (int32_t)(((int64_t)i32(rec + 0x188u) * 0x55555556LL) >> 32) - (i32(rec + 0x188u) >> 31);

    SPARE(COMPILED);
    for (i = 0, a1 = 0; (int32_t)i < groups; i++, a1 += 3) {
        uint32_t first = r32(o + 0x10u + (a1 + r32(r32(o + 0x10u) + 0x184u)) * 4u);
        w32(first + 4u, o);
        for (k = 1; k < 3; k++) {
            uint32_t r = r32(o + 0x10u + (a1 + k + r32(r32(o + 0x10u) + 0x184u)) * 4u);
            w32(r + 4u, o);
            w32(r + 8u, first);
        }
    }
    rec = r32(o + 0x10u);
    for (i = 0; (int32_t)i < i32(rec + 0x18Cu); i++) {
        rec = r32(o + 0x10u);
        w32(r32(o + 0x10u + (i + r32(rec + 0x184u) + r32(rec + 0x188u)) * 4u) + 4u, o);
        rec = r32(o + 0x10u);
    }
    other = r32(0x80065D5Cu);
    if (other) {
        R[A0] = other;
        R[A1] = o;
        type_lists_object();
        if (R[V0]) {
            R[A0] = o;
            type_mark_in_use();
        }
    }
    R[V0] = 0xFFFFFF01u;
    return 1;
}

/* The reverse, when the object goes: if the hero's word at +0x18 is this object it takes the game's own again (80065D60), and
 * a kind that was marked has its owner's own release (8001AA98) and loses its two low flags. */
uint32_t type_unmark(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t o = R[A0], hero;
        frame_in(0x18, 0x10, 1);
        hero = r32(HERO);
        R[S0] = r32(o + 0x10u);
        if (r32(hero + 0x18u) == o) w32(hero + 0x18u, r32(0x80065D60u));
        if (r32(R[S0] + 0x2BCu) & 1) {
            DEAD(NO_V0);
            CALL(8001AA98, 1, 800215C8);
            R[V0] = r32(R[S0] + 0x2BCu) & ~3u;
            w32(R[S0] + 0x2BCu, R[V0]);
        } else R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    }
    default:
        return leave_it(pc);
    }
}

/* The same with the word at +0xD0 of the game's record at 80065C90 swapped for the one at +0xCC for as long as it takes. */
uint32_t type_unmark_swapped(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = 0x80065C90u;
        R[V0] = r32(R[S0] + 0xCCu);
        R[S1] = r32(R[S0] + 0xD0u);
        w32(R[S0] + 0xD0u, R[V0]);
        DEAD(NO_V0);
        CALL_OURS(type_unmark, 8002157C, 1, 8002149C);
        w32(R[S0] + 0xD0u, R[S1]);
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Keeps a record's word at +0x1C where the game's own code looks for it (80068F70) and, unless bit 2 of a1 is set, has the game's
 * 8003505C look at the part at +0x24. */
uint32_t type_released(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[V0] = r32(R[A0] + 0x1Cu);
        w32(0x80068F70u, R[V0]);
        if (!(R[A1] & 4)) {
            R[A0] += 0x24u;
            DEAD(NO_V0);
            CALL(8003505C, 1, 80021E84);
        }
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
