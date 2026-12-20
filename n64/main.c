/* The game's core on the N64: the translated executable and the machine around it, with
 * picture drawn by the console's graphics hardware (see draw.c), with sound and controller.
 * Text goes to the emulator's debug channel.
 *
 * The disc image and the executable are files inside the ROM (see the Makefile). */
#include <libdragon.h>
#include <system.h>
#include "r64.h"
#include "sound.h"

void draw_begin(surface_t *fb);
void draw_command(const uint32_t *words, int n, int off_x, int off_y, int clip_x, int clip_y);
void draw_written(int x, int y, int w, int h);
void draw_prepare(uint32_t *words, int corners);
void draw_prepared(const uint32_t *words, int corners, int off_x, int off_y);
void draw_wait(void);
void draw_scenes(void);
void splash(void);

static int to_debug(char *buf, unsigned int len) { fwrite(buf, 1, len, stderr); return (int)len; } /* what the runtime prints */

/* The first controller as the original machine's pad: 16 bits, a clear bit is a pressed button.
 * The stick is the original's left stick (pad_sticks): pushed halfway, the hero walks. The layout follows the hands, not the letters:
 * A jumps (the original's cross) and B, left of it, is the other main button (square).
 * ponytail: nothing is mapped to "select"; the original's two lower shoulder buttons are C left and C right. */
static uint8_t stick(int v) { v = 128 + v * 127 / 80; return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); } /* this stick's axes reach about 80 */
static uint16_t read_pad(void)
{
    joypad_inputs_t in;
    unsigned b = 0;
    joypad_poll();
    in = joypad_get_inputs(JOYPAD_PORT_1);
    pad_sticks[2] = stick(in.stick_x);
    pad_sticks[3] = stick(-in.stick_y); /* here up is positive */
    if (in.btn.start) b |= 1u << 3;
    if (in.btn.d_up) b |= 1u << 4;
    if (in.btn.d_right) b |= 1u << 5;
    if (in.btn.d_down) b |= 1u << 6;
    if (in.btn.d_left) b |= 1u << 7;
    if (in.btn.c_left) b |= 1u << 8;            /* lower left shoulder */
    if (in.btn.c_right) b |= 1u << 9;           /* lower right shoulder */
    if (in.btn.l) b |= 1u << 10;                /* upper left shoulder */
    if (in.btn.r) b |= 1u << 11;                /* upper right shoulder */
    if (in.btn.c_up) b |= 1u << 12;             /* triangle */
    if (in.btn.z || in.btn.c_down) b |= 1u << 13; /* circle */
    if (in.btn.a) b |= 1u << 14;                /* cross */
    if (in.btn.b) b |= 1u << 15;                /* square */
    return (uint16_t)~b;
}

/* The Rumble Pak has one motor that only knows on and off. The small motor of the original is also
 * on or off; the big one has a strength, which becomes a share of the frames switched on: half the
 * strength, every other frame. Called once per turn of the main loop, so nothing asked is nothing moving. */
static void vibrate(void)
{
    static unsigned owed; /* of the big motor's strength, what the frames switched on so far have not given */
    static uint8_t before[2];
    int on = 0;
    if (memcmp(before, pad_motors, 2)) {
        memcpy(before, pad_motors, 2);
        debugf("vibration, frame %lu: small %u, big %u; Rumble Pak %s\n", hw_frames, before[0], before[1], !joypad_get_rumble_supported(JOYPAD_PORT_1) ? "missing" : joypad_get_rumble_active(JOYPAD_PORT_1) ? "on" : "off"); /* for a script, which feels nothing */
    }
    if (!pad_motors[1]) owed = 0;
    else if ((owed += pad_motors[1]) >= 255) { owed -= 255; on = 1; }
    on |= pad_motors[0];
    if (joypad_get_rumble_supported(JOYPAD_PORT_1) && joypad_get_rumble_active(JOYPAD_PORT_1) != on) joypad_set_rumble_active(JOYPAD_PORT_1, on);
}

/* Saved games. The cartridge has 128 KB of memory that keeps its contents without power (declared
 * in the Makefile, N64_ROM_SAVETYPE), exactly the size of one of the original's memory cards: so
 * it holds the card as it is, sector by sector. */
enum { SAVE_MEMORY = 0x08000000, CARD_SECTOR = 128, CARD_SECTORS = 1024 };
static uint8_t sector_buf[CARD_SECTOR] __attribute__((aligned(16))); /* the cartridge's port copies whole cache lines */
static void save_sector(unsigned sector, const uint8_t *data)
{
    memcpy(sector_buf, data, CARD_SECTOR);
    data_cache_hit_writeback(sector_buf, CARD_SECTOR);
    dma_write_raw_async(sector_buf, SAVE_MEMORY + sector * CARD_SECTOR, CARD_SECTOR);
    dma_wait();
}
static void load_sector(unsigned sector)
{
    data_cache_hit_writeback_invalidate(sector_buf, CARD_SECTOR);
    dma_read_raw_async(sector_buf, SAVE_MEMORY + sector * CARD_SECTOR, CARD_SECTOR);
    dma_wait();
}
static void open_saves(void)
{
    volatile uint32_t *pi = (volatile uint32_t *)0xA4600000;
    unsigned i, used = 0;
    pi[9] = 5; pi[10] = 12; pi[11] = 13; pi[12] = 2; /* how slow that memory is, against the rest of the cartridge */
    card_open(0); /* an empty card */
    load_sector(0);
    if (sector_buf[0] == 'M' && sector_buf[1] == 'C') {
        for (i = 0; i < CARD_SECTORS; i++) { load_sector(i); card_write_sector(i, sector_buf); }
        for (i = 1; i <= 15; i++) used += card_sector_ptr(i)[0] == 0x51;
        debugf("save memory: a card with %u files\n", used);
    } else {
        for (i = 0; i < CARD_SECTORS; i++) save_sector(i, card_sector_ptr(i));
        load_sector(0);
        debugf("save memory: new card, %s\n", sector_buf[0] == 'M' ? "written" : "NOT KEPT: this cartridge has no such memory");
    }
    card_written = save_sector;
}

#ifdef PROFILE
/* Where the console's time goes: a timer looks, 2,500 times a second, at which instruction was
 * running, and counts per 32 bytes of program (the compiler starts functions at multiples of 32:
 * with coarser steps the start of one function was charged to the one before it, docs/06).
 * Printed once; tools/n64prof.py names the functions.
 * Build with EXTRA="-DPROFILE=1200" to watch the 60 frames from frame 1200. */
enum { PROF_N = 0x10000 }; /* 2 MB of program; the last one counts everything above */
static uint16_t prof[PROF_N];
static volatile int prof_on;
static void prof_tick(int ovfl) { (void)ovfl; if (prof_on) { uint32_t i = ((uint32_t)C0_EPC() - 0x80000400u) >> 5; prof[i < PROF_N ? i : PROF_N - 1]++; } }
#endif

int main(void)
{
    static stdio_t out = { 0, to_debug, 0 };
    unsigned long flips = 0, frames_then = 0;
    uint32_t then;
    surface_t *fb;
    uint32_t t_run = 0, t_show = 0, t;
    uint16_t pad_before = 0xFFFF;
    FILE *rec;
    int dumped = 0;
    extern uint32_t draw_stat[6];

    debug_init_isviewer();
    hook_stdio_calls(&out);
    debugf("rewarped64: %d MB\n", get_memory_size() >> 20);
    if (dfs_init(DFS_DEFAULT_LOCATION) != DFS_ESUCCESS) { debugf("no files in the ROM\n"); for (;;) {} }
    joypad_init();
    splash(); /* stays there when the console lacks the memory: nothing below would work */
#ifndef BUFFERS
#define BUFFERS 3 /* one on screen, one waiting for the screen's next turn, one to draw in: with two, every picture waited for that turn */
#endif
    display_init(RESOLUTION_512x240, DEPTH_16_BPP, BUFFERS, GAMMA_NONE, FILTERS_DISABLED);
    rdpq_init();

#ifndef NATIVE
#define NATIVE 1 /* -DNATIVE=0: the game's own routines, to measure what ours gain */
#endif
    native_on = NATIVE; /* our own drawing routines instead of the game's, where there are any */
    gpu_draw = draw_command;
    gpu_written = draw_written;
#ifndef NO_SCENES /* the scenery's geometry by the main processor, as before */
    draw_scenes();
#endif
#ifndef NO_PREPARE
    gpu_prepare = draw_prepare;
    gpu_prepared = draw_prepared;
#endif
    audio_init(22050, 4);
    spu_half = 1; /* every second sample: half the mixing, and the console's output is no finer than that anyway */
    cd_open("rom:/disc.bin");
    rec = fopen("rom:/pad.rec", "rb"); /* empty unless the ROM was built with REC= */
    open_saves();
    guest_map();
    kernel_init();
    spu_init();
#if defined SOUND_CHECK && !defined SOUND_RSP
#define SOUND_RSP
#endif
#ifdef SOUND_RSP /* mixed by the second processor: the same sound, but slower today, since the triangles already keep it busy (docs/06) */
    sound_open();
#endif
    interp_pc = load_exe("rom:/game.exe");
#ifdef LEVEL /* go into that level file from a new game (-DLEVEL=0x23, USA; REC= one of tools/autoplay.py's), as R64_POKE in the trace */
    interp_poke[0] = 0x80014BC8; interp_poke[1] = 5; interp_poke[2] = LEVEL; interp_poke[3] = 1;
#endif
    draw_begin(fb = display_get());
    then = get_ticks_ms();
    while (interp_pc != RETURN_TO_HOST) {
        unsigned long frame = hw_frames;
        { /* a recording plays the plain pad it was made with (-DREC_DUALPAD: the one with motors, as R64_DUALPAD in the trace) */
            int lo = rec ? getc(rec) : EOF, hi = rec ? getc(rec) : EOF;
            pad_buttons = hi == EOF ? read_pad() : (uint16_t)(lo | hi << 8);
#ifndef REC_DUALPAD
            pad_kind = hi == EOF;
#else
            pad_kind = 1;
#endif
        }
        if (pad_buttons != pad_before) debugf("pad %04X\n", pad_before = pad_buttons); /* for a script: what the game is being told */
#ifdef LEVEL
        interp_compiled = !interp_poke[0]; /* the place is waited for in the interpreter */
#endif
        interp_stop = 0;
        t = C0_COUNT();
        while (hw_frames == frame && interp_pc != RETURN_TO_HOST) interp_run(interp_pc, ~0ull);
        t_run += C0_COUNT() - t;
        vibrate();
        /* The frame's sound. While the game runs slower than the real thing there is not enough of it,
         * and it comes out in bursts with silence between: nothing to do about that but run faster. */
#ifdef SOUND_RSP
        sound_frame();
#else
        {
            int i, taken = audio_push(spu_out, spu_out_n / 2, false);
            for (i = 0; i < spu_out_n; i++) if (abs(spu_out[i]) > sound_peak) sound_peak = abs(spu_out[i]);
            sound_made += (unsigned)spu_out_n / 2; sound_taken += (unsigned)taken;
            spu_out_n = 0;
        }
#endif
        t = C0_COUNT();
        if (gpu_flips != flips) { /* the game shows the buffer it has just drawn: so do we */
            flips = gpu_flips;
            if (flips % 30 == 0) { /* now and then, look at what was drawn: lit pixels, for a script that cannot see the screen */
                const uint16_t *px = fb->buffer;
                unsigned lit = 0, i;
                rdpq_detach();
                draw_wait();
                for (i = 0; i < (unsigned)(fb->stride / 2 * fb->height); i++) lit += (px[i] & 0xFFFE) != 0;
                debugf("picture %lu: %u of %u pixels lit\n", flips, lit, (unsigned)(fb->width * fb->height));
#ifdef DUMP_PICTURE /* that picture as text on the debug channel, for a script to turn into an image: -DDUMP_PICTURE=420 */
                if (hw_frames >= DUMP_PICTURE && !dumped++) { /* the first picture from that frame on */
                    unsigned x, y;
                    for (y = 0; y < fb->height; y++) {
                        static char line[512 * 4 + 1];
                        for (x = 0; x < fb->width; x++) sprintf(line + x * 4, "%04X", px[y * (fb->stride / 2) + x]);
                        debugf("px %s\n", line);
                    }
                }
#endif
                display_show(fb);
            } else rdpq_detach_show();
            while (!(fb = display_try_get())) rspq_flush(); /* not display_get: it wakes the second processor once, and that can be missed (see draw_wait) */
            draw_begin(fb);
        }
        t_show += C0_COUNT() - t;
        if (hw_frames % 60 == 0) { /* how fast, and a state number to compare with the PC (trace with R64_NODRAW=1) */
            uint32_t now = get_ticks_ms();
            debugf("frame %lu: %lu ms for 60 frames (%lu per second, 60 needed); pictures %lu\n", hw_frames, (unsigned long)(now - then),
                   (hw_frames - frames_then) * 1000ul / (unsigned long)(now - then ? now - then : 1), flips);
            /* where the time went (ms): everything the game ran, of which drawing commands; waiting to show the picture */
            debugf("  ms: game %lu (drawing %lu), showing %lu; primitives %lu, tiles converted %lu, loaded %lu, mode changes %lu\n",
                   (unsigned long)(t_run / 46875), (unsigned long)(draw_stat[0] / 46875), (unsigned long)(t_show / 46875),
                   (unsigned long)draw_stat[1], (unsigned long)draw_stat[2], (unsigned long)draw_stat[3], (unsigned long)draw_stat[4]);
#ifdef PROFILE
            if (hw_frames == PROFILE) { timer_init(); new_timer(TIMER_TICKS(397), TF_CONTINUOUS, prof_tick); prof_on = 1; } /* only now: the timer costs speed */
            if (hw_frames == PROFILE + 60) { int i; prof_on = 0; for (i = 0; i < PROF_N; i++) if (prof[i]) debugf("prof %08lX %u\n", 0x80000400ul + (unsigned long)i * 32, prof[i]); }
#endif
            /* sound, for a script that cannot hear: samples made, how many the output took, the loudest (of 32767) */
            debugf("  sound: %u samples made, %u taken, loudest %d\n", sound_made, sound_taken, sound_peak);
            debugf("  memory accesses done the long way: %lu\n", guest_faults); /* (guest.c) many: some function talks to the hardware and the translator did not see it */
            guest_faults = 0;
            sound_made = sound_taken = 0; sound_peak = 0;
#ifdef SHOW_STATE /* to compare two builds: -DSHOW_STATE */
            { uint64_t h = state_hash(); debugf("  state %08lX%08lX\n", (unsigned long)(h >> 32), (unsigned long)h); }
#endif
            t_run = t_show = 0;
            memset(draw_stat, 0, sizeof draw_stat);
            then = now; frames_then = hw_frames;
        }
    }
    for (;;) {}
}
