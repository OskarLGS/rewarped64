/* The sounds of the level, once a picture (USA 80034310), and the library's calls they are made with. Up to 24 sounds
 * are under way, one for each voice of the sound chip; each has a record of 0x50 bytes with what it is doing: its
 * volume or its pitch sliding, the object it comes from. Every picture those are moved on; a sound that comes from an
 * object is as loud in each ear as the object is near and to that side; and the chip is told. A sound that starts may
 * still have to be read from the disc; one that has ended is let go, or goes on with the sound that was to follow it.
 *
 * And the library's own work, sixty times a second (80057674): it plays the music, notes itself what each voice is to
 * be, and here tells the chip about all at once.
 *
 * The writes to the chip go the long way, as the original's do; checked, they are compared by reading them back. */
#include "parts.h"
#include "n_object.h"
#include "n_math.h"

enum {
    CHIP = 0x8005FEBC,          /* where the library keeps the address of the chip's registers */
    ADDRESS = 0x8005FEE0,       /* how it turns an address of the sound memory into the chip's */
    WAITING = 0x8005FF98,       /* set while the library puts what it would write aside, for later */
    PUT_ASIDE = 0x8005FF64, KEYS_ASIDE = 0x8005FF60, KEYS_ON = 0x8005FF38, KEYS = 0x8006D730, OTHERS_ASIDE = 0x8006D5A8,
};
static uint32_t chip_at(void) { return r32(CHIP); }
static uint32_t h16(uint32_t a) { return mem_r16(a); }
static uint32_t at_most(uint32_t v, uint32_t most) { return v < most ? v : most; }

/* What the chip is told of some voices (80051F54). The record: which voices; which of the things that follow, a bit each,
 * or 0 for all; and those: the two volumes, the pitch, where the sound is and where it goes back to, how it swells and
 * fades. A volume can also be one of seven ways to slide. And the pitch can be told as a note, against the one the sound was
 * recorded at (n_odd_jobs_5.c): the game never does. */
int pitch_gap_rate(void);
int reference_release_refs(void), buffer_record_of(void), page_record_of_handle(void), release_page_slot(void);

static void voices_told(uint32_t a)
{
    uint32_t which = r32(a), what = r32(a + 4), v, i;

    if (!what) what = ~0u;
    for (v = 0; v < 24; v++) {
        uint32_t reg = chip_at() + v * 16, swell, fade, x, how;
        if (!(which >> v & 1)) continue;
        if (what & 0x10) chip_w16(reg + 4, h16(a + 0x14));
        if (what & 0x40) mem_w16(0x8005FF68 + v * 2, h16(a + 0x18));
        if (what & 0x20) {
            x = h16(0x8005FF68 + v * 2); how = h16(a + 0x16);
            R[A0] = x >> 8; R[A1] = x & 0xFF; R[A2] = how >> 8; R[A3] = how & 0xFF;
            pitch_gap_rate();
            chip_w16(reg + 4, R[V0]);
        }
        for (i = 0; i < 2; i++) if (what >> i & 1) {
            x = h16(a + 8 + i * 2);
            how = what >> i & 4 ? h16(a + 0xC + i * 2) - 1 : 7;
            if (how < 7) x = (how + 8) << 12 | (x & 0x8000 ? 0 : at_most(x, 0x7F));
            else x &= 0x7FFF;
            chip_w16(reg + i * 2, x);
        }
        for (i = 0; i < 2; i++) if (what & (i ? 0x10000 : 0x80)) {
            uint32_t unit = r32(ADDRESS + 8);
            x = r32(a + 0x1C + i * 4);
            if (r32(ADDRESS) && x % unit) x = (x + unit) & ~r32(ADDRESS + 0xC);
            chip_w16(reg + (i ? 14 : 6), x >> (r32(ADDRESS + 4) & 31));
        }
        if (what & 0x20000) chip_w16(reg + 8, h16(a + 0x3A));
        if (what & 0x40000) chip_w16(reg + 10, h16(a + 0x3C));
        if (what & 0xF800) {
            swell = what & 0x20000 ? h16(a + 0x3A) : chip_r16(reg + 8);
            fade = what & 0x40000 ? h16(a + 0x3C) : chip_r16(reg + 10);
            if (what & 0x800) swell = (swell & 0xFF) | (at_most(h16(a + 0x30), 0x7F) | ((what & 0x100) && r32(a + 0x24) == 5 ? 0x80 : 0)) << 8;
            if (what & 0x1000) swell = (swell & 0xFF0F) | at_most(h16(a + 0x32), 0xF) << 4;
            if (what & 0x2000) {
                x = what & 0x200 ? r32(a + 0x28) : 0;
                fade = (fade & 0x3F) | (at_most(h16(a + 0x34), 0x7F) | (x == 1 ? 0 : x == 5 ? 0x200 : x == 7 ? 0x300 : 0x100)) << 6;
            }
            if (what & 0x4000) fade = (fade & 0xFFC0) | at_most(h16(a + 0x36), 0x1F) | ((what & 0x400) && r32(a + 0x2C) == 7 ? 0x20 : 0);
            if (what & 0x8000) swell = (swell & 0xFFF0) | at_most(h16(a + 0x38), 0xF);
            if (what & 0x9800) chip_w16(reg + 8, swell);
            if (what & 0x6000) chip_w16(reg + 10, fade);
        }
    }
}

/* Some voices start (on) or are let go (80051714); at once, or when the library gets to it. */
static void keyed(uint32_t on, uint32_t voices)
{
    uint32_t low = voices & 0xFFFF, high = voices >> 16 & 0xFF, bits = low | high << 16, at, not_yet;
    if (r32(WAITING) & 1) {
        at = KEYS + (on ? 0 : 4); not_yet = KEYS + (on ? 4 : 0);
        mem_w16(at, low); mem_w16(at + 2, high);
        w32(PUT_ASIDE, r32(PUT_ASIDE) | 1);
        at = KEYS_ASIDE;
        mem_w16(not_yet, h16(not_yet) & ~low);
        mem_w16(not_yet + 2, h16(not_yet + 2) & ~high);
    } else {
        chip_w16(chip_at() + (on ? 0x188 : 0x18C), low);
        chip_w16(chip_at() + (on ? 0x18A : 0x18E), high);
        at = KEYS_ON;
    }
    w32(at, on ? r32(at) | bits : r32(at) & ~bits);
}

/* What each voice is doing (80051EC8), a byte each: bit 0, it was told to sound; and then 1 while it is heard. */
static void voices_asked(uint32_t to)
{
    uint32_t v;
    for (v = 0; v < 24; v++) {
        uint32_t heard = chip_r16(chip_at() + v * 16 + 0xC);
        mem_w8(to + v, r32(KEYS_ON) >> v & 1 ? heard ? 1 : 3 : heard ? 2 : 0);
    }
}

/* Where a place of the world is as the camera sees it (800202CC): right, up and ahead. The coprocessor keeps the camera. */
static void seen_from_camera(uint32_t place, uint32_t out)
{
    enum { CAMERA = 0x80065CB0 };
    uint32_t i, v[3];
    for (i = 0; i < 5; i++) gte_write_any(32 + (int)i, r32(CAMERA + i * 4));
    for (i = 0; i < 3; i++) gte_write_any(37 + (int)i, r32(CAMERA - 0x40 + 0x14 + i * 4));
    for (i = 0; i < 3; i++) v[i] = (uint32_t)((i32(place + i * 4) - i32(CAMERA + 0x40 + i * 4)) >> 8);
    gte_write(0, (v[0] & 0xFFFF) | v[1] << 16); gte_write(1, v[2] & 0xFFFF);
    gte_command(0x4A480012);
    w32(out, gte_reg[25] << 8); w32(out + 4, 0 - (gte_reg[26] << 8)); w32(out + 8, gte_reg[27] << 8);
}

/* How loud in each ear (8003328C): less with the square of the distance, and more on the side it comes from. sound: its
 * record, or 0; a number in it says how far it carries. */
enum { EARS = 0x274 };
static void heard_in_each_ear(uint32_t sound, uint32_t place, int32_t loud)
{
    uint32_t far = (sound ? r32(sound) >> 9 & 15 : 5) + 6, gp = R[GP], d;
    int32_t x = i32(place) >> far, z = (int32_t)(r32(place + 8) - 0x4B000) >> far, left = loud, right = loud, part, side;

    d = (uint32_t)(((uint64_t)((int64_t)x * x) + (uint64_t)((int64_t)z * z)) >> 1);
    if ((int32_t)d > 0x7FFF) {
        side = sine_of((uint32_t)angle_of(z, x) + 0x400) + 0x1000;
        part = (int32_t)((uint32_t)loud << 15) / (int32_t)d;
        left = right = part;
        if (!r32(GAME + 0xE4)) { /* unless one ear is all there is */
            left = (int32_t)((uint32_t)part + (uint32_t)part * (uint32_t)(0x2000 - side)) >> 11;
            right = (int32_t)((uint32_t)part + (uint32_t)part * (uint32_t)side) >> 11;
        }
        left = left < loud ? left < 0 ? 0 : left : loud;
        right = right < loud ? right < 0 ? 0 : right : loud;
    }
    left = (int16_t)left; right = (int16_t)right;
    mem_w16(gp + EARS, left < 0x4000 ? left : 0x3FFF);
    mem_w16(gp + EARS + 2, right < 0x4000 ? right : 0x3FFF);
}

/* Bits 15 to 17 of what a sound is doing: how far it is on its way to the sound chip. 1: the page it is in is asked for;
 * 2: that page is to be handed to the chip; 3: it is there. */
enum { WAY = 15, NOT_THE_WAY = 0xFFFC7FFF, BRINGING = 1 << 3, WAITS = 1 << 4, NOT_HERE = 0x40000, NOBODY = 0x6396347F };

enum { SOUNDS = 0x8006C7D8, STATES = 0x8006CF58, TOLD = 0x50, SEEN = 0x90, FADE = 0x286, FADING = 0x288, FIRST = 0x28C, MUSIC = 0x8006CFDC };

uint32_t sounds_moved_on(uint32_t pc)
{
    uint32_t gp = R[GP], sp = R[SP], v, a, s, f, o, i, where;
    int32_t c, d;

    switch (pc) {
    case 0:
        frame_in(0xF8, 0xD0, 9);
        R[S0] = GAME; R[S8] = 0;
        a = r32(GAME + 0xE8); /* the volumes of the options screen, if they have been moved */
        if (a != r32(gp + 0x1A0)) {
            w32(gp + 0x1A0, a);
            R[A0] = (uint32_t)((int32_t)(((a << 14) - a) << 8) >> 16);
            CALL(80033280, 1, 80034370);
        }
        a = r32(GAME + 0xEC);
        if (a != r32(gp + 0x19C)) {
            w32(gp + 0x19C, a);
            R[A0] = (uint32_t)((int32_t)(((a << 14) - a) << 8) >> 16);
            CALL(80034B00, 1, 8003439C);
        }
        a = r32(0x80065D5C);
        if (a) {
            R[A0] = r32(a + 0x10) + 0x2E4;
            CALL(80035078, 1, 800343BC);
        }
        c = i16(gp + FADING); /* the music getting louder or softer */
        if (c) {
            d = i16(gp + FADE);
            if (c < 0 && d < -c) { mem_w16(gp + FADE, d = 0); mem_w16(gp + FADING, c = 0); }
            if (c > 0 && 0x3FFF - d < c) { mem_w16(gp + FADE, d = 0x3FFF); mem_w16(gp + FADING, c = 0); }
            d = (int16_t)(d + c);
            mem_w16(gp + FADE, d);
            R[A0] = R[A1] = (uint32_t)(d >> 7);
            CALL(80032FC8, 2, 80034444);
        }
        if (r32(0x80060888) == 1) {
            mem_w16(gp + FADING, PAL(-0x222, -0x28F));
            if (r32(gp + 0x290) && i16(gp + 0x284) >= 2 && r32(gp + 0x2A0) == 3) {
                R[A0] = MUSIC; R[A1] = 2; R[A2] = 0;
                CALL(800352FC, 3, 800344A0);
            }
        }
        if (r32(0x80060888) == ~0u) {
            mem_w16(gp + FADING, PAL(0x667, 0x7AF));
            if (r32(gp + 0x290) && i16(gp + 0x284) >= 2 && r32(gp + 0x2A0) == 3) {
                R[A0] = MUSIC; R[A1] = 3; R[A2] = 0;
                CALL(800352FC, 3, 800344FC);
            }
        }
        voices_asked(STATES);
        R[S0] = STATES;
        for (v = r32(gp + FIRST); (int32_t)v < 24; v++) {
#define VOICE_IN_REGISTERS() (R[S1] = s, R[S2] = v, R[S3] = 1, R[S4] = s - 4, R[S5] = STATES + v, R[S6] = s + 12, R[S7] = s + 0x20)
            s = SOUNDS + v * 0x50 + 4;
            f = r32(s);
            if (!(f & BRINGING)) continue;
        on_its_way:
            f = r32(s);
            a = sp + TOLD;
            i = f >> WAY & 7;
            if (i == 1 || i == 2) {
                VOICE_IN_REGISTERS();
                if (i == 1) {
                    R[A0] = R[S6]; R[A1] = 0;
                    reference_release_refs();
                    if (!R[V0]) goto known; /* not read yet */
                    R[A0] = R[S6]; R[A1] = 1; R[A2] = 0;
                    DEAD(1u << S0);
                    CALL(800142B4, 3, 800345C8);
                    v = R[S2]; s = R[S1]; a = sp + TOLD;
                    where = R[V0];
                    if ((where & 0xC0000002) == 0xC0000002) { where = where >> 2 & 0x0FFFFFFF; goto here; } /* in the chip's memory already */
                    w32(s, (r32(s) & NOT_THE_WAY) | 2 << WAY);
                }
                R[A0] = R[S6]; R[A1] = 1; R[A2] = 0;
                DEAD(1u << S0);
                CALL(800142B4, 3, 80034620);
                v = R[S2]; s = R[S1]; a = sp + TOLD;
                R[S0] = R[V0]; /* the page */
                R[A0] = r32(or_low(R[S0] + 4));
                buffer_record_of();
                o = R[V0];
                if (o) { /* it is in the chip's memory, or was last there: one user more */
                    i = h16(o + 4);
                    if (i == 1) mem_w16(o + 4, 0x14);
                    else if (((i - 0x14) & 0xFFFF) >= 2) goto known;
                    where = r32(o + 0x1C);
                    mem_w8(o + 0xF, mem_r8(o + 0xF) + 1);
                    w32(s + 0x14, o);
                    R[A0] = R[S0]; page_record_of_handle();
                    R[A0] = or_low(R[V0]); release_page_slot();
                    goto here;
                }
                R[A0] = R[S0]; page_record_of_handle();
                o = R[V0];
                i = h16(or_low(o + 4));
                if (((i - 0x14) & 0xFFFF) < 2 && h16(or_low(o + 6)) == 1) { /* asks for it to be sent */
                    mem_w16(o + 4, 10);
                    w32(o + 0x18, r32(or_low(R[S0] + 4)));
                    w32(0x80061A58, r32(0x80061A58) + 1);
                }
                goto known;
            }
            if (i == 3) {
                where = r32(r32(s + 0x14) + 0x1C);
            here: /* the chip is told where */
                w32(a + 0x1C, where);
                w32(a + 4, 0x80);
                w32(a, 1u << v);
                voices_told(a);
                f = r32(s) & NOT_THE_WAY & ~NOT_HERE;
                if (!(f & WAITS) || !h16(s + 0x1C)) { f |= WAITS; mem_w16(s + 0x1C, 1); }
                w32(s, f);
            }
        known:
            f = r32(s);
            if (f & NOT_HERE) continue;
            if (f & WAITS) { /* it starts, after so many pictures */
                i = (h16(s + 0x1C) - 1) & 0xFFFF;
                mem_w16(s + 0x1C, i);
                if (i) continue;
                w32(s, f &= ~(uint32_t)WAITS);
                keyed(1, 1u << v);
                mem_w8(STATES + v, 1);
            }
            if (mem_r8(STATES + v) == 3) { /* it came to its end */
                i = mem_r8(s + 0x18);
                if (i < 2) {
                    VOICE_IN_REGISTERS();
                    R[S0] = NOBODY;
                    if (r32(s + 0x10) == NOBODY) { /* nothing follows it */
                        R[A0] = R[S4];
                        CALL(800342B8, 1, 80034870);
                        v = R[S2]; s = R[S1];
                        goto told;
                    }
                    R[A0] = r32(s + 0x14);
                    if (R[A0]) release_page_slot();
                    R[A0] = s; R[A1] = R[S4] + 0x14; R[A2] = r32(s + 8);
                    DEAD(NO_V0);
                    CALL(80033760, 3, 80034830);
                    v = R[S2]; s = R[S1];
                    w32(s + 0x10, R[S0]);
                    if (!R[V0]) goto on_its_way;
                    a = sp + SEEN;
                    w32(a + 0x1C, R[V0]); w32(a + 4, 0x80); w32(a, 1u << v);
                    voices_told(a);
                    keyed(1, 1u << v);
                    mem_w8(STATES + v, 1);
                    a = sp + TOLD;
                    goto known;
                }
                mem_w8(s + 0x18, i - 1); /* and again, so many times */
                keyed(1, 1u << v);
                mem_w8(STATES + v, 1);
            }
            i = 0; /* what the chip has to be told */
            o = r32(s + 8);
            if (f & 0x40) {
                d = (int16_t)(h16(s + 0x1A) + h16(s + 0x40));
                mem_w16(s + 0x1A, d);
                c = i32(s + 0x3C) - 1;
                w32(s + 0x3C, c);
                if (c > 0) R[S8] = 1; else f &= ~0x40u;
                i = 3;
                if (mem_r8((o ? o : 0x80000000u) + O_KIND) - 6u < 2) { d = d < 0x3FFF ? d < 0 ? 0 : d : 0x3FFF; mem_w16(a + 8, d); mem_w16(a + 10, d); }
                else { heard_in_each_ear(s, s + 0x20, d); w32(a + 8, r32(gp + EARS)); }
            }
            if (f & 0x80) {
                d = (int32_t)((h16(s + 0x1E) + h16(s + 0x48)) & 0xFFFF);
                mem_w16(s + 0x1E, d);
                c = i32(s + 0x44) - 1;
                w32(s + 0x44, c);
                if (c > 0) R[S8] = 1; else f &= ~0x80u;
                i |= 0x10;
                mem_w16(a + 0x14, (int32_t)((uint32_t)d * r32(0x800690B4)) / 0x1000);
            }
            w32(s, f);
            if ((f >> 9 & 15) && o) {
                w32(s + 0x2C, r32(o + O_AT)); w32(s + 0x30, r32(o + O_AT + 4)); w32(s + 0x34, r32(o + O_AT + 8));
                seen_from_camera(o + O_AT, sp + SEEN);
                w32(s + 0x20, r32(sp + SEEN)); w32(s + 0x24, r32(sp + SEEN + 4)); w32(s + 0x28, r32(sp + SEEN + 8));
                i |= 3;
                heard_in_each_ear(s, s + 0x20, i16(s + 0x1A));
                w32(a + 8, r32(gp + EARS));
            }
            w32(a + 4, i);
            if (i) { w32(a, 1u << v); voices_told(a); }
        told:
            f = r32(s);
            if ((f & 1) || (!R[S8] && (f & 2))) { /* over */
                VOICE_IN_REGISTERS();
                R[A0] = s - 4;
                DEAD(1u << S0);
                CALL(800342B8, 1, 80034AB0);
                v = R[S2];
                sp = R[SP];
            }
        }
        SPARE(COMPILED | NO_V0);
        return frame_out(0xF8, 0xD0, 9);
    default:
        return leave_it(pc);
    }
}

/* The library's work (80057674). Its voices: 0x36 bytes each, and what is to be told to the chip in another two lists. */
enum { VOICES = 0x8006E076, N_VOICES = 0x8006E874, QUIET = 0x8006E734, NEWS = 0x8006E590, NEW_VALUES = 0x8006E5B0, OFF = 0x8006E778, ON = 0x8006E078, ECHO = 0x8006E07C, BATCH = 0x10 };

uint32_t music_told(uint32_t pc)
{
    uint32_t v, i, n, a, at;
    switch (pc) {
    case 0:
        frame_in(0x88, 0x68, 7);
        i = (r32(QUIET) + 1) & 15; /* which voices have been silent, in each of the last sixteen times */
        w32(QUIET, i);
        n = mem_r8(N_VOICES);
        for (a = 0, v = 0; v < n; v++) {
            uint32_t loud = chip_r16(chip_at() + v * 16 + 0xC);
            mem_w16(VOICES + v * 0x36 + 0x10, loud);
            if (!loud) a |= 1u << v;
        }
        w32(QUIET + 4 + i * 4, a);
        if (!mem_r8(0x8006E8A8)) {
            for (a = ~0u, i = 0; i < 15; i++) a &= r32(QUIET + 4 + i * 4);
            R[S2] = a; R[S3] = 2; R[S4] = 1;
            for (R[S1] = 0, R[S0] = 0; (int32_t)R[S1] < (int32_t)mem_r8(N_VOICES); R[S1]++, R[S0] += 0x36) {
                if (!(R[S2] >> (R[S1] & 31) & 1)) continue;
                if (mem_r8(VOICES + R[S0] + 0x27) == 2) {
                    R[A0] = 0; R[A1] = 0xFFFFFF;
                    CALL(80057AB0, 2, 800577D8);
                }
                mem_w8(VOICES + R[S0] + 0x27, 0);
            }
        }
        for (i = 0; i < 4; i += 2) mem_w16(ON + i, mem_r16(ON + i) & ~mem_r16(OFF + i));
        for (R[S1] = 0, R[S0] = 0; R[S1] < 24; R[S1]++, R[S0] += 0x36) { /* volumes and places that slide */
            if (mem_r16(VOICES + R[S0] + 0x28)) {
                R[A0] = R[S1];
                SPARE(COMPILED | 7u << S2);
                CALL_AT(r32(0x8006E730), 1, 80057870);
            }
            if (mem_r16(VOICES + R[S0] + 0x34)) {
                R[A0] = R[S1];
                SPARE(COMPILED | 7u << S2);
                CALL_AT(r32(0x8006E5A8), 1, 8005789C);
            }
        }
        for (v = 0; v < 24; v++) {
            n = mem_r8(NEWS + v);
            a = R[SP] + BATCH; at = NEW_VALUES + v * 16;
            w32(a, 1u << v);
            i = 0;
            if (n & 1) { i = 3; mem_w16(a + 8, mem_r16(at)); mem_w16(a + 10, mem_r16(at + 2)); }
            if (n & 4) { i |= 0x10; mem_w16(a + 0x14, mem_r16(at + 4)); }
            if (n & 8) { i |= 0x80; w32(a + 0x1C, mem_r16(at + 6) << 3); }
            if (n & 16) { i |= 0x60000; mem_w16(a + 0x3A, mem_r16(at + 8)); mem_w16(a + 0x3C, mem_r16(at + 10)); }
            w32(a + 4, i);
            if (i) voices_told(a);
            mem_w8(NEWS + v, 0);
        }
        keyed(0, mem_r16(OFF) | mem_r8(OFF + 2) << 16);
        keyed(1, mem_r16(ON) | mem_r8(ON + 2) << 16);
        v = mem_r16(ECHO) | mem_r8(ECHO + 2) << 16; /* the voices that echo (80051274) */
        if (r32(WAITING) & 1) {
            mem_w16(OTHERS_ASIDE + 0x198, v); mem_w16(OTHERS_ASIDE + 0x19A, v >> 16);
            w32(PUT_ASIDE, r32(PUT_ASIDE) | 8);
        } else { chip_w16(chip_at() + 0x198, v); chip_w16(chip_at() + 0x19A, v >> 16); }
        w32(OFF, 0);
        w32(ON, 0);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x88, 0x68, 7);
    default:
        return leave_it(pc);
    }
}

int voice_attributes(void) { voices_told(R[A0]); SPARE(COMPILED | NO_V0); return 1; }
int voice_keys(void) { if (R[A0] < 2) keyed(R[A0], R[A1]); /* any other: nothing */ SPARE(COMPILED | NO_V0); return 1; }
int voice_states(void) { voices_asked(R[A0]); SPARE(COMPILED | NO_V0); return 1; }
int place_for_camera(void) { seen_from_camera(R[A0], R[A1]); R[V0] = (uint32_t)-0xFF; SPARE(COMPILED); return 1; }
int loud_each_side(void) { heard_in_each_ear(R[A0], R[A1], (int32_t)R[A2]); R[V0] = R[GP] + EARS; SPARE(COMPILED); return 1; }
