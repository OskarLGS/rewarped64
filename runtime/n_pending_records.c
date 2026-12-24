/* The list of things waiting to be set up (USA 8001AE64): records of twelve bytes (a name, a place for the thing's address,
 * and a kind), the game's count of them in its small variables at +0x21C. A name's page may not be there yet; each picture the
 * list is walked backwards and what can be done is done, the record being taken out of the list when it is. Name is a guess. */
#include "parts.h"
#include "n_object.h"

/* a0 (an object of the game: its +0x10 is its kind's record) a1 (the kind of record to deal with: -1 for any). Kind 0x13B
 * (loading the thing whose name's second byte pair is the entry's) is done when the table (8006B688) says the entry is held:
 * the thing's address is looked up (8001ABF8) once and the thing is given a first turn (8001A844) unless it is marked as
 * ended (+0xAC bit 24) or hidden (+0x100 bit 16); kind 0x13C asks the kind's own entry for it, and is marked done (kind 0) once
 * it has an address. v0 is not read by whoever calls. */
uint32_t pending_records_settle(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 7);
        R[S6] = R[A0];
        R[S5] = R[A1];
        w32(GAME + 0x378u, 0);
        w32(GAME + 0x380u, 0);
        w32(GAME + 0x37Cu, 0x19000u);
        R[S2] = r32(R[GP] + 0x21Cu) - 1u;
        if ((int32_t)R[S2] < 0) goto done;
        R[S4] = 0x8006B688u;
        R[S3] = 0x80067A38u;
        R[S0] = R[S3] + R[S2] * 12u;
        for (;;) {
            if (R[S5] == 0xFFFFFFFFu || R[S5] == r32(R[S0] + 8u)) {
                uint32_t kind = r32(R[S0] + 8u);
                if (kind == 0x13Bu) {
                    uint32_t held;
                    R[S1] = r32(R[S0]) & 0x00FFFF00u;
                    held = r32(R[S4] + (R[S1] >> 6));
                    if (!(held & 1)) goto remove;
                    if (r32(R[S0] + 4u) == 0) {
                        R[A0] = R[S1];
                        DEAD(NO_V0);
                        CALL(8001ABF8, 1, 8001AFE0);
                        w32(R[S0] + 4u, R[V0]);
                        if (R[V0] == 0) goto remove;
                    }
                    R[A0] = r32(R[S0] + 4u);
                    if (r32(R[A0] + 0xACu) & 0x01000000u) goto remove;
                    if (r32(R[A0] + 0x100u) & 0x10000u) goto remove;
                    R[A1] = 1;
                    DEAD(NO_V0);
                    CALL(8001A844, 2, 8001B020);
                remove:
                    if ((int32_t)(R[S2] + 1u) < (int32_t)r32(R[GP] + 0x21Cu)) {
                        uint32_t i;
                        for (i = R[S2] + 1u; (int32_t)i < (int32_t)r32(R[GP] + 0x21Cu); i++) {
                            uint32_t from = R[S3] + i * 12u, to = from - 12u;
                            w32(to, r32(from));
                            w32(to + 4u, r32(from + 4u));
                            w32(to + 8u, r32(from + 8u));
                        }
                    }
                    w32(R[GP] + 0x21Cu, r32(R[GP] + 0x21Cu) - 1u);
                } else if (kind == 0x13Cu) {
                    uint32_t name = r32(R[S0]), held;
                    R[S1] = name & 0x00FFFF00u;
                    held = r32(R[S4] + (R[S1] >> 6));
                    if (!(held & 1) && (name & 0xFFu) < 0x10u) {
                        R[A0] = r32(R[S6] + 0x10u) + (name & 0xFFu) * 4u + 0x194u;
                        R[A1] = 1;
                        R[A2] = 0;
                        DEAD(NO_V0);
                        CALL(800142B4, 3, 8001AF5C);
                        R[A1] = mem_r8(R[S0] + 3u);
                        R[A0] = R[V0];
                        DEAD(NO_V0);
                        CALL(80019CE4, 2, 8001AF68);
                        w32(R[S0] + 4u, R[V0]);
                        if (!((int32_t)R[V0] < (int32_t)0xFFFFFF02u)) goto remove;
                    }
                    if (r32(R[S0] + 4u) == 0) {
                        R[A0] = R[S1];
                        DEAD(NO_V0);
                        CALL(8001ABF8, 1, 8001AF90);
                        w32(R[S0] + 4u, R[V0]);
                    }
                    w32(R[S0] + 8u, 0);
                    goto next;
                }
            }
        next:
            R[S2] -= 1u;
            if ((int32_t)R[S2] < 0) break;
            R[S0] -= 12u;
        }
    done:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x30, 0x10, 7);
    default:
        return leave_it(pc);
    }
}
