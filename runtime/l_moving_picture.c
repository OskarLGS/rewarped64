/* A small picture that moves, unpacked from its film: in the extra code file, which is at a fixed address
 * (docs/11, "The code of the level files"). What this file spends is spent here: 99% of its instructions.
 * A film is a list of pieces. Some are the colours, some a whole picture, some only what changes from the picture
 * before: a mask with a bit for each point, and the new points. Each may be packed in one of two ways, or not. */
#include "parts.h"
#include "n_object.h"

static inline uint32_t sar(uint32_t v, int by) { return (uint32_t)((int32_t)v >> by); }

enum { /* the player's record */
    P_CLOCK = 0x00, P_NEXT = 0x14, P_WIDTH = 0x18, P_HEIGHT = 0x1C,
    P_PICTURE = 0x34, P_COLOURS = 0x38, P_MASK = 0x3C, P_POINTS = 0x40, P_LAST_4K = 0x44, /* places to unpack to */
    P_FILM = 0x50, /* 0xC: how many pieces; 0x10: their addresses */
};
enum { COLOURS = 1, PICTURE = 2 }; /* what a piece is: the top two bits of its first byte */
enum { CAME_COLOURS = 0x200, CAME_PICTURE = 0x100 };

/* As many pieces as it takes for so many pictures. Answers what came, a bit each. 8006EE04 */
uint32_t film_goes_on(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 6);
        R[S2] = R[A0]; R[S1] = R[A1]; R[S3] = 0;
        R[S4] = r32(r32(R[S2] + P_FILM) + 0xC);
        if ((int32_t)R[S1] > 0) R[S5] = PICTURE;
        while ((int32_t)R[S1] > 0) {
            {
                uint32_t n = r32(R[S2] + P_NEXT);
                if ((int32_t)n >= (int32_t)R[S4]) break;
                R[S0] = r32(r32(R[S2] + P_FILM) + n * 4 + 0x10);
                w32(R[S2] + P_NEXT, n + 1);
            }
            R[A0] = R[S2]; R[A1] = R[S0];
            CALL_AT(0x8006EED0, 2, 8006EE7C);
            R[S3] |= R[V0];
            if (mem_r8(R[S0]) >> 6 == PICTURE) { R[S1]--; w32(R[S2] + P_CLOCK, r32(R[S2] + P_CLOCK) + 0x100); }
        }
        R[V0] = R[S3];
        return frame_out(0x30, 0x10, 6);
    default: return leave_it(pc);
    }
}

/* One piece. 8006EED0 */
uint32_t film_piece(uint32_t pc)
{
    uint32_t what;
    switch (pc) {
    case 0:
        frame_in(0x40, 0x28, 4);
        R[S3] = R[A0]; R[S1] = R[A1];
        what = mem_r8(R[S1]);
        if (what >> 6 == COLOURS) {
            R[A0] = R[S1] + 4; R[A1] = r32(R[S3] + P_COLOURS); R[A2] = what & 7; R[A3] = 0;
            w32(R[SP] + 0x10, 0); w32(R[SP] + 0x14, r32(R[S3] + P_LAST_4K));
            CALL_AT(0x8006F038, 4, 8006EF38);
            R[V0] = CAME_COLOURS;
            return frame_out(0x40, 0x28, 4);
        }
        R[V0] = 0;
        if (what >> 6 != PICTURE) return frame_out(0x40, 0x28, 4);
        R[S0] = what >> 3 & 7; R[S2] = what & 7;
        if (!R[S0]) { /* a whole one */
            if (!R[S2]) return frame_out(0x40, 0x28, 4);
            R[A0] = R[S1] + 1; R[A1] = r32(R[S3] + P_PICTURE); R[A2] = R[S2]; R[A3] = 0;
            w32(R[SP] + 0x10, 0); w32(R[SP] + 0x14, r32(R[S3] + P_LAST_4K));
            CALL_AT(0x8006F038, 4, 8006EF84);
        } else {
            if (R[S0] != 1) return frame_out(0x40, 0x28, 4);
            what = R[S1]; /* what changes: the new points, then the mask, each packed its own way */
            R[A0] = what + (mem_r8(what + 2) << 8 | mem_r8(what + 3)); R[A1] = r32(R[S3] + P_POINTS); R[A2] = mem_r8(what + 1) & 7; R[A3] = 0;
            w32(R[SP] + 0x10, 1); w32(R[SP] + 0x14, r32(R[S3] + P_LAST_4K)); /* 1: if they are not packed, they can stay where they are */
            CALL_AT(0x8006F038, 4, 8006EFBC);
            R[A0] = R[S1] + 4; R[A1] = r32(R[S3] + P_MASK); R[A2] = R[S2]; R[A3] = R[SP] + 0x20;
            w32(R[SP] + 0x10, R[S0]); w32(R[SP] + 0x14, r32(R[S3] + P_LAST_4K));
            R[S0] = R[V0];
            CALL_AT(0x8006F038, 4, 8006EFE0);
            R[A0] = R[V0]; R[A1] = R[S0]; R[A2] = r32(R[S3] + P_PICTURE); R[A3] = r32(R[SP] + 0x20);
            w32(R[SP] + 0x10, mem_r8(R[S1] + 1) & 8); w32(R[SP] + 0x14, r32(R[S3] + P_WIDTH)); w32(R[SP] + 0x18, r32(R[S3] + P_HEIGHT));
            CALL_AT(0x8006F118, 4, 8006F014);
        }
        R[V0] = CAME_PICTURE;
        return frame_out(0x40, 0x28, 4);
    default: return leave_it(pc);
    }
}

/* From (a0) to (a1) by the way it is packed (a2); how much, to where a3 says if anywhere; in the stack, whether it may stay where it
 * is, and a place for the last 4 KB. Answers where it is. 8006F038 */
uint32_t unpacked(uint32_t pc)
{
    uint32_t from, way;
    switch (pc) {
    case 0:
        way = R[A2]; from = R[A0];
        frame_in(0x20, 0x10, 3);
        R[S1] = R[A1]; R[S2] = R[A3];
        if (way != 2) R[S0] = 0;
        if (way == 1) {
            R[S0] = mem_r8(from) << 8 | mem_r8(from + 1);
            from += 2;
            if (r32(R[SP] + 0x30)) R[S1] = from;
            else {
                R[A0] = R[S1]; R[A1] = from; R[A2] = R[S0];
                CALL(800480F0, 3, 8006F0C4);
            }
        } else if (way == 2) {
            R[A0] = from; R[A1] = R[S1];
            CALL_AT(0x8006F7E0, 2, 8006F0D8);
            R[S0] = R[V0];
        } else if (way == 3) {
            R[A0] = from; R[A1] = R[S1]; R[A2] = r32(R[SP] + 0x34);
            CALL_AT(0x8006F8A8, 3, 8006F0F0);
            R[S0] = R[V0];
        }
        if (R[S2]) w32(R[S2], R[S0]);
        R[V0] = R[S1];
        return frame_out(0x20, 0x10, 3);
    default: return leave_it(pc);
    }
}

/* Packed the simplest way: a byte says how many times to write the next one, less one; or, less than 0, how many plain ones
 * follow. For more than fit in it, 0 and -128: the number is in the two bytes after. No times at all is the end. Answers
 * how much came out. 8006F7E0 */
uint32_t unpack_repeated(uint32_t pc)
{
    uint32_t from = R[A0], to = R[A1];
    (void)pc;
    for (;;) {
        int32_t n = (int8_t)mem_r8(from++);
        if (n < 0) {
            n = -n;
            if (n == 128) { n = (int32_t)(mem_r8(from) << 8 | mem_r8(from + 1)); from += 2; }
            while (n--) { mem_w8(to, mem_r8(from)); to++; from++; }
        } else {
            uint32_t v;
            if (n) n++;
            else {
                n = (int32_t)(mem_r8(from) << 8 | mem_r8(from + 1)); from += 2;
                if (!n) break;
            }
            v = mem_r8(from++);
            while (n--) mem_w8(to++, v);
        }
    }
    R[V0] = to - R[A1];
    return R[RA];
}

/* The points of a picture that change: the mask (a1) has a bit for each, the new ones (a0) come one after another, and they go
 * onto the picture (a2); a3: how many. In the stack: whether the mask is written down by columns, eight points wide; how wide and
 * how high it is. 8006F118 */
uint32_t points_changed(uint32_t pc)
{
    uint32_t from = R[A0], mask = R[A1], to = R[A2], left = R[A3], bit;
    const uint32_t by_columns = r32(R[SP] + 0x10), across = sar(r32(R[SP] + 0x14), 3), high = r32(R[SP] + 0x18);
    uint32_t column = 0, row = 0;
    (void)pc;
    SPARE(COMPILED | NO_V0);
    if ((int32_t)left <= 0 || (by_columns && ((int32_t)high <= 0 || (int32_t)across <= 0))) return R[RA];
    for (;;) {
        uint32_t bits = mem_r8(by_columns ? mask + row + column * high : mask++);
        if (by_columns && ++column == across) { column = 0; row++; }
        if (!bits) to += 8;
        else for (bit = 0x80; bit; bit >>= 1, to++) {
            if (!(bits & bit)) continue;
            mem_w8(to, mem_r8(from)); from++;
            if (!--left) return R[RA];
        }
        if (by_columns && row == high) return R[RA];
    }
}

/* Packed by what came before: of eight things at a time a byte says which are a plain one (1) and which are a stretch seen already,
 * in two bytes: how long, less two, and where in the last 4 KB, which are kept apart, going round (a2). Place 0 is the end. The
 * plain ones are together, behind the bytes that say, as far as the first four tell. Answers how much came out. 8006F8A8 */
uint32_t unpack_seen_before(uint32_t pc)
{
    const uint32_t start = R[A1], last = R[A2];
    uint32_t says = R[A0] + 4, to = start, at = 1, bit;
    uint32_t from = says + (mem_r8(R[A0]) << 24 | mem_r8(R[A0] + 1) << 16 | mem_r8(R[A0] + 2) << 8 | mem_r8(R[A0] + 3));
    (void)pc;
    for (;;) {
        const uint32_t bits = mem_r8(says++);
        for (bit = 0x80; bit; bit >>= 1) {
            uint32_t v = mem_r8(from++);
            if (bits & bit) {
                mem_w8(to++, v);
                mem_w8(last + at, v);
                at = (at + 1) & 0xFFF;
            } else {
                uint32_t n = (v >> 4) + 2, seen = (v & 15) << 8 | mem_r8(from++);
                if (!seen) { R[V0] = to - start; return R[RA]; }
                do {
                    v = mem_r8(last + seen);
                    mem_w8(to++, v);
                    mem_w8(last + at, v);
                    seen = (seen + 1) & 0xFFF;
                    at = (at + 1) & 0xFFF;
                } while (--n);
            }
        }
    }
}
