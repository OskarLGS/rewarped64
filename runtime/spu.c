/* The sound chip.
 *
 * The chip has 512 KB of its own memory, where the program uploads compressed samples,
 * and 24 voices. A voice is told where its sample starts, how fast to play it and how
 * loud, then switched on. 44,100 times a second the chip takes the next sample of every
 * voice, scales it and adds them all up into one left and one right value.
 *
 * Samples are stored in blocks of 16 bytes holding 28 samples of 4 bits each. The first
 * byte says how to expand them: a shift and one of five prediction filters, each sample
 * being a small correction to a guess made from the two before it. The second byte has
 * flags: 1 = last block, 2 = after the last block go back to the loop point instead of
 * stopping, 4 = the loop point is here.
 *
 * Loudness over time follows an envelope: attack (rise), decay (fall to a level),
 * sustain (hold or drift) and, after the voice is switched off, release (fade out).
 * Programs read the envelope to know whether a voice is still busy; this game waits
 * for speech that way.
 *
 * Three extras, each switched on per voice: noise (the voice plays a hiss made by a
 * shift register in place of its sample), pitch modulation (the voice before it bends
 * this one's speed, for vibrato and sirens) and volume sweeps (a volume that glides by
 * itself, at a rate, where normally it is a fixed number).
 *
 * ponytail: no chip interrupt, and samples are joined by straight lines where the chip
 * uses a smoother curve. Add them when something audibly needs them. */
#include <stddef.h>
#include <stdio.h>
#include "r64.h"

enum { SPU_RAM = 0x80000, BLOCK = 28 << 12 };
enum { ATTACK, DECAY, SUSTAIN, RELEASE, OFF };

static uint8_t sram[SPU_RAM];
static uint16_t reg[0x100];        /* 0x1F801C00-0x1F801DFF as 16-bit registers */
static uint32_t transfer;          /* where the next uploaded byte goes */
static uint32_t endx;              /* voices that have reached an end block */
static struct {
    uint32_t addr, loop, pos;      /* block being played, loop point, position in the block (20.12) */
    int16_t pcm[30];               /* the last sample of the previous block, then the block, expanded (and one to make whole words) */
    int old, older;                /* the filter's memory */
    int phase, level, wait;        /* envelope: phase, level 0-0x7FFF, samples until the next step */
    int vol[2], vol_wait[2];       /* left and right volume while it sweeps */
    int out;                       /* what the voice last played, for the next voice's pitch modulation */
} voice[24];
static int main_vol[2], main_wait[2];
static int noise_level, noise_timer;
static unsigned asked;             /* extras the program has used: 1 noise, 2 pitch modulation, 4 volume sweep */
static unsigned long n_keyon, n_ended, n_uploaded;

unsigned long spu_quick_n, spu_slow_n; /* samples taken by each road */
#ifdef R64_SMALL
enum { OUT_HERE = 2 * 1024 }; /* a frame is 368 pairs there (spu_half) */
#else
enum { OUT_HERE = 2 * 8192 };
#endif
static int16_t out_here[OUT_HERE] __attribute__((aligned(16)));
int16_t *spu_out = out_here; /* interleaved left and right, taken by the platform every frame */
int spu_out_n, spu_out_max = OUT_HERE;

void spu_report(void)
{
    int i, on = 0;
    for (i = 0; i < 24; i++) on += voice[i].phase != OFF;
    printf("sound: %lu bytes uploaded, %lu voices started, %lu ran to their end, %d playing now\n", n_uploaded, n_keyon, n_ended, on);
    printf("reverb: %s, voices %06X, output volume %04X %04X\n", (reg[0x1AA / 2] & 0x80) ? "on" : "off",
           (unsigned)(reg[0x198 / 2] | (uint32_t)reg[0x19A / 2] << 16), reg[0x184 / 2], reg[0x186 / 2]);
    printf("samples made the quick way: %lu, sample by sample: %lu\n", spu_quick_n, spu_slow_n);
    printf("used by the program: noise %s, pitch modulation %s, volume sweeps %s\n", (asked & 1) ? "yes" : "no", (asked & 2) ? "yes" : "no", (asked & 4) ? "yes" : "no");
}

static SoundList *list;
int spu_list_n;
unsigned long spu_list_lost;

void spu_list_start(SoundList *l)
{
    list = l;
    spu_list_n = 0;
}

/* Written in one go: on the N64 the list is memory the cache does not cover, where every write counts. */
static void list_add(const Stretch *s, int keep) /* keep: entries to leave free */
{
    if (spu_list_n < LIST_STRETCHES - keep) list->stretch[spu_list_n++] = *s;
    else spu_list_lost++;
}

static int clamp16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

/* Nobody listening (a test, or a platform with no sound yet): everything the program can
 * notice still happens (envelopes, voices running to their end), but nothing is mixed. */
int spu_mute;

static int sample_by_sample; /* on the slow road, which mixes here even with a list in place */

static void load_block(int i, int starts)
{
    static const int f0[8] = { 0, 60, 115, 98, 122, 0, 0, 0 }, f1[8] = { 0, 0, -52, -55, -60, 0, 0, 0 };
    const uint8_t *b = sram + (voice[i].addr & (SPU_RAM - 16));
    int shift = b[0] & 15, filter = (b[0] >> 4) & 7, k;

    if (shift > 12) shift = 9;
    if (b[1] & 4) voice[i].loop = voice[i].addr;
    if (list) { /* whoever mixes unpacks too */
        Stretch d;
        memset(&d, 0, sizeof d);
        d.pcm = (uint32_t)i * 64; d.at = (uint32_t)starts; d.n = LIST_UNPACK;
        memcpy((uint8_t *)&d + offsetof(Stretch, vol), b, 16); /* a copy: the program may write over it before it is mixed */
        list_add(&d, 64);
        /* ponytail: coming back from a list to the slow road, what came before the block is not known here, and a voice
         * may click once. This game never takes the slow road. */
        if (!sample_by_sample) return;
    }
    for (k = 0; k < 28; k++) {
        int nibble = (b[2 + k / 2] >> ((k & 1) * 4)) & 15;
        int s = (int16_t)(nibble << 12) >> shift;
        s = clamp16(s + ((voice[i].old * f0[filter] + voice[i].older * f1[filter] + 32) >> 6));
        voice[i].older = voice[i].old;
        voice[i].old = s;
        voice[i].pcm[k + 1] = (int16_t)s;
    }
}

/* One step of a level that moves by itself, 0 to 0x7FFF. Rates are a shift and a step; slow
 * rates wait several samples between steps, exponential ones scale the step by the level. */
static int ramp(int v, int shift, int step, int exponential, int *wait)
{
    int cycles = 1 << (shift > 11 ? shift - 11 : 0);
    step = step * (1 << (shift < 11 ? 11 - shift : 0));
    if (exponential && step > 0 && v > 0x6000) cycles *= 4;
    if (exponential && step < 0) step = step * v / 0x8000;
    *wait = cycles;
    v += step;
    return v < 0 ? 0 : v > 0x7FFF ? 0x7FFF : v;
}

static void envelope(int i)
{
    uint32_t lo = reg[i * 8 + 4], hi = reg[i * 8 + 5];
    int shift, step, exponential, v;

    switch (voice[i].phase) {
    case ATTACK:  shift = (lo >> 10) & 31; step = 7 - (int)((lo >> 8) & 3); exponential = (lo >> 15) & 1; break;
    case DECAY:   shift = (lo >> 4) & 15; step = -8; exponential = 1; break;
    case SUSTAIN: shift = (hi >> 8) & 31; exponential = (hi >> 15) & 1;
                  step = (hi & 0x4000) ? -8 + (int)((hi >> 6) & 3) : 7 - (int)((hi >> 6) & 3); break;
    case RELEASE: shift = hi & 31; step = -8; exponential = (hi >> 5) & 1; break;
    default: return;
    }
    voice[i].level = v = ramp(voice[i].level, shift, step, exponential, &voice[i].wait);
    if (voice[i].phase == ATTACK && v >= 0x7FFF) voice[i].phase = DECAY;
    else if (voice[i].phase == DECAY && v <= (int)((lo & 15) + 1) * 0x800) voice[i].phase = SUSTAIN;
    else if (voice[i].phase == RELEASE && v == 0) voice[i].phase = OFF;
}

/* The sum of all voices under the main volume. In 64 bits: many loud voices together pass what 32 hold,
 * and the product would come out with the wrong sign, a click where there should be a loud note. */
static int16_t mastered(int sum, int vol) { int64_t v = ((int64_t)sum * vol) >> 15; return (int16_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }

static int volume(uint16_t v) { return (int16_t)(v << 1); } /* 15 bits, signed, as a 16-bit factor */

/* A volume register is either a fixed volume or, with its top bit set, a sweep: the volume
 * glides up or down at a rate, and can be flipped in sign. *level is the gliding value. */
static int swept(uint16_t r, int *level, int *wait)
{
    if (!(r & 0x8000)) return *level = volume(r);
    if (*level < 0) *level = -*level;
    if (--*wait <= 0) *level = ramp(*level, (r >> 2) & 31, (r & 0x2000) ? -8 + (r & 3) : 7 - (r & 3), (r >> 14) & 1, wait);
    return (r & 0x1000) ? -*level : *level;
}

static int noise(void) /* one hiss for all voices: a 16-bit shift register stepped at a programmable rate */
{
    noise_timer -= 4 + ((reg[0x1AA / 2] >> 8) & 3);
    if (noise_timer < 0) {
        int span = 0x20000 >> ((reg[0x1AA / 2] >> 10) & 15);
        noise_level = (noise_level << 1 | (((noise_level >> 15) ^ (noise_level >> 12) ^ (noise_level >> 11) ^ (noise_level >> 10) ^ 1) & 1)) & 0xFFFF;
        noise_timer += span;
        if (noise_timer < 0) noise_timer += span;
    }
    return (int16_t)noise_level;
}

/* Reverb: the echo of a room. The chip keeps the recent past of the sound in a ring buffer
 * at the top of its own memory and builds the echo out of it in three steps: reflections
 * off the walls (the sound fed back into the buffer, a little duller every time), a comb
 * filter (four copies of the past at different delays added together), and two all-pass
 * filters that smear the result. Every delay and every strength is a register, so each
 * program has its own room. It works at half the sample rate.
 * Checked only by test_spu.c (an echo appears, and dies away), not against a console:
 * this game never switches it on. */
enum { dAPF1, dAPF2, vIIR, vCOMB1, vCOMB2, vCOMB3, vCOMB4, vWALL, vAPF1, vAPF2, mLSAME, mRSAME, mLCOMB1, mRCOMB1,
       mLCOMB2, mRCOMB2, dLSAME, dRSAME, mLDIFF, mRDIFF, mLCOMB3, mRCOMB3, mLCOMB4, mRCOMB4, dLDIFF, dRDIFF,
       mLAPF1, mRAPF1, mLAPF2, mRAPF2, vLIN, vRIN };
#define RV(name) reg[0x1C0 / 2 + (name)]

static uint32_t rv_pos; /* the ring buffer's current position, in bytes from its base */

static uint32_t rv_addr(uint32_t offset, int back) /* a register's place in the ring; offsets are in units of 8 bytes */
{
    uint32_t base = (uint32_t)reg[0x1A2 / 2] << 3, size = SPU_RAM - base;
    return base + (rv_pos + ((offset << 3) % size) + size - (uint32_t)back) % size;
}
static int rv_get(uint32_t a) { return (int16_t)(sram[a] | sram[a + 1] << 8); }
static void rv_put(uint32_t a, int v)
{
    if (!(reg[0x1AA / 2] & 0x80)) return; /* the program can freeze the buffer */
    v = clamp16(v);
    sram[a] = (uint8_t)v; sram[a + 1] = (uint8_t)(v >> 8);
}
static int rv_mul(int v, uint16_t factor) { return (v * (int16_t)factor) >> 15; }

void spu_reverb(int in_l, int in_r, int *out_l, int *out_r)
{
    uint32_t size = SPU_RAM - ((uint32_t)reg[0x1A2 / 2] << 3);
    int in[2], side;

    *out_l = *out_r = 0;
    if (size < 16) return;
    in[0] = rv_mul(in_l, RV(vLIN)); in[1] = rv_mul(in_r, RV(vRIN));
    for (side = 0; side < 2; side++) {
        int same, diff, out, a1, a2;
        /* reflections: "same" feeds on its own side, "diff" on the other one */
        same = rv_get(rv_addr(RV(mLSAME + side), 2));
        rv_put(rv_addr(RV(mLSAME + side), 0), same + rv_mul(in[side] + rv_mul(rv_get(rv_addr(RV(dLSAME + side), 0)), RV(vWALL)) - same, RV(vIIR)));
        diff = rv_get(rv_addr(RV(mLDIFF + side), 2));
        rv_put(rv_addr(RV(mLDIFF + side), 0), diff + rv_mul(in[side] + rv_mul(rv_get(rv_addr(RV(dRDIFF - side), 0)), RV(vWALL)) - diff, RV(vIIR)));
        /* comb filter */
        out = rv_mul(rv_get(rv_addr(RV(mLCOMB1 + side), 0)), RV(vCOMB1)) + rv_mul(rv_get(rv_addr(RV(mLCOMB2 + side), 0)), RV(vCOMB2))
            + rv_mul(rv_get(rv_addr(RV(mLCOMB3 + side), 0)), RV(vCOMB3)) + rv_mul(rv_get(rv_addr(RV(mLCOMB4 + side), 0)), RV(vCOMB4));
        /* two all-pass filters */
        a1 = rv_get(rv_addr((uint32_t)RV(mLAPF1 + side) - RV(dAPF1), 0));
        out = clamp16(out - rv_mul(a1, RV(vAPF1)));
        rv_put(rv_addr(RV(mLAPF1 + side), 0), out);
        out = rv_mul(out, RV(vAPF1)) + a1;
        a2 = rv_get(rv_addr((uint32_t)RV(mLAPF2 + side) - RV(dAPF2), 0));
        out = clamp16(out - rv_mul(a2, RV(vAPF2)));
        rv_put(rv_addr(RV(mLAPF2 + side), 0), out);
        out = clamp16(rv_mul(out, RV(vAPF2)) + a2);
        *(side ? out_r : out_l) = (out * volume(reg[(0x184 + side * 2) / 2])) >> 15;
    }
    rv_pos = (rv_pos + 2) % size;
}


/* A voice moves on by one sample: its envelope, its place in the recording. */
static void step(int i, uint32_t pitch)
{
    if (--voice[i].wait <= 0) envelope(i);

    voice[i].pos += pitch;
    if (voice[i].pos >= BLOCK) { /* the block is finished: on to the next one */
        uint8_t flags = sram[(voice[i].addr + 1) & (SPU_RAM - 1)];
        voice[i].pos -= BLOCK;
        voice[i].pcm[0] = voice[i].pcm[28];
        voice[i].addr = (voice[i].addr + 16) & (SPU_RAM - 1);
        if (flags & 1) {
            endx |= 1u << i;
            voice[i].addr = voice[i].loop;
            if (!(flags & 2)) { voice[i].phase = OFF; voice[i].level = 0; n_ended++; }
        }
        load_block(i, 0);
    }
}

/* The quick road. The slow one below goes sample by sample and, within each, voice by voice:
 * the only order in which a voice can bend the next one, and the reverb hear them all. When
 * nothing of the kind is going on (no bending, no noise, no gliding volumes, reverb off and
 * unheard), the voices do not meet until they are added up. So each voice is taken alone
 * through all the samples, a block of its recording at a time: inside a block only its
 * envelope can change, and it says how long until it does, so the samples up to then are a
 * short loop with nothing to ask. Same output, bit for bit
 * (test_spu.c compares the two).
 * Two kinds of envelope would cut those loops to a sample or two, and this game lives in them:
 * one that has stopped moving but goes on taking steps that change nothing (two thirds of all
 * steps), and a straight fade out after the voice is let go (nearly all the rest). Their level
 * is known in advance for any sample, so they do not end a loop: see `every`.
 * With spu_half only every second sample is made: half the work, for 22,050 Hz. */
enum { CHUNK = 128 }; /* small: the sums of a chunk are gone over once per voice, and must stay in a small data cache */
int spu_slow, spu_half;
static int odd; /* with spu_half: whether the next sample is one of those left out */

static int quick_ok(void)
{
    int i;
    if (spu_slow || (reg[0x190 / 2] | reg[0x192 / 2])) return 0;
    if (spu_mute) return 1;
    if (reg[0x194 / 2] | reg[0x196 / 2]) return 0;                               /* noise */
    if ((reg[0x1AA / 2] & 0x80) || reg[0x184 / 2] || reg[0x186 / 2]) return 0;   /* the room is being fed, or heard */
    if ((reg[0x180 / 2] | reg[0x182 / 2]) & 0x8000) return 0;
    for (i = 0; i < 24; i++) if ((reg[i * 8] | reg[i * 8 + 1]) & 0x8000) return 0; /* a gliding volume */
    return 1;
}

static int between(const int16_t *pcm, uint32_t at) /* the recording at a place between two of its samples */
{
    const int16_t *p = pcm + (at >> 12);
    return p[0] + (((p[1] - p[0]) * (int)(at & 0xFFF)) >> 12);
}

static void quick(int n)
{
    static int32_t sum[2 * CHUNK];
    int i, s, sh = spu_half ? 1 : 0, up = odd ? 0 : sh; /* the sums of the samples made sit side by side: the one for sample s, or the next one made, is at (s + up) >> sh */
    int first = (spu_out_n / 2) & 1; /* in a list, the number of the first sum: output then always starts at a multiple of 8 bytes, as the N64 wants */

    spu_quick_n += (unsigned long)n;
    sample_by_sample = 0;
    if (!spu_mute && !list) memset(sum, 0, (size_t)((n + sh) >> sh) * 2 * sizeof sum[0]);
    for (i = 0; i < 24; i++) {
        uint32_t pitch = reg[i * 8 + 2] > 0x4000 ? 0x4000 : reg[i * 8 + 2];
        int vl = volume(reg[i * 8]), vr = volume(reg[i * 8 + 1]);
        int held = 0;  /* once the envelope has stopped moving: how many samples apart its idle steps are */
        int room = -1; /* samples left before the one that ends the block; -1 = not worked out (a division: once per block) */
        if (!spu_mute) { voice[i].vol[0] = vl; voice[i].vol[1] = vr; }
        for (s = 0; s < n; ) {
            uint32_t pos = voice[i].pos;
            int len, every, slow = 0, down = 0, gone; /* each `every` samples (a power of two, 1 << slow) the level falls by 1 << down; every = 0: not that simple */
            if (voice[i].phase == OFF) { voice[i].out = 0; break; }
            if (room < 0) room = pitch ? (int)((BLOCK - 1 - pos) / pitch) : n;
            /* a stretch in which nothing changes: up to the end of the block or the envelope's next step */
            every = held;
            len = held ? room : voice[i].wait;
            if (!held && voice[i].phase == RELEASE && !(reg[i * 8 + 5] & 0x20)) {
                int shift = reg[i * 8 + 5] & 31, steps;
                down = shift < 11 ? 14 - shift : 3;
                slow = shift > 11 ? shift - 11 : 0;
                steps = (voice[i].level - 1) >> down; /* those that do not reach silence: the one that does is envelope()'s */
                if (shift < 19 && steps > 0 && len > 0 && len <= (every = 1 << slow)) len += steps * every - 1;
                else every = 0;
            }
            if (len > room) len = room;
            if (len > n - s) len = n - s;
            if (len < 1) len = 1;
            gone = every - voice[i].wait; /* samples since the last step */
            if (!spu_mute) {
                const int16_t *pcm = voice[i].pcm;
                int32_t *to = sum + ((s + up) >> sh) * 2, *end = sum + ((s + len + up) >> sh) * 2;
                uint32_t at = pos, stride = pitch << sh;
                int level = voice[i].level, t = gone, x;
                if ((s + odd) & sh) at += pitch, t++; /* the first of them is left out */
                if (list) {
                    Stretch d;
                    if (to == end) goto mixed;
                    d.pcm = (uint32_t)i * 64; d.at = at; d.stride = (uint16_t)stride;
                    d.to = (uint8_t)((to - sum) / 2 + first); d.n = (uint8_t)((end - to) / 2);
                    d.level = (uint16_t)level; d.slow = 15; d.down = 0; d.gone = 0; d.turn = 0; /* a level that stays */
                    if (every && !held) { d.slow = (uint8_t)slow; d.down = (uint8_t)down; d.gone = (uint16_t)t; d.turn = (uint16_t)(1 << sh); }
                    d.vol[0] = (int16_t)vl; d.vol[1] = (int16_t)-(vl < 0); d.vol[2] = (int16_t)vr; d.vol[3] = (int16_t)-(vr < 0);
                    d.unused = 0;
                    list_add(&d, 64); /* room for the ends of 64 chunks */
                } else if (every && !held) for (; to < end; to += 2, at += stride, t += 1 << sh) {
                    x = between(pcm, at) * (level - (t >> slow << down)) >> 15;
                    to[0] += (x * vl) >> 15;
                    to[1] += (x * vr) >> 15;
                } else for (; to < end; to += 2, at += stride) {
                    x = between(pcm, at) * level >> 15;
                    to[0] += (x * vl) >> 15;
                    to[1] += (x * vr) >> 15;
                }
            }
        mixed:
            s += len;
            if (!room) { step(i, pitch); room = -1; continue; } /* this sample ends the block: the slow road's own step deals with that */
            room -= len;
            voice[i].pos = pos + pitch * (uint32_t)len;
            if (every) { /* the steps passed over */
                gone += len;
                if (!held) voice[i].level -= gone >> slow << down;
                voice[i].wait = every - (gone & (every - 1));
            } else if ((voice[i].wait -= len) <= 0) { /* a step that leaves level and phase alone will do so for ever: its rules only change between calls */
                int level = voice[i].level, phase = voice[i].phase;
                envelope(i);
                if (voice[i].level == level && voice[i].phase == phase) held = voice[i].wait;
            }
        }
    }
    if (spu_mute) return;
    main_vol[0] = volume(reg[0x180 / 2]); main_vol[1] = volume(reg[0x182 / 2]);
    if (list) {
        int made = (n + up) >> sh;
        Stretch d;
        memset(&d, 0, sizeof d);
        d.pcm = (uint32_t)(spu_out_n / 2 - first) * 4; d.to = (uint8_t)first; d.at = (uint32_t)(first + made);
        d.vol[0] = (int16_t)main_vol[0]; d.vol[1] = (int16_t)main_vol[1];
        if (spu_out_n + 2 * (made + 1) > spu_out_max) d.at = 0; /* nobody listening: drop */
        else spu_out_n += 2 * made;
        if (made) list_add(&d, 0);
    } else for (s = 0; s < (n + up) >> sh; s++) {
        if (spu_out_n < spu_out_max - 1) { /* nobody listening: drop */
            spu_out[spu_out_n++] = mastered(sum[s * 2], main_vol[0]);
            spu_out[spu_out_n++] = mastered(sum[s * 2 + 1], main_vol[1]);
        }
    }
    odd = (odd + n) & 1;
}

static int echo_l, echo_r, half; /* the room's last output, held for two samples */

void spu_snap(void)
{
    int i;
    snap_tag("SPU ");
    snap_bytes(sram, sizeof sram);
    SNAP_ALL(reg);
    SNAP(transfer); SNAP(endx);
    for (i = 0; i < 24; i++) {
        SNAP(voice[i].addr); SNAP(voice[i].loop); SNAP(voice[i].pos); SNAP_ALL(voice[i].pcm); SNAP(voice[i].old); SNAP(voice[i].older);
        SNAP(voice[i].phase); SNAP(voice[i].level); SNAP(voice[i].wait); SNAP_ALL(voice[i].vol); SNAP_ALL(voice[i].vol_wait); SNAP(voice[i].out);
    }
    SNAP_ALL(main_vol); SNAP_ALL(main_wait); SNAP(noise_level); SNAP(noise_timer); SNAP(asked); SNAP(rv_pos); SNAP(odd);
    SNAP(sample_by_sample); SNAP(echo_l); SNAP(echo_r); SNAP(half);
}

void spu_tick(int samples) /* 44100 samples make a second */
{
    /* The quick road, taken whenever its result is the same as the slow one's below. */
    while (samples > 0 && quick_ok()) {
        int most = list && !spu_half ? CHUNK / 2 : CHUNK; /* a list counts on no more than 64 sums at a time */
        int n = samples > most ? most : samples;
        quick(n);
        samples -= n;
    }
    if (samples > 0) spu_slow_n += (unsigned long)samples, sample_by_sample = 1;
    for (; samples > 0; samples--) {
        uint32_t echo_on = reg[0x198 / 2] | (uint32_t)reg[0x19A / 2] << 16; /* which voices are heard in the room */
        uint32_t bent = reg[0x190 / 2] | (uint32_t)reg[0x192 / 2] << 16, hiss_on = reg[0x194 / 2] | (uint32_t)reg[0x196 / 2] << 16;
        int mute = spu_mute && !bent; /* a bent voice needs its neighbour's output */
        int left = 0, right = 0, room_l = 0, room_r = 0, i, hiss = mute ? 0 : noise();
        for (i = 0; i < 24; i++) {
            uint32_t pitch = reg[i * 8 + 2]; /* 0x1000 = recorded speed */
            int k, a, b, s, vl = 0, vr = 0;
            if (i && (bent & (1u << i))) pitch = (uint32_t)(((int)(int16_t)pitch * (voice[i - 1].out + 0x8000)) >> 15) & 0xFFFF;
            if (pitch > 0x4000) pitch = 0x4000;
            if (!mute) {
                vl = swept(reg[i * 8], &voice[i].vol[0], &voice[i].vol_wait[0]);
                vr = swept(reg[i * 8 + 1], &voice[i].vol[1], &voice[i].vol_wait[1]);
            }
            if (voice[i].phase == OFF) { voice[i].out = 0; continue; }
            if (mute) goto advance;
            k = (int)(voice[i].pos >> 12);
            a = voice[i].pcm[k];
            b = voice[i].pcm[k + 1];
            s = a + (((b - a) * (int)(voice[i].pos & 0xFFF)) >> 12);
            if (hiss_on & (1u << i)) s = hiss; /* the sample still runs underneath, and can still end the voice */
            voice[i].out = s = (s * voice[i].level) >> 15;
            left += (s * vl) >> 15;
            right += (s * vr) >> 15;
            if (echo_on & (1u << i)) { room_l += (s * vl) >> 15; room_r += (s * vr) >> 15; }
        advance:
            step(i, pitch);
        }
        if (mute) continue;
        if ((half ^= 1)) spu_reverb(clamp16(room_l), clamp16(room_r), &echo_l, &echo_r); /* ponytail: each echo sample is held for two */
        left = mastered(left + echo_l, swept(reg[0x180 / 2], &main_vol[0], &main_wait[0]));
        right = mastered(right + echo_r, swept(reg[0x182 / 2], &main_vol[1], &main_wait[1]));
        if (spu_out_n < spu_out_max - 1) { /* nobody listening: drop */
            spu_out[spu_out_n++] = (int16_t)left;
            spu_out[spu_out_n++] = (int16_t)right;
        }
    }
}

uint32_t spu_read(uint32_t off)
{
    int v = (int)(off >> 4);
    if (off < 0x180 && (off & 0xF) == 0xC) return (uint32_t)voice[v].level; /* current envelope level */
    if (off < 0x180 && (off & 0xF) == 0xE) return voice[v].loop >> 3;
    if (off == 0x19C) return endx & 0xFFFF;
    if (off == 0x19E) return endx >> 16;
    if (off == 0x1AE) return reg[0x1AA / 2] & 0x3F; /* status mirrors the low control bits; never busy */
    return reg[off / 2];
}

static void key(uint32_t bits, int on)
{
    int i;
    for (i = 0; i < 24; i++) {
        if (!(bits & (1u << i))) continue;
        if (!on) {
            if (voice[i].phase != OFF) { voice[i].phase = RELEASE; voice[i].wait = 0; }
            continue;
        }
        voice[i].addr = voice[i].loop = (uint32_t)reg[i * 8 + 3] << 3;
        voice[i].pos = 0;
        voice[i].pcm[0] = 0; voice[i].old = voice[i].older = 0;
        voice[i].phase = ATTACK;
        voice[i].level = 0;
        voice[i].wait = 0;
        load_block(i, 1);
        endx &= ~(1u << i);
        n_keyon++;
    }
}

void spu_write(uint32_t off, uint32_t v)
{
    reg[off / 2] = (uint16_t)v;
    if ((off == 0x194 || off == 0x196) && (v & 0xFFFF)) asked |= 1;
    if ((off == 0x190 || off == 0x192) && (v & 0xFFFF)) asked |= 2;
    if (((off < 0x180 && (off & 0xF) < 4) || off == 0x180 || off == 0x182) && (v & 0x8000)) asked |= 4;
    if (off < 0x180 && (off & 0xF) == 0xE) voice[off >> 4].loop = (v & 0xFFFF) << 3;
    else switch (off) {
    case 0x188: key(v & 0xFFFF, 1); break;
    case 0x18A: key((v & 0xFF) << 16, 1); break;
    case 0x18C: key(v & 0xFFFF, 0); break;
    case 0x18E: key((v & 0xFF) << 16, 0); break;
    case 0x1A6: transfer = (v & 0xFFFF) << 3; break;
    case 0x1A8: /* one word of sample data, written by hand */
        sram[transfer & (SPU_RAM - 1)] = (uint8_t)v;
        sram[(transfer + 1) & (SPU_RAM - 1)] = (uint8_t)(v >> 8);
        transfer += 2; n_uploaded += 2;
        break;
    }
}

void spu_dma(uint32_t addr, uint32_t bytes, int to_chip)
{
    uint32_t i;
    for (i = 0; i < bytes; i++, transfer++) {
        if (to_chip) sram[transfer & (SPU_RAM - 1)] = mem_r8(addr + i);
        else mem_w8(addr + i, sram[transfer & (SPU_RAM - 1)]);
    }
    if (to_chip) n_uploaded += bytes;
}

void spu_init(void)
{
    int i;
    odd = 0;
    for (i = 0; i < 24; i++) voice[i].phase = OFF;
}
