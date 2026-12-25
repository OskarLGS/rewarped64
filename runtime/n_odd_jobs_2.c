/* The sound and music library, the functions no recorded game reaches (first part): sending a block to the sound chip's
 * memory and the music player's volume ramps. The layout of players and their voices is in n_music_player.c and
 * n_music_voices.c: a player's record of tracks at 0x8006D7F0 + 4 * player, each of 0xB0 bytes. Names are guesses from what
 * the functions read and write. (USA 80051564, 80052DF8, 80052F2C, 80052F60, 80052F94, 8005308C, 800531E8, 8005A190) */
#include "parts.h"
#include "n_object.h"

enum { PLAYERS = 0x8006D7F0 };

static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }
static int32_t quotient(int32_t a, int32_t b)
{
    if (b == 0) return 0;
    if (b == -1) return (int32_t)(0u - (uint32_t)a);
    return a / b;
}

/* A block of the program's memory sent to the sound chip's, a thousand and twenty-four bytes at a time (a count of
 * bytes in 0x8005FEE4 shifts), from the place the table at 0x800603AC names (the block a0, of ten) to its next one;
 * between the pieces the chip's registers are written (8004FFB8) and the BIOS waits for its event (80051704). Two
 * switches of the program (0x8005FED8 and 0x8005FEF4) are held off while it goes and given back. Answers -1 for a
 * block that does not exist or that 80050834 says is busy, else 0 (80051564). */
uint32_t sound_block_sent(uint32_t pc)
{
    uint32_t sp;
    switch (pc) {
    case 0:
        frame_in(0x38, 0x18, 6);
        sp = R[SP];
        R[S0] = R[A0];
        w32(sp + 0x10u, 0);
        R[S5] = 0;
        if (R[S0] >= 10u) { R[V0] = 0xFFFFFFFFu; goto out; }
        R[S1] = 0x800603ACu + R[S0] * 4u;
        R[A0] = r32(R[S1]);
        DEAD(NO_V0);
        CALL(80050834, 1, 800515B4);
        if (R[V0] != 0) { R[V0] = 0xFFFFFFFFu; goto out; }
        if (R[S0] == 0) {
            R[V0] = r32(0x8005FEE4u);
            R[S1] = 0x10u << (R[V0] & 31);
            R[S2] = 0xFFF0u << (R[V0] & 31);
        } else {
            R[A0] = r32(R[S1]);
            R[S1] = (0x10000u - R[A0]) << (r32(0x8005FEE4u) & 31);
            R[S2] = R[A0] << (r32(0x8005FEE4u) & 31);
        }
        R[S4] = r32(0x8005FED8u);
        if (R[S4] == 1) { w32(0x8005FED8u, 0); R[S5] = 1; }
        R[S3] = 1;
        if (r32(0x8005FEF4u) != 0) {
            w32(R[SP] + 0x10u, r32(0x8005FEF4u));
            w32(0x8005FEF4u, 0);
        }
        do {
            R[S0] = 0x400;
            if (R[S1] < 0x401u) { R[S0] = R[S1]; R[S3] = 0; }
            R[A0] = 2; R[A1] = R[S2];
            DEAD(NO_V0);
            CALL(8004FFB8, 2, 8005166C);
            R[A0] = 1;
            DEAD(NO_V0);
            CALL(8004FFB8, 2, 80051674);
            R[A0] = 3; R[A1] = 0x8005FFACu; R[A2] = R[S0];
            DEAD(NO_V0);
            CALL(8004FFB8, 3, 80051688);
            R[A0] = r32(0x8005FF34u);
            R[S1] -= 0x400u;
            R[S2] += 0x400u;
            DEAD(NO_V0);
            CALL(80051704, 1, 8005169C);
        } while (R[S3] != 0);
        if (R[S5] != 0) w32(0x8005FED8u, R[S4]);
        R[V0] = 0;
        if (r32(R[SP] + 0x10u) != 0) w32(0x8005FEF4u, r32(R[SP] + 0x10u));
    out:
        SPARE(COMPILED);
        return frame_out(0x38, 0x18, 6);
    default:
        return leave_it(pc);
    }
}

/* A voice's volume ramped towards the one the track's two levels (8005A190) leave room for: a0 the player, a1 the track,
 * a2 how much to add, a3 how long it takes. The amount is cut so that neither level goes over 0x80; the ramp is
 * set (80052F94), then flag 0x10 of the track's +0x98 is set and 0x20 taken away (80052DF8). */
uint32_t volume_ramped_up(uint32_t pc)
{
    uint32_t sp, x;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x18, 5);
        sp = R[SP];
        R[S0] = R[A2]; R[S4] = R[A3]; R[S2] = R[S0];
        R[S1] = R[A0]; R[S3] = R[A1];
        R[A0] = s16((R[S3] << 8) | R[S1]);
        R[A1] = sp + 0x10u; R[A2] = sp + 0x12u;
        DEAD(NO_V0);
        CALL(8005A190, 3, 80052E4C);
        sp = R[SP];
        R[S0] = s16(R[S0]);
        x = mem_r16(sp + 0x10u);
        if ((int32_t)(x + R[S0]) >= 0x80) {
            R[S2] = 0x80u - x;
        } else {
            x = mem_r16(sp + 0x12u);
            if ((int32_t)(x + R[S0]) >= 0x80) R[S2] = 0x80u - x;
        }
        R[S0] = s16(R[S1]);
        R[A0] = R[S0];
        R[S1] = s16(R[S3]);
        R[A1] = R[S1];
        R[A2] = s16(R[S2]);
        R[A3] = R[S4];
        DEAD(NO_V0);
        CALL(80052F94, 4, 80052EB0);
        R[S0] = PLAYERS + (R[S0] << 2);
        x = r32(R[S0]) + R[S1] * 0xB0u;
        w32(x + 0x98u, r32(x + 0x98u) | 0x10u);
        x = r32(R[S0]) + R[S1] * 0xB0u;
        R[V0] = r32(x + 0x98u) & 0xFFFFFFDFu;
        w32(x + 0x98u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x30, 0x18, 5);
    default:
        return leave_it(pc);
    }
}

/* The same ramp for the amount given in a2 and a3 only (a1 = 0, the track 0 of the player a0) (80052F2C). */
uint32_t volume_ramped_up_first(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A3] = R[A2];
        R[A0] = s16(R[A0]);
        R[A2] = s16(R[A1]);
        R[A1] = 0;
        DEAD(NO_V0);
        CALL(80052DF8, 4, 80052F50);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* 80052DF8 with its first three arguments cut to 16 bits (80052F60). */
uint32_t volume_ramped_up_cut(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = s16(R[A0]);
        R[A1] = s16(R[A1]);
        R[A2] = s16(R[A2]);
        DEAD(NO_V0);
        CALL(80052DF8, 4, 80052F84);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A voice's ramp set (80052F94): a0 the player, a1 the track, a2 the amount, a3 the time. Nothing is done when the track is
 * muted (+0x98 bit 4) or held (bit 0x100) or the amount is 0. The amount is kept (+0x48, +0x4A) and the time (+0x9C, +0xA0);
 * the step (+0x4C) is the time over the amount's size when the time is as long, else minus the size over the time. */
int voice_ramp_set(void)
{
    uint32_t rec = r32(PLAYERS + (uint32_t)((int32_t)(R[A0] << 16) >> 14)) + s16(R[A1]) * 0xB0u;
    int32_t amount, size, time = (int32_t)R[A3], step;
    uint32_t flags = r32(rec + 0x98u);

    SPARE(COMPILED);
    R[V0] = flags & 4u;
    if (flags & 4u) return 1;
    R[V0] = R[A2] << 16; /* the delay slot of the branch on 0x100 */
    if (flags & 0x100u) return 1;
    amount = (int32_t)s16(R[A2]);
    R[V0] = (uint32_t)amount;
    if (amount == 0) return 1;
    size = amount < 0 ? -amount : amount;
    mem_w16(rec + 0x48u, R[A2]);
    w32(rec + 0x9Cu, R[A3]);
    mem_w16(rec + 0x4Au, R[A2]);
    w32(rec + 0xA0u, R[A3]);
    if (time < size) step = (int32_t)(0u - (uint32_t)quotient(size, time));
    else step = quotient(time, size);
    R[V0] = (uint32_t)step;
    mem_w16(rec + 0x4Cu, (uint32_t)step);
    return 1;
}

/* The ramp down (8005308C): the amount is cut to the smaller of the two levels (8005A190) when they are smaller than it,
 * then set as above, and flag 0x20 is set and 0x10 taken away. */
uint32_t volume_ramped_down(uint32_t pc)
{
    uint32_t sp, x;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x18, 5);
        sp = R[SP];
        R[S0] = R[A2]; R[S4] = R[A3]; R[S2] = R[S0];
        R[S1] = R[A0]; R[S3] = R[A1];
        R[A0] = s16((R[S3] << 8) | R[S1]);
        R[A1] = sp + 0x10u; R[A2] = sp + 0x12u;
        DEAD(NO_V0);
        CALL(8005A190, 3, 800530E0);
        sp = R[SP];
        R[S0] = s16(R[S0]);
        x = mem_r16(sp + 0x10u);
        if ((int32_t)x < (int32_t)R[S0]) {
            R[S2] = x;
        } else {
            x = mem_r16(sp + 0x12u);
            if ((int32_t)x < (int32_t)R[S0]) R[S2] = x;
        }
        R[S0] = s16(R[S1]);
        R[A0] = R[S0];
        R[S1] = s16(R[S3]);
        R[A1] = R[S1];
        R[A2] = s16(R[S2]);
        R[A3] = R[S4];
        DEAD(NO_V0);
        CALL(80052F94, 4, 80053138);
        R[S0] = PLAYERS + (R[S0] << 2);
        x = r32(R[S0]) + R[S1] * 0xB0u;
        w32(x + 0x98u, r32(x + 0x98u) | 0x20u);
        x = r32(R[S0]) + R[S1] * 0xB0u;
        R[V0] = r32(x + 0x98u) & 0xFFFFFFEFu;
        w32(x + 0x98u, R[V0]);
        SPARE(COMPILED);
        return frame_out(0x30, 0x18, 5);
    default:
        return leave_it(pc);
    }
}

/* 8005308C with its first three arguments cut to 16 bits (800531E8). */
uint32_t volume_ramped_down_cut(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = s16(R[A0]);
        R[A1] = s16(R[A1]);
        R[A2] = s16(R[A2]);
        DEAD(NO_V0);
        CALL(8005308C, 4, 8005320C);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The two levels of a track (its +0x58 and +0x5A) put where a1 and a2 point; a0 is the player (low byte) and the track
 * (the next); a0 is kept at 0x8006E88E and answered cut to 16 bits (8005A190). */
int track_levels_read(void)
{
    uint32_t a0 = R[A0], rec = r32(PLAYERS + ((a0 & 0xFFu) << 2)) + (uint32_t)((int32_t)(a0 & 0xFF00u) >> 8) * 0xB0u;
    mem_w16(0x8006E88Eu, a0);
    mem_w16(R[A1], mem_r16(rec + 0x58u));
    mem_w16(R[A2], mem_r16(rec + 0x5Au));
    R[V0] = s16(mem_r16(0x8006E88Eu));
    SPARE(COMPILED);
    return 1;
}
