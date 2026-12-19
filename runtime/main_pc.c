/* PC front end: runs the game in a window, in real time, with the keyboard as controller.
 *
 * Usage: rewarped <PS-X EXE> <disc image .bin> [frames to run, then quit and report]
 *
 * Keys: arrows = d-pad, Z = cross, X = circle, A = square, S = triangle,
 *       Q/W = L1/R1, 1/2 = L2/R2, Enter = start, Backspace = select, Esc = quit.
 *
 * ponytail: no sound, and the picture is uploaded whole every frame. */
#include <stdio.h>
#include <stdlib.h>
#include <SDL.h>
#include "r64.h"

/* Controller bits, in the order the pad reports them. A bit is 0 while the button is held. */
static const struct { SDL_Scancode key; int bit; } keys[] = {
    { SDL_SCANCODE_BACKSPACE, 0 }, { SDL_SCANCODE_RETURN, 3 },
    { SDL_SCANCODE_UP, 4 }, { SDL_SCANCODE_RIGHT, 5 }, { SDL_SCANCODE_DOWN, 6 }, { SDL_SCANCODE_LEFT, 7 },
    { SDL_SCANCODE_1, 8 }, { SDL_SCANCODE_2, 9 }, { SDL_SCANCODE_Q, 10 }, { SDL_SCANCODE_W, 11 },
    { SDL_SCANCODE_S, 12 }, { SDL_SCANCODE_X, 13 }, { SDL_SCANCODE_Z, 14 }, { SDL_SCANCODE_A, 15 },
};

int main(int argc, char *argv[])
{
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    unsigned long limit, shown = 0, flips_then = 0;
    Uint32 started, second;
    int running = 1;
    FILE *rec;
    double due;

    if (argc < 3) {
        printf("usage: rewarped <PS-X EXE> <disc image .bin> [frames to run]\n");
        return 2;
    }
    limit = argc > 3 ? strtoul(argv[3], 0, 10) : 0;
    cd_open(argv[2]);
    kernel_init();
    interp_pc = load_exe(argv[1]);

    if (SDL_Init(SDL_INIT_VIDEO) != 0) fatal("SDL: %s", SDL_GetError());
    window = SDL_CreateWindow("Rewarped 64", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960, 720, SDL_WINDOW_RESIZABLE);
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (!window || !renderer) fatal("SDL: %s", SDL_GetError());
    SDL_RenderSetLogicalSize(renderer, 960, 720); /* the console's picture is 4:3 whatever its pixel count */
    /* Video memory is 15-bit with red in the low bits: SDL calls that ABGR1555. */
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR1555, SDL_TEXTUREACCESS_STREAMING, GPU_VRAM_W, GPU_VRAM_H);
    if (!texture) fatal("SDL: %s", SDL_GetError());
    started = second = SDL_GetTicks();
    due = started;
    rec = limit ? 0 : fopen("build/pc/input.rec", "wb"); /* replayed by trace.exe to reproduce a session */

    while (running && interp_pc != RETURN_TO_HOST && (!limit || shown < limit)) {
        unsigned long frame = hw_frames;
        const Uint8 *held = SDL_GetKeyboardState(0);
        SDL_Event e;
        SDL_Rect src;
        uint16_t buttons = 0xFFFF;
        Uint32 now;
        size_t i;

        while (SDL_PollEvent(&e))
            if (e.type == SDL_QUIT || (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_ESCAPE)) running = 0;
        for (i = 0; i < sizeof keys / sizeof keys[0]; i++)
            if (held[keys[i].key]) buttons &= (uint16_t)~(1u << keys[i].bit);
        pad_buttons = buttons;
        if (rec) { fputc(buttons & 0xFF, rec); fputc(buttons >> 8, rec); fflush(rec); }

        while (hw_frames == frame && interp_pc != RETURN_TO_HOST) /* one video frame of the console */
            interp_run(interp_pc, 20000);

        gpu_display(&src.x, &src.y, &src.w, &src.h);
        SDL_UpdateTexture(texture, 0, gpu_vram(), GPU_VRAM_W * 2);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, &src, 0);
        SDL_RenderPresent(renderer);
        shown++;

        now = SDL_GetTicks();
        if (now - second >= 1000) { /* game frames are counted by how often the game swaps its buffers */
            char title[96];
            snprintf(title, sizeof title, "Rewarped 64 - %lu game frames per second", gpu_flips - flips_then);
            SDL_SetWindowTitle(window, title);
            flips_then = gpu_flips;
            second = now;
        }
        due += 1000.0 / 60; /* the console shows 60 frames per second */
        if (due < now) due = now; /* running late: do not rush afterwards to make up for it */
        else if (!limit) SDL_Delay((Uint32)(due - now));
    }

    if (limit) {
        Uint32 ms = SDL_GetTicks() - started;
        printf("%lu video frames in %u ms: %.1f per second unthrottled (the console needs 60); the game swapped buffers %lu times\n",
               shown, (unsigned)ms, shown * 1000.0 / (ms ? ms : 1), gpu_flips);
        gpu_report();
        gpu_dump("build/pc/vram.bin");
    }
    SDL_Quit();
    return 0;
}
