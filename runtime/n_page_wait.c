/* Waiting for the level's pages to arrive and a few calls into the disc and sound libraries around it (USA 80012EAC,
 * 80012F7C with 80012F80, 80013000, 80013158), reading a file or a run of sectors off the disc (8001242C, 80013050)
 * and settling the page records of a run after its read (800131CC). They call the game's own code, so they are written in parts (parts.h).
 * Names are guesses from what the functions read and do. */
#include "parts.h"
#include "n_object.h"

enum { PAGE_MGR = 0x80061030u, DISC_BUSY = 0x80061A58u, MORE_TO_READ = 0x800691FCu };

/* Runs the game's loader until nothing is left to load: the loop asks the library to go on with what it has under way
 * when there is a load in flight (80035078, at +0x2E4 of the record that the word at 0x80065D5C points to), lets the
 * pager make room (80012CBC with -1), and, when the clock's mark at +0x1C differs from the one kept at 0x800608E8, runs
 * 80016634 with 1. It ends when neither the disc is busy nor more is waiting (USA 80012EAC). */
uint32_t wait_until_loaded(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        w32(PAGE_MGR + 0xA40u, 1);
        if (r32(PAGE_MGR + 0xA28u) == 0) goto last;
        for (;;) {
            v = r32(0x80065D5Cu);
            if (v && (int16_t)mem_r16(0x80060B1Cu) != -1) {
                R[A0] = r32(v + 0x10u) + 0x2E4u;
                DEAD(NO_V0);
                CALL(80035078, 1, 80012F00);
            }
            R[A0] = 0xFFFFFFFFu;
            DEAD(NO_V0);
            CALL(80012CBC, 1, 80012F08);
            if ((int32_t)r32(MORE_TO_READ) >= 0 && r32(0x800608E8u) != r32(r32(0x80061A7Cu) + 0x1Cu)) {
                R[A0] = 1;
                DEAD(NO_V0);
                CALL(80016634, 1, 80012F44);
            }
            if (r32(DISC_BUSY) != 0) continue;
        last:
            if ((int32_t)r32(MORE_TO_READ) < 0) break;
        }
        R[V0] = r32(MORE_TO_READ);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Asks the sound library for something about sound a0 when a flag of the game's (gp+0x2C, which arrives in v0: it is
 * the one instruction in front, 80012F7C) is set, nothing is under way (0x80061A5C) and the library says it is idle
 * (800459AC): its record (12 bytes each from 0x8006C4D8), masked to 23 bits, is turned into a message on the stack
 * (80045E68) and sent (80045B54 with 0x15) (USA 80012F80). */
uint32_t sound_message_send(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x18, 1);
        R[S0] = R[A0];
        if (R[V0] == 0 || r32(0x80061A5Cu) != 0) goto out;
        R[A0] = 1; R[A1] = 0;
        DEAD(NO_V0);
        CALL(800459AC, 2, 80012FB0);
        if (R[V0] != 0) goto out;
        R[A0] = r32(0x8006C4D8u + R[S0] * 12u) & 0x7FFFFFu;
        R[A1] = R[SP] + 0x10u;
        DEAD(NO_V0);
        CALL(80045E68, 2, 80012FE4);
        R[A0] = 0x15;
        R[A1] = R[SP] + 0x10u;
        DEAD(NO_V0);
        CALL(80045B54, 2, 80012FF0);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x18, 1);
    default:
        return leave_it(pc);
    }
}

/* Its first instruction, which the compiler moved up: is there a disc drive to tell? (USA 80012F7C) */
uint32_t sound_message_send_plain(uint32_t pc)
{
    if (pc) return leave_it(pc);
    R[V0] = r32(R[GP] + 0x2C);
    return sound_message_send(0);
}

/* A question to the disc library (80047F44 with a0 == 0 as 1, and 0 otherwise, and 0), then, when it answers 0, a second
 * (80045E48): -16 for an error from either, 0 when the first answers more than 0, otherwise 1 when the second answers 0
 * (USA 80013000). */
uint32_t disc_idle_question(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0] == 0;
        R[A0] = R[S0]; R[A1] = 0;
        DEAD(NO_V0);
        CALL(80047F44, 2, 8001301C);
        v = R[V0];
        if ((int32_t)v < 0) { R[V0] = 0xFFFFFFF0u; goto out; }
        if (v != 0) { R[V0] = 0; goto out; }
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(80045E48, 1, 80013034);
        v = R[V0];
        R[V0] = (int32_t)v >= 0 ? v == 0 : 0xFFFFFFF0u;
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Whether position a1 (a number kept doubled, -1 for "any") lies in the window of a record: ending at the word reached
 * through a0+0x24 and +0x14 (halved) and as long as the word at a0+0x1C (USA 80013158). */
int position_in_window(void)
{
    int32_t pos = (int32_t)R[A1] >> 1, end;
    uint32_t window;

    if ((int32_t)R[A1] == -1) {
        R[V0] = 1;
    } else {
        end = (int32_t)r32(r32(R[A0] + 0x24u) + 0x14u) >> 1;
        window = r32(R[A0] + 0x1Cu);
        R[V0] = end >= pos && (int32_t)((uint32_t)end - window) < pos;
    }
    SPARE(COMPILED);
    return 1;
}

/* Reads a file off the disc into memory (USA 8001242C). a0 is the file's record: its disc position in the low 23 bits
 * of the word at +0 and its size in the low 17 bits of the word at +4. a1 is a buffer, or 0 to take one from the pool
 * (the size rounded up to whole 2 KB sectors). Needs the disc flag (gp+0x2C) and a2 == 1: otherwise nothing is done and
 * the answer is what v0 holds (0, then 1). The position is turned into a disc location and the drive is told to seek
 * to it; the read is started and retried, with a message each time, until the library takes it and has no error; then
 * the buffer is made as long as the file when a pool one was bigger. Answers the buffer, or -15 when there was no room.
 * The two messages are the game's own text, printed by its library. */
uint32_t disc_file_read(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x38, 0x20, 4);
        v = r32(R[GP] + 0x2Cu);
        R[S1] = R[A1];
        R[V0] = v;
        if (v == 0) goto out;
        R[V0] = 1;
        R[S2] = 0;
        if (R[A2] != 1) goto out;
        R[S3] = R[A0];
        if (R[S1] == 0) {
            R[S2] = ((r32(R[S3] + 4u) & 0x1FFFFu) + 0x7FFu) >> 11 << 11;
            R[A0] = R[S2];
            DEAD(NO_V0);
            CALL(800112F8, 1, 80012494);
            R[S1] = R[V0];
            R[V0] = 0xFFFFFFF1u;
            if (R[S1] == 0) goto out;
        }
        for (;;) {
            R[S0] = R[SP] + 0x18u;
            R[A0] = r32(R[S3]) & 0x7FFFFFu;
            R[A1] = R[S0];
            DEAD(NO_V0);
            CALL(80045E68, 2, 800124BC);
            R[A0] = 2;
            R[A1] = R[S0];
            R[A2] = R[SP] + 0x10u;
            DEAD(NO_V0);
            CALL(80045A1C, 3, 800124CC);
            if (R[V0] == 0) {
                R[S0] = 0x10000u; /* the original has this half of the mask loaded by now */
                R[A0] = 0x800608A8u;
                DEAD(NO_V0);
                CALL(80048110, 1, 800124E0);
                continue;
            }
            R[S0] = 0x1FFFFu;
            R[A0] = ((r32(R[S3] + 4u) & R[S0]) + 0x7FFu) >> 11;
            R[A1] = R[S1];
            R[A2] = 0x80;
            DEAD(NO_V0);
            CALL(80047E40, 3, 80012514);
            if (R[V0] != 0) {
                R[A0] = 1;
                DEAD(NO_V0);
                CALL(80013000, 1, 80012524);
                if (R[V0] != 0xFFFFFFF0u) break;
            }
            R[A0] = 0x800608B0u;
            DEAD(NO_V0);
            CALL(80048110, 1, 80012538);
        }
        R[V0] = R[S1];
        if (R[S2] == 0) goto out;
        R[A1] = r32(R[S3] + 4u) & R[S0];
        if (R[S2] == R[A1]) goto out;
        R[A0] = R[S1];
        DEAD(NO_V0);
        CALL(80011540, 2, 80012564);
        R[S1] = R[V0];
        R[V0] = R[S1];
    out:
        SPARE(COMPILED);
        return frame_out(0x38, 0x20, 4);
    default:
        return leave_it(pc);
    }
}

/* Starts reading a run of a file's sectors (USA 80013050): a0 is a record of the page manager (its buffer at +0, the
 * page at +0x14, and when the halfword at +0xA is not 0, a halfword at +8 that moves the start), a1 the number of 2 KB
 * pages. Works out the disc position of the run from the level's index (the manager's table at +0x18, a word per page
 * at +0x420 whose upper bits say where the page is, and the base at +0x20), then sets the drive's location, starts the
 * read and retries until the library has no error and takes the read. Answers -255 (nothing yet). */
uint32_t sectors_request(uint32_t pc)
{
    uint32_t a2, a3, v0, v1, mgr = PAGE_MGR;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x20, 3);
        a2 = R[A0];
        a3 = r32(a2 + 0x14u);
        if ((int16_t)mem_r16(a2 + 0xAu) != 0) {
            int32_t first = (int16_t)mem_r16(a2 + 8u);
            R[S2] = (R[A1] << 5) - (uint32_t)first;
            R[S1] = r32(a2) + ((uint32_t)first << 11);
            v0 = r32(r32(mgr + 0x18u) + (((int32_t)a3 >> 1) << 2) + 0x420u) >> 6;
            v1 = r32(mgr + 0x20u);
        } else {
            R[S2] = R[A1] << 5;
            v1 = r32(mgr + 0x20u) + r32(r32(mgr + 0x18u) + 0x418u);
            R[S1] = r32(a2);
            v0 = (uint32_t)((int32_t)a3 >> 1) << 5;
        }
        R[S0] = v1 + v0;
        for (;;) {
            R[A0] = R[S0];
            R[A1] = R[SP] + 0x10u;
            DEAD(NO_V0);
            CALL(80045E68, 2, 800130EC);
            R[A0] = 2;
            R[A1] = R[SP] + 0x10u;
            DEAD(NO_V0);
            CALL(80045B54, 2, 800130F8);
            if (R[V0] == 0) continue;
            R[A0] = 1; R[A1] = 0;
            DEAD(NO_V0);
            CALL(800459AC, 2, 80013108);
            R[V1] = R[V0];
            if (R[V1] == 0) {
                R[A0] = 0; R[A1] = 0;
                DEAD(NO_V0);
                CALL(800459AC, 2, 80013120);
                R[V1] = 5;
            } else {
                R[V0] = 5;
            }
            if (R[V0] == R[V1]) continue;
            R[A0] = R[S2]; R[A1] = R[S1]; R[A2] = 0x80;
            DEAD(NO_V0);
            CALL(80047E40, 3, 80013138);
            if (R[V0] != 0) break;
        }
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x30, 0x20, 3);
    default:
        return leave_it(pc);
    }
}

/* Settles the page records of one run after its read (USA 800131CC). a0 is the run's last record (0x2C bytes each,
 * the run counted back from it by the word at +0x1C). A record in state 3 or 13 (0xD) is only let go to the relocation
 * of its entry (80012588) and set to state 4. Otherwise, when the last record is in state 2, every record of the run
 * gets 0 in the halfword at +0xA and becomes state 3 if it is in state 2 itself and 13 otherwise; one that became 13 has
 * +0x10 set to what +0x2C holds, and a mark (0x8765) is written where that points. (The original has a branch for the
 * records after the first, which would take their place in the buffer from the level's index, but it tests a register
 * that stays 0 all along, so it is never taken.) Answers the last record dealt with. */
#if LATER_DISC
int checksum_words(void);
int slot_made_loading(void);

/* Is a page as it was written? Its word at +0xC is the sum of the rest, counted with that word at 0 (Europe 8001270C).
 * Not asked on the console: every sector of a pack was compared with the disc when it was made, a cartridge does not misread, and the
 * pages of textures and sound come without what is read from the cartridge later, so their sum would never be the one written. */
static int page_is_right(uint32_t page)
{
#ifdef N64
    (void)page;
    return 1;
#endif
    uint32_t sum = r32(page + 0xCu), counted;
    w32(page + 0xCu, 0);
    R[A0] = page; R[A1] = 0x10000;
    checksum_words();
    counted = R[V0];
    w32(page + 0xCu, sum);
    return counted == sum;
}
#endif

uint32_t page_run_settle(uint32_t pc)
{
    uint32_t rec, i, count, state;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, LATER_DISC);
#if LATER_DISC
        R[S0] = R[A0];
#endif
        rec = R[A0];
        state = (uint32_t)(int32_t)(int16_t)mem_r16(rec + 4u);
        count = r32(rec + 0x1Cu);
        if (state == 3 || state == 0xD) {
#if LATER_DISC /* a page that came wrong is asked for again */
            if (r32(0x80061A70u) && !page_is_right(r32(rec))) {
                R[A0] = R[S0];
                slot_made_loading();
                goto out;
            }
#endif
            R[A0] = r32(rec);
            mem_w16(rec + 4u, 4);
            DEAD(NO_V0);
            CALL(80012588, 1, 80013208);
            R[V0] = 0;
            goto out;
        }
        if ((int32_t)count <= 0) { R[V0] = R[V1]; goto out; }
        for (i = 0; i < count; i++, rec -= 0x2Cu) {
            R[V1] = rec;
            if (state != 2) continue;
            mem_w16(rec + 0xAu, 0);
            if ((int16_t)mem_r16(rec + 4u) == (int32_t)state) {
                mem_w16(rec + 4u, 3);
                continue;
            }
            mem_w16(rec + 4u, 0xD);
            w32(rec + 0x10u, r32(rec + 0x2Cu));
            mem_w16(r32(rec + 0x10u), 0x8765);
        }
        R[V0] = R[V1];
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, LATER_DISC);
    default:
        return leave_it(pc);
    }
}
