/* The interrupt part of the console maker's library: the start-up that clears the interrupt registers and sets up the
 * handler's records, the handler that goes through the bits that are on and calls the function kept for each, the call that
 * puts a function in a bit's place (and tells the other libraries when it is one of the first, fifth, sixth or seventh), the
 * timer-1 and the DMA set-ups, and the DMA interrupt's own handler (USA 8004B634, 8004B710, 8004B8F8, 8004BBEC, 8004BD14,
 * 8004BD64 falling into 8004BD6C, 8004BEE8). The registers are reached by pointers the library keeps in words (the same
 * ones as n_irq_library.c). The interrupt status and the DMA registers cannot be read back as they are written: while checking,
 * natives.c compares what ours writes to them with what the original really writes (address, size, value, order), and
 * since nothing is written in ours, what is acknowledged is also taken out of what ours sees again (`acked`).
 * Names and meanings are guesses from what the functions touch. */
#include "parts.h"
#include "n_object.h"

enum {
    BASE = 0x8005E2C8,          /* the library's record: a half word that is 1 once started, +2 one while in the handler, +4 eleven functions, one for each bit, +0x30 the bits it uses */
    STAT_AT = 0x8005F354, MASK_AT = 0x8005F358, DPCR_AT = 0x8005F35C, TIMER1_MODE_AT = 0x8005F388, DICR_AT = 0x8005F38C,
    TABLE = 0x8005F350,
    CALLBACKS = 0x8005F364, PASSES = 0x8005F384, DMA_CALLBACKS = 0x8005F390, DMA_REGS = 0x8005F3B0,
    LATE = 0x8005F360,         /* how many times in a row the handler found a bit it could not clear */
    SAVED_MASK = 0x8005E2FA, SAVED_WORD = 0x8005E2FC, USED = 0x8005E2F8
};

#ifndef R64_SMALL
#define VIEW(x, acked) (native_check ? (x) & ~(acked) : (x))
#else
#define VIEW(x, acked) ((void)(acked), (x))
#endif

/* The bits of the status that are on, wanted by the library and not masked; while checking, not the ones ours has
 * acknowledged and not written. */
static uint32_t on_bits(uint32_t acked)
{
    uint32_t stat = VIEW(mem_r16_slow(r32(STAT_AT)), acked), mask = mem_r16_slow(r32(MASK_AT));
    return mask & (mem_r16(USED) & stat);
}

/* Starts the library, once: the mask off and the status cleared, the DMA control set, the record cleared (0x41A words), a
 * kernel call, the handler's own set-up if it answered, the table of eleven functions pointed at the record's end, the
 * timer-1 and DMA set-ups, and two kernel calls; answers the record, or 0 if it was started already (USA 8004B634). */
uint32_t interrupts_started(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = BASE;
        R[V0] = 0;
        if (mem_r16(BASE) != 0) goto out;
        chip_w16(r32(MASK_AT), 0);
        chip_w16(r32(STAT_AT), 0);
        chip_w32(r32(DPCR_AT), 0x33333333);
        R[A0] = R[S0]; R[A1] = 0x41A;
        CALL(8004BB80, 2, 8004B694);
        R[A0] = R[S0] + 0x38;
        CALL(8004BBAC, 1, 8004B69C);
        if (R[V0] != 0) {
            CALL(8004B710, 0, 8004B6AC);
        }
        R[S0] = 0x8005E304;
        R[A0] = R[S0] - 4;
        w32(R[S0], R[S0] + 0xFDC);
        CALL(8004BBDC, 1, 8004B6C4);
        R[V0] = 1;
        mem_w16(R[S0] - 0x3C, 1);
        CALL(8004BBEC, 0, 8004B6D0);
        w32(r32(TABLE) + 0x14, R[V0]);
        CALL(8004BD14, 0, 8004B6E0);
        R[A0] = r32(TABLE);
        w32(R[A0] + 4, R[V0]);
        CALL(80048BC0, 1, 8004B6F0);
        R[S0] -= 0x3C;
        CALL(80048C48, 0, 8004B6F8);
        R[V0] = R[S0];
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* The handler: while a bit that the library uses is on in the status and the mask, each of the eleven bits that is on has
 * its status bit cleared and its function called. When there is still one on after the last pass, the count of passes in a
 * row goes up, and past 0x800 a line is printed and the whole status cleared. Without having been started it prints a line
 * first (USA 8004B710). */
uint32_t interrupt_pass(uint32_t pc)
{
    uint32_t acked = 0, stat, mask;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 5);
        R[S1] = BASE;
        if (mem_r16(BASE) == 0) {
            R[A0] = 0x80010C74; R[A1] = mem_r16_slow(r32(STAT_AT));
            CALL(80048110, 2, 8004B764);
            CALL(8004BBBC, 0, 8004B76C);
        }
        mem_w16(BASE + 2, 1);
        R[S0] = on_bits(0);
        if (R[S0] != 0) {
            R[S3] = 1; R[S4] = BASE + 4;
            while (R[S0] != 0) {
                R[S1] = 0; R[S2] = R[S4];
                while ((int32_t)R[S1] < 0xB) {
                    if (R[S0] & 1) {
                        chip_w16(r32(STAT_AT), ~(R[S3] << R[S1]));
                        acked |= R[S3] << R[S1];
                        R[V0] = r32(R[S2]);
                        if (R[V0] != 0) {
                            CALL_AT(R[V0], 0, 8004B7F8);
                        }
                    }
                    R[S2] += 4; R[S0] >>= 1; R[S1]++;
                    if ((R[S0] & 0xFFFF) == 0) break;
                }
                R[S0] = on_bits(acked);
            }
        }
        stat = VIEW(mem_r16_slow(r32(STAT_AT)), acked); mask = mem_r16_slow(r32(MASK_AT));
        if ((mask & stat) == 0) w32(LATE, 0);
        else {
            R[V0] = r32(LATE);
            w32(LATE, R[V0] + 1);
            if ((int32_t)R[V0] >= 0x801) {
                R[A0] = 0x80010C90; R[A1] = VIEW(mem_r16_slow(r32(STAT_AT)), acked); R[A2] = mem_r16_slow(r32(MASK_AT));
                CALL(80048110, 3, 8004B8A0);
                w32(LATE, 0);
                chip_w16(r32(STAT_AT), 0);
            }
        }
        mem_w16(BASE + 2, 0);
        CALL(8004BBBC, 0, 8004B8D4);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x28, 0x10, 5);
    default:
        return leave_it(pc);
    }
}

/* Puts function a1 in the place of interrupt bit a0 (or takes the place away, for 0) and answers the one that was there.
 * With the mask off while it works, the bit is put in or out of the library's used bits; for bits 0, 4, 5 and 6 the
 * other libraries are told, with 1 for a function taken away (USA 8004B8F8). */
uint32_t interrupt_function_set(uint32_t pc)
{
    uint32_t bit;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 5);
        R[S1] = R[A0]; R[S2] = R[A1];
        R[A1] = BASE + 4;
        R[V0] = R[S1] << 2;
        R[A0] = R[V0] + R[A1];
        R[S4] = r32(R[A0]);
        if (R[S2] == R[S4] || mem_r16(BASE) == 0) { R[V0] = R[S4]; goto out; }
        R[V0] = r32(MASK_AT);
        R[V1] = mem_r16_slow(R[V0]);
        chip_w16(R[V0], 0);
        R[S3] = R[V1] & 0xFFFF;
        bit = 1u << R[S1];
        if (R[S2] != 0) {
            w32(R[A0], R[S2]);
            R[S3] |= bit;
            mem_w16(USED, mem_r16(USED) | bit);
        } else {
            w32(R[A0], 0);
            R[S3] &= ~bit;
            mem_w16(USED, mem_r16(USED) & ~bit);
        }
        if (R[S1] == 0) {
            R[S0] = R[S2] < 1;
            R[A0] = R[S0];
            CALL(8004B48C, 1, 8004B9C4);
            R[A0] = 3; R[A1] = R[S0];
            CALL(80049C38, 2, 8004B9D0);
        }
        if (R[S1] == 4) {
            R[A0] = 0; R[A1] = R[S2] < 1;
            CALL(80049C38, 2, 8004B9E8);
        }
        if (R[S1] == 5) {
            R[A0] = 1; R[A1] = R[S2] < 1;
            CALL(80049C38, 2, 8004BA00);
        }
        if (R[S1] == 6) {
            R[A0] = 2; R[A1] = R[S2] < 1;
            CALL(80049C38, 2, 8004BA14);
        }
        chip_w16(r32(MASK_AT), R[S3]);
        R[V0] = R[S4];
    out:
        SPARE(COMPILED);
        return frame_out(0x28, 0x10, 5);
    default:
        return leave_it(pc);
    }
}

/* Sets up the library's timer-1 mode word (0x107), clears its eight callbacks and the count of passes, hands the call
 * through the table at +8 the handler that runs them (8004BC44), and answers the function that sets one (8004BCBC) (USA 8004BBEC). */
uint32_t timer_handlers_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = CALLBACKS;
        chip_w32(r32(TIMER1_MODE_AT), 0x107);
        w32(PASSES, 0);
        R[A1] = 8;
        CALL(8004BCE8, 2, 8004BC1C);
        R[A1] = 0x8004BC44; R[A0] = 0;
        CALL(8004B4CC, 2, 8004BC2C);
        R[V0] = 0x8004BCBC;
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The same for the DMA: its seven callbacks cleared, its control register written 0, the DMA handler (8004BD64) handed to
 * the call at +8 for 3, and the function that sets one answered (8004BEE8) (USA 8004BD14). */
uint32_t dma_handlers_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = DMA_CALLBACKS; R[A1] = 8;
        CALL(8004BF90, 2, 8004BD2C);
        R[A0] = 3;
        R[V0] = r32(DICR_AT);
        R[A1] = 0x8004BD64;
        chip_w32(R[V0], 0);
        CALL(8004B4CC, 2, 8004BD4C);
        R[V0] = 0x8004BEE8;
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The DMA interrupt: for each of the seven channels whose flag is on in the control register, the flag is cleared and the
 * function kept for the channel called; when the flags are all off, a line is printed if the master flag is on alone or
 * bit 15 is, and then the seven channels' first words of registers (USA 8004BD64 falling into 8004BD6C). */
uint32_t dma_interrupt(uint32_t pc)
{
    uint32_t acked = 0, dicr;
    switch (pc) {
    case 0:
        R[V0] = r32(DICR_AT);
        frame_in(0x30, 0x10, 6);
        R[S1] = (mem_r32_slow(R[V0]) >> 24) & 0x7F;
        if (R[S1] != 0) {
            R[S4] = 1; R[S3] = 0x00FFFFFF; R[S5] = DMA_CALLBACKS;
            while (R[S1] != 0) {
                R[S0] = 0; R[S2] = R[S5];
                while ((int32_t)R[S0] < 7) {
                    if (R[S1] & 1) {
                        R[A0] = r32(DICR_AT);
                        R[V0] = R[S4] << (R[S0] + 0x18);
                        R[V1] = mem_r32_slow(R[A0]);
                        R[V0] |= R[S3];
                        R[V1] &= R[V0];
                        chip_w32(R[A0], R[V1]);
                        acked |= 1u << R[S0];
                        R[V0] = r32(R[S2]);
                        if (R[V0] != 0) {
                            CALL_AT(R[V0], 0, 8004BE0C);
                        }
                    }
                    R[S2] += 4; R[S1] >>= 1; R[S0]++;
                    if (R[S1] == 0) break;
                }
                R[S1] = VIEW((mem_r32_slow(r32(DICR_AT)) >> 24) & 0x7F, acked);
            }
        }
        R[A1] = r32(DICR_AT);
        dicr = mem_r32_slow(R[A1]);
        dicr = VIEW(dicr, acked << 24);
        if ((dicr & 0xFF000000u) == 0x80000000u || (dicr & 0x8000)) {
            R[A0] = 0x80010CAC; R[A1] = dicr; R[S0] = 0;
            CALL(80048110, 2, 8004BE8C);
            for (;;) {
                R[A0] = 0x80010CC8; R[A1] = R[S0];
                R[V0] = r32(DMA_REGS);
                R[V1] = (R[S0] << 4) + R[V0];
                R[A2] = r32(R[V1]);
                R[S0]++;
                CALL(80048110, 3, 8004BEB4);
                if ((int32_t)R[S0] >= 7) break;
            }
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x30, 0x10, 6);
    default:
        return leave_it(pc);
    }
}

/* Puts function a1 in the place of DMA channel a0 (or takes it away, for 0): the channel's interrupt is then enabled or
 * disabled in the control register, with the master enable on. Answers the old function (USA 8004BEE8). */
int dma_function_set(void)
{
    uint32_t channel = R[A0], handler = R[A1], at = DMA_CALLBACKS + channel * 4, old = r32(at), dicr_at;
    if (handler != old) {
        dicr_at = r32(DICR_AT);
        w32(at, handler);
        if (handler != 0)
            chip_w32(dicr_at, (mem_r32_slow(dicr_at) & 0x00FFFFFF) | (1u << (channel + 16)) | 0x00800000);
        else
            chip_w32(dicr_at, ((mem_r32_slow(dicr_at) & 0x00FFFFFF) | 0x00800000) & ~(1u << (channel + 16)));
    }
    R[V0] = old;
    SPARE(COMPILED);
    return 1;
}

/* The library stopped: what the mask and the DMA control were is kept, no interrupt is let in, no channel left on, and the
 * kernel goes its own way when one comes. Answers the record, or 0 if it was not started (USA 8004BA4C). And
 * started again as it was; 0 if it was not stopped (8004BAF8). No session has run them: they are in the table of the
 * library's calls, and nothing asks for those two. */
uint32_t interrupts_stopped(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = BASE;
        R[V0] = 0;
        if (mem_r16(BASE) == 0) goto out;
        CALL(80048C38, 0, 8004BA78);
        mem_w16(SAVED_MASK, mem_r16_slow(r32(MASK_AT)));
        w32(SAVED_WORD, mem_r32_slow(r32(DPCR_AT)));
        chip_w16(r32(MASK_AT), 0);
        chip_w16(r32(STAT_AT), 0); /* the original writes the mask read back, which is 0 */
        chip_w32(r32(DPCR_AT), mem_r32_slow(r32(DPCR_AT)) & 0x77777777);
        DEAD(NO_V0);
        CALL(8004BBCC, 0, 8004BADC);
        mem_w16(BASE, 0);
        R[V0] = R[S0];
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}
uint32_t interrupts_started_again(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = BASE;
        R[V0] = 0;
        if (mem_r16(BASE) != 0) goto out;
        R[A0] = BASE + 0x38;
        CALL(8004BBDC, 1, 8004BB24);
        mem_w16(BASE, 1);
        chip_w16(r32(MASK_AT), mem_r16(SAVED_MASK));
        chip_w32(r32(DPCR_AT), r32(SAVED_WORD));
        DEAD(NO_V0);
        CALL(80048C48, 0, 8004BB60);
        R[V0] = R[S0];
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}
