/* Functions that no recorded game reaches, from the start of the program to the objects' movement: a text of a number,
 * the setting of a page slot to "loading", closing the libraries, the list of what a level holds, two of the hero's
 * movement helpers, and a handful of one-line ones. Names are guesses from what the functions read and write.
 * (USA 80012054, 800131B0, 80015658, 80017C88, 80019CC0, 8001AA78, 8001AAC8, 8001E42C, 8001E4BC, 80021008, 80032154,
 *  80032F28 to 80032FC0, 8003314C, 80033154) */
#include "parts.h"
#include "n_object.h"
#include "n_math.h"

int way_from_camera(void), angle_step_towards(void), push_frame(void);

/* The text of a number: an odd one is written half its size (shifted down, keeping the sign) with one format, an even one
 * as it is with another; the text goes to one fixed buffer, whose address is answered (80012054). */
uint32_t number_text(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A2] = R[A0];
        R[A0] = 0x80060B80u;
        if (R[A2] & 1u) {
            R[A1] = 0x8006089Cu;
            R[A2] = (uint32_t)((int32_t)R[A2] >> 1);
        } else {
            R[A1] = 0x80060894u;
        }
        DEAD(NO_V0);
        CALL(80048120, 3, 80012098);
        R[V0] = 0x80060B80u;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A page slot put to state 2 with its +0x1C marked and its +0x24 pointing to itself; answers -16 (800131B0). */
int slot_made_loading(void)
{
    uint32_t slot = R[A0];
    mem_w16(slot + 4u, 2u);
    w32(slot + 0x1Cu, 1u);
    R[V0] = 0xFFFFFFF0u;
    w32(slot + 0x24u, slot);
    SPARE(COMPILED);
    return 1;
}

/* The pad library stopped, the sound library's first closing function called, and the controller's events switched off
 * again, as the program leaves a level for good; answers -255 (80015658). */
uint32_t libraries_closed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        if (r32(0x800608A4u) != 0) {
            R[A0] = 8; R[A1] = 0; R[A2] = 0;
            DEAD(NO_V0);
            CALL(80045A1C, 3, 8001567C);
            DEAD(NO_V0);
            CALL(8004B590, 0, 80015684);
        }
        DEAD(NO_V0);
        CALL(80017C88, 0, 8001568C);
        DEAD(NO_V0);
        CALL(80048E88, 0, 80015694);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(8004B52C, 1, 8001569C);
        DEAD(NO_V0);
        CALL(80048C38, 0, 800156A4);
        R[A0] = 0xF2000002u;
        DEAD(NO_V0);
        CALL(80048DDC, 1, 800156B0);
        R[A0] = r32(R[GP] + 0x214u);
        DEAD(NO_V0);
        CALL(80048C28, 1, 800156BC);
        R[A0] = r32(R[GP] + 0x214u);
        DEAD(NO_V0);
        CALL(80048BF8, 1, 800156C8);
        DEAD(NO_V0);
        CALL(80048C48, 0, 800156D0);
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Closes the music library's two parts (80017C88); answers 0. */
uint32_t music_library_closed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        DEAD(NO_V0);
        CALL(8005B730, 0, 80017C98);
        R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The object a0 if any of the bits a1 is on in its +0x100, else 0 (80019CC0). */
int object_if_bits(void)
{
    R[V0] = R[A0];
    R[V1] = r32(R[A0] + 0x100u) & R[A1];
    if (R[V1] == 0) R[V0] = 0;
    SPARE(COMPILED);
    return 1;
}

/* 8001A844 asked with a1 = 1 (8001AA78). */
uint32_t node_removed_for_good(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A1] = 1;
        DEAD(NO_V0);
        CALL(8001A844, 2, 8001AA88);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Every entry of the level that the level's list (kept at 80065D5C: its +0x10 holds a count at +0x190 and the entries
 * from +0x194) names and that is in memory has its nodes removed (8001AAC8 reads the pointer, 8001AAD0 does the walk;
 * the first falls into the second). */
uint32_t level_nodes_removed(uint32_t pc)
{
    switch (pc) {
    case 0:
        R[V0] = r32(0x80065D5Cu);
        frame_in(0x28, 0x10, 4);
        if (R[V0] == 0) goto out;
        R[S3] = r32(R[V0] + 0x10u);
        R[V0] = r32(R[S3] + 0x190u);
        if ((int32_t)R[V0] <= 0) goto out;
        R[S1] = 0;
        R[S2] = 0x194;
        do {
            R[S0] = R[S3] + R[S2];
            R[A0] = R[S0];
            R[A1] = 0;
            DEAD(NO_V0);
            CALL(8001440C, 2, 8001AB18);
            if (R[V0] != 0) {
                R[A0] = R[S0];
                R[A1] = 1;
                R[A2] = 0;
                DEAD(NO_V0);
                CALL(800142B4, 3, 8001AB2C);
                R[A0] = R[V0];
                DEAD(NO_V0);
                CALL(8001AA98, 1, 8001AB34);
            }
            R[S1]++;
            R[S2] += 4;
        } while ((int32_t)R[S1] < (int32_t)r32(R[S3] + 0x190u));
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}

/* Pushes a call on an object's script: the words at a3 (a2 of them) onto its stack, a frame, then the routine of the
 * object's kind (its +0xC record's table at +0x14, entry a1 & 0x3FFF) is run with script_run (8001E42C). */
uint32_t script_routine_started(uint32_t pc)
{
    uint32_t o, i;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0];
        R[S1] = R[A1];
        o = R[S0];
        for (i = 0; i < R[A2] && (int32_t)R[A2] > 0; i++) {
            uint32_t top = r32(o + 0xBCu);
            w32(top, r32(R[A3] + i * 4u));
            w32(o + 0xBCu, top + 4u);
        }
        R[A0] = o;
        R[A1] = R[A2];
        R[A2] = 0xFFFFu;
        push_frame();
        o = R[S0];
        w32(o + 0xC0u, r32(r32(o + 0xCu) + 0x14u) + ((R[S1] & 0x3FFFu) << 2));
        R[A0] = o;
        R[A1] = 3;
        R[A2] = 0;
        DEAD(NO_V0);
        CALL(80038E28, 3, 8001E4A8);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The hero's push from the pad (8001E4BC): a1 is the record of limits (its +0 how fast the push builds, +4 the fastest, +8
 * how much of the speed stays each picture, +0x14 how fast the heading turns), a2 where he is going. When the pad asks for
 * enough (0x99 of 0xFF or more) and he is allowed (bit 0x80 of +0xAC), his heading turns to the pad's way, in the pad's
 * angle plus the camera's; else the push is nothing. The push, by the picture's length (to 0x66), is added to his speed
 * across and along (+0x84 and +0x8C), which is damped (0xC7 of 0x100, or his own number when 0x02000000 of +0xA8 is on;
 * not at all when that bit is on and the pad asks for nothing: the ways go on by the table) and cut to the fastest; and
 * his pace (+0x104) is made the distance to where he is going, in 7,680ths, at most 0x6400 unless the pad asks for nothing. */
int hero_push_from_pad(void)
{
    uint32_t o = R[A0], lim = R[A1], dest = R[A2];
    uint32_t how_much = r32(PAD + 0x40u), nothing = r32(PAD + 0x44u), way = r32(PAD + 0x3Cu);
    int32_t step, push, across, ahead, a, b, lo, hi, d;
    uint32_t sx, sz, root, pace;

    if ((int32_t)how_much >= 0x99 && (r32(o + 0xACu) & 0x80u)) {
        R[A0] = r32(o + 0x94u);
        R[A1] = (r32(0x80065DA4u) + way) & 0xFFFu;
        R[A2] = r32(lim + 0x14u);
        R[A3] = 0;
        angle_step_towards();
        w32(o + 0x94u, R[V0]);
    } else {
        nothing = 8;
        how_much = 0;
    }
    step = (int32_t)r32(r32(CLOCK) + 0x18u);
    if ((uint32_t)step > LONGEST_STEP) step = LONGEST_STEP;
    push = (int32_t)((uint32_t)r32(lim) * (uint32_t)step) / SPEED_PARTS;
    push = (int32_t)((uint32_t)how_much * (uint32_t)push) >> 8;
    across = (int32_t)((uint32_t)(sine_of(way) >> 4) * (uint32_t)push) >> 8;
    ahead = (int32_t)((uint32_t)(cosine_of(way) >> 4) * (uint32_t)push) >> 8;
    {
        uint32_t sp = R[SP] - 0x50u;
        w32(sp + 0x10u, across); w32(sp + 0x14u, 0); w32(sp + 0x18u, ahead);
        R[A0] = sp + 0x10u;
        R[A1] = sp + 0x20u;
        way_from_camera();
        sx = r32(sp + 0x20u); sz = r32(sp + 0x28u);
    }
    w32(o + 0x84u, r32(o + 0x84u) + sx);
    w32(o + 0x8Cu, r32(o + 0x8Cu) + sz);
    if (nothing == 8 || !(r32(o + 0xA8u) & 0x02000000u)) {
        uint32_t damp = (r32(o + 0xA8u) & 0x02000000u) ? r32(lim + 8u) : 0xC7u;
        w32(o + 0x84u, (uint32_t)((int32_t)((uint32_t)r32(o + 0x84u) * damp) >> 8));
        w32(o + 0x8Cu, (uint32_t)((int32_t)((uint32_t)r32(o + 0x8Cu) * damp) >> 8));
    }
    hi = (int32_t)r32(lim + 4u);
    a = (int32_t)r32(o + 0x84u);
    d = a < hi ? (a < (int32_t)(0u - (uint32_t)hi) ? (int32_t)(0u - (uint32_t)hi) : a) : hi;
    w32(o + 0x84u, (uint32_t)d);
    b = (int32_t)r32(o + 0x8Cu);
    lo = (int32_t)r32(lim + 4u);
    d = b < lo ? (b < (int32_t)(0u - (uint32_t)lo) ? (int32_t)(0u - (uint32_t)lo) : b) : lo;
    w32(o + 0x8Cu, (uint32_t)d);
    {
        int32_t dx = (int32_t)(r32(o + 0x60u) - r32(dest)) >> 6, dz = (int32_t)(r32(o + 0x68u) - r32(dest + 8u)) >> 6;
        root = root_of((uint32_t)(dx * dx) + (uint32_t)(dz * dz));
    }
    pace = root * (A_SECOND * 0x100u);
    w32(o + 0x104u, pace);
    if ((int32_t)pace < 0x6400) {
        if (nothing != 8) w32(o + 0x104u, 0x6400u);
    } else if ((int32_t)r32(lim + 4u) < (int32_t)pace) {
        w32(o + 0x104u, r32(lim + 4u));
    }
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Looks a number up in the halfwords from 8006AEE8 (80021008): the number is a0 shifted down a byte with the halfword at
 * +8 of the record at 80061044 above it; the list runs to a zero halfword, and where it finds the number the halfword at
 * its place is set to 1 if the next one is not 0, else to 0. Nothing is done when the first halfword is 0. */
int flag_marked_in_list(void)
{
    uint32_t at = 0x8006AEE8u, want = ((uint32_t)((int32_t)R[A0] >> 8) | (mem_r16(r32(0x80061044u) + 8u) << 9)) & 0xFFFFu;
    if (mem_r16(at) != 0) {
        for (;;) {
            if (mem_r16(at) == want) {
                mem_w16(at, mem_r16(at + 2u) != 0 ? 1u : 0u);
                break;
            }
            at += 2;
            if (mem_r16(at) == 0) break;
        }
    }
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Remembers a0 at +0x15C of the game's own variables (80032154). */
int word_kept_in_gp(void)
{
    w32(R[GP] + 0x15Cu, R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* One word of the stack saved: the register a3, in the argument area (twenty entries one after the other, 80032F28 to
 * 80032FC0: each is the same two instructions, a way in for a caller that needs the rest of its arguments in order). */
int fourth_argument_saved(void)
{
    w32(R[SP] + 0xCu, R[A3]);
    SPARE(COMPILED);
    return 1;
}

/* Nothing: returns at once (8003314C and 80033154). */
int nothing_done(void)
{
    SPARE(COMPILED);
    return 1;
}

/* The game's start-up values: the generator's seed and its step (0x3039 and 0xBAEC2), and a few words of the game's own
 * variables put to what they start as (8003079C). */
int start_values_set(void)
{
    w32(0x80060A2Cu, 0x3039u);
    w32(0x80060A30u, 0xBAEC2u);
    w32(GAME + 0x74u, 0x100u);
    w32(GAME + 0x2E0u, 0x1Fu);
    w32(GAME + 0x210u, 0);
    w32(GAME + 0xF0u, 0);
    w32(GAME + 0xE0u, 0);
    w32(GAME + 0x2A4u, 0xFFFFFFFFu);
    w32(GAME + 0x2A8u, 0);
    R[V0] = GAME;
    R[V1] = 0xFFFFFFFFu;
    SPARE(COMPILED);
    return 1;
}

/* The level's own record (at 80060A88) read for what a play starts with: its first words go to a few places, a list of
 * eight words to the hero's record's second one, and the object library asked to put its pieces at +0x10 (800307F4). */
uint32_t play_started(uint32_t pc)
{
    uint32_t rec, hero;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = GAME;
        rec = r32(0x80060A88u);
        w32(R[S0] + 0x204u, 2u);
        R[A0] = r32(rec + 4u);
        w32(0x80060A60u, rec + PAST_HELD + 0xC9Cu);
        word_kept_in_gp();
        rec = r32(0x80060A88u);
        w32(r32(0x80061A80u) + 0x10u, r32(rec + PAST_HELD + 0xC7Cu));
        hero = r32(r32(0x80060A90u) + 8u);
        w32(R[S0] + 0x19Cu, r32(rec + 0xCu));
        w32(hero + 0x30u, r32(rec + PAST_HELD + 0xC80u));
        w32(hero + 0x34u, r32(rec + PAST_HELD + 0xC84u));
        w32(hero + 0x38u, r32(rec + PAST_HELD + 0xC88u));
        w32(hero + 0x3Cu, r32(rec + PAST_HELD + 0xC8Cu));
        w32(hero + 0x40u, r32(rec + PAST_HELD + 0xC90u));
        w32(hero + 0x44u, r32(rec + PAST_HELD + 0xC94u));
        R[A0] = rec + 0x10u;
        R[A1] = r32(rec + 0xCu);
        R[A2] = r32(rec + PAST_HELD + 0xC90u);
        R[A3] = r32(rec + PAST_HELD + 0xC94u);
        w32(R[S0] + 0x174u, 0xFFFFFFFFu);
        DEAD(NO_V0);
        CALL(80030388, 4, 800308A0);
        start_values_set();
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Starts a play from the level entry a0 names: its record is found, a mark is put in the first word of a0, the level's
 * pointer kept at 80060A88, the nodes of the level asked for (with a little record on the stack), then the play started
 * (800308B8). */
uint32_t play_set_up(uint32_t pc)
{
    uint32_t sp;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x20, 1);
        R[S0] = R[A0];
        R[A1] = 1;
        R[A2] = 1;
        w32(0x80061054u, 0);
        DEAD(NO_V0);
        CALL(800142B4, 3, 800308DC);
        w32(R[S0], 0x6396347Fu);
        sp = R[SP];
        w32(sp + 0x1Cu, PAL(0x6400u, 0x768Fu));
        w32(sp + 0x18u, 0);
        w32(sp + 0x10u, sp + 0x18u);
        w32(sp + 0x14u, 1u);
        w32(0x80060A88u, r32(R[V0] + 0x10u));
        R[A0] = GAME + 0x10u;
        R[A1] = 4;
        R[A2] = 8;
        R[A3] = 2;
        DEAD(NO_V0);
        CALL(8001A42C, 4, 80030928);
        DEAD(NO_V0);
        CALL(800307F4, 0, 80030930);
        SPARE(COMPILED);
        return frame_out(0x28, 0x20, 1);
    default:
        return leave_it(pc);
    }
}

/* An angle a0 moved to a1 by the shorter way, as 12 bits: a0 + the difference taken to half (80031F9C). */
int angle_halfway(void)
{
    int32_t d = (int32_t)((R[A1] - R[A0]) << 20) >> 21;
    R[A1] = (uint32_t)d;
    R[A0] += (uint32_t)d;
    R[V0] = R[A0] & 0xFFF;
    SPARE(COMPILED);
    return 1;
}
