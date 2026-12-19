/* The sound chip, without the sound.
 *
 * The chip has 512 KB of its own memory, where the program uploads compressed samples,
 * and 24 voices. A voice is told where its sample starts and how fast to play it, then
 * switched on. Samples are stored in blocks of 16 bytes, 28 samples each; the second
 * byte of a block carries flags: 1 = this is the last block, 2 = after the last block
 * jump back to the loop point instead of stopping, 4 = the loop point is here.
 *
 * Programs watch the voices: this game waits for speech to finish before a scene goes
 * on. So even with no audio, each voice has to walk through its sample at the right
 * speed and stop at the right block. That is all this file does.
 *
 * ponytail: nothing is decoded or mixed, no reverb, no chip interrupt, and the volume
 * envelope is just "full while playing, zero when not". Real output grows from here. */
#include <stdio.h>
#include "r64.h"

enum { SPU_RAM = 0x80000, BLOCK = 28 << 12 };

static uint8_t sram[SPU_RAM];
static uint16_t reg[0x100];        /* 0x1F801C00-0x1F801DFF as 16-bit registers */
static uint32_t transfer;          /* where the next uploaded byte goes */
static uint32_t endx;              /* voices that have reached an end block */
static struct { int on; uint32_t addr, loop, pos; } voice[24];
static unsigned long n_keyon, n_ended, n_uploaded;

void spu_report(void)
{
    int i, on = 0;
    for (i = 0; i < 24; i++) on += voice[i].on;
    printf("sound: %lu bytes uploaded, %lu voices started, %lu ran to their end, %d playing now\n", n_uploaded, n_keyon, n_ended, on);
}

void spu_tick(int samples) /* 44100 samples make a second */
{
    int i;
    for (i = 0; i < 24; i++) {
        uint32_t pitch = reg[i * 8 + 2] > 0x4000 ? 0x4000 : reg[i * 8 + 2]; /* 0x1000 = one sample per sample */
        if (!voice[i].on) continue;
        voice[i].pos += pitch * (uint32_t)samples;
        while (voice[i].on && voice[i].pos >= BLOCK) {
            uint8_t flags = sram[(voice[i].addr + 1) & (SPU_RAM - 1)];
            voice[i].pos -= BLOCK;
            if (flags & 4) voice[i].loop = voice[i].addr;
            voice[i].addr = (voice[i].addr + 16) & (SPU_RAM - 1);
            if (flags & 1) {
                endx |= 1u << i;
                voice[i].addr = voice[i].loop;
                if (!(flags & 2)) { voice[i].on = 0; n_ended++; }
            }
        }
    }
}

uint32_t spu_read(uint32_t off)
{
    int v = (int)(off >> 4);
    if (off < 0x180 && (off & 0xF) == 0xC) return voice[v].on ? 0x7FFF : 0; /* current envelope volume */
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
        voice[i].on = on;
        if (!on) continue;
        voice[i].addr = voice[i].loop = (uint32_t)reg[i * 8 + 3] << 3;
        voice[i].pos = 0;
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
