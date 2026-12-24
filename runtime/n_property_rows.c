/* Two functions that ask an entry's properties for two rows (a "before" and an "after" of the same pair of numbers, 0x100 to
 * one side or the other of a position) and hand each to another function, and the one that handles the second pair's
 * rows (USA 8001AD68, 80022C9C, 80022DA0). Names are guesses. */
#include "parts.h"
#include "n_object.h"

int read_property(void);
int record_release_refs(void);
uint32_t rows_referenced(uint32_t pc);

/* read_property (n_read_property.c) for the first element of property `key` at `at`, the row's length left at sp+0x28, the
 * way these callers all lay it out. */
static void ask_row(uint32_t o, uint32_t key, uint32_t at)
{
    uint32_t sp = R[SP];
    R[A0] = o;
    R[A1] = key;
    R[A2] = at;
    R[A3] = 0;
    w32(sp + 0x10u, sp + 0x28u);
    w32(sp + 0x14u, 1u);
    w32(sp + 0x18u, 0);
    w32(sp + 0x1Cu, 0);
    w32(sp + 0x20u, 0);
    read_property();
}

/* Object a0, position a1, side a2 (2 or not): for properties 0x13B and 0x13C each a row is found at the position one side or
 * the other of a1 and passed, with its length, to 8001ACAC (a0: the property's number). */
uint32_t pair_rows_handed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x40, 0x30, 3);
        R[S2] = R[A0];
        R[S1] = R[A1];
        R[S0] = R[A2];
        ask_row(R[S2], R[S0] == 2 ? 0x13Bu : 0x13Cu, R[S0] == 2 ? R[S1] - 0x100u : R[S1] + 0x100u);
        if (R[V0] && r32(R[SP] + 0x28u)) {
            R[A0] = 0x13Bu;
            R[A1] = R[V0];
            R[A2] = r32(R[SP] + 0x28u);
            DEAD(NO_V0);
            CALL(8001ACAC, 3, 8001ADF0);
        }
        ask_row(R[S2], R[S0] == 2 ? 0x13Cu : 0x13Bu, R[S1]);
        if (R[V0] && r32(R[SP] + 0x28u)) {
            R[A0] = 0x13Cu;
            R[A1] = R[V0];
            R[A2] = r32(R[SP] + 0x28u);
            DEAD(NO_V0);
            CALL(8001ACAC, 3, 8001AE4C);
        }
        SPARE(COMPILED);
        return frame_out(0x40, 0x30, 3);
    default:
        return leave_it(pc);
    }
}

/* The same for 0x208 and 0x209, handed to 80022DA0 with a count of 0x14 and then 0xC (and a3 = 1). */
uint32_t pair_rows_referenced(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x40, 0x30, 3);
        R[S2] = R[A0];
        R[S1] = R[A1];
        R[S0] = R[A2];
        ask_row(R[S2], R[S0] == 2 ? 0x209u : 0x208u, R[S0] == 2 ? R[S1] - 0x100u : R[S1] + 0x100u);
        if (R[V0] && r32(R[SP] + 0x28u)) {
            R[A0] = r32(R[SP] + 0x28u);
            R[A1] = R[V0];
            R[A2] = 0x14u;
            R[A3] = 1u;
            DEAD(NO_V0);
            CALL_OURS(rows_referenced, 80022DA0, 4, 80022D28);
        }
        ask_row(R[S2], R[S0] == 2 ? 0x208u : 0x209u, R[S1]);
        if (R[V0] && r32(R[SP] + 0x28u)) {
            R[A0] = r32(R[SP] + 0x28u);
            R[A1] = R[V0];
            R[A2] = 0xCu;
            R[A3] = 1u;
            DEAD(NO_V0);
            CALL_OURS(rows_referenced, 80022DA0, 4, 80022D88);
        }
        SPARE(COMPILED);
        return frame_out(0x40, 0x30, 3);
    default:
        return leave_it(pc);
    }
}

/* a0 references (a1 points at them: each is either an entry's name, odd, or the address of a record) are each looked up in
 * the table the game keeps at 80061030+8, which holds for every group the address where its records start (eight bytes each,
 * the owner's name at +4): the one for this reference. Then, a2 bit 3: the entry is asked for (800142B4, with a2|2 and a3);
 * otherwise its count of references is let go (a3 times, or minus that with bit 2). The search for a record starts where
 * the last one was found, if that is further on. */
uint32_t rows_referenced(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 6);
        R[S1] = R[A0];
        R[S2] = R[A1];
        R[S3] = R[A2];
        R[S4] = R[A3];
        R[S0] = 0;
        R[S5] = 0x80061030u;
        do {
            uint32_t ref = r32(R[S2]);
            if (ref & 1) {
                uint32_t first = r32(r32(R[S5] + 8u) + ((ref >> 13) & 0x3FCu)), s0 = R[S0];
                if (s0 == 0 || s0 < first) s0 = first;
                while (r32(s0 + 4u) != ref) s0 += 8u;
                R[S0] = s0;
            } else R[S0] = ref;
            if (R[S3] & 8) {
                R[A0] = R[S0];
                R[A1] = R[S3] | 2u;
                R[A2] = R[S4];
                DEAD(NO_V0);
                CALL(800142B4, 3, 80022E60);
                R[S2] += 4u;
            } else {
                R[A1] = R[S3] & 4 ? 0u - R[S4] : R[S4];
                R[A0] = R[S0];
                record_release_refs();
                R[S2] += 4u;
            }
        } while (--R[S1] != 0);
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 6);
    default:
        return leave_it(pc);
    }
}
