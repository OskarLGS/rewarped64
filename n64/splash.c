/* The first thing on the screen: the project's logo, which build this is, and what the console has:
 * the Expansion Pak, without which the game cannot run, and what is plugged into the controller.
 *
 * Three seconds, unless the player says otherwise: A goes on at once, B stops the clock so that
 * everything can be read (and then A goes on). Left and right choose how big the picture is. */
#include <libdragon.h>
#include "r64.h"
#include "page.h"
#include "build.h" /* made by the Makefile: BUILD_VERSION, BUILD_DISC, BUILD_OPTIONS */

enum { STACK_ROOM = 16 << 10 };
enum { W = 320, LOGO_W = 208, LOGO_H = 144, LOGO_Y = 8, COLUMNS = 36 }; /* the logo's size is also in the Makefile */

/* On a console with 4 MB the program starts (what is loaded from the cartridge ends below 2 MB), but the
 * SDK has nothing to hand out: its heap would begin above the 4 MB. There the game will not run, so the
 * memory meant for the original's video memory, which lies lower, is free to be the heap.
 * The SDK asks for memory even before main (to note who attends each interrupt), so this is done in the
 * function every request ends in: the linker puts ours before libdragon's (--wrap, in the Makefile). */
extern void *__real_sbrk(int n);
void *__wrap_sbrk(int n)
{
#ifndef R64_PIECES /* with them the program ends far below the 4 MB, and the heap is where it always is */
    extern char *__heap_end, *__heap_top; /* libdragon's, system.c; empty until the first request */
    if (!__heap_end && !is_memory_expanded()) {
#ifdef TEXTURE_CART /* video memory is not kept: the game's own memory, as much of it as lies in the first 4 MB (and not our stack, at their end) */
        __heap_end = (char *)ram;
        __heap_top = (char *)0x803F0000;
        if (__heap_top - __heap_end > 0x80000) __heap_top = __heap_end + 0x80000;
#else
        __heap_end = (char *)(((uintptr_t)gpu_vram() + 63) & ~(uintptr_t)63);
        __heap_top = (char *)gpu_vram() + GPU_VRAM_W * (GPU_VRAM_H - GPU_KEPT) * 2;
#endif
    }
#endif
#ifdef R64_FOUR /* the SDK leaves 64 KB for the stack; 8 are used (EXTRA=-DCOUNT_ROOM says it) */
    {
        extern char *__heap_end, *__heap_top;
        extern int __heap_total_size;
        static int longer;
        void *at = __real_sbrk(0);
        if (!longer && __heap_top) longer = 1, __heap_top += 0x10000 - STACK_ROOM, __heap_total_size += 0x10000 - STACK_ROOM;
        if (!n) return at;
    }
#endif
    return __real_sbrk(n);
}

static void line(surface_t *s, int y, uint32_t colour, const char *text)
{
    char cut[COLUMNS + 1];
    strlcpy(cut, text, sizeof cut);
    graphics_set_color(colour, 0);
    graphics_draw_text(s, (W - 8 * (int)strlen(cut)) / 2, y, cut);
}

/* Always the same size, whatever they say. As plain strings, the "+" of a version not saved in git made one a
 * character longer, all the constants after it moved 16 bytes, and level 1 took 1.5% more (docs/06). */
static const char version[48] = "Rewarped 64  " BUILD_VERSION, disc[32] = "Disc: " BUILD_DISC, options[176] = "Options: " BUILD_OPTIONS;

static const char *plugged(void)
{
    if (!joypad_is_connected(JOYPAD_PORT_1)) return "Controller: not connected";
    switch (joypad_get_accessory_type(JOYPAD_PORT_1)) {
    case JOYPAD_ACCESSORY_TYPE_NONE: return "Controller: nothing plugged in";
    case JOYPAD_ACCESSORY_TYPE_RUMBLE_PAK: return "Controller: Rumble Pak";
    case JOYPAD_ACCESSORY_TYPE_CONTROLLER_PAK: return "Controller: Controller Pak";
    default: return "Controller: another accessory";
    }
}

/* Needs the files of the ROM and the controllers ready. Returns only if there is memory enough to go on. */
void splash(void)
{
    const int expanded = is_memory_expanded();
#ifdef R64_FOUR
    const int enough = 1;
#else
    const int enough = expanded;
#endif
    const uint32_t logo = dfs_rom_addr("/logo.bin");
    const char *said = 0, *now;
    uint32_t start, passed;
    int stopped = 0, y, held = 1;
    char text[64];
    surface_t *s;

    display_init(RESOLUTION_320x240, DEPTH_16_BPP, 2, GAMMA_NONE, FILTERS_RESAMPLE);
    const uint32_t white = graphics_make_color(255, 255, 255, 255), grey = graphics_make_color(170, 170, 170, 255),
                   green = graphics_make_color(80, 255, 80, 255), red = graphics_make_color(255, 80, 80, 255);
    snprintf(text, sizeof text, expanded ? "Expansion Pak: found (%d MB)" : "Expansion Pak: NOT FOUND (%d MB)", get_memory_size() >> 20);
    debugf("splash: %s; %s; %s; %s\n", version, disc, options, text);
    start = get_ticks_ms();
    do { /* made again every time: something may be plugged in meanwhile */
        joypad_buttons_t b;
        s = display_get();
        graphics_fill_screen(s, 0);
        for (y = 0; logo && y < LOGO_H; y++) dma_read((uint8_t *)s->buffer + (LOGO_Y + y) * s->stride + (W - LOGO_W), logo + y * LOGO_W * 2, LOGO_W * 2);
        joypad_poll();
        b = joypad_get_buttons(JOYPAD_PORT_1);
        passed = (uint32_t)get_ticks_ms() - start;
#ifdef SPLASH_PRESS /* for a script, which has no hands: -DSPLASH_PRESS=a, that button from the first second on */
        if (passed >= 1000) b.SPLASH_PRESS = 1;
#endif
        if (size_fits(1) && !held && (b.d_left || b.d_right)) { /* choosing takes its time: the clock stops */
            picture_size = (picture_size + (b.d_right ? 1 : SIZES - 1)) % SIZES;
            stopped = 1;
            debugf("splash: picture %s\n", size_names[picture_size]);
        }
        held = b.d_left || b.d_right;
        now = plugged();
        if (now != said) debugf("splash: %s\n", said = now);
        line(s, 154, white, version);
        line(s, 166, grey, disc);
        line(s, 176, grey, options);
        line(s, 187, enough ? green : red, text);
        line(s, 197, grey, now);
        if (size_fits(1)) { char size[COLUMNS + 1]; snprintf(size, sizeof size, "Picture:  < %s%s >", size_names[picture_size], picture_size ? "" : ", original"); line(s, 209, white, size); }
        line(s, 221, white, !enough ? "The game needs the Expansion Pak." : stopped ? size_fits(1) ? "A: go on    Left, right: picture" : "A: go on" : "A: go on    B: stop here");
#ifdef DUMP_SPLASH /* as text: to look at it without a screen */
        { static int dumped; int x;
          if (passed >= 1500 && !dumped++) for (y = 0; y < s->height; y++) {
              debugf("px ");
              for (x = 0; x < W; x++) debugf("%04x", ((uint16_t *)s->buffer)[y * (s->stride / 2) + x]);
              debugf("\n");
          } }
#endif
        display_show(s);
        if (b.b && !stopped && enough) { stopped = 1; debugf("splash: stopped after %lu ms\n", (unsigned long)passed); }
        if (b.a && enough) break;
    } while (stopped || !enough || passed < 3000);
    debugf("splash: over after %lu ms\n", (unsigned long)passed);
    display_close();
}
