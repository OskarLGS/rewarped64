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
 * ponytail: no reverb (this game leaves it off: see spu_report), no noise generator, no pitch modulation, no volume sweeps, no
 * chip interrupt, and samples are joined by straight lines where the chip uses a
 * smoother curve. Add them when something audibly needs them. */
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
    int16_t pcm[28];               /* the block, expanded */
    int last, old, older;          /* last sample of the previous block; the filter's memory */
    int phase, level, wait;        /* envelope: phase, level 0-0x7FFF, samples until the next step */
} voice[24];
static unsigned long n_keyon, n_ended, n_uploaded;

int16_t spu_out[2 * 8192]; /* interleaved left and right, taken by the platform every frame */
int spu_out_n;

void spu_report(void)
{
    int i, on = 0;
    for (i = 0; i < 24; i++) on += voice[i].phase != OFF;
    printf("sound: %lu bytes uploaded, %lu voices started, %lu ran to their end, %d playing now\n", n_uploaded, n_keyon, n_ended, on);
    /* Not implemented, so say whether the program wanted it. This game never turns it on. */
    printf("reverb asked for: %s, voices %06X, output volume %04X %04X\n", (reg[0x1AA / 2] & 0x80) ? "yes" : "no",
           (unsigned)(reg[0x198 / 2] | (uint32_t)reg[0x19A / 2] << 16), reg[0x184 / 2], reg[0x186 / 2]);
}

static int clamp16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

static void load_block(int i)
{
    static const int f0[8] = { 0, 60, 115, 98, 122, 0, 0, 0 }, f1[8] = { 0, 0, -52, -55, -60, 0, 0, 0 };
    const uint8_t *b = sram + (voice[i].addr & (SPU_RAM - 16));
    int shift = b[0] & 15, filter = (b[0] >> 4) & 7, k;

    if (shift > 12) shift = 9;
    if (b[1] & 4) voice[i].loop = voice[i].addr;
    for (k = 0; k < 28; k++) {
        int nibble = (b[2 + k / 2] >> ((k & 1) * 4)) & 15;
        int s = (int16_t)(nibble << 12) >> shift;
        s = clamp16(s + ((voice[i].old * f0[filter] + voice[i].older * f1[filter] + 32) >> 6));
        voice[i].older = voice[i].old;
        voice[i].old = s;
        voice[i].pcm[k] = (int16_t)s;
    }
}

/* One step of the envelope. Rates are a shift and a step; slow rates wait several samples
 * between steps, exponential ones scale the step by the current level. */
static void envelope(int i)
{
    uint32_t lo = reg[i * 8 + 4], hi = reg[i * 8 + 5];
    int shift, step, exponential, cycles, v = voice[i].level;

    switch (voice[i].phase) {
    case ATTACK:  shift = (lo >> 10) & 31; step = 7 - (int)((lo >> 8) & 3); exponential = (lo >> 15) & 1; break;
    case DECAY:   shift = (lo >> 4) & 15; step = -8; exponential = 1; break;
    case SUSTAIN: shift = (hi >> 8) & 31; exponential = (hi >> 15) & 1;
                  step = (hi & 0x4000) ? -8 + (int)((hi >> 6) & 3) : 7 - (int)((hi >> 6) & 3); break;
    case RELEASE: shift = hi & 31; step = -8; exponential = (hi >> 5) & 1; break;
    default: return;
    }
    cycles = 1 << (shift > 11 ? shift - 11 : 0);
    step = step * (1 << (shift < 11 ? 11 - shift : 0));
    if (exponential && step > 0 && v > 0x6000) cycles *= 4;
    if (exponential && step < 0) step = step * v / 0x8000;
    voice[i].wait = cycles;
    v += step;
    if (v < 0) v = 0;
    if (v > 0x7FFF) v = 0x7FFF;
    voice[i].level = v;
    if (voice[i].phase == ATTACK && v >= 0x7FFF) voice[i].phase = DECAY;
    else if (voice[i].phase == DECAY && v <= (int)((lo & 15) + 1) * 0x800) voice[i].phase = SUSTAIN;
    else if (voice[i].phase == RELEASE && v == 0) voice[i].phase = OFF;
}

static int volume(uint16_t v) { return (int16_t)(v << 1); } /* 15 bits, signed, as a 16-bit factor */

void spu_tick(int samples) /* 44100 samples make a second */
{
    for (; samples > 0; samples--) {
        int left = 0, right = 0, i;
        for (i = 0; i < 24; i++) {
            uint32_t pitch = reg[i * 8 + 2] > 0x4000 ? 0x4000 : reg[i * 8 + 2]; /* 0x1000 = recorded speed */
            int k, a, b, s;
            if (voice[i].phase == OFF) continue;
            k = (int)(voice[i].pos >> 12);
            a = k ? voice[i].pcm[k - 1] : voice[i].last;
            b = voice[i].pcm[k];
            s = a + (((b - a) * (int)(voice[i].pos & 0xFFF)) >> 12);
            s = (s * voice[i].level) >> 15;
            left += (s * volume(reg[i * 8])) >> 15;
            right += (s * volume(reg[i * 8 + 1])) >> 15;
            if (--voice[i].wait <= 0) envelope(i);

            voice[i].pos += pitch;
            if (voice[i].pos >= BLOCK) { /* the block is finished: on to the next one */
                uint8_t flags = sram[(voice[i].addr + 1) & (SPU_RAM - 1)];
                voice[i].pos -= BLOCK;
                voice[i].last = voice[i].pcm[27];
                voice[i].addr = (voice[i].addr + 16) & (SPU_RAM - 1);
                if (flags & 1) {
                    endx |= 1u << i;
                    voice[i].addr = voice[i].loop;
                    if (!(flags & 2)) { voice[i].phase = OFF; voice[i].level = 0; n_ended++; }
                }
                load_block(i);
            }
        }
        left = clamp16((left * volume(reg[0x180 / 2])) >> 15);
        right = clamp16((right * volume(reg[0x182 / 2])) >> 15);
        if (spu_out_n < (int)(sizeof spu_out / sizeof spu_out[0]) - 1) { /* nobody listening: drop */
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
        voice[i].last = voice[i].old = voice[i].older = 0;
        voice[i].phase = ATTACK;
        voice[i].level = 0;
        voice[i].wait = 0;
        load_block(i);
        endx &= ~(1u << i);
        n_keyon++;
    }
}

void spu_write(uint32_t off, uint32_t v)
{
    reg[off / 2] = (uint16_t)v;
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
    for (i = 0; i < 24; i++) voice[i].phase = OFF;
}
