/* The sound library's start, and what waits for the chip or for its transfers (USA 8004F914, 8004FA14, 8004FC94, 8004FE54,
 * 8004FFB8, 80050624, 8005070C, 800519C4; the rest of the library is in n_spu_library.c). Sound memory is filled in one of
 * two ways: by hand, 64 bytes at a time through one register, or by the machine's own copier (the fourth of its channels),
 * whose end comes as an interrupt that the library turns into an event of the kernel's. Each wait gives up after 3,840
 * looks. Names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"

int short_delay(void);
int dma_control_started(void);
int dma_control_started_linked(void);
int chip_register_set(void);

enum {
    CHIP = 0x8005FEBC,         /* where the chip's registers are */
    COPY_FROM = 0x8005FEC0, COPY_BLOCKS = 0x8005FEC4, COPY_GO = 0x8005FEC8, /* where the copier's three registers for this channel are */
    COPY_ON = 0x8005FECC,      /* and the one that switches channels on */
    TRANSFER_AT = 0x8005FED4,  /* a half: where the next transfer goes, in units of 8 bytes */
    BY_HAND = 0x8005FED8,
    WAITED = 0x8005FEF0,       /* 1: the last transfer is known to have ended */
    AT_THE_END_OF_ONE = 0x8005FEF4, /* the game's function to call then, or 0 */
    READING = 0x8005FF0C,      /* the transfer goes from the chip to memory */
    LAST_FROM = 0x8005FF10, LAST_BLOCKS = 0x8005FF14,
    EVENT = 0x8005FF34, NO_WAITING = 0x8005FF3C, EVENT_THERE = 0x8005FF9C,
    TRANSFER = 0x1A6, DATA = 0x1A8, CONTROL = 0x1AA, STATUS = 0x1AE,
    HOW = 0x30,                /* of the control register, how a transfer goes: 0 none, 0x10 by hand, 0x20 to the chip, 0x30 from it */
    LOOKS = 0xF01
};

static uint32_t chip(void) { return r32(CHIP); }
static uint32_t h16(uint32_t a) { return mem_r16(a); }

/* The chip's status, which begins with the bits of the control register, just set to "control". While ours is being
 * checked nothing has been written, so what the chip would say has to be told from that. */
static uint32_t status_now(uint32_t control)
{
#ifndef R64_SMALL
    if (native_check) return control & 0x3F;
#endif
    (void)control;
    return chip_r16(chip() + STATUS);
}

/* The library's complaint: which wait it was. */
#define COMPLAIN(which, ret) R[A0] = 0x80010EF8u; R[A1] = (which); DEAD(NO_V0); CALL(80048110, 2, ret)

/* The chip silenced and put as the library wants it. With a0 = 0 (else only the common registers) also: 16 bytes of
 * nothing sent to the start of the memory, all the voices given their first values, started and stopped (USA 8004FA14). */
uint32_t chip_put_to_rights(uint32_t pc)
{
    uint32_t c, i, n;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S0] = R[A0];
        chip_w32(r32(COPY_ON), mem_r32_slow(r32(COPY_ON)) | 0xB0000u);
        w32(BY_HAND, 0); w32(0x8005FEDCu, 0); mem_w16(TRANSFER_AT, 0);
        c = chip();
        chip_w16(c + 0x180, 0); chip_w16(c + 0x182, 0); chip_w16(c + CONTROL, 0);
        short_delay();
        chip_w16(c + 0x180, 0); chip_w16(c + 0x182, 0);
        for (n = 0; n < LOOKS && (status_now(0) & 0x7FF); n++) ;
        if (n == LOOKS) { COMPLAIN(0x80010F08u, 8004FABC); }
        w32(0x8005FEE0u, 2); w32(0x8005FEE4u, 3); w32(0x8005FEE8u, 8); w32(0x8005FEECu, 7); /* the unit of sound memory, four ways */
        c = chip();
        chip_w16(c + 0x1AC, 4);
        chip_w16(c + 0x184, 0); chip_w16(c + 0x186, 0);
        chip_w16(c + 0x18C, 0xFFFF); chip_w16(c + 0x18E, 0xFFFF);
        chip_w16(c + 0x198, 0); chip_w16(c + 0x19A, 0);
        for (i = 0; i < 10; i++) mem_w16(0x8006D730u + i * 2, 0);
        if (R[S0] == 0) {
            mem_w16(TRANSFER_AT, 0x200);
            for (i = 0; i < 8; i += 2) { chip_w16(c + 0x190 + i, 0); chip_w16(c + 0x1B0 + i, 0); }
            R[A0] = 0x8005FEFCu; R[A1] = 0x10;
            DEAD(NO_V0);
            CALL(8004FC94, 2, 8004FBAC);
            c = chip();
            for (i = 0; i < 24; i++) {
                uint32_t v = c + i * 16;
                chip_w16(v, 0); chip_w16(v + 2, 0); chip_w16(v + 4, 0x3FFF); chip_w16(v + 6, 0x200); chip_w16(v + 8, 0); chip_w16(v + 0xA, 0);
            }
            chip_w16(c + 0x188, 0xFFFF); chip_w16(c + 0x18A, 0xFF);
            short_delay();
            chip_w16(c + 0x18C, 0xFFFF); chip_w16(c + 0x18E, 0xFF);
            short_delay();
        }
        w32(WAITED, 1);
        chip_w16(chip() + CONTROL, 0xC000);
        w32(AT_THE_END_OF_ONE, 0); w32(0x8005FEF8u, 0);
        R[V0] = 0;
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* a1 bytes from a0 to the chip's memory, by hand: 64 at a time into its queue, which it is then told to put away
 * (USA 8004FC94). s0 the bytes of this turn, s1 those left, s2 where from, s3 the status there was. */
uint32_t block_written(uint32_t pc)
{
    uint32_t c, i, n, control;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S1] = R[A1]; R[S2] = R[A0];
        c = chip();
        R[S3] = chip_r16(c + STATUS) & 0x7FF;
        chip_w16(c + TRANSFER, h16(TRANSFER_AT));
        short_delay();
        while (R[S1]) {
            R[S0] = R[S1] <= 0x40 ? R[S1] : 0x40;
            c = chip();
            for (i = 0; i < R[S0]; i += 2) { chip_w16(c + DATA, h16(R[S2])); R[S2] += 2; }
            control = (chip_r16(c + CONTROL) & ~(uint32_t)HOW) | 0x10;
            chip_w16(c + CONTROL, control);
            short_delay();
            for (n = 0; n < LOOKS && (status_now(control) & 0x400); n++) ;
            if (n == LOOKS) { COMPLAIN(0x80010F18u, 8004FD7C); }
            R[S1] -= R[S0];
        }
        c = chip();
        control = chip_r16(c + CONTROL) & ~(uint32_t)HOW;
        chip_w16(c + CONTROL, control);
        for (n = 0; n < LOOKS && (status_now(control) & 0x7FF) != R[S3]; n++) ;
        if (n == LOOKS) { COMPLAIN(0x80010F2Cu, 8004FE10); }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}

/* The copier has ended (its interrupt's callback): no more transfer in the control register, and whoever waits is told:
 * the game's function if it gave one, else the kernel's event (USA 8004FE54, which falls into 8004FE5C). */
uint32_t transfer_ended(uint32_t pc)
{
    uint32_t at, n;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        if (r32(READING) == 0) short_delay();
        at = chip() + CONTROL;
        chip_w16(at, chip_r16(at) & ~(uint32_t)HOW);
        for (n = 0; n < LOOKS && (chip_r16(at) & HOW); n++) ;
        if (r32(AT_THE_END_OF_ONE)) {
            DEAD(NO_V0);
            CALL_AT(r32(AT_THE_END_OF_ONE), 0, 8004FEEC);
        } else {
            R[A0] = 0xF0000009u; R[A1] = 0x20;
            DEAD(NO_V0);
            CALL(80048BD8, 2, 8004FF00);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A transfer with the copier, a step each call, a0 says which: 2, to go to the byte address a1 of the chip's memory; 1, it
 * is to the chip, or 0, from it; 3, off it goes, with a2 bytes from or to a1. Answers 0, or -2 when the chip did not
 * take the step before (USA 8004FFB8). */
int transfer_step(void)
{
    uint32_t c = chip(), what = R[A0], n, how, sp = R[SP], linked, bytes;
    for (n = 0; n < 4; n++) w32(sp + n * 4, R[A0 + n]); /* the four arguments, in the place the caller keeps for them */
    R[V0] = 0;
    if (what == 2) {
        n = R[A1] >> (r32(0x8005FEE4u) & 31);
        mem_w16(TRANSFER_AT, n);
        chip_w16(c + TRANSFER, n);
    } else if (what < 2) {
        w32(READING, what == 0);
        for (n = 0; chip_r16(c + TRANSFER) != h16(TRANSFER_AT); n++) if (n == LOOKS - 1) goto not_taken;
        how = chip_r16(c + CONTROL);
        chip_w16(c + CONTROL, what ? (how & ~(uint32_t)HOW) | 0x20 : how | HOW);
    } else if (what == 3) {
        linked = r32(READING) == 1;
        for (n = 0; (chip_r16(c + CONTROL) & HOW) != (linked ? 0x30u : 0x20u); n++) if (n == LOOKS - 1) goto not_taken;
        if (linked) dma_control_started_linked(); else dma_control_started();
        w32(LAST_FROM, R[A1]);
        bytes = R[A2];
        w32(LAST_BLOCKS, (bytes >> 6) + ((bytes & 0x3F) != 0));
        chip_w32(r32(COPY_FROM), r32(LAST_FROM));
        chip_w32(r32(COPY_BLOCKS), r32(LAST_BLOCKS) << 16 | 0x10);
        chip_w32(r32(COPY_GO), linked ? 0x01000200u : 0x01000201u);
        R[V0] = 0;
    }
    if (0) not_taken: R[V0] = 0xFFFFFFFEu;
    SPARE(COMPILED);
    return 1;
}

/* The library started: interrupts ready, the chip put to rights, a note of its own for every voice when a0 is 0, the event for the
 * transfers' end, and no reverb (USA 80050624). */
uint32_t sound_library_started(uint32_t pc)
{
    static const uint32_t NOTHING[] = { 0x8005FF1Cu, 0x8005FF20u, 0x8005FF24u, 0x8005FF3Cu, 0x8005FED8u, 0x8005FF38u, 0x8005FF64u, 0x8005FF60u, 0x8005FF98u };
    uint32_t i;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        CALL(8004B49C, 0, 80050638);
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(8004FA14, 1, 80050640);
        if (R[S0] == 0) for (i = 0; i < 24; i++) mem_w16(0x8005FF68u + i * 2, 0xC000);
        DEAD(NO_V0);
        CALL(8005070C, 0, 8005066C);
        w32(0x8005FF40u, 0); w32(0x8005FF44u, 0);
        w32(0x8005FF50u, 0); mem_w16(0x8005FF54u, 0); mem_w16(0x8005FF56u, 0); w32(0x8005FF58u, 0); w32(0x8005FF5Cu, 0);
        w32(0x8005FF48u, r32(0x800603ACu));
        R[A0] = 0xD1; R[A1] = r32(0x800603ACu); R[A2] = 0;
        chip_register_set();
        for (i = 0; i < sizeof NOTHING / sizeof NOTHING[0]; i++) w32(NOTHING[i], 0);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* The event of the transfers' end, asked of the kernel once and enabled, with transfer_ended for the interrupt
 * (USA 8005070C). */
uint32_t transfer_event_opened(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[V0] = r32(EVENT_THERE);
        if (R[V0] == 0) {
            w32(EVENT_THERE, 1);
            DEAD(NO_V0);
            CALL(80048C38, 0, 80050730);
            R[A0] = 0x8004FE54u;
            DEAD(NO_V0);
            CALL(80050784, 1, 8005073C);
            R[A0] = 0xF0000009u; R[A1] = 0x20; R[A2] = 0x2000; R[A3] = 0;
            DEAD(NO_V0);
            CALL(80048BE8, 4, 80050754);
            w32(EVENT, R[V0]);
            R[A0] = R[V0];
            DEAD(NO_V0);
            CALL(80048C18, 1, 80050764);
            DEAD(NO_V0);
            CALL(80048C48, 0, 8005076C);
        }
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Has the last transfer ended? With a0 = 1 it waits until it has. 1 when so (USA 800519C4). */
uint32_t transfer_waited(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A0]; R[S0] = 1;
        R[V0] = 1;
        if (r32(NO_WAITING) == 1 || r32(WAITED) == 1) goto out;
        R[A0] = r32(EVENT);
        DEAD(NO_V0);
        CALL(80048C08, 1, 80051A14);
        if (R[S1] == 1) {
            while (R[V0] == 0) {
                R[A0] = r32(EVENT);
                DEAD(NO_V0);
                CALL(80048C08, 1, 80051A34);
            }
            R[V0] = 1;
        }
        if (R[V0] == 1) w32(WAITED, 1);
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* The library's own beginning for the kernel's handler of exceptions: its fourteen instructions (8004F97C) copied over the
 * handler's first ones, found through the kernel's third table. It keeps where it returns to in a word of its own, not in
 * the stack (USA 8004F914). */
uint32_t kernel_handler_patched(uint32_t pc)
{
    uint32_t to, i;
    switch (pc) {
    case 0:
        w32(0x80060B40u, R[RA]);
        DEAD(NO_V0);
        CALL(80048C38, 0, 8004F924);
        R[T2] = 0xB0; R[T1] = 0x56; /* the kernel's call number 0x56: where the table is */
        DEAD(NO_V0);
        CALL_AT(0xB0, 0, 8004F930);
        to = or_low(r32(or_low(R[V0] + 0x18)));
        for (i = 0; i < 14; i++) w32(to + i * 4, r32(0x8004F97Cu + i * 4));
        DEAD(NO_V0);
        CALL(80048B78, 0, 8004F960);
        DEAD(NO_V0);
        CALL(80048C48, 0, 8004F968);
        SPARE(COMPILED);
        return R[RA] = r32(0x80060B40u);
    default:
        return leave_it(pc);
    }
}

/* The chip's memory from the place a1 on read into a0, a2 blocks of 64 bytes, all in one call: the copier the other way
 * round (USA 8004FF10, which falls into 8004FF18). Nobody was seen calling it. */
int chip_memory_read(void)
{
    chip_w16(chip() + TRANSFER, R[A1]);
    short_delay();
    chip_w16(chip() + CONTROL, chip_r16(chip() + CONTROL) | HOW);
    short_delay();
    dma_control_started_linked();
    chip_w32(r32(COPY_FROM), R[A0]);
    chip_w32(r32(COPY_BLOCKS), R[A2] << 16 | 0x10);
    w32(READING, 1);
    chip_w32(r32(COPY_GO), 0x01000200);
    SPARE(COMPILED | NO_V0);
    return 1;
}
