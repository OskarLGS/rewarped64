/* The small calls of the console maker's timer and interrupt library, and the C library's block copy (USA 8004898C,
 * 80048CD8, 80048DAC, 80048DDC, 80048E10, 80049420, 8004944C, 8004B1C8, 8004B49C, 8004B4CC, 8004B4FC, 8004B52C,
 * 8004B5F0, 8004B618, 8004BB80, 8004BC44, 8004BCBC, 8004BCE8, 8004BF90, 8004BFBC, 8004BFD4). Every register of the
 * machine is reached by a pointer the library keeps in a word of memory, and here goes through the slow ways of r64.h
 * (reading) and chip_w16 / chip_w32 of parts.h (writing: once only while checking). Not here: what waits for a timer
 * or an interrupt (8004B1E4, 8004B2A8, 80049B08, 80049B5C, 80049BEC) and the interrupt handlers themselves.
 * Names and meanings are guesses from what the functions touch. */
#include "parts.h"
#include "n_object.h"

enum {
    TIMERS = 0x8005E1CC,       /* where the three timers' registers start: 16 bytes each (the value, the mode at +4, the target at +8) */
    IRQ = 0x8005E1C8,          /* the interrupt registers (the status, then the mask at +4) */
    IRQ_BITS = 0x8005E1D0,     /* the interrupt's bit of each timer */
    CALLBACKS = 0x8005F364,    /* eight callbacks, each a word */
    CALL_COUNT = 0x8005F384,
    TABLE = 0x8005F350,        /* a table of the library's own calls */
    MASK_AT = 0x8005F358,      /* where the interrupt mask is */
    PAUSED = 0x8005F3B4
};

/* Copies a2 bytes from a1 to a0, from the front when a0 is below a1 and else from the back, so that the two may
 * overlap. Answers a0 (moved to the end when it went from the front) (USA 8004898C). */
int memory_moved(void)
{
    uint32_t to = R[A0], from = R[A1];
    int32_t n = (int32_t)R[A2];
    if (to < from) {
        while (n-- > 0) mem_w8(to++, mem_r8(from++));
        R[V0] = to;
    } else {
        while (n-- > 0) mem_w8(to + (uint32_t)n, mem_r8(from + (uint32_t)n));
        R[V0] = to;
    }
    SPARE(COMPILED);
    return 1;
}

/* Sets timer a0's mode and target (a1) from the flags in a2: bit 0 (clear: the counter runs free), bit 4 (an interrupt at
 * the target), bit 12 (bit 4 of the mode). Answers 1, or 0 for a timer of 3 or more (USA 80048CD8). */
int timer_set(void)
{
    uint32_t t = R[A0] & 0xFFFF, flags = R[A2], mode = 0x48, base;
    if (t >= 3) { R[V0] = 0; SPARE(COMPILED); return 1; }
    base = r32(TIMERS) + t * 16;
    chip_w16(base + 4, 0);
    chip_w16(base + 8, R[A1]);
    if (t < 2) {
        if (flags & 0x10) mode = 0x49;
        if (!(flags & 1)) mode |= 0x100;
    } else if (!(flags & 1)) mode = 0x248;
    if (flags & 0x1000) mode |= 0x10;
    chip_w16(base + 4, mode);
    R[V0] = 1;
    SPARE(COMPILED);
    return 1;
}

/* Switches on (USA 80048DAC) or off (80048DDC) the interrupt of timer a0 in the mask. The first answers whether the timer is one of the first three. */
int timer_irq_on(void)
{
    uint32_t t = R[A0] & 0xFFFF, at = r32(IRQ) + 4;
    chip_w32(at, mem_r32_slow(at) | r32(IRQ_BITS + t * 4));
    R[V0] = t < 3;
    SPARE(COMPILED);
    return 1;
}
int timer_irq_off(void)
{
    uint32_t t = R[A0] & 0xFFFF, at = r32(IRQ) + 4;
    chip_w32(at, mem_r32_slow(at) & ~r32(IRQ_BITS + t * 4));
    R[V0] = 1;
    SPARE(COMPILED);
    return 1;
}

/* Stops timer a0 (its mode written 0); answers 1, or 0 for a timer of 3 or more (USA 80048E10). */
int timer_stopped(void)
{
    uint32_t t = R[A0] & 0xFFFF;
    if (t < 3) { chip_w16(r32(TIMERS) + t * 16, 0); R[V0] = 1; } else R[V0] = 0;
    SPARE(COMPILED);
    return 1;
}

/* Puts the library's two callbacks in their words (the handler at 800494B4 and the vertical blank's at 8004944C) and clears
 * the three words round them. Answers where they are (USA 80049420). */
int pad_callbacks_set(void)
{
    enum { AT = 0x8006D18C };
    w32(AT, 0x800494B4); w32(AT + 4, 0x8004944C); w32(AT - 4, 0); w32(AT + 8, 0);
    R[V0] = AT;
    SPARE(COMPILED);
    return 1;
}

/* The vertical blank's callback of the controller library: when the interrupt is on in the mask and has come (bit 0 of
 * both), calls the callback kept at 0x8006D1C4 if there is one, and answers 1; else 0 (USA 8004944C, falling into 80049454). */
uint32_t vblank_callback(uint32_t pc)
{
    uint32_t irq, f;
    switch (pc) {
    case 0:
        irq = r32(0x8005E214);
        frame_in(0x18, 0x10, 0);
        R[V0] = 0;
        if (!(mem_r32_slow(irq + 4) & 1)) goto out;
        if (!(mem_r32_slow(irq) & 1)) goto out;
        f = r32(0x8006D1C4);
        if (f) { CALL_AT(f, 0, 800494A0); }
        R[V0] = 1;
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Remembers a0 and the timer's value now (USA 8004B1C8). */
int timer_noted(void)
{
    uint32_t now = mem_r16_slow(0x1F801120);
    w32(0x8006D454, R[A0]);
    w32(0x8006D450, now);
    R[V0] = now;
    SPARE(COMPILED);
    return 1;
}

/* Four calls through the library's table of its own calls (at 0x8005F350): the entries at +0xC, +8 and +4 with nothing,
 * and +0x14 with 4 and a0 (USA 8004B49C, 8004B4CC, 8004B4FC, 8004B52C). */
#define TABLE_ENTRY(e) r32(r32(TABLE) + (e))
uint32_t table_call_c(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        CALL_AT(TABLE_ENTRY(0xC), 0, 8004B4BC);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
uint32_t table_call_8(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        CALL_AT(TABLE_ENTRY(8), 0, 8004B4EC);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
uint32_t table_call_4(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        CALL_AT(TABLE_ENTRY(4), 0, 8004B51C);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
uint32_t table_call_14(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A1] = R[A0]; R[A0] = 4;
        CALL_AT(TABLE_ENTRY(0x14), 2, 8004B550);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* And the ones at +0x14, +0x10 and +0x18, with whatever the caller gave (USA 8004B560, which falls into 8004B568; 8004B590;
 * 8004B5C0, which falls into 8004B5C8). Never seen running: the two after the handlers' own beginning (n_irq_handlers.c). */
uint32_t table_call_14_as_is(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        CALL_AT(TABLE_ENTRY(0x14), 4, 8004B580);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
uint32_t table_call_10(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        CALL_AT(TABLE_ENTRY(0x10), 4, 8004B5B0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
uint32_t table_call_18(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        CALL_AT(TABLE_ENTRY(0x18), 4, 8004B5E0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The interrupt mask as it is (USA 8004B600), and where timer a0 has got to, 0 for one of 3 or more (80048D74). */
int interrupt_mask_read(void) { R[V0] = mem_r16_slow(r32(MASK_AT)); SPARE(COMPILED); return 1; }
int timer_value_read(void)
{
    uint32_t t = R[A0] & 0xFFFF;
    R[V0] = t < 3 ? mem_r16_slow(r32(TIMERS) + t * 16) : 0;
    SPARE(COMPILED);
    return 1;
}

/* A half word of the library's, handed out (USA 8004B5F0). */
int graphics_flag_read(void) { R[V0] = mem_r16(0x8005E2CA); SPARE(COMPILED); return 1; }

/* The interrupt mask put to a0 (a half word); answers what it was (USA 8004B618). */
int interrupt_mask_swapped(void)
{
    uint32_t at = r32(MASK_AT);
    R[V0] = mem_r16_slow(at);
    chip_w16(at, R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* Clears a1 words from a0 (USA 8004BB80, 8004BCE8, 8004BF90: the same three times). */
static int words_cleared(void)
{
    uint32_t at = R[A0], n = R[A1];
    while (n--) { w32(at, 0); at += 4; }
    SPARE(COMPILED | NO_V0);
    return 1;
}
int words_cleared_a(void) { return words_cleared(); }
int words_cleared_b(void) { return words_cleared(); }
int words_cleared_c(void) { return words_cleared(); }

/* Counts one more pass of the library's handler, then asks each of the eight callbacks that is set (USA 8004BC44 and
 * 8004BC4C). */
uint32_t callbacks_called(uint32_t pc)
{
    uint32_t f;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        w32(CALL_COUNT, r32(CALL_COUNT) + 1);
        R[S1] = 0; R[S0] = CALLBACKS;
        for (;;) {
            f = r32(R[S0]);
            if (f) { R[V0] = f; CALL_AT(f, 0, 8004BC94); }
            R[S1]++;
            if ((int32_t)R[S1] >= 8) break;
            R[S0] += 4;
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Puts callback a1 in the slot a0 if it is not there (USA 8004BCBC). */
int callback_slot_set(void)
{
    uint32_t at = CALLBACKS + R[A0] * 4;
    if (r32(at) != R[A1]) w32(at, R[A1]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* A word of the library swapped for a0, answering the old (USA 8004BFBC), and read (USA 8004BFD4). */
int paused_swapped(void) { R[V0] = r32(PAUSED); w32(PAUSED, R[A0]); SPARE(COMPILED); return 1; }
int paused_read(void) { R[V0] = r32(PAUSED); SPARE(COMPILED); return 1; }
