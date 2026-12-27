/* The rest of the graphics library's calls that wait for the chip or feed it (USA 8004DAB8, 8004DAD0, 8004DBB0, 8004E2C0,
 * 8004E35C, 8004E660, 8004EB80, 8004ED64, 8004EE50, 8004EF3C, 8004F080, 8004F17C); the others are in n_graphics_ports.c, with
 * the words where the library keeps its registers' addresses.
 *
 * The console's chip can be busy for a long time, and the library then keeps up to four pieces of work in a queue: each is
 * a function with two arguments, and the interrupt at the end of one takes up the next. In our runtime the chip has always
 * finished by the time anybody asks (gpu_status, gpu.c; dma_run, hw.c), so nothing is ever queued: no session has run any of
 * this, and the loops that wait take no time from the clock. Names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"

enum {
    DATA_AT = 0x8005F4DC, CONTROL_AT = 0x8005F4E0, MADR_AT = 0x8005F4E4, CHCR_AT = 0x8005F4EC, /* where the chip's two ports are, and its channel's registers */
    TABLE_TO = 0x8005F4F0, TABLE_WORDS = 0x8005F4F4, TABLE_GO = 0x8005F4F8, /* and those of the channel that empties ordering tables */
    DPCR_AT = 0x8005F4FC,
    QUEUE_HEAD = 0x8005F500, QUEUE_TAIL = 0x8005F504, QUEUE_SLOTS = 0x8006D5B0, /* the queue: who puts in, who takes out, 0x60 bytes each */
    MASK_RUNNING = 0x8005F50C, MASK_GIVEN_UP = 0x8005F510, DEADLINE = 0x8005F514, WAITED = 0x8005F518,
    TABLE = 0x8005F400, PRINT = 0x8005F404, THE_LEVEL = 0x8005F40A, WIDTH = 0x8005F40C, HEIGHT = 0x8005F40E,
    TOLD_AT_THE_END = 0x8005F410, WHEN_DONE = 0x8005F414, /* 1: the game's function has still to be called when all is done; and that function */
    COPY_PACKET = 0x8005F4A0,  /* the command that copies video memory: from, to and size at +8, +0xC and +0x10 */
    CLEAR_LIST = 0x8006D460, CLEAR_REST = 0x8006D488, SENT_BYTES = 0x8006D4A8,
    READY = 0x04000000, BUSY = 0x01000000, LOOKS = 0xF0000
};

static uint32_t port(uint32_t kept_at) { return r32(kept_at); }
static uint32_t chip_status(void) { return mem_r32_slow(port(CONTROL_AT)); }
static uint32_t still_sending(void) { return mem_r32_slow(port(CHCR_AT)) & BUSY; }
static uint32_t waiting(void) { return (r32(QUEUE_HEAD) - r32(QUEUE_TAIL)) & 3; }

int gpu_status_read(void) { R[V0] = chip_status(); SPARE(COMPILED); return 1; } /* 8004DAB8 */
int gpu_sent_byte(void) { R[V0] = mem_r8(SENT_BYTES + R[A0]); SPARE(COMPILED); return 1; } /* 8004E2C0: what was last sent with command a0 */

/* One of the numbers the chip has been told (a0: 3 and 4, the drawing area's corners; 5, the offset), asked back from it
 * (USA 8004E35C). */
static uint32_t told_before(uint32_t which)
{
    chip_w32(port(CONTROL_AT), 0x10000000 | which);
    return mem_r32_slow(port(DATA_AT)) & 0x00FFFFFF;
}
int gpu_number_asked(void) { R[V0] = told_before(R[A0]); SPARE(COMPILED); return 1; }

/* The queue taken up: while there is something in it and the chip can take it, the next piece is done; at the last one the
 * interrupt that would call this again is let go, and when all is done the game's own function is called, once. With
 * the interrupts held. Answers how many wait, or 1 if the chip is still sending (USA 8004E660). */
uint32_t queue_taken_up(uint32_t pc)
{
    uint32_t slot;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = BUSY;
        R[V0] = 1;
        if (still_sending()) goto out;
        R[A0] = 0;
        CALL(8004B618, 1, 8004E694);
        w32(MASK_RUNNING, R[V0]);
        if (r32(QUEUE_HEAD) != r32(QUEUE_TAIL) && !still_sending()) {
            R[S1] = READY; R[S0] = BUSY;
            do {
                if (((r32(QUEUE_TAIL) + 1) & 3) == r32(QUEUE_HEAD) && r32(WHEN_DONE) == 0) {
                    R[A0] = 2; R[A1] = 0;
                    CALL(8004B4FC, 2, 8004E714);
                }
                while (!(chip_status() & READY)) {}
                slot = QUEUE_SLOTS + r32(QUEUE_TAIL) * 0x60;
                R[A0] = r32(slot + 4); R[A1] = r32(slot + 8);
                CALL_AT(r32(slot), 2, 8004E7B8);
                w32(QUEUE_TAIL, (r32(QUEUE_TAIL) + 1) & 3);
            } while (r32(QUEUE_HEAD) != r32(QUEUE_TAIL) && !still_sending());
        }
        R[A0] = r32(MASK_RUNNING);
        CALL(8004B618, 1, 8004E820);
        if (r32(QUEUE_HEAD) == r32(QUEUE_TAIL) && !still_sending() && r32(TOLD_AT_THE_END) && r32(WHEN_DONE)) {
            w32(TOLD_AT_THE_END, 0);
            CALL_AT(r32(WHEN_DONE), 0, 8004E890);
        }
        R[V0] = waiting();
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The look at the clock that every wait makes: 0, go on waiting. Past the time the wait was given, or after too many looks,
 * it complains, forgets the queue, starts the chip over and answers -1 (USA 8004EB80). */
uint32_t wait_given_up(uint32_t pc)
{
    uint32_t looks;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x18, 0);
        R[A0] = 0xFFFFFFFFu;
        CALL(8004B2A8, 1, 8004EB90);
        if (i32(DEADLINE) >= (int32_t)R[V0]) {
            looks = r32(WAITED);
            w32(WAITED, looks + 1);
            R[V0] = 0;
            if ((int32_t)looks <= (int32_t)LOOKS) goto out;
        }
        R[A0] = 0x80010EB4u; R[A1] = waiting(); R[A2] = chip_status(); R[A3] = mem_r32_slow(port(CHCR_AT));
        w32(R[SP] + 0x10, mem_r32_slow(port(MADR_AT)));
        DEAD(NO_V0);
        CALL(80048110, 4, 8004EC24);
        R[A0] = 0;
        CALL(8004B618, 1, 8004EC2C);
        w32(MASK_GIVEN_UP, R[V0]);
        w32(QUEUE_TAIL, 0); w32(QUEUE_HEAD, 0);
        chip_w32(port(CHCR_AT), 0x401);
        chip_w32(port(DPCR_AT), mem_r32_slow(port(DPCR_AT)) | 0x800);
        chip_w32(port(CONTROL_AT), 0x02000000);
        chip_w32(port(CONTROL_AT), 0x01000000);
        R[A0] = r32(MASK_GIVEN_UP);
        CALL(8004B618, 1, 8004ECA8);
        R[V0] = 0xFFFFFFFFu;
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x18, 0);
    default:
        return leave_it(pc);
    }
}

/* From here on the interrupt at the end of a transfer takes up the queue (USA 8004F17C). */
uint32_t queue_after_transfer(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = 2; R[A1] = 0x8004E660u;
        CALL(8004B4FC, 2, 8004F194);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* What four calls have in common, for who does not want the queue: wait for the chip to be free, giving up with -1, and
 * then have the queue taken up when what comes next ends. Between two of the caller's lines, inside its switch. */
#define CHIP_AWAITED(r1, r2, r3) \
        R[A0] = 0xFFFFFFFFu; \
        CALL(8004B2A8, 1, r1); \
        w32(DEADLINE, R[V0] + 0xF0); w32(WAITED, 0); \
        while (still_sending() || !(chip_status() & READY)) { \
            CALL(8004EB80, 0, r2); \
            if (R[V0]) { R[V0] = 0xFFFFFFFFu; goto out; } \
        } \
        R[A0] = 2; R[A1] = 0x8004F17Cu; \
        CALL(8004B4FC, 2, r3)

/* Video memory read into a1 (USA 8004ED64), written from a1 (8004EE50): the rectangle a0. */
uint32_t image_stored_now(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0]; R[S1] = R[A1];
        R[A0] = 0x80010EE8u; R[A1] = R[S0];
        CALL(8004C668, 2, 8004ED8C);
        CHIP_AWAITED(8004ED94, 8004EDC4, 8004EE1C);
        R[A0] = R[S0]; R[A1] = R[S1];
        CALL_AT(r32(r32(TABLE) + 0x20), 2, 8004EE38);
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}
uint32_t image_loaded_now(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0]; R[S1] = R[A1];
        R[A0] = 0x80010E0Cu; R[A1] = R[S0];
        CALL(8004C668, 2, 8004EE78);
        CHIP_AWAITED(8004EE80, 8004EEB0, 8004EF08);
        R[A0] = R[S0]; R[A1] = R[S1];
        CALL_AT(r32(r32(TABLE) + 0x1C), 2, 8004EF24);
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The rectangle a0 of video memory copied to the place a1, a2; -1 also when it is empty (USA 8004EF3C). */
uint32_t image_moved_now(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S0] = R[A0]; R[S2] = R[A1]; R[S1] = R[A2];
        R[A0] = 0x80010E18u; R[A1] = R[S0];
        CALL(8004C668, 2, 8004EF6C);
        CHIP_AWAITED(8004EF74, 8004EFA4, 8004EFFC);
        R[V0] = 0xFFFFFFFFu;
        if (mem_r16(R[S0] + 4) && mem_r16(R[S0] + 6)) {
            w32(COPY_PACKET + 0xC, R[S1] << 16 | (R[S2] & 0xFFFF));
            w32(COPY_PACKET + 8, r32(R[S0]));
            w32(COPY_PACKET + 0x10, r32(R[S0] + 4));
            R[A0] = COPY_PACKET;
            CALL_AT(r32(r32(TABLE) + 0x18), 1, 8004F064);
            R[V0] = 0;
        }
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* The list of commands a0 drawn (USA 8004F080, which falls into 8004F088). */
uint32_t list_drawn_now(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        if (mem_r8(THE_LEVEL) >= 2) {
            R[A0] = 0x80010E54u; R[A1] = R[S0];
            CALL_AT(r32(PRINT), 2, 8004F0BC);
        }
        CHIP_AWAITED(8004F0C4, 8004F0F4, 8004F14C);
        R[A0] = R[S0];
        CALL_AT(r32(r32(TABLE) + 0x18), 1, 8004F168);
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* An ordering table of a1 words at a0 emptied by the channel made for it, from the last word to the first. Answers a1,
 * or -1 when the wait gives up (USA 8004DAD0). */
uint32_t table_emptied(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A1];
        chip_w32(port(DPCR_AT), mem_r32_slow(port(DPCR_AT)) | 0x08000000);
        chip_w32(port(TABLE_GO), 0);
        chip_w32(port(TABLE_TO), R[A0] + R[S0] * 4 - 4);
        chip_w32(port(TABLE_WORDS), R[S0]);
        chip_w32(port(TABLE_GO), 0x11000002);
        DEAD(NO_V0);
        CALL(8004EB4C, 0, 8004DB48);
        while (mem_r32_slow(port(TABLE_GO)) & BUSY) {
            R[S1] = BUSY;
            CALL(8004EB80, 0, 8004DB74);
            if (R[V0]) { R[V0] = 0xFFFFFFFFu; goto out; }
        }
        R[V0] = R[S0];
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The rectangle a0 of video memory, first cut to the picture's size, filled with the colour a1 (its top bit: also where
 * the picture is being shown). The chip's own filling goes by blocks of 64 pixels; when the rectangle does not, it is drawn as
 * a flat shape, for which the drawing area is opened wide, and a second list puts it back as it was (USA 8004DBB0). */
static uint32_t cut_to(uint32_t size, uint32_t most) { return (int32_t)(int16_t)size < 0 ? 0 : (int16_t)size > (int32_t)(int16_t)most - 1 ? most - 1 : size; }
int gpu_list_started(void);
int rectangle_filled(void)
{
    uint32_t where = R[A0], colour = R[A1] & 0x00FFFFFF, mode;
    mem_w16(where + 4, cut_to(mem_r16(where + 4), mem_r16(WIDTH)));
    mem_w16(where + 6, cut_to(mem_r16(where + 6), mem_r16(HEIGHT)));
    mode = 0xE1000000u | R[A1] >> 31 << 10 | (chip_status() & 0x7FF);
    if ((mem_r16(where) | mem_r16(where + 4)) & 0x3F) {
        w32(CLEAR_LIST, 0x08000000 | (CLEAR_REST & 0x00FFFFFF));
        w32(CLEAR_LIST + 4, 0xE3000000u); w32(CLEAR_LIST + 8, 0xE4FFFFFFu); w32(CLEAR_LIST + 0xC, 0xE5000000u);
        w32(CLEAR_LIST + 0x10, 0xE6000000u);
        w32(CLEAR_LIST + 0x14, mode);
        w32(CLEAR_LIST + 0x18, 0x60000000 | colour);
        w32(CLEAR_LIST + 0x1C, r32(where)); w32(CLEAR_LIST + 0x20, r32(where + 4));
        w32(CLEAR_REST, 0x03FFFFFF);
        w32(CLEAR_REST + 4, 0xE3000000u | told_before(3));
        w32(CLEAR_REST + 8, 0xE4000000u | told_before(4));
        w32(CLEAR_REST + 0xC, 0xE5000000u | told_before(5));
    } else {
        w32(CLEAR_LIST, 0x05FFFFFF);
        w32(CLEAR_LIST + 4, 0xE6000000u);
        w32(CLEAR_LIST + 8, mode);
        w32(CLEAR_LIST + 0xC, 0x02000000 | colour);
        w32(CLEAR_LIST + 0x10, r32(where)); w32(CLEAR_LIST + 0x14, r32(where + 4));
    }
    R[A0] = CLEAR_LIST;
    gpu_list_started();
    R[V0] = 0;
    SPARE(COMPILED);
    return 1;
}
