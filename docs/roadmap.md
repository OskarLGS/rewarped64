# Roadmap

What is left, in the order it should be done, written so that someone (or an agent) who was not here can pick any step and know when it is finished. State on 20-12-2026. `AGENTS.md` has the measurements and the traps; `docs/decisions.md` has the reasons; this file has the plan.

## Where we are

- **PC:** playable with sound. All code translated to C and checked against the interpreter on four discs (recorded sessions, a sweep of every level, a test of every function).
- **N64 (ares):** boots, draws with the console's graphics chip, plays sound, reads the controller. Opening at full speed; self-playing demo 10 to 15 pictures a second; **inside level 1 about 5** (6.1 s per 60 video frames; 15.4 at first). Picture inside level 1 correct by eye. Saves and loads games.
- **Cartridge:** the whole USA game in a ROM of 63.1 million bytes (`tools/pack.py`).
- **Nobody has yet:** played a level on the N64, heard its sound, used a real gamepad.

## The rules that do not change

1. **PC "vanilla" is the reference.** It must keep giving the same state as the interpreter: `make check IMAGE=<image> REC=build/level1b.rec` prints `D7EDB7AB1F403068` twice. Any change to shared code (`runtime/`, `tools/recomp*.py`) is checked with that, `make test`, and `python -I tools/sweep.py ... fast=1` before it is trusted.
2. **On the N64 the experience wins over fidelity.** Native code replaces translated code wherever the player cannot tell. Each replacement sits behind a switch and is compared with the exact version (picture by eye against the PC's, or state where states are comparable).
3. **Measure before optimising.** Profile first (`EXTRA="-DPROFILE=<frame>"`, `tools/n64prof.py`); guesses have been wrong five times.
4. **Nothing of the game in the repo.** No disc data, no translated or decompiled game code, no pictures or sound. Our own native routines and explanations in our own words are fine. The game is named only by product code.
5. **A step is finished when its chapter is written** (`docs/`), the README status and `AGENTS.md` are current, and it is committed and pushed.

## Phase 1: the N64 at 30 pictures a second inside a level

This is the phase that matters; the rest waits for it. Target: level 1 of `build/level1b.rec` at 30 pictures a second in ares (today 2).

How to measure, always the same way: `make -C n64 IMAGE=../build/usa/disc.pack REC=../build/level1b.rec`, run in ares, read the `frame N: ... ms for 60 frames` lines from video frame 4,800 to 5,400. To look: `EXTRA="-DDUMP_PICTURE=5000"`.

1. ~~Profile inside the level.~~ Done: chapter 6, "Inside a level, without hands". The drawing routines, the coprocessor they drive and the commands they emit are 57% together.
   - Frame 5,000 looked at: all right but the shadow, a square because its texture was never drawn. Corrected in `runtime/gpu.c` (chapter 9).
   - Linking the translated level code (step 6) gains under 0.5% here: the interpreter's 14% was the hand-written routines' jumps through registers, which go away with step 3.
   - Not worth doing: remembering several unpacked pages in `runtime/pack.c`. Over `level1b.rec` the pages built are 97 whether 1, 2, 4 or 8 are remembered, and no sector at all is read in the profiled frames. The 4% charged to it was the profiler's coarse steps (fixed, 20-12-2026).
2. **Libraries out** (after step 3: without the wait loop, which is skipped already, they are 5.8% of the instructions inside level 1, against 83% for the drawing code). 55% of executed instructions are the game's linked libraries (graphics, CD, sound, pad) driving hardware that we then imitate: double work. For each library entry point the game calls, a native function that does the job directly, registered so that translated code calling that address runs it instead (`recomp.py` already has per-function hooks: `RECOMP_SKIP`, the wait-loop hook). Start with whatever the profile puts first. Done when: the profile no longer shows the library, and the picture at frame 5,000 is unchanged.
3. **The drawing code understood and rewritten.** 39% of executed instructions are about 25 hand-written routines between `0x80038E28` and `0x80042ED4` that transform, sort and emit polygons. Understand them (document how in a chapter, in our own words), then write native versions that hand geometry to the console directly. This is where the next three items meet:
   - **The 3D coprocessor's work on the console's second processor (RSP)**, or at least in native floating point instead of imitated fixed-point registers.
   - **Depth kept**, so the graphics chip can correct perspective (the enhancement the author asked for) and use its depth buffer.
   - ~~The draw order lists~~: they hold order **and** visibility (chapter 9). They stay.
   - ~~Scenery~~: written, same commands word for word, every effect, on all four discs (`runtime/world.c`, chapter 9).
   - ~~Objects~~: the same (`runtime/objects.c`). Left: three kinds of command (one call in 200) and the loops for reflections and cut models.
   - Left for both: drawing without going through the original's commands.
   Done when: level 1 looks the same at frame 5,000 and the routines are gone from the profile.
4. **Sound mixed by the RSP** instead of the main processor (8% in the demo profile). Done when: the samples it makes are the same as `spu.c`'s quick road for a recorded stretch, within rounding that is stated.
5. **A better translator for what stays translated** (game logic, 6% of instructions): registers in C locals inside a function, direct calls between translated functions, fewer block checks. Checked like any translator change (rule 1). Only if the profile still shows translated code near the top after 2 and 3.
6. **Translated level code linked on the N64** (`n64/main.c` has empty tables today; the interpreter runs it). Load per level from the cartridge.

## Phase 2: N64 complete

1. The author plays it: picture, sound, controller. Fix what is reported.
2. Drawing features missing: bright modulation, texture window; transparency exact where the approximation shows (two-pass drawing).
3. ~~Saving~~: the whole memory card lives in the cartridge's 128 KB save memory (chapter 6). Left: Project64 and hardware.
4. ~~The other game's bundled demo~~: the hidden way into it is closed by `pack.py ... nodemo` (chapter 8).
5. Project64 runs the ROM. Then real hardware with a flashcart.
6. Enhancements, each behind a switch: bilinear filter and anti-aliasing; perspective-correct textures (needs 1.3); higher resolution only if speed is left over.

## Phase 3: the cartridge, all discs

1. ~~Europe and Japan packed~~: 88.1 and 88.4 MB, same states as from the image. Too big for 64 MB: speech alone is 30 and 26 MB.
2. **One language**: an option of the packer keeps a single language of the European disc; the game starts in it as if it had no other, with no selector. Found (20-12-2026):
   - Speech entries carry the language in the first letter of their name (E, F, G, I, S), except in the five ending files.
   - The ending exists five times, with its own lip movements: file `28` English, `2D` Spanish, `2E` French, `2F` German, `30` Italian. The executable adds the language to `2C`.
   - The language is the word at `80069304` (0 English, 1 Spanish, 2 French, 3 German, 4 Italian, times 256). It starts at 0; the title screen's script (file `3C`) changes it, adding 1 or 4 and keeping the remainder by 5.
   - Estimate with one language: a pack of about 62 MB, so a ROM just under the limit. Not built.
   Left: how to start in a language other than English, hiding the selector, and what the pages that held the dropped entries must look like.
3. **Sound stored at no more than 22,050 Hz**, the rate the console plays; never lower. Measured (20-12-2026, chapter 8): of 6.9 MB of recordings heard in a sweep, 2.2 MB would be saved before compression. Left: find each recording's playing speed from the game's data instead of by listening, and resample in the packer.
4. ~~Draw order lists removed~~: they say what is visible, not only the order. They stay.
5. Optional: a build for 4 MB, without the Expansion Pak. Measure after phase 1; needs code loaded per level and textures converted instead of a copy of video memory.

## Phase 4: PC and elsewhere

1. The author tries a real gamepad. (Saving and loading: work by script since 20-12-2026, after a fix; chapter 3.)
2. macOS and Linux builds (the Makefile is what is tied to Windows).
3. Coverage: a better automatic player for the functions never entered.
4. "Enhanced" flavour on PC: resolution, perspective, sub-pixel precision, in the graphics layer only.
5. Optional, last: a browser build; Windows 98; a web interface for the recompilation; the other game's demo as a second recompilation.
6. Ideas only: other consoles of the time (see `AGENTS.md`).

## For whoever continues

- Read `AGENTS.md` first: build commands, traps (never `N64_CFLAGS+=` on make's command line; make from MSYS2's own shell), and every measurement.
- Phase 1 steps 2 and 3 need reading the game's machine code: `tools/dis.py`, `build/usa/functions.txt`, `build/usa/map.md` (`tools/funcmap.py`). They are judgement work, not mechanical.
- Mechanical and safe to do in any order: 3.1, 4.2, 4.3, the checks of rule 1.
- One step at a time, measured before and after, committed when its check passes.
