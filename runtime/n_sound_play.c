/* Starting a sound (USA 80033050, 8003359C, 80033864). A level has up to 24 sounds going at once, one for each voice of the chip
 * (n_sound_voices.c, n_sound_commands.c): a record of 0x50 bytes, its first word the number the game knows it by (the
 * counter at gp + 0x270), its flags at +4. One more record, the "usual" (0x8006CF78), is what the next sound starts from.
 * Written in parts: they call the sound library, the entry finder and each other. Names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"

int place_for_camera(void);
int loud_each_side(void);

enum { SOUNDS = 0x8006C7D8, USUAL = 0x8006CF78, RECORD = 0x50 };
#define VOICES 24

/* What the game does with a signed division (n_sound_commands.c has the same). */
static int32_t quotient(int32_t a, int32_t b) { return b == 0 ? 0 : b == -1 ? (int32_t)(0u - (uint32_t)a) : a / b; }

/* The usual record as a new sound starts from it: the flags set to the reverb the level has, none of the nine low flags, one
 * of the rest; a kind of volume (0x3FFF, 0x80, 1: not an effect) and a pitch of 0x1000, no owner, the key 0x6396347F, and
 * no place (USA 80033050). */
uint32_t usual_record_reset(uint32_t pc)
{
    uint32_t v;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = 0x80070000u; /* what the original keeps its base in */
        w32(USUAL + 8, 1);
        mem_w8(USUAL + 0x18, 1);
        mem_w8(USUAL + 0x19, 0x80);
        mem_w16(USUAL + 0x1A, 0x3FFF);
        w32(USUAL + 0x10, 0x6396347Fu);
        mem_w16(USUAL + 0x1E, 0x1000);
        mem_w16(USUAL + 0x1C, 0);
        w32(USUAL + 0x14, 0);
        w32(USUAL + 0x20, 0); w32(USUAL + 0x24, 0); w32(USUAL + 0x28, 0);
        w32(USUAL, r32(USUAL) & ~0x1FFu);
        R[A0] = 0x6396347Fu;
        DEAD(NO_V0);
        CALL(80033000, 0, 800330FC);
        v = (R[V0] & 0xF) << 9;
        v |= r32(USUAL) & 0xFFFFE1FFu;
        v |= 0x2000;
        v &= 0xFFFFBFFFu & 0xFFFC7FFFu & 0xFFFBFFFFu;
        w32(USUAL, v);
        R[V0] = 0xFFFFBFFFu; /* what its last mask leaves */
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Which voice a new sound of volume byte (the game's own: the lowest of the usual and the sounds going) is to take: the first
 * from the music's last (gp + 0x28C) that is not playing; or, when all are, the one among those that have the same volume
 * byte that is the quietest now (the louder side of what the library says of its voice, 80052844), when the new one
 * is not softer than the usual; and when that one is still loud (0x800 or more) and the usual volume is the same,
 * only half of the times (a random number below 100 under 50). -1 for none (USA 8003359C). */
uint32_t sound_slot_chosen(uint32_t pc)
{
    uint32_t a0, v, l, r;
    switch (pc) {
    case 0:
        frame_in(0x68, 0x50, 5);
        R[S4] = 0x3FFF; R[S3] = 0xFF;
        R[S2] = r32(R[GP] + 0x28C);
        R[S1] = SOUNDS + R[S2] * RECORD;
        if ((int32_t)R[S2] < VOICES) {
            a0 = R[S1] + 4;
            for (;;) {
                v = mem_r8(a0 + 0x19);
                if ((int32_t)R[S3] < (int32_t)v) v = R[S3];
                R[S3] = v;
                if (!(r32(a0) >> 3 & 1)) { R[V0] = R[S2]; goto out; }
                R[S2]++; a0 += RECORD;
                if ((int32_t)R[S2] >= VOICES) break;
            }
        }
        if ((int32_t)mem_r8(USUAL + 0x19) < (int32_t)R[S3]) { R[V0] = (uint32_t)-1; goto out; }
        R[S0] = r32(R[GP] + 0x28C);
        R[S1] = SOUNDS + R[S0] * RECORD;
        R[S2] = (uint32_t)-1;
        while ((int32_t)R[S0] < VOICES) {
            if (mem_r8(R[S1] + 0x1D) == R[S3]) {
                w32(R[SP] + 0x10, 1u << (R[S0] & 31));
                R[A0] = R[SP] + 0x10;
                DEAD(NO_V0);
                CALL(80052844, 1, 80033688);
                l = (uint32_t)i16(R[SP] + 0x18); r = (uint32_t)i16(R[SP] + 0x1A);
                v = (int32_t)r < 0 ? 0u - r : r;
                v = v < ((int32_t)l < 0 ? 0u - l : l) ? l : r;
                if ((int32_t)v < 0) v = 0u - v;
                if ((int32_t)v < (int32_t)R[S4]) { R[S2] = R[S0]; R[S4] = v; }
            }
            R[S0]++; R[S1] += RECORD;
        }
        if (R[S3] != mem_r8(USUAL + 0x19) || (int32_t)R[S4] < 0x800) { R[V0] = R[S2]; goto out; }
        R[A0] = 100;
        DEAD(NO_V0);
        CALL(80032160, 1, 80033730);
        R[V0] = (int32_t)R[V0] < 0x32 ? R[S2] : (uint32_t)-1;
    out:
        SPARE(COMPILED);
        return frame_out(0x68, 0x50, 5);
    default:
        return leave_it(pc);
    }
}

/* A word anywhere, as the original reads it with its two halves of an unaligned load. */
static uint32_t word_at(uint32_t a) { return mem_r8(a) | mem_r8(a + 1) << 8 | mem_r8(a + 2) << 16 | (uint32_t)mem_r8(a + 3) << 24; }

/* Starts a sound for the object a0: a1 says which (the entry's name, or a pointer to one, asked of the entry link function;
 * with its bit 0 set the usual record's own link stays) and a2 how loud (in 16384ths of the level's effects volume, at
 * gp + 0x278). Takes a voice (8003359C), copies the usual record into it, makes its volume (slowly, when the record's
 * flag 6 asks), sets where it is from the owner (and the camera's view of it), asks the library to play it from the
 * start with what the record says (80051F54, 80051274, and 80051714 for a key unless flags 4 or 18 forbid) and
 * answers the number it is known by (the counter at gp + 0x270, one more each time), or -0x63 when there is no sound at all (the
 * game's switch at +0xE8 off, or the object is not one the level asks to hear), no voice or no such entry. The usual
 * record is set up again before it answers either way (USA 80033864). */
uint32_t sound_started(uint32_t pc)
{
    uint32_t v, w, vol, t;
    switch (pc) {
    case 0:
        frame_in(0x80, 0x60, 6);
        R[S4] = R[A0]; R[S3] = R[A1]; R[S5] = R[A2];
        if (!r32(GAME + 0xE8)) goto fail;
        if (!(r32(GAME + 0x84) & 0x1000) && !(r32(R[S4] + 0x100) & 0x40000)) goto fail;
        DEAD(NO_V0);
        CALL(8003359C, 0, 800338D4);
        R[S2] = R[V0];
        if ((int32_t)R[S2] <= 0) goto fail;
        R[S0] = SOUNDS + R[S2] * RECORD;
        if (R[S3] & 1) R[S3] &= ~1u;
        else {
            R[S1] = 0x80070000u;
            R[A0] = USUAL; R[A1] = R[S3]; R[A2] = R[S4];
            DEAD(NO_V0);
            CALL(80033760, 3, 8003391C);
            R[S3] = R[V0];
            if (R[S3] == (uint32_t)-0xE) goto fail;
            v = r32(USUAL);
            if ((v >> 15 & 7) != 0) w32(USUAL, v | 0x40000);
        }
        for (v = 0; v < 0x4C; v += 4) w32(R[S0] + 4 + v, r32(USUAL + v));
        vol = (uint32_t)((int32_t)((uint32_t)R[S5] * (uint32_t)i16(R[GP] + 0x278)) >> 14);
        mem_w16(R[S0] + 0x1E, vol);
        if (r32(R[S0] + 4) >> 6 & 1)
            w32(R[S0] + 0x44, (uint32_t)quotient(i16(R[S0] + 0x3C) - (int32_t)(int16_t)vol, (int32_t)r32(R[S0] + 0x40)));
        R[S1] = 1;
        if (r32(R[S0] + 0xC) == 1) w32(R[S0] + 0xC, R[S4]);
        w = r32(R[S0] + 0xC);
        if (w) {
            w32(R[S0] + 0x30, r32(w + 0x60)); w32(R[S0] + 0x34, r32(w + 0x64)); w32(R[S0] + 0x38, r32(w + 0x68));
            R[A0] = w + 0x60; R[A1] = R[SP] + 0x50; R[A2] = 1;
            place_for_camera();
            w32(R[S0] + 0x24, r32(R[SP] + 0x50)); w32(R[S0] + 0x28, r32(R[SP] + 0x54)); w32(R[S0] + 0x2C, r32(R[SP] + 0x58));
        }
        DEAD(NO_V0);
        CALL(80033050, 0, 80033A7C);
        w32(R[S0] + 4, (r32(R[S0] + 4) & 0xFE07FFFFu) | (R[S2] & 0x3F) << 19);
        w32(R[SP] + 0x14, 0xFF93);
        w32(R[SP] + 0x10, R[S1] << (R[S2] & 31));
        t = mem_r8(or_low(r32(R[S0] + 0xC) + 0x120)) - 6; /* a sound may belong to no object */
        if (t < 2 || ((r32(R[S0] + 4) >> 9) & 0xF) == 0) {
            int32_t a = i16(R[S0] + 0x1E);
            v = a >= 0x3FFF ? 0x3FFF : a >= 0 ? (uint32_t)a : 0;
            mem_w16(R[SP] + 0x1A, v); mem_w16(R[SP] + 0x18, v);
            w32(R[S0] + 4, r32(R[S0] + 4) & 0xFFFFE1FFu);
        } else {
            if (r32(R[S0] + 4) >> 14 & 1) {
                R[A0] = 0x8001056Cu; R[A1] = R[S5]; R[A2] = (uint32_t)i16(R[GP] + 0x278); R[A3] = (uint32_t)i16(R[S0] + 0x1E);
                DEAD(NO_V0);
                CALL(80048110, 4, 80033B40);
            }
            R[A0] = R[S0] + 4; R[A1] = R[S0] + 0x24; R[A2] = (uint32_t)i16(R[S0] + 0x1E);
            loud_each_side();
            w32(R[SP] + 0x18, word_at(R[V0]));
        }
        t = mem_r16(R[S0] + 0x22) * r32(0x800690B4u);
        mem_w16(R[SP] + 0x24, (uint32_t)((int32_t)((int32_t)t < 0 ? t + 0xFFF : t) >> 12));
        w32(R[SP] + 0x34, 1); w32(R[SP] + 0x38, 1); w32(R[SP] + 0x3C, 3);
        w32(R[SP] + 0x2C, R[S3]);
        mem_w16(R[SP] + 0x40, 0); mem_w16(R[SP] + 0x42, 0); mem_w16(R[SP] + 0x44, 0); mem_w16(R[SP] + 0x46, 0);
        mem_w16(R[SP] + 0x48, 0xF);
        R[A0] = R[SP] + 0x10;
        DEAD(NO_V0);
        CALL(80051F54, 1, 80033BC8);
        R[A0] = r32(R[S0] + 4) >> 13 & 1; R[A1] = r32(R[SP] + 0x10);
        DEAD(NO_V0);
        CALL(80051274, 2, 80033BDC);
        if (!(r32(R[S0] + 4) & 0x40010)) {
            R[A0] = 1; R[A1] = r32(R[SP] + 0x10);
            DEAD(NO_V0);
            CALL(80051714, 2, 80033C00);
        }
        v = r32(R[GP] + 0x270) + 1;
        w32(R[S0], v);
        w32(R[GP] + 0x270, v);
        w32(R[S0] + 4, r32(R[S0] + 4) | 8);
        R[V0] = v;
        goto out;
    fail:
        DEAD(NO_V0);
        CALL(80033050, 0, 80033C2C);
        R[V0] = (uint32_t)-0x63;
    out:
        SPARE(COMPILED);
        return frame_out(0x80, 0x60, 6);
    default:
        return leave_it(pc);
    }
}
