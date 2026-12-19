# Rewarped 64

Static recompilation of a PSX game, from the user's own copy of the disc, to run it on PC and on N64 (ares emulator and real console with Expansion Pak and flashcart). Personal project: all work is done on the user's own disc images and nothing that comes out of them enters the repo.

**The repo is public** (GitHub `OskarLGS/rewarped64`, an exception to the Forgejo rule). Before every commit, check that no disc image (`.bin`, `.cue`, `.iso`, `.ecm`…), game file, disassembly, recompiled code or personal data is staged.

**Everything in this repo is in English**: README, docs, comments and commit messages. Replies to the author in chat stay in Spanish. The local folder is still called `crash64warped`.

**Documentation is the main product.** The project is educational: every step must end up explained in `docs/` (numbered chapters, written for someone who has never done this), with the README index and status kept current. Explain in our own words: no listings of the game's code, no dumps of its data. A change is not finished until its chapter is.

Common rules and knowledge: `~/cerebro/AGENTS.md` (do not repeat here what is already there).

## Estado
<!-- Field names stay in Spanish: ~/cerebro/herramientas/estado.py parses them. -->
- **Familia:** personal
- **Publicado:** not released
- **En curso:** PC: playable with sound; all code translated to C (executable 1,228 of 1,296 functions, level files, the extra code file), interpreter kept as reference and fallback, since 19-12-2026
- **Siguiente:** the author tries saving and loading and a real gamepad; raise coverage (better automatic player, the never-entered list); then the N64 layer (libdragon, ares)

## Goals
- **Main:** the recompiled game running on PC, then on N64 (ares, then real hardware with Expansion Pak).
- **Optional:** the N64 ROM fits a 64 MB cartridge, the size of the largest games actually released for the console. Dropping the bundled demo of the other game, or shipping English only, is acceptable to get there.
- **Optional:** a second N64 build that runs without the Expansion Pak, in 4 MB (asked 19-12-2026). The original machine had 3.5 MB in all (2 main, 1 video, 0.5 sound), but here the translated code must fit too. Build the 8 MB version first, measure, then decide; likely means: smaller generated code, loading code from the cartridge per level, textures converted instead of a full copy of video memory, sound streamed.
- **Two flavours, one code base:** "vanilla" reproduces the original as faithfully as possible and is the reference everything is checked against; "enhanced" takes liberties: perspective-correct textures, higher or different resolutions, sub-pixel vertex precision, performance shortcuts. The recompiled game code is the same in both; the differences live in the hardware layer (graphics, coprocessor) behind switches. Vanilla comes first.
- **After the translation is verified (asked 19-12-2026):** look for optimisations, for PC, N64 and any other platform: a better translator (bigger blocks, registers kept in C locals, direct calls between translated functions, less code), and native replacements for whole game routines (memory copies, decompression, the hand-written drawing code). Every one is checked with the existing tests (`make check`, `tools/sweep.py`, `tools/fuzz.py`): same state as the interpreter, or it does not go in. Measure before each one (profile).
- **Optional, last:** playable in a web browser (the runtime is C and SDL2, so Emscripten should build it; the disc image is picked from the user's own machine, never hosted).
- **Optional, last:** run on Windows 98 (asked 19-12-2026). Needs a compiler whose programs start there (classic MinGW, Open Watcom or Visual C++ 6; the current UCRT64 one does not), SDL 1.2 or DirectDraw/DirectSound instead of SDL2 (which needs Windows XP), and speed: unmeasured guess of under 5 frames per second on a Pentium II and about 20 on a late Pentium 4, so it wants the same optimisations as the N64 (fast memory path, drawing with the 3D card).
- **Use each platform's strengths (asked 19-12-2026):** a port is not the PC build recompiled. On the N64: draw with the console's own graphics hardware (the RDP, through libdragon) instead of the software graphics chip, and use the cartridge, which unlike a CD has almost no seek time and reads far faster: load translated code and data per level straight from ROM, skip the game's waits for the CD drive, keep in RAM only what the current level needs. Each shortcut stays behind a switch and is compared with the exact version.
- **The other game's demo goes (decided 19-12-2026):** an option of the recompilation drops it completely: its files, and the hidden way into it from the title screen (not located yet), so that everything fits a cartridge. In public text it stays "the bundled demo of another game", never its name.
- **N64 testing:** ares is the reference (strict, closest to the console); Project64 must also run the ROM. Real hardware comes last.
- **Optional, last:** a web interface for the recompilation (drop your own disc image, get the result). Open question how much can run in the browser; decide when the pipeline exists.
- **Optional, last:** port the bundled demo of the other game as an easter egg. It is a different engine, so it is a second recompilation.

## How to run
```sh
# Disc images go in the repo root (ignored by git)
python -I tools/unecm.py "<image>.bin.ecm" "<image>.bin"    # only if it comes as .ecm
python -I tools/isols.py "<image>.bin" extracted/usa         # list and extract the files
python -I tools/nsfstat.py extracted/usa                     # size by page type
python -I tools/entrystat.py extracted/usa                   # size by entry type, native code check
python -I tools/analyze.py extracted/usa/SCUS_942.44 build/usa/functions.txt   # functions and hardware usage
python -I tools/dis.py extracted/usa/SCUS_942.44 800489F8 40                   # disassemble 40 instructions
```

## Layout
- `tools/` — analysis and extraction scripts for the disc images, `recomp.py`, the MIPS-to-C translator for the executable (uses `analyze.py`; writes `build/usa/recomp.c`), and `recomp_levels.py`, the same for the machine code inside level files and `S0/WARP*.BIN` (writes `build/usa/recomp_levels.c`).
- `runtime/` — C code that runs the game: `interp.c` (MIPS I interpreter and guest memory), `bios.c` (BIOS replacement: calls, interrupt delivery on a kernel stack, events, handler chains), `hw.c` (interrupt controller, DMA, timers, sound placeholder, register access profile), `cdrom.c` (CD drive fed from the disc image), `pad.c` (controller port: one digital pad and one memory card), `cardfs.c` (the kernel's file calls on the card), `spu.c` (sound chip: sample decoding, envelopes, mixing, reverb) with `test_spu.c`, `gte.c` (3D coprocessor) with `test_gte.c` (`make test`), `gpu.c` (software graphics chip), `log.c` (messages and the EXE loader), `main_pc.c` (the game in an SDL2 window, keyboard as controller), `main_trace.c` (boot trace program).
- `docs/` — the educational chapters (`01-the-disc.md`, `02-the-executable.md`, `03-running-it.md`, `04-translating-to-c.md`, `05-testing-every-level.md`, `06-n64-first-steps.md`, `07-porting-map.md`) and `decisions.md`.
- Planned split, as folders of this repo: the recompiler (`tools/`, platform independent), the shared runtime (`runtime/`) and one hardware layer per platform (PC, N64). Separate repos only if the recompiler becomes useful for other games.
- `assets/` — the project's own logo (`logo.png`, made by the author with an image generator on 19-12-2026) and the Windows icon derived from it (`rewarped.ico`: whole logo at 64 px and up, the clock alone below). `runtime/rewarped.rc` puts the icon in `rewarped.exe`. No macOS build exists, so no `.icns`/dmg.
- `extracted/` — files taken from the discs (ignored by git).
- `build/` — everything generated: function lists, the recompiled C (`build/usa/recomp.c` and `recomp_levels.c`, 4 MB each, the game's code in another language: never commit them), programs (ignored by git).

## Measured on the discs (19-12-2026)
- Executable: 334 KB, loads at `0x80010000`, entry at `0x800489F8` (USA `SCUS_942.44`, Europe `SCES_014.20`).
- Levels: `.NSF` files made of 64 KB pages, each with an `.NSD` index. USA 42 files and 149.6 MB; Europe 46 and 201.7 MB.
- The rest of the disc is not the game: a demo of another game (55 MB) and padding (42 MB).
- USA without duplicate pages: 134 MB; with per-page zlib: 79 MB. Unique entries add up to only 68 MB (pages have a lot of slack), so repacking by entry should fit a 64 MB cartridge. Not verified yet.
- Europe is bigger because of speech: 40.9 MB against 8.7 MB (five languages).
- 54 of the 118 object code entries (GOOL) in USA contain what looks like native MIPS (an aligned `jr ra`). The recompiler has to handle that code too, not only the executable.

## Measured on the USA executable (19-12-2026)
- 1,296 functions found and 77,207 instructions reached. 752 of those functions come from guesses (unreferenced prologue, address built in code, or whatever starts right after another function ends): guesses that run into an invalid instruction are dropped, but they are not verified one by one.
- 7.0 KB remain unreached before `0x8005DDC4`, mostly data (strings and pointer tables at the start and between the libraries). The 1.5 KB block at `0x80042648` once listed here is the water drawing code, now found.
- 30 jump tables resolved. 44 indirect jumps cannot be resolved before running, in 25 functions (10.5 KB of code, marked `dispatch` in `functions.txt`), almost all in the hand-written assembly between `0x80038E28` and `0x80042ED4`. Seen so far: return addresses kept in registers other than `ra` (`at` is the most common), computed jumps into unrolled loops, tables whose address is loaded at run time, and two thunks that jump through pointers stored above the executable image.
- It barely touches the hardware directly: 39 distinct BIOS calls, 3 timer accesses and 2 to the sound chip; graphics, CD and pad go through the libraries linked into the executable. Heavy use of the scratchpad.
- 3D coprocessor: 9 distinct commands (MVMVA, RTPT, RTPS, DPCS, AVSZ4, NCLIP, AVSZ3, DPCT, GPL).
- The European version has the same structure with shifted addresses (checked only with the first pass of the analysis).

## Boot trace (19-12-2026)
- USA, 600 million instructions, no fatal errors: boots, loads the start-up level, uploads textures (15 loads) and sound (20 uploads, discarded), then renders the self-playing demo: about 1.65 million polygons and 387,000 rectangles. Both display buffers (512x240 at x=0 and x=512) show a complete textured scene.
- The black screen was timer 2: the game attaches a function to the kernel's timer-2 event and uses it as its clock. Fixed with a scaled timer in `hw.c` and event delivery in `exception_enter`.
- Checked by eye on one dumped frame only. No automatic check of the picture exists.
- Memory card (19-12-2026): the game reaches it through the kernel's file calls, made by a module it loads above the executable (so `analyze.py` never saw those calls). The "load game" screen lists four empty slots on a fresh card; saving and loading a real save have not been tried. The window keeps the card in `card1.mcd` in the working directory (git-ignored); the trace uses a fresh card unless `R64_CARD=<file>`.
- Scripted input: `tools/padscript.py out.rec <frames> frame:button[:hold] ...`; `700:start 1000:start 1300:start 1900:down 1960:x` reaches the load screen.
- `build/level1b.rec` (21,157 frames) is the current reference session: it replays the same game and both engines end in state `D7EDB7AB1F403068`.
- Measured 19-12-2026 over `build/level1b.rec` (USA) and `build/eur-level1.rec` (Europe, 11,050 frames; both engines end in `F78A7E2D1FDDFA20`): no executed instruction depends on the load delay (`R64_INTERPRET=1 R64_LOADDELAY=1`); the interpreter runs 0.08% (USA) and 0.13% (Europe) of all instructions, nearly all of it code from level files; the game never enables reverb. The author wants all three done anyway (no surprises later).
- Load delay: implemented in both engines on 19-12-2026 (`interp_load_reg/val`; `late()` and the third argument of `BLOCK` in `recomp.py`). Same final states as before, as expected. 42 loads are translated as "late" in the USA executable.
- Speed, measured with `rewarped.exe ... 3000`: 3000 video frames in 12.4 s, about 243 per second unthrottled (60 needed). The game swapped buffers 1204 times in those frames. Keyboard input works (tried by the author).
- A frame is 380,000 instructions (`FRAME` in `hw.c`): fewer makes the game drop frames, more than about 426,000 makes the library print "VSync: timeout". The speed figure above was measured with 150,000.
- The pad acknowledge is delayed 300 instructions (`pad.c`); an instant one is cleared by the game's driver before it looks. In a 1,000 million instruction trace the pad is read completely 2,725 times in 2,756 frames.
- Sound chip (`spu.c`): real audio since 19-12-2026 (decoding, envelopes, 24-voice stereo mix, SDL queue, reverb, noise, pitch modulation, volume sweeps); no chip interrupt, linear interpolation. The trace says whether the game used noise, modulation or sweeps: not in the two recorded sessions. The reverb is checked only by `runtime/test_spu.c` (`make test`): the game has never been seen switching it on, so nobody has heard it. Not judged by ear by anyone yet: only checked that the output is non-silent, rarely clips, and is identical in both engines. `R64_WAV=<file>` makes the trace write the raw sound (44100 Hz, stereo, 16-bit; the game's music: never commit). The game waits on voice envelopes (the opening scene froze without them).
- Reproducing a bug: the window records the pad of every frame in `build/pc/input.rec`; `trace.exe <exe> <image> <millions> <recording>` replays it exactly. `build/mash.rec`-style scripted recordings work too (2 bytes per frame, little-endian, bit clear = pressed).
- `build/level1.rec` is the author's recorded session through the first level (kept locally, not in git): the reference replay for checking the translator.
- The window runs console frames by the clock and shows one picture per loop: with the window in the background, showing a picture takes 30 ms (system limit), and the game still advances 60.1 frames per second (measured). `build/level3.rec` is a second recorded session.
- European version (19-12-2026): `make REGION=eur` builds `build/pc-eur/` from `extracted/eur/SCES_014.20` (1,230 functions translated). A scripted run of 6,579 frames reaches the opening scene; translated code and interpreter end in the same state. It selects the 50 Hz video standard (`hw_pal`): 50 frames per second, 882 sound samples and 314 scanlines per frame, picture 512x256. the language menu and the other four languages have not been looked at.
- Japanese discs (19-12-2026): the retail disc (`SCPS_100.73`, files in `extracted/jpn`, `make REGION=jpn`) and the shop demo (`PAPX_900.70`, `extracted/jpn-demo`) build with no changes; the Makefile finds the executable by its product-code name. Scripted 4,000-frame start (`build/start.rec`): retail reaches the opening scene (state `7DFD5CA638D3A09F`), demo reaches the level hub (`A8355969585BC29F`); both engines agree, nothing interpreted. Not played by a person. The retail disc has extra files (`BANJ*` folders, a second executable) not looked at.
- The README names the game only by product code and description, never by its title: keep it that way in everything public. Likewise the consoles are "PSX" and "N64" everywhere in the repo, never the brand names (asked 19-12-2026). "PS-X EXE" stays: it is the literal name of the file format.
- Gamepad support (SDL game controller, first one plugged in) was added on 19-12-2026 and has never been tried with a real gamepad.
- A program refuses to start with an executable other than the one it was translated from (checksum in the generated code).
- `build/pc/vram.png` and `build/pc/frame.png` show the game's artwork: never commit or publish them.
- Translated code against interpreter: `trace.exe <exe> <image> <millions> [recording]` prints a state hash; with `R64_INTERPRET=1` in the environment it interprets everything. Both must match. Checked 19-12-2026 on a scripted start (2,632 frames) and both recorded sessions (15,825 and 23,881 frames): identical. With a recording the trace stops when the recording ends.
- Time is charged per block at block starts (`BLOCK` in the generated code, the same table in `interp.c`); interrupts and pauses happen only there. Any change to this rule must be made on both sides.
- `build/level1.rec` and `build/level3.rec` were recorded before that rule existed: they no longer replay the same game (it depends on timer values), but still serve as input for the comparison. Recordings are tied to the build that made them.
- Level-file code (19-12-2026): `recomp_levels.py` translates 57 distinct pieces (about 35,000 instructions, USA) plus the 14 KB module `S0/WARPSCUS.BIN` (built for `0x8006EA78`; Europe `WARPSCES.BIN` at `0x8006EC28`). Position-independent C, found at run time by content (`level_find` in `interp.c`), one instruction per block so the interpreter needs no table. Both reference sessions: 0 instructions interpreted, same final states as before. The generated file takes about 2.5 minutes to compile (`-O1`).
- Level sweep (19-12-2026): `tools/sweep.py <trace> <exe> <image> <load function>` enters every level file from a new game (`R64_POKE` swaps the level number at the second load; load function, level in a1: USA `80014BC8`, Europe `80014C70`, Japan `80014D20`, Japanese demo `80014C78`) and plays it with `tools/autoplay.py` (seeded random pad) in both engines. `docs/05-testing-every-level.md` has the table of what each file is. Results are in that chapter; keep it current. On 19-12-2026: USA 42, Europe 46, Japan 42, Japanese demo 14 files, all with equal states in both engines and nothing interpreted (check that the states of one sweep are all different: equal states mean the swap did not happen). `cover=<file>` adds coverage: USA 74.7% of the executable's instructions and 870 of 1,296 functions in one sweep; 76.8% and 889 with `level1b.rec` and a second seed. `build/usa/never-entered.txt` lists the functions never run.
- Function test (19-12-2026): `tools/fuzz.py <trace> <exe> <image> [seeds=] [first=] [blocks=build/<disc>/recomp.c] [cover=<file>]` calls every function (or, with `blocks=`, starts at every translated block) with made-up registers and memory (`R64_FUZZ=address,seed` in the trace) in both engines. Also `levels=build/<disc>/recomp_levels.c` (every entry point of level-file code) and `short=<n>` (stop after about n instructions). All four discs on 19-12-2026: 0 differences from every block of the executable and every entry point of level code. USA coverage with sweeps and `level1b.rec`: 99.7% of the executable's instructions, all translated ones but 7 (listed in chapter 5); level code 100% of entry points. Runs where the nonsense overwrites the program's code are set aside (translated code cannot follow that). The trace always prints "translated instructions overwritten by the program": 0 over `level1b.rec`. A function holding a word the translator has no C for is left whole to the interpreter (68 such "functions", all data).
- Quick tests: `fast=1` on `sweep.py` (`R64_NODRAW=1`: drawing commands dropped; USA sweep 2 min 42 s instead of about 10) while working, the full sweep before trusting a change. Fuzz seeds 4-7 enable interrupts and point registers at the interrupt mask: the only test that reaches `TOUCHED` (checked by sabotage: 168 differences). With runs, the interpreter takes some level-code instructions in every sweep (about 100,000 per level): "nothing interpreted" no longer applies to level files.
- `make check IMAGE=<image> REC=<recording> [REGION=]` compares both engines over a recording. Passed 19-12-2026 for `build/level1b.rec` and `build/eur-level1.rec` (same states as above).
- Overflow traps are not imitated; `R64_LOADDELAY=1` also counts overflows: none in either reference session.
- Trace aids: `R64_CDLOG` (sector reads per frame), `R64_RAM=<file>` (memory dump at the end), `R64_WATCH=addr,addr` (changes per frame), `R64_STORES=addr` (who writes a word, interpreter only), `R64_POKE=addr,reg,value,skip`, `R64_PROFILE=<file>`.
- `RECOMP_SKIP=addr,addr` makes `recomp.py` leave functions to the interpreter: use it to bisect a mismatch.
- Speed with translated code: 3000 video frames in 11.7 s, about 257 per second unthrottled (175 interpreted, both with 380,000 instructions per frame).
- Profile (19-12-2026, `-pg` plus `-Wl,--disable-dynamicbase`, three minutes of level 1): about 72% software graphics chip, 10% the top loop of `interp_run`, 5% all translated game code. A fast path for plain memory (`MEM_FAST` in `r64.h`) is in and verified, with no measurable gain on PC. Do not optimise the translation further for PC speed.
- Run the trace with `timeout`: a kernel-side bug can make it run forever.

## Toolchain
- GCC and Make, on Windows through MSYS2 (UCRT64), installed in `C:\msys64` (GCC 16.2, Make 4.4.1). Same compiler family and build style as libdragon, the N64 SDK.
- Build from the MSYS2 UCRT64 shell: `make` (USA) or `make REGION=eur`. From another shell (Git Bash, an agent): `MSYSTEM=UCRT64 /c/msys64/usr/bin/bash.exe -lc "cd /c/Users/<user>/Documents/crash64warped && make"`.
- SDL2 for the window: `pacman -S mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-pkgconf` (2.32.10 installed). The Makefile copies `SDL2.dll` next to the program.
- Run the game: `build/pc/rewarped.exe extracted/usa/SCUS_942.44 "<image>.bin"`; a third argument N runs N video frames unthrottled, prints the speed and quits.
- Run the trace: `build/pc/trace.exe extracted/usa/SCUS_942.44 "<image>.bin" 600` (millions of instructions).

## N64 (started 19-12-2026)
- Toolchain in `C:\n64` (outside the repo): `toolchain/` (libdragon's prebuilt `gcc-toolchain-mips64-win64.zip`, GCC 16.2, with libdragon trunk built and installed into it; this is `N64_INST`), `libdragon/` (source, two local patches to build its host tools with GCC 16: `-Werror` removed from `tools/Makefile`, one cast in `tools/common/polyfill.h` line 236), `ares/ares-v148/ares.exe`. Project64 3.0 is in `C:\Program Files (x86)`.
- Build: `MSYSTEM=UCRT64 /c/msys64/usr/bin/bash.exe -lc "export N64_INST=/c/n64/toolchain; cd <repo> && make -C n64"` writes `n64/rewarped64.z64` (git-ignored; a ROM with the game inside must never be committed or published).
- Check without looking: `timeout 15 /c/n64/ares/ares-v148/ares.exe <rom>` prints what the ROM writes with `debugf` (needs `debug_init_isviewer()`); it opens a window meanwhile.
- State (19-12-2026): the core runs in ares, no picture/sound/pad: `make -C n64 IMAGE="../<image>.bin" DISC_BYTES=16000000`, then ares prints `state after 53 frames: D6120E725E59C5DF`, equal to `build/pc/trace.exe <exe> <image> 20` (20,147,865 instructions both). 19 s in ares: about 1 million instructions a second, 2.8 frames a second. ELF 6.5 MB (text 2.2, bss 4.0). Not tried in Project64 or on hardware.
- N64 speed (19-12-2026, first 53 frames in ares): 19.2 s as first built; 5.7 s (9 frames a second) with `NODRAW` in `n64/main.c`, which is how it is built now: the software graphics chip took 9 of 14 seconds. Next: drawing through the RDP. About 2 s of the rest is `spu_tick` (mixes 24 voices per sample, silent or not). Profile on the console by adding up `C0_COUNT()` around suspects and printing with `debugf`; guesses were wrong four times.
- Wait-for-frame loop: `interp_wait_turns` in `interp.c` (hooked in the interpreter loop and, by `recomp.py`, at the loop's head in translated code) takes all turns that fit before the next clock tick. Exact: same states with `R64_NOSKIP=1`. Found by instruction pattern (`interp_find_wait`, `is_wait_loop`).
- On big-endian hosts memory is read byte by byte (`le_r32` and friends): at `-Os` GCC called `memcpy` and `__bswapsi2` for every access. Never `console_init` with automatic rendering on the console: each printed line redraws the screen.
- N64 limits found: a file in the ROM's file system (DFS) cannot pass 256 MB; ares disables the IS-Viewer debug channel when the ROM is over about 60 MB (hence `DISC_BYTES`); make cannot take the image as a prerequisite (spaces in the name). `n64/main.c` defines empty level-code tables: translated level code is not linked yet.
- Byte order: guest memory stays little-endian bytes; `LE16`/`LE32` swap on big-endian hosts, `LE32C`/`W()` for the level-code word tables, `state_hash()` in `log.c` is host independent.
- `n64/` holds the console program and its Makefile.
- Translated code compiled for N64 (`mips64-elf-gcc -march=vr4300 -mabi=o64 -Os`), 19-12-2026: executable 2.3 MB, level code 1.7 MB (were 4.1 and 8.4 before `BLOCK` became one test of `interp_event.any` plus `block_slow`, and level code got runs: `RUN`/`TOUCHED`/`run_slow`, `find_heads` in `recomp_levels.py`). USA level code: 7,457 entry points. `interp_count` is derived from `interp_until_tick` (`interp_count_base`), so blocks update one number. Half the remaining size is still block starts. Measured useless (the compiler already does them at `-Os`): memory access out of line, a local pointer to the registers. Next for size: load level code per level from the cartridge; an assembly backend. CD: `level1b.rec` reads 6,571 sectors in 21,157 frames, 4 s of our drive (15,000 instructions a sector).
- `tools/funcmap.py` writes `build/<disc>/map.md` (never commit). USA, over `level1b.rec`: game logic 6.3% of executed instructions, hand-written drawing code 38.8%, libraries 54.9%, of which 49.35% is one 39-instruction function at `8004B3F0`, the library's wait-for-frame loop: skip it natively (exactly reproducible) before anything else.

## Decisions
In `docs/decisions.md`, with their reasons.

## Gotchas
- `tools/unecm.py` rebuilds the error detection and correction bytes and checks the file's own checksum (since 19-12-2026; pure Python, a few minutes per disc). The European and Japanese `.bin` in the repo root were made with the older version, which left those bytes as zeros: same data, different hash; exact copies are in `build/eur-exact.bin` and `build/jpn-exact.bin`.
- Calling MSYS2's `gcc` or `make` straight from Git Bash fails with "Cannot create temporary file in C:\WINDOWS\": go through MSYS2's own bash with `MSYSTEM=UCRT64`.
- Run the scripts with `python -I` and from outside `extracted/`.
- MSYS2 has no Python: the Makefile looks for `/c/Python3*/python.exe` to run the translator (`PYTHON=` to override). The generated C takes about 45 s to compile.
