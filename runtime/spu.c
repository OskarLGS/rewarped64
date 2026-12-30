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
#include <stdlib.h>
#include "r64.h"

enum { SPU_RAM = 0x80000, BLOCK = 28 << 12 };
enum { ATTACK, DECAY, SUSTAIN, RELEASE, OFF };

#ifndef SOUND_CART
uint8_t spu_ram[SPU_RAM] __attribute__((aligned(16)));
#else
/* What is looked at for every voice goes next to `voice` on the N64 (n64/data.ld): elsewhere it fell in the same places of
 * the data cache as the small variables below, and that alone was 2% of the time in level 1. */
#define BY_VOICE __attribute__((section(".bss.voice"))) __attribute__((aligned(16)))
static CartRun run_of[24] BY_VOICE; /* the stretch of memory each voice is reading, and where it ends (spu_cart.c) */
#endif
#if !defined(SOUND_CART) || !defined(N64)
#undef BY_VOICE
#define BY_VOICE
#endif
uint32_t spu_ram_at FAR_AREA;             /* where whoever mixes a list finds spu_ram (on the N64, its physical address) */
uint32_t spu_dirty_lo FAR_AREA, spu_dirty_hi FAR_AREA; /* the part of it written since the platform last looked (spu_dirty_lo >= hi: none) */
static uint16_t reg[0x100];        /* 0x1F801C00-0x1F801DFF as 16-bit registers */
static uint32_t transfer;          /* where the next uploaded byte goes */
static uint32_t endx;              /* voices that have reached an end block */
static struct { /* what every call of the quick road looks at comes first: two lines of the N64's data cache */
    uint32_t addr, loop, pos;      /* block being played, loop point, position in the block (20.12) */
    int phase, level, wait;        /* envelope: phase, level 0-0x7FFF, samples until the next step */
    int vol[2], vol_wait[2];       /* left and right volume while it sweeps */
    int out;                       /* what the voice last played, for the next voice's pitch modulation */
    int old, older;                /* the filter's memory */
    int16_t pcm[30];               /* the last sample of the previous block, then the block, expanded (and one to make whole words) */
} voice[24] __attribute__((aligned(16)));
static int main_vol[2], main_wait[2];
static int noise_level, noise_timer;
static unsigned asked;             /* extras the program has used: 1 noise, 2 pitch modulation, 4 volume sweep */
unsigned long spu_unborn;          /* voices let go before their first sample: nobody hears them */
static unsigned long n_keyon, n_ended, n_uploaded, n_over;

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
    printf("uploads over a voice that was playing: %lu\n", n_over);
    printf("reverb: %s, voices %06X, output volume %04X %04X\n", (reg[0x1AA / 2] & 0x80) ? "on" : "off",
           (unsigned)(reg[0x198 / 2] | (uint32_t)reg[0x19A / 2] << 16), reg[0x184 / 2], reg[0x186 / 2]);
    printf("samples made the quick way: %lu, sample by sample: %lu\n", spu_quick_n, spu_slow_n);
#ifdef SOUND_CART
    rec_report();
#endif
    printf("used by the program: noise %s, pitch modulation %s, volume sweeps %s\n", (asked & 1) ? "yes" : "no", (asked & 2) ? "yes" : "no", (asked & 4) ? "yes" : "no");
}

static SoundList *list;
int spu_list_n, spu_list_room; /* room: set by spu_list_start (kept next to spu_list_n: flush() reads it every stretch) */
static int env_held[24] BY_VOICE;       /* idle envelope step interval per voice (0: not idle); outside voice[] so each voice stays 112 bytes */
#ifdef N64
int spu_list_end;
#endif
unsigned long spu_list_lost;
static int resync; /* the mixer knows nothing of the voices that are playing: after a snapshot, or a list after none */

void spu_settle(void);

void spu_list_start(SoundList *l)
{
    spu_settle(); /* what is owed goes to the list it was owed to */
    if (l && !list) resync = 1;
    list = l;
#ifdef SOUND_CART
    spu_needs = 0;
    spu_list_no++;
#ifndef N64
    spu_mixed_no = spu_list_no - 4; /* already mixed; but kept as long as the N64 may need them, to see that there is room */
#endif
    { int i; for (i = 0; i < 24; i++) if (voice[i].phase != OFF) rec_still(run_of[i].place); }
#endif
    spu_list_n = 0;
    spu_list_room = LIST_STRETCHES;
}

/* Written in one go: on the N64 the list is memory the cache does not cover, where every write counts. */
static void list_add(const Stretch *s, int keep) /* keep: entries to leave free */
{
    if (spu_list_n < spu_list_room - keep) {
        list->stretch[spu_list_n++] = *s;
#ifdef N64
        if (spu_list_n == spu_list_end) list = (SoundList *)(void *)(list->stretch - spu_list_back);
#endif
    }
    else spu_list_lost++;
}

/* The mixer reads the recordings in spu_ram itself, a block at a time, as the samples it is asked for
 * need them: so a stretch can run over many blocks, and this processor never sends a block. It only has
 * to say where a voice starts and where it jumps (the end of a block that loops back). A stretch's place
 * `at` counts from the block the mixer has for that voice when it gets there; `behind` is how many
 * blocks the voice has gone on since then. While a voice is being written, its last stretch is kept
 * here (`pend`) and grown for as long as the next piece only continues it. */
static Stretch pend BY_VOICE;
static int pend_voice;     /* its voice, plus one; 0: none */
static int16_t behind[24] BY_VOICE;

static void flush(void)
{
    int i = pend_voice - 1;
    uint32_t end_pos;
    if (i < 0) return;
    list_add(&pend, 64); /* room for the ends of 64 chunks */
    end_pos = pend.at + (uint32_t)(pend.n - 1) * pend.stride;
    if (end_pos >= BLOCK)
        behind[i] = (int16_t)(behind[i] - (int)(end_pos / BLOCK)); /* the mixer is now at the block of its last sample */
    pend_voice = 0;
}

#ifdef SOUND_CART
/* A voice gets to the block at its address, by whatever way: where it can read on from there, and what it will want after. */
static void enter(int i)
{
    CartRun *r = &run_of[i];
    int hear = list && !spu_mute;
    rec_enter(voice[i].addr >> 4 & (SPU_RAM / 16 - 1), r, hear);
    if (!hear) return;
    if (!(r->flags & 1)) rec_ahead((r->last / 16 + 1) & (SPU_RAM / 16 - 1));
    else if (r->flags & 2) rec_ahead(voice[i].loop >> 4 & (SPU_RAM / 16 - 1));
}

static void after_upload(void) /* the block a voice is in stays as it is; what comes after is looked up when it gets there */
{
    int i;
    for (i = 0; i < 24; i++) if (voice[i].phase != OFF) {
        uint32_t b = voice[i].addr & (SPU_RAM - 16);
        run_of[i].place += b - run_of[i].first;
        run_of[i].first = run_of[i].last = b;
        run_of[i].flags = (uint8_t)rec_flags(b >> 4);
        if (run_of[i].round) run_of[i].round = -1;
    }
}
#endif

static void control(int i, int kind, uint32_t addr) /* kind: MIX_START, MIX_JUMP, MIX_ON (see Stretch in r64.h) */
{
    Stretch d;
    flush();
    memset(&d, 0, sizeof d);
    d.pcm = (uint32_t)i * 64; d.at = (uint32_t)kind; d.n = LIST_UNPACK;
#ifdef SOUND_CART
    (void)addr;
    addr = run_of[i].place + (voice[i].addr & (SPU_RAM - 16)) - run_of[i].first + spu_ram_at;
    if (kind != MIX_ON) { /* a voice that comes back to the start of a loop that is all in one run: many are one or two blocks long */
        uint32_t n = ((run_of[i].last - run_of[i].first) >> 4) + 1;
        run_of[i].round = kind == MIX_JUMP && run_of[i].flags == 3 && (voice[i].addr & (SPU_RAM - 16)) == run_of[i].first && voice[i].addr == voice[i].loop && n < 256 ? (int16_t)n : 0;
        d.vol[2] = run_of[i].round;
    }
#else
    addr = (addr & (SPU_RAM - 16)) + spu_ram_at; /* the chip reads the block a voice is in from a multiple of 16 */
#endif
    memcpy(d.vol, &addr, 4);
    list_add(&d, 64);
}

#define FALLEN(level, down) ((level) + (-(level) >> (down))) /* one step of an exponential fall: a part of the level, rounded up */
static int continues(const Stretch *d) /* whether d only carries on the stretch kept in pend */
{
    const Stretch *p = &pend;
    uint32_t g = p->gone + (uint32_t)p->n * p->turn, mask = (1u << (p->slow & 0x7F)) - 1;
    if (d->stride != p->stride || d->to != p->to + p->n || d->at != p->at + (uint32_t)p->n * p->stride || memcmp(d->vol, p->vol, sizeof d->vol)) return 0;
    if (d->slow != p->slow || d->down != p->down || d->fall != p->fall || d->turn != p->turn) return 0;
    if (p->slow == 15) return d->level == p->level; /* a level that stays */
#ifdef R64_FIRST_GAMES
    if (p->slow & 0x80) { /* an exponential falling one: same phase and level after the steps */
        uint32_t steps = g >> (p->slow & 0x7F), lvl = p->level;
        while (steps--) lvl = (uint32_t)FALLEN((int)lvl, p->down);
        return (g & mask) == (d->gone & mask) && lvl == d->level;
    }
#endif
    /* one that moves: the same steps at the same times */
    return (g & mask) == (d->gone & mask) && (int)p->level - (int)(g >> p->slow) * p->fall == (int)d->level - (d->gone >> p->slow) * p->fall;
}

static void piece(int i, Stretch *d) /* d.at: from the voice's block */
{
    if (pend_voice == i + 1) {
        uint32_t at = d->at;
        d->at = at + (uint32_t)behind[i] * BLOCK;
        if (continues(d)) { pend.n = (uint8_t)(pend.n + d->n); return; }
        flush();
        d->at = at;
    }
    flush();
    d->at += (uint32_t)behind[i] * BLOCK;
    pend = *d;
    pend_voice = i + 1;
}

static void moved_on(int i, int jumped) /* the voice has gone on to another block */
{
    if (!jumped) { behind[i]++; return; }
    flush();
    for (; behind[i] > 0; behind[i]--) control(i, MIX_ON, 0); /* blocks nobody heard still shape the next one */
    control(i, MIX_JUMP, voice[i].addr);
    behind[i] = 1;
}

static int clamp16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

/* Nobody listening (a test, or a platform with no sound yet): everything the program can
 * notice still happens (envelopes, voices running to their end), but nothing is mixed. */
int spu_mute;

static int sample_by_sample; /* on the slow road, which mixes here even with a list in place */

static void load_block(int i)
{
    static const int f0[8] = { 0, 60, 115, 98, 122, 0, 0, 0 }, f1[8] = { 0, 0, -52, -55, -60, 0, 0, 0 };
#ifndef SOUND_CART
    const uint8_t *b = spu_ram + (voice[i].addr & (SPU_RAM - 16));
    int shift = b[0] & 15, filter = (b[0] >> 4) & 7, k;

    if (shift > 12) shift = 9;
    if (b[1] & 4) voice[i].loop = voice[i].addr;
#else /* (the loop point: whoever calls sees to it) */
    uint8_t b[16];
    int shift, filter, k;
#endif
    /* whoever mixes a list unpacks too. ponytail: coming back from a list to the slow road, what came before
     * the block is not known here, and a voice may click once. This game never takes the slow road. */
    if (list && !sample_by_sample) return;
#ifdef SOUND_CART
    if (spu_mute) return;
    rec_block(voice[i].addr >> 4 & (SPU_RAM / 16 - 1), b);
    shift = b[0] & 15; filter = (b[0] >> 4) & 7;
    if (shift > 12) shift = 9;
#endif
    for (k = 0; k < 28; k++) {
        int nibble = (b[2 + k / 2] >> ((k & 1) * 4)) & 15;
        int s = (int16_t)(nibble << 12) >> shift;
        s = clamp16(s + ((voice[i].old * f0[filter] + voice[i].older * f1[filter] + 32) >> 6));
        voice[i].older = voice[i].old;
        voice[i].old = s;
        voice[i].pcm[k + 1] = (int16_t)s;
    }
}

/* Fast block advance on the list road: avoids calling cold load_block() when the mixer unpacks. */
#ifndef SOUND_CART
static inline void load_block_list(int i)
{
    if (spu_ram[(voice[i].addr & (SPU_RAM - 16)) + 1] & 4) voice[i].loop = voice[i].addr;
}
#endif

/* One step of a level that moves by itself, 0 to 0x7FFF. Rates are a shift and a step; slow
 * rates wait several samples between steps, exponential ones scale the step by the level. */
static int ramp(int v, int shift, int step, int exponential, int *wait)
{
    int cycles = 1 << (shift > 11 ? shift - 11 : 0);
    step = step * (1 << (shift < 11 ? 11 - shift : 0));
    if (exponential && step > 0 && v > 0x6000) { /* four times slower: in smaller steps while they can be, or further apart */
        if (shift < 10) step >>= 2;
        else if (shift == 10) step >>= 1, cycles *= 2;
        else cycles *= 4;
    }
    if (exponential && step < 0) step = step * v >> 15; /* rounded down: it always falls, by one at least */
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
    if (voice[i].phase == ATTACK && v >= 0x7FFF) { voice[i].phase = DECAY; env_held[i] = 0; }
    else if (voice[i].phase == DECAY && v <= (int)((lo & 15) + 1) * 0x800) { voice[i].phase = SUSTAIN; env_held[i] = 0; }
    else if (voice[i].phase == RELEASE && v == 0) { voice[i].phase = OFF; env_held[i] = 0; }
}

/* Most envelopes are straight lines, or lines of several stretches: a rise is one up to 0x6000 and another above, and
 * a fall that slows down as it goes is one for as long as the part it takes off, in whole numbers, is the same. How many
 * steps like the next one there are from here on (0: that is for envelope() to do, and so is the step that changes the
 * phase), how much each takes off (less than 0: it adds) and how far apart they are, 1 << slow samples. */
static int straight(int i, int *slow, int *fall)
{
    uint32_t lo = reg[i * 8 + 4], hi = reg[i * 8 + 5];
    int phase = voice[i].phase, level = voice[i].level, shift, step, exponential = 1, room, by;
    switch (phase) {
    case ATTACK: shift = (lo >> 10) & 31; step = 7 - (int)((lo >> 8) & 3); exponential = (lo >> 15) & 1; room = 0x7FFE - level; break;
    case DECAY: shift = (lo >> 4) & 15; step = -8; room = level - 1 - (int)((lo & 15) + 1) * 0x800; break;
    case SUSTAIN: shift = (hi >> 8) & 31; exponential = (hi >> 15) & 1;
        step = (hi & 0x4000) ? -8 + (int)((hi >> 6) & 3) : 7 - (int)((hi >> 6) & 3);
        room = step < 0 ? level : 0x7FFF - level; break;
    default: shift = hi & 31; step = -8; exponential = (hi >> 5) & 1; room = level - 1; break;
    }
    *slow = shift > 11 ? shift - 11 : 0;
    by = (step < 0 ? -step : step) << (shift < 11 ? 11 - shift : 0);
    if (exponential && step > 0) {
        if (level <= 0x6000) { if (room > 0x6000 + by - level) room = 0x6000 + by - level; }
        else if (shift < 10) by >>= 2;
        else if (shift == 10) by >>= 1, *slow = 1;
        else *slow += 2;
    } else if (exponential) {
        int part = (shift < 11 ? shift : 11) + 4, line;
        by = (level * -step + (1 << part) - 1) >> part;
        line = level - 1 - ((by - 1) << part) / -step + by; /* down to where the part is one less, and that step too */
        if (room > line) room = line;
    }
    *fall = step < 0 ? by : -by;
    return *slow > 7 || room < by || by <= 0 ? 0 : room / by;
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
#ifdef SOUND_CART /* there is no memory for the room's echo: silent. (No program built this way asks for it.) */
static int rv_get(uint32_t a) { (void)a; return 0; }
static void rv_put(uint32_t a, int v) { (void)a; (void)v; }
#else
static int rv_get(uint32_t a) { return (int16_t)(spu_ram[a] | spu_ram[a + 1] << 8); }
static void rv_put(uint32_t a, int v)
{
    if (!(reg[0x1AA / 2] & 0x80)) return; /* the program can freeze the buffer */
    v = clamp16(v);
    spu_ram[a] = (uint8_t)v; spu_ram[a + 1] = (uint8_t)(v >> 8);
}
#endif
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
#ifndef SOUND_CART
        uint8_t flags = spu_ram[(voice[i].addr + 1) & (SPU_RAM - 1)];
        uint32_t was = voice[i].addr;
#else
        int over = (voice[i].addr & (SPU_RAM - 16)) == run_of[i].last, jumped = 0; /* only a run's last block can have flags */
        uint8_t flags = over ? run_of[i].flags : 0;
#endif
        voice[i].pos -= BLOCK;
        voice[i].pcm[0] = voice[i].pcm[28];
        voice[i].addr = (voice[i].addr + 16) & (SPU_RAM - 1);
        if (flags & 1) {
            endx |= 1u << i;
            voice[i].addr = voice[i].loop;
            if (!(flags & 2)) { voice[i].phase = OFF; voice[i].level = 0; n_ended++; }
        }
#ifndef SOUND_CART
        if (list && voice[i].phase != OFF) moved_on(i, voice[i].addr != was + 16);
        if (list && !sample_by_sample) load_block_list(i);
        else load_block(i);
#else
        if (voice[i].phase == OFF) return;
        if (over) {
            uint32_t next = run_of[i].place + run_of[i].last - run_of[i].first + 16;
            enter(i);
            if (run_of[i].mark) voice[i].loop = voice[i].addr;
            jumped = run_of[i].place != next;
        }
        if (list) moved_on(i, jumped || run_of[i].round < 0);
        if (!list || sample_by_sample) load_block(i);
#endif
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

static int plain = -1; /* what the registers say below, worked out again after one of them is written; -1: not known */
static uint32_t playing = 0xFFFFFF; /* voices that may be playing: those not in it are not (a bit is cleared once quick() sees the voice off) */

static int quick_ok(void)
{
    int i;
    if (spu_slow || (reg[0x190 / 2] | reg[0x192 / 2])) return 0;
    if (spu_mute) return 1;
    if (plain >= 0) return plain;
    plain = 0;
    if (reg[0x194 / 2] | reg[0x196 / 2]) return 0;                               /* noise */
    if ((reg[0x1AA / 2] & 0x80) || reg[0x184 / 2] || reg[0x186 / 2]) return 0;   /* the room is being fed, or heard */
    if ((reg[0x180 / 2] | reg[0x182 / 2]) & 0x8000) return 0;
    for (i = 0; i < 24; i++) if ((reg[i * 8] | reg[i * 8 + 1]) & 0x8000) return 0; /* a gliding volume */
    return plain = 1;
}

static inline int quick_fast(void)
{
    if (plain == 1 && !spu_slow && !spu_mute) return 1;
    return quick_ok();
}

static int between(const int16_t *pcm, uint32_t at) /* the recording at a place between two of its samples */
{
    const int16_t *p = pcm + (at >> 12);
    return p[0] + (((p[1] - p[0]) * (int)(at & 0xFFF)) >> 12);
}

static int32_t quick_sum[2 * CHUNK];
static int chunk_s;       /* samples already committed into the open list chunk (0..most) */
static int v_at[24] BY_VOICE;      /* how far each voice has been advanced inside the open list chunk */

/* List-only hot path: no quick_sum loop, no spu_mute checks, 6 register args (fits in a0..a5 on N64 o64). */
static void run_voice_list(int i, int s0, int s1, int up, int sh, int first)
{
    uint32_t pitch;
    int vl, vr, s, held, room = -1;
    int16_t v0, v1, v2, v3;
    uint32_t limit;
    if (!(playing & (1u << i)) || s0 >= s1) return;
    held = env_held[i];
    pitch = reg[i * 8 + 2] > 0x4000 ? 0x4000 : reg[i * 8 + 2];
    vl = volume(reg[i * 8]); vr = volume(reg[i * 8 + 1]);
    voice[i].vol[0] = vl; voice[i].vol[1] = vr;
    v0 = (int16_t)vl; v1 = (int16_t)-(vl < 0); v2 = (int16_t)vr; v3 = (int16_t)-(vr < 0);
    for (s = s0; s < s1; ) {
        uint32_t pos = voice[i].pos;
        int len, every, slow = 0, fall = 0, gone, phase = voice[i].phase;
#ifdef R64_FIRST_GAMES
        int is_exp = 0, after = 0, down = 0;
#endif
        if (phase == OFF) { voice[i].out = 0; env_held[i] = 0; playing &= ~(1u << i); return; }
        if (room < 0) {
            uint32_t far = pos + pitch * (uint32_t)(s1 - s);
            if (far < BLOCK) room = s1 - s + 1;
#ifdef SOUND_CART
            else if (run_of[i].round > 0) room = s1 - s + 1;
#endif
            else {
#ifdef SOUND_CART
                limit = BLOCK + ((run_of[i].last - (voice[i].addr & (SPU_RAM - 16))) >> 4) * BLOCK;
#else
                uint32_t a = voice[i].addr;
                for (limit = BLOCK; limit <= far && a + 32 <= SPU_RAM && !(spu_ram[a + 1] & 1) && !(spu_ram[a + 17] & 4); a += 16) limit += BLOCK;
#endif
                if (pitch == 0x1000) room = (int)((limit - 1 - pos) >> 12);
                else room = pitch ? (int)((limit - 1 - pos) / pitch) : (s1 - s + 1);
            }
        }
        every = held;
        len = held ? room : voice[i].wait;
#ifdef R64_FIRST_GAMES
        if (!held && phase == RELEASE && reg[i * 8 + 5] & 0x20) {
            uint32_t hi = reg[i * 8 + 5];
            int shift = hi & 31;
            if (shift < 19 && voice[i].level > 0 && len > 0 && len <= (every = 1 << (shift > 11 ? shift - 11 : 0))) {
                slow = shift > 11 ? shift - 11 : 0;
                down = shift < 11 ? shift + 1 : 12;
                is_exp = 1;
                len = room < s1 - s ? room : s1 - s;
                {
                    int left = every - voice[i].wait, steps = (left + len) >> slow, k, next;
                    for (k = 0, after = voice[i].level; k < steps && (next = FALLEN(after, down)) > 0; k++) after = next;
                    if (k < steps) len = ((k + 1) << slow) - left - 1; /* the step that ends the voice is envelope()'s */
                    if (len < 1) every = is_exp = 0, len = voice[i].wait;
                }
            } else every = 0;
        } else
#endif
        if (!held) {
            int steps = straight(i, &slow, &fall);
            if (steps && len > 0 && len <= (every = 1 << slow)) len += len >= s1 - s ? 0 : steps * every - 1;
            else every = 0;
        }
        if (len > room) len = room;
        if (len > s1 - s) len = s1 - s;
        if (len < 1) len = 1;
        gone = every - voice[i].wait;
        {
            int t_to = (s + up) >> sh, t_end = (s + len + up) >> sh;
            if (t_to != t_end) {
                uint32_t at = pos;
                int level = voice[i].level, t = gone;
                Stretch d;
                if ((s + odd) & sh) at += pitch, t++;
                d.pcm = (uint32_t)i * 64; d.at = at; d.stride = (uint16_t)(pitch << sh);
                d.to = (uint8_t)(t_to + first); d.n = (uint8_t)(t_end - t_to);
                d.level = (uint16_t)level; d.slow = 15; d.down = 0; d.gone = 0; d.turn = 0; d.fall = 0; d.unused = 0;
#ifdef R64_FIRST_GAMES
                if (is_exp) {
                    int pre = t >> slow, k;
                    for (k = 0; k < pre; k++) level = FALLEN(level, down);
                    d.level = (uint16_t)level;
                    d.slow = (uint8_t)(0x80 | slow); d.down = (uint8_t)down;
                    d.gone = (uint16_t)(t & (every - 1)); d.turn = (uint16_t)(1 << sh);
                } else
#endif
                if (every && !held) { d.slow = (uint8_t)slow; d.fall = (int16_t)fall; d.gone = (uint16_t)t; d.turn = (uint16_t)(1 << sh); }
                d.vol[0] = v0; d.vol[1] = v1; d.vol[2] = v2; d.vol[3] = v3;
                piece(i, &d);
            }
        }
        s += len;
        if (!room) { step(i, pitch); held = env_held[i]; room = -1; continue; }
        room -= len;
        voice[i].pos = pos + pitch * (uint32_t)len;
        for (; voice[i].pos >= BLOCK; voice[i].pos -= BLOCK) {
            behind[i]++;
#ifdef SOUND_CART
            if (run_of[i].round > 0 && (voice[i].addr & (SPU_RAM - 16)) == run_of[i].last) { voice[i].addr = voice[i].loop; endx |= 1u << i; continue; }
#endif
            voice[i].addr += 16;
        }
        if (every) {
            gone += len;
#ifdef R64_FIRST_GAMES
            if (is_exp) voice[i].level = after;
            else
#endif
            if (!held) voice[i].level -= (gone >> slow) * fall;
            voice[i].wait = every - (gone & (every - 1));
        } else if ((voice[i].wait -= len) <= 0) {
            int level = voice[i].level;
            envelope(i);
            if (voice[i].level == level && voice[i].phase == phase) held = voice[i].wait;
            else held = 0;
        }
    }
    env_held[i] = held;
}

static void run_voice_mix(int i, int s0, int s1, int up, int sh)
{
    uint32_t pitch;
    int vl, vr, s, held = env_held[i], room = -1;
    if (!(playing & (1u << i)) || s0 >= s1) return;
    pitch = reg[i * 8 + 2] > 0x4000 ? 0x4000 : reg[i * 8 + 2];
    vl = volume(reg[i * 8]); vr = volume(reg[i * 8 + 1]);
    if (!spu_mute) { voice[i].vol[0] = vl; voice[i].vol[1] = vr; }
    for (s = s0; s < s1; ) {
        uint32_t pos = voice[i].pos;
        int len, every, slow = 0, down = 0, gone, phase = voice[i].phase;
        if (phase == OFF) { voice[i].out = 0; env_held[i] = 0; playing &= ~(1u << i); return; }
        if (room < 0) {
            uint32_t far = pos + pitch * (uint32_t)(s1 - s);
            if (far < BLOCK) room = s1 - s + 1;
            else room = pitch ? (int)((BLOCK - 1 - pos) / pitch) : (s1 - s + 1);
        }
        every = held;
        len = held ? room : voice[i].wait;
        if (!held && phase == RELEASE && !(reg[i * 8 + 5] & 0x20)) {
            int shift = reg[i * 8 + 5] & 31, steps;
            down = shift < 11 ? 14 - shift : 3;
            slow = shift > 11 ? shift - 11 : 0;
            steps = (voice[i].level - 1) >> down;
            if (shift < 19 && steps > 0 && len > 0 && len <= (every = 1 << slow)) len += steps * every - 1;
            else every = 0;
        }
        if (len > room) len = room;
        if (len > s1 - s) len = s1 - s;
        if (len < 1) len = 1;
        gone = every - voice[i].wait;
        if (!spu_mute) {
            int t_to = (s + up) >> sh, t_end = (s + len + up) >> sh;
            uint32_t at = pos, stride = pitch << sh;
            int level = voice[i].level, t = gone, x;
            const int16_t *pcm = voice[i].pcm;
            int32_t *to = quick_sum + t_to * 2, *end = quick_sum + t_end * 2;
            if ((s + odd) & sh) at += pitch, t++;
            if (every && !held) for (; to < end; to += 2, at += stride, t += 1 << sh) {
                x = between(pcm, at) * (level - (t >> slow << down)) >> 15;
                to[0] += (x * vl) >> 15;
                to[1] += (x * vr) >> 15;
            } else for (; to < end; to += 2, at += stride) {
                x = between(pcm, at) * level >> 15;
                to[0] += (x * vl) >> 15;
                to[1] += (x * vr) >> 15;
            }
        }
        s += len;
        if (!room) { step(i, pitch); held = env_held[i]; room = -1; continue; }
        room -= len;
        voice[i].pos = pos + pitch * (uint32_t)len;
        if (every) {
            gone += len;
            if (!held) voice[i].level -= gone >> slow << down;
            voice[i].wait = every - (gone & (every - 1));
        } else if ((voice[i].wait -= len) <= 0) {
            int level = voice[i].level;
            envelope(i);
            if (voice[i].level == level && voice[i].phase == phase) held = voice[i].wait;
            else held = 0;
        }
    }
    env_held[i] = held;
}

static void finish_chunk(void)
{
    int i, n = chunk_s, sh = spu_half ? 1 : 0, up = odd ? 0 : sh, first = (spu_out_n / 2) & 1;
    uint32_t m = playing;
    if (n <= 0) return;
    spu_quick_n += (unsigned long)n;
    while (m) {
        i = __builtin_ctz(m);
        m &= m - 1;
        if (v_at[i] < n) {
            if (spu_mute) run_voice_mix(i, v_at[i], n, up, sh);
            else run_voice_list(i, v_at[i], n, up, sh, first);
        }
        v_at[i] = 0;
    }
    flush();
    chunk_s = 0;
    if (spu_mute) { odd = (odd + n) & 1; return; }
    main_vol[0] = volume(reg[0x180 / 2]); main_vol[1] = volume(reg[0x182 / 2]);
    {
        int made = (n + up) >> sh;
        Stretch d;
        memset(&d, 0, sizeof d);
        d.pcm = (uint32_t)(spu_out_n / 2 - first) * 4; d.to = (uint8_t)first; d.at = (uint32_t)(first + made);
        d.vol[0] = (int16_t)main_vol[0]; d.vol[1] = (int16_t)main_vol[1];
        if (spu_out_n + 2 * (made + 1) > spu_out_max) d.at = 0; /* nobody listening: drop */
        else spu_out_n += 2 * made;
        if (made) list_add(&d, 0);
    }
    odd = (odd + n) & 1;
}

static void quick(int n)
{
    int i, s, sh = spu_half ? 1 : 0, up = odd ? 0 : sh; /* the sums of the samples made sit side by side: the one for sample s, or the next one made, is at (s + up) >> sh */
    int first = (spu_out_n / 2) & 1; /* in a list, the number of the first sum: output then always starts at a multiple of 8 bytes, as the N64 wants */

    spu_quick_n += (unsigned long)n;
    sample_by_sample = 0;
    if (list && resync) { /* ponytail: the mixer starts these blocks again with nothing before them: a voice may click once */
#ifdef SOUND_CART
        for (i = 0; i < 24; i++) if (voice[i].phase != OFF) enter(i);
#endif
        for (i = 0; i < 24; i++) if (voice[i].phase != OFF) { control(i, MIX_START, voice[i].addr); behind[i] = 1; }
        resync = 0;
    }
    if (!spu_mute && !list) memset(quick_sum, 0, (size_t)((n + sh) >> sh) * 2 * sizeof quick_sum[0]);
    for (i = 0; i < 24; i++) {
        if (!(playing & (1u << i))) continue;
        if (list && !spu_mute) { run_voice_list(i, 0, n, up, sh, first); flush(); }
        else run_voice_mix(i, 0, n, up, sh);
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
            spu_out[spu_out_n++] = mastered(quick_sum[s * 2], main_vol[0]);
            spu_out[spu_out_n++] = mastered(quick_sum[s * 2 + 1], main_vol[1]);
        }
    }
    odd = (odd + n) & 1;
}

static int echo_l, echo_r, half; /* the room's last output, held for two samples */

void spu_snap(void)
{
    int i;
    spu_settle();
    snap_tag("SPU ");
#ifdef SOUND_CART
    rec_snap();
#else
    snap_bytes(spu_ram, sizeof spu_ram);
#endif
    SNAP_ALL(reg);
    SNAP(transfer); SNAP(endx);
    for (i = 0; i < 24; i++) {
        SNAP(voice[i].addr); SNAP(voice[i].loop); SNAP(voice[i].pos); SNAP_ALL(voice[i].pcm); SNAP(voice[i].old); SNAP(voice[i].older);
        SNAP(voice[i].phase); SNAP(voice[i].level); SNAP(voice[i].wait); SNAP_ALL(voice[i].vol); SNAP_ALL(voice[i].vol_wait); SNAP(voice[i].out);
        env_held[i] = 0;
    }
    SNAP_ALL(main_vol); SNAP_ALL(main_wait); SNAP(noise_level); SNAP(noise_timer); SNAP(asked); SNAP(rv_pos); SNAP(odd);
    SNAP(sample_by_sample); SNAP(echo_l); SNAP(echo_r); SNAP(half);
#ifdef SOUND_CART
    if (snap_loading) for (i = 0; i < 24; i++) if (voice[i].phase != OFF) enter(i); /* (the loop point is as the snapshot says) */
#endif
    plain = -1; playing = 0xFFFFFF; /* worked out again */
    chunk_s = 0; memset(v_at, 0, sizeof v_at);
    resync = 1;
}

/* With a list, the samples are only owed until something could tell: the program reading what a voice
 * has done, writing what changes one, the frame ending (spu_settle). Each call goes over every voice
 * that plays, so fewer and longer calls are cheaper, and their result is the same. */
static int owed;

static void run(int samples)
{
    /* The quick road, taken whenever its result is the same as the slow one's below. */
    while (samples > 0 && quick_fast()) {
        int most = list ? (spu_half ? 256 : 128) : CHUNK; /* a list counts on no more than 128 sums at a time (n64/rsp_sound.S) */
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

void spu_settle(void)
{
    int n;
    if (chunk_s > 0) {
        int most = spu_half ? 256 : 128;
        while (owed > 0) {
            int take = owed > most - chunk_s ? most - chunk_s : owed;
            chunk_s += take; owed -= take;
            finish_chunk();
            if (!owed || !quick_fast()) break;
        }
        if (chunk_s > 0) finish_chunk();
    }
    n = owed;
    owed = 0;
    if (n) run(n);
}

/* On the list road, reading or changing one voice only needs to bring that voice up to date inside the
 * current chunk instead of cutting and flushing all 24 voices for a single owed sample. */
static void sync_voices(uint32_t mask)
{
    int most, sh, up, first;
    uint32_t m;
    if (!owed && !chunk_s) return;
    if (!list || spu_mute || resync || !quick_fast()) { spu_settle(); return; }
    most = spu_half ? 256 : 128;
    while (chunk_s + owed > most) {
        int take = most - chunk_s;
        chunk_s = most; owed -= take;
        finish_chunk();
    }
    if (owed) { chunk_s += owed; owed = 0; }
    sample_by_sample = 0;
    m = mask & playing;
    if (!m) return;
    sh = spu_half ? 1 : 0; up = odd ? 0 : sh; first = (spu_out_n / 2) & 1;
    while (m) {
        int i = __builtin_ctz(m);
        m &= m - 1;
        if (v_at[i] < chunk_s) {
            run_voice_list(i, v_at[i], chunk_s, up, sh, first);
            v_at[i] = chunk_s;
        }
    }
}

void spu_tick(int samples) /* 44100 samples make a second */
{
    if (list && quick_fast()) { owed += samples; return; }
    spu_settle();
    run(samples);
}

uint32_t spu_read(uint32_t off)
{
    int v = (int)(off >> 4);
    if (off < 0x180 && (off & 0xC) == 0xC) sync_voices(1u << v); /* what moves by itself: only this voice */
    else if (off == 0x19C || off == 0x19E) sync_voices(0xFFFFFFu);
#ifdef N64
    /* A voice just told to start is heard already. The game starts a sound and, later in the same picture, takes a voice at 0
     * for one that has ended, and lets it go. On the PSX some samples have gone by in between; here, with all of the
     * code by hand, sometimes not one, and most of the effects died before they were born (docs/06, "Sounds that died at birth"). */
    if (off < 0x180 && (off & 0xF) == 0xC && voice[v].phase == ATTACK && !voice[v].level) return 1;
#endif
    if (off < 0x180 && (off & 0xF) == 0xC) return (uint32_t)voice[v].level; /* current envelope level */
    if (off < 0x180 && (off & 0xF) == 0xE) return voice[v].loop >> 3;
    if (off == 0x19C) return endx & 0xFFFF;
    if (off == 0x19E) return endx >> 16;
    if (off == 0x1AE) return reg[0x1AA / 2] & 0x3F; /* status mirrors the low control bits; never busy */
    return reg[off / 2];
}

/* Whoever mixes a list reads the recordings later (on the N64 a frame or two): a voice that is playing
 * what is written over would be heard with the new data a little early. Counted, never seen yet. */
static void written(uint32_t at, uint32_t bytes)
{
    int i;
    if (at + bytes > SPU_RAM) at = 0, bytes = SPU_RAM;
    if (at < spu_dirty_lo) spu_dirty_lo = at;
    if (at + bytes > spu_dirty_hi) spu_dirty_hi = at + bytes;
    if (bytes > 2) for (i = 0; i < 24; i++) if (voice[i].phase != OFF && voice[i].addr - at < bytes) n_over++;
}

static void key(uint32_t bits, int on)
{
    int i;
    for (i = 0; i < 24; i++) {
        if (!(bits & (1u << i))) continue;
        if (!on) {
#ifdef KEY_LOG
            printf("LETGO %lu v%d phase %d level %d\n", hw_frames, i, voice[i].phase, voice[i].level);
#endif
            if (voice[i].phase == ATTACK && !voice[i].level) spu_unborn++;
            if (voice[i].phase != OFF) { voice[i].phase = RELEASE; voice[i].wait = 0; env_held[i] = 0; }
            continue;
        }
        voice[i].addr = voice[i].loop = (uint32_t)reg[i * 8 + 3] << 3;
        voice[i].pos = 0;
        voice[i].pcm[0] = 0; voice[i].old = voice[i].older = 0;
        voice[i].phase = ATTACK;
        playing |= 1u << i;
        v_at[i] = chunk_s;
        voice[i].level = 0;
        voice[i].wait = 0;
        env_held[i] = 0;
#ifdef SOUND_CART
        enter(i); /* the loop point: already there */
#endif
        if (list) { control(i, MIX_START, voice[i].addr); behind[i] = 1; }
        load_block(i);
#ifdef KEY_LOG
        {
            uint8_t b[16]; int k, j; uint32_t h = 0;
            for (j = 0; j < 6; j++) {
#ifdef SOUND_CART
                rec_block((voice[i].addr >> 4) + j, b);
#else
                memcpy(b, spu_ram + voice[i].addr + j * 16, 16);
#endif
                for (k = 0; k < 16; k++) h = h * 31 + b[k];
                if (b[1] & 1) break;
            }
            printf("KEY %lu v%d at %05X is %08X pitch %04X vol %04X %04X env %04X %04X\n", hw_frames, i, (unsigned)voice[i].addr, (unsigned)h, reg[i * 8 + 2], reg[i * 8], reg[i * 8 + 1], reg[i * 8 + 4], reg[i * 8 + 5]);
        }
#endif
        endx &= ~(1u << i);
        n_keyon++;
    }
}

void spu_write(uint32_t off, uint32_t v)
{
    /* Writes that change nothing the quick road does: voices to the room (heard only on the slow road, which
     * owes nothing), where the next upload goes, and starting or stopping no voice at all (this game writes
     * those every frame). Voice registers and key on/off only need those voices brought up to date inside
     * the current list chunk; anything else settles everything first. */
    if (off == 0x198 || off == 0x19A || off == 0x1A6 || (off >= 0x188 && off <= 0x18E && !(v & 0xFFFF)))
        ;
    else if (off < 0x180 && !(((off & 0xF) < 4) && (v & 0x8000)))
        sync_voices(1u << (off >> 4));
    else if (off == 0x188 || off == 0x18C)
        sync_voices(v & 0xFFFF);
    else if (off == 0x18A || off == 0x18E)
        sync_voices((v & 0xFF) << 16);
    else
        spu_settle();
    reg[off / 2] = (uint16_t)v;
    if (off < 0x180 && ((off & 0xF) == 8 || (off & 0xF) == 10)) env_held[off >> 4] = 0;
    if (off >= 0x180 || (off & 0xF) < 4) plain = -1; /* quick_ok() looks at it */
    if ((off == 0x194 || off == 0x196) && (v & 0xFFFF)) asked |= 1;
    if ((off == 0x190 || off == 0x192) && (v & 0xFFFF)) asked |= 2;
    if (((off < 0x180 && (off & 0xF) < 4) || off == 0x180 || off == 0x182) && (v & 0x8000)) asked |= 4;
    if (off < 0x180 && (off & 0xF) == 0xE) {
        voice[off >> 4].loop = (v & 0xFFFF) << 3;
#ifdef SOUND_CART
        if (run_of[off >> 4].round) run_of[off >> 4].round = -1;
#endif
    }
    else switch (off) {
    case 0x188: key(v & 0xFFFF, 1); break;
    case 0x18A: key((v & 0xFF) << 16, 1); break;
    case 0x18C: key(v & 0xFFFF, 0); break;
    case 0x18E: key((v & 0xFF) << 16, 0); break;
    case 0x1A6: transfer = (v & 0xFFFF) << 3; break;
    case 0x1A8: /* one word of sample data, written by hand */
        written(transfer & (SPU_RAM - 2), 2);
#ifdef SOUND_CART
        rec_poke(transfer & (SPU_RAM - 2), v & 0xFFFF);
        after_upload();
#else
        spu_ram[transfer & (SPU_RAM - 1)] = (uint8_t)v;
        spu_ram[(transfer + 1) & (SPU_RAM - 1)] = (uint8_t)(v >> 8);
#endif
        transfer += 2; n_uploaded += 2;
        break;
    }
}

void spu_dma(uint32_t addr, uint32_t bytes, int to_chip)
{
    uint32_t i;
    spu_settle();
    if (to_chip) written(transfer & (SPU_RAM - 1), bytes);
#ifdef SOUND_CART
    if (to_chip) {
        uint32_t at = transfer & (SPU_RAM - 1), n = bytes;
        if (at + n > SPU_RAM) fatal("sound: an upload past the end of the chip's memory");
        if (!((at | n) & 15) && !(addr & 3)) rec_upload(at >> 4, addr, 0, n >> 4);
        else { /* by whole blocks: with what the first and the last already had */
            uint32_t first = at >> 4, blocks = ((at + n + 15) >> 4) - first;
            uint8_t *b = malloc(blocks * 16 + 1);
            if (!b) fatal("no memory for an upload to the sound chip");
            if (blocks) { rec_block(first, b); rec_block(first + blocks - 1, b + (blocks - 1) * 16); }
            for (i = 0; i < n; i++) b[(at & 15) + i] = (uint8_t)mem_r8(addr + i);
            rec_upload(first, 0, b, blocks);
            free(b);
        }
        after_upload();
    } else {
        uint8_t b[16];
        for (i = 0; i < bytes; i++) { uint32_t at = (transfer + i) & (SPU_RAM - 1); if (!i || !(at & 15)) rec_block(at >> 4, b); mem_w8(addr + i, b[at & 15]); }
    }
    transfer += bytes;
#else
    for (i = 0; i < bytes; i++, transfer++) {
        if (to_chip) spu_ram[transfer & (SPU_RAM - 1)] = mem_r8(addr + i);
        else mem_w8(addr + i, spu_ram[transfer & (SPU_RAM - 1)]);
    }
#endif
    if (to_chip) n_uploaded += bytes;
}

void spu_init(void)
{
    int i;
#ifdef SOUND_CART
    rec_init();
#endif
    odd = 0; chunk_s = 0; owed = 0;
    plain = -1; playing = 0;
    for (i = 0; i < 24; i++) { voice[i].phase = OFF; env_held[i] = 0; v_at[i] = 0; }
}
