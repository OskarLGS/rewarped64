/* The sound library's volume controls, and starting and stopping it (USA 80032FC8, 80033238, 80033280, 8003315C,
 * 800334D0, 80034B00, 80034B8C, 80034C0C, 800342B8). The level's sounds (n_sound_voices.c) call the first
 * five of these once a picture or when a sound ends; the others are what the game's modules (an entry of the level
 * file for sound, and one for music) call to switch the library on and off.
 *
 * Three volumes are kept: one for the whole chip, one for sound effects and one for the music, as a number of 14 bits.
 * The options screen holds each as a number up to 0x100 (effects) and 0xC0 (music) at the start of the game's own
 * variables; the same formula turns it into the library's (value * 16383 / 256). The names here are guesses from what
 * the functions do.
 *
 * All of them call the game's own library or the sound code of ours, so they are written in parts (parts.h): the
 * game's stack frame, the saved registers, and one `case` at each place where a call returns. */
#include "parts.h"
#include "n_object.h"

enum {
    SOUNDS = 0x8006C7D8,       /* the 24 sounds under way, 0x50 bytes each (n_sound_voices.c) */
    TRACKS = 0x8006CFC8,       /* the music's tracks, 0x14 bytes each: the first half is a number the library gave it */
    EFFECTS_VOLUME = 0x278, MUSIC_VOLUME = 0x27A, /* relative to gp */
    SILENT = 0x6396347F        /* what the game writes where there is no value */
};

/* The options screen's number as the library wants it: a 14-bit number, from 0x100 at most (the same expression is in
 * n_sound_voices.c and in the two starting functions here) */
static uint32_t library_volume(uint32_t option) { return (uint32_t)((int32_t)(((option << 14) - option) << 8) >> 16); }

/* The whole chip's volume, left and right: a number up to 0x7F, spread over 16 bits (times 129), put into a record of
 * {mask 3, left, right} that the library takes. */
uint32_t main_volume_set(uint32_t pc)
{
    uint32_t sp, v;
    switch (pc) {
    case 0:
        frame_in(0x40, 0x38, 0);
        sp = R[SP];
        v = (R[A0] << 7) + R[A0];
        w32(sp + 0x10, 3);
        mem_w16(sp + 0x14, v);
        mem_w16(sp + 0x16, v);
        R[A0] = sp + 0x10;
        R[V0] = v;
        DEAD(NO_V0);
        CALL(80051A74, 1, 80032FF0);
        return frame_out(0x40, 0x38, 0);
    default:
        return leave_it(pc);
    }
}

/* How loud the sound effects are: the number every sound's volume is multiplied by (n_sound_voices.c). */
int effects_volume_set(void)
{
    mem_w16(R[GP] + EFFECTS_VOLUME, R[A0]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* How loud the music is: kept, and, when music is playing, told to the library for each of its tracks (as a number of
 * 7 bits, a0 / 128). */
uint32_t music_volume_set(uint32_t pc)
{
    uint32_t gp = R[GP];
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        gp = R[GP];
        mem_w16(gp + MUSIC_VOLUME, R[A0]);
        R[S0] = 0;
        if (r32(gp + 0x2A0) != 3 || i16(gp + 0x284) <= 0) goto out;
        R[S2] = (uint32_t)((int32_t)(R[A0] << 16) >> 23);
        R[S1] = TRACKS;
        do {
            gp = R[GP];
            R[A1] = (uint32_t)i16(R[S1]);
            R[S1] += 0x14;
            R[A2] = R[A3] = R[S2];
            R[A0] = (uint32_t)i16(gp + 0x2A6);
            DEAD(NO_V0);
            CALL(80056DAC, 4, 80034B60);
            R[S0]++;
        } while ((int32_t)R[S0] < i16(R[GP] + 0x284));
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* A sound that has been let go (its record at a0 + 4 is what n_sound_voices.c calls `s`): its voice is keyed off, it
 * no longer counts as playing (bit 3 of its flags), and what it was waiting on, if any, is told (80013E64, at +0x18). */
uint32_t sound_released(uint32_t pc)
{
    uint32_t s;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A0];
        R[A0] = 0;
        R[A1] = 1u << ((r32(R[S0] + 4) >> 19) & 31);
        DEAD(NO_V0);
        CALL(80051714, 2, 800342E0);
        s = R[S0];
        w32(s + 4, r32(s + 4) & ~8u);
        R[A0] = r32(s + 0x18);
        if (R[A0]) {
            DEAD(NO_V0);
            CALL(80013E64, 1, 80034300);
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* The sound library's module being closed: when it was started, the chip's reverb is switched off (a record
 * {7, 0, 0, 0}) and the library's own call that follows it. */
uint32_t sound_module_closed(uint32_t pc)
{
    uint32_t flag, sp;
    switch (pc) {
    case 0:
        flag = r32(R[GP] + 0x18C);
        frame_in(0x30, 0x28, 0);
        if (!flag) goto out;
#if LATER_DISC
        R[A0] = 0; R[A1] = 0xFFFFFF; /* every voice let go first */
        DEAD(NO_V0);
        CALL(80051714, 2, 80033248);
#endif
        sp = R[SP];
        w32(sp + 0x10, 7);
        w32(sp + 0x14, 0);
        mem_w16(sp + 0x18, 0);
        mem_w16(sp + 0x1A, 0);
        R[A0] = sp + 0x10;
        DEAD(NO_V0);
        CALL(800508C4, 1, 80033264);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(80050554, 1, 8003326C);
        w32(R[GP] + 0x18C, 0);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x30, 0x28, 0);
    default:
        return leave_it(pc);
    }
}

/* The sound library's module being opened: no sound counts as playing, the library's calls to start it, full chip
 * volume and the volume the options screen has for the effects, and 0x3FFF as the music's fade. */
uint32_t sound_module_opened(uint32_t pc)
{
    uint32_t i, sp, v;
    switch (pc) {
    case 0:
        frame_in(0x40, 0x38, 1);
        w32(R[GP] + 0x18C, 1);
        for (i = 0; i < 24; i++) w32(SOUNDS + i * 0x50 + 4, r32(SOUNDS + i * 0x50 + 4) & ~8u);
        R[S0] = 0x3FFF;
        DEAD(NO_V0);
        CALL(800533C8, 0, 800331A4);
        R[A0] = 0x8006CFF8; R[A1] = 1; R[A2] = 2;
        DEAD(NO_V0);
        CALL(8005697C, 3, 800331B8);
        R[A0] = 0; R[A1] = 0x80060B10;
        DEAD(NO_V0);
        CALL(8004F9B4, 2, 800331C8);
        sp = R[SP];
        w32(sp + 0x10, 3);
        mem_w16(sp + 0x14, 0x3FFF);
        mem_w16(sp + 0x16, 0x3FFF);
        R[A0] = sp + 0x10;
        DEAD(NO_V0);
        CALL(80051A74, 1, 800331E0);
        R[A0] = 0;
        DEAD(NO_V0);
        CALL(80051994, 1, 800331E8);
        DEAD(NO_V0);
        CALL(80033050, 0, 800331F0);
        v = r32(GAME + 0xE8);
        R[A0] = library_volume(v);
        DEAD(NO_V0);
        CALL(80033280, 1, 80033210);
        R[A0] = 0x7F;
        mem_w16(R[GP] + 0x286, R[S0]);
        mem_w16(R[GP] + 0x288, 0);
        R[A1] = R[A0];
        DEAD(NO_V0);
        CALL(80032FC8, 2, 80033224);
        w32(R[GP] + 0x290, 0);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x40, 0x38, 1);
    default:
        return leave_it(pc);
    }
}

/* The music module being opened: the library's call that starts it, the music volume the options screen has, and the
 * music's own records emptied (no track, no number, 16 voices). */
uint32_t music_module_opened(uint32_t pc)
{
    uint32_t gp;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[A0] = PAL(1, 4);
        R[S0] = 1;
        w32(R[GP] + 0x190, 1);
        DEAD(NO_V0);
        CALL(80056B54, 1, 80034BAC);
        R[A0] = library_volume(r32(GAME + 0xEC));
        DEAD(NO_V0);
        CALL(80034B00, 1, 80034BCC);
        gp = R[GP];
        w32(gp + 0x280, SILENT);
        w32(gp + 0x2A0, 0);
        mem_w16(gp + 0x2A6, 0xFFFF);
        mem_w16(gp + 0x2A4, 0xFFFF);
        w32(gp + 0x28C, 0x10);
        R[A0] = mem_r8(gp + 0x28C);
        DEAD(NO_V0);
        CALL(8005AA38, 1, 80034BFC);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* The music starts to get softer at 0x1F0 a picture (n_sound_voices.c's `FADING`). */
int music_fading_out(void)
{
    mem_w16(R[GP] + 0x288, (uint32_t)PAL(-0x1F0, -0x253));
    R[V0] = (uint32_t)PAL(-0x1F0, -0x253);
    SPARE(COMPILED);
    return 1;
}

/* Every sound that comes from the object a0 is stopped, one after another from the first voice the music leaves free
 * (gp + 0x28C): those playing (bit 3 of the flags) and from that object (+0xC), by the sound command (80033C54)
 * with the "end it" word 0x40000000, and then the sound forgets the object. */
uint32_t object_sounds_stopped(uint32_t pc)
{
    uint32_t gp, sp;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x18, 5);
        R[S3] = R[A0];
        if (!R[S3]) goto out;
        gp = R[GP];
        R[S1] = r32(gp + 0x28C);
        R[S2] = SOUNDS + R[S1] * 0x50;
        if ((int32_t)R[S1] >= 0x18) goto out;
        R[S4] = PAL(0x3C, 0x32);
        R[S0] = R[S2] + 0x1D;
        do {
            if ((r32(R[S0] - 0x19) >> 3 & 1) && r32(R[S0] - 0x11) == R[S3]) {
                sp = R[SP];
                w32(sp + 0x10, 0);
                R[A0] = r32(R[S2]);
                R[A1] = 0x40000000;
                R[A2] = sp + 0x10;
                R[A3] = r32(R[S0] - 0x11);
                w32(R[GP] + 0x188, R[S4]);
                DEAD(NO_V0);
                CALL(80033C54, 4, 80033560);
                w32(R[S0] - 0x11, 0);
                mem_w8(R[S0], 0);
            }
            R[S1]++; R[S0] += 0x50; R[S2] += 0x50;
        } while ((int32_t)R[S1] < 0x18);
    out:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x30, 0x18, 5);
    default:
        return leave_it(pc);
    }
}
