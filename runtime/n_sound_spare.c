/* What the maker's sound library and music player have and the game does not use (USA 80050408 to 80052DB0 and 800531B4 to
 * 8005AF0C): a few looks at the chip, and the calls that a program would make for a tune of one track, where the game
 * says always which track. Compared in made-up situations only; names are guesses from what each does. The players, tracks
 * and banks are explained in n_music_player.c and n_music_banks.c. */
#include "parts.h"
#include "n_object.h"

int instrument_chosen(void); /* n_music_banks.c */
int track_resumed(void);     /* n_music_tracks.c */
int track_levels_read(void); /* n_odd_jobs_2.c */

enum {
    CHIP = 0x8005FEBC, COPIER_ON = 0x8005FECC, UNIT_BITS = 0x8005FEE4,
    LIST = 0x8005FF24,         /* the sound memory's list: pairs of where and how much; the top bit, free; the next, the end */
    KEYS_ON = 0x8005FF38, PLAYERS = 0x8006D7F0, WORK_TRACK = 0x8006E88E, CHOSEN_TABLE = 0x8006E864
};
static uint32_t s16(uint32_t v) { return (uint32_t)(int32_t)(int16_t)v; }

/* The chip's register a0 (they are halves), which a1 = -1 leaves as it is and another makes an address in bytes (USA 80050408). */
int chip_register_read(void)
{
    R[V0] = chip_r16(r32(CHIP) + R[A0] * 2);
    if (R[A1] != 0xFFFFFFFFu) R[V0] <<= r32(UNIT_BITS) & 31;
    SPARE(COMPILED);
    return 1;
}

/* Which of the machine's two uses of the copier for sound goes first: a number of three bits, 3 or 5 (USA 80050444). */
int copier_priority_set(void)
{
    uint32_t at = r32(COPIER_ON), v = mem_r32_slow(at) & 0xFFF8FFFFu;
    chip_w32(at, v);
    chip_w32(at, v | (R[A0] ? 0x30000 : 0x50000));
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Is any of the chip's memory from a0 on in use? 1 or 0, also 0 with no list (USA 800507B4). */
int sound_memory_used_from(void)
{
    uint32_t at = r32(LIST), v;
    R[V0] = 0;
    if (at) for (; !((v = r32(at)) & 0x40000000) || v >> 31; at += 8) {
        if (v >> 31) continue;
        v &= 0x0FFFFFFF;
        if (v >= R[A0] || R[A0] < v + r32(at + 4)) { R[V0] = 1; break; }
    }
    SPARE(COMPILED);
    return 1;
}

/* How the voices a0 to a1 are, a byte each at a2 plus the voice's number: 0 silent, 1 on, 2 dying away, 3 on and already silent. Answers 0, or -3
 * when there are no such voices (USA 80051DF4). */
int voices_seen(void)
{
    int32_t v = (int32_t)R[A0] < 0 ? 0 : (int32_t)R[A0], last = (int32_t)R[A1] < 24 ? (int32_t)R[A1] : 23;
    uint32_t to = R[A2] + (uint32_t)v;
    R[V0] = 0xFFFFFFFDu;
    if (v < 24 && last >= v) {
        for (; v <= last; v++) {
            uint32_t loud = chip_r16(r32(CHIP) + (uint32_t)v * 16 + 0xC);
            mem_w8(to++, r32(KEYS_ON) >> v & 1 ? (loud ? 1 : 3) : (loud ? 2 : 0));
        }
        R[V0] = 0;
    }
    SPARE(COMPILED);
    return 1;
}

/* The first track of player a0, for those who say no track: let go on and told its levels again, rewound, and the rest. Each
 * only makes the arguments of a call that is written elsewhere, and hands back its answer. */
#define ONE_CALL(ready, frame, f, args, ret, last) \
    switch (pc) { \
    case 0: \
        frame_in(frame, (frame) - 8, 0); \
        ready; \
        CALL(f, args, ret); \
        last; \
        SPARE(COMPILED); \
        return frame_out(frame, (frame) - 8, 0); \
    default: \
        return leave_it(pc); \
    }
uint32_t sounds_of_module_cleared(uint32_t pc) { ONE_CALL(R[A0] = s16(R[A0]), 0x18, 80052C34, 1, 80052DC4, ) } /* 80052DB0 */
uint32_t first_track_ramped_down(uint32_t pc) { ONE_CALL(R[A3] = R[A2]; R[A2] = s16(R[A1]); R[A1] = 0; R[A0] = s16(R[A0]), 0x18, 8005308C, 4, 800531D8, ) } /* 800531B4 */
uint32_t first_track_levels_restored(uint32_t pc) { ONE_CALL(R[A0] = s16(R[A0]); R[A1] = 0, 0x18, 80054E78, 2, 80054F60, ) } /* 80054F48 */
uint32_t first_track_rewound(uint32_t pc) { ONE_CALL(R[A3] = s16(R[A2]); R[A2] = R[A1] & 0xFF; R[A1] = 0; R[A0] = s16(R[A0]), 0x18, 800550FC, 4, 80054FC4, ) } /* 80054F9C */
uint32_t first_track_reset(uint32_t pc) { ONE_CALL(R[A0] = s16(R[A0]); R[A1] = 0, 0x18, 800567A4, 2, 80056940, ) } /* 80056928 */
int first_track_resumed(void) { R[A0] = s16(R[A0]); R[A1] = 0; return track_resumed(); } /* 800550A8 */
int track_levels_told(void) /* 80056E38: player and track apart, in a0 and a1 */
{
    R[A0] = s16(R[A0] | R[A1] << 8); R[A1] = R[A2]; R[A2] = R[A3];
    return track_levels_read();
}

/* The two volumes of a track, while it is not playing kept for later, else told to its voices: player a0 and track a1,
 * with a2 and a3 (USA 80056CC0), or the first track, with a1 and a2 (80056D4C). */
static int kept_for_later(uint32_t track, uint32_t left, uint32_t right)
{
    if (r32(track + 0x98) == 1) return 0;
    mem_w16(track + 0x58, left); mem_w16(track + 0x5A, right);
    return 1;
}
uint32_t track_volumes_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        if (!kept_for_later(r32(PLAYERS + s16(R[A0]) * 4) + s16(R[A1]) * 0xB0, R[A2], R[A3])) {
            R[A0] = s16(R[A0] | R[A1] << 8); R[A1] = R[A2] & 0xFFFF; R[A2] = R[A3] & 0xFFFF; R[A3] = 1;
            DEAD(NO_V0);
            CALL(80059C54, 4, 80056D3C);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
uint32_t first_track_volumes_set(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A0] = s16(R[A0]);
        if (!kept_for_later(r32(PLAYERS + R[A0] * 4), R[A1], R[A2])) {
            R[A1] &= 0xFFFF; R[A2] &= 0xFFFF; R[A3] = 1;
            DEAD(NO_V0);
            CALL(80059C54, 4, 80056D9C);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}
/* The volumes that a track (a0: the player, and the track in the next byte) has now; the track becomes the one the next
 * calls work on (USA 8005A1F4, 8005A23C). */
static int track_half(uint32_t at)
{
    uint32_t a = R[A0];
    mem_w16(WORK_TRACK, a);
    R[V0] = s16(mem_r16(r32(PLAYERS + (a & 0xFF) * 4) + (a >> 8 & 0xFF) * 0xB0 + at));
    SPARE(COMPILED);
    return 1;
}
int track_left_read(void) { return track_half(0x58); }
int track_right_read(void) { return track_half(0x5A); }

/* A note of no tune, as the game's own sounds are (a player that does not exist, 0x21): bank a0, instrument a1, note a2,
 * and how loud in each ear, on the stack; the player wants a volume and a side (USA 80058530). And the end of one (8005861C). */
uint32_t lone_note_started(uint32_t pc)
{
    uint32_t left, right, side, volume;
    switch (pc) {
    case 0:
        left = mem_r16(R[SP] + 0x10); right = mem_r16(R[SP] + 0x14);
        frame_in(0x20, 0x18, 0);
        volume = left > right ? left : right;
        side = left == right ? 0x40 : left > right ? (right << 6) / left : 0x7F - (left << 6) / right;
        w32(R[SP] + 0x10, volume); w32(R[SP] + 0x14, side & 0xFFFF);
        R[A3] = R[A2] & 0xFFFF; R[A2] = s16(R[A1]); R[A1] = s16(R[A0]); R[A0] = 0x21;
        CALL(80057E60, 4, 8005860C);
        SPARE(COMPILED);
        return frame_out(0x20, 0x18, 0);
    default:
        return leave_it(pc);
    }
}
uint32_t lone_note_stopped(uint32_t pc) { ONE_CALL(R[A3] = R[A2] & 0xFFFF; R[A2] = s16(R[A1]); R[A1] = s16(R[A0]); R[A0] = 0x21, 0x18, 800583E4, 4, 80058640, ) }

/* Of instrument a1 of bank a0, a byte of its sixteen: its volume (USA 80059B38) and its side (80059C00); the side changed to a2
 * (80059B8C, which answers it). -1 when there is no such instrument. */
static int instrument_byte(uint32_t which, int change)
{
    uint32_t at = s16(R[A1]) * 16, v = R[A2];
    R[A0] = s16(R[A0]); R[A1] = s16(R[A1]);
    instrument_chosen();
    if (R[V0]) R[V0] = 0xFFFFFFFFu;
    else {
        at += r32(CHOSEN_TABLE) + which;
        if (change) mem_w8(at, v);
        R[V0] = mem_r8(at);
    }
    SPARE(COMPILED);
    return 1;
}
int instrument_volume_read(void) { return instrument_byte(1, 0); }
int instrument_side_read(void) { return instrument_byte(4, 0); }
int instrument_side_set(void) { return instrument_byte(4, 1); }

/* A bank of instruments taken in, at the place in the chip's memory that the library finds (USA 8005AEDC), or at a2 (8005AF0C). */
uint32_t bank_loaded_anywhere(uint32_t pc) { ONE_CALL(R[A1] = s16(R[A1]); R[A2] = 0; R[A3] = 0, 0x18, 8005AF6C, 4, 8005AEF8, R[V0] = s16(R[V0])) }
uint32_t bank_loaded_there(uint32_t pc) { ONE_CALL(R[A3] = R[A2]; R[A1] = s16(R[A1]); R[A2] = 1, 0x18, 8005AF6C, 4, 8005AF28, R[V0] = s16(R[V0])) }
