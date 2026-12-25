/* The graphics library's calls that write the chip's two ports and the DMA channels that feed it (USA 8004E29C, 8004E2D4,
 * 8004E314, 8004E38C, 8004E3B0, 8004E8C0, 8004EA10, 8004EB4C, 8004ECC4, 8004DDE0, 8004E01C). The library keeps the address of each
 * register in a word of memory (0x8005F4DC the data port, 0x8005F4E0 the control port and its status, then channel 2's
 * address, block and control registers, 0x8005F4FC the DMA control), so every one goes through the slow ways of r64.h and
 * chip_w32 of parts.h. The ports cannot be read back as written: while checking, natives.c compares what ours notes with
 * what the original really writes, address, size, value and order. Not here: the waits that give up with a timeout (8004EB80, 8004E660: left to the
 * original, called). Names and meanings are guesses from what the functions touch. */
#include "parts.h"
#include "n_object.h"

enum {
    DATA_AT = 0x8005F4DC, CONTROL_AT = 0x8005F4E0, MADR_AT = 0x8005F4E4, BCR_AT = 0x8005F4E8, CHCR_AT = 0x8005F4EC, DPCR_AT = 0x8005F4FC,
    QUEUE_HEAD = 0x8005F500, QUEUE_TAIL = 0x8005F504, SAVED_MASK = 0x8005F508, SAVED_MASK_2 = 0x8005F510, DEADLINE = 0x8005F514, WAITED = 0x8005F518,
    SENT_STATE = 0x8005F408, QUEUE_SLOTS = 0x8006D5B0, SENT_BYTES = 0x8006D4A8,
    MAX_WIDTH = 0x8005F40C, MAX_HEIGHT = 0x8005F40E,
    READY = 0x04000000, TO_BE_READ = 0x08000000, BUSY = 0x01000000
};

static uint32_t port_data(void) { return r32(DATA_AT); }
static uint32_t port_control(void) { return r32(CONTROL_AT); }

/* Sends the control word a0 to the chip and keeps its low byte, by the command (its top byte), in a table (USA 8004E29C). */
int gpu_command_sent(void)
{
    chip_w32(port_control(), R[A0]);
    mem_w8(SENT_BYTES + (R[A0] >> 24), R[A0]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Tells the chip to take data (0x04000000), then sends it a1 words from a0 one by one; answers 0 (USA 8004E2D4). */
int gpu_words_sent(void)
{
    uint32_t src = R[A0], n = R[A1];
    chip_w32(port_control(), 0x04000000);
    while (n--) { chip_w32(port_data(), r32(src)); src += 4; }
    R[V0] = 0;
    SPARE(COMPILED);
    return 1;
}

/* Starts the list of commands at a0 by DMA: the direction asked, then channel 2's address, block size 0 and control for a
 * linked list (USA 8004E314). */
int gpu_list_started(void)
{
    chip_w32(port_control(), 0x04000002);
    chip_w32(r32(MADR_AT), R[A0]);
    chip_w32(r32(BCR_AT), 0);
    chip_w32(r32(CHCR_AT), 0x01000401);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Asks the chip what it is (control word 0x10000007); the answer 2 is the later kind, for which a0 bit 3 then turns the
 * texture disable (0x09000001) on and 2 or 1 is answered; for another the draw mode word is sent back with the status's low
 * bits and 0 is answered (USA 8004ECC4). */
int gpu_kind_asked(void)
{
    uint32_t data = port_data(), status;
    chip_w32(port_control(), 0x10000007);
    if ((mem_r32_slow(data) & 0x00FFFFFF) == 2) {
        if (R[A0] & 8) { chip_w32(port_control(), 0x09000001); R[V0] = 2; }
        else R[V0] = 1;
    } else {
        status = mem_r32_slow(port_control());
        chip_w32(data, (status & 0x3FFF) | 0xE1001000u);
        (void)mem_r32_slow(port_data());
        R[V0] = 0;
    }
    SPARE(COMPILED);
    return 1;
}

/* Sets the time by which the waits below give up: what the timer call says (-1) plus 0xF0, and clears the count (USA 8004EB4C). */
uint32_t wait_started(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = 0xFFFFFFFFu;
        CALL(8004B2A8, 1, 8004EB5C);
        R[V0] += 0xF0;
        w32(DEADLINE, R[V0]);
        w32(WAITED, 0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Starts the library's chip state over for mode a0: the queue emptied, the interrupts held while it works, and by the mode
 * (0 and 5; 1 and 3) the DMA channel's control written, its enable bit set in the DMA control, and either the chip reset and
 * two tables cleared, or the chip told to acknowledge and to reset its command buffer; for mode 0 the kind of chip is then
 * asked (USA 8004E8C0). */
uint32_t graphics_chip_reset(uint32_t pc)
{
    uint32_t mode;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        R[A0] = 0;
        CALL(8004B618, 1, 8004E8D8);
        w32(QUEUE_HEAD + 4, 0);
        R[V1] = r32(QUEUE_HEAD + 4);
        w32(SAVED_MASK_2, R[V0]);
        w32(QUEUE_HEAD, R[V1]);
        mode = R[S0] & 7;
        if (mode == 1 || mode == 3) {
            chip_w32(r32(CHCR_AT), 0x401);
            R[V1] = r32(DPCR_AT);
            chip_w32(R[V1], mem_r32_slow(R[V1]) | 0x800);
            chip_w32(port_control(), 0x02000000);
            chip_w32(port_control(), 0x01000000);
        } else if (mode == 0 || mode == 5) {
            chip_w32(r32(CHCR_AT), 0x401);
            R[V1] = r32(DPCR_AT);
            chip_w32(R[V1], mem_r32_slow(R[V1]) | 0x800);
            R[A0] = SENT_BYTES; R[A1] = 0; R[A2] = 0x100;
            chip_w32(port_control(), 0);
            CALL(8004F1A4, 3, 8004E974);
            R[A0] = QUEUE_SLOTS; R[A1] = 0; R[A2] = 0x180;
            CALL(8004F1A4, 3, 8004E988);
        }
        R[A0] = r32(SAVED_MASK_2);
        CALL(8004B618, 1, 8004E9EC);
        R[V0] = 0;
        if ((R[S0] & 7) == 0) {
            R[A0] = R[S0];
            CALL(8004ECC4, 1, 8004EA00);
        }
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Waits for the chip's queue to be empty (a0 = 0: giving up with -1 when the deadline passes, and answering 0), or, for
 * another a0, only looks: answers the number of commands queued when the chip is ready, or 1 if it is busy with none queued
 * (USA 8004EA10). */
uint32_t drawing_waited(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        if (R[A0] == 0) {
            CALL(8004EB4C, 0, 8004EA28);
            goto compared;
        again:
            CALL(8004E660, 0, 8004EA38);
            CALL(8004EB80, 0, 8004EA40);
            if (R[V0] != 0) { R[V0] = 0xFFFFFFFFu; goto out; }
        compared:
            if (r32(QUEUE_HEAD) != r32(QUEUE_TAIL)) goto again;
            goto idle;
        timed:
            CALL(8004EB80, 0, 8004EA74);
            if (R[V0] != 0) { R[V0] = 0xFFFFFFFFu; goto out; }
        idle:
            if (mem_r32_slow(r32(CHCR_AT)) & BUSY) goto timed;
            if (!(mem_r32_slow(port_control()) & READY)) goto timed;
            R[V0] = 0;
            goto out;
        }
        R[S0] = (r32(QUEUE_HEAD) - r32(QUEUE_TAIL)) & 3;
        if (R[S0] != 0) {
            CALL(8004E660, 0, 8004EAF0);
        }
        if (!(mem_r32_slow(r32(CHCR_AT)) & BUSY) && (mem_r32_slow(port_control()) & READY)) R[V0] = R[S0];
        else R[V0] = R[S0] ? R[S0] : 1;
    out:
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Puts the command a0 (a function to call with a1, a3 as its arguments) in the queue of four, or runs it at once if the
 * chip is idle and nothing is waiting. a1 may be a block of a2 bytes, copied into the queue's slot, or (a2 = 0) a pointer that
 * is kept as it is. Waits, giving up with -1, for room in the queue. Answers how many are queued (USA 8004E3B0, and 8004E38C,
 * which calls it with no size). */
uint32_t command_queued(uint32_t pc)
{
    uint32_t idx, slot;
    int32_t n, k;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S3] = R[A0]; R[S0] = R[A1]; R[S1] = R[A2]; R[S2] = R[A3];
        CALL(8004EB4C, 0, 8004E3DC);
        goto check;
    wait:
        CALL(8004EB80, 0, 8004E3EC);
        if (R[V0] != 0) { R[V0] = 0xFFFFFFFFu; goto out; }
        CALL(8004E660, 0, 8004E3FC);
    check:
        if (((r32(QUEUE_HEAD) + 1) & 3) == r32(QUEUE_TAIL)) goto wait;
        R[A0] = 0;
        CALL(8004B618, 1, 8004E424);
        w32(SAVED_MASK, R[V0]);
        R[A0] = SENT_STATE; R[V0] = 1;
        w32(R[A0] + 8, 1);
        if (mem_r8(R[A0] + 1) == 0) goto direct;
        if (r32(QUEUE_HEAD) == r32(QUEUE_TAIL) && !(mem_r32_slow(r32(CHCR_AT)) & BUSY) && r32(R[A0] + 0xC) == 0) goto direct;
        R[A0] = 2; R[A1] = 0x8004E660;
        CALL(8004B4FC, 2, 8004E4E4);
        idx = r32(QUEUE_HEAD); slot = QUEUE_SLOTS + idx * 0x60;
        if (R[S1] != 0) {
            n = (int32_t)R[S1]; n = n >= 0 ? n >> 2 : (n + 3) >> 2;
            for (k = 0; k < n; k++) w32(slot + 0xC + (uint32_t)k * 4, r32(R[S0] + (uint32_t)k * 4));
            w32(slot + 4, slot + 0xC);
        } else w32(slot + 4, R[S0]);
        w32(slot + 8, R[S2]);
        w32(slot, R[S3]);
        R[A0] = r32(SAVED_MASK);
        w32(QUEUE_HEAD, (idx + 1) & 3);
        CALL(8004B618, 1, 8004E620);
        CALL(8004E660, 0, 8004E628);
        R[V0] = (r32(QUEUE_HEAD) - r32(QUEUE_TAIL)) & 3;
        goto out;
    direct:
        while (!(mem_r32_slow(port_control()) & READY)) {}
        R[A0] = R[S0]; R[A1] = R[S2];
        CALL_AT(R[S3], 2, 8004E4BC);
        R[A0] = r32(SAVED_MASK);
        CALL(8004B618, 1, 8004E4CC);
        R[V0] = 0;
    out:
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}
uint32_t command_queued_plain(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A3] = R[A2]; R[A2] = 0;
        CALL(8004E3B0, 4, 8004E3A0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Writes the rectangle a0 (x, y, width, height, the last two kept inside the picture) of video memory from the pixels at a1:
 * a1's first words by the data port, the rest by DMA in blocks of 16 words; answers 0, or -1 if the wait for the chip gives
 * up (USA 8004DDE0). */
uint32_t image_loaded(uint32_t pc)
{
    uint32_t rect, a, words, blocks;
    int32_t w, h, product, count;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 6);
        R[S1] = R[A0]; R[S2] = R[A1];
        CALL(8004EB4C, 0, 8004DE0C);
        rect = R[S1];
        R[S5] = 0;
        w = i16(rect + 4);
        a = w < 0 ? 0 : ((int32_t)(int16_t)mem_r16(MAX_WIDTH) < w ? mem_r16(MAX_WIDTH) : mem_r16(rect + 4));
        mem_w16(rect + 4, a);
        h = i16(rect + 6);
        a = h < 0 ? 0 : ((int32_t)(int16_t)mem_r16(MAX_HEIGHT) < h ? mem_r16(MAX_HEIGHT) : mem_r16(rect + 6));
        mem_w16(rect + 6, a);
        product = i16(rect + 4) * (int32_t)(int16_t)a;
        count = product + 1;
        count += (int32_t)((uint32_t)count >> 31);
        words = (uint32_t)(count >> 1); blocks = (uint32_t)(count >> 5);
        R[S0] = blocks;
        if ((int32_t)words <= 0) { R[V0] = 0xFFFFFFFFu; goto out; }
        R[S0] = words - (blocks << 4);
        R[S4] = blocks;
        if (!(mem_r32_slow(port_control()) & READY)) {
            R[S3] = READY;
            for (;;) {
                R[A0] = 0xA0000000u;
                CALL(8004EB80, 0, 8004DEF4);
                if (R[V0] != 0) { R[V0] = 0xFFFFFFFFu; goto out; }
                if (mem_r32_slow(port_control()) & R[S3]) break;
            }
        }
        chip_w32(port_control(), 0x04000000);
        chip_w32(port_data(), 0x01000000);
        chip_w32(port_data(), R[S5] ? 0xB0000000u : 0xA0000000u);
        chip_w32(port_data(), r32(R[S1]));
        chip_w32(port_data(), r32(R[S1] + 4));
        for (R[S0]--; R[S0] != 0xFFFFFFFFu; R[S0]--) { chip_w32(port_data(), r32(R[S2])); R[S2] += 4; }
        if (R[S4] != 0) {
            chip_w32(port_control(), 0x04000002);
            chip_w32(r32(MADR_AT), R[S2]);
            chip_w32(r32(BCR_AT), (R[S4] << 16) | 0x10);
            chip_w32(r32(CHCR_AT), 0x01000201);
        }
        R[V0] = 0;
    out:
        return frame_out(0x30, 0x10, 6);
    default:
        return leave_it(pc);
    }
}

/* For the call below, which reads what it has just asked the chip for: while checking, a word for the chip is noted as always
 * and given to it as well. The original then asks again from the beginning, and what is asked only reads video memory. */
static void port_asked(int control, uint32_t v)
{
    chip_w32(control ? port_control() : port_data(), v);
#ifndef R64_SMALL
    if (native_check) { if (control) gpu_gp1(v); else gpu_gp0(v); }
#endif
}

/* The other way: the rectangle a0 of video memory (cut to the picture, as above) read into a1, the odd words one by one from the
 * data port and the rest by DMA in blocks of 16; answers 0, or -1 if there is nothing to read or a wait gives up (USA 8004E01C). */
uint32_t image_stored(uint32_t pc)
{
    uint32_t rect, status;
    int32_t size, words;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 5);
        R[S1] = R[A0]; R[S2] = R[A1];
        CALL(8004EB4C, 0, 8004E044);
        rect = R[S1];
        size = i16(rect + 4);
        mem_w16(rect + 4, size < 0 ? 0 : i16(MAX_WIDTH) < size ? mem_r16(MAX_WIDTH) : (uint32_t)size);
        size = i16(rect + 6);
        mem_w16(rect + 6, size < 0 ? 0 : i16(MAX_HEIGHT) < size ? mem_r16(MAX_HEIGHT) : (uint32_t)size);
        words = (i16(rect + 4) * i16(rect + 6) + 1) / 2;
        R[V0] = 0xFFFFFFFFu;
        if (words <= 0) goto out;
        R[S4] = (uint32_t)words >> 4; R[S0] = (uint32_t)words & 15;
        if (!(mem_r32_slow(port_control()) & READY)) {
            R[S3] = READY;
            do {
                DEAD(NO_V0);
                CALL(8004EB80, 0, 8004E128);
                if (R[V0]) { R[V0] = 0xFFFFFFFFu; goto out; }
            } while (!(mem_r32_slow(port_control()) & READY));
        }
        port_asked(1, 0x04000000);
        port_asked(0, 0x01000000);
        port_asked(0, 0xC0000000u);
        port_asked(0, r32(R[S1]));
        port_asked(0, r32(R[S1] + 4));
        status = mem_r32_slow(port_control());
        if (!(status & TO_BE_READ)) {
            R[S1] = TO_BE_READ;
            do {
                DEAD(NO_V0);
                CALL(8004EB80, 0, 8004E1D4);
                if (R[V0]) { R[V0] = 0xFFFFFFFFu; goto out; }
            } while (!(mem_r32_slow(port_control()) & TO_BE_READ));
        }
        for (; R[S0]; R[S0]--) { w32(R[S2], mem_r32_slow(port_data())); R[S2] += 4; }
        if (R[S4]) {
            chip_w32(port_control(), 0x04000003);
            chip_w32(r32(MADR_AT), R[S2]);
            chip_w32(r32(BCR_AT), R[S4] << 16 | 0x10);
            chip_w32(r32(CHCR_AT), 0x01000200);
#ifndef R64_SMALL
            if (native_check) for (size = 0; size < (int32_t)R[S4] * 16; size++) w32(R[S2] + (uint32_t)size * 4, mem_r32_slow(port_data())); /* the channel, which is only noted */
#endif
        }
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 5);
    default:
        return leave_it(pc);
    }
}
