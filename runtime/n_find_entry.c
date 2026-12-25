/* find_entry (800142B4): where an entry of a level file is in memory. Things in the game point at entries
 * through a reference word: either still the entry's name (odd), or, once looked up, the address of the
 * entry's record, whose first word is where the entry is when its page is loaded (odd while it is not).
 * The second argument says whether the first is the reference or already the record; a third, when not
 * zero, asks for the page to be kept (counted as in use).
 *
 * The common case, nearly always: the name already looked up, the page loaded, nothing to count. It is done with
 * no stack frame. For the rest, the game's own functions: the lookup by name (80014B04), which page a loaded entry
 * is of (8001418C), and to have a page brought in or counted (80014024), which waits for the disc. A reference with
 * the special value that means "no entry" answers -10; an entry whose page could not be brought in, 0. */
#include "parts.h"
#include "n_object.h"

int entry_address(uint32_t ref, uint32_t flags, uint32_t keep, uint32_t *at) /* 1 with *at, or 0: there is more to do, nothing touched */
{
    uint32_t record = ref, w;

    if (!(flags & 2)) {
        w = mem_r32(record);
        if (w == 0x6396347Fu) { *at = (uint32_t)-10; return 1; }
        if (w & 1) return 0;
        record = w;
    }
    w = mem_r32(record);
    if ((w & 1) || keep) return 0;
    *at = w;
    return 1;
}

#ifdef R64_FIRST_GAMES
/* The second game's (80014260, docs/12) is the same, with the game's functions elsewhere: the usual case is done, the rest left to it. */
int second_find_entry(void) { SPARE(COMPILED); return entry_address(R[A0], R[A1], R[A2], &R[V0]); }
#endif

uint32_t find_entry(uint32_t pc)
{
    uint32_t a;
    switch (pc) {
    case 0:
        if (entry_address(R[A0], R[A1], R[A2], &R[V0])) return R[RA];
        frame_in(0x20, 0x10, 3);
        R[S0] = R[A0]; R[S1] = R[A1]; R[S2] = R[A2];
        if (!(R[S1] & 2)) {
            a = r32(R[S0]);
            if (a & 1) {
                R[A0] = a;
                DEAD(NO_V0);
                CALL(80014B04, 1, 80014308);
                w32(R[S0], R[V0]);
                R[S0] = R[V0];
            } else R[S0] = a;
        }
        a = r32(R[S0]);
        if (a & 1) { /* its page is not here */
            R[A0] = a; R[A1] = R[S1]; R[A2] = R[S2]; R[A3] = r32(R[S0] + 4);
            DEAD(NO_V0);
            CALL(80014024, 4, 8001436C);
            R[V0] = r32(R[S0]);
            if (R[V0] & 1) R[V0] = 0;
        } else {
            if (R[S2]) {
                R[A0] = a;
                DEAD(NO_V0);
                CALL(8001418C, 1, 8001433C);
                if (R[V0]) {
                    R[A0] = r32(R[V0] + 0x14); R[A1] = R[S1]; R[A2] = R[S2]; R[A3] = r32(R[S0] + 4);
                    DEAD(NO_V0);
                    CALL(80014024, 4, 80014354);
                }
            }
            R[V0] = r32(R[S0]);
        }
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}
