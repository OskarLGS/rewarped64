/* The sound library's calls that set the chip up: its transfer list, a register by number, the reverb, the voices'
 * volumes and flags, and what a voice is doing now (USA 8004F9B4, 50320, 50364, 5049C, 504C4, 504EC, 50554, 50784, 50834,
 * 508C4, 50DA4, 51274, 512A4, 50238, 502BC, 518D4, 51934, 51994, 51A74, 52844, 52C34, 52DD4). Not here: the ones that
 * wait for the chip or its transfers to finish (8004FA14, 8004FC94, 8004FE5C, 8004FFB8, 80051564's loop, 800519C4) and
 * the ones that talk to the kernel's events.
 *
 * The library keeps the chip's registers' address in a word (0x8005FEBC), and every register write goes the long way
 * (chip_w16), as in n_sound_voices.c. A chip address is a byte address of the sound memory shifted down by 3. Names and
 * meanings are guesses from what the functions touch. */
#include "parts.h"
#include "n_object.h"

int spu_pitch(void); /* n_spu_pitch.c */

enum {
    CHIP = 0x8005FEBC,        /* the chip's registers */
    DMA_CONTROL = 0x8005FED0, /* where the transfer's control word is */
    TRANSFER_AT = 0x8005FED4, /* a half: where the next transfer goes, in chip units */
    WRITE_MODE = 0x8005FED8,  /* 0: the library's own way, else the long one */
    SHIFT = 0x8005FEE4, UNIT = 0x8005FEE8, UNIT_MASK = 0x8005FEEC, ALIGNED = 0x8005FEE0,
    LIST_LEFT = 0x8005FF1C, LIST_USED = 0x8005FF20, LIST = 0x8005FF24,
    REVERB_ON = 0x8005FF40, REVERB_DONE = 0x8005FF44, REVERB_AT = 0x8005FF48, REVERB_MODE = 0x8005FF50,
    REVERB_SIZE = 0x8005FF58, REVERB_DEPTH = 0x8005FF5C,
    ASIDE = 0x8005FF98, MARKS = 0x8005FF64, SHADOW = 0x8006D5A8, VOICE_NOTES = 0x8005FF68,
    AREAS = 0x800603AC, PRESETS = 0x800603DC, /* where each reverb mode's work area is; its 0x44 bytes of registers */
    CONTROL = 0x1AA
};

static uint32_t chip(void) { return r32(CHIP); }
static uint32_t h16(uint32_t a) { return mem_r16(a); }

/* A chip address that is in use by something in the list at 0x8005FF24 (entries of two words: the start with flags in the
 * top bits, and the length). 1 when a0 (a byte address) is at or before an entry's start, or inside one; 0 at the
 * end mark or when there is no list (USA 80050834). */
static uint32_t in_use(uint32_t a)
{
    uint32_t p = r32(LIST), start, w;
    a <<= r32(SHIFT) & 31;
    if (!p) return 0;
    for (;; p += 8) {
        w = r32(p);
        if (w & 0x80000000u) continue;
        if (w & 0x40000000u) return 0;
        start = w & 0x0FFFFFFFu;
        if (!(start < a)) return 1;
        if (a < start + r32(p + 4)) return 1;
    }
}
int spu_range_in_use(void)
{
    R[V0] = in_use(R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* Starts a list of a0 entries at a1 (the first is made a mark with the flags 0x40001010, its length the whole of the
 * memory but the first 0x1010 bytes); answers a0, or 0 when there are none (USA 8004F9B4). */
int list_started(void)
{
    uint32_t n = R[A0], at = R[A1];
    if ((int32_t)n <= 0) { R[V0] = 0; SPARE(COMPILED); return 1; }
    w32(at, 0x40001010u);
    w32(LIST, at);
    w32(LIST_USED, 0);
    w32(LIST_LEFT, n);
    w32(at + 4, (0x10000u << (r32(SHIFT) & 31)) - 0x1010u);
    R[V0] = n;
    SPARE(COMPILED);
    return 1;
}

/* Writes register number a0 of the chip: a1 as it is, or (a2 not 0) shifted down by the library's shift. Answers the
 * register's address (USA 80050320). */
int chip_register_set(void)
{
    uint32_t at = chip() + R[A0] * 2;
    chip_w16(at, R[A2] ? R[A1] >> (r32(SHIFT) & 31) : R[A1]);
    R[V0] = at;
    SPARE(COMPILED);
    return 1;
}

/* A byte address a1 of the chip's memory, rounded up to the unit when the library asks for it, in chip units. a0 says
 * what to do with it: -2 answer the rounded byte address, -1 answer the units, any other: write the units to that register
 * and answer the byte address. A unit of 0 is left to the game (USA 80050364). */
int chip_address(void)
{
    uint32_t which = R[A0], at = R[A1], unit, units;
    if (r32(ALIGNED)) {
        unit = r32(UNIT);
        if (!unit) return 0;
        if (at % unit) at = (at + unit) & ~r32(UNIT_MASK);
    }
    units = at >> (r32(SHIFT) & 31);
    R[V0] = at;
    if (which == 0xFFFFFFFEu) { /* as it is */ }
    else if (which == 0xFFFFFFFFu) R[V0] = units & 0xFFFF;
    else chip_w16(chip() + which * 2, units);
    SPARE(COMPILED);
    return 1;
}

/* The control word of the transfer: its bits 24 to 27 cleared and 0x20000000 set (USA 8005049C), or 0x22000000 (USA
 * 800504C4). It is a register of the machine: the long way. */
static void control_word(uint32_t bits)
{
    uint32_t at = r32(DMA_CONTROL);
    R[V0] = (mem_r32_slow(at) & 0xF0FFFFFFu) | bits;
    mem_w32_slow(at, R[V0]);
}
int dma_control_started(void) { control_word(0x20000000u); SPARE(COMPILED); return 1; }
int dma_control_started_linked(void) { control_word(0x22000000u); SPARE(COMPILED); return 1; }

/* A short wait of sixty turns of a loop that does nothing (USA 800504EC): it takes no time here. */
int short_delay(void)
{
    R[V0] = 0;
    SPARE(COMPILED);
    return 1;
}

/* Reverb on (1) or off (0) (the bit 7 of the control register): on when the library has already settled its work area
 * or when it is clear of everything in use. Answers what is now set (USA 80050554). */
int reverb_switched(void)
{
    uint32_t on = R[A0], at = chip() + CONTROL, v;
    if (on == 0) {
        v = chip_r16(at);
        w32(REVERB_ON, 0);
        chip_w16(at, v & 0xFF7Fu);
    } else if (on == 1) {
        v = chip_r16(at);
        if (r32(REVERB_DONE) == 1 || !in_use(r32(REVERB_AT))) {
            w32(REVERB_ON, on);
            chip_w16(at, v | 0x80u);
        } else {
            w32(REVERB_ON, 0);
            chip_w16(at, v & 0xFF7Fu);
        }
    }
    R[V0] = r32(REVERB_ON);
    SPARE(COMPILED);
    return 1;
}

/* Gives the reverb's registers (0x1C0 to 0x1FE, a half each) what the record at a0 says: its first word tells which, a
 * bit each (0: all), the halves are from +4 (USA 80050DA4). */
static void reverb_registers(uint32_t rec)
{
    uint32_t mask = r32(rec), k;
    for (k = 0; k < 32; k++)
        if (mask == 0 || (mask >> k & 1)) chip_w16(chip() + 0x1C0 + k * 2, h16(rec + 4 + k * 2));
}
int reverb_registers_set(void)
{
    reverb_registers(R[A0]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Sets the reverb up from the record at a0: the mode (a number from 0 to 9, +0x100 to clear the work area), the volumes
 * and the depth and delay, whichever the record's first word says (0: all). A mode that is not 0 to 9 or whose work area
 * is in use is refused with -1. While the mode changes the reverb is switched off, the volumes zeroed, and afterwards
 * the work area's address written and the reverb switched on again (USA 800508C4; the library's 80051564 clears the
 * area). The record on the stack at +0x10 is the mode's preset of 0x44 bytes (0x800603DC + mode * 0x44), changed. */
uint32_t reverb_set_up(uint32_t pc)
{
    uint32_t sp, rec, mask, i, depth, t, u;
    switch (pc) {
    case 0:
        frame_in(0x88, 0x60, 9);
        sp = R[SP];
        rec = R[S2] = R[A0];
        R[S7] = 0; R[S4] = 0; R[S6] = 0;
        w32(sp + 0x58, 0);
        mask = R[S3] = r32(rec);
        R[S8] = 0;
        R[S5] = mask == 0;
        w32(sp + 0x10, 0);
        if (R[S5] || (mask & 1)) {
            R[S0] = r32(rec + 4);
            if (R[S0] & 0x100) { R[S0] &= ~0x100u; w32(sp + 0x58, 1); }
            if (R[S0] >= 10) { R[V0] = 0xFFFFFFFFu; goto out; }
            R[S1] = AREAS;
            R[S4] = 1;
            if (in_use(r32(AREAS + R[S0] * 4))) { R[V0] = 0xFFFFFFFFu; goto out; }
            w32(REVERB_MODE, R[S0]);
            w32(REVERB_AT, r32(AREAS + R[S0] * 4));
            for (i = 0; i < 0x44; i++) mem_w8(sp + 0x10 + i, mem_r8(PRESETS + R[S0] * 0x44 + i));
            if (R[S0] == 7) { w32(REVERB_DEPTH, 0x7F); w32(REVERB_SIZE, 0x7F); }
            else if (R[S0] == 8) { w32(REVERB_DEPTH, 0); w32(REVERB_SIZE, 0x7F); }
            else { w32(REVERB_DEPTH, 0); w32(REVERB_SIZE, 0); }
        }
        if ((R[S5] || (mask & 8)) && (int32_t)r32(REVERB_MODE) >= 7 && (int32_t)r32(REVERB_MODE) < 9) {
            R[S6] = 1;
            if (!R[S4]) {
                for (i = 0; i < 0x44; i++) mem_w8(sp + 0x10 + i, mem_r8(PRESETS + r32(REVERB_MODE) * 0x44 + i));
                w32(sp + 0x10, 0x0C011C00u);
            }
            depth = r32(rec + 0xC);
            w32(REVERB_SIZE, depth);
            t = (uint32_t)((int32_t)(depth << 13) / 127);
            u = (uint32_t)((int32_t)(depth << 12) / 127);
            mem_w16(sp + 0x28, t - h16(sp + 0x14));
            mem_w16(sp + 0x2A, u - h16(sp + 0x16));
            mem_w16(sp + 0x34, h16(sp + 0x36) + u);
            mem_w16(sp + 0x2C, h16(sp + 0x2E) + u);
            mem_w16(sp + 0x4A, h16(sp + 0x4E) + u);
            mem_w16(sp + 0x48, h16(sp + 0x4C) + u);
        }
        if ((R[S5] || (mask & 0x10)) && (int32_t)r32(REVERB_MODE) >= 7 && (int32_t)r32(REVERB_MODE) < 9) {
            R[S8] = 1;
            if (!R[S4]) {
                if (!R[S6]) {
                    for (i = 0; i < 0x44; i++) mem_w8(sp + 0x10 + i, mem_r8(PRESETS + r32(REVERB_MODE) * 0x44 + i));
                    w32(sp + 0x10, 0x80);
                } else w32(sp + 0x10, r32(sp + 0x10) | 0x80);
            }
            t = r32(rec + 0x10);
            w32(REVERB_DEPTH, t);
            mem_w16(sp + 0x22, (uint32_t)((int32_t)(t * 33024u) / 127));
        }
        if (R[S4]) {
            uint32_t v = chip_r16(chip() + CONTROL);
            R[S7] = v >> 7 & 1;
            if (R[S7]) chip_w16(chip() + CONTROL, v & 0xFF7Fu);
            chip_w16(chip() + 0x184, 0);
            chip_w16(chip() + 0x186, 0);
            mem_w16(0x8005FF54u, 0);
            mem_w16(0x8005FF56u, 0);
        } else {
            if (R[S5] || (mask & 2)) { chip_w16(chip() + 0x184, h16(rec + 8)); mem_w16(0x8005FF54u, h16(rec + 8)); }
            if (R[S5] || (mask & 4)) { chip_w16(chip() + 0x186, h16(rec + 0xA)); mem_w16(0x8005FF56u, h16(rec + 0xA)); }
        }
        if (R[S4] || R[S6] || R[S8]) reverb_registers(sp + 0x10);
        if (r32(sp + 0x58)) {
            R[A0] = r32(REVERB_MODE);
            DEAD(NO_V0);
            CALL(80051564, 1, 80050D28);
        }
        if (R[S4]) {
            chip_w16(chip() + 0xD1 * 2, r32(REVERB_AT));
            if (R[S7]) chip_w16(chip() + CONTROL, chip_r16(chip() + CONTROL) | 0x80u);
        }
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x88, 0x60, 9);
    default:
        return leave_it(pc);
    }
}

/* The chip's flag registers, a pair of them (a2 the low half, a3 the high byte, as register numbers) taken together as
 * a number of 24 bits: a0 says to clear (0) or set (1) the bits of a1, or to put them (8); anything else only reads.
 * While the library puts what it writes aside (the word at 0x8005FF98) the pair is a copy in memory and the
 * register's bit in the word at 0x8005FF64 is set. Answers the 24 bits as they are now (USA 800512A4); the first
 * is the same for the pair 0xCC, 0xCD (USA 80051274). */
static uint32_t flags_update(uint32_t op, uint32_t bits, uint32_t lo, uint32_t hi)
{
    uint32_t aside = r32(ASIDE) & 1, base = aside ? SHADOW : chip(), all, high = bits >> 16 & 0xFF, mark;
#define RD(i) (aside ? h16(base + (i) * 2) : chip_r16(base + (i) * 2))
#define WR(i, v) (aside ? mem_w16(base + (i) * 2, (v)) : chip_w16(base + (i) * 2, (v)))
    all = RD(lo) | (RD(hi) & 0xFF) << 16;
    mark = 1u << (((int32_t)(lo - 0xC6) >> 1) & 31);
    if (op == 1) {
        WR(lo, RD(lo) | bits); WR(hi, RD(hi) | high);
        if (aside) w32(MARKS, r32(MARKS) | mark);
        all |= bits & 0xFFFFFF;
    } else if (op == 0) {
        WR(lo, RD(lo) & ~bits); WR(hi, RD(hi) & ~high);
        if (aside) w32(MARKS, r32(MARKS) | mark);
        all &= ~(bits & 0xFFFFFF);
    } else if (op == 8) {
        WR(lo, bits); WR(hi, high);
        if (aside) w32(MARKS, r32(MARKS) | mark);
        all = bits & 0xFFFFFF;
    }
    return all & 0xFFFFFF;
}
int chip_flags_changed(void)
{
    R[V0] = flags_update(R[A0], R[A1], R[A2], R[A3]);
    SPARE(COMPILED);
    return 1;
}
int voice_flags_changed(void)
{
    R[V0] = flags_update(R[A0], R[A1], 0xCC, 0xCD);
    SPARE(COMPILED);
    return 1;
}

/* One of the library's calls through the kernel's events with a0 = 4 and the same a0 as second (USA 80050784). */
uint32_t event_asked(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A1] = R[A0]; R[A0] = 4;
        DEAD(NO_V0);
        CALL(8004B4FC, 2, 80050798);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The library's ways of sending a block of a1 bytes to the chip's memory at a0 (USA 80050238, 800502BC): through the
 * transfer calls of 8004FFB8, in three steps: where to (the half at 0x8005FED4), the mode, then the block. */
uint32_t block_sent(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A0]; R[S0] = R[A1];
        if (r32(WRITE_MODE) == 0) {
            R[A0] = 2; R[A1] = h16(TRANSFER_AT) << (r32(SHIFT) & 31);
            DEAD(NO_V0);
            CALL(8004FFB8, 4, 80050278);
            R[A0] = 1;
            DEAD(NO_V0);
            CALL(8004FFB8, 4, 80050280);
            R[A0] = 3; R[A1] = R[S1]; R[A2] = R[S0];
            DEAD(NO_V0);
            CALL(8004FFB8, 4, 80050290);
        } else {
            R[A0] = R[S1]; R[A1] = R[S0];
            DEAD(NO_V0);
            CALL(8004FC94, 2, 800502A4);
        }
        R[V0] = R[S0];
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

uint32_t block_sent_plain(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A0]; R[S0] = R[A1];
        R[A0] = 2; R[A1] = h16(TRANSFER_AT) << (r32(SHIFT) & 31);
        DEAD(NO_V0);
        CALL(8004FFB8, 4, 800502F0);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(8004FFB8, 4, 800502F8);
        R[A0] = 3; R[A1] = R[S1]; R[A2] = R[S0];
        DEAD(NO_V0);
        CALL(8004FFB8, 4, 80050308);
        R[V0] = R[S0];
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Sends at most 0x7EFF0 bytes (USA 800518D4); answers how many were meant. */
uint32_t block_sent_limited(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A1];
        if (0x7EFF0u < R[S0]) R[S0] = 0x7EFF0u;
        R[A1] = R[S0];
        DEAD(NO_V0);
        CALL(80050238, 2, 80051904);
        if (r32(0x8005FEF4u) == 0) w32(0x8005FEF0u, 0);
        R[V0] = R[S0];
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Where the next transfer goes, a0 a byte address from 0x1010 up to just under 0x80000: kept as a half, and answered
 * as a byte address again; 0 for one outside (USA 80051934). */
uint32_t transfer_place_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A1] = R[A0];
        if (0x7EFE8u < R[A1] - 0x1010u) { R[V0] = 0; goto out; }
        R[A0] = 0xFFFFFFFFu;
        DEAD(NO_V0);
        CALL(80050364, 2, 8005195C);
        mem_w16(TRANSFER_AT, R[V0]);
        R[V0] = h16(TRANSFER_AT) << (r32(SHIFT) & 31);
    out:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Chooses the library's way of writing (0x8005FED8): 1 only for a0 = 1; a0 kept in 0x8005FF3C (USA 80051994). */
int write_mode_set(void)
{
    uint32_t a = R[A0];
    R[V0] = a == 1;
    w32(0x8005FF3Cu, a);
    w32(WRITE_MODE, R[V0]);
    SPARE(COMPILED);
    return 1;
}

/* A volume as the chip keeps it from the record's number (a 7-bit value, with one of seven ways to slide it in the top
 * bits when the mode asks, from 1 to 7) (see chip_attributes). */
static uint32_t volume_word(int by_mode, uint32_t mode_at, uint32_t raw_at)
{
    int32_t mode = by_mode ? (int16_t)h16(mode_at) : 0, v;
    uint32_t how = 0, value;
    if ((uint32_t)mode - 1u < 7u) how = 0x8000u + ((uint32_t)mode - 1u) * 0x1000u;
    if (how) {
        v = (int16_t)h16(raw_at);
        value = v >= 0x80 ? 0x7Fu : v < 0 ? 0u : h16(raw_at);
    } else value = h16(raw_at);
    return (value & 0x7FFFu) | how;
}

/* Gives the chip what the record at a0 says of the main volumes (+4 and +6, +8 and +0xA the way to slide), the sweep
 * speeds (0x10, 0x12, 0x1C, 0x1E) and four switches (words at +0x14, +0x18, +0x20, +0x24: bits 4, 1, 8, 2 of the control
 * register). The record's first word tells which, a bit each (0: all): 1 and 2 the volumes, 4 and 8 whether their
 * sliding is looked at, 0x40 0x80 0x400 0x800 the speeds, 0x100 0x200 0x1000 0x2000 the switches (USA 80051A74). */
int chip_attributes(void)
{
    uint32_t rec = R[A0], mask = r32(rec), all = mask == 0, base = chip(), ctl;
    int changed = 0;
    static const struct { uint16_t bit, field, set; } SWITCHES[4] = { { 0x100, 0x14, 4 }, { 0x200, 0x18, 1 }, { 0x1000, 0x20, 8 }, { 0x2000, 0x24, 2 } };
    int i;
    if (all || (mask & 1)) chip_w16(base + 0x180, volume_word(all || (mask & 4), rec + 8, rec + 4));
    if (all || (mask & 2)) chip_w16(base + 0x182, volume_word(all || (mask & 8), rec + 0xA, rec + 6));
    if (all || (mask & 0x40)) chip_w16(base + 0x1B0, h16(rec + 0x10));
    if (all || (mask & 0x80)) chip_w16(base + 0x1B2, h16(rec + 0x12));
    if (all || (mask & 0x400)) chip_w16(base + 0x1B4, h16(rec + 0x1C));
    if (all || (mask & 0x800)) chip_w16(base + 0x1B6, h16(rec + 0x1E));
    ctl = chip_r16(base + CONTROL);
    for (i = 0; i < 4; i++)
        if (all || (mask & SWITCHES[i].bit)) {
            ctl = r32(rec + SWITCHES[i].field) ? ctl | SWITCHES[i].set : ctl & ~(uint32_t)SWITCHES[i].set;
            changed = 1;
        }
    if (changed) chip_w16(base + CONTROL, ctl);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* A volume register as the chip gives it back: bit 15 set means a way of sliding (the top four bits, 8 to 0xE are 1 to
 * 7, 0xF is 7 too) and the low 12 bits the value; bit 15 clear is a plain number of 15 bits, which becomes a signed
 * half when above 0x3FFF. */
static void volume_split(uint32_t raw, uint32_t *mode, uint32_t *value)
{
    uint32_t m;
    if (raw & 0x8000u) {
        m = (raw >> 12 & 7) + 1;
        *mode = m > 7 ? 7 : m;
        *value = raw & 0xFFF;
    } else {
        *mode = 0;
        *value = raw & 0xFFFF;
    }
}

/* What the first voice of the record's set (the lowest of the first 24 bits of its first word) is doing, read from the
 * chip into the record: its two volumes (+8 and +0xA, ways at +0xC and +0xE), where its volumes now are (+0x10, +0x12),
 * the pitch (+0x14) and the note the library works out from it (+0x16, 0 when below 0), the note it was given (+0x18),
 * the start of its sound and its loop (+0x1C, +0x20: shifted up by the library's shift), and its envelope taken
 * apart (+0x1A, +0x24 to +0x3C) (USA 80052844). */
int voice_read(void)
{
    uint32_t rec = R[A0], word = r32(rec), v, sh, raw_l, raw_r, ml, mr, vl, vr, base, g, a1, a0, x;
    for (v = 0; v < 24; v++) if (word >> v & 1) break;
    if (v == 24) { SPARE(COMPILED | NO_V0); return 1; }
    base = chip();
    g = base + v * 16;
    raw_l = chip_r16(g); raw_r = chip_r16(g + 2);
    volume_split(raw_l, &ml, &vl);
    volume_split(raw_r, &mr, &vr);
    mem_w16(rec + 8, vl < 0x4000u ? vl : vl - 0x8000u);
    mem_w16(rec + 0xA, vr < 0x4000u ? vr : vr - 0x8000u);
    mem_w16(rec + 0xE, mr);
    mem_w16(rec + 0xC, ml);
    mem_w16(rec + 0x10, chip_r16(base + 0x200 + v * 4));
    mem_w16(rec + 0x12, chip_r16(base + 0x202 + v * 4));
    mem_w16(rec + 0x14, chip_r16(g + 4));
    x = h16(VOICE_NOTES + v * 2);
    R[A0] = x >> 8; R[A1] = x & 0xFF; R[A2] = h16(rec + 0x14);
    spu_pitch();
    mem_w16(rec + 0x16, (int32_t)R[V0] < 0 ? 0 : R[V0]);
    mem_w16(rec + 0x18, h16(VOICE_NOTES + v * 2));
    sh = r32(SHIFT) & 31;
    mem_w16(rec + 0x1A, chip_r16(g + 0xC));
    w32(rec + 0x1C, chip_r16(g + 6) << sh);
    w32(rec + 0x20, chip_r16(g + 0xE) << sh);
    a1 = chip_r16(g + 8); a0 = chip_r16(g + 0xA);
    w32(rec + 0x24, a1 & 0x8000 ? 5 : 1);
    x = a0 & 0xE000;
    w32(rec + 0x28, x == 0xC000 ? 7 : x == 0x8000 ? 5 : x == 0x4000 ? 3 : 1);
    w32(rec + 0x2C, a0 & 0x20 ? 7 : 3);
    mem_w16(rec + 0x30, a1 >> 8 & 0x3F);
    mem_w16(rec + 0x32, (a1 & 0xF0) >> 4);
    mem_w16(rec + 0x34, a0 >> 6 & 0x7F);
    mem_w16(rec + 0x36, a0 & 0x1F);
    mem_w16(rec + 0x38, a1 & 0xF);
    mem_w16(rec + 0x3A, a1);
    mem_w16(rec + 0x3C, a0);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Clears what the library keeps of every sound of the module a0 (the records' size is 0xB0 each, as many as the half at
 * 0x8006E072 says, from the address in the table at 0x8006D7F0 + 4 * module), after asking the game's 80059C54 and
 * 8005A284 to let it go (USA 80052C34); the same with a0 a half (USA 80052DD4). */
uint32_t module_sounds_cleared(uint32_t pc)
{
    uint32_t i, at, rec, count;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x18, 1);
        R[A0] = R[S0] = (uint32_t)(int32_t)(int16_t)R[A0];
        R[A1] = 0; R[A2] = 0; R[A3] = 1;
        DEAD(NO_V0);
        CALL(80059C54, 4, 80052C5C);
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(8005A284, 1, 80052C64);
        w32(0x8006D7E8u, r32(0x8006D7E8u) & ~(1u << (R[S0] & 31)));
        count = (uint32_t)(int32_t)(int16_t)h16(0x8006E072u);
        at = 0x8006D7F0u + R[S0] * 4;
        for (i = 0; (int32_t)i < (int32_t)count; i++) {
            rec = r32(at) + i * 0xB0;
            w32(rec + 0x98, 0);
            mem_w8(r32(at) + i * 0xB0 + 0x22, 0xFF);
            mem_w8(r32(at) + i * 0xB0 + 0x23, 0);
            mem_w16(r32(at) + i * 0xB0 + 0x48, 0);
            mem_w16(r32(at) + i * 0xB0 + 0x4A, 0);
            w32(r32(at) + i * 0xB0 + 0x9C, 0);
            w32(r32(at) + i * 0xB0 + 0xA0, 0);
            mem_w16(r32(at) + i * 0xB0 + 0x4C, 0);
            w32(r32(at) + i * 0xB0 + 0xAC, 0);
            w32(r32(at) + i * 0xB0 + 0xA8, 0);
            w32(r32(at) + i * 0xB0 + 0xA4, 0);
            mem_w16(r32(at) + i * 0xB0 + 0x4E, 0);
            mem_w16(r32(at) + i * 0xB0 + 0x58, 0x7F);
            mem_w16(r32(at) + i * 0xB0 + 0x5A, 0x7F);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x18, 1);
    default:
        return leave_it(pc);
    }
}

uint32_t module_sounds_cleared_signed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = (uint32_t)(int32_t)(int16_t)R[A0];
        DEAD(NO_V0);
        CALL(80052C34, 1, 80052DE8);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
