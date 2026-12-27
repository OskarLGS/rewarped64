/* Makes an object under another (USA 80019CE4). Names and meanings are guesses from what it reads and writes.
 *
 * a0 is the parent (its entry's table at +0x184 and +0x188 says where, from +0x10 of the parent, the entries it may make
 * begin) and a1 which of them. The entry's properties (80032DF8) are asked a good deal: 0xA9 is its kind of object (0x22
 * is the kind that is placed by the game's own list at 0x80068E98+0x378 and may be refused when one is too near the last
 * one made), 0x9F a number of a table of bits (0x8006B688: bit 0 taken, bit 1 asked for by the next), 0x342 whether to
 * mark the bit instead of making it, 0x4B and 0xA4 its position and bounds.
 * A free node is found (the game's spare, or the first child of the root; failing both one is made free by removing
 * one of eight candidates), hung in one of the root's lists, set up (8001A5C8), its table bit taken and its path
 * started (80020670); the new node is answered, or -14 when none was made, -22 when none was free. */
#include "parts.h"
#include "n_object.h"

uint32_t node_tree_found(uint32_t pc);
uint32_t node_set_up(uint32_t pc);

/* The property a0 of the entry at s2 asks for, with nothing else asked: the call every one of them is. */
#define PROP(id, ret) \
    R[A0] = R[S2]; R[A1] = (id); R[A2] = 0; R[A3] = 0; \
    w32(R[SP] + 0x10, 0); w32(R[SP] + 0x14, 2); w32(R[SP] + 0x18, 0); \
    DEAD(NO_V0); CALL(80032DF8, 4, ret)

uint32_t object_made(uint32_t pc)
{
    uint32_t sp, t;
    switch (pc) {
    case 0:
        frame_in(0x58, 0x30, 8);
        R[S7] = R[A0];
        R[A0] = R[A1];
        if (R[S7] == 0) goto L3FC;
        R[S5] = 0;
        R[S4] = 0;
        t = r32(R[S7] + 0x10);
        R[V1] = ((R[A0] + r32(t + 0x184) + r32(t + 0x188)) << 2) + R[S7];
        R[S2] = r32(R[V1] + 0x10);
        R[S0] = 2;
        PROP(0xA9, 80019D64);
        if (R[V0] == 0) goto L54;
        PROP(0x9F, 80019D88);
        if ((int32_t)R[V0] <= 0) goto LBC;
        PROP(0x9F, 80019DAC);
        R[V0] = (int32_t)R[V0] < 5;
        if (R[V0] == 0) goto LBC;
    L54:
        R[S4] = 1;
    LBC:
        if (R[S4] != 0 && r32(R[GP] + 0x218u) != 0) { R[V0] = 0xFFFFFFF2u; goto out; }
        R[S0] = 2;
        PROP(0xA9, 80019DF8);
        R[V1] = 0x22;
        if (R[V0] != R[V1]) goto LF00;
        R[S3] = 0x80068E98u;
        if (r32(R[S3] + 0x380) == 0) goto LED8;
        sp = R[SP];
        R[A1] = 0x4B; R[A2] = 0; R[A3] = 0;
        w32(sp + 0x10, 0); w32(sp + 0x14, 2); w32(sp + 0x18, 0); w32(sp + 0x1C, 0); w32(sp + 0x20, 0);
        R[A0] = R[S2];
        DEAD(NO_V0);
        CALL(80032710, 4, 80019E3C);
        sp = R[SP];
        R[A1] = 0x4B; R[A2] = 0; R[A3] = 0;
        R[A0] = r32(R[S3] + 0x380);
        R[S1] = R[V0];
        w32(sp + 0x10, 0); w32(sp + 0x14, 2); w32(sp + 0x18, 0); w32(sp + 0x1C, 0); w32(sp + 0x20, 0);
        DEAD(NO_V0);
        CALL(80032710, 4, 80019E68);
        R[V1] = r32(R[S3] + 0x380);
        R[S0] = R[V0];
        if (R[V1] == 0) goto LED8;
        R[A0] = (uint32_t)(int32_t)i16(R[S1]);
        R[A1] = (uint32_t)(int32_t)i16(R[S0]);
        DEAD(NO_V0);
        CALL(80032250, 2, 80019E88);
        R[V0] = (int32_t)R[V0] < 0x28;
        if (R[V0] == 0) goto LEDC;
        R[A0] = (uint32_t)(int32_t)i16(R[S1] + 4);
        R[A1] = (uint32_t)(int32_t)i16(R[S0] + 4);
        DEAD(NO_V0);
        CALL(80032250, 2, 80019EA4);
        R[V0] = (int32_t)R[V0] < 0x28;
        if (R[V0] == 0) goto LEDC;
        R[A1] = (uint32_t)(int32_t)i16(R[S0] + 2) + 0x190u;
        R[A0] = (uint32_t)(int32_t)i16(R[S1] + 2);
        DEAD(NO_V0);
        CALL(80032250, 2, 80019EC0);
        R[V0] = (int32_t)R[V0] < 0x28;
        if (R[V0] == 0) goto LED8;
        R[S5] = r32(R[S3] + 0x378);
        w32(0x80069218u, R[S2]);
        goto LF00;
    LED8:
        R[V1] = 0x10000;
    LEDC:
        R[V1] = 0x19000;
        R[S5] = 0;
        w32(0x80068E98u + 0x37C, R[V1]);
        w32(0x80068E98u + 0x378, 0);
        w32(0x80069218u, R[S2]);
    LF00:
        R[S0] = 2;
        PROP(0x9F, 80019F20);
        PROP(0x9F, 80019F40);
        R[S0] = 2;
        R[S1] = 0x8006B688u;
        R[V0] = r32((R[V0] << R[S0]) + R[S1]);
        if (R[V0] & PAL(1, 2)) goto LFBC;
        PROP(0x9F, 80019F80);
        PROP(0x9F, 80019FA0);
        R[V0] = r32((R[V0] << R[S0]) + R[S1]) & R[S0];
        if (R[V0] == 0) goto LA004;
    LFBC:
        PROP(0xA9, 80019FD8);
        R[V1] = 0x22;
        if (R[V0] != R[V1]) { R[V0] = 0xFFFFFFF2u; goto out; }
        R[V1] = 0x80068E98u;
        w32(R[V1] + 0x37C, r32(R[V1] + 0x37C) + 0x19000u);
        goto L3FC;
    LA004:
        PROP(0x342, 8001A020);
        R[V0] &= 1;
        if (R[V0] == 0) goto LA084;
        PROP(0x9F, 8001A048);
        R[S0] = (R[V0] << 2) + R[S1];
        PROP(0x9F, 8001A070);
        R[V1] = r32(R[S0]) | 2u;
        R[V0] = 0xFFFFFFF2u;
        w32(R[S0], R[V1]);
        goto out;
    LA084:
        if (R[S4] != 0) {
            R[S1] = r32(0x80068E98u);
            w32(R[GP] + 0x218u, R[S1]);
            R[S0] = 6;
            goto L13C;
        }
    LA0A0:
        R[V1] = r32(0x80068EE0u);
        R[S1] = R[V1] == 2 ? r32(0x80068EE4u) : r32(0x80068F2Cu);
        R[S0] = 3;
        if (R[S1] != 0) goto L13C;
        R[S1] = 7;
        R[S3] = 0x80019CC0u;
        R[S0] = 0x80068ED8u;
    LA0EC:
        R[A2] = r32(0x8006087Cu) != 0 ? 0x420000u : 0x20000u;
        R[A0] = R[S0];
        R[A1] = R[S3];
        DEAD(NO_V0);
        CALL_OURS(node_tree_found, 80019844, 3, 8001A110);
        R[S1] -= 1;
        if (R[V0] != 0) {
            R[A0] = R[V0];
            R[A1] = 0;
            DEAD(NO_V0);
            CALL(8001AA78, 2, 8001A134);
            goto LA0A0;
        }
        R[S0] -= 8;
        if ((int32_t)R[S1] >= 0) goto LA0EC;
        R[V0] = 0xFFFFFFEAu;
        goto out;
    L13C:
        R[A0] = R[S1];
        R[S6] = 0x80068EA0u;
        R[A1] = (R[S0] << 3) + R[S6];
        DEAD(NO_V0);
        CALL(8001962C, 2, 8001A154);
        R[S4] = 2;
        w32(R[S1] + 4, 3);
        PROP(0x9F, 8001A180);
        R[A0] = R[S1] + 0x20u; R[A1] = 0; R[A2] = 0x20;
        w32(R[S1] + 0xB8, R[V0] << 8);
        DEAD(NO_V0);
        CALL(80048100, 3, 8001A198);
        R[A0] = R[S2]; R[A1] = 0x4B; R[A2] = 0; R[A3] = R[S4];
        w32(R[S1] + 0xF0, R[S2]);
        DEAD(NO_V0);
        CALL(80032EDC, 4, 8001A1B0);
        w32(R[S1] + 0xF8, R[V0] << 8);
        sp = R[SP];
        R[A0] = R[S2]; R[A1] = 0xA4; R[A2] = 0; R[A3] = 0;
        w32(sp + 0x10, sp + 0x28); w32(sp + 0x14, R[S4]); w32(sp + 0x18, 0); w32(sp + 0x1C, 0); w32(sp + 0x20, 0);
        DEAD(NO_V0);
        CALL(80032710, 4, 8001A1E4);
        R[S3] = R[V0];
        if (R[S3] == 0) w32(R[SP] + 0x28, 0);
        PROP(0xA9, 8001A210);
        R[S0] = R[V0];
        PROP(0xAA, 8001A234);
        R[A0] = R[S1]; R[A1] = R[S0]; R[A2] = R[V0];
        R[A3] = r32(R[SP] + 0x28);
        w32(R[SP] + 0x10, R[S3]);
        w32(R[SP] + 0x14, 1);
        DEAD(NO_V0);
        CALL_OURS(node_set_up, 8001A5C8, 6, 8001A254);
        R[S0] = R[V0];
        if (!((int32_t)R[S0] < -0xFE)) {
            R[A0] = R[S1];
            R[A1] = R[S6] + 0x40u;
            DEAD(NO_V0);
            CALL(8001962C, 2, 8001A270);
            R[V0] = R[S0];
            goto out;
        }
        PROP(0x9F, 8001A294);
        R[S0] = (R[V0] << 2) + 0x8006B688u;
        PROP(0x9F, 8001A2C4);
        R[A0] = R[S1]; R[A1] = 0;
        R[V0] = r32(R[S0]) | 1u;
        R[A2] = R[S1] + 0x60u;
        w32(R[S0], R[V0]);
        w32(R[S1] + 0x18, R[S7]);
        DEAD(NO_V0);
        CALL(80020670, 3, 8001A2E4);
        R[V0] = r32(R[GP] + 0x218u);
        R[A1] = R[S6] - 8u;
        if (R[S1] == R[V0]) {
            R[V1] = r32(R[A1] + 0x26C);
            R[V0] = (R[V1] * 3u) << 3;
            R[V1] = r32(0x80061044u) + R[V0];
            R[8] = r32(R[V1] + 0x2E8); R[9] = r32(R[V1] + 0x2EC); R[10] = r32(R[V1] + 0x2F0);
            w32(R[S1] + 0x60, R[8]); w32(R[S1] + 0x64, R[9]); w32(R[S1] + 0x68, R[10]);
            R[V1] = r32(0x80060AC0u);
            R[V0] = 0xFFFFFFFFu;
            R[A0] = R[S1];
            if (R[V1] == R[V0]) {
                w32(R[A1] + 0x174, R[V1]);
                R[A0] = R[S1]; R[A1] = 0x80065DD8u; R[A2] = 1; R[A3] = 0;
                DEAD(NO_V0);
                CALL(8002FF3C, 4, 8001A354);
            }
        }
        R[V0] = r32(r32(R[S1] + 0xC) + 0x10);
        R[V1] = r32(R[V0] + 4);
        R[V0] = 0x300;
        R[A0] = R[S1];
        if (R[V1] == R[V0]) {
            R[A1] = 0x80068EC0u;
            DEAD(NO_V0);
            CALL(8001962C, 2, 8001A380);
        }
        R[V1] = mem_r16(R[S1] + 0xB6);
        R[V0] = 0x22;
        if (R[V1] != R[V0]) { R[V0] = R[S1]; goto out; }
        if (R[S3] != 0 && (r32(R[S3] + 4) & 0x80000u) != 0) goto L3F0;
        if (R[S5] != 0) {
            w32(R[S1] + 0x84, R[S5]);
            w32(R[S1] + 0x88, 0);
            w32(R[S5] + 0x88, R[S1]);
        } else {
            w32(R[S1] + 0x84, 0);
            w32(R[S1] + 0x88, 0);
        }
        R[A0] = 0x19000;
        R[V0] = r32(R[S1] + 0x64);
        R[V1] = r32(0x80069214u);
        R[V0] = R[V0] + R[A0] - R[V1];
        w32(R[S1] + 0x64, R[V0]);
    L3F0:
        w32(0x80069210u, R[S1]);
        R[V0] = R[S1];
        goto out;
    L3FC:
        R[V0] = 0xFFFFFFF2u;
    out:
        SPARE(COMPILED);
        return frame_out(0x58, 0x30, 8);
    default:
        return leave_it(pc);
    }
}
