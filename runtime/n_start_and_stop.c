/* Starting and stopping the game's systems, and a small ring of words they use (USA 800156E0, 80016048, 80016544,
 * 800165F8, 8001660C), then the first start of the game (800154AC, 800160D8, 80016234, 80017AD0, 80017AE8) and the page
 * manager's shutdown (80015110). They call the game's own libraries, so most are written in parts (parts.h). Names and meanings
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

/* Shuts the page manager down (USA 80015110): a0 is its record (0x80061030), which does nothing unless its first word
 * is 1 (started). With the disc flag (gp+0x2C) set and a read under way (0x80061A5C) the disc library is asked to
 * finish (80013000 with 1); with the sound flag at 0x80061A64 set, the sound library is asked (800519C4 with 1); two more
 * library calls (800351EC, 80033238) follow; the closing function that each of the 22 kinds of the game's table (28
 * bytes a kind, at +0x18) may have is called; the mark at +0x30 of each record of the second pool is cleared; the three
 * blocks the manager got (+0x2C, +0xA3C, +0x18) are given back and the manager is marked not started. Answers -255. */
uint32_t page_manager_stop(uint32_t pc)
{
    uint32_t fn;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S2] = R[A0];
        if (r32(R[S2]) != 1) { R[V0] = 0xFFFFFF01u; goto out; }
        if (r32(R[GP] + 0x2Cu) != 0 && r32(0x80061A5Cu) != 0) {
            R[A0] = 1;
            DEAD(NO_V0);
            CALL(80013000, 1, 80015160);
        }
        if (r32(0x80061A64u) != 0) {
            R[A0] = 1;
            DEAD(NO_V0);
            CALL(800519C4, 1, 8001517C);
        }
        R[S0] = 0;
        DEAD(NO_V0);
        CALL(800351EC, 0, 80015184);
        DEAD(NO_V0);
        CALL(80033238, 0, 8001518C);
        R[S1] = 0x8005BC98u;
        for (R[S0] = 0; (int32_t)R[S0] < 0x16; R[S0]++, R[S1] += 0x1Cu) {
            fn = r32(R[S1] + 0x18u);
            if (fn != 0) {
                DEAD(NO_V0);
                CALL_AT(fn, 0, 800151AC);
            }
        }
        for (R[S0] = 0; (int32_t)R[S0] < i32(R[S2] + 0x28u); R[S0]++)
            if (mem_r16(R[S2] + R[S0] * 0x2Cu + 0x30u) != 0) mem_w16(R[S2] + R[S0] * 0x2Cu + 0x30u, 0);
        w32(r32(R[S2] + 0x2Cu) - 4u, r32(r32(R[S2] + 0x2Cu) - 4u) | 1u);
        w32(r32(R[S2] + 0xA3Cu) - 4u, r32(r32(R[S2] + 0xA3Cu) - 4u) | 1u);
        w32(r32(R[S2] + 0x18u) - 4u, r32(r32(R[S2] + 0x18u) - 4u) | 1u);
        w32(R[S2], 0);
        R[V0] = 0xFFFFFF01u;
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* One more of the game's counters, ticked by the video blank handler that systems_start hands over (USA 80017AD0):
 * the word at gp+0x70 grows by one. */
int frame_counter_tick(void)
{
    uint32_t v = r32(R[GP] + 0x70u) + 1u;
    w32(R[GP] + 0x70u, v);
    R[V0] = v;
    SPARE(COMPILED);
    return 1;
}

#define OPEN_EVENT(class, spec, ret) \
    R[A0] = class; R[A1] = spec; R[A2] = 0x2000; R[A3] = 0; DEAD(NO_V0); CALL(80048BE8, 4, ret)
#define ENABLE_EVENT(at, ret) R[A0] = r32(R[GP] + at); DEAD(NO_V0); CALL(80048C18, 1, ret)

/* Opens the eight events the game waits on, four of two classes (0xF4000001 and 0xF0000011) with the conditions 4,
 * 0x8000, 0x100 and 0x2000, keeps their handles in gp+0x1F0 to +0x20C, then, around a few calls of the game's other
 * libraries (8004B2A8 with 5 four times, 8005B6A0 with 1, 8005B6F8, 80048B98), enables each (USA 80017AE8). */
uint32_t events_open(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        DEAD(NO_V0);
        CALL(80048C38, 0, 80017AF8);
        OPEN_EVENT(0xF4000001u, 4, 80017B10);
        w32(R[GP] + 0x1F0u, R[V0]);
        OPEN_EVENT(0xF4000001u, 0x8000, 80017B2C);
        w32(R[GP] + 0x1F4u, R[V0]);
        OPEN_EVENT(0xF4000001u, 0x100, 80017B48);
        w32(R[GP] + 0x1F8u, R[V0]);
        R[A0] = 0xF4000001u; R[A1] = 0x2000; R[A2] = 0x2000; R[A3] = 0;
        DEAD(NO_V0);
        CALL(80048BE8, 4, 80017B64);
        w32(R[GP] + 0x1FCu, R[V0]);
        OPEN_EVENT(0xF0000011u, 4, 80017B80);
        w32(R[GP] + 0x200u, R[V0]);
        OPEN_EVENT(0xF0000011u, 0x8000, 80017B9C);
        w32(R[GP] + 0x204u, R[V0]);
        OPEN_EVENT(0xF0000011u, 0x100, 80017BB8);
        w32(R[GP] + 0x208u, R[V0]);
        R[A0] = 0xF0000011u; R[A1] = 0x2000; R[A2] = 0x2000; R[A3] = 0;
        DEAD(NO_V0);
        CALL(80048BE8, 4, 80017BD4);
        w32(R[GP] + 0x20Cu, R[V0]);
        DEAD(NO_V0);
        CALL(80048C48, 0, 80017BE0);
        R[A0] = 5;
        DEAD(NO_V0);
        CALL(8004B2A8, 1, 80017BE8);
        R[A0] = 1;
        DEAD(NO_V0);
        CALL(8005B6A0, 1, 80017BF0);
        R[A0] = 5;
        DEAD(NO_V0);
        CALL(8004B2A8, 1, 80017BF8);
        DEAD(NO_V0);
        CALL(8005B6F8, 0, 80017C00);
        R[A0] = 5;
        DEAD(NO_V0);
        CALL(8004B2A8, 1, 80017C08);
        DEAD(NO_V0);
        CALL(80048B98, 0, 80017C10);
        R[A0] = 5;
        DEAD(NO_V0);
        CALL(8004B2A8, 1, 80017C18);
        ENABLE_EVENT(0x1F0u, 80017C24);
        ENABLE_EVENT(0x1F4u, 80017C30);
        ENABLE_EVENT(0x1F8u, 80017C3C);
        ENABLE_EVENT(0x1FCu, 80017C48);
        ENABLE_EVENT(0x200u, 80017C54);
        ENABLE_EVENT(0x204u, 80017C60);
        ENABLE_EVENT(0x208u, 80017C6C);
        ENABLE_EVENT(0x20Cu, 80017C78);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Starts the game's systems (USA 800154AC): the scratchpad cleared, the game's libraries asked to start (8004BFBC with 0,
 * 8004F37C), the sound and disc ones too when the flag at 0x800608A4 is set (8004B49C, 80045750, 8004592C with 1), the
 * video setup (800160D8) and 80032144; the page manager's counter word at 0x80061054 cleared, the four words at 0x80060B90
 * and the +0x18 word of each of the sixteen buffer records at 0x80060D70 set to the number that means "no buffer"
 * (0x6396347F); then the events (80017AE8), the controllers (800156E0 with 2), the blank handler 80017AD0 handed to
 * 8004B52C, and the event of class 0xF2000002 (opened with the condition 0x1000 and the handler 8003AE70, handle kept at
 * gp+0x214, enabled, its own condition 0x1010 set). The game's byte at 0x8005F408 ends in two of its variables (0x36C: itself;
 * 0x21C: 0x1000, or 0x1016 from 3 up), and the word at 0x800691FC is -1. Answers -255. */
uint32_t systems_start(uint32_t pc)
{
    uint32_t i, v;
    switch (pc) {
    case 0:
#ifdef R64_JPN
        frame_in(0x20, 0x18, 1);
#else
        frame_in(0x18, 0x10, 0);
#endif
        for (i = 0x3FF; (int32_t)i >= 0; i--) mem_w8(0x1F800000u | i, 0);
        R[A0] = PAL(0, 1);
        DEAD(NO_V0);
        CALL(8004BFBC, 1, 800154D8);
        DEAD(NO_V0);
        CALL(8004F37C, 0, 800154E0);
        if (r32(0x800608A4u) != 0) {
            DEAD(NO_V0);
            CALL(8004B49C, 0, 800154FC);
            DEAD(NO_V0);
            CALL(80045750, 0, 80015504);
            R[A0] = 1;
            DEAD(NO_V0);
            CALL(8004592C, 1, 8001550C);
        }
        DEAD(NO_V0);
        CALL(800160D8, 0, 80015514);
        DEAD(NO_V0);
        CALL(80032144, 0, 8001551C);
        w32(0x80061054u, 0);
        for (i = 0; i < 4; i++) w32(0x80060B90u + i * 4u, 0x6396347Fu);
        for (i = 0; i < 16; i++) w32(0x80060D70u + i * 0x2Cu + 0x18u, 0x6396347Fu);
        DEAD(NO_V0);
        CALL(80017AE8, 0, 8001557C);
        R[A0] = 2;
        DEAD(NO_V0);
        CALL(800156E0, 1, 80015584);
        R[A0] = 0x80017AD0u;
        DEAD(NO_V0);
        CALL(8004B52C, 1, 80015590);
        DEAD(NO_V0);
        CALL(80048C38, 0, 80015598);
        R[A0] = 0xF2000002u;
        DEAD(NO_V0);
        CALL(80048DDC, 1, 800155A4);
        R[A0] = 0xF2000002u; R[A1] = 2; R[A2] = 0x1000; R[A3] = 0x8003AE70u;
        DEAD(NO_V0);
        CALL(80048BE8, 4, 800155C0);
        R[A0] = R[V0];
        w32(R[GP] + 0x214u, R[A0]);
        DEAD(NO_V0);
        CALL(80048C18, 1, 800155D0);
        R[A0] = 0xF2000002u; R[A1] = PAL(0x1010, 0xFFC); R[A2] = 0x1000;
        DEAD(NO_V0);
        CALL(80048CD8, 3, 800155E4);
        R[A0] = 0xF2000002u;
        DEAD(NO_V0);
        CALL(80048DAC, 1, 800155F0);
        DEAD(NO_V0);
        CALL(80048C48, 0, 800155F8);
        if (r32(0x800608A4u) != 0) {
            DEAD(NO_V0);
            CALL(800322D0, 0, 80015614);
        }
#ifdef R64_JPN /* its other letters are in a file of their own on the disc: read, and put in the video memory */
        if (r32(0x800608A4u) != 0) {
            R[A0] = THERE(0x8006CC1C); R[A1] = 0; R[A2] = 1; R[A3] = 0;
            DEAD(NO_V0);
            CALL(8001242C, 4, THERE(80015798));
            R[S0] = R[V0];
        }
        R[A0] = R[SP] + 0x10; R[A1] = R[S0];
        mem_w16(R[SP] + 0x12, 0xF0); mem_w16(R[SP] + 0x14, 0x400); mem_w16(R[SP] + 0x10, 0); mem_w16(R[SP] + 0x16, 0x10);
        DEAD(NO_V0);
        CALL(THERE(8004CC60), 2, THERE(800157C4));
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(THERE(8004C9B4), 1, THERE(800157CC));
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(THERE(80011538), 1, THERE(800157D4));
#endif
        v = mem_r8(0x8005F408u);
        w32(0x80068E98u + 0x36Cu, v);
        w32(0x80068E98u + 0x21Cu, (int32_t)v < 3 ? 0x1000u : 0x1016u);
        w32(0x800691FCu, 0xFFFFFFFFu);
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
#ifdef R64_JPN
        return frame_out(0x20, 0x18, 1);
#else
        return frame_out(0x18, 0x10, 0);
#endif
    default:
        return leave_it(pc);
    }
}

/* Starts the video side (USA 800160D8): the game's variables for two drawing lists, built one after the other: the
 * word at 0x80069034 cleared and the video library asked for its mode (8004C284 and 8004C3F8 with 0), the areas set up (80016048),
 * then, for each of the two records of 0x20A0 bytes from 0x80061A88 (the count at 0x80061A78 is set to 2 each time round):
 * its number and a 0 at +0x10, two areas given to the library (8004C248 with the record's +0x2020, 8004C194 with +0x2034, the
 * number's 512-fold offsets), a few halfwords and bytes of its second area, the pointers to it put in the variables
 * (0x80061A84 and 0x80061A7C for the first, 0x80061A80 for the second), the frame clock at +0x10 and 0x22 at +0x18. At
 * the end the library is handed the first record's +0x2020, the second's +0x2034 and asked (8004C568 with 1). */
uint32_t video_lists_start(uint32_t pc)
{
    uint32_t sp;
    switch (pc) {
    case 0:
        frame_in(0x38, 0x18, PAL(6, 7));
        R[A0] = 0;
        w32(0x80069034u, 0);
        DEAD(NO_V0);
        CALL(8004C284, 1, 80016108);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(8004C3F8, 1, 80016110);
        R[S2] = 0;
        DEAD(NO_V0);
        CALL(80016048, 0, 80016118);
#ifdef R64_EUR
#define VARIABLES R[S6]
#define FIRST_LIST R[S5]
        R[S4] = 0x100;
#else
#define VARIABLES R[S5]
#define FIRST_LIST R[S4]
#endif
        VARIABLES = 0x80068E98u;
        FIRST_LIST = 0x80061A88u;
        R[S3] = FIRST_LIST - 0x10u;
        R[S1] = FIRST_LIST;
        do {
            w32(0x80061A78u, 2);
            R[A0] = R[S1] + 0x2020u;
            R[S0] = R[S2] << 9;
            R[A1] = R[S0]; R[A2] = 0; R[A3] = 0x200;
            sp = R[SP];
            w32(R[S1], R[S2]);
            w32(R[S1] + 0x10u, 0);
            w32(sp + 0x10u, PAL(0xF0, 0x100));
            DEAD(NO_V0);
            CALL(8004C248, 4, 80016164);
            R[A0] = R[S1] + 0x2034u;
            R[A1] = R[S0]; R[A2] = LEFT_ABOVE; R[A3] = 0x200;
            sp = R[SP];
            w32(VARIABLES + 0x1CCu, 0);
            mem_w16(R[S1] + 0x2028u, 0);
#ifdef R64_EUR /* where on the television, and how tall */
            mem_w16(R[S1] + 0x202Au, 0x12);
            mem_w16(R[S1] + 0x202Eu, 0x100);
#endif
            w32(sp + 0x10u, TALL);
            DEAD(NO_V0);
            CALL(8004C194, 4, 80016188);
            mem_w16(R[S1] + 0x203Eu, LEFT_ABOVE);
            mem_w16(R[S1] + 0x203Cu, R[S0]);
            mem_w8(R[S1] + 0x204Au, 1);
            mem_w8(R[S1] + 0x204Bu, 0);
            if (R[S2] == 0) {
                w32(R[S3] + 0xCu, R[S1]);
                w32(R[S3] + 4u, R[S1]);
            }
            if (R[S2] == 1) w32(R[S3] + 8u, R[S1]);
            R[S2]++;
            w32(R[S1] + 0x18u, PICTURE_TIME);
            w32(R[S1] + 0x10u, r32(0x8003AE8Cu));
            R[S1] += 0x20A0u;
        } while ((int32_t)R[S2] < i32(FIRST_LIST - 0x10u));
        R[S0] = 0x80061A78u;
        R[A0] = r32(R[S0] + 4u) + 0x2020u;
        DEAD(NO_V0);
        CALL(8004CE30, 1, 800161FC);
        R[A0] = r32(R[S0] + 8u) + 0x2034u;
        DEAD(NO_V0);
        CALL(8004CC64, 1, 80016208);
        R[A0] = 1;
        DEAD(NO_V0);
        CALL(8004C568, 1, 80016210);
        SPARE(COMPILED);
        return frame_out(0x38, 0x18, PAL(6, 7));
    default:
        return leave_it(pc);
    }
}

/* The first thing the game does with its memory (USA 80016234), for the modes 2 and 0x3C (a0): when the disc flag at
 * 0x800608A4 is set, the file whose record is at 0x8006C7B4 is read to 0x8006EA78 (disc_file_read), the word after its
 * end, which holds a checksum, is taken and cleared, the sum of the file is made (80012634 with the length rounded up
 * to 2 KB sectors) and, when it is not the checksum, the game's message is printed (with a counter at gp+0x7C) and the
 * file read again. The memory pool is then set up (arena_set, 800112B8) from the larger of 0x80072230 (0x8006EA80 in
 * other modes, where nothing is read) and what gp+0x68 holds, up to where the game says (0x80060880, 0x80060884), with
 * calls of the game's library around it (80048C38, 80048B78, 80048C48) and, in the first mode, two pointers
 * (0x8006F64C and 0x8006F780) put in the table of kinds at +0x254 and +0x264, and 800716A0 called; in the other modes both
 * of those are cleared. Answers -255. */
uint32_t boot_load_and_pool(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        if (R[A0] == 2 || R[A0] == 0x3C) {
            for (;;) {
                if (r32(0x800608A4u) != 0) {
                    R[S0] = 0x8006C7B4u;
                    R[A0] = R[S0]; R[A1] = 0x8006EA78u; R[A2] = 1; R[A3] = 0;
                    DEAD(NO_V0);
                    CALL(8001242C, 4, 80016288);
                    R[S1] = ((r32(R[S0] + 4u) & 0x1FFFFu) + 0x7FFu) >> 11;
                }
                v = 0x8006EA74u + (R[S1] << 11);
                R[S0] = r32(v);
                w32(v, 0);
                R[A0] = 0x8006EA78u;
                R[A1] = R[S1] << 11;
                DEAD(NO_V0);
                CALL(80012634, 2, 800162CC);
                if (R[V0] == R[S0]) break;
                R[A1] = r32(R[GP] + 0x7Cu);
                w32(R[GP] + 0x7Cu, R[A1] + 1u);
                R[A0] = 0x800608F8u;
                DEAD(NO_V0);
                CALL(80048110, 2, 800162F0);
            }
            R[S0] = 0x80072230u;
            if (R[S0] < r32(R[GP] + 0x68u)) R[S0] = r32(R[GP] + 0x68u);
            DEAD(NO_V0);
            CALL(80048C38, 0, 8001631C);
            DEAD(NO_V0);
            CALL(80048B78, 0, 80016324);
            R[A0] = R[S0];
            R[A1] = r32(0x80060884u) - (r32(0x80060880u) + 0x80000000u) - R[A0];
            DEAD(NO_V0);
            CALL(800112B8, 2, 8001634C);
            DEAD(NO_V0);
            CALL(80048C48, 0, 80016354);
            w32(0x8005BC98u + 0x254u, 0x8006F64Cu);
            w32(0x8005BC98u + 0x264u, 0x8006F780u);
            DEAD(NO_V0);
            CALL_AT(0x800716A0u, 0, 80016378);
        } else {
            R[S0] = 0x8006EA80u;
            w32(0x8005BC98u + 0x254u, 0);
            w32(0x8005BC98u + 0x264u, 0);
            if (R[S0] < r32(R[GP] + 0x68u)) R[S0] = r32(R[GP] + 0x68u);
            DEAD(NO_V0);
            CALL(80048C38, 0, 800163B0);
            R[A0] = R[S0];
            R[A1] = r32(0x80060884u) - (r32(0x80060880u) + 0x80000000u) - R[A0];
            DEAD(NO_V0);
            CALL(800112B8, 2, 800163D8);
            DEAD(NO_V0);
            CALL(80048C48, 0, 800163E0);
        }
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}
