/* The game's core on the N64: the translated executable and the machine around it, with
 * picture drawn by the console's graphics hardware (see draw.c), with sound and controller.
 * Text goes to the emulator's debug channel.
 *
 * The disc image and the executable are files inside the ROM (see the Makefile). */
#include <libdragon.h>
#include <system.h>
#include "r64.h"

void draw_begin(surface_t *fb);
void draw_command(const uint32_t *words, int n, int off_x, int off_y, int clip_x, int clip_y);
void draw_written(int x, int y, int w, int h);

static int to_debug(char *buf, unsigned int len) { fwrite(buf, 1, len, stderr); return (int)len; } /* what the runtime prints */

/* The first controller as the original machine's pad: 16 bits, a clear bit is a pressed button.
 * The stick counts as the direction buttons. The layout follows the hands, not the letters:
 * A jumps (the original's cross) and B, left of it, is the other main button (square).
 * ponytail: nothing is mapped to "select"; the original's two lower shoulder buttons are C left and C right. */
static uint16_t read_pad(void)
{
    joypad_inputs_t in;
    unsigned b = 0;
    joypad_poll();
    in = joypad_get_inputs(JOYPAD_PORT_1);
    if (in.btn.start) b |= 1u << 3;
    if (in.btn.d_up || in.stick_y > 40) b |= 1u << 4;
    if (in.btn.d_right || in.stick_x > 40) b |= 1u << 5;
    if (in.btn.d_down || in.stick_y < -40) b |= 1u << 6;
    if (in.btn.d_left || in.stick_x < -40) b |= 1u << 7;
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

#ifdef PROFILE
/* Where the console's time goes: a timer looks, 2,500 times a second, at which instruction was
 * running, and counts per 32 bytes of program (the compiler starts functions at multiples of 32:
 * with coarser steps the start of one function was charged to the one before it, docs/06).
 * Printed once; tools/n64prof.py names the functions.
 * Build with EXTRA="-DPROFILE=1200" to watch the 60 frames from frame 1200. */
enum { PROF_N = 0x18000 }; /* 3 MB of program; the last one counts everything above */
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
    unsigned snd_made = 0, snd_taken = 0;
    int snd_peak = 0;
    extern uint32_t draw_stat[6];

    debug_init_isviewer();
    hook_stdio_calls(&out);
    debugf("rewarped64: %d MB\n", get_memory_size() >> 20);
    if (dfs_init(DFS_DEFAULT_LOCATION) != DFS_ESUCCESS) { debugf("no files in the ROM\n"); for (;;) {} }
    display_init(RESOLUTION_512x240, DEPTH_16_BPP, 2, GAMMA_NONE, FILTERS_DISABLED);
    rdpq_init();

#ifndef NATIVE
#define NATIVE 1 /* -DNATIVE=0: the game's own routines, to measure what ours gain */
#endif
    native_on = NATIVE; /* our own drawing routines instead of the game's, where there are any */
    gpu_draw = draw_command;
    gpu_written = draw_written;
    joypad_init();
    audio_init(22050, 4);
    spu_half = 1; /* every second sample: half the mixing, and the console's output is no finer than that anyway */
    cd_open("rom:/disc.bin");
    rec = fopen("rom:/pad.rec", "rb"); /* empty unless the ROM was built with REC= */
    card_open(0);
    kernel_init();
    spu_init();
    interp_pc = load_exe("rom:/game.exe");
    draw_begin(fb = display_get());
    then = get_ticks_ms();
    while (interp_pc != RETURN_TO_HOST) {
        unsigned long frame = hw_frames;
        { int lo = rec ? getc(rec) : EOF, hi = rec ? getc(rec) : EOF; pad_buttons = hi == EOF ? read_pad() : (uint16_t)(lo | hi << 8); }
        if (pad_buttons != pad_before) debugf("pad %04X\n", pad_before = pad_buttons); /* for a script: what the game is being told */
        interp_stop = 0;
        t = C0_COUNT();
        while (hw_frames == frame && interp_pc != RETURN_TO_HOST) interp_run(interp_pc, ~0ull);
        t_run += C0_COUNT() - t;
        /* The frame's sound. While the game runs slower than the real thing there is not enough of it,
         * and it comes out in bursts with silence between: nothing to do about that but run faster. */
        {
            int i, taken = audio_push(spu_out, spu_out_n / 2, false);
            for (i = 0; i < spu_out_n; i++) if (abs(spu_out[i]) > snd_peak) snd_peak = abs(spu_out[i]);
            snd_made += (unsigned)spu_out_n / 2; snd_taken += (unsigned)taken;
            spu_out_n = 0;
        }
        t = C0_COUNT();
        if (gpu_flips != flips) { /* the game shows the buffer it has just drawn: so do we */
            flips = gpu_flips;
            if (flips % 30 == 0) { /* now and then, look at what was drawn: lit pixels, for a script that cannot see the screen */
                const uint16_t *px = fb->buffer;
                unsigned lit = 0, i;
                rdpq_detach_wait();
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
            draw_begin(fb = display_get());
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
            debugf("  sound: %u samples made, %u taken, loudest %d\n", snd_made, snd_taken, snd_peak);
            snd_made = snd_taken = 0; snd_peak = 0;
            t_run = t_show = 0;
            memset(draw_stat, 0, sizeof draw_stat);
            then = now; frames_then = hw_frames;
        }
    }
    for (;;) {}
}
