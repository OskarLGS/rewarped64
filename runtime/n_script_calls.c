/* Script instructions whose work is another function's, which they hand the operands (USA 800376F8 to 800388C8). An object's
 * script (n_script.c) is a list of 32-bit instructions; the interpreter calls one of these for each of the kinds of
 * instruction that need more than it does itself, with a0 the object, a1 the instruction, a2 what the run is doing (bit 1:
 * stop where it stands; bit 2: go on after waiting; bit 3: may wait) and a3 whatever the interpreter keeps for it. The
 * answer is -0xFF to go on with the next instruction or something else to stop for this picture. An operand is 12 bits of
 * the instruction (n_script_take.h); the object's stack of words is at +0xBC (its top).
 *
 * All call the game, so they are written in parts (parts.h): the stack frame as the original has it, its saved registers,
 * and a `case` at each place where a call returns. The names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"
#include "n_script_take.h"

int operand_pushed(void);

enum { TOP = 0xBC, GO_ON = -0xFF, ANSWER = 0xD4 };

/* Makes things: as many as the instruction says (or, with 0, as many as the stack's word under the instruction's own tells),
 * each by the node maker (8001A42C), with the entry, the kind and the count from the instruction and where the stack's top is;
 * what it makes is remembered in +0xD4 (and the maker's answer is told whose it is, +0x50) when it is a node, else 0. The
 * words it used go off the stack (USA 800376F8). */
uint32_t script_makes(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x40, 0x18, 8);
        R[S1] = R[A0]; R[S3] = R[A1];
        R[S2] = R[S3] & 0x3F;
        R[S5] = R[S3] >> 20 & 0xF;
        if (R[S2] == 0) { R[S5]++; R[S2] = r32(r32(R[S1] + TOP) - R[S5] * 4); }
        R[S0] = 0;
        if ((int32_t)R[S2] <= 0) goto done;
        R[S4] = R[S3] >> 20 & 0xF;
        R[S7] = (0u - R[S4]) << 2;
        R[S6] = R[S3] >> 24 == 0x46;
        for (;;) {
            R[A0] = R[S1]; R[A1] = R[S3] >> 12 & 0xFF; R[A2] = R[S3] >> 6 & 0x3F; R[A3] = R[S4];
            w32(R[SP] + 0x10, r32(R[S1] + TOP) + R[S7]);
            w32(R[SP] + 0x14, R[S6]);
            DEAD(NO_V0);
            CALL(8001A42C, 4, 800377A0);
            v = R[V0];
            if ((int32_t)v < -0xFE) { w32(v + 0x50, R[S1]); w32(R[S1] + ANSWER, v); }
            else w32(R[S1] + ANSWER, 0);
            R[S0]++;
            if (!((int32_t)R[S0] < (int32_t)R[S2])) break;
        }
    done:
        w32(R[S1] + TOP, r32(R[S1] + TOP) - R[S5] * 4);
        R[V0] = r32(R[S1] + TOP);
        SPARE(COMPILED);
        return frame_out(0x40, 0x18, 8);
    default:
        return leave_it(pc);
    }
}

/* Starts a sound where the instruction says: operand 1 is where the sound is asked from (a half is read), operand 2 what is
 * asked; the sound maker's (80033864) answer is kept at +0x12C (USA 8003780C). */
uint32_t script_sound_start(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S1] = R[A0]; R[S2] = R[A1];
        R[S0] = take_operand(R[S1], R[S2] >> 12 & 0xFFF);
        v = take_operand(R[S1], R[S2] & 0xFFF);
        R[A0] = R[S1]; R[A1] = v; R[A2] = (uint32_t)i16(R[S0]);
        DEAD(NO_V0);
        CALL(80033864, 3, 800378DC);
        w32(R[S1] + 0x12C, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* Changes a sound with the sound command (80033C54): the property from the instruction's top four bits (15: the usual record,
 * by the sign), the sound from operand 2 (0 when that operand is the stack's own 0) and the value from operand 1; the
 * instruction's bits 18 and 19 become the command's flags. The answer is kept at +0xD4 (USA 800378F8). */
uint32_t script_sound_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0]; R[S1] = R[A1];
        {
            uint32_t where = take_operand(R[S0], R[S1] & 0xFFF), prop = R[S1] >> 20 & 0xF, which = R[S1] >> 12 & 0x3F, sound, flags, top;
            if (which == 0) sound = 0;
            else if (which == TOP_OPERAND - 0xE00) { top = r32(R[S0] + TOP) - 4; w32(R[S0] + TOP, top); sound = r32(top); }
            else sound = r32(R[S0] + 0x40 + which * 4);
            flags = prop == 0xF ? 0x80000000u : prop;
            if (R[S1] & 0x40000) flags |= 0x40000000;
            if (R[S1] & 0x80000) flags |= 0x20000000;
            R[A0] = sound; R[A1] = flags; R[A2] = where; R[A3] = R[S0];
        }
        DEAD(NO_V0);
        CALL(80033C54, 4, 800379E8);
        w32(R[S0] + ANSWER, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Hands two operands' values to 80027D6C: the first operand's address is kept, the second's word read; answers its answer
 * (USA 80037A00). */
uint32_t script_hands_two(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S0] = R[A0]; R[S2] = R[A1];
        R[S1] = take_operand(R[S0], R[S2] >> 12 & 0xFFF);
        v = take_operand(R[S0], R[S2] & 0xFFF);
        R[A0] = r32(v); R[A1] = R[S1];
        DEAD(NO_V0);
        CALL(80027D6C, 2, 80037ACC);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* Operations on the entries of a level, six of them by the first operand's word (1 to 6): an entry looked up by the name at
 * the second operand's place (1 as it stands, 6 with the finder's second argument set), the same with a kind, three things
 * that need the stack (an entry's property pushed, a kind pushed, a group of `count` words of the stack handed to 800148F8, which
 * pushes what it answers). 1, 2 and 6 keep the answer at +0xD4, the others push it (USA 80037AE4). */
uint32_t script_entry_op(uint32_t pc)
{
    uint32_t k, top;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A0]; R[S0] = R[A1];
        R[A1] = R[S0] >> 12 & 0xFFF; R[A2] = 0;
        operand_pushed();
        R[A0] = R[S1]; R[A1] = R[S0] & 0xFFF; R[S0] = r32(R[V0]); R[A2] = 0;
        operand_pushed();
        R[A0] = R[V0];
        k = R[S0] - 1;
        if (k >= 6) { R[V0] = 0x80010000u; goto out; } /* the table's address, left in v0 by the delay slot */
        if (k == 0 || k == 5) {
            R[A1] = k == 5; R[A2] = 1;
            DEAD(NO_V0);
            CALL(800142B4, 3, 80037B64);
            w32(R[S1] + ANSWER, R[V0]);
            goto out;
        }
        if (k == 1) {
            R[A1] = 1;
            DEAD(NO_V0);
            CALL(8001440C, 2, 80037B74);
            w32(R[S1] + ANSWER, R[V0]);
            goto out;
        }
        if (k == 2) {
            R[A1] = 0;
            DEAD(NO_V0);
            CALL(8001440C, 2, 80037B84);
            top = r32(R[S1] + TOP);
            w32(top, R[V0]);
            w32(R[S1] + TOP, top + 4);
            goto out;
        }
        if (k == 3) {
            DEAD(NO_V0);
            CALL(800145A0, 1, 80037B98);
            top = r32(R[S1] + TOP);
            w32(top, R[V0]);
            w32(R[S1] + TOP, top + 4);
            goto out;
        }
        R[S0] = r32(R[A0]);
        R[A0] = r32(R[S1] + TOP) - R[S0] * 4; R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(800148F8, 2, 80037BBC);
        top = r32(R[S1] + TOP) - R[S0] * 4;
        w32(R[S1] + TOP, top);
        w32(top, R[V0]);
        w32(R[S1] + TOP, top + 4);
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Asks the object to change its state (8001D2D4) with `count` words taken off the stack, and when that is not wanted or not
 * possible leaves the stack as it was: the state number is the instruction's low ten bits; it is refused at once when the
 * state's own word in the object type's table (16 bytes a state, from +0x20 of the type) has any bit that the object's flags
 * at +0xB0 name (with 0x402 added in three of the modes at +0x108). When the answer is a node (below -0xFE) and the run
 * is to stop where it stands (bit 1), that answer is the instruction's; otherwise 0 and one more word off the stack (USA
 * 80037BEC). */
uint32_t script_state_change(uint32_t pc)
{
    uint32_t o, w, count, i, t, word, flags;
    switch (pc) {
    case 0:
        frame_in(0x60, 0x50, 2);
        R[S0] = R[A0]; R[S1] = R[A2];
        o = R[S0]; w = R[A1];
        count = w >> 10 & 0xF;
        for (i = count; i > 0; i--) {
            t = r32(o + TOP);
            w32(o + TOP, t - 4);
            w32(R[SP] + 0x10 + (i - 1) * 4, r32(t - 4));
        }
        word = r32(r32(r32(o + 0xC) + 0x20) + (w & 0x3FF) * 16);
        flags = r32(o + 0xB0);
        t = (r32(o + 0x108) - 2 < 3 ? (flags | 0x402) : flags) & word;
        if (t) { R[V0] = 0; goto out; }
        R[A0] = o; R[A1] = w & 0x3FF; R[A2] = count; R[A3] = R[SP] + 0x10;
        DEAD(NO_V0);
        CALL(8001D2D4, 4, 80037C98);
        if ((int32_t)R[V0] < -0xFE && (R[S1] & 2)) goto out;
        w32(R[S0] + TOP, r32(R[S0] + TOP) - 4);
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x60, 0x50, 2);
    default:
        return leave_it(pc);
    }
}

/* The words of the stack that the instruction takes for the call (its bits 18 to 20 say how many), copied to the original's
 * frame at +0x18. */
static void words_copied(uint32_t o, uint32_t count)
{
    uint32_t i, top = r32(o + TOP);
    for (i = 0; i < count; i++) w32(R[SP] + 0x18 + i * 4, r32(top + (i - count) * 4));
}

/* What the two calls of the next two functions end with: with the words the call needed off the stack (when the object is not
 * waiting on anything: +0xA8 bit 17) or one, and the answer: stop where it stands (-0xFF) if asked by bit 1 of the run. */
static void routine_run_ends(uint32_t o, uint32_t w, uint32_t run)
{
    if (!(r32(o + 0xA8) & 0x20000)) { w32(o + TOP, r32(o + TOP) - (w >> 16 & 0x1C)); R[V0] = 0; }
    else if (run & 2) R[V0] = (uint32_t)GO_ON;
    else { w32(o + TOP, r32(o + TOP) - 4); R[V0] = 0; }
}

/* Runs a routine of an entry (the object's link at the slot the instruction's top bits name) with arguments taken from the
 * stack: the routine the first operand's place holds, and a count of arguments; through 8001E3BC (USA 8003808C). */
uint32_t script_routine_run(uint32_t pc)
{
    uint32_t o, w, where, entry, count;
    switch (pc) {
    case 0:
        frame_in(0x70, 0x58, 4);
        R[S0] = R[A0]; R[S1] = R[A1]; R[S3] = R[A2];
        o = R[S0]; w = R[S1];
        R[S2] = r32(o + 0x40 + (w >> 19 & 0x1C));
        where = take_operand(o, w & 0xFFF);
        w32(o + 0xA8, r32(o + 0xA8) & 0xFFFDFFFFu);
        entry = w >> 12 & 0x3F;
        if (entry == 0x1F) { entry = r32(o + TOP) - 4; w32(o + TOP, entry); entry = r32(entry); }
        else entry = r32(o + 0x40 + entry * 4);
        if (entry != 0 && R[S2] != 0 && where != 0) {
            count = w >> 18 & 7;
            words_copied(o, count);
            R[A0] = o; R[A1] = R[S2]; R[A2] = r32(where); R[A3] = w >> 21 & 7;
            w32(R[SP] + 0x10, count); w32(R[SP] + 0x14, R[SP] + 0x18);
            DEAD(NO_V0);
            CALL(8001E3BC, 4, 800381D8);
        } else w32(o + ANSWER, 0);
        routine_run_ends(R[S0], R[S1], R[S3]);
        SPARE(COMPILED);
        return frame_out(0x70, 0x58, 4);
    default:
        return leave_it(pc);
    }
}

/* The same through 8001E34C, which takes three arguments and the words (USA 80038248): the routine from the operand at
 * the bottom of the instruction is the second argument, the object's own link slot is not asked. */
uint32_t script_routine_run_short(uint32_t pc)
{
    uint32_t o, w, where, entry, count;
    switch (pc) {
    case 0:
        frame_in(0x68, 0x58, 3);
        R[S0] = R[A0]; R[S1] = R[A1]; R[S2] = R[A2];
        o = R[S0]; w = R[S1];
        where = take_operand(o, w & 0xFFF);
        w32(o + 0xA8, r32(o + 0xA8) & 0xFFFDFFFFu);
        entry = w >> 12 & 0x3F;
        if (entry == 0x1F) { entry = r32(o + TOP) - 4; w32(o + TOP, entry); entry = r32(entry); }
        else entry = r32(o + 0x40 + entry * 4);
        if (entry != 0 && where != 0) {
            count = w >> 18 & 7;
            words_copied(o, count);
            R[A0] = o; R[A1] = r32(where); R[A2] = w >> 21 & 7; R[A3] = count;
            w32(R[SP] + 0x10, R[SP] + 0x18);
            DEAD(NO_V0);
            CALL(8001E34C, 3, 80038370);
        } else w32(o + ANSWER, 0);
        routine_run_ends(R[S0], R[S1], R[S2]);
        SPARE(COMPILED);
        return frame_out(0x68, 0x58, 3);
    default:
        return leave_it(pc);
    }
}

/* A condition and what to do about it (USA 800383DC). The instruction's bits 20 and 21 say what condition: 0 always, 1 when
 * the operand at its bits 14 to 19 is not 0, 2 when it is 0 (3 leaves a register of the caller's to say); a3 is a record of
 * three words the answer is told in, and the scratchpad's word at +0x48 keeps the run's flags. With the run not allowed to
 * wait (a2 bit 3) the answer is -0xE. When the condition holds: the word at +4 of the record says whether the instruction
 * was of the kind 0x3D, and by bits 22 and 23: 1 takes up to four words off the stack into the record and asks 8001D5E8
 * for its answer, 2 asks 8001D5E8 for one with no words; either answers a node (the record's first word is then the
 * instruction's low ten bits or 0xFF, and the answer -0xFF) or what it answers. When the condition does not hold and the
 * instruction is of kind 0 it jumps: its signed ten bits of distance (in words) go on the script's place and the words
 * it names off the stack. */
uint32_t script_waits_for(uint32_t pc)
{
    uint32_t o, w, run, rec, held, mode, kind, x, top, count, i;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        o = R[A0]; R[S0] = R[A1]; R[S1] = R[A3]; run = R[A2];
        w = R[S0]; mode = w >> 22 & 3; kind = w >> 20 & 3;
        held = R[T0];
        w32(0x1F800048u, run);
        if (!(run & 8)) { R[V0] = (uint32_t)-0xE; goto out; }
        if (kind == 0) held = 1;
        else if (kind == 1 || kind == 2) {
            x = w >> 14 & 0x3F;
            if (x == 0x1F) { top = r32(o + TOP) - 4; w32(o + TOP, top); x = r32(top); }
            else x = r32(o + 0x40 + x * 4);
            held = kind == 1 ? x : x == 0;
        }
        rec = R[S1];
        if (held != 0) {
            run |= 0x20;
            w32(rec + 4, (w >> 24) != 0x3D);
            w32(0x1F800048u, run);
            if (mode == 1) {
                count = w >> 10 & 0xF;
                for (i = count; i > 0; i--) { top = r32(o + TOP); w32(o + TOP, top - 4); w32(rec + 0xC + (i - 1) * 4, r32(top - 4)); }
                w32(rec + 8, count);
                R[A0] = o; R[A1] = 0;
                DEAD(NO_V0);
                CALL(8001D5E8, 2, 80038554);
                if ((int32_t)R[V0] < -0xFE) { w32(R[S1], R[S0] & 0x3FF); R[V0] = (uint32_t)GO_ON; }
                goto out;
            }
            if (mode != 2) { R[V0] = 0; goto out; }
            R[A0] = o; R[A1] = 0;
            DEAD(NO_V0);
            CALL(8001D5E8, 2, 800384F4);
            if ((int32_t)R[V0] < -0xFE) { w32(R[S1], 0xFF); R[V0] = (uint32_t)GO_ON; }
            goto out;
        }
        if (mode != 0) { R[V0] = 0; goto out; }
        w32(o + 0xC0, r32(o + 0xC0) + (uint32_t)((int32_t)(w << 22) >> 20));
        w32(o + TOP, r32(o + TOP) - (w >> 8 & 0x3C));
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Four instructions that ask a routine that a level file brings to memory (above the program: CALL_AT), with one or two
 * operands, and push or keep what it answers. The first takes where an operand is, and pushes the routine's answer
 * (USA 800385C0, 8006F280 of the level). */
uint32_t script_level_ask_place(uint32_t pc)
{
    uint32_t top;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        R[A0] = take_operand(R[S0], R[A1] & 0xFFF);
        DEAD(NO_V0);
        CALL_AT(0x8006F280u, 1, 80038628);
        top = r32(R[S0] + TOP);
        w32(top, R[V0]);
        w32(R[S0] + TOP, top + 4);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* The same with the word at the operand, answer left in v0 (USA 8003864C, 8006F514 of the level). */
uint32_t script_level_ask_word(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = r32(take_operand(R[A0], R[A1] & 0xFFF));
        DEAD(NO_V0);
        CALL_AT(0x8006F514u, 1, 800386AC);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Two words, the second operand's first, kept at +0xD4 (USA 800386BC, 8006ECF4 of the level). */
uint32_t script_level_ask_two(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S1] = R[A0]; R[S2] = R[A1];
        R[S0] = take_operand(R[S1], R[S2] >> 12 & 0xFFF);
        v = take_operand(R[S1], R[S2] & 0xFFF);
        R[A0] = r32(v); R[A1] = r32(R[S0]);
        DEAD(NO_V0);
        CALL_AT(0x8006ECF4u, 2, 8003878C);
        w32(R[S1] + ANSWER, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* Four arguments for 8006F21C of the level: two words off the stack (the second a place of the object type's table of
 * constants, by 256ths... the first as it is) and two operands' words (USA 800387A8). */
uint32_t script_level_ask_four(uint32_t pc)
{
    uint32_t v, top, word, below;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S0] = R[A0]; R[S2] = R[A1];
        R[S1] = take_operand(R[S0], R[S2] >> 12 & 0xFFF);
        v = take_operand(R[S0], R[S2] & 0xFFF);
        top = r32(R[S0] + TOP);
        w32(R[S0] + TOP, top - 4);
        word = r32(top - 4);
        below = r32(top - 8);
        w32(R[S0] + TOP, top - 8);
        R[A0] = below;
        R[A1] = r32(r32(R[S0] + 0xC) + 0x24) + (word >> 8) * 4;
        R[A2] = r32(v); R[A3] = r32(R[S1]);
        DEAD(NO_V0);
        CALL_AT(0x8006F21Cu, 4, 800388B0);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* How high the sea is at a place (800450D4): the first operand is the place's answer for the way the water faces, the second
 * the place; the answer is pushed (USA 800388C8). */
uint32_t script_sea_height(uint32_t pc)
{
    uint32_t v, top;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S1] = R[A0]; R[S2] = R[A1];
        R[S0] = take_operand(R[S1], R[S2] >> 12 & 0xFFF);
        v = take_operand(R[S1], R[S2] & 0xFFF);
        R[A0] = R[S0]; R[A1] = v; R[A2] = 0x800676B0u;
        DEAD(NO_V0);
        CALL(800450D4, 3, 8003899C);
        top = r32(R[S1] + TOP);
        w32(top, R[V0]);
        w32(R[S1] + TOP, top + 4);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* Where a script instruction that moves a place by some rule puts what it made: three words at the place the first operand
 * names (nothing when it is the "no place" operand, 0xBE0), and the object's own place record chosen by bits 15 to 17
 * (twelve bytes each, from +0x60) taken from where the rule left it. Leaves the record's address in v0. */
static void moved_place_kept(uint32_t dest_from, uint32_t pos_from)
{
    uint32_t x = R[S1] & 0xFFF, to, rec, a, b, c;
    if (x != 0xBE0) {
        to = put_operand(R[S0], x);
        a = r32(dest_from); b = r32(dest_from + 4); c = r32(dest_from + 8);
        w32(to, a); w32(to + 4, b); w32(to + 8, c);
    }
    rec = R[S0] + (R[S1] >> 15 & 7) * 12;
    a = r32(pos_from); b = r32(pos_from + 4); c = r32(pos_from + 8);
    w32(rec + 0x60, a); w32(rec + 0x64, b); w32(rec + 0x68, c);
    R[V0] = rec;
}

/* Moves one of the object's places by a rule the instruction's bits 18 to 20 name, through the game's functions for them (the
 * place is one of the object's six records: bits 12 to 14 say which the rule starts from and 15 to 17 where it ends):
 * 0 a step up the half of the model's height to the first thing found there (800296F8, which answers into +0xD4), 1 what
 * the thing stands on (80029C1C, and first, for the hero and what he carries, 80029E40), 2 to 5 a move against the walls
 * (8002A22C, in four ways by whether the collisions are the level's own (+0x2DC of the level's block, bit 0) and the
 * flags), 6 something that needs nothing (8002A728). Above 6 nothing. (USA 80037300). */
uint32_t script_place_rule(uint32_t pc)
{
    uint32_t k, sp, i, a0, a2, a3, v;
    switch (pc) {
    case 0:
        frame_in(0x80, 0x70, 3);
        R[S0] = R[A0]; R[S1] = R[A1];
        R[S2] = R[S0] + 0x60 + (R[S1] >> 12 & 7) * 12;
        R[A1] = R[S1] & 0xFFF; R[A2] = 0;
        operand_pushed();
        k = R[S1] >> 18 & 7;
        sp = R[SP];
        if (k >= 7) { R[V0] = 0x80010000u; goto out; }
        if (k == 0) {
            for (i = 0; i < 12; i += 4) w32(sp + 0x10 + i, r32(R[S0] + 0x60 + i));
            for (i = 0; i < 12; i += 4) w32(sp + 0x20 + i, r32(R[S2] + i));
            v = (int32_t)r32(r32(R[S0] + 8) + 0x40);
            v = (uint32_t)(((int32_t)v + (int32_t)(v >> 31 & 1)) >> 1);
            w32(sp + 0x14, r32(sp + 0x14) + v);
            R[A0] = sp + 0x10; R[A1] = sp + 0x20;
            DEAD(NO_V0);
            CALL(800296F8, 2, 800373D0);
            w32(R[S0] + 0xD4, R[V0]);
            moved_place_kept(R[SP] + 0x20, R[SP] + 0x10);
            goto out;
        }
        if (k == 1) {
            for (i = 0; i < 12; i += 4) { w32(sp + 0x30 + i, r32(R[S0] + 0x60 + i)); }
            for (i = 0; i < 12; i += 4) { w32(sp + 0x40 + i, r32(R[S0] + 0x60 + i)); }
            v = r32(HERO);
            if (R[S0] == v || r32(R[S0] + 0x44) == v) {
                R[A0] = R[S0]; R[A1] = sp + 0x30;
                DEAD(NO_V0);
                CALL(80029E40, 2, 800374D4);
            }
            R[A0] = R[S0]; R[A1] = R[SP] + 0x40;
            DEAD(NO_V0);
            CALL(80029C1C, 2, 800374E0);
            w32(R[S0] + 0xD4, R[V0]);
            moved_place_kept(R[SP] + 0x50, R[SP] + 0x40);
            goto out;
        }
        if (k != 6) {
            a3 = k == 4 || k == 5;
            a0 = k == 5 || k == 3;
            for (i = 0; i < 12; i += 4) w32(sp + 0x50 + i, r32(R[S0] + 0x60 + i));
            v = r32(R[S0] + 0x18);
            if (v == 0) v = r32(0x80065D5Cu);
            v = r32(r32(v + 0x10) + 0x2DC) & 1;
            a2 = v ? (a0 ? 6 : 2) : (a0 ? 5 : 1);
            R[A0] = R[S0]; R[A1] = sp + 0x50; R[A2] = a2; R[A3] = a3 < 1;
            DEAD(NO_V0);
            CALL(8002A22C, 4, 80037630);
            moved_place_kept(R[SP] + 0x60, R[SP] + 0x50);
            goto out;
        }
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(8002A728, 1, 800376E0);
    out:
        SPARE(COMPILED);
        return frame_out(0x80, 0x70, 3);
    default:
        return leave_it(pc);
    }
}
