/* The camera when it is told to settle (USA 80024124, 80024330, 8002437C). Names are guesses.
 * camera_settle: if the camera follows an object, asks where the camera's square lies compared with the object and, if it
 * is far on one side, moves the square on one step (80026464 and 80025CE8) before entering it; then copies the object's
 * place and angles into the camera's.
 * camera_flags_cleared: drops what was waiting (and, unless told 0x10, lets the old one go).
 * camera_neighbours_set: remembers which neighbour (0 or 1) is wanted and finds the two squares in the row of the one it is in. */
#include "parts.h"
#include "n_object.h"

int property_value(void);
uint32_t camera_enter(uint32_t pc);
uint32_t camera_settle(uint32_t pc), camera_flags_cleared(uint32_t pc), camera_neighbours_set(uint32_t pc);

enum { V = 0x80065C90, FOLLOWED = 0x8005C640, STATE = 0x8005C634, OUT = 0x80065CF0 };

uint32_t camera_settle(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, o, v;
        frame_in(0x98, 0x80, 4);
        R[S1] = o = r32(FOLLOWED);
        if (o == 0) {
            R[A0] = r32(V + 0xCCu);
            R[A1] = r32(V + 0xD4u);
            R[A2] = r32(V + 0xE0u);
            R[A3] = 0;
            DEAD(NO_V0);
            CALL_OURS(camera_enter, 800215E8, 4, 80024164);
            goto finish;
        }
        R[S3] = 0x7D000;
        R[S2] = 0x80000;
        sp = R[SP];
        R[A0] = r32(V + 0xD4u);
        R[A1] = r32(V + 0xE0u);
        w32(sp + 0x70u, r32(o + 0x60u));
        w32(sp + 0x74u, r32(o + 0x64u));
        R[A2] = sp + 0x18u;
        R[A3] = 0;
        w32(sp + 0x40u, r32(V + 0xCCu));
        w32(sp + 0x44u, r32(V + 0xD4u));
        w32(sp + 0x48u, r32(V + 0xE0u));
        w32(sp + 0x78u, r32(o + 0x68u) + 0x5DC000u);
        w32(sp + 0x10u, 0);
        DEAD(NO_V0);
        CALL(80028740, 4, 800241D4);
        sp = R[SP];
        v = r32(sp + 0x20u) - r32(sp + 0x78u);
        R[S2] |= 0x3400u;
        R[A0] = 1;
        if (!((int32_t)R[S2] < (int32_t)v)) {
            R[A0] = 0;
            if ((int32_t)v < (int32_t)R[S3]) R[A0] = 0xFFFFFFFFu;
        }
        if ((int32_t)R[A0] > 0) {
            R[S0] = sp + 0x40u;
            R[A0] = R[S0];
            R[A1] = sp + 0x70u;
            R[A2] = R[S2];
            R[A3] = 0;
            R[V0] = 1;
            w32(sp + 0x10u, 0);
            w32(sp + 0x14u, 1);
            DEAD(NO_V0);
            CALL(80026464, 4, 80024228);
            sp = R[SP];
            R[A0] = R[S0];
            R[A1] = R[V0];
            R[A2] = sp + 0x60u;
            R[A3] = 0x100;
            DEAD(NO_V0);
            CALL(80025CE8, 4, 8002423C);
            sp = R[SP];
            R[A0] = r32(sp + 0x60u);
            R[A1] = r32(sp + 0x64u);
            R[A2] = r32(sp + 0x68u);
        } else if ((int32_t)R[A0] < 0) {
            R[S0] = sp + 0x40u;
            R[A0] = R[S0];
            R[A1] = sp + 0x70u;
            R[A2] = R[S3];
            R[A3] = 1;
            R[V0] = 1;
            w32(sp + 0x10u, 0);
            w32(sp + 0x14u, 1);
            DEAD(NO_V0);
            CALL(80026464, 4, 8002427C);
            sp = R[SP];
            R[A0] = R[S0];
            R[A1] = R[V0];
            R[A2] = sp + 0x60u;
            R[A3] = 0x100;
            DEAD(NO_V0);
            CALL(80025CE8, 4, 80024290);
            sp = R[SP];
            R[A0] = r32(sp + 0x60u);
            R[A1] = r32(sp + 0x64u);
            R[A2] = r32(sp + 0x68u);
        } else {
            R[A0] = r32(V + 0xCCu);
            R[A1] = r32(V + 0xD4u);
            R[A2] = r32(V + 0xE0u);
        }
        R[A3] = 0;
        DEAD(NO_V0);
        CALL_OURS(camera_enter, 800215E8, 4, 800242BC);
        o = R[S1];
        w32(OUT, r32(o + 0x60u));
        w32(OUT + 4u, r32(o + 0x64u));
        w32(OUT + 8u, r32(o + 0x68u));
        w32(OUT + 0xCu, r32(o + 0x6Cu) & 0xFFFu);
        v = (r32(o + 0x70u) + 0x800u) & 0xFFFu;
        w32(OUT + 0x10u, v);
        w32(OUT + 0xB4u, v);
        w32(OUT + 0x14u, r32(o + 0x74u) & 0xFFFu);
    finish:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x98, 0x80, 4);
    }
    default:
        return leave_it(pc);
    }
}

uint32_t camera_flags_cleared(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        w32(0x80065D88u, 0);
        if (mem_r8(STATE + 0xBu) != 0) w32(STATE + 0x38u, 0);
        else if (R[A0] != 0x10) {
            DEAD(NO_V0);
            CALL(8002513C, 0, 8002436C);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

uint32_t camera_neighbours_set(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t o;
        frame_in(0x30, 0x20, 2);
        R[S0] = V;
        R[S1] = R[A0];
        w32(V + 0xFCu, R[A0]);
        if (r32(V + 0xD4u) != 0 && r32(V + 0xCCu) != 0) {
            uint32_t sp = R[SP], v3, row, tab;
            R[A0] = r32(V + 0xD4u);
            R[A1] = 0x173;
            R[A2] = 0;
            R[A3] = 0;
            w32(sp + 0x10u, 0);
            w32(sp + 0x14u, 2);
            w32(sp + 0x18u, 0);
            property_value();
            o = r32(V + 0xCCu);
            tab = r32(r32(o + 0x10u) + 0x184u);
            v3 = R[V0] * 3u;
            row = r32(o + ((v3 + tab + 1u) << 2) + 0x10u);
            w32(V + 0xD8u, row);
            if (R[S1] == 1) w32(V + 0xDCu, row);
            else w32(V + 0xDCu, r32(o + ((v3 + R[S1] + tab) << 2) + 0x10u));
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x30, 0x20, 2);
    }
    default:
        return leave_it(pc);
    }
}
