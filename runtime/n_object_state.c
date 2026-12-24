/* An object takes a new state, and an object takes another to stand on it (USA 8001D2D4, 8001B328). Names are guesses. */
#include "parts.h"
#include "n_object.h"

int push_frame(void);

/* Where in a table of the object's own kind (base +0x14 words, 4 bytes each) or the entry it has just loaded a state
 * record's number points: 0x3FFF is none, bit 0x4000 says the entry, else the kind. */
static uint32_t state_place(uint32_t o, uint32_t w)
{
    uint32_t idx = w & 0x3FFFu;
    if (w == 0x3FFFu) return 0;
    return r32(r32(o + (w & 0x4000u ? 0x14u : 0xCu)) + 0x14u) + idx * 4u;
}

/* Object a0 goes to state a1 (a record of 16 bytes in its kind's table, +0x20), with a2 arguments from a3: the state's
 * code, entry and the places its three scripts start, a fresh stack with the arguments on it, a frame; the old script, if
 * one was running (+0xD0), is then run once more with message 0x13, and the new one's first part (message 3) when the kind
 * runs scripts as soon as it can. 0xFF is no state (answers -0xE). */
uint32_t object_enter_state(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t o, st, i;
        frame_in(0x28, 0x10, 5);
        R[S0] = o = R[A0];
        R[S2] = R[A2];
        R[S4] = R[A3];
        R[S3] = r32(o + 0xD0u);
        if (R[A1] == 0xFF) {
            R[V0] = 0xFFFFFFF2u;
            SPARE(COMPILED);
            return frame_out(0x28, 0x10, 5);
        }
        w32(o + 0x1Cu, R[A1]);
        R[S1] = st = r32(r32(o + 0xCu) + 0x20u) + (R[A1] << 4);
        w32(o + 0xB0u, r32(st + 4u));
        R[A0] = r32(r32(o + 0x10u) + 0x18u) + ((uint32_t)mem_r16(st + 8u) << 2);
        R[A1] = 1;
        R[A2] = 0;
        DEAD(NO_V0);
        CALL(800142B4, 3, 8001D350);
        o = R[S0];
        st = R[S1];
        w32(o + 0x14u, R[V0]);
        w32(o + 0xC0u, state_place(o, mem_r16(st + 0xEu)));
        w32(o + 0xCCu, state_place(o, mem_r16(st + 0xAu)));
        w32(o + 0xC8u, state_place(o, mem_r16(st + 0xCu)));
        w32(o + 0xD0u, 0);
        w32(o + 0xC4u, o + 0x40u);
        w32(o + 0xBCu, o + 0x40u + (r32(r32(r32(o + 0xCu) + 0x10u) + 0xCu) << 2));
        w32(o + 0xA8u, r32(o + 0xA8u) | 0x20020u);
        w32(o + 0x100u, r32(st));
        for (i = 0; (int32_t)i < (int32_t)R[S2]; i++) {
            uint32_t at = r32(o + 0xBCu);
            w32(at, r32(R[S4] + i * 4u));
            w32(o + 0xBCu, at + 4u);
        }
        R[A0] = o;
        R[A1] = R[S2];
        R[A2] = 0xFFFFu;
        push_frame();
        if (R[S3]) {
            R[A0] = o;
            R[A1] = 0;
            R[A2] = 0xFFFFu;
            push_frame();
            w32(o + 0xC0u, R[S3]);
            R[A0] = o;
            R[A1] = 0x13;
            R[A2] = 0;
            DEAD(NO_V0);
            CALL(80038E28, 3, 8001D4D8);
            R[A1] = R[V0];
            if ((int32_t)R[V0] >= (int32_t)0xFFFFFF02u) {
                SPARE(COMPILED);
                return frame_out(0x28, 0x10, 5);
            }
        } else {
            uint32_t at = r32(o + 0xBCu);
            w32(at, 0);
            w32(o + 0xBCu, at + 4u);
        }
        o = R[S0];
        w32(o + 0xE0u, r32(GAME + 0x54u));
        if (r32(o + 0xC8u) == 0) {
            R[V0] = 0xFFFFFF01u;
        } else if (r32(GAME + 0x50u) != o) {
            R[V0] = 0xFFFFFF01u;
        } else {
            R[A0] = o;
            R[A1] = 0;
            R[A2] = 0xFFFFu;
            push_frame();
            w32(o + 0xC0u, r32(o + 0xC8u));
            R[A0] = o;
            R[A1] = 3;
            R[A2] = 0;
            DEAD(NO_V0);
            CALL(80038E28, 3, 8001D558);
            if ((int32_t)R[V0] >= (int32_t)0xFFFFFF02u) {
                SPARE(COMPILED);
                return frame_out(0x28, 0x10, 5);
            }
            R[V0] = 0xFFFFFF01u;
        }
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 5);
    }
    default:
        return leave_it(pc);
    }
}

/* Object a0 (a2 after it) takes a2 to stand on it. a1 and a3 are boxes of the two (six numbers each, 0 for none). When it
 * carried another already, it keeps the nearer of the two; an object that is itself carried (+0x100 bit 0x200) is
 * refused (-0x1C), though the refused one is noted as carried by a0 all the same. The boxes, grown by the objects' own
 * +0x128 sideways and shrunk upwards and downwards, are each tested against the other's, and a touch sets 0x1000 in the
 * object's flags. */
uint32_t object_carry(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t o, sp;
        frame_in(0x60, 0x40, 6);
        sp = R[SP];
        R[S2] = o = R[A0];
        R[S5] = R[A1];
        R[S3] = R[A2];
        R[S4] = R[A3];
        R[S1] = r32(o + 0x58u);
        if (R[S1] != 0 && R[S1] != R[S3]) {
            if (r32(R[S3] + 0x100u) & 0x200u) {
                w32(R[S3] + 0x58u, o);
                R[V0] = 0xFFFFFFE4u;
                goto out;
            }
            R[S0] = o + 0x60u;
            R[A0] = R[S0];
            R[A1] = R[S1] + 0x60u;
            DEAD(NO_V0);
            CALL(80031A54, 2, 8001B398);
            R[A0] = R[S2] + 0x60u;
            R[A1] = R[S3] + 0x60u;
            R[S0] = R[V0];
            DEAD(NO_V0);
            CALL(80031A54, 2, 8001B3A8);
            if (!((int32_t)R[V0] < (int32_t)R[S0])) {
                if (!(r32(R[S1] + 0x100u) & 0x200u)) {
                    R[V0] = 0xFFFFFFE4u;
                    goto out;
                }
            }
        }
        w32(R[S2] + 0x58u, R[S3]);
        w32(R[S3] + 0x58u, R[S2]);
        if (R[S5] == 0) { R[V0] = 0xFFFFFF01u; goto out; }
        if (R[S4] == 0) { R[V0] = 0xFFFFFF01u; goto out; }
        sp = R[SP];
        if (r32(R[S2] + 0x128u) != 0) {
            w32(sp + 0x10u, r32(R[S5]) + r32(R[S2] + 0x128u));
            w32(sp + 0x14u, r32(R[S5] + 4u));
            w32(sp + 0x18u, r32(R[S5] + 8u) + r32(R[S2] + 0x128u));
            w32(sp + 0x1Cu, r32(R[S5] + 0xCu) - r32(R[S2] + 0x128u));
            w32(sp + 0x20u, r32(R[S5] + 0x10u));
            w32(sp + 0x24u, r32(R[S5] + 0x14u) - r32(R[S2] + 0x128u));
            R[A0] = sp + 0x10u;
            R[A1] = R[S4];
            DEAD(NO_V0);
            CALL(8003191C, 2, 8001B454);
            if (R[V0]) w32(R[S2] + 0xA8u, r32(R[S2] + 0xA8u) | 0x1000u);
        }
        sp = R[SP];
        if (r32(R[S3] + 0x128u) == 0) { R[V0] = 0xFFFFFF01u; goto out; }
        w32(sp + 0x28u, r32(R[S4]) + r32(R[S3] + 0x128u));
        w32(sp + 0x2Cu, r32(R[S4] + 4u));
        w32(sp + 0x30u, r32(R[S4] + 8u) + r32(R[S3] + 0x128u));
        w32(sp + 0x34u, r32(R[S4] + 0xCu) - r32(R[S3] + 0x128u));
        w32(sp + 0x38u, r32(R[S4] + 0x10u));
        w32(sp + 0x3Cu, r32(R[S4] + 0x14u) - r32(R[S3] + 0x128u));
        R[A0] = sp + 0x28u;
        R[A1] = R[S5];
        DEAD(NO_V0);
        CALL(8003191C, 2, 8001B4E4);
        if (R[V0] == 0) { R[V0] = 0xFFFFFF01u; goto out; }
        w32(R[S3] + 0xA8u, r32(R[S3] + 0xA8u) | 0x1000u);
        R[V0] = 0xFFFFFF01u;
    out:
        SPARE(COMPILED);
        return frame_out(0x60, 0x40, 6);
    }
    default:
        return leave_it(pc);
    }
}
