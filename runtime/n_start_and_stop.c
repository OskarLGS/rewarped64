/* Starting and stopping the game's systems, and a small ring of words they use (USA 800156E0, 80016048, 80016544,
 * 800165F8, 8001660C). They call the game's own libraries, so most are written in parts (parts.h). Names and meanings
 * are guesses from what the functions touch. */
#include "parts.h"
#include "n_object.h"

/* Makes a ring of words ready again (a0 the record: its word at +0x2094 is copied to +0x2098, +0x2090 and +0x209C are
 * cleared) (USA 800165F8). */
static uint32_t ring_reset(uint32_t ring)
{
    uint32_t v = r32(ring + 0x2094u);
    w32(ring + 0x2090u, 0);
    w32(ring + 0x209Cu, 0);
    w32(ring + 0x2098u, v);
    return v;
}

int ring_cleared(void)
{
    R[V0] = ring_reset(R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* The same after the record's own words at +4 and +8 are made to agree (+8 gets +4, +0xC is cleared) (USA 8001660C). */
int ring_cleared_with_head(void)
{
    uint32_t a = R[A0];
    w32(a + 8u, r32(a + 4u));
    w32(a + 0xCu, 0);
    R[V0] = ring_reset(a);
    SPARE(COMPILED);
    return 1;
}

/* The controllers' records at 0x80065BC8 (0x50 bytes each, the first word the number of pads): their counters cleared and
 * the first one handed to the game's controller library (8004A748 with the record's +4 and +0x54, then 80048E68); each
 * record then gets its two bytes cleared and a 1 at +0x4C. Also clears six words of the game's variables
 * (USA 800156E0, a0 the number of pads). */
uint32_t pads_start(uint32_t pc)
{
    enum { PADS = 0x80065BC8u, GAME_VARS = 0x80068E98u };
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S3] = R[A0];
        R[S1] = 0;
        w32(GAME_VARS + 0x164u, 0); w32(GAME_VARS + 0x18Cu, 0);
        w32(GAME_VARS + 0x1F0u, 0); w32(GAME_VARS + 0x1F4u, 0);
        w32(GAME_VARS + 0x224u, 0); w32(GAME_VARS + 0x220u, 0);
        w32(PADS, R[S3]);
        if ((int32_t)R[S3] <= 0) goto out;
        R[S0] = R[S2] = PADS;
        for (;;) {
            w32(R[S0] + 0x38u, 0); w32(R[S0] + 0x30u, 0); w32(R[S0] + 0x2Cu, 0); w32(R[S0] + 0x28u, 0);
            if (R[S1] == 0) {
                R[A0] = R[S2] + 4u; R[A1] = R[S2] + 0x54u;
                DEAD(NO_V0);
                CALL(8004A748, 2, 80015754);
                DEAD(NO_V0);
                CALL(80048E68, 0, 8001575C);
            }
            mem_w8(R[S0] + 0x50u, 0); mem_w8(R[S0] + 0x51u, 0); w32(R[S0] + 0x4Cu, 1);
            R[S1]++;
            R[S0] += 0x50u;
            if ((int32_t)R[S1] >= (int32_t)R[S3]) break;
        }
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}

/* Builds, on the stack, the two small records the game's video library takes (a drawing area of 0x400 by 0x200 and a
 * display area, with a few bytes set) and gives them to it (8004C194, 8004CC64, 8004F284, 8004CB98) (USA 80016048). */
uint32_t video_area_set(uint32_t pc)
{
    uint32_t sp;
    switch (pc) {
    case 0:
        frame_in(0x90, 0x88, 1);
        sp = R[SP];
        R[A0] = sp + 0x18u; R[A1] = 0; R[A2] = 0; R[A3] = 0x400u;
        w32(sp + 0x10u, 0x200u);
        DEAD(NO_V0);
        CALL(8004C194, 4, 80016070);
        sp = R[SP];
        R[A0] = sp + 0x18u;
        mem_w8(sp + 0x2Fu, 1);
        DEAD(NO_V0);
        CALL(8004CC64, 1, 80016080);
        sp = R[SP];
        R[S0] = sp + 0x78u;
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(8004F284, 1, 8001608C);
        sp = R[SP];
        R[A0] = R[S0];
        mem_w8(sp + 0x7Bu, 3); mem_w8(sp + 0x7Fu, 2);
        mem_w16(sp + 0x84u, 0x3FF); mem_w16(sp + 0x86u, 0x1FF);
        mem_w8(sp + 0x7Cu, 0); mem_w8(sp + 0x7Du, 0); mem_w8(sp + 0x7Eu, 0);
        mem_w16(sp + 0x80u, 0); mem_w16(sp + 0x82u, 0);
        DEAD(NO_V0);
        CALL(8004CB98, 1, 800160C8);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x90, 0x88, 1);
    default:
        return leave_it(pc);
    }
}

/* Shuts what the game's variables at 0x80061A78 hold down: a ring made ready again, the video library asked (8004C600
 * with 0), the block of the record at +0x20A4 and one block for each of the records of 0x20A0 bytes that follow the
 * count given back; then, when the mode word at 0x80060ABC is 2 or 0x3C, the game's 8007170C. Answers -255
 * (USA 80016544). */
uint32_t systems_stop(uint32_t pc)
{
    enum { VARS = 0x80061A78u };
    uint32_t i, v;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        ring_reset(r32(VARS + 0xCu));
        R[S0] = 0x80060000u; R[S1] = VARS;
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(8004C600, 1, 80016574);
        w32(r32(VARS + 0x20A4u) - 4u, r32(r32(VARS + 0x20A4u) - 4u) | 1u);
        if (i32(VARS) > 0) {
            R[S2] = VARS + 0x10u;
            R[S1] = R[S2];
            for (i = 0; ; ) {
                v = r32(R[S1] + 4u);
                R[S1] += 0x20A0u;
                w32(v - 4u, r32(v - 4u) | 1u);
                i++;
                if ((int32_t)i >= i32(R[S2] - 0x10u)) break;
            }
            R[S0] = i;
        }
        v = r32(0x80060ABCu);
        if (v == 2 || v == 0x3C) {
            DEAD(NO_V0);
            CALL_AT(0x8007170Cu, 0, 800165DC);
        }
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}
