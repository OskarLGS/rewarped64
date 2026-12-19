/* The game's core on the N64: the translated executable and the machine around it, with
 * picture drawn by the console's graphics hardware (see draw.c); no sound or controller yet.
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

int main(void)
{
    static stdio_t out = { 0, to_debug, 0 };
    unsigned long flips = 0, frames_then = 0;
    uint32_t then;
    surface_t *fb;
    uint32_t t_run = 0, t_show = 0, t;
    extern uint32_t draw_stat[6];

    debug_init_isviewer();
    hook_stdio_calls(&out);
    debugf("rewarped64: %d MB\n", get_memory_size() >> 20);
    if (dfs_init(DFS_DEFAULT_LOCATION) != DFS_ESUCCESS) { debugf("no files in the ROM\n"); for (;;) {} }
    display_init(RESOLUTION_512x240, DEPTH_16_BPP, 2, GAMMA_NONE, FILTERS_DISABLED);
    rdpq_init();

    gpu_draw = draw_command;
    gpu_written = draw_written;
    spu_mute = 1; /* no sound output yet */
    cd_open("rom:/disc.bin");
    card_open(0);
    kernel_init();
    spu_init();
    interp_pc = load_exe("rom:/game.exe");
    draw_begin(fb = display_get());
    then = get_ticks_ms();
    while (interp_pc != RETURN_TO_HOST) {
        unsigned long frame = hw_frames;
        pad_buttons = 0xFFFF;
        interp_stop = 0;
        t = C0_COUNT();
        while (hw_frames == frame && interp_pc != RETURN_TO_HOST) interp_run(interp_pc, ~0ull);
        t_run += C0_COUNT() - t;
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
                if (flips == DUMP_PICTURE) {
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
            t_run = t_show = 0;
            memset(draw_stat, 0, sizeof draw_stat);
            then = now; frames_then = hw_frames;
        }
    }
    for (;;) {}
}
