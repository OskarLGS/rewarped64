/* The music player's event handlers that no recorded game reaches (USA 80053794, 80053D04, 80053DCC, 80053EB4, 80053F5C,
 * 80053FE4, 80054248, 800542B8, 80054328, 80057468, 80057650, 80057660). Each is called through the table of handlers with
 * a0 the player, a1 the track and a2 what the event carried, reads or changes a track's record (0xB0 bytes, from
 * 0x8006D7F0 + 4 * player; see n_music_player.c) and goes on with 800549E0, which reads the next event, keeping its answer
 * at +0x90. Names are guesses from what the functions read and write. */
#include "parts.h"
#include "n_object.h"

enum { PLAYERS = 0x8006D7F0, HOOKS = 0x8006D870 };

static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }
static uint32_t track_at(uint32_t player, uint32_t track) { return r32(PLAYERS + (player << 2)) + track * 0xB0u; }

/* The next byte of the track's events becomes its +0x26 (80053794). */
uint32_t track_byte_taken(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t at;
        frame_in(0x18, 0x10, 1);
        R[A0] = s16(R[A0]);
        R[A1] = s16(R[A1]);
        R[S0] = track_at(R[A0], R[A1]);
        at = r32(R[S0]);
        w32(R[S0], at + 1u);
        mem_w8(R[S0] + 0x26u, mem_r8(at));
        DEAD(NO_V0);
        CALL(800549E0, 2, 800537F4);
        w32(R[S0] + 0x90u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    }
    default:
        return leave_it(pc);
    }
}

/* A new value a2 for the tone the track's current voice plays: 8005A3D4 told of it (the track's own pair of numbers, the
 * chosen instrument and its volume from the table at +0x60, and a2 on the stack), a2 kept at +0x27 of the instrument's
 * place (80053D04). */
uint32_t track_tone_set(uint32_t pc)
{
    uint32_t sp, x;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x18, 5);
        sp = R[SP];
        R[S2] = s16(R[A0]);
        R[S1] = s16(R[A1]);
        R[A0] = s16(R[A0] | (R[A1] << 8));
        R[S0] = track_at(R[S2], R[S1]);
        R[S4] = R[A2];
        x = mem_r8(R[S0] + 0x17u);
        R[A1] = mem_r8(R[S0] + 0x26u);
        R[S3] = R[S0] + x;
        R[A2] = mem_r8(R[S3] + 0x37u);
        R[A3] = mem_r16(x * 2u + R[S0] + 0x60u);
        w32(sp + 0x10u, R[S4] & 0xFFu);
        DEAD(NO_V0);
        CALL(8005A3D4, 5, 80053D94);
        R[A0] = R[S2];
        R[A1] = R[S1];
        mem_w8(R[S3] + 0x27u, R[S4]);
        DEAD(NO_V0);
        CALL(800549E0, 2, 80053DA4);
        w32(R[S0] + 0x90u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x30, 0x18, 5);
    default:
        return leave_it(pc);
    }
}

/* The same with the voice's own first number given to 80059AC4 beforehand (80053DCC): a2 is what that call is given and
 * a2 is no longer written back. */
uint32_t track_tone_changed(uint32_t pc)
{
    uint32_t sp;
    switch (pc) {
    case 0:
        frame_in(0x38, 0x18, 7);
        sp = R[SP];
        R[S2] = R[A0];
        R[S4] = R[A1];
        R[S6] = s16(R[S2]);
        R[S5] = s16(R[S4]);
        R[S0] = track_at(R[S6], R[S5]);
        R[S1] = mem_r8(R[S0] + 0x17u);
        R[A0] = mem_r8(R[S0] + 0x26u);
        R[S3] = R[S0] + R[S1];
        R[A1] = mem_r8(R[S3] + 0x37u);
        R[A2] = R[A2] & 0xFFu;
        DEAD(NO_V0);
        CALL(80059AC4, 3, 80053E48);
        sp = R[SP];
        R[S4] <<= 8;
        R[S2] |= R[S4];
        R[S2] <<= 16;
        R[S1] = R[S1] * 2u + R[S0];
        R[A1] = mem_r8(R[S0] + 0x26u);
        R[A2] = mem_r8(R[S3] + 0x37u);
        R[A3] = mem_r16(R[S1] + 0x60u);
        w32(sp + 0x10u, mem_r8(R[S3] + 0x27u));
        R[A0] = (uint32_t)((int32_t)R[S2] >> 16);
        DEAD(NO_V0);
        CALL(8005A3D4, 5, 80053E78);
        R[A0] = R[S6];
        R[A1] = R[S5];
        DEAD(NO_V0);
        CALL(800549E0, 2, 80053E84);
        w32(R[S0] + 0x90u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x38, 0x18, 7);
    default:
        return leave_it(pc);
    }
}

/* One of two small functions of the program is called by whether a2 (its low byte) is under 0x40: 80057650 puts 0 where
 * 80057660 puts 2 (a halfword at 0x8006E818); then the next event is read (80053EB4). */
uint32_t track_switch_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S1] = R[A0];
        R[S2] = R[A1];
        R[A0] = (uint32_t)((int32_t)(R[A0] << 16) >> 14);
        R[A1] = s16(R[A1]);
        R[A2] &= 0xFFu;
        R[S0] = r32(PLAYERS + R[A0]) + R[A1] * 0xB0u;
        if (R[A2] < 0x40u) {
            DEAD(NO_V0);
            CALL(80057650, 0, 80053F18);
        } else {
            DEAD(NO_V0);
            CALL(80057660, 0, 80053F28);
        }
        R[A0] = s16(R[S1]);
        R[A1] = s16(R[S2]);
        DEAD(NO_V0);
        CALL(800549E0, 2, 80053F3C);
        w32(R[S0] + 0x90u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* 800573D0 asked with a2's low byte twice, then the next event read (80053F5C). */
uint32_t track_pair_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[A2] &= 0xFFu;
        R[S2] = s16(R[A0]);
        R[S1] = s16(R[A1]);
        R[A0] = R[A2];
        R[A1] = R[A0];
        R[S0] = track_at(R[S2], R[S1]);
        DEAD(NO_V0);
        CALL(800573D0, 2, 80053FB8);
        R[A0] = R[S2];
        R[A1] = R[S1];
        DEAD(NO_V0);
        CALL(800549E0, 2, 80053FC4);
        w32(R[S0] + 0x90u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* A mark in the track (80053FE4): a mark the track was waiting for (+0x1C = 1 with nothing running at +0x15) is taken at
 * once; any other kind (+0x1B of 0x14 or 0x1E excepted) is kept at +0x1A, with a count at +0x1F; when the track's
 * kind is then 0x28 the handler the player has for this mark (a table at 0x8006D870, 0x40 bytes a player) is called. */
uint32_t track_mark_reached(uint32_t pc)
{
    uint32_t kind, h;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S1] = R[A0];
        R[S2] = R[A1];
        R[A0] = (uint32_t)((int32_t)(R[A0] << 16) >> 14);
        R[A1] = s16(R[A1]);
        R[S0] = r32(PLAYERS + R[A0]) + R[A1] * 0xB0u;
        if (mem_r8(R[S0] + 0x1Cu) == 1 && mem_r8(R[S0] + 0x15u) == 0) {
            mem_w8(R[S0] + 0x1Du, R[A2]);
            mem_w8(R[S0] + 0x1Cu, 0);
            mem_w8(R[S0] + 0x15u, 1);
            kind = mem_r8(R[S0] + 0x1Bu);
        } else {
            kind = mem_r8(R[S0] + 0x1Bu);
            if (kind == 0x1E || kind == 0x14) goto no_handler;
            mem_w8(R[S0] + 0x1Au, R[A2]);
            mem_w8(R[S0] + 0x1Cu, 0);
            mem_w8(R[S0] + 0x1Fu, mem_r8(R[S0] + 0x1Fu) + 1u);
            kind = mem_r8(R[S0] + 0x1Bu);
        }
        if (kind == 0x28) {
            R[A0] = s16(R[S1]);
            R[A1] = s16(R[S2]);
            h = r32(HOOKS + (R[A0] << 6) + R[A1] * 4u);
            if (h != 0) {
                R[A2] &= 0xFFu;
                DEAD(NO_V0);
                CALL_AT(h, 3, 800540E0);
            }
        }
    no_handler:
        R[A0] = s16(R[S1]);
        R[A1] = s16(R[S2]);
        DEAD(NO_V0);
        CALL(800549E0, 2, 800540F4);
        w32(R[S0] + 0x90u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* A count at +0x1E of the track goes up and a2 is kept at +0x18 (80054248) or +0x19 (800542B8); the next event is read. */
uint32_t track_first_value_kept(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[A0] = s16(R[A0]);
        R[A1] = s16(R[A1]);
        R[S0] = track_at(R[A0], R[A1]);
        mem_w8(R[S0] + 0x18u, R[A2]);
        mem_w8(R[S0] + 0x1Eu, mem_r8(R[S0] + 0x1Eu) + 1u);
        DEAD(NO_V0);
        CALL(800549E0, 2, 800542A0);
        w32(R[S0] + 0x90u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

uint32_t track_second_value_kept(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[A0] = s16(R[A0]);
        R[A1] = s16(R[A1]);
        R[S0] = track_at(R[A0], R[A1]);
        mem_w8(R[S0] + 0x19u, R[A2]);
        mem_w8(R[S0] + 0x1Eu, mem_r8(R[S0] + 0x1Eu) + 1u);
        DEAD(NO_V0);
        CALL(800549E0, 2, 80054310);
        w32(R[S0] + 0x90u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* The track's reset to its default sound (80054328): 80057468 and 80057650 called, the instrument's number kept at
 * its place, both level bytes (+0x18, +0x19) cleared, the volume 0x7F and the pan 0x40 put; the next event is read. */
uint32_t track_defaults_set(uint32_t pc)
{
    uint32_t idx;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S2] = s16(R[A0]);
        R[S1] = s16(R[A1]);
        R[S0] = track_at(R[S2], R[S1]);
        DEAD(NO_V0);
        CALL(80057468, 0, 80054378);
        DEAD(NO_V0);
        CALL(80057650, 0, 80054380);
        R[A0] = R[S2];
        idx = mem_r8(R[S0] + 0x17u);
        R[A1] = R[S1];
        mem_w8(idx + R[S0] + 0x37u, idx);
        mem_w8(R[S0] + 0x18u, 0);
        mem_w8(R[S0] + 0x19u, 0);
        mem_w16(mem_r8(R[S0] + 0x17u) * 2u + R[S0] + 0x60u, 0x7Fu);
        mem_w8(R[S0] + mem_r8(R[S0] + 0x17u) + 0x27u, 0x40u);
        DEAD(NO_V0);
        CALL(800549E0, 2, 800543C4);
        w32(R[S0] + 0x90u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* The library's call 80050554 with a0 = 0 (80057468). */
uint32_t library_asked_for_zero(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(80050554, 1, 80057478);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A halfword of the program's variables (0x8006E818) put to 0 (80057650) or to 2 (80057660). */
int switch_put_to_zero(void)
{
    mem_w16(0x8006E818u, 0);
    SPARE(COMPILED);
    return 1;
}

int switch_put_to_two(void)
{
    mem_w16(0x8006E818u, 2);
    R[V0] = 2;
    SPARE(COMPILED);
    return 1;
}
