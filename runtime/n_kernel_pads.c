/* The controllers read by the kernel itself, the way of the maker's first library, and the three patches to the kernel's
 * code that go with it (USA 8005B758 to 8005BB38; 8005BBD8 is the memory card's). Nobody asks for the controllers this
 * way in this game, which reads them with the later library (n_pads_read.c); the card's patch is made at the start.
 *
 * All find the kernel's code through one of its three tables of functions, whose address it answers itself (its functions
 * 0x56 and 0x57 behind 0xB0). Behind ours there is no kernel to patch: runtime/bios.c gives a table that points to
 * memory nobody uses. As in the original, those that call have no stack frame and keep where they return to in a word. */
#include "parts.h"
#include "n_object.h"

enum {
    TAKEN = 0x80060868,        /* 1: the kernel is reading them */
    SERIAL = 0x8006086C, INTERRUPTS = 0x80060870, /* where the port's registers are, and the interrupts' (the status, then the mask) */
    HANDLER = 0x8006EA48,      /* the link, "handle it" and "is it mine?": a record for the kernel's queue */
    READING_ON = 0x8006EA60, READING_OFF = 0x8006EA64, /* two places inside the kernel */
    BACK_TO = 0x8006EA58, BACK_TO_2 = 0x8006EA68, BACK_TO_3 = 0x80060B50
};

int pads_taken_noted(void) { w32(TAKEN, R[A0]); SPARE(COMPILED); return 1; } /* 8005B758 */

/* The kernel told where to leave what it reads, a0 to a3: two buffers with their sizes, or, the older of the two, one word
 * with the buttons (USA 8005B804, 8005B774). First the two patches and a handler of the library's own. */
#define PADS_TAKEN(door, r1, r2, r3, r4, r5, r6, r7) \
    switch (pc) { \
    case 0: \
        frame_in(0x28, 0x10, 4); \
        R[S0] = R[A0]; R[S1] = R[A1]; R[S2] = R[A2]; R[S3] = R[A3]; \
        DEAD(NO_V0); CALL(8005BB38, 0, r1); \
        DEAD(NO_V0); CALL(80048C38, 0, r2); \
        DEAD(NO_V0); CALL(8005BAC0, 0, r3); \
        DEAD(NO_V0); CALL(80048C48, 0, r4); \
        R[A0] = 0; \
        DEAD(NO_V0); CALL(8004B48C, 1, r5); \
        DEAD(NO_V0); CALL(8005B8FC, 0, r6); \
        R[A0] = R[S0]; R[A1] = R[S1]; R[A2] = R[S2]; R[A3] = R[S3]; \
        DEAD(NO_V0); CALL(door, 4, r7); \
        w32(TAKEN, 1); \
        R[V0] = 1; \
        SPARE(COMPILED); \
        return frame_out(0x28, 0x10, 4); \
    default: \
        return leave_it(pc); \
    }
uint32_t pads_taken_in_buffers(uint32_t pc) { PADS_TAKEN(8005BA58, 8005B830, 8005B838, 8005B840, 8005B848, 8005B850, 8005B858, 8005B86C) }
uint32_t pads_taken_in_a_word(uint32_t pc) { PADS_TAKEN(8005BA88, 8005B7A0, 8005B7A8, 8005B7B0, 8005B7B8, 8005B7C0, 8005B7C8, 8005B7DC) }

/* The kernel begins to read them, once a picture (USA 8005B894); */
uint32_t pads_begun(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        DEAD(NO_V0);
        CALL(8005BA68, 0, 8005B8A4);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(8004B48C, 1, 8005B8AC);
        DEAD(NO_V0);
        CALL(8005BA98, 0, 8005B8B4);
        R[V0] = 1;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* and stops (USA 8005B8C4). */
uint32_t pads_ended(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        DEAD(NO_V0);
        CALL(8005BAAC, 0, 8005B8D4);
        DEAD(NO_V0);
        CALL(8005BA78, 0, 8005B8DC);
        DEAD(NO_V0);
        CALL(8005B974, 0, 8005B8E4);
        w32(TAKEN, 0);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The library's handler put in the kernel's queue, the second to be asked, after taking it out in case it was there
 * (USA 8005B8FC); and taken out (8005B974). Both answer 1. */
uint32_t pads_handler_queued(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        DEAD(NO_V0);
        CALL(80048C38, 0, 8005B90C);
        R[S0] = HANDLER;
        w32(HANDLER + 4, 0x8005B9ACu); w32(HANDLER + 8, 0x8005BA14u);
        w32(HANDLER, 0); w32(HANDLER + 12, 0);
        R[A0] = 1; R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(80049C28, 2, 8005B94C);
        R[A0] = 1; R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(80049C18, 2, 8005B958);
        DEAD(NO_V0);
        CALL(80048C48, 0, 8005B960);
        R[V0] = 1;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}
uint32_t pads_handler_unqueued(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        DEAD(NO_V0);
        CALL(80048C38, 0, 8005B984);
        R[A0] = 1; R[A1] = HANDLER;
        DEAD(NO_V0);
        CALL(80049C28, 2, 8005B994);
        DEAD(NO_V0);
        CALL(80048C48, 0, 8005B99C);
        R[V0] = 1;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* That handler: is it mine? Yes, 1, when the picture's interrupt has come and is let in (USA 8005BA14). Then the
 * serial port is switched off, whatever it was doing, and a moment is let pass (8005B9AC, which falls into 8005B9B4). */
int picture_interrupt_come(void)
{
    uint32_t at = r32(INTERRUPTS);
    R[V0] = (mem_r32_slow(at + 4) & 1) && (mem_r32_slow(at) & 1);
    SPARE(COMPILED);
    return 1;
}
int serial_port_silenced(void)
{
    chip_w16(r32(SERIAL) + 10, 0);
    R[V0] = 0; /* no moment here: the original counts to ten for it */
    SPARE(COMPILED);
    return 1;
}

/* The kernel's own switches for reading, on and off: a jump to where the patch below says they are (USA 8005BA98, 8005BAAC). */
static uint32_t noted_place(uint32_t where)
{
    uint32_t t = R[T1] = r32(where);
#ifndef R64_SMALL
    native_also = 1u << T1;
#endif
    SPARE(0);
    STOP(t, 4);
    return recomp_call(t);
}
uint32_t kernel_reading_on(uint32_t pc) { return pc ? leave_it(pc) : noted_place(READING_ON); }
uint32_t kernel_reading_off(uint32_t pc) { return pc ? leave_it(pc) : noted_place(READING_OFF); }

/* Function 0x5B of the second table is where the kernel changes who acknowledges the picture's interrupt, and the
 * reading's code is at a known distance from it. This notes the two switches and takes away eleven instructions
 * (USA 8005BAC0); */
#define KERNEL_ASKED(number, ret) R[T2] = 0xB0; R[T1] = (number); DEAD(NO_V0); CALL_AT(0xB0, 0, ret)
uint32_t kernel_reading_patched(uint32_t pc)
{
    uint32_t code, i;
    switch (pc) {
    case 0:
        w32(BACK_TO, R[RA]);
        DEAD(NO_V0);
        CALL(80048C38, 0, 8005BAD0);
        KERNEL_ASKED(0x57, 8005BAE0);
        code = r32(or_low(R[V0] + 0x16C));
        w32(READING_ON, code + 0x884); w32(READING_OFF, code + 0x894);
        for (i = 0; i < 11; i++) w32(or_low(code + 0x594 + i * 4), 0);
        DEAD(NO_V0);
        CALL(80048B78, 0, 8005BB1C);
        SPARE(COMPILED);
        return R[RA] = r32(BACK_TO);
    default:
        return leave_it(pc);
    }
}

/* this another nine (USA 8005BB38); */
uint32_t kernel_reading_patched_first(uint32_t pc)
{
    uint32_t code, i;
    switch (pc) {
    case 0:
        w32(BACK_TO_2, R[RA]);
        DEAD(NO_V0);
        CALL(80048C38, 0, 8005BB48);
        KERNEL_ASKED(0x57, 8005BB58);
        code = r32(or_low(R[V0] + 0x16C));
        for (i = 0; i < 9; i++) w32(or_low(code + 0x62C + i * 4), 0);
        DEAD(NO_V0);
        CALL(80048B78, 0, 8005BB84);
        DEAD(NO_V0);
        CALL(80048C48, 0, 8005BB8C);
        SPARE(COMPILED);
        return R[RA] = r32(BACK_TO_2);
    default:
        return leave_it(pc);
    }
}

/* and this, for the memory card, puts three instructions of the library's (8005BC40) in the handler of exceptions, some way
 * after its beginning (USA 8005BBD8). */
uint32_t kernel_card_patched(uint32_t pc)
{
    uint32_t to, i;
    switch (pc) {
    case 0:
        w32(BACK_TO_3, R[RA]);
        DEAD(NO_V0);
        CALL(80048C38, 0, 8005BBE8);
        KERNEL_ASKED(0x56, 8005BBF4);
        to = r32(or_low(R[V0] + 0x18)) + 0x70;
        for (i = 0; i < 12; i += 4) w32(or_low(to + i), r32(0x8005BC40u + i));
        DEAD(NO_V0);
        CALL(80048B78, 0, 8005BC24);
        DEAD(NO_V0);
        CALL(80048C48, 0, 8005BC2C);
        SPARE(COMPILED);
        return R[RA] = r32(BACK_TO_3);
    default:
        return leave_it(pc);
    }
}
