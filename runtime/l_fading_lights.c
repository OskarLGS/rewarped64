/* Glows that are born at a place, swell and fade by how far along they are (docs/11, "The code of the level files"). Each
 * keeps three limits in its record (0x16C, 0x170 and 0x174), where it passes from one stage to the next; in each stage it
 * tells the script, through its colour word, which of a few ways to go on, and now and then it flickers with the picture
 * count. The piece is in four level files. Written by hand from piece 1BC66C2CA2E6086D. */
#include "stretch.h"

enum { O_TYPE_OF = 0xB4, O_LIMIT_1 = 0x16C, O_LIMIT_2 = 0x170, O_LIMIT_3 = 0x174, O_GONE_BY = 0x168, O_WAY = 0xE8, O_COLOURS = 0x120,
       O_GROWS = 0x118, O_STEPS = 0x13C, O_PHASE = 0xD8, O_LATER = 0x5C };

/* The colour word: its second byte is the way the script goes, so it is cleared, and then maybe given one of the ways */
static inline uint32_t without_way(uint32_t o) { return get(O_COLOURS) & 0xFFFF00FFu; }
static inline uint32_t without_tint(uint32_t o) { return get(O_COLOURS) & 0xFF00FFFFu; }

/* Born: the colour word given its tint of 6 and the growth and steps asked for */
static inline void born(uint32_t o, uint32_t grows, uint32_t steps)
{
    put(O_GROWS, grows); put(O_STEPS, steps); put(O_COLOURS, without_tint(o) | 0x60000);
}

/* Takes the stage's way from one of three numbers the script gave it, and goes by it */
static inline void takes_way(uint32_t o, uint32_t own, uint32_t put_in)
{
    put(O_WAY, r32(OWN(own))); put(O_COLOURS, put_in);
}

/* After the colour has been set, the same tail: what the game keeps for later, and on */
static inline void gives_later(uint32_t o) { put(O_LATER, game(0x184)); }

/* The two last stack words say whether the picture count has turned a round: "(a) and not (b)" in one */
static inline uint32_t both_and_not(void)
{
    const uint32_t b = r32(R[S6] - 4) == 0, a = r32(R[S6] - 8);
    const uint32_t v = a ? b : 0;
    stack_moves(-2);
    return v;
}

/* A number of the stack, grown by a little and scaled */
static inline void grown(uint32_t add, uint32_t by) { w32(TOP, sar((add + r32(TOP)) * by, 8)); }

/* A round of the picture count: pushed as a 1 when it has come round */
static inline void count_round(uint32_t every) { push((int32_t)r32(S_PICTURE) % (int32_t)every == 0); }

/* Where it begins, by kind, then its stage limits, then the way of its first and next stages */
void light_starts(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, k;
    switch (at) {
    case 0x000:
        put(O_COLOURS, without_tint(o) | 0x60000);
        put(O_GROWS, 0x1F4); put(O_STEPS, 0xFFFFFFC9);
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0);
        stack_moves(3);
        put(O_LIMIT_1, 0x5AA000); put(O_LIMIT_2, 0x7D0000);
        k = get(O_TYPE_OF);
        if (k == 0xF0009) { put(0x94, 0); GO(0x098); }
        if (k == 0xF0017 || k == 0xF0021) { put(0x94, 0xA00); GO(k == 0xF0017 ? 0x114 : 0x124); }
        if (k == 0xF0018 || k == 0xF0022) { put(0x94, 0x600); GO(0x19C); }
        if (k == 0xF0019 || k == 0xF0023) { put(0x94, 0x200); GO(0x214); }
        if (k == 0xF001A || k == 0xF0024) { put(0x94, 0xE00); GO(0x28C); }
        gives_later(o);
        GO(0x2F0);
    case 0x0A8:
        put(O_GROWS, 0x2D); put(O_STEPS, 0xFFFFFFC9);
        gives_later(o);
        GO(0x2F0);
    case 0x11C: GO(0x124);
    case 0x134: case 0x1AC: case 0x224: case 0x29C:
        put(0x80, 0x1028); put(0x78, 0x1028); put(0x7C, 0x1000); put(O_LIMIT_1, 0x7D0000); put(O_LIMIT_2, 0xAF0000);
        gives_later(o);
        GO(0x2F0);
    case 0x2F8:
        v = r32(TOP);
        put(O_GONE_BY, v);
        stack_moves(-1);
        if ((int32_t)0xFA0000 < (int32_t)v) { takes_way(o, 2, without_way(o) | 0x600); GO(0x348); }
        if ((int32_t)get(O_LIMIT_2) < (int32_t)v) { takes_way(o, 1, without_way(o) | 0x600); GO(0x39C); }
        if ((int32_t)get(O_LIMIT_1) < (int32_t)v) { takes_way(o, 0, without_way(o) | 0x1A00); GO(0x3F0); }
        count_round(0x78);
        GO(0x428);
    case 0x350: case 0x3A4: case 0x3F8: case 0x500:
        gives_later(o);
        GO(0x2F0);
    case 0x430:
        v = both_and_not();
        if (!v) goto bright;
        GO(0x468);
    case 0x470: grown(0xB33, 0x4B); GO(0x498);
    case 0x4A8: w32(TOP, 0x1999 + r32(TOP)); GO(0x4C0);
    case 0x4C8:
    bright:
        takes_way(o, 0, without_way(o) | 0x1A00);
        GO(0x4F8);
    case 0x574:
        put(O_GROWS, 0x2D); put(O_STEPS, 0xFFFFFFC9); put(O_COLOURS, without_tint(o) | 0x60000);
        GO(0x5AC);
    }
}

/* The second kind of glow: its limits are bigger and its start sets the size of its first picture */
void light_stages(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, k;
    switch (at) {
    case 0x5B4:
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0);
        stack_moves(3);
        put(O_LIMIT_1, 0x6D6000); put(O_LIMIT_2, 0x177000); put(O_LIMIT_3, 0x384000);
        k = get(O_TYPE_OF);
        if (k == 0xF000C) GO(0x624);
        if (k == 0xF000D) GO(0x65C);
        if (k == 0xF000E) GO(0x694);
        if (k == 0xF000F) GO(0x6CC);
        gives_later(o);
        GO(0x724);
    case 0x634: case 0x66C: case 0x6A4: case 0x780: case 0x7FC: case 0x84C: case 0x89C: case 0x9A4:
        gives_later(o);
        GO(0x724);
    case 0x6DC:
        put(O_LIMIT_1, 0x1194000); put(O_LIMIT_3, 0x401000); put(O_LIMIT_2, 0x401000);
        gives_later(o);
        GO(0x724);
    case 0x72C: {
        const uint32_t l1 = get(O_LIMIT_1);
        v = r32(TOP);
        mem_w16(o + 0x20, 0);
        put(O_GONE_BY, v); put(0x7C, 0x1000);
        stack_moves(-1);
        if ((int32_t)(l1 + 0x1F4000) < (int32_t)v) { put(O_WAY, 0); GO(0x778); }
        if ((int32_t)l1 < (int32_t)v) {
            const uint32_t a = (int32_t)(sar(v - l1, 8) << 12) / 0x1F40;
            mem_w16(o + 0x20, a);
            const uint32_t b = (int32_t)(sar(l1 + 0x1F4000 - v, 8) << 12) / 0x1F40;
            const uint32_t keep = without_way(o);
            put(0x7C, b); put(O_WAY, r32(OWN(2))); put(O_COLOURS, keep);
            GO(0x7F4);
        }
        if ((int32_t)get(O_LIMIT_3) < (int32_t)v) { takes_way(o, 1, without_way(o)); GO(0x844); }
        if ((int32_t)get(O_LIMIT_2) < (int32_t)v) { takes_way(o, 0, without_way(o)); GO(0x894); }
        count_round(0x5A);
        GO(0x8CC);
    }
    case 0x8D4: case 0xCD0:
        v = both_and_not();
        if (!v) { takes_way(o, 0, without_way(o) | 0x1A00); GO(at == 0x8D4 ? 0x99C : 0xD98); }
        GO(at == 0x8D4 ? 0x90C : 0xD08);
    case 0x914: case 0xD10: grown(0xE66, 0x4B); GO(at == 0x914 ? 0x93C : 0xD38);
    case 0x94C: case 0xD48: w32(TOP, 0x1999 + r32(TOP)); GO(at == 0x94C ? 0x964 : 0xD60);
    case 0x96C: case 0xD68:
    bright:
        takes_way(o, 0, without_way(o) | 0x1A00);
        GO(at == 0x96C ? 0x99C : 0xD98);
    }
}

/* The third: three stages and a fourth that dwindles; its size follows how far along it is */
void light_stages_two(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, k;
    switch (at) {
    case 0x9CC:
        put(O_GROWS, 0x2D); put(O_STEPS, 0xFFFFFFC9); put(O_COLOURS, without_tint(o) | 0x60000);
        w32(OWN(0), 0); w32(OWN(1), 0);
        stack_moves(2);
        put(O_LIMIT_1, 0x7D0000);
        k = get(O_TYPE_OF);
        if (k == 0xF000A) GO(0xA48);
        if (k == 0xF000B) GO(0xA7C);
        gives_later(o);
        GO(0xAAC);
    case 0xA54: case 0xA88: case 0xB00: case 0xB78: case 0xBF8: case 0xC48: case 0xC98: case 0xDA0:
        gives_later(o);
        GO(0xAAC);
    case 0xAB4:
        v = r32(TOP);
        mem_w16(o + 0x20, 0);
        put(O_GONE_BY, v); put(0x78, 0x1000); put(0x80, 0x1000);
        stack_moves(-1);
        if ((int32_t)0x1388000 < (int32_t)v) { put(O_WAY, 0); GO(0xAF8); }
        if ((int32_t)0x128E000 < (int32_t)v) {
            const uint32_t s = (int32_t)(sar(0x1388000 - v, 8) * 0x666) / 0xFA0;
            const uint32_t keep = without_way(o);
            put(0x80, s); put(0x78, s); put(O_WAY, r32(OWN(1))); put(O_COLOURS, keep);
            GO(0xB70);
        }
        if ((int32_t)0x9C4000 < (int32_t)v) {
            const uint32_t s = 0x666 + (int32_t)(sar(0x128E000 - v, 8) * 0x999) / 0x8CA0;
            const uint32_t keep = without_way(o);
            put(0x80, s); put(0x78, s); put(O_WAY, r32(OWN(1))); put(O_COLOURS, keep);
            GO(0xBF0);
        }
        if ((int32_t)get(O_LIMIT_1) < (int32_t)v) { takes_way(o, 1, without_way(o)); GO(0xC40); }
        if ((int32_t)0x177000 < (int32_t)v) { takes_way(o, 0, without_way(o)); GO(0xC90); }
        count_round(0x5A);
        GO(0xCC8);
    }
}

/* The fourth: how far along it is chooses a stage's end and then, from time to time, a pulse of size */
void light_pulses(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v;
    switch (at) {
    case 0xDCC: case 0x104C:
        put(O_COLOURS, without_tint(o) | 0x60000);
        put(O_GROWS, 0xFA); put(O_STEPS, 0);
        if (at == 0x104C) put(0x94, 0x400); else put(0x94, 0);
        put(O_PHASE, 0); put(0xE4, 0);
        GO(at == 0xDCC ? 0xE1C : 0x109C);
    case 0xE24: case 0x10A4: {
        const uint32_t last = at == 0xE24 ? 0x1194000 : 0xFA0000;
        v = r32(TOP);
        put(O_GONE_BY, v);
        stack_moves(-1);
        if ((int32_t)last < (int32_t)v) { put(O_COLOURS, without_way(o)); GO(at == 0xE24 ? 0xE68 : 0x10E4); }
        if (0xBB8000 < (int32_t)v) { put(O_COLOURS, without_way(o)); GO(at == 0xE24 ? 0xEB4 : 0x1130); }
        if (0x6D6000 < (int32_t)v) { put(O_COLOURS, without_way(o)); GO(at == 0xE24 ? 0xF00 : 0x117C); }
        if ((int32_t)r32(S_PICTURE) % 0x5A) GO(get(O_PHASE) ? (at == 0xE24 ? 0xFB0 : 0x122C) : (at == 0xE24 ? 0xF98 : 0x1214));
        GO(at == 0xE24 ? 0xF3C : 0x11B8);
    }
    case 0xE70: case 0xEBC: case 0xF0C: case 0xFE4:
        if (at != 0xFE4) put(O_PHASE, 0);
        GO(0xE1C);
    case 0x10EC: case 0x1138: case 0x1188: case 0x1260:
        if (at != 0x1260) put(O_PHASE, 0);
        GO(0x109C);
    case 0xF44: case 0x11C0: grown(0xB33, 0x34); GO(at == 0xF44 ? 0xF6C : 0x11E8);
    case 0xF80: case 0x11FC:
        GO(get(O_PHASE) ? (at == 0xF80 ? 0xFB0 : 0x122C) : (at == 0xF80 ? 0xF98 : 0x1214));
    case 0xFA0: case 0x121C: put(O_PHASE, 0x100); GO(at == 0xFA0 ? 0xFB0 : 0x122C);
    case 0xFB8: case 0x1234:
        put(O_COLOURS, without_way(o) | 0x1A00);
        GO(at == 0xFB8 ? 0xFDC : 0x1258);
    }
}

/* The shapes: how a glow is sized, from a number the script gives; and its swell, by pictures of its animation */
void light_shapes(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, w;
    switch (at) {
    case 0x1874: put(0x6C, 0); put(0x74, 0); GO(0x188C);
    case 0x1894:
        v = r32(TOP);
        w = size_of(r32(ARG(1)));
        w = sar(w, 8);
        put(0x64, v); put(0x7C, w);
        stack_moves(-1);
        if (0x1000 < (int32_t)w) put(0x7C, 0x1000);
        GO(0x18E0);
    case 0x18F0: push(get(0x7C) << 2); GO(0x1910);
    case 0x1918:
        if (get(O_TYPE_OF) != 0xF001E) GO(0x19AC);
        put(0x80, 0x1000); put(0x78, 0x1000);
        GO(0x194C);
    case 0x1954:
        put(0xEC, 0xFFFFFE00u);
        push(get(0xEC) + 0x200);
        GO(0x197C);
    case 0x1984:
        v = get(0xEC) + 0x200;
        if ((int32_t)v < 0xF01) { push(get(0xEC) + 0x200); GO(0x197C); }
        DONE;
    case 0x19B4:
        put(0xEC, 0xFFFFFF00u);
        push(get(0xEC) + 0x100);
        GO(0x19DC);
    case 0x19E4:
        v = get(0xEC) + 0x100;
        if ((int32_t)v < 0xF01) { push(get(0xEC) + 0x100); GO(0x19DC); }
        DONE;
    case 0x1BCC:
        if (r32(ARG(5)) != 0xFFFFFF00u) GO(0x1BF0);
        /* fall through */
    case 0x1BF8:
        put(0x94, r32(ARG(4)));
        GO(0x1C0C);
    case 0x1C18:
        v = r32(TOP) + r32(ARG(2));
        w = (get(O_COLOURS) & 0xFFFFFF00u) | 2;
        mem_w16(o + 0x28, 0); mem_w16(o + 0x2A, 0); mem_w16(o + 0x2C, 0);
        put(0x88, v); put(0x118, r32(ARG(1))); put(O_COLOURS, w);
        stack_moves(-1);
        GO(0x1C68);
    case 0x1C70:
        v = 0x147 + r32(TOP);
        put(0x80, 0); put(0x7C, v); put(0x78, v); put(0xAC, 0x2000040);
        stack_moves(-1);
        GO(0x1CA8);
    case 0x1CB4:
        push3((uint32_t)i16(o + 0x20), 0x1000, 0x111);
        GO(0x1CDC);
    case 0x1CE4:
        v = r32(TOP);
        mem_w16(o + 0x20, v);
        w = get(0x78) - 0x10;
        put(0x88, sar(0xFFF83000u * r32(S_STEP), 10) + get(0x88));
        put(0x7C, w); put(0x78, w);
        stack_moves(-1);
        DONE;
    }
}
