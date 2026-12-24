/* Records that hang from one another (USA 80019624, 8001962C, 800197B0). Names are guesses from what each reads and writes.
 *
 * A node keeps its parent at +0x44 and the next of its parent's children at +0x48; its own first child is at +0x4C,
 * except for a node whose first word is 2, which keeps it at +4 instead. */
#include "parts.h"
#include "n_object.h"

/* Where a node keeps its first child. */
static uint32_t first_child_slot(uint32_t node)
{
    return r32(node) == 2 ? node + 4u : node + 0x4Cu;
}

/* A two-instruction function that only answers -255 (USA 80019624). */
int answers_nothing_done(void)
{
    R[V0] = 0xFFFFFF01u;
    SPARE(COMPILED);
    return 1;
}

/* Takes node a0 off its parent's children and puts it first among those of a1. Answers 2; or -24 when the parent does
 * not have it among its children (USA 8001962C). */
int node_moved_under(void)
{
    uint32_t node = R[A0], parent = R[A1], old = r32(node + 0x44u), child, v0 = 2;

    if (old != 0) {
        child = r32(first_child_slot(old));
        if (child == node) w32(first_child_slot(old), r32(node + 0x48u));
        else {
            for (;;) {
                if (child == 0) { R[V0] = 0xFFFFFFE8u; SPARE(COMPILED); return 1; }
                if (r32(child + 0x48u) == node) break;
                child = r32(child + 0x48u);
            }
            w32(child + 0x48u, r32(node + 0x48u));
        }
    }
    w32(node + 0x44u, parent);
    w32(node + 0x48u, r32(first_child_slot(parent)));
    w32(first_child_slot(parent), node);
    R[V0] = v0;
    SPARE(COMPILED);
    return 1;
}

/* Goes through the children of node a0, each with all of its own children first, calling a1 (a function of two arguments,
 * the node and a2) on each; a child that answers -25 has the game's removal (8001A844) done to its parent. At the end a1
 * is called on a0 itself (USA 800197B0). */
uint32_t node_tree_visited(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 5);
        R[S1] = R[A0];
        R[S3] = R[A1];
        R[A0] = r32(R[S1] + 0x4C);
        R[S2] = R[A2];
        if (R[A0] != 0) {
            R[S4] = 0xFFFFFFE7u;
            do {
                R[A1] = R[S3];
                R[S0] = r32(R[A0] + 0x48);
                R[A2] = R[S2];
                DEAD(NO_V0);
                CALL_OURS(node_tree_visited, 800197B0, 3, 800197F8);
                if (R[V0] == R[S4]) {
                    R[A0] = R[S1]; R[A1] = 0;
                    DEAD(NO_V0);
                    CALL(8001A844, 2, 8001980C);
                }
                R[A0] = R[S0];
            } while (R[A0] != 0);
        }
        R[A0] = R[S1];
        R[A1] = R[S2];
        DEAD(NO_V0);
        CALL_AT(R[S3], 2, 80019824);
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 5);
    default:
        return leave_it(pc);
    }
}

/* Calls a1 (two arguments: the node and a2) on node a0, unless its first word is 2, and then on its children, each
 * with its own children after it, until a call answers other than 0; answers what that call answered, or 0 (USA 80019844). */
uint32_t node_tree_found(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S0] = R[A0];
        R[S2] = R[A1];
        R[S3] = R[A2];
        R[V1] = 0;
        if (R[S0] == 0) { R[V0] = 0; goto out; }
        R[S1] = 2;
        if (r32(R[S0]) != R[S1]) {
            R[A0] = R[S0]; R[A1] = R[S3];
            DEAD(NO_V0);
            CALL_AT(R[S2], 2, 80019888);
            R[V1] = R[V0];
            if (R[V1] != 0) goto out;
            R[A0] = r32(R[S0]) != R[S1] ? r32(R[S0] + 0x4C) : r32(R[S0] + 4);
        } else R[A0] = r32(R[S0] + 4);
        for (;;) {
            if (R[A0] == 0) { R[V0] = R[V1]; goto out; }
            if (R[V1] != 0) { R[V0] = R[V1]; goto out; }
            R[A1] = R[S2];
            R[S0] = r32(R[A0] + 0x48);
            R[A2] = R[S3];
            DEAD(NO_V0);
            CALL_OURS(node_tree_found, 80019844, 3, 800198C8);
            R[V1] = R[V0];
            R[A0] = R[S0];
        }
    out:
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}

/* The children of node a0 only, as node_tree_visited does them, with a1 and a2; the removal is not done when the first
 * word of the node is 2. Answers -255 (USA 8001997C). */
uint32_t node_children_visited(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 6);
        R[S1] = R[A0];
        R[S4] = R[A1];
        R[S5] = R[A2];
        R[A0] = r32(R[S1]) != 2 ? r32(R[S1] + 0x4C) : r32(R[S1] + 4);
        R[S3] = 0xFFFFFFE7u;
        if (R[A0] != 0) {
            R[S2] = 2;
            do {
                R[A1] = R[S4];
                R[S0] = r32(R[A0] + 0x48);
                R[A2] = R[S5];
                DEAD(NO_V0);
                CALL(800197B0, 3, 800199E4);
                if (R[V0] == R[S3] && r32(R[S1]) != R[S2]) {
                    R[A0] = R[S1]; R[A1] = 0;
                    DEAD(NO_V0);
                    CALL(8001A844, 2, 80019A04);
                }
                R[A0] = R[S0];
            } while (R[A0] != 0);
        }
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 6);
    default:
        return leave_it(pc);
    }
}

/* a0 when its word at +0xB8 is a1, otherwise 0 (USA 80019AAC). */
int node_if_marked(void)
{
    R[V0] = r32(R[A0] + 0xB8u) == R[A1] ? R[A0] : 0;
    SPARE(COMPILED);
    return 1;
}
