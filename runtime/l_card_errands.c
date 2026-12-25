/* What is being done with the memory card, a step each picture, in the extra code file (docs/11, "The code of the level
 * files"): is it there, is it new, which files has it, formatting it. The card answers with events of the kernel: four
 * from the card itself and four from its line; each asks and is told in turn whether it has come. */
#include "saves.h"

enum { /* the events of each: done, an error, nobody answers, a new card */
    CARD_EVENTS = 0x80060A68, LINE_EVENTS = 0x80060A78,
    DONE = 0, NOBODY = 2, NEW = 3, NO_EVENT = 0xFFFFFFFFu,
    ERRAND_WAS = 0x800721EC, FLAGS_WERE = 0x800721E8,
};

/* Has the card said something? What, or -1. 80070F50 */
uint32_t card_said(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[A0] = 999; CALL(80032160, 1, 80070F64); /* a number at random, thrown away */
        R[S0] = 1;
        R[A0] = r32(CARD_EVENTS); CALL(80048C08, 1, 80070F74);
        if (R[V0] == 1) { R[V0] = DONE; goto out; }
        R[A0] = r32(CARD_EVENTS + 4); CALL(80048C08, 1, 80070F90);
        if (R[V0] == 1) goto out;
        R[A0] = r32(CARD_EVENTS + 8); CALL(80048C08, 1, 80070FAC);
        if (R[V0] == 1) { R[V0] = NOBODY; goto out; }
        R[A0] = r32(CARD_EVENTS + 12); CALL(80048C08, 1, 80070FC8);
        if (R[V0] == 1) { flags_on(F_CHANGED); R[V0] = NEW; goto out; }
        R[V0] = NO_EVENT;
out:    return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* Has the line? 80071074 */
uint32_t card_line_said(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[A0] = 999; CALL(80032160, 1, 80071088);
        R[S0] = 1;
        R[A0] = r32(LINE_EVENTS); CALL(80048C08, 1, 80071098);
        if (R[V0] == 1) { R[V0] = DONE; goto out; }
        R[A0] = r32(LINE_EVENTS + 4); CALL(80048C08, 1, 800710B4);
        if (R[V0] == 1) goto out;
        R[A0] = r32(LINE_EVENTS + 8); CALL(80048C08, 1, 800710D0);
        if (R[V0] == 1) { R[V0] = NOBODY; goto out; }
        R[A0] = r32(LINE_EVENTS + 12); CALL(80048C08, 1, 800710E4);
        R[V0] = R[V0] == 1 ? NEW : NO_EVENT;
out:    return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* Waits until the card says something. 80070FEC */
uint32_t card_waited(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = NO_EVENT;
        do { CALL_AT(0x80070F50, 0, 80071004); } while (R[V0] == NO_EVENT);
        return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* Until the line does. 8007110C */
uint32_t card_line_waited(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = NO_EVENT;
        do { CALL_AT(0x80071074, 0, 80071124); } while (R[V0] == NO_EVENT);
        return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* Whatever the card had said is forgotten. 8007101C */
uint32_t card_unsaid(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = r32(CARD_EVENTS); CALL(80048C08, 1, 80071034);
        R[A0] = r32(CARD_EVENTS + 4); CALL(80048C08, 1, 80071044);
        R[A0] = r32(CARD_EVENTS + 8); CALL(80048C08, 1, 80071054);
        R[A0] = r32(CARD_EVENTS + 12); CALL(80048C08, 1, 80071064);
        return frame_out(0x18, 0x10, 0);
    default: return leave_it(pc);
    }
}

/* And the line. 8007113C */
uint32_t card_line_unsaid(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = r32(LINE_EVENTS); CALL(80048C08, 1, 80071154);
        R[A0] = r32(LINE_EVENTS + 4); CALL(80048C08, 1, 80071164);
        R[A0] = r32(LINE_EVENTS + 8); CALL(80048C08, 1, 80071174);
        R[A0] = r32(LINE_EVENTS + 12); CALL(80048C08, 1, 80071184);
        return frame_out(0x18, 0x10, 0);
    default: return leave_it(pc);
    }
}

/* Is the card a0 formatted? Its first block begins with two letters: 1, 0, or -1 if it cannot be read. 80071758 */
uint32_t card_formatted(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x98, 0x90, 1);
        R[S0] = R[A0];
        R[A0] = R[SP] + 0x10; R[A1] = BLOCK_; CALL(800480E0, 2, 80071774);
        CALL_AT(0x8007113C, 0, 8007177C);
        CALL(8005B658, 0, 80071784);
        R[A0] = R[S0]; R[A1] = 0; R[A2] = R[SP] + 0x10; CALL(8005B648, 3, 80071794);
        CALL_AT(0x8007110C, 0, 8007179C);
        R[V0] = R[V0] ? 0xFFFFFFFFu : mem_r8(R[SP] + 0x10) == 'M' && mem_r8(R[SP] + 0x11) == 'C';
        return frame_out(0x98, 0x90, 1);
    default: return leave_it(pc);
    }
}

/* Spoils the first block, so that the card has to be formatted. 80071974 */
uint32_t card_spoiled(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x98, 0x90, 0);
        R[A0] = R[SP] + 0x10; R[A1] = BLOCK_; CALL(800480E0, 2, 80071988);
        mem_w8(R[SP] + 0x10, 0xFF); mem_w8(R[SP] + 0x11, 0xFF);
        CALL_AT(0x8007113C, 0, 80071998);
        CALL(8005B658, 0, 800719A0);
        R[A0] = 0; R[A1] = 0; R[A2] = R[SP] + 0x10; CALL(8005B638, 3, 800719B0);
        CALL_AT(0x8007110C, 0, 800719B8);
        R[V0] = R[V0] ? 0xFFFFFFFFu : 0;
        return frame_out(0x98, 0x90, 0);
    default: return leave_it(pc);
    }
}

/* Nothing to do: is there still a card, and the same one? 8006FAE0 */
uint32_t card_watched(uint32_t pc)
{
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = 0x80060000;
        if (r32(saves() + C_ASKED)) {
            R[A0] = 0; CALL(8005B618, 1, 8006FB0C);
            if (!R[V0]) goto out;
            w32(saves() + C_ASKED, 0);
        }
        CALL_AT(0x80070F50, 0, 8006FB28);
        if (R[V0] == 1) { now(NONE); flags_on(F_FAILED); goto out; }
        if (R[V0] == DONE && !(flags() & F_NO_CARD)) { now(NONE); goto out; }
        if (R[V0] == DONE || R[V0] == NEW) {
            CALL_AT(0x8007113C, 0, 8006FBB0);
            R[A0] = 0; CALL(8005B668, 1, 8006FBB8);
            CALL_AT(0x8007110C, 0, 8006FBC0);
            if (!R[V0]) { flags_off(F_FAILED | F_NO_CARD); flags_on(F_CHANGED | F_NOT_FORMATTED); now(NEW_CARD); wait_for(150); nothing_known(0); goto out; }
        } else if (R[V0] != NOBODY) goto out;
        now(NONE); flags_on(F_NO_CARD); flags_off(F_NOT_FORMATTED);
        nothing_known(0);
out:    return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* A new card: if it is formatted its games are looked for; if after a while it is not, that is said. 8006FC20 */
uint32_t card_new(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        w32(saves() + C_ASKED, 0);
        R[A0] = 0; CALL_AT(0x80071758, 1, 8006FC3C);
        if (R[V0] == 1) {
            flags_off(F_FAILED | F_NOT_FORMATTED); now(NONE);
            CALL_AT(0x800714AC, 0, 8006FC60);
            R[V0] = 1;
        } else {
            R[V0] = (uint32_t)waited();
            if (R[V0]) { nothing_known(0); flags_off(F_FAILED | F_NO_CARD); flags_on(F_NOT_FORMATTED); now(NONE); }
        }
        return frame_out(0x18, 0x10, 0);
    default: return leave_it(pc);
    }
}

/* Formatting it. 80070E80 */
uint32_t card_formatting(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = 0x80040000;
        R[A0] = THE_CARD; CALL(80048C98, 1, 80070EA0);
        if (R[V0] == 1) { flags_off(F_FAILED); flags_on(F_NO_CARD); now(NONE); }
        else if (waited()) { flags_on(F_FAILED); now(NONE); }
        R[V0] = 0;
        return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}

/* The list of the files whose names begin like a0, to a1. How many; with sixteen it stops. 80071194 */
uint32_t card_list(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0xA0, 0x90, 2);
        R[S1] = R[A1];
        R[A1] = R[A0]; R[A0] = R[SP] + 0x10; CALL(800480B0, 2, 800711B8);
        R[A0] = R[SP] + 0x10; R[A1] = 0x8006EB04; CALL(80048080, 2, 800711C8); /* "and whatever follows" */
        R[S0] = 0;
        R[A0] = R[SP] + 0x10; R[A1] = R[S1]; CALL(80048CA8, 2, 800711D8);
        if (R[V0] == R[S1]) {
            for (R[S0] = 1; R[S0] < 16; R[S0]++) {
                R[S1] += FILE_;
                R[A0] = R[S1]; CALL(80048CB8, 1, 800711F8);
                if (R[V0] != R[S1]) break;
            }
        }
        R[V0] = R[S0];
        return frame_out(0xA0, 0x90, 2);
    default: return leave_it(pc);
    }
}

/* The list a0 of a1 files in order: this game's own last, and by their names. 8007121C */
uint32_t card_list_ordered(uint32_t pc)
{
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0: /* s6: the file s2, at s5, is ours; s0 is where the file s1 is, which it is compared with */
        frame_in(0x60, 0x38, 9);
        R[S8] = R[A0]; R[S7] = R[A1];
        for (R[S2] = R[S4] = 0; (int32_t)R[S2] < (int32_t)R[S7]; R[S2]++, R[S4] += FILE_) {
            R[S5] = R[S8] + R[S4];
            R[A0] = R[S5]; CALL_AT(0x800713DC, 1, 80071268);
            R[S6] = R[V0];
            R[S1] = R[S2] + 1; R[S3] = R[S2] * 4;
            if ((int32_t)R[S1] >= (int32_t)R[S7]) continue;
            R[S0] = R[S8] + R[S1] * FILE_; R[S3] = R[S8] + R[S2] * FILE_;
            for (; (int32_t)R[S1] < (int32_t)R[S7]; R[S0] += FILE_) {
                R[A0] = R[S0]; CALL_AT(0x800713DC, 1, 800712A0);
                if (!R[S6]) { R[S1]++; continue; }
                if (R[V0]) {
                    R[A0] = R[S5]; R[A1] = R[S0]; CALL(80048090, 2, 800712B8);
                    R[S1]++;
                    if ((int32_t)R[V0] <= 0) continue;
                }
                R[A0] = R[S3]; R[A1] = R[SP] + 0x10; R[A2] = FILE_ / 2; CALL(8003A928, 3, 800712D0); /* they change places */
                R[A0] = R[S0]; R[A1] = R[S3]; R[A2] = FILE_ / 2; CALL(8003A928, 3, 800712E0);
                R[A0] = R[SP] + 0x10; R[A1] = R[S0]; R[A2] = FILE_ / 2; CALL(8003A928, 3, 800712F0);
                R[S4] -= FILE_; R[S2]--; /* and the one that is here now is looked at in turn */
                break;
            }
        }
        return frame_out(0x60, 0x38, 9);
    default: return leave_it(pc);
    }
}

/* Is a file of the list (a0) this game's? 800713DC */
uint32_t card_file_ours(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A1] = R[A0]; R[A0] = IS_OURS; R[A2] = 12;
        CALL(800480A0, 3, 800713F8);
        R[V0] = !R[V0];
        return frame_out(0x18, 0x10, 0);
    default: return leave_it(pc);
    }
}

/* With all the slots taken and none of ours: the card is full. 8007134C */
uint32_t card_full(uint32_t pc)
{
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        if (i32(saves() + C_SLOTS) >= 15) {
            R[S2] = r32(saves() + C_FILES); R[S0] = 0;
            if ((int32_t)R[S2] > 0) {
                R[S3] = 0x80060000; R[S1] = C_LIST;
                do {
                    R[A0] = saves() + R[S1]; CALL_AT(0x800713DC, 1, 800713A4);
                    if (R[V0]) goto out;
                    R[S0]++; R[S1] += FILE_;
                } while ((int32_t)R[S0] < (int32_t)R[S2]);
            }
            flags_on(F_FULL);
        }
out:    return frame_out(0x28, 0x10, 4);
    default: return leave_it(pc);
    }
}

/* Looking for the games: the card is asked, and its files listed. 8006FCAC */
uint32_t card_looked_at(uint32_t pc)
{
    SPARE(COMPILED | NO_V0);
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = 0x80060000;
        if (r32(saves() + C_ASKED)) {
            CALL_AT(0x8007101C, 0, 8006FCDC);
            R[A0] = 0; CALL(8005B628, 1, 8006FCE4);
            if (!R[V0]) goto out;
            w32(saves() + C_ASKED, 0);
        }
        CALL_AT(0x80070F50, 0, 8006FD00);
        if (R[V0] > NEW) goto out;
        if (R[V0] == NEW || (R[V0] != DONE && waited())) { nothing_known(F_FAILED); now(NONE); goto out; }
        if (R[V0] == DONE) {
            R[A0] = THE_CARD; R[A1] = saves() + C_LIST; CALL_AT(0x80071194, 2, 8006FD54);
            R[S0] = R[V0];
            R[A0] = saves() + C_LIST; R[A1] = R[S0]; CALL_AT(0x8007121C, 2, 8006FD68);
            if ((int32_t)R[S0] <= 0) { /* no files: perhaps they were not read well */
                uint32_t tries = r32(saves() + C_TRIES) + 1;
                w32(saves() + C_TRIES, tries);
                if ((int32_t)tries < 11) { now(LOOK); goto out; }
            }
            flags_off(F_FAILED);
            no_titles();
            CALL_AT(0x800719D8, 0, 8006FDAC);
            now(READ_FILES); wait_for(0x20);
            w32(saves() + C_SLOTS, 0); w32(saves() + C_FILES, R[S0]); w32(saves() + C_FILE, 0);
            goto out;
        }
        now(LOOK);
out:    return frame_out(0x20, 0x10, 2);
    default: return leave_it(pc);
    }
}

/* So many ticks (a0) of the clock that the game keeps in a word of its own (8003AE8C) were to be let go by; but the difference
 * is taken the wrong way round, so the first tick ends any wait. Nobody calls it. 80071448 */
uint32_t ticks_waited(uint32_t pc)
{
    switch (pc) {
    case 0:
        R[A1] = 0x80040000; R[V1] = r32(0x8003AE8C);
        do {
#ifndef R64_SMALL
            native_also = 1u << V1; /* kept from turn to turn */
#endif
            TURN(0x80071450u, 6, 0);
            __attribute__((fallthrough));
    case 0x80071450: ;
        } while (R[V1] - r32(0x8003AE8C) < R[A0]);
        SPARE(COMPILED | NO_V0);
        return R[RA];
    default: return leave_it(pc);
    }
}

/* A picture's step of what is being done with the card. 8006F9B8 */
uint32_t card_step(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = 0x80070000;
        w32(FLAGS_WERE, flags()); w32(ERRAND_WAS, errand()); /* nobody looks at them any more */
        switch (errand()) {
        case NONE: goto none;
        case LOOK: goto look;
        case FORMAT: goto format;
        case NEW_CARD: goto new_card;
        case READ_FILES: goto read;
        case WRITE: case WRITE_NEW: case WRITE_OVER: goto write;
        default: goto told; /* the original gets to each through a table, so each is a place too */
        }
none:       case 0x8006FA48: CALL_AT(0x8006FAE0, 0, 8006FA50); goto told;
look:       case 0x8006FA58: CALL_AT(0x8006FCAC, 0, 8006FA60); goto told;
format:     case 0x8006FA90: CALL_AT(0x80070E80, 0, 8006FA98); goto told;
read:       case 0x8006FA68: CALL_AT(0x8006FFF0, 0, 8006FA70); goto told;
write:      case 0x8006FA78: R[A0] = errand(); CALL_AT(0x800708C0, 1, 8006FA88); goto told;
new_card:   case 0x8006FAA0: CALL_AT(0x8006FC20, 0, 8006FAA8);
told:
        w32(GAME + 0x14C, flags());
        R[V0] = r32(saves() + C_SLOTS);
        w32(GAME + 0x154, R[V0]);
        return frame_out(0x18, 0x10, 1);
    default: return leave_it(pc);
    }
}
