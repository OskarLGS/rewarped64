/* The memory a level's records are given when it starts (USA 800163F8). Names are guesses.
 *
 * Two small buffers of 0x800 bytes are cleared (the game's own clearing routine, 8003AC44), then one block of 0x1A40 bytes
 * is taken from the pool, and every record of the list that starts at 0x80061A88 (a count at 0x80061A78, 0x20A0 bytes a
 * record) is given that block's address at +0x2094 and a block of its own at +4: how big depends on which level it is
 * (the number kept at 0x80060ABC; a table of 41 levels from the second on, three sizes, the two bigger ones for a few
 * levels). A block that cannot be had is reported (80048040, -15). The record's ring is then cleared (8001660C).
 * One level also has a bit in the game's flags turned off. Answers -255. */
#include "parts.h"
#include "n_object.h"

enum { COUNT = 0x80061A78u, RECORDS = 0x80061A88u, THE_LEVEL = 0x80060ABCu, RECORD_SIZE = 0x20A0u,
       SMALL = 0x16400u, MEDIUM = 0x18000u, BIG = 0x1E400u };

/* How much memory a record of this level gets. */
static uint32_t room_for_level(uint32_t level)
{
    uint32_t n = level - 2u;
    if (n >= 0x29u) return SMALL;
    if (level == 2) return MEDIUM;
    switch (level) {
    case 3: case 5: case 6: case 19: case 23: case 31: case 42: return BIG;
    default: return SMALL;
    }
}

uint32_t level_rooms_made(uint32_t pc)
{
    uint32_t level;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 6);
        R[S2] = COUNT;
        R[S1] = 0;
        R[S0] = 0x80060000u;
        R[A0] = r32(COUNT + 0xC) + 0x20; R[A1] = 0x800;
        DEAD(NO_V0);
        CALL(8003AC44, 2, 80016434);
        R[A0] = r32(COUNT + 8) + 0x20; R[A1] = 0x800;
        DEAD(NO_V0);
        CALL(8003AC44, 2, 80016444);
        R[A0] = 0x1A40;
        DEAD(NO_V0);
        CALL(800112F8, 1, 8001644C);
        R[S4] = R[V0];
        if ((int32_t)r32(COUNT) <= 0) goto out;
        R[S3] = 0x80068E98u;
        R[S5] = 0x80010270u;
        R[S0] = RECORDS;
        do {
            level = r32(THE_LEVEL);
            w32(R[S0] + 0x2094u, R[S4]);
            if (level == 0x28) w32(R[S3] + 0x70u, r32(R[S3] + 0x70u) & ~2u);
            R[A0] = room_for_level(r32(THE_LEVEL));
            DEAD(NO_V0);
            CALL(800112F8, 1, 800164EC);
            w32(R[S0] + 4u, R[V0]);
            if (R[V0] == 0) {
                R[A0] = 0xFFFFFFF1u;
                DEAD(NO_V0);
                CALL(80048040, 1, 800164FC);
            }
            R[A0] = R[S0];
            DEAD(NO_V0);
            CALL(8001660C, 1, 80016504);
            R[S1]++;
            R[S0] += RECORD_SIZE;
        } while ((int32_t)R[S1] < (int32_t)r32(COUNT));
    out:
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 6);
    default:
        return leave_it(pc);
    }
}
