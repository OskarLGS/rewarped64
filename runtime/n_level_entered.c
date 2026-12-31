/* Going into a level (USA 80014BC8; a0 the page manager's record, 0x80061030, a1 the level's number): its index is read
 * from the disc and put to use, and everything that brings its pages is made ready. The tests go into any level by changing
 * a1 as this begins. In parts (parts.h). Names are guesses.
 *
 * The level's index file, as this uses it:
 *   +0x000  256 words, the first record of each chain of entries looked up by name; numbers in the file, made addresses here
 *   +0x400  how many pages the level has      +0x404  how many entries
 *   +0x408  what the manager keeps at +0x10   +0x520  the entries' records, of 8 bytes, and after them the level's own
 *           settings, whose first word counts the squares it can begin at, 24 bytes each */
#include "parts.h"
#ifndef R64_SMALL
int pages_even; /* the trace's R64_EVEN: the pages start at a multiple of 4 KB (trace_pool.c, docs/14) */
#endif
#include "n_object.h"

enum {
    LEVEL_NOW = 0x80060ABC, LEVEL_NEXT = 0x80060AC0,
    FILES = 0x8006C4D8,      /* three words for each level, when there is a disc: its index and its pages, where and how long */
    KINDS = 0x8005BC98,      /* the kinds of entry, 28 bytes each: at +8 what to do before there are pages, at +0xC after */
    BIG_SLOT = 0x2C, TEXTURES = 0x80060D70, N_KINDS = 0x16,
    M_INDEX = 0x18, M_SLOTS = 0x28, M_MEMORY = 0x2C, M_SMALL = 0x3C8, M_PAGES = 0xA3C
};

/* The memory that the pages between levels need: how much and in how many pieces, by the level. */
static void room_for_level(uint32_t level, uint32_t *size, uint32_t *pieces)
{
    *size = 0x10000; *pieces = 0xFFFFFFFF;
    if (level == 3 || level == 4 || level == 5 || level == 7) { *size = 0x8000; *pieces = 2; }
    else if (level == 0x28) *pieces = 3;
    else if (level == 0x29 || level == 0x2A || level == 0x3A || level == 0x3B) *pieces = 2;
    else if (level == 0x3C) *pieces = 1;
}

uint32_t level_entered(uint32_t pc) /* s3 the manager, s4 and s2 the level */
{
    uint32_t m, v, i, t;
    switch (pc) {
    case 0:
#if defined LEVEL && !defined R64_FIRST_GAMES /* n64/main.c: the poke, with nothing interpreted */
        if (interp_poke[0] && interp_poke[3]-- == 0) R[A1] = interp_poke[2], interp_poke[0] = 0;
#endif
        frame_in(0x138, 0x118, 6);
        R[S3] = m = R[A0];
        R[S4] = R[S2] = R[A1];
        if (r32(m)) goto out; /* in one already */
        w32(LEVEL_NEXT, 0xFFFFFFFF);
        w32(HERO, 0);
        w32(LEVEL_NOW, R[S4]);
        w32(m, 1);
        w32(m + 0xA2C, 0); w32(m + 0xA28, 0); w32(m + 0xA34, 0);
        w32(m + 4, R[S4]);
        w32(m + 0xA38, 0); w32(m + 0xA40, 1);
        R[A0] = R[S4];
        CALL(80016234, 1, 80014C44);

        /* the index: its name is made in the stack, but with a disc where it is is known */
#ifdef R64_EUR /* this one there is a file of for each language */
        if (R[S4] == 0x28 && r32(GAME + 0x2BC)) R[S2] = (r32(GAME + 0x2BC) >> 8) + 0x2C;
#endif
        R[A0] = 0; R[A1] = R[S2];
        CALL(80012288, 2, 80014C50);
        R[A0] = R[SP] + 0x18; R[A1] = R[V0];
        CALL(800480B0, 2, 80014C5C);
        if (r32(R[GP] + 0x2C)) { R[A0] = FILES + R[S2] * 12; R[A2] = 1; }
        else { R[A0] = R[SP] + 0x18; R[A2] = 0; }
        R[A1] = 0; R[A3] = 0;
        CALL(8001242C, 4, 80014CA0);
        m = R[S3]; v = R[V0];
        w32(m + M_INDEX, v);
        w32(m + 0xC, v + 0x520);
        w32(m + 0x10, v + 0x408);
        w32(m + 8, v);
        t = v + r32(v + 0x404) * 8 + 0x520;
        w32(m + 0x14, t);
        R[S1] = 0xFF;
        R[A0] = v; R[A1] = r32(v + 0x404) * 8 + (r32(t) - 1) * 24 + 0x814; /* what is really used of it */
        CALL(80011540, 2, 80014D0C);
        m = R[S3];
        w32(m + M_INDEX, R[V0]);
        for (i = 256; i--; ) { v = r32(m + 8) + i * 4; w32(v, r32(m + 0xC) + r32(v) * 8); }
        R[S1] = 0xFFFFFFFF;

        /* the pages' file */
        R[A0] = 1; R[A1] = R[S2];
        CALL(80012288, 2, 80014D44);
        R[A0] = R[SP] + 0x18; R[A1] = R[V0];
        CALL(800480B0, 2, 80014D50);
        if (r32(R[GP] + 0x2C)) w32(0x80061050, r32(FILES + R[S2] * 12 + 8) & 0xFFFFFF);
        R[A0] = r32(r32(R[S3] + M_INDEX) + 0x400) << 2;
        CALL(800112F8, 1, 80014DA0);
        m = R[S3];
        w32(m + M_PAGES, R[V0]);
        for (i = 0; (int32_t)i < i32(r32(m + M_INDEX) + 0x400); i++) w32(r32(m + M_PAGES) + i * 4, (uint32_t)-0x12); /* no page is here */

        R[S0] = KINDS;
        for (R[S1] = 0; R[S1] < N_KINDS; R[S1]++, R[S0] += 0x1C)
            if ((v = r32(R[S0] + 8))) { CALL_AT(v, 0, 80014E0C); }

        /* as many big slots, of 64 KB, as there is memory for in one piece; 21 at most */
        w32(R[S3] + M_SLOTS, 0x15);
        R[S1] = 0x15;
        do {
            R[A0] = R[S1] << 16;
#ifndef R64_SMALL
            if (pages_even == 1) R[A0] += 0x1000;
#endif
            CALL(800112F8, 1, 80014E30);
#ifndef R64_SMALL
            if (pages_even == 1 && R[V0]) { /* what is before the first multiple of 4 KB, and what is left after, go back as free blocks (n_heap.c) */
                uint32_t p = R[V0], pad = (0u - p) & 0xFFF, size = r32(p - 4) - pad, want = R[S1] << 16;
                if (pad) { w32(p - 4, (pad - 4) | 1); w32(p + pad - 4, size); R[V0] = p + pad; }
                if (size >= want + 4) { w32(p + pad - 4, want); w32(p + pad + want, (size - want - 4) | 1); }
            }
#endif
            w32(R[S3] + M_MEMORY, R[V0]);
            if (R[V0]) break;
#ifndef R64_SMALL
            if (pages_even && (pages_even ^= 3) == 2) continue; /* as many as without this, or it is not done */
#endif
            R[S1]--;
        } while ((int32_t)R[S1] >= 0);
#ifndef R64_SMALL
        if (pages_even) pages_even = 1;
#endif
        m = R[S3];
        w32(m + M_SLOTS, R[S1]);
#ifdef R64_POOL
        guest_slots(r32(m + M_MEMORY), R[S1]);
#endif
        for (i = 0; (int32_t)i < i32(m + M_SLOTS); i++) {
            t = m + i * BIG_SLOT;
            mem_w16(t + 0x32, 1); mem_w16(t + 0x38, i);
            mem_w8(t + 0x3B, 0); mem_w16(t + 0x30, 1);
            w32(t + 0x2C, r32(m + M_MEMORY) + (i << 16));
        }
        R[S0] = i;
        w32(m + M_SMALL, 0x25);
        i = 0;
        do {
            t = m + i * BIG_SLOT;
            mem_w16(t + 0x3D0, 1); mem_w16(t + 0x3D2, 0);
            w32(t + 0x3CC, 0); mem_w8(t + 0x3DB, 0);
        } while ((int32_t)++i < i32(m + M_SMALL));
        R[S1] = i;
        R[A0] = R[S2];
        CALL(80012224, 1, 80014EDC);
        R[A0] = 0x800100A8; R[A1] = R[S0]; R[A2] = R[V0] & 0xFF;
        CALL(80048110, 3, 80014EF0);

        /* the sixteen places of textures: which part of video memory each is, and those that keep a page from before */
        R[S5] = 0x80061030; R[S0] = TEXTURES;
        for (R[S1] = 0; R[S1] < 16; R[S1]++, R[S0] += BIG_SLOT) {
            mem_w16(R[S0] + 6, 2);
            i = R[S1] >> 2; t = R[S1] & 3;
            w32(R[S0] + 0x1C, 0x80000002 | (R[S1] < 8 ? t << 2 : t << 2 | 0x10) | t << 8 | i << 17 | (i & 1) << 7);
            if (R[S1] < 8) { mem_w16(R[S0] + 4, 0x1E); continue; }
            if (mem_r16(R[S0] + 4) - 0x14 >= 2) { mem_w16(R[S0] + 4, 1); continue; }
            R[A0] = r32(R[S0] + 0x18);
            CALL(80014B50, 1, 80014F9C);
            R[S2] = R[V0];
            if ((int32_t)R[S2] < -0xFE) { /* found: an address, not an error */
                R[A0] = 0x800608D8;
                CALL(800120AC, 1, 80014FB4);
                if (r32(R[S0] + 0x18) != R[V0]) {
                    mem_w16(R[S0] + 4, 0x14);
                    v = r32(R[S2]);
                    w32(R[S0] + 0x20, R[S2]);
                    mem_w8(R[S0] + 0xF, 0); mem_w8(R[S0] + 0xE, 0);
                    w32(R[S0] + 0x14, v);
                    w32(r32(R[S5] + M_PAGES) + (uint32_t)((int32_t)v >> 1) * 4, R[S0]);
                    w32(R[S2], r32(R[S0] + 0x1C));
                    continue;
                }
            }
            mem_w16(R[S0] + 4, 0x15);
            mem_w8(R[S0] + 0xF, 0); mem_w8(R[S0] + 0xE, 0);
        }

        R[S1] = 0x10000; R[S0] = 0xFFFFFFFF;
        R[A0] = R[S3]; R[A1] = 0xE;
        CALL(800122E4, 2, 80015038);
        R[A2] = R[V0] * 0xFF90 - 0x1110;
        room_for_level(R[S4], &t, &v);
        R[S1] = t; R[S0] = v;
        w32(R[SP] + 0x10, R[S0]);
        R[A0] = R[S3]; R[A1] = 0; R[A3] = R[S1];
        CALL(80015230, 4, 800150B4);
        R[S0] = KINDS;
        for (R[S1] = 0; R[S1] < N_KINDS; R[S1]++, R[S0] += 0x1C)
            if ((v = r32(R[S0] + 0xC))) { CALL_AT(v, 0, 800150D8); }
    out:
        R[V0] = (uint32_t)-0xFF;
        SPARE(COMPILED);
        return frame_out(0x138, 0x118, 6);
    default:
        return leave_it(pc);
    }
}
