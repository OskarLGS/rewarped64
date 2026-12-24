/* Making and removing the nodes of the tree (USA 8001A42C to 8001ACAC; see n_node_tree.c for how they hang together).
 * Names and meanings are guesses from what each reads and writes.
 *
 * A node is one record of 0x140 bytes or more: +0 whether it is in use (1), +4 its state (3 once made), +0xC and +0x10 the
 * entry it was made from, +0x18 a number kept for finding it, +0x44 parent, +0x48 next sibling, +0x4C first child, +0xB4
 * the kind (upper half) and the number within it (lower half), +0xB8 an index into a table of bits at 0x8006B688. */
#include "parts.h"
#include "n_object.h"

uint32_t node_tree_found(uint32_t pc);
uint32_t node_set_up(uint32_t pc);
uint32_t node_removed(uint32_t pc);

enum { ROOT = 0x80068EE0u, FIRST_FREE = 0x80068E98u, MARK_TABLE = 0x8006B688u, LIST = 0x80067A38u };

/* Where the root keeps its first child. */
static uint32_t root_slot(void)
{
    return r32(ROOT) == 2 ? ROOT + 4u : ROOT + 0x4Cu;
}

/* Makes a node of kind a1 and number a2 under the node a0: takes a free one (the one the game keeps at 0x80068E98, or the
 * root's first child; failing both, with a7's flag stack word nonzero, it makes room by removing one of eight candidates
 * found by the test at 80019CC0), hangs it under a0, sets it up (8001A5C8, with a3 and two words of the stack) and clears
 * 32 bytes at +0x20. Answers the node, or the error of the set-up if that is one of the real ones, or -22 when there was
 * none free (USA 8001A42C). */
uint32_t node_made(uint32_t pc)
{
    uint32_t sp;
    switch (pc) {
    case 0:
        frame_in(0x40, 0x18, 9);
        sp = R[SP];
        R[S6] = r32(sp + 0x54);
        R[S7] = R[A0];
        R[S4] = R[A1];
        R[S5] = R[A2];
        R[S8] = R[A3];
        if (R[S4] == 0 && R[S5] == 0) {
            R[V0] = 0x80070000u;
            R[S2] = r32(FIRST_FREE);
            w32(R[GP] + 0x218u, R[S2]);
            goto test;
        }
    again:
        R[V0] = 2;
        R[V1] = r32(ROOT);
        R[A0] = ROOT;
        R[S2] = r32(root_slot());
        if (R[S2] != 0) goto make;
        if (R[S6] == 0) goto test;
        R[S1] = 7;
        R[S3] = 0x80019CC0u;
        R[S0] = 0x80068ED8u;
    loop:
        R[A2] = r32(0x8006087Cu) != 0 ? 0x420000u : 0x20000u;
        R[A0] = R[S0];
        R[A1] = R[S3];
        DEAD(NO_V0);
        CALL_OURS(node_tree_found, 80019844, 3, 8001A504);
        R[S1] -= 1;
        if (R[V0] != 0) {
            R[A0] = R[V0];
            R[A1] = 0;
            DEAD(NO_V0);
            CALL(8001AA78, 2, 8001A528);
            goto again;
        }
        R[S0] -= 8;
        if ((int32_t)R[S1] >= 0) goto loop;
    test:
        if (R[S2] == 0) { R[V0] = 0xFFFFFFEAu; goto out; }
    make:
        R[A0] = R[S2];
        R[A1] = R[S7];
        DEAD(NO_V0);
        CALL(8001962C, 2, 8001A540);
        sp = R[SP];
        R[A0] = R[S2];
        R[A1] = R[S4];
        R[A2] = R[S5];
        w32(R[S2] + 4, 3);
        R[V0] = r32(sp + 0x50);
        R[A3] = R[S8];
        w32(sp + 0x14, 0);
        w32(sp + 0x10, R[V0]);
        DEAD(NO_V0);
        CALL_OURS(node_set_up, 8001A5C8, 6, 8001A568);
        R[S0] = R[V0];
        R[A0] = R[S2] + 0x20u;
        R[A1] = 0;
        R[A2] = 0x20;
        DEAD(NO_V0);
        CALL(80048100, 3, 8001A57C);
        R[V0] = R[S0];
        R[V1] = (int32_t)R[V0] < -0xFE;
        if (R[V1] != 0) R[V0] = R[S2];
    out:
        SPARE(COMPILED);
        return frame_out(0x40, 0x18, 9);
    default:
        return leave_it(pc);
    }
}

/* Fills in the node a0, new under its parent: a1 is its kind, a2 its number, a3 and the stack words say more (the first
 * the owner's number, the second whether to look up the property of its path instead of clearing it). Most of the record
 * is zeroed; the parent's turn, place and scales are copied when the parent is itself a node of the first sort, or
 * starting values are set; a node in state 3 then looks up its entry in the game's table of kinds. Answers -255 when
 * all is well, -14 when it cannot be made, -27 when its entry has no picture to give (USA 8001A5C8). */
uint32_t node_set_up(uint32_t pc)
{
    uint32_t node, kind, parent, i, sp, table, entry, a0, v0, v1, a1;
    switch (pc) {
    case 0:
        frame_in(0x38, 0x20, 4);
        sp = R[SP];
        node = R[S0] = R[A0];
        R[S1] = R[A1];
        R[S2] = R[A2];
        R[S3] = R[A3];
        if (r32(sp + 0x4C) == 0) {
            w32(node + 0xB8, 0); w32(node + 0xF0, 0); w32(node + 0xF8, 0); w32(node + 0x120, 0);
            goto common;
        }
        R[A1] = 0x47; R[A2] = 0;
        w32(sp + 0x10, 0); w32(sp + 0x14, 2); w32(sp + 0x18, 0);
        R[A0] = r32(node + 0xF0);
        R[A3] = 0;
        DEAD(NO_V0);
        CALL(80032DF8, 4, 8001A630);
        w32(R[S0] + 0x120, R[V0]);
    common:
        node = R[S0];
        kind = R[S1];
        parent = r32(node + 0x44);
        w32(node + 0x12C, 0xFFFFFFFEu);
        w32(node + 0xF4, 0);
        w32(node + 0, 1);
        for (i = 0x84; i <= 0xA4; i += 4) w32(node + i, 0);
        w32(node + 0x104, 0); w32(node + 0xEC, 0); w32(node + 0xD8, 0); w32(node + 0x94, 0); w32(node + 0xA8, 0);
        w32(node + 0xB0, 0); w32(node + 0xAC, 0); w32(node + 0x108, 0); w32(node + 0x118, 0); w32(node + 0x110, 0);
        w32(node + 0x128, 0); w32(node + 0x138, 0xFFFF);
        R[V1] = 1;
        if (r32(parent) == 1) {
            w32(node + 0x18, r32(parent + 0x18));
            for (i = 0x60; i <= 0x80; i += 4) w32(node + i, r32(parent + i));
        } else {
            w32(node + 0x18, 0);
            w32(node + 0x6C, 0); w32(node + 0x70, 0); w32(node + 0x74, 0);
            w32(node + 0x78, 0x1000); w32(node + 0x7C, 0x1000); w32(node + 0x80, 0x1000);
        }
        if ((int32_t)kind >= 4 && ((int32_t)kind < 6 || kind == 0x1D)) w32(node + 0x18, 0);
        v1 = r32(node + 4);
        R[V1] = v1;
        v0 = 0xFFFFFFF2u;
        if (v1 != 3) { R[V0] = v0; goto out; }
        table = r32(0x80061044u) + (kind << 2) + 0x10u;
        R[V1] = table;
        R[V0] = 0xFFFFFFF2u;
        if (r32(table) == 0x6396347Fu || !((int32_t)kind < 0x80)) goto out;
        R[A0] = table; R[A1] = 1; R[A2] = 0;
        DEAD(NO_V0);
        CALL(800142B4, 3, 8001A78C);
        node = R[S0];
        kind = R[S1];
        w32(node + 0xC, R[V0]);
        w32(node + 0x10, R[V0]);
        R[V1] = (int32_t)R[V0] < -0xFE;
        if (R[V1] == 0) { R[V0] = 0xFFFFFFF2u; goto out; }
        w32(node + 0x40, node);
        w32(node + 0x58, 0); w32(node + 0x50, 0); w32(node + 0x5C, 0);
        R[V1] = r32(FIRST_FREE);
        entry = R[A0] = r32(node + 0xC);
        w32(node + 0xB4, (kind << 16) | R[S2]);
        w32(node + 0xE8, 0); w32(node + 0xD0, 0);
        w32(node + 0x54, R[V1]);
        v1 = mem_r16(node + 0xB4);
        R[V1] = r32(entry + 0x1C);
        v0 = r32(r32(entry + 0x10) + 0x10);
        a1 = mem_r16(((v0 + v1) << 1) + R[V1]);
        R[A1] = a1;
        a0 = node;
        if (a1 == 0xFF) { R[V0] = 0xFFFFFFE5u; goto out; }
        R[A0] = a0;
        R[A2] = R[S3];
        R[A3] = r32(R[SP] + 0x48);
        DEAD(NO_V0);
        CALL(8001D2D4, 4, 8001A818);
        R[V0] = (int32_t)R[V0] < -0xFE ? 0xFFFFFF01u : 0xFFFFFFF2u;
    out:
        SPARE(COMPILED);
        return frame_out(0x38, 0x20, 4);
    default:
        return leave_it(pc);
    }
}

/* Takes the node a0 out of use, and its children first (each with the same a1: whether the script event 0x1A00 is sent
 * to them); frees its bit in the table at 0x8006B688, hangs it back under the root and answers -255. Never touches the
 * node the game keeps in gp+0x218 unless it is that one it was asked to remove, and then the root gets the first node
 * back (USA 8001A844). */
uint32_t node_removed(uint32_t pc)
{
    uint32_t node, child, tab, slot, sp;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x18, 3);
        R[S1] = R[A0];
        R[S2] = R[A1];
        if (R[S1] == 0) goto out;
        if (R[S1] == r32(R[GP] + 0x218u)) goto out;
        if (R[S2] != 0) {
            sp = R[SP];
            R[A0] = 0; R[A1] = R[S1]; R[A2] = 0x1A00; R[A3] = 0;
            w32(sp + 0x10, 0);
            DEAD(NO_V0);
            CALL(8001DB38, 5, 8001A890);
        }
        R[A0] = r32(R[S1] + 0x4C);
        if (R[A0] != 0) {
            do {
                R[S0] = r32(R[A0] + 0x48);
                R[A1] = R[S2];
                DEAD(NO_V0);
                CALL_OURS(node_removed, 8001A844, 2, 8001A8AC);
                R[A0] = R[S0];
            } while (R[A0] != 0);
        }
        R[A0] = R[S1];
        DEAD(NO_V0);
        CALL(800334D0, 1, 8001A8C0);
        node = R[S1];
        tab = MARK_TABLE + (((int32_t)r32(node + 0xB8) >> 8) << 2);
        w32(tab, r32(tab) & 0xFFFFFFFEu);
        w32(node, 0);
        if (node != r32(R[GP] + 0x218u)) {
            R[A0] = node;
            R[A1] = ROOT;
            DEAD(NO_V0);
            CALL(8001962C, 2, 8001A98C);
            goto out;
        }
        R[S2] = r32(root_slot());
        R[A0] = node;
        R[S1] = ROOT;
        DEAD(NO_V0);
        CALL(8001962C, 2, 8001A930);
        slot = root_slot();
        w32(slot, R[S2]);
        R[V1] = 0x80070000u;
        child = r32(FIRST_FREE);
        w32(child + 0x44, 0); w32(child + 0x4C, 0); w32(child + 0x48, 0);
        w32(R[GP] + 0x218u, 0);
    out:
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x28, 0x18, 3);
    default:
        return leave_it(pc);
    }
}

/* Removes the node a0 when it is a plain one that is wanted away: not in use by a script (+0xB8 is 0), in use, with
 * number a1 at +0x18 (or, once the event is sent, any number while the word at 0x80065D60 is -1), not marked at +0xAC
 * bit 24, not held at +0x100 bit 16. Sends it the event 0x1A00 first. Answers -255 (USA 8001A9A8). */
uint32_t node_removed_if(uint32_t pc)
{
    uint32_t node, sp;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x18, 2);
        node = R[S0] = R[A0];
        R[S1] = R[A1];
        if (r32(node + 0xB8) != 0) goto out;
        if (r32(node) == 0) goto out;
        if (r32(node + 0x18) != R[S1]) goto out;
        if (r32(node + 0xAC) & 0x01000000u) goto out;
        if (r32(node + 0x100) & 0x10000u) goto out;
        sp = R[SP];
        R[A0] = 0; R[A1] = node; R[A2] = 0x1A00; R[A3] = 0;
        w32(sp + 0x10, 0);
        DEAD(NO_V0);
        CALL(8001DB38, 5, 8001AA2C);
        node = R[S0];
        if (r32(node + 0x18) != R[S1]) {
            R[V1] = r32(0x80065D60u);
            if (R[V1] != 0xFFFFFFFFu) goto out;
        }
        R[A0] = node;
        R[A1] = 0;
        DEAD(NO_V0);
        CALL_OURS(node_removed, 8001A844, 2, 8001AA58);
    out:
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x28, 0x18, 2);
    default:
        return leave_it(pc);
    }
}

/* Goes through all nodes with node_removed_if (the test at 8001A9A8) as the thing to do at each, by way of the walker
 * at 80019A38, with the visiting function 8001997C (USA 8001AA98). a0 is passed on as the number to look for. */
uint32_t nodes_removed_numbered(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A2] = R[A0];
        R[A0] = 0x8001997Cu;
        R[A1] = 0x8001A9A8u;
        DEAD(NO_V0);
        CALL(80019A38, 3, 8001AAB8);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Looks, in the two nodes the game keeps at 0x80068EB8 and 0x80068EC0, for one that the test of 80019AAC (its word +0xB8
 * is a0) says yes to, through 80019844. Answers the first it finds, or 0 (USA 8001ABF8). */
uint32_t two_nodes_searched(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S3] = R[A0];
        R[S1] = 3;
        R[S2] = 0x80020000u;
        R[S0] = 0x80068EB8u;
        for (;;) {
            R[A0] = R[S0];
            R[S0] += 8;
            R[S1] += 1;
            R[A1] = R[S2] - 0x6554u;
            R[A2] = R[S3];
            DEAD(NO_V0);
            CALL_OURS(node_tree_found, 80019844, 3, 8001AC40);
            R[V1] = R[V0];
            if (R[V1] != 0) break;
            if (!((int32_t)R[S1] < 5)) break;
        }
        R[V0] = R[V1];
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}

/* Marks all of the records of a list (12 bytes each, the count at gp+0x21C, from 0x80067A38) with 0x13B at +8
 * (USA 8001AC74). */
int list_marked(void)
{
    uint32_t n = r32(R[GP] + 0x21Cu), i;
    R[V1] = 0;
    if ((int32_t)n > 0) {
        for (i = 0; i < n; i++) w32(LIST + i * 12u + 8, 0x13B);
        R[V1] = n;
        R[V0] = 0;
        R[A0] = LIST + n * 12u;
        R[A2] = 0x13B;
    }
    R[A1] = n;
    SPARE(COMPILED);
    return 1;
}

/* For the a2 words that a1 points at (from the last back to the first), looks in the list at 0x80067A38 for a record
 * whose first word agrees with it in bits 8 to 23; one that does gets the word and a0 at +8; otherwise a new record is
 * added at the end: the word, 0 and a0 (USA 8001ACAC). */
int list_entered(void)
{
    uint32_t a;
    R[11] = R[A0];
    R[V0] = (R[A2] << 2) - 4u;
    R[A2] -= 1;
    R[A1] += R[V0];
    if ((int32_t)R[A2] < 0) { SPARE(COMPILED); return 1; }
    R[12] = LIST;
    R[10] = 0x00FFFF00u;
    for (;;) {
        R[V0] = r32(R[GP] + 0x21Cu);
        R[8] = 0;
        if ((int32_t)R[V0] > 0) {
            R[9] = R[V0];
            R[A0] = R[12];
            for (;;) {
                R[V1] = r32(R[A0]);
                R[A3] = r32(R[A1]);
                R[V1] &= R[10];
                R[V0] = R[A3] & R[10];
                if (R[V1] == R[V0]) {
                    w32(R[A0], R[A3]);
                    w32(R[A0] + 8, R[11]);
                    goto reloaded;
                }
                R[8] += 1;
                R[V0] = (int32_t)R[8] < (int32_t)R[9];
                R[A0] += 12;
                if (R[V0] == 0) break;
            }
        reloaded:
            R[V0] = r32(R[GP] + 0x21Cu);
        }
        a = R[V0];
        R[V0] = R[8] << 1; /* the delay slot of the branch */
        if (R[8] == a) {
            R[V0] = (R[V0] + R[8]) << 2;
            R[V0] += R[12];
            R[A0] = r32(R[A1]);
            R[V1] = R[8] + 1;
            w32(R[V0] + 8, R[11]);
            w32(R[V0] + 4, 0);
            w32(R[GP] + 0x21Cu, R[V1]);
            w32(R[V0], R[A0]);
        }
        R[A2] -= 1;
        R[A1] -= 4;
        if ((int32_t)R[A2] < 0) break;
    }
    SPARE(COMPILED);
    return 1;
}
