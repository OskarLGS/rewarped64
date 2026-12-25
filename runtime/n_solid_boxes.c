/* The two walks over the level's solid ground near an object (USA 8003BD18 and 8003C04C). The ground that an object may
 * touch has been written down as a list of cubes, cut again and again into eight: a heading gives how big the biggest is
 * and how many times it may be cut along each axis, and every entry after it a place (12 bits more fine than it is kept),
 * how many times that one is cut, and what it is made of.
 *
 *   solids_heights (8003BD18)  the average height of the top of the cubes that a box touches, those of the ground apart
 *                              from the rest (walls, things with a use). For the latter the caller gives a function that says
 *                              whether each one counts.
 *   floor_height (8003C04C)    of the kinds one can stand on: the average height, or the lowest.
 *
 * The original has no registers to spare: it keeps the caller's in the scratchpad and uses even the stack's and the return
 * address for numbers, and goes on so while it calls. Ours has them as it does at that moment, for whoever looks. */
#include "parts.h"

enum {
    PAD_AT = 0x1F800000,
    KEPT = PAD_AT + 0x70, AROUND = PAD_AT + 0xE0, /* what the first walk keeps: during a call, and all along */
    A_DEFAULT = AROUND, A_ASK = AROUND + 4, A_ANSWER = AROUND + 8, A_WHO = AROUND + 12, A_USED = AROUND + 16,
    LIST_ENDS = 0xFFFF,
};
/* s0 to fp in the order in which they are kept: from, in the program's numbers, 16 to 31. */
static inline void registers_kept(void) { uint32_t i; for (i = 0; i < 16; i++) w32(PAD_AT + i * 4, R[S0 + i]); }
static inline void registers_back(void) { uint32_t i; for (i = 0; i < 16; i++) R[S0 + i] = r32(PAD_AT + i * 4); }

typedef struct {
    uint32_t at;              /* the entry */
    int32_t middle[3], low[3], high[3]; /* what the entries' places are counted from; the box asked about */
    uint32_t size[3], cuts[3];
    uint32_t kind;            /* of the entry found; and where it begins and ends */
    int32_t from[3], to[3];
} Walk;

static inline __attribute__((always_inline)) void begin(Walk *w, uint32_t list, uint32_t middle, uint32_t box)
{
    uint32_t i;
    w->at = list;
    for (i = 0; i < 3; i++) {
        w->middle[i] = i32(middle + i * 4); w->low[i] = i32(box + i * 4); w->high[i] = i32(box + 12 + i * 4);
        w->size[i] = R[S4 + i]; w->cuts[i] = R[i ? 23 + i : S7]; /* a list always begins with its heading */
    }
}

/* The next cube that touches the box, of any kind in kinds (a bit each); 0 at the end. w->at stays at it. */
static __attribute__((noinline)) int find(Walk *w, uint32_t kinds)
{
    uint32_t i, a, b;
    for (;; w->at += 8) {
        while (!((a = r32(w->at)) & 0xFFFF)) {
            b = r32(w->at + 4);
            w->size[0] = (a >> 16) << 8; w->size[1] = (b & 0xFFFF) << 8; w->size[2] = (b >> 16) << 8;
            a = r32(w->at + 8); b = r32(w->at + 12);
            w->cuts[0] = a >> 16; w->cuts[1] = b & 0xFFFF; w->cuts[2] = b >> 16;
            w->at += 16;
        }
        if ((a & 0xFFFF) == LIST_ENDS) return 0;
        w->kind = (a & 0xFFF8) >> 2 | 1;
        if (!(kinds >> (w->kind & 14) & 1)) continue;
        for (i = 0; i < 3; i++) {
            uint32_t cut = a & 7;
            w->from[i] = w->middle[i] + i16(w->at + 2 + i * 2) * 16;
            if (w->high[i] < w->from[i]) break;
            if ((int32_t)w->cuts[i] < (int32_t)cut) cut = w->cuts[i];
            w->to[i] = w->from[i] + (int32_t)(w->size[i] >> (cut & 31));
            if (w->to[i] < w->low[i]) break;
        }
        if (i == 3) return 1;
    }
}

uint32_t solids_heights(uint32_t pc)
{
    Walk w;
    uint32_t i, answer, ground, ground_n, rest, rest_n;
    int32_t limit;

    switch (pc) {
    case 0:
        registers_kept();
        limit = i32(R[SP] + 0x10); answer = r32(R[SP] + 0x14);
        w32(A_WHO, R[A0]); w32(A_DEFAULT, r32(R[SP] + 0x18)); w32(A_ASK, r32(R[SP] + 0x1C)); w32(A_ANSWER, answer);
        begin(&w, R[A1], R[A2], R[A3]);
        ground = ground_n = rest = rest_n = 0;
        for (; find(&w, ~0u); w.at += 8) {
            if ((w.kind & 14) >= 4 || ((w.kind & 0x3F0) && (w.kind & 0x3F0) < 0x300)) {
                const uint32_t kept[13] = { (uint32_t)limit, w.kind, ground_n, ground, w.kind & 14, rest_n, w.at, (uint32_t)w.to[0], (uint32_t)w.to[1], (uint32_t)w.to[2],
                                            (uint32_t)w.low[0], (uint32_t)w.low[1], (uint32_t)w.middle[2] };
                for (i = 0; i < 13; i++) w32(KEPT + i * 4, kept[i]);
                w32(A_USED, rest);
                R[SP] = (uint32_t)w.middle[0]; R[FP] = (uint32_t)w.middle[1];
                R[S0] = (uint32_t)w.low[2];
                for (i = 0; i < 3; i++) { R[S1 + i] = (uint32_t)w.high[i]; R[S4 + i] = w.size[i]; R[i ? 23 + i : S7] = w.cuts[i]; }
                R[GP] = r32(w.at) & 7;
                R[A0] = r32(A_WHO); R[A1] = w.kind;
                DEAD(NO_V0);
                CALL_AT(r32(A_ASK), 2, 8003BF44);
                limit = i32(KEPT); w.kind = r32(KEPT + 4); ground_n = r32(KEPT + 8); ground = r32(KEPT + 12); rest_n = r32(KEPT + 20); w.at = r32(KEPT + 24); w.to[1] = i32(KEPT + 32);
                w.low[0] = i32(KEPT + 40); w.low[1] = i32(KEPT + 44); w.middle[2] = i32(KEPT + 48);
                rest = r32(A_USED);
                w.middle[0] = (int32_t)R[SP]; w.middle[1] = (int32_t)R[FP];
                w.low[2] = (int32_t)R[S0];
                for (i = 0; i < 3; i++) { w.high[i] = (int32_t)R[S1 + i]; w.size[i] = R[S4 + i]; w.cuts[i] = R[i ? 23 + i : S7]; }
                if (R[V0]) continue;
            }
            if (limit < w.to[1]) continue;
            if (w.kind & 14) { rest += (uint32_t)w.to[1]; rest_n++; } else { ground += (uint32_t)w.to[1]; ground_n++; }
        }
        answer = r32(A_ANSWER);
        w32(answer + 4, ground_n ? (uint32_t)((int32_t)ground / (int32_t)ground_n) : r32(A_DEFAULT));
        w32(answer + 8, rest_n ? (uint32_t)((int32_t)rest / (int32_t)rest_n) : r32(A_DEFAULT));
        registers_back();
        SPARE(COMPILED | NO_V0);
        return R[RA];
    default:
        return leave_it(pc);
    }
}

/* On the stack: where to keep the lowest of kind 12 (only counted when nothing before it was lower), what to answer when
 * there is nothing, and whether the lowest is wanted instead of the average. */
int floor_height(void)
{
    enum { TO_STAND_ON = 1 << 0 | 1 << 2 | 1 << 10 | 1 << 12 };
    Walk w;
    uint32_t sum = 0, n = 0, where;
    int32_t lowest = 0x7FFFFFFF, lowest_12;

    registers_kept();
    where = r32(R[SP] + 0x10);
    lowest_12 = i32(where);
    begin(&w, R[A1], R[A2], R[A3]);
    for (; find(&w, TO_STAND_ON); w.at += 8) {
        int32_t y = w.from[1];
        n++; sum += (uint32_t)y;
        if (y >= lowest) continue;
        lowest = y;
        if ((w.kind & 14) == 12 && y < lowest_12) lowest_12 = y;
    }
    w32(where, (uint32_t)lowest_12);
    R[V0] = !n ? r32(R[SP] + 0x14) : r32(R[SP] + 0x18) ? (uint32_t)lowest : (uint32_t)((int32_t)sum / (int32_t)n);
    SPARE(COMPILED);
    return 1;
}
