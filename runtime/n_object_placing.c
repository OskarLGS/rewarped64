/* Putting one object's picture-making record together for the library that draws it (USA 8001CD80). Takes three small
 * pieces of the frame's scratch heap, builds a turn matrix from the object's angle and a fixed one, hands them to the
 * library, and writes a record (kind 3, the size and place of a rectangle from a table) that the draw list picks up.
 * Names are guesses. Nothing is kept in C across a call: the values live in the saved registers and the stack. */
#include "parts.h"
#include "n_object.h"

int sine(void), cosine(void);
uint32_t script_ask_for_slot(uint32_t pc);

enum { HEAP = 0x80061A78, TABLE = 0x8006AEC8 };

static uint32_t take(uint32_t n)
{
    uint32_t at = r32(HEAP + 0xC) + 8u, p = r32(at);
    w32(at, p + n);
    return p;
}

uint32_t object_placing(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t o, other;
        frame_in(0xE8, 0xC0, 8);
        R[S1] = HEAP;
        R[S6] = R[A1];
        R[S4] = R[A0];
        R[S5] = R[A2];
        R[S2] = take(0x10);
        R[S7] = take(0x40);
        R[S0] = take(0x40);
        R[S3] = TABLE + R[A3] * 8u;
        o = R[S4];
        other = R[S6];
        if (R[S5] == 0 || o == 0 || r32(o + 0xE8u) == 0 || other == 0 || r32(other + 0xE8u) == 0) goto finish;
        if (mem_r8(r32(other + 0xE8u)) != 1) goto finish;
        if (r32(o + 0xACu) & 0x100u) goto finish;
        if (((r32(R[GP] + 0xA8u) >> (R[A3] & 31u)) & 1u) == 0) {
            R[A0] = o;
            R[A1] = other;
            R[A2] = R[A3];
            DEAD(NO_V0);
            CALL_OURS(script_ask_for_slot, 8001CD28, 3, 8001CE84);
        }
        R[A1] = r32(HEAP + 0xC) + 0x2034u;
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(8004D464, 2, 8001CE94);
        R[A0] = r32(HEAP + 0xC) + 0x20u;
        R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(8004F244, 2, 8001CEA4);
        {
            uint32_t sp = R[SP], sn, cs;
            R[A0] = 0x400;
            sine();
            sn = R[V0];
            R[A0] = 0x400;
            cosine();
            cs = R[V0];
            mem_w16(sp + 0x78u, 0x1000);
            mem_w16(sp + 0x7Au, 0);
            mem_w16(sp + 0x7Cu, 0);
            mem_w16(sp + 0x7Eu, 0);
            mem_w16(sp + 0x80u, cs);
            mem_w16(sp + 0x82u, 0u - sn);
            mem_w16(sp + 0x84u, 0);
            mem_w16(sp + 0x86u, sn);
            mem_w16(sp + 0x88u, cs);
            R[S1] = 0x1000;
            R[A0] = 0u - r32(R[S4] + 0x70u);
            sine();
            sn = R[V0];
            R[A0] = 0u - r32(R[S4] + 0x70u);
            cosine();
            cs = R[V0];
            mem_w16(sp + 0x9Cu, sn);
            mem_w16(sp + 0x98u, cs);
            mem_w16(sp + 0x9Au, 0);
            mem_w16(sp + 0x9Eu, 0);
            mem_w16(sp + 0xA0u, 0x1000);
            mem_w16(sp + 0xA2u, 0);
            mem_w16(sp + 0xA4u, 0u - sn);
            mem_w16(sp + 0xA6u, 0);
            mem_w16(sp + 0xA8u, cs);
            R[S0] = 0u - sn;
            R[A0] = sp + 0x78u;
            R[A1] = sp + 0x98u;
            DEAD(NO_V0);
            CALL(8004F404, 2, 8001CF34);
        }
        {
            uint32_t sp = R[SP], v;
            w32(sp + 0x8Cu, (uint32_t)((int32_t)r32(R[S4] + 0x60u) >> 8));
            v = (r32(R[S6] + 0x100u) & 0x10u) ? 0xFFDA8000u : 0xFFE57000u;
            w32(sp + 0x90u, (uint32_t)((int32_t)(r32(R[S4] + 0x64u) + v) >> 8));
            R[A0] = sp + 0xB8u;
            R[A1] = sp + 0xBCu;
            w32(sp + 0x94u, (uint32_t)((int32_t)r32(R[S4] + 0x68u) >> 8));
            DEAD(NO_V0);
            CALL(8004F6E4, 2, 8001CF94);
        }
        {
            int32_t a = (int16_t)mem_r16(R[S3] + 4u), b = (int16_t)mem_r16(R[S3] + 6u);
            R[A0] = (uint32_t)((a + (int32_t)((uint32_t)a >> 31)) >> 1);
            R[A1] = (uint32_t)((b + (int32_t)((uint32_t)b >> 31)) >> 1);
            DEAD(NO_V0);
            CALL(8004F704, 2, 8001CFCC);
        }
        R[A0] = 0x1EB;
        DEAD(NO_V0);
        CALL(8004F724, 1, 8001CFD4);
        {
            uint32_t sp = R[SP], rec = R[S5], f;
            w32(0x800676BCu, sp + 0x78u);
            R[S4] = r32(R[S6] + 0xA8u);
            w32(rec, 0);
            w32(rec + 0x28u, r32(0x8005C244u));
            w32(rec + 0x2Cu, r32(0x8005C264u));
            if (r32(rec + 0x1Cu) & 0x20000000u) {
                w32(rec + 8u, r32(0x8005C314u));
                w32(rec + 0xCu, r32(0x8005C28Cu));
            } else {
                w32(rec + 8u, r32(0x8005C310u));
                w32(rec + 0xCu, r32(0x8005C288u));
            }
            f = r32(rec + 0x1Cu);
            w32(rec + 0x1Cu, f | 0x10000000u);
            R[A0] = rec;
            R[S1] = HEAP;
            R[S0] = 0x800676B0u;
            R[A1] = r32(HEAP + 0xC);
            R[A2] = R[S0];
            DEAD(NO_V0);
            CALL(8003F3AC, 3, 8001D088);
        }
        R[A0] = r32(0x80065D54u);
        DEAD(NO_V0);
        CALL(8004F724, 1, 8001D094);
        {
            uint32_t sp = R[SP];
            R[A0] = r32(sp + 0xB8u);
            R[A1] = r32(sp + 0xBCu);
            DEAD(NO_V0);
            CALL(8004F704, 2, 8001D0A4);
        }
        {
            uint32_t sp = R[SP], rec = R[S2], t = R[S3];
            w32(R[S6] + 0xA8u, R[S4]);
            mem_w8(rec + 3u, 3);
            mem_w8(rec + 7u, 2);
            mem_w8(rec + 4u, 0);
            mem_w8(rec + 5u, 0);
            mem_w8(rec + 6u, 0);
            mem_w16(rec + 0xCu, mem_r16(t + 4u));
            mem_w16(rec + 0xEu, mem_r16(t + 6u));
            mem_w16(rec + 8u, mem_r16(t));
            mem_w16(rec + 0xAu, mem_r16(t + 2u));
            R[A0] = r32(HEAP + 0xC) + 0x20u;
            R[A1] = rec;
            DEAD(NO_V0);
            CALL(8004F244, 2, 8001D104);
            (void)sp;
        }
        {
            uint32_t sp = R[SP], t = R[S3];
            R[A1] = (uint32_t)(int32_t)(int16_t)mem_r16(t);
            R[A2] = (uint32_t)(int32_t)(int16_t)mem_r16(t + 2u);
            R[A3] = (uint32_t)(int32_t)(int16_t)mem_r16(t + 4u);
            R[V0] = (uint32_t)(int32_t)(int16_t)mem_r16(t + 6u);
            R[A0] = sp + 0x18u;
            w32(sp + 0x10u, R[V0]);
            DEAD(NO_V0);
            CALL(8004C194, 4, 8001D120);
        }
        {
            uint32_t sp = R[SP];
            R[A0] = R[S7];
            R[A1] = sp + 0x18u;
            mem_w8(sp + 0x2Fu, 0);
            DEAD(NO_V0);
            CALL(8004D464, 2, 8001D130);
        }
        R[A0] = r32(HEAP + 0xC) + 0x20u;
        R[A1] = R[S7];
        DEAD(NO_V0);
        CALL(8004F244, 2, 8001D140);
    finish:
        SPARE(COMPILED | NO_V0);
        return frame_out(0xE8, 0xC0, 8);
    }
    default:
        return leave_it(pc);
    }
}
