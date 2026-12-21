/* PC front end: runs the game in a window, in real time, with the keyboard as controller.
 *
 * Usage: rewarped <PS-X EXE> <disc image .bin> [frames to run, then quit and report]
 *
 * Keys: arrows = d-pad, Z = cross, X = circle, A = square, S = triangle,
 *       Q/W = L1/R1, 1/2 = L2/R2, Enter = start, Backspace = select, Esc = quit.
 * A gamepad works too, with its buttons and sticks where the original controller has them, and it vibrates.
 *
 * ponytail: no sound, and the picture is uploaded whole every frame. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "r64.h"

#ifdef _WIN32
#include <windows.h>
/* Windows only honours precise sleeps for the program whose window is in front; for the
 * rest a wait of a few milliseconds lasts 15 or more, and the game ran at half speed
 * in the background. A high-resolution timer does not depend on that. */
static void wait_ms(double ms)
{
    static HANDLE timer;
    LARGE_INTEGER due;
    if (!timer) timer = CreateWaitableTimerExW(0, 0, 0x2 /* high resolution */, TIMER_ALL_ACCESS);
    due.QuadPart = -(LONGLONG)(ms * 10000); /* relative, in units of 100 ns */
    if (timer && SetWaitableTimer(timer, &due, 0, 0, 0, 0)) WaitForSingleObject(timer, INFINITE);
    else SDL_Delay((Uint32)ms);
}
#else
static void wait_ms(double ms) { SDL_Delay((Uint32)ms); }
#endif

/* Controller bits, in the order the pad reports them. A bit is 0 while the button is held. */
static const struct { SDL_Scancode key; int bit; } keys[] = {
    { SDL_SCANCODE_BACKSPACE, 0 }, { SDL_SCANCODE_RETURN, 3 },
    { SDL_SCANCODE_UP, 4 }, { SDL_SCANCODE_RIGHT, 5 }, { SDL_SCANCODE_DOWN, 6 }, { SDL_SCANCODE_LEFT, 7 },
    { SDL_SCANCODE_1, 8 }, { SDL_SCANCODE_2, 9 }, { SDL_SCANCODE_Q, 10 }, { SDL_SCANCODE_W, 11 },
    { SDL_SCANCODE_S, 12 }, { SDL_SCANCODE_X, 13 }, { SDL_SCANCODE_Z, 14 }, { SDL_SCANCODE_A, 15 },
};

/* The same bits for a gamepad, laid out like the original controller. */
static const struct { SDL_GameControllerButton button; int bit; } pad_map[] = {
    { SDL_CONTROLLER_BUTTON_BACK, 0 }, { SDL_CONTROLLER_BUTTON_START, 3 },
    { SDL_CONTROLLER_BUTTON_DPAD_UP, 4 }, { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 5 },
    { SDL_CONTROLLER_BUTTON_DPAD_DOWN, 6 }, { SDL_CONTROLLER_BUTTON_DPAD_LEFT, 7 },
    { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 10 }, { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, 11 },
    { SDL_CONTROLLER_BUTTON_Y, 12 }, { SDL_CONTROLLER_BUTTON_B, 13 },
    { SDL_CONTROLLER_BUTTON_A, 14 }, { SDL_CONTROLLER_BUTTON_X, 15 },
};

int main(int argc, char *argv[])
{
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    unsigned long limit, shown = 0, flips_then = 0;
    Uint32 started, second;
    int running = 1;
    SDL_AudioDeviceID audio = 0;
    SDL_GameController *gamepad = 0;
    FILE *rec, *rec_sticks;
    double due;

    if (argc < 3) {
        printf("usage: rewarped <PS-X EXE> <disc image .bin> [frames to run]\n");
        return 2;
    }
    limit = argc > 3 ? strtoul(argv[3], 0, 10) : 0;
    cd_open(argv[2]);
    cd_direct = getenv("R64_CD") && !strcmp(getenv("R64_CD"), "direct"); /* no drive: n_cd.c */
    hw_direct = getenv("R64_HW") && !strcmp(getenv("R64_HW"), "direct"); /* direct pad and timer-2: n_hw.c */
    card_open(limit ? 0 : "card1.mcd"); /* raw 128 KB image, the format other emulators use */
    kernel_init();
    spu_init();
    interp_pc = load_exe(argv[1]);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) fatal("SDL: %s", SDL_GetError());
    if (!limit) {
        SDL_AudioSpec want;
        SDL_zero(want);
        want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
        audio = SDL_OpenAudioDevice(0, 0, &want, 0, 0); /* no sound card is not an error: play silently */
        if (audio) SDL_PauseAudioDevice(audio, 0);
    }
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
    rec_sticks = limit ? 0 : fopen("build/pc/input.sticks", "wb"); /* the rest of it, for R64_STICKS: 5 bytes a frame, kind of controller and sticks */

    while (running && interp_pc != RETURN_TO_HOST && (!limit || shown < limit)) {
        const Uint8 *held = SDL_GetKeyboardState(0);
        SDL_Event e;
        SDL_Rect src;
        uint16_t buttons = 0xFFFF;
        Uint32 now;
        size_t i;
        int ran = 0;

        while (SDL_PollEvent(&e))
        {
            if (e.type == SDL_QUIT || (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_ESCAPE)) running = 0;
            if (e.type == SDL_CONTROLLERDEVICEADDED && !gamepad) gamepad = SDL_GameControllerOpen(e.cdevice.which);
            if (e.type == SDL_CONTROLLERDEVICEREMOVED && gamepad && !SDL_GameControllerGetAttached(gamepad)) {
                SDL_GameControllerClose(gamepad);
                gamepad = 0;
            }
        }
        for (i = 0; i < sizeof keys / sizeof keys[0]; i++)
            if (held[keys[i].key]) buttons &= (uint16_t)~(1u << keys[i].bit);
        pad_kind = gamepad != 0; /* a gamepad is the controller with motors and sticks; the keyboard alone, the plain one */
        memset(pad_sticks, 128, sizeof pad_sticks);
        if (gamepad) { /* the first gamepad plugged in plays too */
            static const SDL_GameControllerAxis axes[4] = { SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY, SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY };
            for (i = 0; i < 4; i++) pad_sticks[i] = (uint8_t)((SDL_GameControllerGetAxis(gamepad, axes[i]) + 32768) >> 8);
            for (i = 0; i < sizeof pad_map / sizeof pad_map[0]; i++)
                if (SDL_GameControllerGetButton(gamepad, pad_map[i].button)) buttons &= (uint16_t)~(1u << pad_map[i].bit);
            if (SDL_GameControllerGetAxis(gamepad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) buttons &= (uint16_t)~(1u << 8);
            if (SDL_GameControllerGetAxis(gamepad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) buttons &= (uint16_t)~(1u << 9);
        }
        pad_buttons = buttons;

        /* The console shows 60 frames per second (50 in Europe) and the game must advance at that pace whatever
         * the window does. Showing a picture can take long (a window that is not in front is held
         * to 30 pictures per second by the system), so run every frame that is due, then show one. */
        do {
            unsigned long frame = hw_frames;
            if (rec) { fputc(buttons & 0xFF, rec); fputc(buttons >> 8, rec); }
            if (rec_sticks) { fputc(pad_kind, rec_sticks); fwrite(pad_sticks, 1, 4, rec_sticks); }
            interp_stop = 0;
            while (hw_frames == frame && interp_pc != RETURN_TO_HOST)
                interp_run(interp_pc, ~0ull);
            shown++; ran++;
            due += 1000.0 / (hw_pal ? 50 : 60);
        } while (!limit && ran < 4 && due <= SDL_GetTicks() && interp_pc != RETURN_TO_HOST);
        if (rec) fflush(rec);
        if (rec_sticks) fflush(rec_sticks);
        /* The big motor is the slow, heavy one. If nobody renews the order (we stop, or hang), it ends by itself in 0.2 s. */
        if (gamepad) SDL_GameControllerRumble(gamepad, (Uint16)(pad_motors[1] * 257), pad_motors[0] ? 0xFFFF : 0, 200);
        /* Hand the sound of these frames to the sound card. Its clock and ours drift apart, so keep
         * a small cushion: refill with a little silence when it runs dry, skip when it piles up. */
        if (audio) {
            static const int16_t silence[2 * 2205];
            Uint32 queued = SDL_GetQueuedAudioSize(audio);
            if (queued == 0) SDL_QueueAudio(audio, silence, sizeof silence);
            if (queued < 44100 * 4 / 5) SDL_QueueAudio(audio, spu_out, (Uint32)spu_out_n * 2);
        }
        spu_out_n = 0;
        if (due < SDL_GetTicks()) due = SDL_GetTicks(); /* too far behind: slow down rather than rush later */

        gpu_display(&src.x, &src.y, &src.w, &src.h);
        SDL_UpdateTexture(texture, 0, gpu_vram(), GPU_VRAM_W * 2);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, &src, 0);
        SDL_RenderPresent(renderer);

        now = SDL_GetTicks();
        if (now - second >= 1000) { /* game frames are counted by how often the game swaps its buffers */
            char title[96];
            snprintf(title, sizeof title, "Rewarped 64 - %lu game frames per second", (gpu_flips - flips_then) * 1000 / (now - second));
            SDL_SetWindowTitle(window, title);
            flips_then = gpu_flips;
            second = now;
        }
        if (!limit && due > now) wait_ms(due - now);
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
