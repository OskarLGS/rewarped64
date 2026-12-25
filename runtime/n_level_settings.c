/* The settings of a level's play record (USA 80021E94, 898 instructions). Names are guesses.
 *
 * What it does, block by block, in the order of the original (B is the settings record at 0x800676B0, P the camera's view
 * record at 0x80065C90, flags is the word at B+0x378, which an earlier step filled from the level's own properties):
 *   1. B's first words point at pieces of the game's own tables, a few counts are set (3, 4, 4, 6), the hero's place relative to
 *      the first table's point is stored in 256ths as three halves, and the property 0x307 sets a count (6 when missing).
 *   2. property 0x185 sets a word of P; 0x186 (only when flag bits 0x1001 are on) gives the start place and a few numbers of the
 *      level's start, a missing property clears them.
 *   3. flag bit 0x400000: property 0x2AA gives four halves. Flag 0x10: property 0x1B5/0x1B6 give an offset and a size for the
 *      camera's box (when a second property is missing, the game's own are used). Flags 0x800004, 8, 0x08000000, 0x40, 0x04000000:
 *      a different set of the five function pointers at B+0x14..+0x24, and for some of them places of a followed thing.
 *   4. property 0x345 (a number), and, with flag 0x01000000, property 0x2ED and two sets of fourteen words copied from two entries
 *      found by name; then (flag 0x08000000 or by the kind of the game's level) four more entries found by name, and for each of
 *      several the picture lookup of every one of their records; the hero's square's value picked from a nibble of a map.
 *   5. With flag 0x10000000 of another word, one more entry found by name (the name by the level's kind) and the same lookup.
 * Registers s0 to s3 are carried from block to block as in the original; the comparison with the original is made at every call. */
#include "parts.h"
#include "n_object.h"

int read_property(void), property_value(void), entry_id_from_name(void), function_table_fill(void);

enum { B = 0x800676B0, P = 0x80065C90, HEROP = 0x80060A90, KIND = 0x80061044 };

static uint32_t ask(uint32_t a0, uint32_t code, uint32_t a2, uint32_t kind, uint32_t out)
{
    uint32_t sp = R[SP];
    R[A0] = a0;
    R[A1] = code;
    R[A2] = a2;
    R[A3] = 0;
    w32(sp + 0x10u, 0);
    w32(sp + 0x14u, kind);
    w32(sp + 0x18u, out);
    w32(sp + 0x1Cu, 0);
    w32(sp + 0x20u, 0);
    read_property();
    return R[V0];
}

static uint32_t name_id(uint32_t name)
{
    R[A0] = name;
    entry_id_from_name();
    return R[V0];
}

static void five_pointers(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e)
{
    w32(B + 0x14u, a);
    w32(B + 0x18u, b);
    w32(B + 0x1Cu, c);
    w32(B + 0x20u, d);
    w32(B + 0x24u, e);
}

/* a point of the level relative to a base, in 256ths: two halves packed (the first even), and a whole */
static uint32_t packed(uint32_t at, uint32_t base_x, uint32_t base_y)
{
    uint32_t v1 = (((int32_t)(r32(at + 0x64u) - base_y)) >> 8) & 0xFFFEu, v0 = (((int32_t)(r32(at + 0x60u) - base_x)) >> 8) & 0xFFFFu;
    return (v1 << 16) | v0;
}

uint32_t level_settings(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, t0 = B - 0x19C0u, hero, v;
        frame_in(0x78, 0x60, 4);
        sp = R[SP];
        R[S0] = B;
        w32(B, t0);
        w32(B + 4u, B - 0x1990u);
        w32(B + 8u, B - 0x18FCu);
        w32(B + 0xCu, B - 0x1A00u);
        w32(B + 0x384u, 3);
        R[S1] = 6;
        w32(B + 0x380u, 4);
        w32(B + 0x37Cu, 4);
        hero = r32(HEROP);
        w32(B + 0x10u, P);
        w32(B + 0x36Cu, 6);
        w32(B + 0x14u, 0x8003F518u);
        mem_w16(B + 0x340u, ((int32_t)(r32(hero + 0x60u) - r32(t0))) >> 8);
        mem_w16(B + 0x342u, ((int32_t)(r32(hero + 0x64u) - r32(t0 + 4u))) >> 8);
        w32(B + 0x344u, ((int32_t)(r32(hero + 0x68u) - r32(t0 + 8u))) >> 8);
        v = ask(r32(P + 0xD4u), 0x307, r32(P + 0xE0u), 0, 0);
        w32(B + 0x30u, v ? mem_r16(v) : 6u);
        /* the view's word from property 0x185 */
        R[S0] = P;
        v = ask(r32(P + 0xDCu), 0x185, r32(P + 0xE0u), 0, 0);
        w32(P + 0x1D98u, v ? r32(v) : 0u);
        /* a table of functions filled once; the flags choose the first pointer */
        R[S0] = B;
        w32(0x800690D4u, r32(B + 0x378u));
        function_table_fill();
        sp = R[SP];
        R[S1] = B;
        v = 0;
        w32(B + 0x28u, (int32_t)r32(B + 0x378u) >= 0 ? 0x80041550u : 0x80041618u);
        if (r32(B + 0x378u) & 0x1001u) v = ask(r32(P + 0xDCu), 0x186, r32(P + 0xE0u), 0, 0);
        if (v != 0) {
            uint32_t a2 = r32(B + 0x378u);
            if (a2 & 1u) w32(B + 0x36Cu, 0xA);
            w32(B + 0x38u, r32(v + 8u));
            w32(B + 0x3Cu, r32(v + 4u));
            w32(B + 0x370u, r32(v + 0xCu));
            w32(GAME + 0x370u, r32(v + 0xCu));
            w32(B + 0x374u, r32(v + 0x10u));
            w32(GAME + 0x374u, r32(v + 0x10u));
            if (a2 & 0x40000000u) {
                w32(B + 0x34u, r32(GAME + 0x238u) << 4);
            } else {
                w32(B + 0x34u, r32(v) << 4);
                w32(GAME + 0x238u, r32(v));
                w32(GAME + 0x1D4u, r32(v));
            }
        } else {
            w32(B + 0x370u, 0);
            w32(B + 0x374u, 0);
            w32(0x800690D0u, 0x80000000u);
        }
        /* block 3 */
        R[S0] = B;
        if (r32(B + 0x378u) & 0x400000u) {
            uint32_t v1 = r32(KIND);
            v = ask(r32(P + 0xDCu), 0x2AA, r32(P + 0xE0u), 3, sp + 0x28u);
            if (r32(v1 + 8u) == 0x28) w32(B + 0x28u, 0x800415A4u);
            if (v != 0) {
                w32(B + 0x98u, (uint32_t)(int32_t)(int16_t)mem_r16(v));
                w32(B + 0x8Cu, (uint32_t)(int32_t)(int16_t)mem_r16(v + 2u));
                w32(B + 0x94u, (uint32_t)(int32_t)(int16_t)mem_r16(v + 4u));
                w32(B + 0x90u, (uint32_t)(int32_t)(int16_t)mem_r16(v + 6u));
            }
        } else {
            w32(B + 0x98u, 0);
        }
        if (r32(B + 0x378u) & 0x10u) {
            uint32_t a2 = ask(r32(P + 0xDCu), 0x1B5, r32(P + 0xE0u), 3, sp + 0x38u);
            if (a2 != 0) {
                if (r32(0x8006087Cu) == 0) {
                    uint32_t a0 = mem_r16(B + 0x6Cu), a3 = mem_r16(B + 0x6Eu), t = r32(B + 0x70u);
                    mem_w16(B + 0x64u, a0);
                    mem_w16(B + 0x66u, a3);
                    w32(B + 0x68u, t);
                    if (r32(GAME + 0x84u) & 0x10000000u) {
                        mem_w16(B + 0x6Cu, a0 - mem_r16(GAME + 0x1B4u));
                        mem_w16(B + 0x6Eu, a3 - mem_r16(GAME + 0x1B8u));
                        w32(B + 0x70u, t - r32(GAME + 0x1BCu));
                    } else {
                        mem_w16(B + 0x6Cu, a0 - mem_r16(a2));
                        mem_w16(B + 0x6Eu, a3 - mem_r16(a2 + 2u));
                        w32(B + 0x70u, t - (uint32_t)(int32_t)(int16_t)mem_r16(a2 + 4u));
                    }
                }
                if (r32(GAME + 0x84u) & 0x10000000u) {
                    w32(B + 0x88u, r32(GAME + 0x1C0u));
                } else {
                    v = (uint32_t)(int32_t)(int16_t)mem_r16(a2 + 6u);
                    w32(B + 0x88u, v);
                    w32(GAME + 0x1C0u, v);
                }
                w32(B + 0x80u, (uint32_t)(int32_t)(int16_t)mem_r16(a2 + 8u));
                w32(B + 0x84u, (uint32_t)(int32_t)(int16_t)mem_r16(a2 + 0xAu));
            }
            R[S0] = P;
            v = ask(r32(P + 0xDCu), 0x1B6, r32(P + 0xE0u), 0, 0);
            if (v != 0) {
                w32(B + 0x74u, r32(v));
                w32(B + 0x78u, r32(v + 4u));
                w32(B + 0x7Cu, r32(v + 8u));
            }
        } else {
            w32(B + 0x88u, 0);
        }
        /* block 4: the five function pointers by the flags */
        R[S0] = B;
        if (r32(B + 0x378u) & 0x800004u) {
            uint32_t a3, t1 = B - 0x19C0u;
            R[S1] = P;
            ask(r32(P + 0xDCu), 0x1B7, r32(P + 0xE0u), 0, 0);
            a3 = r32(0x800690D8u);
            five_pointers(0x80041E88u, 0x80041648u, 0x800418C4u, 0x80042EF8u, 0x80042F70u);
            w32(B + 0x2Cu, 0x8003E520u);
            w32(B + 0x36Cu, 8);
            w32(B + 0x37Cu, 5);
            if (a3 != 0) {
                w32(B + 0x58u, packed(a3, r32(P + 0x60u), r32(t1 + 4u)));
                w32(B + 0x5Cu, ((int32_t)(r32(a3 + 0x68u) - r32(t1 + 8u))) >> 8);
            } else {
                w32(B + 0x58u, 0x80008000u);
                w32(B + 0x5Cu, 0xFFFF8000u);
            }
            a3 = r32(0x80068FD0u);
            if (a3 != 0) {
                w32(B + 0x50u, packed(a3, r32(t1), r32(t1 + 4u)));
                w32(B + 0x54u, ((int32_t)(r32(a3 + 0x68u) - r32(t1 + 8u))) >> 8);
            } else {
                w32(B + 0x50u, 0x80008000u);
                w32(B + 0x54u, 0xFFFF8000u);
            }
        }
        R[S0] = B;
        if (r32(B + 0x378u) & 8u) {
            v = ask(r32(P + 0xDCu), 0x1B8, r32(P + 0xE0u), 0, 0);
            if (v != 0) {
                w32(B + 0x40u, r32(v));
                w32(B + 0x44u, r32(v + 4u));
            }
            five_pointers(0x80041E1Cu, 0x80041C64u, 0x80041D28u, 0x80041CF0u, 0x80041DD8u);
            w32(B + 0x360u, r32(0x80069118u));
        }
        R[S0] = B;
        if (r32(B + 0x378u) & 0x08000000u) {
            v = ask(r32(P + 0xDCu), 0x1B8, r32(P + 0xE0u), 0, 0);
            if (v != 0) {
                w32(B + 0x40u, r32(v));
                w32(B + 0x44u, r32(v + 4u));
            }
            five_pointers(0x80043004u, 0x800428D0u, 0x800429E4u, 0x80042994u, 0x80042ADCu);
            w32(B + 0x2Cu, 0x8003FA00u);
            w32(B + 0x36Cu, 8);
            w32(B + 0x360u, 0x0282C300u);
            w32(B + 0x37Cu, 5);
        }
        R[S1] = B;
        v = r32(B + 0x378u);
        if (v & 0x40u) {
            w32(B + 0x14u, 0x80041E58u);
            w32(B + 0x18u, 0x80041648u);
            w32(B + 0x1Cu, 0x800418CCu);
            w32(B + 0x20u, 0x80042648u);
            w32(B + 0x24u, 0x80042764u);
        }
        if (v & 0x04000000u) {
            v = ask(r32(P + 0xD8u), 0x2F9, r32(P + 0xE0u), 3, sp + 0x48u);
            w32(GAME + 0x2F0u, (uint32_t)(int32_t)(int16_t)mem_r16(v) << 8);
            w32(GAME + 0x2F4u, (uint32_t)(int32_t)(int16_t)mem_r16(v + 2u) << 8);
            w32(GAME + 0x2F8u, (uint32_t)(int32_t)(int16_t)mem_r16(v + 4u) << 8);
            w32(GAME + 0x2FCu, (uint32_t)(int32_t)(int16_t)mem_r16(v + 6u) << 8);
        }
        /* block 5: a number by property_value */
        R[S0] = P;
        R[S2] = 3;
        R[A0] = r32(P + 0xDCu);
        R[A1] = 0x345;
        R[A2] = r32(P + 0xE0u);
        R[A3] = 0;
        w32(sp + 0x10u, 0);
        w32(sp + 0x14u, 3);
        w32(sp + 0x18u, 0);
        property_value();
        sp = R[SP];
        w32(0x800691F8u, R[V0]);
        if (!(r32(B + 0x378u) & 0x01000000u)) goto tail;
        ask(r32(P + 0xD8u), 0x2ED, r32(P + 0xE0u), 3, sp + 0x30u);
        R[S0] = 0;
        w32(sp + 0x50u, name_id(0x80060930u));
        R[A0] = sp + 0x50u;
        R[A1] = 1;
        R[A2] = 0;
        DEAD(NO_V0);
        CALL(800142B4, 3, 800227E0);
        sp = R[SP];
        {
            uint32_t a0 = R[V0], v1 = R[S1];
            do {
                w32(v1 + 0xB8u, r32(a0 + 0x10u));
                a0 += 4;
                R[S0]++;
                v1 += 4;
            } while ((int32_t)R[S0] < 0xE);
        }
        w32(sp + 0x50u, name_id(0x80060938u));
        R[A0] = sp + 0x50u;
        R[A1] = 1;
        R[A2] = 0;
        DEAD(NO_V0);
        CALL(800142B4, 3, 80022824);
        sp = R[SP];
        R[S3] = R[V0];
        R[S0] = 0;
        {
            uint32_t a1 = R[S3], a0 = 0x38;
            do {
                w32(a0 + B + 0xB8u, r32(a1 + 0x10u));
                a1 += 4;
                R[S0]++;
                a0 += 4;
            } while ((int32_t)R[S0] < 0xE);
        }
        w32(B + 0x128u, r32(B + 0xB8u));
        if (r32(B + 0x378u) & 0x08000000u) {
            w32(B + 0x9Cu, 0xFFFFED40u);
            w32(B + 0x28u, 0x800415A4u);
            w32(B + 0xACu, 0);
            w32(B + 0xB0u, 0);
            R[S1] = r32(R[S3] + 0x48u);
            R[S0] = 0;
            if (mem_r16(R[S1] + 2u) != 0) {
                R[S2] = 8;
                do {
                    R[A0] = R[S1] + R[S2] + 4u;
                    R[A1] = R[S1] + 4u;
                    DEAD(NO_V0);
                    CALL(80019090, 2, 800228C8);
                    R[S0]++;
                    R[S2] += 0x10;
                } while ((int32_t)R[S0] < (int32_t)mem_r16(R[S1] + 2u));
            }
            w32(B + 0xB4u, R[S1] + 8u);
        } else {
            uint32_t kind = r32(r32(KIND) + 8u);
            w32(B + 0x9Cu, 0);
            if (kind == 0x19) {
                w32(sp + 0x50u, name_id(0x80060940u));
                w32(sp + 0x54u, name_id(0x80060948u));
                w32(sp + 0x58u, name_id(0x80060950u));
            } else if (kind == 0xD) {
                w32(sp + 0x50u, name_id(0x80060958u));
                w32(sp + 0x54u, name_id(0x80060960u));
                w32(sp + 0x58u, name_id(0x80060968u));
            } else if (kind == 0x21) {
                w32(sp + 0x50u, name_id(0x80060970u));
                w32(sp + 0x54u, name_id(0x80060978u));
                w32(sp + 0x58u, name_id(0x80060980u));
            } else if (kind == 0x27) {
                w32(sp + 0x50u, name_id(0x80060988u));
                w32(sp + 0x54u, name_id(0x80060990u));
                w32(sp + 0x58u, name_id(0x80060998u));
            }
            sp = R[SP];
            R[A0] = sp + 0x50u;
            R[A1] = 1;
            R[A2] = 0;
            DEAD(NO_V0);
            CALL(800142B4, 3, 800229EC);
            sp = R[SP];
            R[A0] = sp + 0x54u;
            R[A1] = 1;
            R[A2] = 0;
            R[S0] = B;
            w32(B + 0xACu, r32(R[V0] + 0x10u));
            DEAD(NO_V0);
            CALL(800142B4, 3, 80022A0C);
            sp = R[SP];
            R[A0] = sp + 0x58u;
            R[A1] = 1;
            R[A2] = 0;
            w32(B + 0xB0u, r32(R[V0] + 0x10u));
            DEAD(NO_V0);
            CALL(800142B4, 3, 80022A24);
            R[S3] = R[V0];
            w32(B + 0x130u, r32(R[S3] + 0x10u));
            R[S1] = r32(R[S3] + 0x14u);
            R[S0] = 0;
            if (mem_r16(R[S1] + 2u) != 0) {
                R[S2] = 8;
                do {
                    R[A0] = R[S1] + R[S2] + 4u;
                    R[A1] = R[S1] + 4u;
                    DEAD(NO_V0);
                    CALL(80019090, 2, 80022A60);
                    R[S0]++;
                    R[S2] += 0x10;
                } while ((int32_t)R[S0] < (int32_t)mem_r16(R[S1] + 2u));
            }
            w32(B + 0x134u, R[S1] + 8u);
            R[S1] = r32(R[S3] + 0x18u);
            R[S0] = 0;
            if (mem_r16(R[S1] + 2u) != 0) {
                R[S2] = 8;
                do {
                    R[A0] = R[S1] + R[S2] + 4u;
                    R[A1] = R[S1] + 4u;
                    DEAD(NO_V0);
                    CALL(80019090, 2, 80022AAC);
                    R[S0]++;
                    R[S2] += 0x10;
                } while ((int32_t)R[S0] < (int32_t)mem_r16(R[S1] + 2u));
            }
            w32(B + 0x13Cu, R[S1] + 8u);
            R[S1] = r32(R[S3] + 0x1Cu);
            R[S0] = 0;
            if (mem_r16(R[S1] + 2u) != 0) {
                R[S2] = 8;
                do {
                    R[A0] = R[S1] + R[S2] + 4u;
                    R[A1] = R[S1] + 4u;
                    DEAD(NO_V0);
                    CALL(80019090, 2, 80022AF8);
                    R[S0]++;
                    R[S2] += 0x10;
                } while ((int32_t)R[S0] < (int32_t)mem_r16(R[S1] + 2u));
            }
            w32(B + 0xB4u, R[S1] + 8u);
            {
                uint32_t a0 = r32(R[S3] + 0x20u), hero = r32(HEROP), v1 = r32(hero + 0x60u), x;
                w32(B + 0x12Cu, a0);
                a0 += (uint32_t)(((int32_t)r32(hero + 0x68u) >> 19) << 6) + (uint32_t)((int32_t)v1 >> 20);
                x = mem_r8(a0);
                x = ((v1 >> 19) & 1u) ? x >> 4 : x & 0xFu;
                w32(0x80069188u, 0u - (x << 8));
            }
        }
    tail:
        if (r32(B + 0x378u) & 0x10000000u) {
            uint32_t kind = r32(r32(KIND) + 8u), name;
            sp = R[SP];
            R[A1] = 1;
            if (kind == 0x13) name = 0x800609A0u;
            else if (kind == 0x17) name = 0x800609A8u;
            else if (kind == 0x1F) name = 0x800609B0u;
            else if (kind == 5) name = 0x800609B8u;
            else name = 0;
            if (name) w32(sp + 0x5Cu, name_id(name));
            R[A0] = sp + 0x5Cu;
            R[A1] = 1;
            R[A2] = 0;
            DEAD(NO_V0);
            CALL(800142B4, 3, 80022C20);
            R[S3] = R[V0];
            R[S1] = r32(R[S3] + 0x10u);
            R[S0] = 0;
            if (mem_r16(R[S1] + 2u) != 0) {
                R[S2] = 8;
                do {
                    R[A0] = R[S1] + R[S2] + 4u;
                    R[A1] = R[S1] + 4u;
                    DEAD(NO_V0);
                    CALL(80019090, 2, 80022C50);
                    R[S0]++;
                    R[S2] += 0x10;
                } while ((int32_t)R[S0] < (int32_t)mem_r16(R[S1] + 2u));
            }
            w32(B + 0xB4u, R[S1] + 8u);
            w32(B + 0xB8u, r32(R[S3] + 0x14u));
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x78, 0x60, 4);
    }
    default:
        return leave_it(pc);
    }
}
