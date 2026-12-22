/* What the hero can bump into (USA 8003AF78). The solid parts of a level are not polygons but boxes: each zone is one
 * big box cut in halves, and in halves again, up to a number of times for each of its three directions (all at once,
 * so a box has 2, 4 or 8 children), and the pieces that are solid, or that do something, carry a number that says what.
 * This finds all the marked pieces that touch a given box, which the collisions then look at one by one.
 *
 *   a0  the zone: a corner (three words) and three sides, the first node (16 bits at 0x1C) and how many times each
 *       direction may be cut (0x1E, 0x20, 0x22). A node is 0 (nothing here), an odd number (a marked piece) or where
 *       its children are, counted from the zone
 *   a1  the box: two corners, in 256ths
 *   a2  where to write: two entries about the zone and then, of 8 bytes too, one for each piece: its corner, counted
 *       from the box and in 16ths, its mark and how many cuts deep it is
 *   a3  how many entries there are already; the answer is how many there are now, 512 at most
 *
 * The original is hand-written and keeps its way back in registers and jumps through tables; ours calls itself. It
 * leaves its caller's registers in the scratchpad, and so does ours, since that is compared. */
#include "parts.h"

static struct {
    uint32_t zone, out, n;
    int32_t at[3], side[3], end[3]; /* of the node being looked at, counted from the box's first corner; and the box's sides */
    int32_t cuts[3];
} s;

static void node(uint32_t what, int32_t depth)
{
    int32_t from[3];
    uint32_t i, k, child, n, bits[3], axes = 0;

    what &= 0xFFFF;
    if (!what) return;
    if (what & 1) {
        if ((int32_t)s.n >= 0x200) return;
        w32(s.out, (uint32_t)s.at[0] >> 4 << 16 | (what * 4 & 0xFFF8) | (uint32_t)depth);
        w32(s.out + 4, (uint32_t)s.at[2] >> 4 << 16 | ((uint32_t)s.at[1] >> 4 & 0xFFFF));
        s.out += 8; s.n++;
        return;
    }
    for (i = 3; i--; ) { /* the last direction changes soonest from child to child */
        from[i] = s.at[i];
        bits[i] = 0;
        if (depth < s.cuts[i]) { bits[i] = 1u << axes++; s.side[i] = (int32_t)((uint32_t)s.side[i] >> 1); }
    }
    n = axes ? 1u << axes : 0;
    for (child = 0; child < n; child++) {
        for (k = 0, i = 0; i < 3; i++) if (bits[i]) {
            int32_t half = from[i] + s.side[i];
            if (child & bits[i]) { s.at[i] = half; k |= s.end[i] < half; }
            else { s.at[i] = from[i]; k |= half < 0; }
        }
        if (!k) node(mem_r16(s.zone + what + child * 2), depth + 1);
    }
    for (i = 0; i < 3; i++) { s.at[i] = from[i]; if (bits[i]) s.side[i] = (int32_t)((uint32_t)s.side[i] << 1); }
}

int tree_searched(void)
{
    uint32_t i, box = R[A1], zone = R[A0], out = R[A2];

    for (i = 0; i < 16; i++) w32(0x1F800000 + i * 4, R[S0 + i]);
    mem_w16(out, 0); mem_w16(out + 8, 0);
    for (i = 0; i < 3; i++) {
        s.side[i] = i32(zone + 0xC + i * 4);
        mem_w16(out + 2 + i * 2, s.side[i]);
        s.side[i] = (int32_t)((uint32_t)s.side[i] << 8);
        s.cuts[i] = (int32_t)mem_r16(zone + 0x1E + i * 2);
        mem_w16(out + 10 + i * 2, s.cuts[i]);
        s.at[i] = (int32_t)((r32(zone + i * 4) << 8) - r32(box + i * 4));
        s.end[i] = (int32_t)(r32(box + 12 + i * 4) - r32(box + i * 4));
    }
    s.zone = zone; s.out = out + 16; s.n = R[A3] + 2;
    node(mem_r16(zone + 0x1C), 0);
    R[V0] = s.n;
    SPARE(COMPILED);
    return 1;
}

/* Which piece of the same boxes a point is in (8003C990), going down from the first node by the half the point falls in.
 * The point (a1) is moved to an edge of the piece: with bit 0 of a2 up or down (its top if it is marked; just under it
 * if not), without it to the side just before it. Bit 3 passes over two of the kinds of mark. Answers the mark, or 0. */
int piece_at(void)
{
    uint32_t zone = R[A0], point = R[A1], how = R[A2], what = mem_r16(zone + 0x1C), i, child, depth;
    int32_t at[3], side[3], cuts[3];

    for (i = 0; i < 5; i++) w32(0x1F800000 + i * 4, R[S0 + i]);
    for (i = 0; i < 3; i++) {
        at[i] = (int32_t)((r32(zone + i * 4) << 8) - r32(point + i * 4));
        side[i] = (int32_t)(r32(zone + 0xC + i * 4) << 8);
        cuts[i] = (int32_t)mem_r16(zone + 0x1E + i * 2);
    }
    for (depth = 0; what && !(what & 1); depth++) {
        for (child = 0, i = 0; i < 3; i++) {
            int cut = (int32_t)depth < cuts[i];
            side[i] = (int32_t)((uint32_t)side[i] >> cut);
            child <<= cut;
            if (at[i] + side[i] < 0) { child++; at[i] += side[i]; }
        }
        what = mem_r16(zone + what + child * 2);
    }
    if ((how & 8) && ((what & 0xE) == 6 || (what & 0xE) == 8)) what = 0;
    i = how & 1 ? 1 : 2;
    w32(point + i * 4, r32(point + i * 4) + (uint32_t)(i == 1 && what ? at[1] + side[1] : at[i] - 1));
    R[V0] = what;
    SPARE(COMPILED);
    return 1;
}
