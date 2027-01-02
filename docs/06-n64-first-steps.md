# 6. N64: first steps

Everything so far ran on a PC. This chapter starts the second half of the project: the same translated game on a N64. It begins small on purpose. Before any of the game goes in, one tiny program has to travel the whole road: compiled for the console's processor, packed as a cartridge image (a ROM), and started in an emulator.

## The tools

| What | Why this one |
|---|---|
| **libdragon** | A free software development kit for the console, written from scratch by hobbyists, with no code from the manufacturer. It gives a C library, drivers for the hardware, and a build system based on Make. |
| **Its GCC toolchain** (`mips64-elf-gcc`) | The same compiler family already used for the PC build, here producing code for the console's MIPS processor. A game translated to C needs nothing more exotic than a C compiler. |
| **ares** | The emulator used as reference: it aims at accuracy rather than speed, so what works there has a good chance of working on a real console. |
| **Project64** | A second, more forgiving emulator. A ROM should run in both. |

There is some irony in the processor: the first console's chip and this one belong to the same MIPS family, so the game's original instructions are *almost* native here. Almost is the problem: different memory layout, a different operating environment, and the opposite byte order. Going through C makes all three somebody else's job (the compiler's).

## Installing on Windows

The PC build already lives in MSYS2 (UCRT64), and libdragon supports exactly that shell, so the console build joins it instead of bringing a second environment.

1. Download the prebuilt toolchain for Windows from libdragon's releases (`gcc-toolchain-mips64-win64.zip`, about 100 MB) and unpack it; here, to `C:\n64\toolchain`. That folder is what the variable `N64_INST` must point at.
2. Get libdragon's source (`git clone`), and from the UCRT64 shell run its `build.sh` with `N64_INST` set. It builds the library with the new compiler and a set of helper programs with the PC's own compiler, then installs both into the toolchain folder.
3. Unpack ares anywhere.

Two things went wrong in step 2, both for the same reason: the PC compiler here (GCC 16) is newer than the one libdragon's helper programs are usually built with.

- The helpers are compiled with "treat every warning as an error", and a newer compiler knows more warnings. One of them fired inside a compression library the helpers bundle. Removing `-Werror` from `tools/Makefile` gets past it. (Warnings-as-errors is a fine rule for your own code under your own compiler; it ages badly in code other people must build later.)
- One helper is C++, and newer C++ is stricter about a library function that returns a pointer into read-only memory. One cast in `tools/common/polyfill.h` fixes it.

Neither touches what runs on the console.

## Installing on Linux

Everything can live in one folder without touching the system (`~/n64` below):

1. Download the prebuilt toolchain (`gcc-toolchain-mips64-amd64.deb` from libdragon's `toolchain-continuous-prerelease` release) and unpack it with `dpkg-deb -x`, then move `opt/libdragon` to `~/n64/toolchain`. That folder is `N64_INST`.
2. Clone libdragon (`git clone --depth 1 https://github.com/DragonMinded/libdragon.git ~/n64/libdragon`), then build and install the library and host tools:
   ```sh
   export N64_INST="$HOME/n64/toolchain"
   make -C ~/n64/libdragon -j"$(nproc)" libdragon tools
   make -C ~/n64/libdragon install tools-install
   ```
   On Ubuntu with GCC 15 no patches are needed (GCC 16 needs the two fixes of the Windows section).
3. For ares without installing system packages, download the Linux AppImage (e.g. from `pkgforge-dev/ares-emu-appimage`) and unpack it with `./ares.AppImage --appimage-extract`; run `squashfs-root/AppRun <rom.z64>`.
4. Build and run the game-free sound check:
   ```sh
   export N64_INST="$HOME/n64/toolchain"
   make -C n64 test_sound.z64
   ~/n64/ares/squashfs-root/AppRun n64/test_sound.z64
   ```
   `n64/test_draw.c` runs on the PC itself, with the command in its header.

## The smallest ROM

`n64/main.c` is the whole program: start the text console, print the project's name and how much memory the machine has, and stop. `n64/Makefile` is six lines, because libdragon's `n64.mk` knows the rest: compile, link against the library, and wrap the result with a boot header into a `.z64` file.

```sh
export N64_INST=/c/n64/toolchain
make -C n64          # writes n64/rewarped64.z64 (131 KB)
```

The memory line is there for a reason. The console shipped with 4 MB; an accessory, the Expansion Pak, doubles it. The game's own memory is 2 MB, its video memory another megabyte (half of it, on the console, since chapter 9's "Only the half of video memory that holds textures"), and the translated code a few more, so this port needs the 8 MB. The program asks the console and says so.

## Checking it without looking

The PC side of this project is tested by programs, not by eye, and the console side should start the same way. Emulators offer a debug channel for exactly this: a program can write text to a made-up device (libdragon's `debugf`, through what is known as the IS-Viewer interface), and the emulator prints it in the terminal it was started from. So a script can start ares, wait a few seconds, and read:

```
Rewarped 64

memory: 8 MB (Expansion Pak)
rewarped64: alive, 8 MB
```

That was the first program: one that says hello, in one emulator.

**When the emulator itself stops.** A few times, in long runs, the text simply ended: no error, the emulator still using the processor. The first suspect was our program waiting for the graphics chip for ever. Looking inside one of those frozen emulators (reading its memory from outside, and where its threads were) said otherwise: the console's processor stood still in the middle of a plain addition, always the same one, and the emulator's own thread was waiting for something inside the emulator. A program in an endless loop moves; this one did not. So it is not a loop of ours, though what the emulator waits for, and whether something we do provokes it, is not known. The scripts that time ROMs now treat four silent minutes as a freeze, start again, and say so.

On Linux (22-12-2026), testing ares v148 reproduced the silent stop cleanly and found its cause in the emulator's default focus setting: `Input/Defocus` defaults to `Pause` (`desktop-ui/settings/settings.hpp`). Whenever the window loses focus (`!gtk_window_is_active`, `hiro/gtk/window.cpp`), the worker thread (`dev.ares.worker`) stops calling `emulator->root->run()` and sleeps in `usleep(20 * 1000)` (`desktop-ui/program/program.cpp`), printing nothing to the terminal and leaving only `"Paused"` in the GUI status bar (`desktop-ui/program/status.cpp`). Meanwhile the main GTK loop keeps running and using part of a core (`hiro/gtk/application.cpp`). Because `vulkan.load()` is deferred until the first `System::run()` call (`ares/n64/system/system.cpp`), losing focus at launch can pause the emulator even before Vulkan starts or stdout flushes. On a shared display, launching two instances at once (or another window taking focus) stalled or froze 11 of 20 runs (55%, load 7.3–9.1), including three pauses right after `splash: Controller: Rumble Pak` and two indefinite freezes caused by an unrelated ares window holding focus. Passing `--setting Input/Defocus=Allow` (which ares restores before saving `settings.bml` on exit) gave 0 freezes in the same 20 paired runs (cutting total time from 5m56s to 2m46s) and 0 permanent freezes in four 120-second runs past frame 6,780 and 14,820. Whether the earlier Windows hang noted above had the same cause was not checked after the fact.

## What comes next

The plan is to bring the game over in the order that keeps it testable:

1. **The core, blind and mute.** Interpreter, kernel replacement and translated code, compiled for the console, with the disc's contents inside the ROM. No picture, no sound. It should reach the same machine state as the PC build after the same number of frames, and print it over the debug channel. Three known obstacles: byte order (the console stores numbers the other way round from both the original machine and a PC), memory (everything must fit in 8 MB), and size (the levels must fit in a cartridge).
2. **Picture**, drawn by the console's own graphics chip instead of by our software one.
3. **Sound and controller.**

## The core runs

Step 1 of the plan is done for its first stretch: the game's code runs on the console, and ends in the same state as on the PC.

```sh
make -C n64 IMAGE=<pack>           # then it was the image itself, cut: packs are of chapter 8
timeout 200 /c/n64/ares/ares-v148/ares.exe n64/rewarped64.z64
build/pc/trace.exe <executable> "<image>.bin" 20
```

| | Instructions run | Frames | State |
|---|---|---|---|
| PC | 20,147,865 | 53 | `D6120E725E59C5DF` |
| N64 (ares) | 20,147,865 | 53 | `D6120E725E59C5DF` |

Three things had to change, all in the shared code, none of them visible on the PC:

- **Byte order.** The original console and a PC store a number low byte first; the N64 stores it high byte first. The game's memory is kept byte for byte as the original has it, and on a host of the other kind every number is turned over as it goes in or out (`LE16`, `LE32` in `runtime/r64.h`). The alternative, storing whole numbers the host's way, is faster but needs care wherever bytes are copied; it waits until a measurement asks for it.
- **The state number.** It was computed over memory as the host holds it, so two hosts could never agree. It now takes every number low byte first (`state_hash`).
- **Memory.** The loader read the executable into a 2 MB buffer before copying it; on a machine with 8 MB that buffer is a quarter of everything. It now reads straight into the game's memory.

The executable and the disc image travel inside the ROM as files (`rom:/game.exe`, `rom:/disc.bin`), and the shared code opens them with the same calls as on the PC. Two limits showed up at once:

- A file inside the ROM cannot pass 256 MB, and the disc is 285. The game's own files are in the first 173 MB; the rest is the other game's demo and padding.
- The emulator's debug channel stops working when the ROM is over about 60 MB. So this first test carries only the first 16 MB of the disc, enough for what the game reads in its first seconds.

What it does not do yet: translated level-file code is left out (the interpreter runs that code instead, with the same result) because everything together does not fit; no picture, sound or controller.

## Finding out why it is slow

The first run took 19 seconds for those 53 frames: 2.8 frames a second, where 60 are needed. The console has no profiler at hand, so the program timed itself: the processor has a cycle counter, and a few lines around a suspect add up how long it took. Guesses were wrong four times in a row (the sound chip, the wait loop, reading the disc, the text console), which is the usual score for guesses. The counter found it:

| Change | 53 frames take |
|---|---|
| First run | 19.2 s |
| Numbers read byte by byte (the compiler was calling two library routines for every access to memory) | 18.7 s |
| Text console not redrawn for every line printed | 14.4 s |
| Sectors copied in one go, no divisions when loading textures | 13.9 s |
| **Drawing commands dropped** | **5.7 s** |

Nine of fourteen seconds went into the software graphics chip, painting pixels one at a time with a processor that has a graphics chip sitting next to it. So the N64 build now drops drawing commands (the same switch the quick tests use) until they go to the console's own hardware, which is the next big piece of work. With the switch on both sides, PC and console still end in the same state.

## The wait for the next frame

Chapter 7 found that half of everything the game executes is one loop that waits for the next video frame. Each turn takes one off a time-out counter on the stack and goes round again while a frame counter, which only the frame interrupt changes, is below a target.

Nothing can happen between two ticks of this project's clock (every 256 instructions), so all the turns that fit before the next tick are now taken at once: the time-out goes down by that many, the same time is charged, and the registers end as they would have. The loop is recognised by its instructions, so it works on every disc, in both engines. `R64_NOSKIP=1` turns it off; the state at the end of a recorded session is the same either way.

On the PC it makes no difference to the translated code (the loop was cheap there) and makes interpreting everything a third faster. During the console's first 53 frames it removes 900,000 turns.

Much later a profile showed this wait still taking between 4% and 8% of the time inside a level: a tick every 256 instructions is 1,500 visits a frame to find nothing to do. But the hardware layer knows when its next event is due (a timer, the drive, the end of the frame). So now the turns are taken up to there in one go, and the ticks in between are only counted (`hw_idle`, `hw_pass`). The wait disappeared from the profile, and the recorded sessions of the American and European discs, and the scripted start of the Japanese one, end in the same states as before.

**Time given out in advance** (22-12-2026). The same thought works for all the rest of the program. Inside a level the console runs some eight million of the game's instructions every 60 frames, so the countdown of 256 ran out more than thirty thousand times, and each time the way from the translated code to the clock and back (`block_slow`, `block_enter`, `interp_tick`, `hw_tick`) found, 29 times in 30, that nothing was due. Now a tick that has done its work asks how many of the coming ones will find nothing, and hands their instructions out at once: the countdown becomes 256 times longer or whatever fits, and the clock is told the time has gone by.

That is a small lie, since that time has not gone by yet, and somebody could notice: the program reads a timer, writes to a device, or a snapshot is taken. So whoever is about to look (`hw_read`, `hw_write`, the snapshots, the loops that wait for the controller) first has the ticks not yet reached taken back (`interp_give_back`), and from there on everything is as it always was. An interrupt needs no care: it already stops the countdown wherever it is. Both engines share this, so it could not be left to their comparison alone; the session to level 1 ends in the very state it ended in before, `8B5E649D93B2ECAC`. In the build that asks less often (chapter 4, "No question at most blocks") it ends in another, `CA11A6E85877A8BE` where it was `907616F8DC455ADB`, again the same in both engines: there the countdown can be well below zero when somebody asks, and it used to catch up one step at each question; now it knows where the next event is and does not fall behind. An event comes a few blocks sooner than it did, and the console's pictures are the same.

`level1s.rec`, milliseconds per 60 frames, the same with the translated code pushed by five amounts ("How much a measurement is worth", below):

| Pushed by | 0 (first three lines only) | 0x400 | 0xC00 | 0x1800 | 0x2800 |
|---|---|---|---|---|---|
| Before | 2,072 | 1,943 | 2,095 | 1,956 | 2,021 |
| After | 1,964 | 1,809 | 1,984 | 1,832 | 1,869 |

5 to 7.5% less, better in all five.

### The controller's waits

The controller is read inside the frame interrupt, a byte at a time, and the library's driver waits twice for every byte: for the controller to answer, and then for a short pause measured on timer 2. Both waits ask the same small function whether the timer has passed a time noted before, over and over, some 34 instructions a turn. On the console that function reads the timer's registers, which are hardware, so each read goes the long way (chapter 6, "Memory without a call"): a profile inside level 1 gave these waits about 3% of the time.

They are not the frame's wait: the timer moves at every tick, so turns cannot be taken past the next one. But between two ticks nothing they read can change (a device is told of the time gone by only at a tick), and a turn writes nothing. So at the head of each such loop (`interp_idle_turn` in `interp.c`, called at the same moment by both engines: when the head's block runs, after it has been charged) the registers are compared with the last visit; if a whole turn went by in the same tick and left every register as it was, every turn up to the next tick would be the same, and they are taken at once, their time charged. The loops are found by their call to that function (recognised by its first instructions), and checked to store nothing and call nothing else; the length of a turn is measured, not written down.

In the recorded session of the American disc 1.89 million turns are taken that way, 55% of them; the European one 0.84 million. Both end in their usual states (`D7EDB7AB1F403068`, `F78A7E2D1FDDFA20`), in both engines, and the 42 USA level files give the same states with and without it (`R64_NOSKIP=1`). On the console, profile at frame 5,100 of level 1: the waits' share went from about 3.2% to 1.6%, with the check itself costing 0.9%; level 1 from the snapshot ran at 2.331 s per 60 frames against 2.391 without it.

### Without the serial port or timer-2 interrupts

Once the CD drive was gone ([chapter 8](08-fitting-the-cartridge.md), "No drive"), the busiest hardware traffic left outside the sound chip came from two places: the controller library and timer 2's interrupt callback.

- **The controller library** (`libpad`). Every vertical blank it ran inside the interrupt handler and exchanged bytes with the controller over the serial port (`1F801040`-`1F80104E`), waiting twice per byte on timer 2 (`8004B1E4` on USA, reading `1F801124`, `1F801120` and `1F801128`) and polling the interrupt status (`80049B08`, reading `1F801070`). It also cleared its work buffers twice a frame through the kernel (`A0(28)`). On the USA executable the game calls only eight functions of that library (`PadInitDirect`, `PadStartCom`, `PadStopCom`, `PadGetState`, `PadInfoMode`, `PadSetActAlign`, `PadSetMainMode` and `PadSetAct`), and nothing outside it calls `8004B1E4`, `8004B1C8`, `80049B08` or `80049B5C`.
- **Timer 2's callback.** The game registers one event callback on timer 2 (`F2000002`, mode `0x1000`, `8003AE70` on USA) that fires about 17 times per frame. Its entire body is seven instructions that add 1 to a word in memory (`8003AE8C`). Every tick raised interrupt 6, entered `exception_enter`, ran those seven instructions through the interpreter and returned through the kernel.

`runtime/n_hw.c` replaces both behind a switch of its own, `hw_direct` (`R64_HW=direct` on the PC; always on in the N64 build unless `make -C n64 HW=1`), following the same design as `n_cd.c`:

- The eight pad library lines in `runtime/natives.txt` are marked `hw`. Translated code checks `hw_direct` at each entry, and the interpreter checks `hw_hook(pc)`. `PadStartCom` never queues the serial-port interrupt handler; instead `kernel_vblank` calls `pad_lib_vblank` once per frame to fill the game's first buffer (`0x41` for a digital pad, `0x73` with sticks for a dual-motor controller) and sample the actuator buffer through the alignment table saved by `PadSetActAlign`.
- In `runtime/hw.c`, when `hw_direct` is on, timer 2 is enabled in `I_MASK` and interrupts are enabled, `hw_t2_direct_addr` (`runtime/bios.c`) recognises the seven-instruction increment callback by its words (no hard-coded USA address) and `hw_tick` increments the counter word directly instead of raising interrupt 6. The work runs inside a small `noinline` helper (`t2_fire`) so `hw_tick` stays compact in group 0 of `n64/code.ld`.
- Snapshots carry tag `HWD ` (`hw_direct_snap`) and refuse to load if the snapshot's mode does not match the build (`make snapshot N64=1` sets `R64_HW=direct`).

Measured over frames 0–4,800 of `build/level1b.rec` on the PC (with `R64_CD=direct R64_NATIVE=objects R64_NODRAW=1`):

| | Before (`cd_direct` only) | After (`cd_direct` + `hw_direct`) |
|---|---|---|
| Interrupts delivered (`B0(17)`) | 86,799 (86,798) | 5,236 (5,235) |
| Timer-2 reads (`1F801124` / `1120` / `1128`, 53-frame probe) | 49,828 / 30,242 / 607 | 0 / 0 / 0 |
| Serial port (`1F801040`-`1F80104E`, reads + writes) | 8,658 + 5,328 | 0 |
| `I_STAT` / `I_MASK` reads | 33,446 / 19,175 | 1,096 / 1,752 |
| `A0(28)` (`bzero`) calls | 9,563 | 2 |
| Controller waits skipped | 429,017 | 0 |

Checks:

- `make test` passes (including `test_pad`).
- `make check` with `hw_direct` off prints `D7EDB7AB1F403068` in both engines (PC reference untouched).
- `R64_HW=direct make check` prints `1C2F9892D5F0D01D` in both engines.
- `R64_HW=direct python -I tools/sweep.py ... fast=1`: 42 USA levels, 0 differences, 42 distinct states.
- With the CD done the same way too (`R64_CD=direct R64_HW=direct`), both engines give `D24317B1E5EA9A8F` over `build/level1b.rec`.
- Vibration on this road: with the controller with motors (`R64_DUALPAD=1`) and the game of `tools/autoplay.py` (12,000 frames, seed 1) sent into level 1 (`R64_POKE=80014BC8,5,0B,1`), the big motor is asked for in 30 frames, the small one in none; the trace prints it (`motor_frames`). Through the serial port the same game asks for it in 10 readings, one frame in four being a reading. The two games are not the same game after a while (the timing differs), so this shows the motors are reached, not the same moments. The sticks have not been checked on this road.

On the N64 (ares, `usa-fast.pack`, `frame4800` snapshot with `level1b.rec`, mean of frames 4,920–5,400):

| | Without `hw_direct` | With `hw_direct` (`n64layout.py` clean) |
|---|---|---|
| ms per 60 frames in level 1 | 2,137 | 1,994 (−6.7%, every window 122–154 ms faster) |
| Long-way memory accesses per 60 frames | 3,138 | 0 |
| ELF total bytes | 5,574,072 | 5,577,224 (+3.1 KB) |
| Memory left (snapshot ROM) | 552 KB | 552 KB |

An intermediate build whose `hw_tick` grew past `group 0` by 32 bytes (shifting `group 1` by 16 KB) ran those same frames in 1,913 ms (−10.5%); the difference shows the usual 16 KB instruction-cache sensitivity after `group 4`. From power-on with `REC=../build/level1b.rec` (no snapshot, 608 KB memory left, `n64layout.py` clean), the ROM runs cleanly to frame 6,000 in ares with 0 long-way memory accesses after boot and 1,947–2,036 ms per 60 frames inside level 1.

What remains of PSX hardware outside the sound chip and drawing: one vertical-blank interrupt per frame (`8004B710` -> `8004BC44` -> `80017AD0`), `VSync`'s timer-1/GPU-status reads (`1F801110`, `1F801814`), and DMA channel 2 (`1F8010A0`-`1F8010A8`, the drawing list chain). Vibration and analog sticks on `hw_direct` have not been felt on a real controller or re-tested with `-DREC_DUALPAD`.

## Sound nobody hears

The sound chip mixed 24 voices, an echo and a hiss for each of 44,100 samples a second, on a console that plays none of it yet. The program can notice only two things about the chip: the level of each voice's envelope and whether a voice has reached its end. With `spu_mute` set (`R64_MUTE=1` in the trace) those still happen and nothing is mixed. A recorded session ends in the same state with it, and the console's 53 frames take 4.2 seconds instead of 5.7: 12 frames a second.

## Only the game on the cartridge

The discs carry a demo of another game and a padding file, about 98 MB that the game never reads. A script (gone since: `tools/pack.py` leaves those files out by itself, chapter 8) wrote a copy of the image cut where the game's own files end:

| Disc | Whole image | Only the game |
|---|---|---|
| SCUS-94244 | 285 MB | 172.5 MB |
| SCES-01420 | 345 MB | 232.4 MB |
| SCPS-10073 | 467 MB | 230.6 MB |

Sector numbers stay as they were, so nothing else changes: a recorded session ends in the same state on the cut image. The Japanese disc has other files among the game's own, which stay. Left for later: taking away the hidden way into the demo from the title screen, and repacking by file to get under 64 MB. (Both done, chapter 8.)

## A first picture

The game does its own 3D: what it hands to the graphics chip is a flat list of triangles and rectangles in screen coordinates, already sorted from back to front. That is close to what the N64's graphics hardware takes, so the hardware layer gained one hook (`gpu_draw` in `runtime/r64.h`): a platform that sets it receives each drawing command as the game sent it, and the software graphics chip stays out of the way. `n64/draw.c` turns them into calls to libdragon's `rdpq`.

The first stage drew every polygon in its own colours only. It ran, and nobody could tell whether it was right, because a script cannot look at an emulator's window (and a screenshot of the desktop is not something to take from someone's computer). So the ROM learned to describe its own picture: it counts the lit pixels of what it has drawn now and then, and built with `EXTRA="-DDUMP_PICTURE=<n>"` it writes picture n as text on the debug channel, which a few lines of Python turn into an image. That image is the game's artwork: it stays on the machine.

## Textures

The original keeps its textures in video memory: 256x256 "pages" in three depths (4 or 8 bits through a palette, 15 bits direct), and each primitive names a page, a palette and the corners of the patch it wants. The N64's graphics hardware holds 4 KB of texture at a time, with its own layouts for each depth.

`n64/draw.c` bridges the two with a cache of small tiles (2 KB each: 64x64 at 4 bits, 64x32 at 8, 32x32 at 15):

- For a primitive, take the rectangle its texture coordinates cover. Snap its corner to half a tile, so that neighbouring primitives land on the same tile.
- If the rectangle does not fit a tile, shrink: take every 2nd texel, or every 4th. (The exact alternative, cutting the triangle in two until each piece fits, was written, measured and later removed: two cuts cost a third of the speed of a close-up.)
- Convert that piece of video memory (texels and palette) into the console's layout, once, and keep it. A tile may sit in any of four slots in a row, starting at a hash of what it holds; when all four are taken, the one unused for longest goes. (The first version had one slot per hash: two tiles of the same picture could keep throwing each other out, 70 conversions a picture.)
- When the game writes to video memory (`gpu_written`), tiles made from that area, or using a palette there, are forgotten.
- The hardware is told to load a tile only when it differs from the one it holds.

The first dumped picture, from the opening, shows the scene textured as on the PC. That is one picture, looked at once. Still missing: transparency between primitives (only see-through texels work), lines, colours brighter than the texture's own, and the texture window.

With textures the console runs the opening at about 17 frames a second and the self-playing demo at 6 to 7, measured by the program itself in the emulator.

### A counter that came round

(27-12-2026, long after the rest of this part.) In the Japanese ROM, after writing a name on the keyboard to save, the sign that says "saving" had a square of rubbish on it. The original has not.

Each place in the cache of tiles carries a number, its **turn**, which goes up when the place is filled with something else. A triangle prepared some pictures ago remembers place and turn: if the turn is still the same, the tile is still its own. The turn had 5 bits, for it shares a word with other things. So after 32 fillings it says the same again, and a triangle takes for its own whatever is there now. As a rule a place is not filled 32 times while somebody remembers it. Here it was: the Japanese letters sit at the edge of the part of video memory that the picture is drawn over, and a tile that crossed that edge was thrown away with every picture and made again, 240 to 500 of them a second.

Two mistakes, then, each hiding behind the other, and both repaired. A tile no longer begins in the part drawn over, so the letters are made once. And the turn has 16 bits, which cost no memory: there was room beside it. To be sure of the cause and not only of the cure, the first repair was taken out again for one run: 499 tiles made in the worst second, and the sign clean.

The USA ROM had the second mistake as well. Nobody had seen it, or nobody had known what it was.

## Asking the console where its time goes

Guessing what is slow had failed four times, and putting a stopwatch around one suspect at a time only answers the question you thought of. A profiler answers the one you did not.

The simplest kind needs nothing but a timer. Built with `-DPROFILE=<frame>`, the ROM sets a timer that fires 2,500 times a second; each time, it notes which instruction of *our* program was interrupted (the processor keeps that address for the return) and adds one to a counter for that 32-byte stretch of the program (it was 128 at first, longer than many functions, and charged some functions with their neighbours' time). After 60 frames it prints the counters. `tools/n64prof.py` reads them next to the program's symbol list and prints the share of each function:

```sh
make -C n64 IMAGE=... EXTRA="-DPROFILE=900"
mips64-elf-nm -n build/n64/rewarped64.elf > build/n64/syms.txt
timeout 75 ares n64/rewarped64.z64 > build/ares.txt
python -I tools/n64prof.py build/ares.txt build/n64/syms.txt
```

(The timer itself costs about a tenth of the speed: measure speed without it.)

What it said about the busiest scene of the self-playing demo, in round numbers:

| Share | What |
|---|---|
| 24% | the translated game code, all 1,228 functions together |
| 20% | drawing: turning the game's primitives into the console's, textures included |
| 13% | the 3D coprocessor |
| 8% | the sound chip, although nobody is listening |
| 35% | everything else, no single thing above 4% |

There is no villain. That is worth knowing: from here on, speed comes from many small cuts, or from replacing whole parts of the game's own drawing code with something written for this console, which is a different kind of work.

## Three cuts the profile asked for

**Memory the console's way.** The profile showed thousands of calls to `mem_r32`, each one building a number out of four separate bytes, because guest memory was kept byte for byte as on the original machine and this processor stores numbers the other way round. Now, on such a host, every group of four bytes is kept turned over. A 32-bit number, by far the commonest access, is then one instruction. The price is paid by the rare cases: the byte at address `a` lives at `a ^ 3`, a 16-bit number at `a ^ 2`, and nothing may copy bytes in or out of memory without knowing (`mem_get`, `mem_put`; the kernel's string routines and the CD's data go through them).

A change like this cannot be tested on the PC, where the layout does not apply... unless the PC is made to use it. `make FLIP=1` builds the PC programs with the turned-over layout, swapping bytes as they go. They are slower and pointless to play, but every test in chapter 5 can run on them: the reference session and a sweep of all 42 levels end in the same states in both layouts. The state number is computed in the original byte order whatever the layout, so the numbers compare directly.

**Sound that waits to be asked.** The sound chip was stepped every 256 instructions, a sample or two each time. Its results are only visible when the game reads or writes one of its registers, or when the frame's samples are collected. So the samples are now owed, and made in one go at those moments. Same samples, same answers, far fewer visits. And while the output is muted, each voice jumps over the stretches where nothing happens to it (its envelope waiting, its block of samples not finished) instead of counting them one by one.

**The runtime at `-O2`.** The translated code stays at `-Os` (all of it at `-O2` does not fit in the console's memory; forcing memory accesses inline does not fit either: one megabyte more). The runtime around it is small, so it can afford the bigger, faster code.

| 60 frames, in milliseconds | Opening | Busiest demo scene | Later demo scene |
|---|---|---|---|
| With textures, before | 3,500 | 8,900 | 6,100 |
| After these cuts | 2,100 | 5,800 | 3,900 |
| Needed for full speed | 1,000 | 1,000 | 1,000 |

The opening now shows 28 to 29 pictures a second; the game itself makes 30. The demo scenes are at 10 to 15.

## Where the code sits matters

The console's instruction cache is 16 KB, and each address has exactly one place in it. Two pieces of code that are busy at the same time and happen to land on the same places keep evicting each other. An experiment showed it: moving the drawing code by 2 KB, with nothing else changed, made drawing 30% slower; moving it by 8 KB gave the original speed back.

The translated code is seven times the size of the original, spread over far more cache than the game's authors ever had to think about. The first remedy was to put the busiest small functions side by side at the start of the program, where they cannot collide with each other. It gave 8% inside level 1 (6.1 seconds per 60 video frames instead of 6.7).

It was half a remedy. Everything else still landed wherever the linker left it, and one day two changes that had nothing to do with drawing made the game 8% slower: they had made other files longer, and the scenery's main loop had slid on top of the coprocessor's functions it calls for every corner. Any change could do that, or undo it, so no measurement of a small improvement meant much.

So now the cache is shared out on purpose, in `n64/code.ld`. The small functions that everybody calls own the first part of it, and nothing busy is ever placed over them. The rest belongs to whoever is at work: the scenery's code, then the objects', then the code that turns commands into the console's, each in its own 16 KB of the program but at the same places of the cache. They take turns, so they can share. The compiler already gives every function a section of its own (`.text.<name>`), so this is a list of names in the linker's script. The linker says nothing if a name does not exist or a group no longer fits; `tools/n64layout.py` does. Measured: 5.0 seconds instead of 5.4, with the same code.

Two experiments followed from a profile that no longer moved by itself:

- **A question asked at every write.** The original's processor has a mode, used only to empty its cache, in which writes do not reach memory. `mem_w32` asked whether it was on before each write, and that cost as much as the write. Counted over the reference session: never on; and the only instruction in each executable that could turn it on touches another bit. The N64 build no longer asks (`R64_NEVER_ISOLATED`); if a program ever turned it on, it would stop with a message instead of spoiling memory. 4.7 seconds instead of 5.0. The PC still asks: it is the reference.
- **More optimisation, less speed.** The 60 busiest translated functions compiled for speed (`-O2`) instead of size: 5.0 seconds instead of 4.7. They came out about half as big again, and what they saved in instructions they lost waiting for them to arrive. Here translated code has to get smaller to get faster.

Two more, about waiting:

- **A third picture.** With two pictures in memory, one on screen and one being drawn, a finished picture can only be shown when the screen starts its next pass, and until then there is nowhere to draw: the processor stood still 190 milliseconds of every 4.7 seconds. With a third one it goes straight on: 4.5 seconds. It costs 240 KB, paid for by leaving out of the N64 program what only serves checks on the PC (`R64_SMALL`).
- **Writing without reading first.** When the processor writes to memory its data cache does not hold, it first reads the 16 bytes around. For the list of drawing commands, where everything there is about to be overwritten, that reading is wasted. One instruction tells the cache so (`about_to_fill` in `r64.h`). Worth little here: under 1%.

### Where the data sits matters more

The processor has a second cache, for data: 8 KB, and again one place for each address. I had never looked at it. Then two ROMs with the same changes, one of them with the profiler compiled in but not yet running, differed by 11%, and the one with more code was the faster. Nothing in the program explained it. The addresses did: the original's registers (264 bytes that every translated instruction reads or writes), its fast memory (1 KB), the sound voices, the sums of the mixer and a few dozen loose variables had been left by the linker wherever they fell, some on top of others.

Put side by side they are 7 KB: they fit, with room for the stack. `n64/data.ld` lists them and the Makefile puts them right after the small variables, starting on a multiple of 8 KB. Three ROMs told the causes apart, in seconds for 60 video frames inside level 1:

| | |
|---|---|
| As the linker left it | 4.65 |
| Only the code after the busy groups moved by 352 bytes | 4.45 |
| Only the data side by side | 4.21 |
| Both | 4.17 |

Nearly a tenth of the time without touching the program. The code's share is luck, not a plan, so only the data was kept. `tools/n64layout.py` checks both lists.

### Smaller code is faster code

If more optimisation made the translated code slower because it grew, making it smaller should do the opposite. It did. Four changes, each measured on top of the one before (bytes of the translated executable, tables included; seconds for 60 video frames inside level 1):

| | Bytes | Seconds |
|---|---|---|
| Before | 2,280,634 | 4.21 |
| The program's registers among the small variables | 2,157,022 | 4.14 |
| One question at the start of a block (chapter 4) | 1,600,070 | 4.08 |
| Memory reached through hand-written routines | 1,528,046 | 4.04 |
| The countdown kept in a register | 1,438,106 | 3.96 |

- **Small variables.** One register of this processor always points at a 64 KB area, and what is in there is reached with one instruction instead of three. The compiler puts small variables there by itself; the game's registers are an array, so it has to be told (`GP_AREA` in `r64.h`).
- **Memory.** One of every four instructions of the game reads or writes memory, and each is a call to a small function. An ordinary C function is allowed to spoil fifteen registers and to change any variable, so the compiler has to save and reload everything around it. The routines in `n64/mem.S` promise to touch four registers and nothing else, and `r64.h` tells the compiler so.
- **The countdown.** Every block changes it, so translated code keeps it in a register of its own (`s8`) instead of in memory. The price is a rule: whatever C function the translated code calls and may look at the countdown has to be wrapped (`OUT` in `r64.h`), so that it is put back in memory before and fetched after.

Together with the cheaper projection of chapter 9, which was made at the same time, 3.69 seconds. And the program takes 840 KB less of a memory that was nearly full.

Two of these four had been given up as useless: measured before the data was placed by hand, one had come out 17% slower. It was the data moving, not the idea.

### Memory without a call

A call that promises little is still a call. The profile of a level gave 8% of the time to the routines of `n64/mem.S`, all to find out, nearly a million times every 60 frames, that the address was in main memory after all. The processor can find that out by itself: it has a unit for translating addresses, meant for systems with many programs, that looks at every access and costs nothing while the address is one it knows. It holds 32 entries, each for a pair of pages of the size one likes. So it is told once where the game's 2 MB and the scratchpad are (`guest_map` in `n64/guest.c`, 17 entries), and from then on an access of the game is one instruction of ours, plus one to move the address, and that one is shared by all the accesses that go through the same register.

The points that had to be solved:

- **The unit does not look at the addresses the game uses.** From 80000000 to BFFFFFFF this processor goes straight to memory, and that is where the game's addresses are. So all of them are moved by a fixed amount, kept in a register (`s7`), to a part where they are looked at. (Another way was tried too: the same addresses as positive 64-bit numbers, which need no moving when they come from memory but two instructions when they do not. The same speed within 1%, and it depends on a mode that emulators may not imitate.)
- **Hardware registers are not memory.** Their addresses are in no entry, so the instruction stops with an exception. `guest_vector` sees that it belongs to translated code and makes it look as if that instruction had been a call to `guest_fault`, which saves every register, has the usual C functions do the access, puts the result where the instruction wanted it and goes on after it. Numbers at odd places and the other names of main memory end there too, with the same result as always.
- **Exceptions are slow, so they must be few.** I counted on the PC before writing anything: the game makes some 50,000 hardware accesses per 60 frames, too many. But in the frames counted (level 1, video frames 5,160 to 5,400) no place in the program touched both hardware and memory, and those that touch hardware are in library functions that take the register's address from a table in the executable. The translator can see that (`talks_to_hardware` in `tools/recomp.py`, 87 functions), and leaves them with the old routines. That leaves 3,140 exceptions, and the console counted the same number as the PC.
- **Two addresses for one byte.** Our own C code still reaches the game's memory by its usual address. The data cache chooses a byte's place by the low 13 bits of the address used, so if those differed there would be two copies of the same thing. The game's memory therefore starts at a multiple of 64 KB and the scratchpad at one of 8 KB.
- **The smallest page is 4 KB and the scratchpad has 1.** The 3 KB after it would reach our own variables instead of nothing, and so would addresses from C0000000 on. Counted over every USA level: never, in ten thousand million accesses.
- **No access right after a jump.** The instruction after a jump is executed before it, and cannot be taken up again by itself. The compiler never puts these there, but the assembler did it 4 times in 21,000; it is told not to. (Since 29-12-2026 it can be taken up: in functions by hand the compiler does put them there, "return what this points at", and one level file reads a null pointer in one. The exception says that it was after a jump and where the jump is; we do the access, work out where the jump was going, and go on there: `jump_from`, `n64/guest.c`.)

In milliseconds for 60 video frames, the original session replayed in ares:

| Frame | 600 | 900 | 1500 | 2400 | 4200 | 4800 | 5160 | 5280 | 5400 |
|---|---|---|---|---|---|---|---|---|---|
| Calls | 863 | 2060 | 3333 | 947 | 2232 | 3748 | 3263 | 3244 | 3278 |
| Address translation | 837 | 1951 | 3161 | 940 | 2219 | 3683 | 3098 | 3078 | 3096 |

That is 5% inside the level and 2% over the whole session, with 52 KB less code. Less than the 8% of the profile, because part of what those routines were charged with was waiting for the memory itself, and that wait is still there: it has only moved to the functions that ask.

The first version gained the same 5% inside the level and *lost* 7% in the room between levels. The profile told why: the code had moved, and the function that converts textures had landed on top of the one that calls it. The room the old routines left among the functions that are always at hand is now its (`n64/code.ld`).

How we know it does the same: `make -C n64 test_memory.z64` builds a ROM that tries every kind of access at every kind of place against the C functions (1,609 checks, 962 of them by the exception), and with `EXTRA=-DSHOW_STATE` the game's ROM prints the state of the machine every 60 frames: the 90 states up to frame 5,400 are the same before and after. Not tried on a real console nor in Project64, which is where such a use of the processor is most likely to be imitated badly.

**A mistake worth telling.** For a while the numbers in this chapter made no sense: a build with one more debugging option was 15% slower although the option did nothing during the measured frames, and I blamed the cache for that too. The real cause: the option was passed as `make N64_CFLAGS+="-D..."`. On make's command line, `+=` does not add to what the makefiles set: it replaces it. Those builds had lost the SDK's own options (the processor, the optimisation level, a section per function) and said nothing. Options now go in `EXTRA=`, which the Makefile adds itself, and the objects are rebuilt when it changes. The shift experiment above was run that way too, with all three builds equally handicapped: it shows that placement matters, and its exact figures should not be trusted. When a measurement surprises you, check how the thing was built before explaining it.

## Sound, by a quicker road

The sound chip's own way of working is sample by sample and, inside each sample, voice by voice: 24 voices, 44,100 times a second. It has to be, in general: a voice can bend the pitch of the next one, and the reverb listens to all of them at once. On this console that loop alone would eat a sixth of the processor.

But the game uses none of that. In the reference session not one sample needs it: no bending, no noise, no gliding volumes, reverb off. When that is so, the voices do not meet until they are added up, and the work can be turned inside out: take one voice through all the samples of the frame, then the next. A voice alone is simple. Between two events of its own (its envelope taking a step, its block of 28 samples running out) its loudness and its data stay put, so those samples are a five-line loop, and the events are found by arithmetic instead of by counting. A silent voice costs nothing.

Inside a block of 28 samples only the envelope can change, so the loop runs a block at a time, in chunks of 128 samples so that the running sums stay in the small data cache.

`spu.c` now has both roads and takes the quick one whenever its conditions hold, checked again before every chunk; the slow one remains for whatever the game might do elsewhere. Two things keep the quick road honest:

- `make test` plays the same three voices (different speeds, rising, falling and released envelopes, one that ends) down both roads and compares every sample. Sabotaged on purpose (one wrong shift in the interpolation), it fails at the second sample.
- Over the whole reference session, the sound written by the trace is the same file, byte for byte, with the quick road and with `R64_SPUSLOW=1`: 62 MB of it.

The trace reports how many samples went down each road.

On the console one more saving, this one audible in principle: `spu_half` makes only every second sample, for an output at 22,050 Hz. The voices still advance exactly as before (the game can tell), only what is heard is thinner.

The program pushes each frame's samples to the console's audio output and prints, for scripts that cannot hear, how many it made and the loudest value. Measured: the right number of samples, far from silent, at a cost of 5 to 8% of the frame. Nobody has listened yet. And while the game runs at a third of its speed there is a third of the sound it needs: it will come out in bursts, with silence between, until the speed is there.

**The other way round: faster than the console.** Once the speed came, some scenes (the opening's cut scenes) ran at almost 100 frames a second: the program shows a picture as soon as it is drawn, and nothing held the game back. The sound made in those frames was more than the output could play, and what did not fit was dropped: the cut scenes' sound had holes (heard by the author on 21-12-2026). Now the sound is pushed with "wait until there is room" (`audio_push(..., true)`, in `n64/sound.c`), so the output's own clock paces the game: measured, those scenes take 998 ms per 60 frames, and every sample made is taken. When the game is slower than the console the output always has room, and nothing changes.

### Mixed by the second processor

What is left over is arithmetic: the same few multiplications for every sample of every voice. This console has a processor made for that, the RSP, which does eight at a time. So `spu.c` can now write down what there is to mix instead of mixing it: one entry per *stretch*, a run of samples of one voice in which nothing irregular happens. `n64/rsp_sound.S` does what the list says, and the main processor goes on with the game.

It did not pay at first. A list is only worth sending if its entries are long, and they were not:

| Over the reference session | Before | After |
|---|---|---|
| Stretches | 57.1 million | 7.1 million |
| Samples in each, on average | 1.7 | 14 |
| Envelope steps worked out | 52.2 million | 1.1 million |

Nearly all the cuts came from the envelopes, and nearly all of those were one of two dull cases: an envelope that has stopped moving and goes on taking steps that change nothing, and a voice fading out in a straight line after it is let go. In both the level is known in advance for any sample, so they need not cut anything. That change is good by itself, with or without a second processor.

Everything the game can notice (envelopes, ends of recordings) stays on the main processor, so the state of the game does not depend on any of this. The price is that the sound comes out one video frame later.

How we know it gives the same sound: `runtime/spu_list.h` does in C what a list says, and is the reference. On the PC, 300 random scores must come out equal down the three roads (`make test`), and so does the sound of the reference session, byte for byte (`R64_LIST=1`). On the console, `make -C n64 test_sound.z64` plays random scores through the RSP, and `EXTRA=-DSOUND_CHECK` mixes everything twice while the game runs: 3,968,266 values the same, none different. All in the emulator; nobody has listened.

**And then it was measured, and it lost.** Inside level 1, 60 video frames take 5.0 seconds with the sound mixed by the main processor and 5.1 with the second one. The RSP is not idle: it works out the edges of every triangle, and while it mixes, the drawing waits (0.63 seconds become 0.78). It also takes 147 KB of memory, which is nearly all there was left. So the main processor mixes, and `EXTRA=-DSOUND_RSP` is there for the day the balance changes. The longer stretches, which began as a preparation, stay: they help either way. An estimate made by counting instructions had promised 2%; it did not count the waiting.

**Measured again that evening, it wins.** By then the geometry of scenery and objects was on the RSP too, so one would expect it to have even less time to spare; but that geometry no longer makes the main processor wait for each triangle, and what the main processor does is now the longest part of a frame. Seconds per 60 video frames, the same program both ways:

| | Main processor | RSP |
|---|---|---|
| Opening (frames 600 to 1,560) | 1.80 | 1.65 |
| Inside level 1 (4,800 to 5,400) | 2.74 | 2.59 |
| The whole session up to 5,400 | 2.68 | 2.60 |

The memory it takes came from the copy of the memory card that used to be kept there ("Saving", below). So now the RSP mixes, and mixing on the main processor (`EXTRA=-DSOUND_CPU` for some days) was taken out on 25-12-2026. The lesson is the usual one here: a measurement says which is faster *today*, and the answer is worth asking again when the rest has changed.

### And unpacked by it

The recordings are packed: sixteen bytes for 28 samples, four bits each, and every sample is those four bits, scaled, plus a guess made from the two samples before it. The main processor still undid that, and it was as dear as keeping all the envelopes. Games written for this console had the RSP do it.

Now an entry of the list can also say "this voice goes on to its next block", and carries the sixteen bytes as they are. The RSP keeps for each voice the block it is in, expanded: 1.5 KB in all, where the lists used to carry every expanded block of two frames. So the lists are 33 KB smaller as well. (Since 21-12-2026 not even the sixteen bytes travel: see "Straight to the RSP", below.)

One sample needs the two before it, so eight at a time is out of the question. But this processor's multiplier adds up products as it goes and cuts the result to 16 bits by itself, which is the whole formula, rounding included, in four instructions. `Unpack` in `n64/rsp_sound.S` explains which numbers go in how.

Seconds per 60 video frames:

| | All on the main processor | RSP mixes | RSP unpacks too |
|---|---|---|---|
| Opening (frames 600 to 1,560) | 1.79 | 1.65 | 1.54 |
| Inside level 1 (4,800 to 5,400) | 2.72 | 2.60 | 2.47 |
| The whole session up to 5,400 | 2.65 | 2.60 | 2.49 |

Part of those differences may be luck with the caches: two ROMs that do the same can differ by 2%. The samples are the same to the last bit: `make test`, `R64_LIST=1` over the whole session, `test_sound.z64`, and 2,645,266 values inside the game with `-DSOUND_CHECK`.

### Waiting for nothing

The profile showed the main processor standing still 8% of the time inside level 1, waiting for room in the queue of commands to the RSP. The obvious cure is a longer queue. We tried it, the total did not move, and this chapter said for an afternoon that the RSP "has more to do than it can". That was a guess, and wrong.

Two measurements settled it. The profiler learnt to look at the RSP too (`-DPROFILE`, and `-DPROFILE_WAITS` to look only while the main processor waits): it runs a quarter of the time, so it is far from full; but during those waits it is always busy, nearly always with the list of scenery. That list is one command that takes long, the queue is short, and whatever the game sends meanwhile does not fit.

So why did the longer queue gain nothing? The time of the game itself had gone down by 200 ms in every 60 frames, and something we did not measure had gone up by as much: the sound. There were two lists of sound taking turns, and before writing a new one the program waited for the one before to be mixed, which stood in the same queue behind the same scenery. The wait had only moved.

With three lists nobody waits, and then the longer queue pays. Sound may come out a frame later than it did. Milliseconds per 60 video frames:

| | Before | Three lists, queue of 4,096 words |
|---|---|---|
| Opening (frames 600 to 1,560) | 1,534 | 1,517 |
| Inside level 1 (4,800 to 5,400) | 2,508 | 2,354 |
| The whole session up to 5,400 | 2,516 | 2,450 |

Twice that queue gives the same; a fourth list, 1%, which is within what luck with the caches does, for 45 KB. The program now prints the time of the sound as well, so that it cannot hide again. Two lessons: the parts of a measurement must add up to the whole, and "it gained nothing" needs an explanation as much as a gain does.

The comparison also found an old mistake of ours: many loud voices together passed what 32 bits hold, and the sum came out with the wrong sign. The reference session never gets that loud.

### Straight to the RSP

The plan for the N64 (roadmap, phase 1b) is to stop imitating the PSX where the player cannot tell. For sound that meant asking first what the game actually wants from its sound chip. The trace answers it over the reference session:

- **Recordings**, uploaded with the chip's DMA: 45 transfers, 2.8 MB in all over the session, into the chip's 512 KB. Then left alone: no upload ever lands on a voice that is playing.
- **Notes**: start and stop a set of voices, and for each voice where its recording starts, its speed, its two volumes and the four numbers of its envelope.
- **Questions**: every frame, the level of the envelope of all 24 voices and which voices have reached their end. This is how the game knows a voice is free, and how it waits for speech to finish.
- Never: reverb, noise, one voice bending another, gliding volumes.

So the chip's registers are not something to get rid of: they *are* the game's requests, written by its own sound library. What could go is the imitation behind them, and most of it now has.

**The RSP reads the recordings itself.** Until now every block of 28 samples a voice reached travelled in the list: 16 bytes copied by the main processor, an entry of its own, and a cut in the voice's stretch. Now the list only says where a voice starts and where it jumps back (a recording that loops). The RSP keeps, with each voice's expanded block, the address of the next one, and fetches it from the chip's memory with its own DMA when the samples it is asked for run past the end (`Cross` in `n64/rsp_sound.S`). A stretch can therefore run over any number of blocks. The 512 KB stay (they did until 23-12-2026: "The recordings stay in the cartridge", below): they are the table of recordings, uploaded once by the game, and the only copy; what went is the second, partial copy that travelled every frame. The main processor still walks through each block's flag byte (end of recording, loop point), because the game can tell when a voice ends.

**Only voices that play are visited.** A mask of the voices that may be playing; before, each call looked at all 24.

**Chunks of 128 sums instead of 64.** The RSP adds a chunk of the output at a time in its own 4 KB of memory; a call longer than a chunk is cut, and each cut is an entry for every voice. 128 still fits.

**Samples owed until somebody could tell.** The clock owes the sound chip its samples and the chip used to be brought up to date at every access to it, which with one list is several calls a frame over all the voices. Now (with a list) the samples are made only when the game reads something that moves by itself (an envelope's level, the voices that ended), writes something that changes a voice, uploads, or the frame ends. Writes that change nothing on this road wait: starting or stopping no voice at all, where the next upload goes, which voices feed the reverb. The game cannot tell the difference: the states are the same.

Over the reference session (21,157 frames; the trace with `R64_LIST=1 R64_HALF=1`, that is, the console's way):

| | Before | After |
|---|---|---|
| Calls over the voices, a frame | 10.4 | 6.8 |
| Stretches taken one by one, a frame | 166 | 111 |
| List entries, a frame | 355 | 90 |
| Most in one frame | 1,093 | 552 |

The sound is the same to the last bit: the trace writes the same file as before (`R64_WAV`, 31 MB), `make test` (whose chance test now also makes calls longer than 64 sums), `test_sound.z64`, and `-DSOUND_CHECK` inside the game: 529,200 values of the RSP equal to the C reference in level 1 (frames 4,800 to 5,400, from a snapshot) and 1,323,000 from power-on through the opening, none different.

On the console, level 1 from the snapshot at frame 4,800, profiler builds (`-DPROFILE=5100`), milliseconds per 60 frames from 4,920 to 5,400: 2,448 before, 2,297 after (6% less; part of that may be luck with the caches). The sound code's share of the main processor went from 5.1% to about 3% (`spu_tick` alone was 4.2%; its loop, now `run`, 2.3%). Free memory: from 60 KB to 124 KB in that build, because of the ring below.

**One ring of entries for the three lists.** Each of the three turns kept room for the longest list ever seen (1,280 entries, 40 KB each). Now they share one ring of twice that: a list starts where the one before ended, and back at the start when less than a whole list is left before the end. Most lists are short, so nobody waits. Just after going back to the start, the lists not mixed yet lie ahead, and the new one gets only the room up to them (about 1,100 entries); what does not fit is not heard, and the program prints how many entries were lost (none over level 1). It must never wait there: a first version did, for the list just sent, and that is waiting for the drawing ("Waiting for nothing", above): 1.4% of the time in `rspq_flush`.

**Where in the ring a list goes** was chosen badly, and the European game showed it (21-12-2026): its frames are longer, 50 a second instead of 60, and its lists too, some 900 entries where it lost sound. Going back to the start as soon as less than a whole list was left before the end threw away up to 1,279 entries there, to land where a list not mixed yet could still be: no room at all, and that frame's changes unheard. Now a list goes where there is more room, at the end or at the start. Same ROM, in Spanish, left alone in ares: 6,449 entries lost by frame 7,980 before, 149 by frame 9,600 after. A ring 512 entries longer was tried for those last ones: it pushes the USA game's memory up a 64 KB step, and the run did not get as far as the place that loses them, so it is not in. The USA game loses none either way.

What is still on the main processor, and why:

- **Envelopes, step by step.** The game reads every level every frame, so the level must be exact at any moment, and decay and sustain fall by a fraction of the level, which has no shortcut. Rising and straight-line envelopes could be handed to the RSP as a formula, as the fade after a note already is; inside level 1 envelope steps are only one cut in seven, so it was not done. In a scene with many notes starting (`build/level3.rec`) they are most of the 1,230 entries of its busiest frame. (Since 30-12-2026 they are: "Every envelope is made of straight lines", below.)
- **The registers.** The game's sound library still writes the imitated chip. Replacing the library itself, so that the game asks for a note and the RSP gets it, is the roadmap's "libraries out" (phase 1, step 2).

### Less work per voice on the main processor

On 22-12-2026 a profile of level 1 (`level1s.rec` from the snapshot at frame 14,820) showed the sound chip's C code still taking 7.92% of the main processor (`run` 4.44%, `step` 0.72%, `quick_ok` 0.53%, `envelope` 0.50%, `flush` 0.29%, `ramp` 0.24%; excluding `sound.c`'s `take` and `begin`, 7.35%). Four cuts in `runtime/spu.c` removed work that was being done twice when the RSP mixes from a list:

- **Catch up only the voice that was touched.** Reading an envelope or writing one voice's register used to settle all 24 voices and close the open chunk, even when only one voice changed. Now `sync_voices()` advances only the touched voice(s) inside the open chunk (`v_at[24]`, `chunk_s`), and `finish_chunk()` advances the rest when the chunk closes.
- **Remember an idle envelope interval.** Once an envelope step changes neither level nor phase, its interval stays in `env_held[24]` (kept outside `voice[]` so each voice stays 112 bytes, leaving `data.ld` with 1,024 bytes to spare) until the phase changes, a key event arrives, or an envelope register is written.
- **Skip divisions that cannot cross a block.** `run_voice_list()` skips the division when `pos + pitch * (s1 - s) < BLOCK` and uses a shift when `pitch == 0x1000`; `flush()` skips dividing by `BLOCK` when the stretch ends inside the current block.
- **Split the list road out, and keep its hot path together.** `run_voice_list()` drops the software mixer loop, `spu_mute` checks, and the seventh argument (`full_n`), shrinking from 2,696 bytes (240-byte stack frame) to 2,252 bytes (216-byte frame). `step()` checks the loop flag inline instead of calling cold `load_block()` on the list road, `quick_fast()` checks `plain == 1 && !spu_slow && !spu_mute` inline, and `spu_list_room` moved out of `FAR_AREA` into `.sbss` next to `spu_list_n` (moving it stopped a 1% stall in `flush`). All hot list functions sit together in group 2 of `n64/code.ld` (1,248 bytes to spare).

Level 1 from the snapshot (`level1s.rec`, frames 14,940 to 15,300), four placements of the translated code:

| Placement | Before | After | Change |
|---|---:|---:|---:|
| `+0x0000` | 1,370.7 ms | 1,332.0 ms | -38.7 ms (-2.82%) |
| `+0x0C00` | 1,343.0 ms | 1,309.0 ms | -34.0 ms (-2.53%) |
| `+0x1800` | 1,324.7 ms | 1,288.7 ms | -36.0 ms (-2.72%) |
| `+0x2800` | 1,356.3 ms | 1,337.9 ms | -18.4 ms (-1.36%) |
| **Mean of four** | **1,348.7 ms** | **1,316.9 ms** | **-31.8 ms (-2.36%)** |

Memory left stays 384 KB in level 1 (356 KB later in the run), with 0 list entries lost, all picture sums matching across all four placements, and every `sound:` sample count and peak matching verbatim. In the `spu3` profile (`+0x0000`, 4,052 samples), `run_voice_list` fell from 4.44% to 2.64%, `load_block` from 0.12% to 0.02%, `quick_ok` from 0.53% to 0.15%, `envelope` from 0.50% to 0.17%, the hot SPU subtotal from 5.69% (`run` + `step` + `flush` + `ramp`) to 4.49% (`run_voice_list` + `finish_chunk` + `sync_voices` + `flush` + `step` + `ramp`), and total SPU/sound from 7.92% to 6.00% (excluding `take` and `begin`: 7.35% to 5.38%). Verified with `make test`, `make check` (normal and `FEW=1`), `R64_NATIVE=check` over `level1s.rec` (0 different), power-on WAV comparison (`LIST+HALF == QUICK+HALF`, 24.99 MB; `LIST+FULL == SLOW+FULL`, 49.98 MB), and `-DSOUND_CHECK` on the N64 (132,300 values identical, 0 not). Writing the sound ring through the cache instead of `UncachedAddr` was also tried in `n64/sound.c` and reverted: flushing it cost 0.80% (+2–3 ms per 60 frames in `sound_frame`).

### The same sound with less than half the work

(27-12-2026.) In the heaviest second known the second processor was busy 927 of 1,000 ms, by the emulator's count, which leaves out what a console adds. 374 of them were sound. The main processor spent 160 more writing the lists. Four changes, none of which alters a sample:

**Fetch into vectors.** For each sample the mixer has to look up two of the recording's, the one before the place it is at and the one after. That cannot be done eight at a time. But the program did more than that one by one: how far between the two, the envelope, and putting the four numbers in memory, from where the second half of the work read them as vectors. Some 22 instructions a sample. Now a sample takes eight: is this the end of the block, where is it, bring the one, bring the other, straight into their place in two vectors. All the rest is eight at once, and even that costs nearly nothing, because this processor can start an ordinary instruction and a vector one together. While the samples of one group of eight are fetched, the group before is being mixed in the gaps.

**Unpack without the waits.** A sample of a packed block needs the two before it. The multiplier gives its result four steps later, so each sample waited for the last one, and then for a copy of it. If the two before take turns in two registers there is nothing to copy; and if the sum is put in the right order, with the product that needs the newest sample last, only one step of waiting is left. It also worked out 32 samples of each 28, because 8 goes evenly into 32. The packed block has two bytes of heading, that is, four samples: starting the first group in its middle, at the third byte, gives 4 + 8 + 16 = 28.

**A slow decay is a straight line.** A list has an entry for each stretch in which nothing irregular happens. Counting what cut the stretches in that second gave 17,700 steps of one kind of envelope and some 200 of all the others together. It is the one that falls the slower the lower it is. But in whole numbers it takes 8 off at each step for hundreds of steps, then 7 for hundreds more: it is eight straight lines, and a straight line was already something a list could say. Nobody had looked because on average the stretches were long enough; it takes half a dozen long notes at once to see it.

**Every envelope is made of straight lines** (30-12-2026). The Japanese opening lost sound on the console, and had for days: the ROM printed it, "list entries lost so far 213,261", and nobody was reading that line for that disc. Its instruments start slower than the other discs' do. A slow start is a rise, a rise had an entry for each sample, and four at once asked for 1,602 entries in a frame where 1,280 fit.

But a rise is a straight line as well, or two: the chip goes four times slower above three quarters of the full level. So is a fall that slows down, at any rate, by the argument of the slow decay above: it is a line for as long as the part it takes off is the same whole number. Now one function (`straight` in `runtime/spu.c`) answers for every kind of envelope how many steps like the next one are left, and the entry says how much each takes off, a number that may be negative. The second processor needed no more for it, and three instructions less: it works in 16 bits, where taking off 65,535 and adding 1 are the same.

| Japanese opening | Before | After |
|---|---|---|
| Entries in the longest list | 1,602 | 367 |
| Entries lost in 2,400 frames | 213,261 | 0 |

The other discs lost nothing, but their lists are shorter too: 2,500 frames in each of the 42 level files of the USA disc never ask for more than 409 entries in a frame. The ring stays as it was: there is room to make it smaller the day the 4 MB build needs it.

The chance test caught a mistake at once: the first version took every fall for one at the chip's rate of 8, and while a note is held there are also rates of 7, 6 and 5. After that, 4,000 scores drawn by lot come out the same down the three roads on the PC, and 12 in `test_sound.z64`, in ares.

**A small loop goes round by itself.** Two other moments had 5,000 entries a second that said "go back to the start". They are instruments made with a wave of 28 or 56 samples that repeats while the note lasts. Now the list says once how many blocks the loop has, and the second processor counts them. The main one still knows where every voice is, because the game may ask; it only stops writing it down.

| Milliseconds of 60 frames | `27s1:7140` | `10:6000` |
|---|---|---|
| Sound on the second processor, before | 374 | 273 |
| after | 173 | 130 |
| Its lists on the main one, before | 160 | 61 |
| after | 79 | 63 |

In `10` few notes are long, so its lists were short already; there the gain is all the second processor's.

The way to be sure was the same as always: the random scores of `make test` and `test_sound.z64`, `EXTRA=-DSOUND_CHECK` inside the three games, and on the PC the whole sound of five level files, with lists and without, equal to the last bit.

### The recordings stay in the cartridge

The PSX's sound chip has 512 KB of memory of its own, and until 23-12-2026 the console kept all of it: the game fills it with recordings when a level starts, and the RSP read them from there. That is a seventh of what the game's machine had, spent on a copy of something that is also in the cartridge. N64 games do not do that: they read each recording from the cartridge as it sounds, a little ahead. The third game now does the same (`runtime/spu_cart.c`, `n64/sound.c`; `SOUND_CART`).

**First, what the game really does with that memory.** Measured on the PC over the reference recording and the 42 level files:

| | |
|---|---|
| Of the 512 KB, ever played between one load and the next | 241 KB in the middle case, 377 the most |
| Read by the voices | about 150 blocks of 16 bytes a frame inside a level (2.4 KB), 350 the most |
| Memory read back by the game | never |
| Something written over a recording that sounds | never |
| Reverb, noise, one voice bending another | never |
| Written by hand, not by DMA | one block, when a level starts: a loop where idle voices rest |

So at any moment only a couple of KB matter, and which ones is known in advance: a recording is read from its start to its end.

**What the game uploads, and how it is recognised.** An upload is 64 KB at most, a piece of a page of the level file just as it was on the disc. The cartridge has all those pages, and the packer now leaves the recordings in them uncompressed ([chapter 8](08-fitting-the-cartridge.md#recordings-left-as-they-are)). So nothing has to be copied: the upload is cut into recordings, a sum of each is worked out, and the sum is looked up in an index in the cartridge. What is written down is only "at this place of the chip there is that recording". It takes 6 bytes a piece, and there are some 200 pieces.

The cut has to come out the same in the packer and in the console, so it goes only by what is in the blocks: a piece ends at a block with the "end" flag; silent blocks (all zeros) are apart from the rest and need no copy anywhere; and the heads of the game's own files, which come along with an upload and which nobody plays, are taken as silence. (They could not be looked up: the game has already written its own addresses in some.) Over the 43 runs, 17,794 pieces were looked up, and the only ones not found were 402 single blocks, the last of an upload, half of it whatever lay behind in the game's memory. What is not found is copied: there are 2 KB for that.

**The flags.** The main processor has to know, block by block, whether a recording ends there or goes back to a loop point, because the game asks. It used to look at the block itself. Now it knows by the piece: only the last block of a piece can be an end, and a piece is cut in two at a loop point, so only the first can be one. That also made a loop go away: how many blocks a voice can still go without anything happening is a subtraction.

**Lines.** Recordings come from the cartridge in lines of 512 bytes, into 96 places (48 KB) that all the voices share. When a voice gets to a line, that line is asked for if it is not there, and so is the next one it will want: the one behind it, or the one with the loop point. A line stays until its place is wanted, and the place that goes is the one unused for longest. So a note played again and again, or a short loop, is brought once. Two voices on the same instrument read the same line.

| Place for lines | Lines brought a frame, mean | Wanted at once (four frames), most |
|---|---|---|
| 128 of 256 bytes, 32 KB | 5.1 | 108: sometimes no room |
| 64 of 512 bytes, 32 KB | 3.0 | 68: often no room |
| **96 of 512 bytes, 48 KB** | **2.0** | **68** |

**The RSP did not change.** It reads blocks one after another from an address, and there was already an entry in the lists to say "the next block is at this other place" (a recording that loops). The end of a line is one more of those.

**Hardly anybody waits for the cartridge.** A line takes a tenth of a millisecond to arrive, by DMA, while the game goes on. Requests go into a queue, and the interrupt that says "the cartridge has finished" starts the next one. Lists carry the number of the last request they need. At the end of the frame a list goes to the RSP if its lines are here; if not, it goes with the next frame's: there are three lists precisely because the sound is made ahead. (Only if the oldest of the three were still not ready would the program stand and wait.) With the ends of the lines among them the lists are a little longer, and in one level the ring they share could not hold three of 550 entries: it was made half as long again (40 KB more; no longer needed: "A ring that goes round"). A place is not given to another line until the lists that use it are mixed. In all that was measured no list was ever late, thanks to the line asked for ahead; the late road was tried by lying to the program about when lines arrive, and played the same.

**The sound is the same, and once better.** Compared bit by bit on the PC, where a build made with `make SOUND_CART=1` runs the same code with a file for a cartridge: the reference recording from power-on (17,000 frames) and the 42 level files (12,000 frames each, with the opening, the music's changes and the loads), all equal to the mixing done on the spot. The old way was *not* always equal to it: a list is mixed at the end of the frame, and if a new level's sounds are uploaded in that same frame, the last notes of the old one were played from the new data. It happened in a few frames, a few dozen values each, and nobody would have heard it; now the pieces a list uses are still the ones it was written with.

On the console, `-DSOUND_CHECK` compares the RSP's output with the C version, as before, and now also prints a sum of everything played: the ROM with the chip's memory and the one without give the same sums. (Not the same as the PC's: there the game's notes start some samples earlier or later, because the two count its instructions in another way.) Compared like that: ten level files (02, 05, 0A, 0D, 10, 13, 17, 1C, 1F and 20), 11 to 12 seconds each from a snapshot, and two starts of a level inside the reference recording (from frames 12,180 and 14,400), 19 seconds each: no value different, no entry of the lists lost.

**What it gives.** Level 1 from the snapshot at frame 14,820, seven lines (14,940 to 15,300):

| | Memory left | ms per 60 frames |
|---|---|---|
| With the chip's 512 KB | 320 KB | 1,058 |
| The same, functions placed again | 448 KB | 999 |
| **Recordings in the cartridge, placed again** | **832 KB** | **1,003** |

The first row is the ROM as it was, its functions in the order worked out for a slightly older program. That order has to be made again for each program to be fair, and doing it also frees memory (fewer gaps); so what the recordings are worth is the difference between the last two: 384 KB more, for 0.3% of the time. (The game's memory starts at a multiple of 64 KB, so memory comes and goes in such steps.) With the old order of functions the new ROM takes 1,070 to 1,084 ms.

The start of level 1 is quicker, because a page of sound no longer has to be unpacked: the 60 frames of its first load go from 5.8 to 5.2 seconds, and the next stretch with loads from 2.2 to 1.3 (both ROMs with `-DSOUND_CHECK`, which slows them down).

**What went wrong on the way.** The first ROM sounded wrong in two frames of every three. Each list's output had moved 12 bytes, because of three numbers put in front of it in the same structure, and the RSP can only write at multiples of 8. And the first measurement was 3% slower, for no reason in the code: with 512 KB less in the middle, four small variables of the sound had landed on the same places of the data cache as four others. Those that are looked at for each voice now sit next to the voices ("Where the data sits matters more"). The rest was the order of the functions, which has to be worked out again after a change like this one ("Placed from what really happens").

**Snapshots** hold the chip's memory as it was: not one upload, but what is left of many, one on top of another. So when one is loaded, every block that is not silence is looked up as the possible start of a recording. Of the few KB that are left over (recordings that a later upload has half covered) a part is copied and the rest is not heard; in 84 snapshots of level files, all the sound that followed was the same.

### Sounds that died at birth

"Nearly all the sound effects are missing, in the game and in the menus": the author, 27-12-2026, playing the ROM. The music and the voices were right, and every check of the sound had passed.

**What was compared was not what is heard.** The checks looked at which sounds are started, and all of them were: 12,773 of 12,773 over a level. On the PC the samples were compared too, and there they were right. What comes out of the console had never been recorded. It can be: ares gives its sound to a library (SDL) that knows how to write it to a file instead (`tools/listen.sh`). With a picture of each recording, frequencies against time, one above the other, the opening showed at once the blows and noises that were in the PC's and not in the console's.

**Why.** The game starts an effect, and a little later in the same picture it goes over the sounds that are playing and asks the chip how loud each voice is. One at zero that had been told to start has ended, so its voice is let go. A voice does start from zero, but on the PSX some samples have gone by between the two moments, and a sample is enough: these effects reach full volume with the first. The chip here advances with the clock, and the clock with what each function by hand says it costs. On the console, with all the code by hand and nothing translated in between, the clock often had not moved by even one sample. Zero, let go, never heard. Speech and what begins by another way escaped, and music does not ask. The PC's build charges more time, so it was never seen there: it was one more thing that only looked the same because nobody was watching the right side.

**The repair** is in the hardware layer, where the liberty was taken: a voice that has been told to start and has not made its first sample yet says 1, not 0 (`spu_read` in `runtime/spu.c`, on the N64 only). It is heard, or will be in a moment, and that is what the game is asking.

**So that it does not come back unseen**, the ROM counts the voices let go before their first sample and prints it with the rest of the sound. The only ones left are the 24 voices together each time the game silences the whole chip (at power-on, and when it loads): 72 over 12,900 frames of a recorded session. A figure that is not a multiple of 24 is this mistake again.

Not done: the first two games still keep the 512 KB. They share the page format, so the same way should serve, but their uploads have not been looked at.

### The textures stay in the cartridge

After the recordings, the other 512 KB: the bottom half of the PSX's video memory, where its textures are ([chapter 9](09-drawing-natively.md#only-the-half-of-video-memory-that-holds-textures)). The console never draws with it. It is where `n64/draw.c` reads from when a primitive needs a piece of texture that is not ready, and makes a *tile* of it: a small square, with its palette, in the form the console's drawing chip wants. Tiles are kept, so the same half megabyte is read a lot when a level starts and hardly at all afterwards. The third game can now do without it (`runtime/gpu_cart.c`, `TEXTURE_CART`).

**What the game does with it.** Measured on the PC, with everything drawn, over the reference recording and 42 level files:

| | |
|---|---|
| Uploads of a whole page of 256 by 128 pixels (64 KB) | 995, of 109 different pages, every one bit by bit a page of a level file |
| Small uploads | 740: a row of colours, or a picture of 32 by 64 that moves |
| Drawing into it | the hero's shadow, which on the console is made elsewhere |
| Read back by the game | never here (a few times in a game played by hand) |
| Squares of 32 by 32 texels wanted in a picture | 60 to 200, 275 the most |
| Of those, not made yet | 0.1 to 1.4 a frame; 100 to 250 in the first picture of a level |
| Rows of palettes in use | 60 the most |

There are eight places for pages, and what fills them is always a page of the disc. Only 122 pages of the whole game are textures: 8 million bytes.

**An upload is one number.** The packer leaves those 122 pages uncompressed ([chapter 8](08-fitting-the-cartridge.md#textures-left-as-they-are)). Every page of the game starts with a head of four words, and two of them are its name and a checksum of the whole page; that is enough to know which one it is, with nothing to add up. So when the first four words of an upload of that size arrive, the page is looked for in a table, its number is written down, and the other 16,380 words are not even read.

**Blocks.** To make a tile, some rows of a small part of the page are needed, now: the primitive is waiting. In a picture 512 bytes wide, a square of 32 by 32 texels is 32 pieces of 16 bytes, each 512 after the last: 32 trips to the cartridge. So the pack keeps the page cut in blocks of 16 bytes by 32 rows, and the usual small tile is one block, one trip, about a tenth of a millisecond; a big one takes four to eight. Blocks of half the height were tried, in case half of what came was not wanted: exactly twice as many came, so all of it was.

`gpu_part(which, row, x, n)` gives those pixels as if the whole row were there, putting the pieces side by side. Without `TEXTURE_CART` it is the row itself, and the code that makes tiles is the same for both. The last 32 blocks are kept (16 KB), and 8 KB of palettes: they are asked for again more often than texels, and come from the cartridge in pieces of 16 bytes, not in blocks.

**What is not a page** is written where the original would have it: the block that is touched gets 512 bytes of memory of its own, with what was there, and gives them back when another page comes. That takes care of the small uploads and of anything not foreseen. The most seen is 120 blocks (60 KB), while the talking heads are on the screen.

**Checked.** On the PC, `make SOUND_CART=1 TEXTURE_CART=1` draws everything through this. A sum of the whole machine, the two pictures and all the textures included, every seven frames (`R64_SUMS=7` in the trace): the reference recording from power-on, 17,000 frames, and some 660 frames of each of the 42 level files from snapshots, all the same as the usual build. On the console, the pictures dumped by the ROM with the textures in memory and by the one without, from the same snapshots: 41 of the 42 level files, three pictures each a second apart, not one pixel different (`3A` draws nothing at that moment).

**What it gives.** 512 KB of memory, and no time. Both ROMs with their functions placed by the same tool, mean of seven lines:

| | Memory left, textures in memory | From the cartridge | ms per 60 frames | |
|---|---|---|---|---|
| Level 1 (`level1s.rec`) | 733 KB | 1,245 KB | 1,012 | 1,013 |
| `05` | 733 | 1,245 | 1,234 | 1,238 |
| `0A` | 702 | 1,211 | 1,237 | 1,222 |
| `0D` | 733 | 1,245 | 1,098 | 1,046 |
| `10` | 733 | 1,245 | 1,598 | 1,478 |
| `1C` | 733 | 1,245 | 998 | 1,003 |

Of eleven stretches the worst is `1C`, 0.6% slower; the mean is 1.2% faster, most of it luck of the placement. Inside a level, bringing textures takes 0 to 9 ms of each 60 frames.

**The start of a level is faster**, although that is when most tiles are made: the pages of textures are no longer unpacked. The 60 frames of the longest load go from 5.2 to 4.1 seconds before level 1 and from 6.1 to 5.0 in the hub; the second in which the first pictures are drawn takes some 100 ms more.

The start-up screen, on a console with no Expansion Pak, used to borrow the memory of the textures for its own. It now borrows the start of the game's. Tried in the emulator with 4 MB: it comes up and says that the pack is missing.

## The controller

The game reads its pad through the controller port we imitate (`pad.c`), which wants 16 bits from the platform, one per button, clear when pressed, and the position of the sticks. On the PC the keyboard fills them in; on the console, `read_pad` in `n64/main.c` does, once per frame, from the first controller.

The two pads do not have the same buttons, so the mapping goes by where the hands are, not by what is printed on the buttons:

| Original pad | This console's controller |
|---|---|
| Left stick | Stick |
| Directions | Direction pad |
| Cross (jump) | A |
| Square | B |
| Circle | Z, or C down |
| Triangle | C up |
| Upper shoulder buttons | L and R |
| Lower shoulder buttons | C left and C right |
| Start | Start |
| Select | nothing yet |
| Right stick | nothing (the game was not seen using it) |
| Motors | Rumble Pak |

The program prints the 16 bits whenever they change. Not tried by a person yet: a script cannot press buttons on someone's desktop.

### Vibration

The game sees the original's controller with two sticks and two motors (chapter 3). The stick goes in as it is, scaled: its axes reach about 80 in each direction, the original's 127. Pushed halfway, the hero walks.

The Rumble Pak has a single motor that is on or off. The original's small motor is the same, so it passes through. The big one has 255 strengths, and those become a share of the time: at half strength the motor is on in one frame out of two, at a quarter in one out of four. A motor is too heavy to follow that, so it should turn slower rather than stutter; *should*, because nobody has held it yet. `vibrate` in `n64/main.c` does it, once per turn of the main loop, and with nothing asked the motor is off. The controller has one slot and games are saved in the cartridge, so the Rumble Pak can stay in it. The ROM's header says so too: emulators and flashcarts read there what to plug in.

Checked in ares with a ROM that plays a recording with this controller (`REC=<recording> EXTRA=-DREC_DUALPAD`; without the option a recording gets the plain one): the opening scene asks for the small motor at video frame 3,575 and lets go at 3,595, and for the big one from 3,739 to 3,747, the same frames as on the PC, and libdragon finds the Rumble Pak and reports it on and off accordingly.

It is not free. This controller's conversations are longer, and the game repeats its orders about the motors for ever (chapter 3): in the opening, the only stretch that is the same with both controllers, 60 video frames take 2 to 3% longer than with the plain one.

### A person's game, kept

The author played the first and third levels in ares on 21-12-2026 and saw things worth a second look (some lighter and darker polygons in the water pits, a black square during transitions). That game could not be played again: the program printed each change of the controller, but not the frame it happened in. Now it prints `pad XXXX from frame N, kind K, sticks a b c d` whenever the buttons, the kind of controller or a stick change, and `python -I tools/padlog.py <ares output> <out>.rec` turns those lines into a recording (`<out>.rec`, and `<out>.sticks` for the sticks, 5 bytes a frame as the PC writes them). It plays on the PC (`trace.exe ... <out>.rec` with `R64_STICKS=<out>.sticks`) and on the console (`make -C n64 REC=<out>.rec STICKS=<out>.sticks`, with `-DDUMP_PICTURE=<frame>` to see a picture). Checked by going round: a ROM playing the reference session printed its controller, and the recording made from those lines is the same as the original, byte for byte, for 2,700 frames. A recording with the sticks away from the centre has not been played again yet.

## Saving

The original saves on a memory card; `pad.c` and `cardfs.c` already imitate one, as 1,024 sectors of 128 bytes (chapter 3). A cartridge of this console can carry a battery-backed memory of its own, and flashcarts offer one that holds exactly the same 128 KB (no cartridge sold at the time had that kind: theirs held 32 KB, or 128 KB of another memory, FlashRAM, which is written in a different way). So there is nothing to convert: the whole card lives there, in the format other PSX emulators use.

`n64/main.c` does two things. At start it reads the save memory; if it begins with a card's signature, that is the card, and if not, it writes a freshly formatted one and reads its first sector back to see whether it stayed. After that, every sector the game writes is written to the save memory at once (`card_written`, a hook in `pad.c`), so there is no moment when switching off loses a save that the game has called finished. The ROM's header says which kind of memory it wants (`N64_ROM_SAVETYPE = sram1m` in the Makefile): emulators and flashcarts read it there.

Checked in ares, with recordings instead of hands: one ROM walks to the save screen and saves, and the save memory then holds the game's file in the card's directory; another starts from a card written on the PC and loads it: the pause menu shows its name. One trap: the emulator writes the save memory to disk when its window is closed, not when it is killed.

At first the program also kept a copy of the whole card in memory, as it does on the PC. Nothing needs it: the game looks at the card only in its save screens, and one sector takes the cartridge a moment. Now `card_fetch`, the other hook in `pad.c`, reads each sector from the cartridge when it is asked for, and 128 KB of memory are free for something else.

Not tried: a real cartridge, and the other ways of saving this console has (a Controller Pak).

*1-1-2027, Project64.* Tried on Linux under Wine, in a folder of its own, 3.0.1 and a build of 4.0 (6174), with the graphics plugin they propose. The ROM loads, its name is in the window's title, and nothing more: black, and not one picture shown. But a ROM of ten lines made with the same SDK, which only fills the screen and writes a number, does exactly the same in both. So it stops before any code of ours, most likely in the start-up code that the SDK puts in every ROM, and there is nothing to mend in the game for now. The SDK's own documents say that it is made for the console and that emulators that are not exact, this one among them, may not run it. Not proved: no ROM known to work in Project64 was at hand to see that it runs well under Wine; someone with Windows should try once. Until then, ares.


### A counter in the corner

Asked by the author on 21-12-2026: the pictures that the console showed in the last second, in a corner. It began as green digits of seven bars like a digital clock (`draw_counter` in `n64/draw.c`), each bar a filled rectangle, so that no font was needed; the first two games still have those. Since 27-12-2026 the third game's are the game's own digits, and the player switches the counter on in the page of options ([chapter 15](15-options.md#the-counter)); it starts switched off, because the original has none.

It depends on the real time, so a ROM that replays a recording does not draw it: those pictures are compared with others, and must not differ. To watch a replay with it, build with `EXTRA=-DSHOW_COUNTER`.

## The first screen

Before the game, the ROM shows the project's logo and what somebody reporting a problem would be asked: which version of the code it was built from (with a `+` if there were changes not saved in git), from which disc, with which options, whether the console has the Expansion Pak, and what is plugged into the controller (Rumble Pak, Controller Pak...). It lasts three seconds. **A** goes on at once, **B** stops the clock so that everything can be read, and then A goes on.

The line about the Expansion Pak is the important one, because without it the game cannot run, and a black screen explains nothing. But can a program that needs 8 MB start in a console with 4, to say so? It can. What is copied from the cartridge, code and tables, ends below 2 MB; the rest of the 6 MB are empty tables that take no room in the ROM and are only a problem once somebody writes in them.

What such a console does not have is anything to hand out: the memory that `malloc` gives begins after those tables, above the 4 MB, and the SDK asks for it to show a picture, to find files and to attend the controller. So there it is lent some: the table that would be the original's video memory lies below the 4 MB, and nobody will use it because the game will not start. Two attempts failed before that worked. Doing without the SDK crashed, because opening the ROM's files asks for memory too. Lending it at the start of `main` hung forever waiting for the controller: the SDK asks for memory *before* `main`, to note who attends each interrupt, got none, and said nothing. So it is done in `sbrk`, the function where every request ends, and the linker is told to put ours in front of the SDK's (`--wrap sbrk`).

`n64/splash.c` is all of it, and `tools/splash.py` shrinks the logo to 208 x 144 points when the ROM is built. Checked in ares with 8 and with 4 MB (`--setting Nintendo64/ExpansionPak=false`), with both accessories, and with both buttons pressed by a script.

## On a flashcart

Not tried yet. What the documentation of one of them, the open source [SummerCart64](https://github.com/Polprzewodnikowy/SummerCart64), says about what this ROM needs (read on 20-12-2026):

- 64 MB for the ROM: the one from the USA disc takes 54.5 million bytes.
- Saved games in 128 KB of memory in the cartridge ("SRAM 1 Mib"): it has that kind, and keeps it on its SD card. Our ROM says in its header which kind it wants, in the format that homebrew programs use, and the cartridge's menu reads it.
- But those 128 KB are the last ones of the same 64 MB. A ROM that saves this way should not pass **66,977,792 bytes**, unless the cartridge is told to keep the end of the ROM elsewhere. It matters for a ROM with several languages.

The doubts are about the console, not the cartridge: the address translation and the second processor's programs were only ever run in an emulator.

## See-through things, and lines

The original graphics chip can mix a primitive with the picture behind it in four ways: half of each, back plus front, back minus front, and back plus a quarter of the front. This console's blender does one thing reliably: front times *a* plus back times one minus *a*. (It can add, on paper, but a sum that overflows wraps around to dark instead of stopping at white.) So `n64/draw.c` translates, choosing *a*:

| Original | Here |
|---|---|
| half of each | *a* = 1/2: exact |
| back + front | *a* = the front's brightness, texel by texel; the front as bright as its colour can be (see "Light", below) |
| back - front | black, with *a* = how much is taken |
| back + front/4 | as adding, a quarter of it |

The first attempt used a constant *a*, and the first look inside a level showed why that is wrong: the hero stood on a dark square. Asking the PC build what is drawn there (a temporary probe in `gpu.c`) gave two facts worth keeping:

- **The shadow is a mesh, not a picture of a shadow.** Many small triangles that follow the ground, all with the same flat grey texture, each corner with its own colour: grey in the middle, black at the rim. "Back minus front" then takes a lot in the middle and nothing at the rim. The amount is in the colours, so *a* has to follow them. For this mode the tile's palette is converted to "black, with alpha equal to the texel's brightness", and the corner's alpha carries the colour's share.
- **The hero is drawn "see-through".** In a texture the original mixes only texels that carry a mark, and draws the others solid; the hero's textures have a few marked texels among hundreds of plain ones. Mixing the whole primitive would have made him a ghost. A tile most of whose palette carries no mark is now drawn solid, whatever the primitive says.

These are approximations. The exact answer for mixed tiles is to draw twice (solid texels, then marked ones); it costs speed and waits until something visibly needs it. The corrected version still showed a square, for a different reason: see [chapter 9](09-drawing-natively.md).

Lines are drawn as strips one pixel thick, two triangles each.

## Inside a level, without hands

A script cannot press buttons on someone's desktop, but the ROM can press them itself: built with `REC=<recording>`, it carries a pad recording (the same two bytes per frame the PC window records) and plays it instead of reading the controller. With `EXTRA="-DDUMP_PICTURE=5000"` it then writes out the first picture from video frame 5,000 on.

The author's recorded session through level 1, played this way, stays in step with the PC: at frame 5,000 the hero stands at the same spot of the same path. Scenery, textures, crates, the hero and the far tents are right; the shadow was the square described above.

And the speed is not the demo's. Sixty video frames take about 14 seconds: two pictures a second. In the self-playing demo two thirds of the machine's time were waits for the next frame, which we skip; inside a level the game works all the time. The profile there (percent of time):

| Part | % |
|---|---|
| Translated code, nearly all of it the game's hand-written drawing routines | 24 |
| Turning drawing commands into the console's (`rdpq_triangle`, `command`, `tile_for`, `gpu_gp0`...) | 22 |
| The interpreter. Not level code, as first written here: the hand-written routines jump to addresses kept in registers, some into the middle of a translated block, and the interpreter bridges the gap | 14 |
| The imitated 3D coprocessor | 11 |
| Charged to unpacking pages by the profiler's coarse steps; it was the coprocessor's functions next door (nothing is read from the cartridge in these frames) | 6 |
| Sound | 3 |
| Everything else | 20 |

### The drawing, written again

That second row was then taken apart. A picture is over a thousand primitives, nearly every one with a tile of its own, so what each costs the processor is what counts. The library's calls for triangles, textures and modes take floating point numbers and work everything out every time. `n64/draw.c` now writes the same commands itself:

- **Triangles in whole numbers.** The second processor (RSP) works out the edges; it only wants three corners. A four-sided polygon is two triangles sharing two corners, so the fourth corner is sent alone: 30 words instead of 44. Each corner already has room for its distance, for correct perspective later.
- **Modes worked out once**, then sent as they are.
- **A bigger cache with two sizes of tile**, 192 small and 96 big. Most patches fit in 32x32. Inside level 1, conversions went from about 1,000 per 60 frames to about 50.

`n64/test_draw.c` runs on the PC, with stand-ins for the library that take notes, and compares the words of 464,880 random triangles with what the library's own formula gives.

Turning commands into the console's went from 3.4 to 0.8 seconds of every 60 video frames.

Looking for differences between the old pictures and the new ones explained two oddities of the first picture from level 1:

- **A gap in a stone wall.** The graphics hardware runs behind the processor. A tile was being given to a new texture while a triangle that used the old one was still waiting to be drawn, so the wall came out as grass. A tile used in this picture or in the last one is now left alone.
- **A striped object at the bottom.** Polygons that stick out of the game's window. The original cuts them there; we did not, and the whole picture was also 12 lines too high.

### Light

For a while everything that adds light left a stain: lightning was a dark blue band, dust a smudge. The amount *a* came from the corners' colours alone, so an almost black texel covered the background as much as a bright one.

Now the amount travels with each texel, and the colour is sent at full strength, so what comes out is *front + back times (1 - a)*. Over black that is exactly the sum. Over something bright it adds less, and it never passes white. The tile's palette has room for two numbers per colour: one is the amount, the other how much nearer to white that texel is than the light as a whole, without which lightning lost its white core.

One thing cannot be had: with a single *a* for red, green and blue, coloured light cannot be right over black and also never take anything from a bright background. A quarter of white is mixed into it as a compromise (`WHITER`). Measured over every such pixel of the reference session, with a model of the formula on the PC, in levels from 0 to 31:

| | Before | After |
|---|---|---|
| Average error | 5.96 | 2.37 |
| Worst error in one colour | 23 | 30 |
| Pixels that get darker | 30.3% | 2.5% |

The worst case is worse and everything else much better. Strong glows are still paler than the original's. The quarter-strength way of adding does not appear in that session, so only `n64/test_draw.c` has tried it.

### Nineteen seconds at the level hub

Playing, the author found that stepping on a platform to enter a level froze the game for several seconds until the portal appeared. The same happens in the reference session: three stretches of 60 frames took 5.6, 19.2 and 9.5 seconds. The profiler, pointed at the worst one, gave 88% to `memcmp`. Code in level files is recognised by its contents (`level_find` in `runtime/interp.c`), and a piece found before was compared again, whole, every time the game went into it. On the console only the extra code file is translated, 14 KB, and that is the hub's code: the portal runs it thousands of times a frame, and it leaves to the interpreter at every tick of the clock. Now a piece found before is compared again only if memory may have been written in bulk since (a DMA, a kernel call: `mem_epoch`) or a new video frame has begun; otherwise the word where it is entered is enough. Code arrives by DMA, and the game does not write it by hand and run it in the same frame. The two stretches take 2.7 and 2.4 s now. The sweep of the 42 level files and the reference session give the usual states on the PC, where this code runs too. The 5.7 s left is loading level 1: of those, 1.3 s is unpacking 27 pages.

### Code from level files

The machine code inside level files, 57 pieces on the USA disc, is 1.6 MB once translated and compiled for this console. The ROM has about 104 KB of memory to spare, so until 21-12-2026 only the extra code file was linked and the interpreter ran every piece. Which pieces matter was measured on the PC first: `R64_UNITS=<from>,<to>` in the trace counts, between those video frames, how often each piece is entered and how many instructions run inside, and a build linked like the console's says how many it would have interpreted:

| Where (frames) | Level code interpreted per 60 frames | Pieces running |
|---|---|---|
| Opening scene (600-1,560 of `level1b.rec`) | 0 | none |
| Level hub (3,180-3,360) | 9,700 | 5 |
| Level 1 (4,800-5,400) | 22,500 | 6 |
| Name of a saved game (16,200-16,380 of the author's third game) | 157,500 | 6 |

The pieces each place needs add up to 90 to 175 KB compiled: none of the three fits whole, and loading them per level from the cartridge would not change that. But a few small pieces carry most of the work. Four were chosen: three that level 1 runs often (8, 6 and 4 KB) and one, 28 KB, that is two thirds of all the level code at the name screen. They are listed by their sums in `n64/Makefile` (`LEVEL_CODE_usa` then; since "All of it, from the cartridge", below, only the second game has such a list, `LEVEL_CODE_usa2`); `tools/recomp_levels.py ... module=<sum>,<sum>` translates only those, and prints every piece's sum.

The first ROM with them was *slower*, and finding out why gave more than the pieces themselves. A piece found in memory was checked again, whole, every time memory might have changed, and that "might" was every DMA and every kernel call: some 23 times a frame. Each check went over every piece, once for each of its entry points, and also over pieces that were only candidates because an interpreted instruction had the same word as one of their entry points. On the PC trace that was 12 million words compared per 60 frames at the name screen. Three changes brought it down to 0.7 million:

- Only what writes memory moves the count: a DMA into memory (not the drawing list going out), the kernel's copies, fills and file reads, and every new video frame.
- The answer for a piece at a place, yes or no, is kept until then, instead of being worked out again for each entry point.
- Before summing, the piece's second word (the level entry's name) must be there: most candidates stop at it.

The check itself is now two sums over the piece's words instead of a comparison with a copy of them: the copies are gone from the ROM (14 KB for the extra code file alone). The table that remembers the answer per address went from 4,096 places to 2,048 (80 KB to 40), with no change in speed; that made room for the pieces below the next 64 KB step of the game's memory, so the playing ROM still has 104 KB free.

Measured from snapshots (below), seconds per 60 frames, first 60 frames left out, against the same ROM without the change:

| | Before | After |
|---|---|---|
| Level hub, frames 3,180-3,360 | 1.97 | 1.83 (-7.5%) |
| Level 1, frames 4,860-5,400 | 2.36 | 2.24 (-4.9%) |
| Name screen, frames 16,200-16,380 | 4.23 | 3.81 (-9.9%) |

Only the name screen's gain is fully explained by work removed. The checks alone, with no piece linked, gave about 1.4% everywhere; the large piece alone, which neither the hub nor level 1 runs, made them 4-6% faster too. That is where code and data fall in the caches, which this console is sensitive to (see "Where the data sits matters more"): part of the gain in those two places could go away with an unrelated change. The states every 60 frames are those of the ROM without the change, from all three snapshots; on the PC, `make check` and the 42 level files give the usual states. Europe and Japan link no piece (no list for them) and have not been run with the new checks.

**Two more pieces, once there was memory** (21-12-2026). The four were chosen with 104 KB free. The same day the CD drive, half of the video memory and more went away, and over 600 KB were free, but nobody went back to the list. A profile of `level1s.rec` did: the interpreter was at 6.4% of the main processor, and `R64_UNITS` showed that of the six pieces running there, three were not linked, the busiest one among them. Level 1 from the snapshot, frames 14,940 to 15,300, milliseconds per 60 frames:

| Pieces linked | Time | Memory left |
|---|---|---|
| The four | 2,486 | 616 KB |
| And `3DA5FD48...` | 2,362 (-5.0%) | 552 KB |
| And `9960B547...` | 2,308 (-7.2%) | 488 KB |
| And `E86C722D...` | 2,413 (-2.9%) | 424 KB |

The sixth hardly runs (3,900 instructions in those seconds), and with it the ROM is slower than without: that can only be where things fall in the caches, so part of the other gains may be too. Two are in. The 17 pictures whose sums the ROM prints are the same as before. A choice made for lack of something is worth looking at again when there is plenty of it.

**Rechecked on 22-12-2026 (`E86C722D...` stays out).** Running `R64_UNITS=14940,15300` on `level1s.rec` (and `14820,17000` over the whole snapshot) confirmed that the five linked pieces already cover almost all level code running in level 1 (`3DA5FD489A65704B`: 183,454 instructions; `CA97828C857AB33D`: 141,968; `C2ACB4F64055B621`: 52,815; `1E05AD9BF2584824`: 32,666; `9960B547BA8BF882`: 28,011). The only unlinked piece seen was `E86C722D39377422` (1,217 words): 136 entries and 6,422 instructions in frames 14,940 to 15,300 (397 entries and 18,824 over 14,820 to 17,000, under 1% of level code), and only 281 instructions remained interpreted across all 2,180 frames. Inspecting `interp_run` (2.83% in `spu2`, 2.2% in `spu3`) showed its hottest lines are not interpreting missing code but entering and leaving compiled code (`recomp_code`, `recomp_quick`, `interp_event`, returning from `recomp_run`/`ENTER`, and the `level_find` cache-hit check), largely from the 51,576 entries into inline machine code inside scripts (`op 49`). Measured across four placements of the translated code (`level1s.rec`, frames 14,940 to 15,300):

| Placement | Without `E86C722D...` | With `E86C722D...` | Change | Memory left (level 1) |
|---|---:|---:|---:|---:|
| `+0x0000` | 1,332.0 ms | 1,342.6 ms | +10.6 ms (+0.79%) | 384 KB |
| `+0x0C00` | 1,309.0 ms | 1,299.4 ms | -9.6 ms (-0.73%) | 320 KB |
| `+0x1800` | 1,288.7 ms | 1,319.9 ms | +31.1 ms (+2.42%) | 320 KB |
| `+0x2800` | 1,337.9 ms | 1,276.9 ms | -61.0 ms (-4.56%) | 320 KB |
| **Mean of four** | **1,316.9 ms** | **1,309.7 ms** | **-7.2 ms (-0.55%)** | **320 KB** |

The mean gain (-0.55%) is well under 2% with large cache-placement swings (+2.42% to -4.56%), and three of the four placements drop 64 KB (384 KB to 320 KB in level 1, which falls below 300 KB later in the run). `E86C722D39377422` was not added to `LEVEL_CODE_usa`.

**Checked only where something was written** (22-12-2026). With the interpreter's share down, the next profile had the check itself at 3.5% of level 1: every piece in use summed again after each write in bulk, wherever it went, and in every video frame. Most of those writes go nowhere near code: the ordering table emptied, sound, a few bytes copied. Now whoever writes says where (`level_written`), the pieces found since the last check are kept in a short list, and only a write over one of them makes all be summed again. In case the game ever wrote code by hand, which has not been seen, there is still a check now and then (every eighth frame at first). Level 1 went from 2,126 to 2,050 ms per 60 frames, the 3.5% the profile promised.

How often is now and then? Even eight times in 60 frames, that check was 1.7% of level 1. So the trace was made to work out the sums at every single entry into level code, with no check by time at all, and to say when the remembered answer was out of date: never, in the session to level 1 (102,000 entries) nor in the 42 level files played by the automatic player (6.3 million entries). It is now made once in 64 frames, a little more than once a second.

### All of it, from the cartridge

Six pieces of 57 were chosen looking at level 1, and when every level was timed ("All the levels, at last", below) the planes showed what that means: their code was not among the six. All of it, compiled, is 1.4 MB. But a cartridge is read twenty times faster than a CD, and no level uses more than twelve pieces. So since 22-12-2026 every piece is translated and in the ROM, and in memory only the ones running.

- **One stretch of memory, 272 KB** (`level_room`, `n64/levels.c`), where the pieces take turns. It is less than the six pieces took when they were part of the program, always there.
- **Each piece has its place in it**, always the same, so it can be compiled and linked like any program and copied as it is, with nothing to correct after reading it. Two pieces may have the same place, or part of it, if they never run in the same level. `tools/levelcode.py place` works the places out: a list (`n64/level_use.txt`, counted on the PC with `R64_UNITS`) says how much each runs in each level, and overlaps are paid for with the instructions of the one that runs less. With 272 KB nearly nothing is paid; with 240, three times as much.
- **They are linked after the program**, each on its own (`levelcode.py bind`), because they call it: they need its addresses, and it needs from them only their places. All go in one file of the ROM, 1.5 MB.
- **They are brought when the game first runs them.** Finding out that a stretch of the game's memory is a piece we have translated was done already (`level_find`). Now it asks one thing more: is the translation in memory? If not it is read, 1 to 28 milliseconds, once per level. The table of entry points of all the pieces went from two words each to one: 30 KB.
- **What is written by hand of a piece goes with it** (since 25-12-2026; `runtime/level_natives.txt`, chapter 11, "The code of the level files"): its originals are left out, and each piece is linked with a copy of the functions of ours that it calls.

What if two that share a place do run at the same time? Bringing one, then the other, picture after picture, would cost more than interpreting. So the one that is there stays while it has been used in the last four frames, and meanwhile the interpreter runs the other, as before. (With half a second instead of four frames, going back from a level to the hub took a second longer: the hub's code, 145 KB, waited for pieces that nobody used any more.) And one whose functions are still under way, waiting for something they called, is never written over.

Milliseconds per 60 frames, the worse of the two moments of each level file:

| | Up to 1,200 | 1,200 to 1,500 | 1,500 to 2,000 | Over 2,000 | Mean of the 42 |
|---|---|---|---|---|---|
| Before | 14 files | 11 | 4 | 13 | 1,622 |
| After | 18 | 7 | 7 | 10 | 1,469 |

| Plane levels | Before | After | |
|---|---|---|---|
| `13` | 3,370 | 2,023 | -40% |
| `1F` | 2,788 | 1,719 | -38% |
| `17` | 2,598 | 1,733 | -33% |

(Before: the ROM of the evening, without the rarest word. The new placement of the functions is in it too, some 5% in most files.) Of the 84 moments one was slower, `03` at frame 9,120, by 2.6%. The interpreter did not run a thing there: the lists of misses said that the corners of the object at hand (`kept`, `model` and `pose` in `objects.c`) had fallen, with everything that moved, on the places of our own stack in the data cache. They are now beside the other busy data (`n64/data.ld`): 7% less in that file, 4.6% in the second game's river. In the planes the interpreter is now 3% of the time and the slowest thing is drawing. The slowest file is now `05` (2,366), and a seventh of its time is textures converted again and again, some 3,500 pieces a second: chapter 9, "A full shelf", has why and the cure.

Level 1 takes 1,044 ms (1,061 before: its pieces are the same as always, but now `tools/cachetrace` knows where they are and keeps the rest of the program out of their way), with the same pictures and the same 384 KB left. The least that any level leaves is 352 KB, as before. The states of the machine every 60 frames were compared with those of the ROM as it was (an option of then, `LINKED_LEVELS=1`): in a plane level the seven are equal; in one that goes back to the hub, six. In the other three words of memory differ, just past the last drawing command of a picture: whoever writes a command tells the data cache not to fetch the line it is about to fill (`about_to_fill`), and the end of the last line keeps what the cache had there, which depends on where our own code is. Nobody reads it. On the PC, with those pieces translated or interpreted, all of memory is the same.

Only for the American disc of the third game: the others have no list of what runs where. The first game has no use for it; the second links five pieces.

### Called, not looked for

In level file `13` (24-12-2026) `interp_run` was 75 ms of every second, and it interpreted nothing. A third of the scripts' busy instructions are machine code written inside the script, and translated code did not know how to call that: it handed the address back, which undid every C call under way, and from there on each return went through `interp_run` too, more than 16,000 times a second.

- **A call is a call.** `level_call` enters level code on top of whoever called it. The code inside scripts ends with a jump that notes in a register where the script goes on; translated as a call, the rest of the script ran on top of it, deeper each time. It is a return. A jump through a table to a case that the translator had made a function of its own goes straight there too. `interp_run` goes round about 1,000 times in 150 frames now, where the first of these steps alone left 41,000.
- **The script interpreter makes its busiest calls itself** (`call_out`, `runtime/n_script.c`): the code inside the script, the questions about distances and directions (`script_question`, now ours as well) and "show this frame". If a call does not come back, because of an interrupt or a new video frame, everything is as the original has it and the game goes on from there as before.
- **One table instead of a tree.** Each piece begins with a `switch` over all its ways in. The compiler made comparisons out of it, about eight for a visit, each in another line of the instruction cache. A table of distances does it in one step. And the time is charged once a run, with the rare case written once for the whole piece. The 58 pieces went from 1,504 KB to 673, so the room they take turns in needs 208 KB and not 272. (Since every function in them is by hand, a few comparisons again, and 104 KB: chapter 11, "Batch 28".)

| From frame 6,000, ms per 60 frames | `game` before | Now | Worst second before | Now |
|---|---|---|---|---|
| `13` | 1,029 | 881 | 1,118 | 1,003 |
| `05` (nearly all of it from chapter 9, "Specks that fly past") | 1,023 | 714 | 1,106 | 1,005 |

`game` is the mean of the seven seconds, in ares' timing, before the code is placed again: in `13` a quarter of the time is still waiting for code. A second that takes 1,000 is at full speed.

On the PC, with our own functions off, both programs end in the same state from three snapshots, and every way into the 58 pieces gives what the interpreter gives (`tools/fuzz.py ... levels=`). With them on, only a few words that hold clock readings differ, as our functions take no time.

### What is left

Thirty pictures a second need seven times the speed first measured. No tuning gives that. The drawing routines, the coprocessor they drive and the commands they emit are 57% together, and they exist only to feed a graphics chip this console does not have: that block has to be understood and rewritten for the chip it does have. The plan is in [the roadmap](roadmap.md).

## Starting from a snapshot

Every measurement inside level 1 used to replay the author's session from power-on: the opening, the menus and the hub before frame 4,800, where the level starts in earnest. In ares that is about ten minutes before the first number worth having.

A *snapshot* skips them. It is everything the original machine holds between two video frames, written to a file: main memory and the scratchpad, video memory, the sound chip's memory, the processor's and the 3D coprocessor's registers, and the state of every part we imitate: the kernel (installed handlers, events, the place to jump after an interrupt), the clock, timers, interrupts and transfers, the CD drive when there is one (where it is reading, the sector it has, the answers on their way; the N64 has none since 21-12-2026, [chapter 8](08-fitting-the-cartridge.md), "No drive"), the controller port and the memory card, the sound chip's voices, the graphics chip's settings. Not our program: an emulator's own savestate holds that too, and would be stale after the next change to the code. A snapshot is made once and serves every build.

The file is the same on every machine. Each number is written as eight bytes, low byte first, whatever its size in the program; memory as the console has it; never a pointer, only places. Saving and loading are one walk over the same variables (`runtime/snapshot.c`, and a `*_snap` function in each part), so the two cannot drift apart, and a short name between the parts makes a file from another version stop at once instead of loading nonsense.

Some things are left out on purpose:

- **What our own routines keep to go faster**: the records of scenery and the models and poses of objects (`world.c`, `objects.c`), the console's textures made from video memory (`n64/draw.c`, told through `gpu_written` that all of it changed). They are thrown away on loading and made again from memory as the game goes on. The cost is in the first 60 frames: 2.8 s of the console's time instead of 2.1.
- **The memory card, on the N64.** The console keeps it in the cartridge's save memory; loading a snapshot leaves that alone rather than overwrite somebody's saved games. The PC takes the card from the snapshot.
- **What the second processor knows about each voice** (the block it is in, expanded). After loading, it is told to start every voice that plays again at the block it is in, with nothing before it: a voice may click once.
- **A list of scenery made but not drawn yet.** One picture may come out without its scenery.

### Making one and starting from it

On the PC: `make snapshot IMAGE=<image> REC=build/level1b.rec FRAME=4800` runs the recording and stops before frame 4,800, writing `build/usa/frame4800.snap`. `R64_SNAPSHOT_IN=<file>` makes the trace start there, with the recording (and the sticks' file) played from that frame on.

For the console, add `N64=1`: the trace then runs the game the way the N64 does (our routines handing scenery and objects over, `R64_NATIVE=objects`, and nothing drawn into video memory, `R64_NODRAW=1`), and writes `frame4800-n64.snap`. `make -C n64 SNAPSHOT=../build/usa/frame4800-n64.snap REC=../build/level1b.rec IMAGE=...` puts it in the ROM, compressed (3.8 MB become 2.2: over about 64 MB of ROM ares turns its debug channel off), and the ROM starts there. The ROM's file system is made again when `IMAGE`, `REC` or `SNAPSHOT` change.

### Checks

- PC, `build/level1b.rec` (21,157 frames), snapshot at frame 4,800: from it, translated code and interpreter both end in `D7EDB7AB1F403068`, the state of a run from power-on. With our routines on (`R64_NATIVE=1`) the run from the snapshot ends where the run from power-on does; the same holds with the N64's way (`R64_NATIVE=objects R64_NODRAW=1`), so throwing away what our routines kept changes nothing the game can see.
- N64: the snapshot's state is the state the console itself reaches at frame 4,800 (`320E096EFA460127` both). A ROM started from it prints, every 60 frames from 4,860 to 5,400, the same `EXTRA=-DSHOW_STATE` states as the ROM started from power-on.
- That last check needs `-DNO_PREPARE` in both ROMs. With the default short cut for our own polygons (`gpu_prepare`), the console rewrites some drawing commands in the game's memory with numbers of its texture cache, which the PC cannot know. Those words stay behind in buffers the game no longer reads, so the ROM from power-on carries leftovers from before frame 4,800 that a snapshot does not. Built the default way, the ROM from the snapshot prints exactly the states of the `NO_PREPARE` ROM from power-on: the only difference is those leftovers.

### Measuring with it

A ROM built with the snapshot gets from start to frame 5,400 in about 30 seconds of ares, against some 12 minutes from power-on (building it: 51 s when `EXTRA` changes, a few seconds when only the files do). The times it prints are the console's own and repeat to the millisecond from one run to the next. Leave out the first 60 frames: the caches are being filled. Level 1, frames 4,860 to 5,400, default build: 2.81 s for the first 60 frames, then 2.0 to 2.4, 2.10 on average. `-DSHOW_STATE` adds about half a second to every 60 frames (the state number goes over 3 MB): never measure speed with it.

Only a ROM built with `SNAPSHOT=` has the code that reads a snapshot (`R64_SNAPSHOTS`): in every ROM it pushed the game's memory up a 64 KB step, leaving 40 KB free instead of 104. So a ROM for measuring is laid out a little differently from one for playing: compare speeds only between ROMs built the same way, both with a snapshot or both without.

### A recording anyone can make

`level1b.rec`, the session most figures of these chapters come from, was played by hand on one computer and lives only there: it is not the game's, but it is not in the repo either, and a second computer has nothing to measure with. `tools/level1s.py` writes one from a few lines of its own, the same bytes on any machine: through the title menu to a new game, X now and then until the opening scenes are over, up the stairs of the hub's first room, onto button 1, into the portal, and then level 1, forwards and jumping. It was found by looking: run the trace up to a frame, turn the video memory into a picture (`tools/vram2png.py`), see where the hero is, change the presses, run again (from a snapshot near the place, a few seconds each time).

Pressing nothing does not get there sooner: X moves the opening scenes along, and without it they take much longer (at frame 10,800 they were still in the hero's house). The hub is reached at about frame 13,000, level 1 is loaded by 14,800, and the hero falls once, at about 15,400, and starts the level again.

The same recording has to bring the console to the same place, and the console runs the game another way (no drive, so pages come sooner; the controller and the timer straight). Checked on the PC both ways, with `R64_NATIVE=objects R64_CD=direct R64_HW=direct` for the console's: different machine states, as chapter 8 says they must be, but the same picture at frames 13,400 (the five buttons), 14,200 (the talking heads of the load) and 15,000 (level 1, the same stretch of path).

```sh
python3 -I tools/level1s.py build/level1s.rec
make snapshot IMAGE="<image>.bin" REC=build/level1s.rec FRAME=14820 N64=1
make -C n64 SNAPSHOT=../build/usa/frame14820-n64.snap REC=../build/level1s.rec IMAGE=../build/usa/cart.pack
```

In ares (21-12-2026, the build of that day), level 1 from the snapshot, milliseconds per 60 frames: 1,962 for the first 60 (caches filling), then 2,643, 3,153, 2,474, 2,255, 3,016, 2,178 and 1,563 up to frame 15,300: 2,469 on average over those seven, from 14,940 to 15,300. Two runs gave the same numbers to the millisecond. It is another stretch of the level than the one of `level1b.rec` (about 2.0 s that day), and slower: the two series are not to be compared with each other, only each with itself. The ROM plays the whole recording, to frame 17,280, in 150 seconds of ares.

### How much a measurement is worth

On 22-12-2026 a change that did not touch the third game's code at all made it 1.5% slower. The two programs were compared symbol by symbol: every function in the same place, and all the constants after a certain one 16 bytes farther on. The start-up screen shows the version, the version has a `+` when there are changes not saved in git, and that one character pushed everything behind it to the next multiple of 16. The console's data cache is 8 KB in lines of 16 bytes, so other things fell on top of each other.

Two lessons. The texts of that screen now take the same room whatever they say, and two ROMs with different texts give the same times to the millisecond. And times that repeat exactly are not times that are exact: **a difference under 2% between two ROMs says nothing by itself**, because any change moves something. The profile has to say it too, or the same change measured with the translated code pushed a few KB on (padding before it in `n64/code.ld`; 0, 0xC00, 0x1800 and 0x2800 bytes are good places): one and the same program gave 2,312 to 2,469 that way. Several verdicts of these chapters, "no faster" as much as "3% faster", rest on one ROM each. With that, the reference for `level1s.rec` is 2,302 ms (the same code gave 2,284 and 2,317 with a text one character shorter or longer).

### The busy code placed again

The same day, after four changes in a row, the same program could be 9% faster or slower depending on where its translated part began. The profile of the good and of the bad one said why: `n64/code.ld` still described the program of two days before. `draw_list` (the walk over the game's drawing list) had fallen on `gpu_scene`, which it calls at every step; what turns commands into triangles, the functions written since, and the ones the profile now had at the top were wherever the linker had left them.

The lists were made again from the profile, by who works at the same time as whom, and once more that afternoon with the day's other work in and the profiles of the three games side by side: what everybody calls; choosing the scenery's polygons; the sound, with what is done once per object; the objects' triangles; sending the picture; the interpreter. A function that only one game has is empty in the others, so it can be named first in its group without costing them anything (a line that says "not in every game" is not asked for by `tools/n64layout.py`). The first game showed why that matters: its object loop had fallen on the function that projects a corner, which it calls for every one, and some of its stretches were 20% slower for it. Luck is not gone: from the best to the worst of five placements there are 46 ms in level 1, so the mean of the five is still what counts.

### What the compiler was told

The SDK compiles everything with an option that fills each variable the C leaves without a value with a pattern (`-ftrivial-auto-var-init=pattern`), so that using one by mistake shows at once. Useful in a small program; here it was work in the busiest places. Each polygon of the scenery had the room for its corners filled before they were written, and each triangle of the hero's shadow, 6,500 every 60 frames, called `memset` for 60 bytes that the next lines wrote over. `n64/Makefile` now turns it off. Nothing depended on it: the PC never had it, and its compiler warns of variables used before they are set.

That last sentence was true for a week. A structure filled in by hand and handed over by its address is something no compiler warns about: when it gets one field more, the places that do not set it keep what the stack had (chapter 9, "A field left unsaid"), and on the PC that road is not even taken. So the option is still of use, not to publish but to look. Build the same ROM twice, with `EXTRA=-ftrivial-auto-var-init=pattern` and with `=zero`: every variable without a value is then rubbish in one and nothing in the other, and whatever comes out different is a mistake. Compare the `picture` lines that a ROM with a recording prints in ares, and with `-DSHOW_STATE` the `state` lines in cachetrace. (With it a second takes five times longer: the sum reads all the textures from the cartridge.)

`level1s.rec`, milliseconds per 60 frames with the translated code pushed by four amounts:

| Pushed by | 0 | 0xC00 | 0x1800 | 0x2800 | mean |
|---|---|---|---|---|---|
| Before | 1,369 | 1,340 | 1,322 | 1,354 | 1,346 |
| After | 1,316 | 1,293 | 1,273 | 1,283 | 1,291 |

4.1% less, the same pictures, the same memory. (The compiled files now also depend on `n64/Makefile` itself. They only did on the options given on the command line, so the first ROM made to try this had one file compiled the new way and seemed to gain little.)

### Two stacks in one place

The profiler says which function the time is spent in, but not on what. For that, ares was built without its screen and made to write down every access that misses either cache (22-12-2026). In level 1 the instructions themselves are less than a third of the time; waiting for memory is more than half. And of the data cache's misses, 40% were not for lack of room but for two things wanting the same place: a cache of the same size without that rule would have had 340,000 where this one had 540,000.

Half of those were two stacks. The console's own starts at the top of its 8 MB; the game's, at the top of the 2 MB that are its memory, and those begin at a multiple of 8 KB because the address translation needs it ("Memory without a call"). Counted from any multiple of 8 KB, which is what this cache looks at, both tops are the same place: every call of ours pushed out the game's variables and every function of the game's pushed out ours. So `main` now leaves 0x480 bytes unused before calling anything (`STACK_DOWN`, `n64/main.c`). Moving the stack's addresses in the list of accesses said beforehand which distances were good (0x400 to 0x700) and which were the worst.

`level1s.rec`, milliseconds per 60 frames with the translated code pushed by four amounts:

| Pushed by | 0 | 0xC00 | 0x1800 | 0x2800 | mean |
|---|---|---|---|---|---|
| Before | 1,316 | 1,293 | 1,273 | 1,283 | 1,291 |
| After | 1,251 | 1,236 | 1,230 | 1,237 | 1,239 |

4.1% less, the same pictures.

### Placed from what really happens

The same list of misses, kept for the instruction cache too, gave the biggest number of all: in level 1, 465 of every 1,350 ms went on bringing code from memory, more than on running it (409). The functions placed by hand in `n64/code.ld` were fine; the trouble was everything else, some 600 functions that run in every picture wherever the linker had left them. The translated game, a quarter of the time, was hardly ever running: 58 ms of instructions and 223 of waiting for them. (That is also why rewriting one of its functions by hand gains so little: ours has to be brought in just the same.)

No hand can place 600 functions, but the question is simple when the order in which they run is known. This cache has 512 lines of 32 bytes and each address has one place in it, so a line is still there the next time unless something else with the same place ran in between. `tools/cachetrace` does it in three steps:

1. **What ran.** `cachetrace` is ares's N64 alone, without its window (`build.sh` builds it from ares's sources and a patch of 60 lines). It runs a ROM and writes down each run of instructions, in order. Its times are those of ares to 0.2%, so it also serves to measure, several at once.
2. **Where each goes.** `place` counts, for every pair of lines, how many times one ran between two runs of the other: what it would cost to give them the same place. Then it puts each function, the busiest first, where it costs least, and goes on moving them while that improves. 40 to 50% of the misses go away. That is as many as with a cache of the same size in which anything could go anywhere, and which always threw out what had waited longest. A function for which one place is as good as another gets none.
3. **The order.** `layout.py` writes `n64/code_usa.ld`: the functions one after another, each time the one whose place comes next, and in the holes the ones that did not run. There are plenty of those, so the program is not bigger; it is 18 KB smaller than with the turns of `code.ld`, which leave their ends empty.

`sh tools/cachetrace/again.sh` does all of it, in four minutes, and **has to be run again after changing the program**. If it is not, little happens: each function's distance from the start is written down, and when something has grown past it everything goes on a turn of the cache farther, in its place again, for 16 KB of memory (three times at most). With another branch's sound code, much changed, the old order gave 1,091 ms, 14 above its own. `python3 -I tools/cachetrace/layout.py check build/n64/rewarped64.map` says how many functions are out of place.

A list that comes from one stretch of one level could be good for that stretch only. So it takes two seconds of level 1 and one each of level files `03`, `0A`, `1C` and `20`, entered as in chapter 5 and played by the automatic player, and was tried on others it had not seen. Milliseconds per 60 frames, level 1 at frames 14,940 to 15,300 and the others at 6,120 to 6,480:

| | By hand (`LAYOUT=hand`) | From the lists | |
|---|---|---|---|
| Level 1, mean of four placements | 1,220 | 1,076 | -11.8% |
| Level file `03` | 1,545 | 1,347 | -12.8% |
| `0A` | 1,439 | 1,324 | -8.0% |
| `1C` | 2,628 | 1,861 | -29.2% |
| `20` | 1,192 | 1,068 | -10.4% |
| `05`, not in the lists | 2,409 | 2,287 | -5.1% |
| `11`, not in the lists | 1,216 | 1,098 | -9.7% |
| `16`, not in the lists | 998 | 998 | already at full speed |
| `25`, not in the lists | 1,409 | 1,081 | -23.3% |

The three last lines of level 1 are now at 987 to 990 ms: full speed, the picture waiting for the screen. And the luck of the placement is over: with the translated code pushed by 0, 0xC00, 0x1800 and 0x2800 bytes the four means are 1,076 to 1,077. The same pictures, the same 384 KB left.

It is for the third game's American disc, whose functions it names. The European and the Japanese go on with `n64/code.ld`, which `LAYOUT=hand` brings back; `tools/n64layout.py` looks at that one, and at the data in both.

**The first two games** have an order each (`n64/code_usa1.ld`, `code_usa2.ld`), since `code.ld` was drawn for the third and its turns did not fit them any more. `again.sh` makes them from the frames it is given (its first lines say how). Milliseconds per 60 frames, by hand and from the lists: the first game's beach 1,295 and 1,194 (-8%), its title menu 1,766 and 1,476 (-16%); the second's river 2,137 and 1,724 (-19%), its demo, not in the lists, 1,607 and 1,387 (-14%). And 64 KB more left in both.
 The model of the cache is ares's: 48 cycles a line, which is about what a real console takes. Not tried on one.

`python3 -I tools/cachetrace/misses.py` prints a report by function: running, waiting for code, waiting for data, writing back.

**What else the lists pointed to, and did not pay** (22-12-2026, level 1, each tried on its own and taken out again):

- **The tables that find translated code by its address** (which function, which block, where in memory). Now and then they fall on the stack's places in the data cache. Each pinned where it does least harm: 1,076 to 1,068, but with the stack 0x130 bytes from its best place, 1,088. Too fine to be worth 9 KB.
- **One table fewer for each call through a register**: 1,220 to 1,219.
- **Going on from a piece of level code without undoing the C calls under way.** A script's machine code jumps on to the script's next step instead of returning; that goes back down to `interp_run` and up again, some 2,000 times in 60 frames. Run from where it is called, both engines still agree, but 1,198 became 1,194 by hand and 1,057 became 1,060 as built.
- **The scenery's table of known polygons** (`world.c`): a note of which of the two places a polygon was found in, to look there first, 1,239 to 1,252: the note itself was one more thing to bring from memory. Noting only every eighth picture that a polygon is in use, 1,239 to 1,234, and not worth the few entries of the lists that came out different (216 of 690,000, with both changes in).
- **A better translation.** Of the instructions the translated code runs, a quarter are the program's registers going to and from memory. The compiler already keeps them in real ones between two calls; what is left has to be there for whoever is called. Dropping what nobody reads would need knowing what every function reads, and even with a tenth of the instructions gone it would be some 20 ms.

And one that is not the game's: 19 of the 1,060 ms are the sum of a whole picture that a ROM with a recording works out every 30 pictures, to compare builds. A person's game does not have it.
### All the levels, at last

For two days every figure was of level 1. On the evening of 22-12-2026 all 42 level files were timed on the console, entered as in chapter 5 and played by the automatic player, at two moments each (six seconds from frames 6,120 and 9,120). Taking the worse of the two, in milliseconds per 60 frames (1,000 is full speed):

| Up to 1,200 | 1,200 to 1,500 | 1,500 to 2,000 | Over 2,000 |
|---|---|---|---|
| 14 files | 11 | 4 | 13 |

The slowest were the planes (`13` 3,370, `1F` 2,788, `17` 2,598), the jet skis, the two under water and three of the bosses. Level 1 (`0B`) was among the good ones. No level left less than 352 KB of memory.

The list of what the planes waited for (`tools/cachetrace/misses.py`) had two names on top that level 1 hardly knows: `level_here`, a third of the time, and the interpreter. `level_here` makes sure that a piece of level code in memory is the one we translated, by summing its words, and before that looks at one word, so that most places are given up at once. That word was the piece's second. For one of the pieces the second word is 0, the instruction that does nothing, and memory is full of zeros: some 180 places in every picture passed and had 1,690 words summed. Two explanations were tried first and changed nothing (that the list of pieces in use was too short; that every read from the cartridge had them all summed again, which was true and is mended too). What found it was counting inside the console which piece was summed, and where. Now the tool gives each piece its rarest word (`sign` in `recomp_levels.py`):

| Level file | Before | After |
|---|---|---|
| `13` | 3,309 | 2,653 |
| `1F` | 2,788 | 2,301 |
| `02`, `0D` | 1,879, 1,990 | 1,866, 1,965 |

The interpreter's part was code of those levels that was not in the ROM translated: six pieces of 57 were linked, and all of them do not fit in memory at once. That night they all went in, from the cartridge ("All of it, from the cartridge", above).

**The next morning** (23-12-2026) the land and the sea, the scenery with effects and the reflections were made by the second processor (chapter 9), the recordings read from the cartridge (above), and the levels that run out of small textures no longer made them again and again. Timed again in the same way, all of it together and with the functions placed for it:

| | Up to 1,200 | 1,200 to 1,500 | 1,500 to 2,000 | Over 2,000 | Mean of the 42 |
|---|---|---|---|---|---|
| Evening of the 22nd | 14 files | 11 | 4 | 13 | 1,622 |
| Morning of the 23rd | 30 | 10 | 2 | 0 | 1,150 |
| The 24th, textures from the cartridge | 31 | 9 | 2 | 0 | 1,138 |

| Level file, the worse moment | Evening | Morning |
|---|---|---|
| `13`, a plane | 3,370 | 1,264 (1,248 on the 24th) |
| `27`, a jet ski | 2,512 | 1,384 |
| `05`, a boss | 2,501 | 1,254 |
| `10`, now the slowest | 2,108 | 1,794 (1,663 on the 24th) |

No level left less than 702 KB of memory, 1,180 on the 24th. (File `3C` was not timed at its second moment, and one or two files are a little slower than the night before: `2A`, 1,019 to 1,199.) As always, without the time the drawing chip takes, which the emulator does not count.

**The whole of level 1**, not only its first minute, is timed with the game of the robot that plays it to the end (`runtime/main_explore.c`): 8,700 frames at 1,112 ms on average on 24-12-2026. The worst second while playing, by the water, went from 2,084 to 1,576; the last one, 4.3 seconds, is the hub being loaded.

**Every branch was right alone, and together they were not.** Five pieces of work done side by side were joined, and three things broke that no branch's own checks could show:

- Two of them had each found the same free word in the block that tells the second processor about an object. The assembler stopped it by chance, for another name that was missing.
- Two had each found the same free bit in how a polygon is drawn: "this colour is to be doubled" for one, half of a mode's number for the other. Nothing complained, every number was as good as ever, and the scenery of the levels under water was black.
- And one that was in a branch from the start: false slopes at the sides of the levels one flies over. A block of 16 bytes began 8 bytes off a multiple of 16, the second processor's loads stop at the next one, and half of the corners took their height from whatever was in the register. The PC's reference draws from the same lists with its own sums, so it was right, and the author of that part had looked at pictures where it hardly shows.

Only pictures beside the original's, level by level, found the last two. That is now part of joining branches: times say nothing of what is on the screen.

### The heaviest moments

On 25-12-2026 nearly every level file was within the target, 30 pictures a second, at the one moment it was timed at: eight seconds from frame 6,000 of the automatic player's run. That says little of the worst second of a level, and the console's emulator is far too slow to time whole runs: some 80 seconds of a PC for eight of play. So the PC looks for the heavy moments, and the console is asked only about those.

**What the figures mean.** The ROM prints a line every 60 frames, which should take 1,000 ms. The total says little while it holds: it reads about 1,000 with much to spare or with none. The figure to look at is `game`, the work: up to 800 leaves room, and the total passes 1,000 when the work, the sound and the showing of the picture no longer fit together. As always, the emulator **does not count what the drawing chip takes to paint**.

**Counting instead of timing.** A PC cannot say how long the console will take, and its own clock changes with whatever else it is doing. But it can count. In a trace built with `make WORK=1` the compiler puts a call at the start of every stretch of our code without a jump in it, and each adds one (`runtime/trace_work.c`). The same run gives the same number, always. With `R64_WORK=60` there is a line every 60 frames with those steps and with what was handed over to be drawn: polygons, objects, triangles, commands.

Which of them tells how long the console takes? 43 seconds of play were counted and timed (`heavy.py fit`). Steps alone go best with the time (correlation 0.74; 1 would be perfect, 0 nothing to do with each other), then objects (0.50); polygons of scenery hardly do (0.14). All of them together, each worth so many milliseconds, are off by 58 ms typically and 178 at worst, out of 500 to 1,200. Enough to choose what to time, not to replace timing it.

```sh
make WORK=1
python3 -I tools/heavy.py runs build/heavy build/usa/nodemo.pack      # the automatic player, whole runs
python3 -I tools/heavy.py visits build/heavy                          # the hero put beside the things of each level (chapter 11)
python3 -I tools/heavy.py rank build/heavy                            # the heaviest, in milliseconds expected
python3 -I tools/heavy.py snap build/heavy build/usa/nodemo.pack 13s1:10080
PROF=1 sh tools/bench.sh 13s1:9960                                    # timed, and where the worst second goes
```

A moment is named by its level file, `s` and the run's number or `v` and the visit's, and its frame. `snap` says which name to give `bench.sh`: two seconds before, for the caches to fill.

**What came out.** Over two runs of each level file and part of a third, 7,473 seconds of play in 39 of them: 804 are expected over 800 ms of work and 21 over 1,000. 24 moments were timed, at most two per level file. Work in milliseconds per 60 frames, mean and worst second of the seven after the snapshot, before and after the two changes below:

| Moment | Before | After | | Moment | Before | After |
|---|---|---|---|---|---|---|
| `13s1:9960` | 804, 1,205 | 816, 1,216 | | `0Ev18:6240` | 688, 905 | 664, 796 |
| `27s1:7140` | 860, 1,105 | 875, 1,120 | | `0Bv28:6300` | 815, 936 | 731, 834 |
| `1Cs1:11520` | 687, 1,047 | 690, 1,054 | | `0Cv24:6300` | 813, 879 | 718, 761 |
| `04s2:2400` | 840, 1,012 | 706, 801 | | `1Dv9:6240` | 768, 840 | 690, 755 |
| `0Es1:10440` | 754, 929 | 764, 940 | | `0Fv9:6240` | 766, 836 | 684, 745 |
| `0Fs1:10500` | 783, 934 | 781, 935 | | `12s1:11820` | 590, 733 | 574, 664 |
| `02s2:10380` | 717, 875 | 714, 875 | | `10s1:4020` | 800, 847 | 797, 843 |
| `03s1:5160` | 667, 861 | 689, 885 | | `1Ds1:5220` | 741, 835 | 735, 836 |

The rest (`3Bs1:3600`, `0As1:2280`, `24s1:3600`, `1Fs1:8040`, `1Bs1:2760`, `29s1:8640`, `28s1:2400`) are at 810 or less in their worst second. Only three seconds pass 1,000 in all, by 116 to 262 ms: those of `13`, `27` and `1C`. Differences of 1 or 2%, up or down, are where the code happened to fall ("How much a measurement is worth", above).

`bench.sh 10:9000` had read 1,253 ms on average. It is not play: at that moment the player leaves the level, and the hub and then the level are loaded, one second of 2,284. In the seconds without loading its work is 516 on average and 702 at worst. `bench.sh` now gives the work apart, without the seconds in which pages arrive, and says how many those were.

**First change: the plan of what is solid.** In the visits one thing stood out: the plan the game draws around each thing that moves (chapter 11, `n_plan.c`): 32 by 32 squares of floor, one bit each, on which walls are stamped as discs and rectangles, and in which it then looks for a free square. Ours did it as the original, a call for each row or each square. `runtime/n_plan.h` has them written out in place, whole rows at once, and the search looks at the bits of a square without a call, and gives up at once if none is free. Some 80 ms on average in four of the five visits and 110 in the worst second of the other, and nothing that can be measured in ordinary play, where few things move near many walls. Some of the visits are heavier than play can be: the hero is put where the thing is, at times probably inside something solid, and then the plan is full.

It was compared with the original at those five moments, over a million calls, with no difference. Comparing every function is slow, so there is a new switch: `R64_NATIVE=objects R64_CHECK_ONLY=<address>,...` compares only the ones named. The turned boxes (`n_plan_boxes.c`) were left as they were.

**Second change: a place taken by chance.** `04` has walls that move: each of their textures is really several pictures that take turns. In its bad seconds it made 210 to 250 pieces of texture ("tiles") again every second, some 180 ms of work, although nothing new was in sight. Two out of three were pieces it had made eight pictures before. The shelf for big tiles had 96 places, and those still in use plus the ones waiting for their turn were a few more than that. A new tile took the next place that was not in use, round and round, so each was thrown out just before it was wanted again: with 100 things that take turns and 96 places in turns too, not four are missed but nearly all of them. It is a well-known trap of this kind of cache.

Now the place is taken by chance among the ones not in use (`next_free` in `n64/draw.c`; always the same series of numbers, so a run can be repeated). Work went from 840 to 782 on average and from 1,012 to 923 at worst. With 128 big places in place of 96, 80 KB of the 1,947 that were left, to 706 and 801. At another moment of the same level file (`04:3600`) the tiles made again went from 594 in its six seconds to 385, and with more places its work is 671 on average. Whoever needs those 80 KB (chapter 14) has the number in one place, `BIG`.

**What is left, and why it was left.**

- `13`, 1,216: done since, 755 against 1,166 of the same code without the change (26-12-2026). It was one object, a bank of clouds of some 500 triangles, each corner of which fades as the camera comes near. The second processor's program for objects knew one fog for each object, not one for each corner, so it went triangle by triangle through the main processor. Now it has a fog for each corner: chapter 9, "Clouds one flies into".
- `27` (1,120) and `1C` (1,054; 1,043 and 992 since 26-12-2026): no single thing. The profile is a long list of functions with 10 to 30 ms each. What they share is **waiting for code**, 250 to 280 ms of that second, because a second full of different things runs through more code than the 16 KB of the cache. That is a matter of where functions are placed (`tools/cachetrace/again.sh`), and it is done from the moments given to it: these seconds were not among them. Four of the heaviest are now in its list. With the functions placed again, work, mean and worst second: `13s1` 701, 736; `27s1` 823, 1,043; `1Cs1` 660, 992; `04s2` 687, 780; `0Es1` 734, 900; `0Fs1` 748, 891. Only one second passes 1,000.
- What is dear everywhere has been gone over before: choosing the scenery's polygons (`hand_over`, 100 to 140 ms in the open levels, chapter 9) and the voices (`run_voice_list`, 20 to 70). Both were looked at again, with nothing new to try.

**And on 27-12-2026** the seconds that were left came under 1,000. Most of it is the sound ("The same sound with less than half the work"). The rest is one more function: whether an object is seen is asked of the eight corners of its box, and each went through the whole product of the matrix, then two divisions. From a corner to the next only one side of the box is added, so one product does for all (`gte_box_seen`), and a corner that is too near is known before dividing: three million made-up boxes give the same answer. Then the functions were placed again. Work, mean and worst second:

| Moment | That morning | Now |
|---|---|---|
| `27s1:7140` | 832, 1,053 | 744, 958 |
| `1Cs1:11520` | 675, 1,007 | 622, 946 |
| `0Es1:10440` | 743, 914 | 661, 839 |
| `0Fs1:10500` | 767, 905 | 762, 900 |
| `02s2:10380` | 705, 857 | 687, 842 |
| `10:6000` | 771, 798 | 776, 803 |
| `1D:6000` | 688, 761 | 680, 750 |

Some 20 ms in each are a sum of the picture that only a ROM with a recording works out. The second processor, which a console will slow down more than the emulator does, went from 927 to 741 ms in the first of them.

**What this does not say.** The automatic player does not get everywhere, and each visit is only five seconds long: a boss's last phase, or the end of a level, may be heavier. And the pictures were not compared with the original's again: `test_draw.c` compares the drawing commands and the tiles, and passes.

## Memory given back

Chapter 14 (a study of the console without its Expansion Pak) lists what could be taken out. What follows is the part of it that costs nothing and serves the 8 MB build too. Times are of `tools/bench.sh`: level 1 from the recording, level file `03`, and `10` from frame 9,000, which is a slow place on purpose.

### Messages, small

The program writes to the emulator's debug channel all the time: how long each second took, what it brought from the cartridge, what went wrong. The words themselves are little. What they bring with them is not: the C library's `printf` was in the ROM three times (to a file, to memory, and one for whole numbers only), with the mathematics that finds the fewest digits that tell a real number from its neighbours. And the SDK, for when the program stops by mistake, brings an inspector of five pages that takes even the machine code apart on the screen.

Nothing has to be taken out of the SDK to be rid of that. **The linker opens a library only for what is still missing**: if a file of ours has a function of the same name, the library's stays in its box, and so does all that only it asked for. `n64/print.c` is that file, some 200 lines: one `printf` for all, with the conversions that our messages and the SDK's use, checked on the PC against the real one, and one page for a program that stops, with what happened and the addresses of the way there. The trap is that the library's file comes in whole for *any* name that is missing: the SDK's exceptions ask the inspector's file for the names of the registers, so ours has to have those too.

| KB, from the linker's map | Before | After |
|---|---|---|
| The SDK and the C library | 173 | 115 |
| Ours (code and constants) | 690 | 689 |

So 58 KB, and **no message was lost**: the ROM that is timed is the ROM that is played. The debug channel still gets everything when the program stops, registers and the way there with the functions' names (`tools/bench.sh` reads them). On a console, where there is no such channel, the page says what to write down, and `mips64-elf-addr2line -f -e build/n64/rewarped64.elf <address>` turns each address into a name. `make -C n64 INSPECTOR=1` brings the SDK's pages back, for 9 KB.

### Gaps closed

Two kinds of hole nobody was using:

- **Between the functions, 114 KB.** `code_usa.ld` gives each busy function its line of the instruction cache and fills what is left between two with functions that do not run. When code goes away (the 1,228 ways in of chapter 11, now the libraries' printing) its fillers go too, and nothing fills the hole; worse, one function that grew pushes everything a whole turn of the cache farther, 16 KB for nothing. The good remedy is `tools/cachetrace/again.sh`, which looks at everything again. The quick one, new, is `python3 -I tools/cachetrace/layout.py refill build/n64/rewarped64.map`: it writes the same order, every busy function on the same line of the cache, and only shares out the quiet ones again. It takes a second and measures nothing, so it is for when quiet code has changed. What is left is 5 KB.
- **Before the game's memory, 0 to 61 KB.** That memory has to start at a multiple of 64 KB, so a build that saves 20 KB shows either nothing or 64. Now the gap is used, whatever its size today: the linker says where the program ends (`gap_before_ram`), and as many of the big texture tiles as fit are put there instead of being asked of the heap. They are 96 pieces of 2.5 KB which need not be together, which makes them the ideal filling: at most 2.5 KB are lost. The graphics hardware reads them there as well as anywhere. (Since 28-12-2026 only in the first two games: in the third that memory comes out of the heap, and there is no gap. Chapter 14, "The holes given back".)

The two together and the smaller messages, ms per 60 frames, mean and worst second:

| | Before | After | KB left before | After |
|---|---|---|---|---|
| Level 1, recorded game | 1,003, 1,037 | 1,003, 1,037 | 1,799 | 1,979 |
| Level file `03` | 998, 1,008 | 998, 1,007 | 1,799 | 1,979 |
| Level file `10`, from 9,000 | 1,253, 2,286 | 1,257, 2,283 | 1,710 | 1,890 |

That is 180 KB: 58 of the messages and 122 of holes. From here on each KB taken out shows as a KB more, not once every 64.

### A ring that goes round

The sound's lists share a ring of entries ("One ring of entries for the three lists", above), but it was a ring in name only: a list had to lie in one piece, so the end was wasted whenever the next list did not fit in it. That is why it had grown to three of the longest lists. Now a list that gets to the end goes on at the start. The main processor compares once per entry it writes; the second processor, which brings the entries eight at a time, counts how many eights are left before the end, and so every list starts at a multiple of eight. All of the ring serves whatever the lengths, and two of the longest lists' worth is enough: three lists of 850 entries at once.

How many are there in practice? In eight moments of seven level files, 420 frames each: 106 to 187 entries in the longest list and 269 to 437 on their way at once, but in level file `13` 559 and 1,539. The ring holds 2,560 and held 3,840: **40 KB**. The European version, which had 2,560 already, now gets all the use of them.

The check is `-DSOUND_CHECK`, over the busiest of those moments: 617,400 values from the second processor equal to the C reference, none different, and their sum is the one of the ring before.

| | Before | After | KB left before | After |
|---|---|---|---|---|
| Level 1, recorded game | 1,003, 1,037 | 1,003, 1,037 | 1,979 | 2,011 |
| Level file `03` | 998, 1,007 | 998, 1,008 | 1,979 | 2,011 |
| Level file `10`, from 9,000 | 1,257, 2,283 | 1,259, 2,283 | 1,890 | 1,922 |

32 KB more left and not 40: the room for the level code has to start at a multiple of 16 KB, and 8 KB more are lost before it now. Tiles could go there too.

**Not taken: smaller buffers for the drawing commands.** The SDK writes what it sends to the RDP in two buffers of 64 KB, in turns, and waits when both are full. Halving them would give 64 KB. But their size is written in the SDK's own program for the second processor, and a console whose graphics chip is busy painting would wait sooner: ares does not count that time, so no measurement here could say how much is lost.

## And the chip that paints

Every time in this book leaves one thing out. ares draws with the computer's graphics card and lets the N64's drawing chip, the RDP, finish everything at once. On a console it takes its time, and a picture that is not painted in 33 milliseconds is late however quick the program was. Nobody has tried the ROM on a real console, so on 25-12-2026 that time was at least worked out.

`cachetrace` now reads every command that chip is given and adds up what it costs: how many pixels each triangle covers inside the window, on how many lines, whether it mixes with what is behind, and each load of a texture. The prices are measured ones, by others, on real consoles:

| What | Clocks, of 62.5 million a second |
|---|---|
| A pixel | 1, or 2.05 if it mixes with the picture |
| Each line of a triangle or rectangle | 14 more, or 26 if it mixes |
| A triangle | 11, and 2.7 for each 8 bytes of its command |
| A small texture of ours, with its palette and the two waits | some 400 |
| Clearing | 13 a line and 0.57 a pixel |

They are from a model fitted to 52 tests on a console ([playtendo](https://github.com/dacolera/playtendo/pull/196)). Another collection of measurements ([PureMetal](https://github.com/ajtaji/PureMetal-N64-Demo-Cartridges)), made apart, gives for a whole screen filled, painted and mixed 47,000, 84,000 and 167,000 clocks; the model says 47,000, 80,000 and 164,000.

**It has time to spare.** In 41 level files, seven seconds each from frame 6,120, the chip would be busy 550 milliseconds of each second at most on average, and 671 in the worst second of all (`05`, a big explosion). Only one picture of those looked at one by one, that same explosion, takes longer than a picture lasts: 35 milliseconds. With three pictures in memory one like that is not noticed.

What this does not count: the chip, the main processor, the sound and the screen take turns at the same memory, and on a console each makes the others wait. Nobody has published how much. With a third of the time free there is room for it, but only a console can say.

**What looked like waste, and was not.** In level 1 the chip loads some 38,000 textures a second, 630 a picture, of only 125 different ones. Its texture memory could keep four small ones instead of one. Played through on paper with the real list of loads, that would save 0.6 milliseconds of the 16 a picture takes: triangles go from far to near, and what comes back seldom comes back soon. Left as it is.

`tools/bench.sh` prints the figure for each moment beside its times.

## Two turns each

For weeks this book has said "30 pictures a second", and it was true: 60 frames of the game took 1,000 ms. But a second can hold thirty pictures in more than one way. The screen is painted 60 times a second, so each picture should stay for two turns. On 30-12-2026 somebody finally counted (`EXTRA=-DSCREEN_TURNS`):

| Turns that a picture stayed, in 8,400 pictures of level 1 | 1 | 2 | 3 | 4 | more |
|---|---|---|---|---|---|
| Before | 2,719 | **3,754** | 1,352 | 495 | 84 |
| Now | 148 | **8,184** | 63 | 6 | 5 |

Less than half of them were right. What moves at an even speed in the game moved in jerks on the screen, and no figure of ours said so, because all of them were averages. (The clue was in a list of how long each frame took: 14 ms, 24, 79, 14, 24, 38... which is 33 on average.)

**Where the unevenness came from.** The game does not wait for the screen, but for the sound: when there is enough of it made beforehand, it stops until there is room for more. That is a good clock, for nobody hears a repeated picture and everybody hears a hole in the music. But the SDK keeps the sound in four buffers of 40 ms, so the room came 40 ms at a time: either no wait at all or a very long one. Its size cannot be changed. So `n64/sound.c` has now its own way out to the loudspeakers, some fifty lines, in 19 pieces of 8 ms: as much sound as before, in smaller spoonfuls.

**The rest is a queue of one.** Even so one picture is more work than the next, and the screen shows whatever is finished at the start of each turn. So a finished picture waits until the one before has had its two turns (`picture_through`, `n64/main.c`). There are three pictures: one on the screen, one waiting, one being drawn.

Three things had to be added:

- **After a halt the pictures are let go at once.** If the screen holds back the game, the game can never make up for lost time, and the sound runs lower and lower. The first version did just that at 640 by 480: 1,031 ms for each 60 frames. Now, if the sound kept is some 40 ms short, pictures go as they come until it is not.
- **The sound keeps the screen's time.** An N64's screen has not 60 turns a second but 59.83 (59.94 in the big sizes), like the PSX's. With exactly 22,050 samples a second, the game went a little faster than the screen, and every eleven seconds a picture would have had to go early. The sound's clock is now set from the screen's figures: 0.3% slower, a twentieth of a semitone. This is why the ROM prints 1,002 or 1,003 ms where it printed 1,000.
- **No more waiting than needed.** A picture that waits is one seen later, and so is the press of a button. If for 60 pictures none has waited less than 10 ms, a little less sound is kept, and that moves the game nearer to what is seen. The wait was 16 ms on average over that recording.

**And the holes it uncovered.** All this made a few functions bigger, and the build for 4 MB no longer started: 27 KB left, and not in one piece. The program's list of places (`code_usa.ld`, "Placed from what really happens") moves on by a whole turn of the cache, 16 KB, each time that something has grown past its place, and three turns were lying there empty: 90 KB in all with the small ones. `layout.py refill` keeps every place and fills the holes again with what seldom runs. The 4 MB build now has a list of its own, `code_usa4.ld`, because the holes are others there. (Later that day: it fills its holes by itself each time it is built, chapter 14, "The other two discs".)

**A list for each disc.** Until 30-12-2026 the European and the Japanese program used the USA one's places. But their functions are not all as long, so many had slipped. With lists made from their own frames (`sh tools/cachetrace/again.sh`, which now takes `eur` and `jpn`), milliseconds of work in 60 frames, before and after: Japan, `03` 636 and 621, `10` 792 and 774, `0E` 592 and 572; Europe, `03` 767 and 717, `10` 799 and 751, `1B` 721 and 684. The price is some 80 to 110 KB of holes, which with 8 MB nobody misses.

**Placed again for the best look** (1-1-2027). When the best look became what one gets from the start (chapter 15), the lists were still those of the program without rich lights: what runs only with them had no place of its own. Made again, for the six programs (three discs, with 8 MB and with 4). The main processor's work in the worst second of eight, USA with 8 MB, before and after: `05` 770 and 695 ms, `10` 996 and 887, `1D` 865 and 774, `03` 807 and 719, level 1 783 and 711. A tenth, for not a line of code. With 4 MB it is less, 2 to 4% in most, for 11 KB of holes; and in Japan's `2A` it is 3% *more*. `again.sh` takes `FOUR=1` now, and `JOBS`. To load a snapshot into the 4 MB program of the other two discs it had to know where those keep their table of pages: it had the USA's address (`guest_from_snapshot`), and stopped.

A list is only as good as the moments it was made from. In the European `2A`, played at random, there is a stretch with objects that the second processor does not take, and the CPU works them out corner by corner. The routine for the object and the one for the corner had been given the same lines of the cache, since they had never been seen working together, and threw each other out at every corner: 215 of 1,529 ms in the worst second with 4 MB. With that moment among those looked at (31-12-2026) the second takes 1,254; with 8 MB its work goes from 1,092 ms to 869. The list is made again for Japan too: 1 to 6% less work in the five level files compared with 8 MB, and both discs have some 200 KB more free, for all their level code is by hand now and the holes are fewer. With 4 MB the Japanese one came out 1% slower and keeps the one it had. The USA list was tried again as well and gained nothing: it stays.

**The European disc needs a European console to be smooth** (30-12-2026). It makes 25 pictures a second for a screen of 50 turns. Our timing emulator only knew how to be an American console, where 25 pictures do not fit evenly in 60 turns: there two turns and three have to alternate, and nothing can be done about it. Since `PAL=1` makes it a European one (`tools/cachetrace/main.cpp`), four level files and the opening say what they should: 60 frames in 1,199 to 1,202 ms, which is their full speed, and 30 pictures of 30 with their two turns each. `tools/verify.sh` starts that disc's ROM so.

**What it does not mend.** A halt longer than the sound kept is still a halt, and a silence: 15 in those 16,800 frames, all where a level begins or ends or in the halts of 120 ms and more that chapter 8 tells of ("The next pages, ahead of time").

The European game gives 25 pictures a second: on a European television, two turns of 50 each. On another's 60 it cannot be even, and is not. The first two games take the new sound but not the queue. Nor did the 4 MB build, which has only two pictures, until 2-1-2027 (chapter 14, "A picture begun before there is where to paint it"). And all of this is ares: there the drawing chip takes no time, and a console will have its pictures later, which the last of those three things should notice by itself.

## How busy each processor is

The N64 has three workers. The main processor (the CPU) runs the game and everything that stands in for the PSX's hardware. The second processor (the RSP) mixes the sound and turns, projects and cuts the scenery's, the objects', the land's and the sea's triangles, from lists the CPU hands it. The drawing chip (the RDP) fills the triangles with texture and colour. They work at the same time, so a picture takes as long as the busiest of them. Is each task with the one that does it best?

This page used to say that the RSP was idle three quarters of the time, and that the CPU had plenty to give it. That was on 21-12-2026. On the night of the 25th, with nearly everything written by hand, it was measured again, and **it is not true any more**.

**How it was measured.** `TASKS=1 sh tools/bench.sh 10 27s1:7140` leaves a table for each moment in `build/bench/<moment>.tasks`: a second of the CPU's time by task, with its waits for the two caches, the RSP's by program and by place in it, and what the drawing chip did. The counting is done in the emulator (`tools/cachetrace`), outside the ROM, so it costs the console nothing; the profiler inside the ROM took a tenth of its speed. Function by function, the task comes from the file it is in (`tools/cachetrace/tasks.py`).

Milliseconds of 60 frames, which should take 1,000. The first three are ordinary moments, the others the three heaviest known ("The heaviest moments"):

| | `play` (15,060) | `10` (6,180) | `1D` (6,180) | `13s1` (10,020) | `27s1` (7,200) | `1Cs1` (11,580) |
|---|---|---|---|---|---|---|
| **CPU, at work** | **625** | **750** | **650** | **1,155** | **1,020** | **985** |
| Objects: which, their poses and matrices | 109 | 147 | 134 | 302 | 245 | 168 |
| Objects' scripts, and code from the level's file | 103 | 110 | 104 | 212 | 199 | 209 |
| Choosing the scenery's polygons | 151 | 172 | 144 | 1 | 2 | 148 |
| Commands for the drawing chip | 24 | 25 | 24 | 157 | 66 | 54 |
| Sound: the lists for the RSP | 41 | 48 | 50 | 117 | 148 | 97 |
| Standing in for the PSX: lists walked, calls, interrupts | 72 | 77 | 68 | 98 | 84 | 95 |
| Triangles and points still turned here | 13 | 12 | 15 | 67 | 73 | 33 |
| Collisions and movement | 44 | 48 | 37 | 36 | 62 | 68 |
| Textures made ready | 7 | 32 | 12 | 83 | 26 | 23 |
| Everything else (music, camera, cartridge, land and sea, the SDK, the rest of the game) | 60 | 80 | 65 | 85 | 115 | 90 |
| Of all of it: waiting for code / for data | 133 / 182 | 140 / 223 | 132 / 197 | 166 / 294 | 184 / 285 | 180 / 278 |
| CPU with nothing to do | 350 | 250 | 310 | 15 | 20 | 50 |
| **RSP, busy** | **696** | **649** | **778** | **693** | **885** | **763** |
| Drawing the lists: scenery, and triangles ready to go | 352 | 290 | 382 | 257 | 284 | 381 |
| Sound | 180 | 211 | 202 | 239 | 337 | 229 |
| Objects | 158 | 145 | 187 | 89 | 158 | 64 |
| Land or sea | - | - | - | 102 | 101 | 87 |
| **RDP, worked out** | **485** | **516** | **498** | **379** | **491** | **443** |

("Nothing to do" is the wait for the sound to be taken and for the screen. For `play` a few functions were put in their row by hand, for the tool still had them in another. Another 20 ms in each second are the sum of a picture that only a ROM with a recording works out.)

**Who waits for whom.** In an ordinary second, nobody: the CPU has a quarter to a third of its time to spare. In the heavy ones the CPU sets the pace, and the RSP is not far behind: 885 in `27`. The CPU hardly ever waits for the RSP: 1 to 4 ms for room in its queue. The RDP is the freest of the three. (The one known exception is the screen where a saved game is named: chapter 9, "Only the half of video memory that holds textures".)

**What ares does not count**, and it matters most for the RSP. Its transfers between memory and the RSP go at 8 bytes a clock with no delay at the start. Measured on a console they are slower: 3.7 bytes for each cycle of the CPU, some 350 MB a second instead of 500, "plus some small fixed overhead" ([n64brew](https://n64brew.dev/wiki/Reality_Signal_Processor/Interface)). In `27` the RSP makes 272,000 transfers of 19 MB in all: 17 ms more by speed alone, and 4 more for every clock of that overhead if it waited for each one. It does not wait for all. But a reading of 885 may be well over 900 on a console, and nobody has tried.

Nor does the emulator make the RSP wait for the RDP. On paper, with the RDP taking its time, between 109 and 127 KB of commands pile up at the worst instant, and the SDK's two buffers are 128 KB: on a console the RSP will stand still there now and then. It should do no harm by itself, for the RDP ends a picture at most 9 ms after its last command.

**Is it the memory?** By volume, no. In `27`, KB in that second: 27,000 of pixels, 19,400 of the RSP, 13,300 of textures, 7,800 of drawing commands read, some 22,000 of the CPU's caches (worked out from the misses) and 14,400 for the screen: a hundred megabytes of the 500 it could move at best. What hurts is that each small piece has to be waited for: 40 to 50% of the CPU's work is waiting for a line of a cache.

### What could still move

In order of worth. "Measured" is what the task takes now; what it would save is always **estimated**.

| Task | Now | Better on | Saves (estimated) | Work | Risk |
|---|---|---|---|---|---|
| Objects whose fog changes from corner to corner, triangle by triangle | CPU, some 350 ms in `13s1` (measured) | RSP: `rsp_object.S` | some 300 there, 0 elsewhere; RSP 30 to 60 more | A shade per corner; 1,350 bytes of program left. Under way | Looks: picture by picture |
| Sound: how each note fades | CPU, 41 to 148 (measured, all of the sound's lists) | RSP: `rsp_sound.S`, which has some 2 KB of program left | 40 to 80 in the heavy moments, 10 to 20 in the others | Hard: the game asks how loud a note still is, so the CPU must be able to work it out when asked | Notes that never end; and `27` is where the RSP is fullest |
| Each object's matrices | CPU, 20 to 45 (measured: `turn_matrix`, `turned_place`, `moved`) | RSP: `rsp_object.S` | 10 to 20 | Medium: one more matrix product per object; the CPU keeps those it asks about | Low |
| Emptying the game's drawing table, 8 KB a picture | CPU, 12 to 13 in the three heavy moments (measured) | CPU: `order_table_cleared` first reads from memory what it is about to write over; the scenery's own loop does not (`about_to_fill`) | 6 | One line | None to speak of |
| Choosing the scenery's polygons | CPU, 144 to 172 (measured) | RSP, perhaps | 60 to 100; RSP 50 to 80 more | Very hard: below | High |

**Choosing the scenery** is the biggest single task, and chapter 9 left it on the CPU because the CPU needs each depth in the same picture. Two of its reasons are weaker today: triangles made from the game's own commands also hang from a place in the table, so the RSP could split the list by itself, and each polygon's sum of corners is already kept in one entry. One is as strong as ever: the CPU has to know which textures are used, to keep them and to make the missing ones. And there is a new one against: the RSP was idle then, and has 220 to 350 ms left now, less on a console. Not worth its risk while those moments (`play`, `10`, `1D`) are at 625 to 750 of 1,000.

**The other way round**, is anything on the RSP that should not be? No, but two things there would be worth making lighter if it ever becomes the slowest:

- ~~*Mixing.*~~ Done on 27-12-2026, by another way: "The same sound with less than half the work", above.
- *Triangles.* 90 to 135 ms of the drawing go in the SDK's own code that works out a triangle's edges and sends it, for 40,000 to 58,000 triangles. It is what the RSP is for, and already uses its vectors.

**Waste on the RDP?** There is some, and nothing to win by it today, for it is busy half of the time. In ms: clearing the picture 31 to 33 (it could be spared where the sky covers all; some 25); textures 76 to 145, one load for every one and a half or two triangles ("What looked like waste, and was not", above: keeping four at once would save some 20); waits before a change 20 to 31; lines and corners of triangles 99 to 143. It paints each point of the screen 2.3 to 3.5 times, because the game sorts from far to near and has no depth buffer; that is how it was made, and a depth buffer would cost more memory traffic than it saves. Only 5 to 40% of the pixels are mixed, nearly all of them where the game asks for it (light, the sea, water).

### What is where it belongs

- **The game's logic, scripts, collisions and camera: CPU.** One decision after another, each on the answer of the last. The RSP has no cache and 4 KB of memory, and would need a transfer for each question.
- **Turning, projecting and cutting triangles: RSP.** Eight numbers at once, and nobody else needs the result. Points still turned by the CPU are those the game itself asks about.
- **Mixing sound: RSP.** The same.
- **Textures and recordings from the cartridge: by DMA**, while everybody else goes on. Making a texture ready is a few per second, except in `13`, where it is the colours of the triangles of the first row of the table.
- **Filling: RDP.** It does it alone, with half of its time free.
- **Waiting for code, 130 to 180 ms: nobody's.** It is not a task to move. Smaller code and a better placement ("Placed from what really happens") are the remedy, and moving a task to the RSP takes its waiting along: that is why such moves have gained more than their instructions.

**In short: little is left to gain by moving things.** One thing in one kind of place is big, and it is under way. After it, the heavy moments are a long list of small tasks, each where it should be; what they need is less work or fewer cache misses, not another processor. And the RSP is no longer a free helper: whatever goes there has to be weighed against 700 to 900 ms already in use.

Recommended, in order: finish the shade per corner; the one line in `order_table_cleared`; the objects' matrices, if more is still wanted; and before any more sound goes to the RSP, make its fetching loop lighter. Try a real console before anything else of this kind: it is the only one who can say how much the RSP really has left. None of these estimates has been tried.

## Figures and limits from the way

Kept from the working notes, for whoever compares or trips over the same.

**Memory.** When the program with its variables (the total that `size` prints) passes a limit, it stops at once, with an assertion of `display_init` in what ares prints: it is out of memory, not frozen. With two pictures the limit was 7,330,000 bytes; with three, a program of 7,019,000 started and one of 7,166,000 did not. On 20-12-2026 the smaller translated code brought it down to 5,976,000. After that the figure to look at is the ROM's own line, "memory left".

**Seconds for 60 video frames, 20-12-2026.** With the scenery on the RSP, and at the end of that day, each against the program without it or as it was that morning (`level1b.rec`; frame 4,800 on is level 1):

| From frame | Scenery on the RSP | Without | End of the day | That morning |
|---|---|---|---|---|
| 600 | 0.86 | 0.84 | 0.90 | 0.84 |
| 900 | 2.06 | 1.98 | 2.01 | 1.95 |
| 1,500 | 3.33 | 3.11 | 3.16 | 3.12 |
| 2,400 | 0.95 | 1.66 | 0.94 | 1.64 |
| 3,300 | | | 1.86 | 2.72 |
| 4,800 | 3.3 (level 1) | 3.75 | 3.35 | 3.88 |
| 5,400 | | | 2.62 | 3.70 |

With the sound on the RSP too, that evening: 1.65 on average from 600 to 1,560 (1.73 in the morning) and 2.60 from 4,800 to 5,400 (3.86).

**The way down inside level 1** (frames 5,100 to 5,400 of `level1b.rec`, each step added to the one before): 15.4 all translated; 12.9 scenery by hand; 11.1 the 3D coprocessor's short road; 9.8 small savings; 8.7 objects by hand; 6.1 drawing written again; 5.0 ways into the middle of a block, and the code placed; 4.7 no question about the isolated cache; 4.5 a third picture, `about_to_fill` and leaving out what only the PC's checks need; 4.43 polygons handed over ready made; 4.2 waits skipped up to the next event, and the data placed; 3.98 corners projected for their place and depth only. Two things that gave nothing: clearing the order table in one go (0.0%), and multiplying a voice's level and volume beforehand (0.4%).

**And with `level1s.rec`** (frames 14,940 to 15,300, milliseconds for 60 frames), in two days:

| | |
|---|---|
| 21-12-2026 | 2,469 |
| two more pieces of level code linked in | 2,302 |
| most blocks only charge their time, and a jump is not taken for a return (chapter 4); level code summed again only when it was written over | 2,050 |
| mirrored objects to the second processor (chapter 9) | 1,725 |
| the hero's shadow (chapter 9) | 1,602 |
| before the next step | 1,534 |
| triangles in runs, the clock's steps given out in advance | 1,345 |
| functions placed from what really runs, the two stacks apart, less sound work | 1,092 |
| the game's logic by hand (chapter 11), and placed again | 998 |

**The self-playing demo's profile, 19-12-2026.** Of the 22.8 million instructions in 60 frames, 14.8 were waits that are skipped, so some 8 million really ran. The slow way out of a block was taken 258,000 times for 89,000 steps of the clock: the rest were values still on their way from memory as a block ended.

**A figure under suspicion.** Every time measured on 19-12-2026 with an extra option was taken by passing `N64_CFLAGS+=` to make, which replaces the SDK's own options instead of adding to them, so the program was 10 to 15% slower than it should have been: the "15% slower with the picture dumped" and the exact figures of the experiment that moved code by some bytes are of that day. The option for that is `EXTRA=`.

**The states of the build without questions.** With `FEW=1` (chapter 4) `level1s.rec` ends in another state than in the usual build, the same in both engines. It changes whenever a function is added to `natives.txt`, because a function with a way in for ours keeps its question: `907616F8DC455ADB`, `CA11A6E85877A8BE` and `C4E25436DB54F812` were three of them.

**A snapshot that lands elsewhere.** The snapshot of the screen for a name was made from the first 16,390 frames of a session played by hand. Another made from the same session at frame 16,140 gets to the level hub on the console. Not looked into.

**Small ones.**

- On a console with the bytes in the other order, the compiler at `-Os` turned each four-byte read of the game's memory into calls to `memcpy` and `__bswapsi2`. Reading byte by byte in our own code was quicker, until memory was kept in the console's own order.
- `console_init` with automatic drawing redraws the whole screen for each line printed.
- The ROM says every 60 frames how many accesses to memory went the long way ("Memory without a call"): some 3,100 in level 1 at that time, up to 7,800 in other levels. Many times that means that the translator missed a function that talks to the hardware.
- The quick road of the sound mixed all of the 15.5 million samples of `level1b.rec`; the loudest value was often 32,768, the most there is, so it clips now and then. Not looked into.
- The most entries a list of sound needed at half rate was 552 over one session and 1,230 over another. The ROM prints how many did not fit.
- The interpreter ran 58,000 instructions of level code in 60 frames of level 1, before any of that code was linked in.
- To try on the PC the pages of sound that come without their recordings, as the console asks for them: `make SOUND_CART=1 CC="gcc -DNO_SAMPLES"`.
- The other regions' ROMs: `make -C n64 REGION=eur BUILD_DIR=../build/n64eur IMAGE=../build/eur/es.pack`, `make -C n64 REGION=usa1 BUILD_DIR=../build/n64usa1 IMAGE=../build/usa1/disc.pack`. A folder for each, or the objects of the other disc are used again; and no hyphen in its name, or it does not link.
