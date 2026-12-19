# Roadmap

What is left, in the order it should be done, written so that someone (or an agent) who was not here can pick any step and know when it is finished. State on 19-12-2026. `AGENTS.md` has the measurements and the traps; `docs/decisions.md` has the reasons; this file has the plan.

## Where we are

- **PC:** playable with sound. All code translated to C and checked against the interpreter on four discs (recorded sessions, a sweep of every level, a test of every function).
- **N64 (ares):** boots, draws with the console's graphics chip, plays sound, reads the controller. Opening at full speed; self-playing demo 10 to 15 pictures a second; **inside level 1 about 2** (14 s per 60 video frames). Picture inside level 1 correct by eye.
- **Cartridge:** the whole USA game in a ROM of 63.1 million bytes (`tools/pack.py`).
- **Nobody has yet:** played a level on the N64, heard its sound, saved and loaded on PC, used a real gamepad.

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
   - First of all next time: look at frame 5,000 again (`EXTRA="-DDUMP_PICTURE=5000"`): the corrected shadow and solid tiles were built but not seen.
   - Two cheap ones: remember several unpacked pages in `runtime/pack.c` (6%); link the translated level code, loaded per level (14%, step 6).
2. **Libraries out.** 55% of executed instructions are the game's linked libraries (graphics, CD, sound, pad) driving hardware that we then imitate: double work. For each library entry point the game calls, a native function that does the job directly, registered so that translated code calling that address runs it instead (`recomp.py` already has per-function hooks: `RECOMP_SKIP`, the wait-loop hook). Start with whatever the profile puts first. Done when: the profile no longer shows the library, and the picture at frame 5,000 is unchanged.
3. **The drawing code understood and rewritten.** 39% of executed instructions are about 25 hand-written routines between `0x80038E28` and `0x80042ED4` that transform, sort and emit polygons. Understand them (document how in a chapter, in our own words), then write native versions that hand geometry to the console directly. This is where the next three items meet:
   - **The 3D coprocessor's work on the console's second processor (RSP)**, or at least in native floating point instead of imitated fixed-point registers.
   - **Depth kept**, so the graphics chip can correct perspective (the enhancement the author asked for) and use its depth buffer.
   - **The draw order lists**: find out whether they hold order only, or visibility too. If order only, the depth buffer replaces them and 15.9 MB leave the cartridge. If visibility too, keep that part in a compact form.
   Done when: level 1 looks the same at frame 5,000 and the routines are gone from the profile.
4. **Sound mixed by the RSP** instead of the main processor (8% in the demo profile). Done when: the samples it makes are the same as `spu.c`'s quick road for a recorded stretch, within rounding that is stated.
5. **A better translator for what stays translated** (game logic, 6% of instructions): registers in C locals inside a function, direct calls between translated functions, fewer block checks. Checked like any translator change (rule 1). Only if the profile still shows translated code near the top after 2 and 3.
6. **Translated level code linked on the N64** (`n64/main.c` has empty tables today; the interpreter runs it). Load per level from the cartridge.

## Phase 2: N64 complete

1. The author plays it: picture, sound, controller. Fix what is reported.
2. Drawing features missing: bright modulation, texture window; transparency exact where the approximation shows (two-pass drawing).
3. Saving: the memory card on the cartridge's save memory or a Controller Pak.
4. The other game's bundled demo: find the hidden way into it from the title screen and remove it (its files are already left out of the pack).
5. Project64 runs the ROM. Then real hardware with a flashcart.
6. Enhancements, each behind a switch: bilinear filter and anti-aliasing; perspective-correct textures (needs 1.3); higher resolution only if speed is left over.

## Phase 3: the cartridge, all discs

1. **Europe and Japan packed** (`tools/pack.py` has only been run on USA).
2. **One language**: an option of the packer keeps a single language of the European disc; the game starts in it as if it had no other, with no selector. To find: how speech is tied to a language, where the selector is.
3. **Sound stored at no more than 22,050 Hz**, the rate the console plays: measure first at what rate the game plays each sample; never lower.
4. Draw order lists removed (comes from 1.3).
5. Optional: a build for 4 MB, without the Expansion Pak. Measure after phase 1; needs code loaded per level and textures converted instead of a copy of video memory.

## Phase 4: PC and elsewhere

1. The author tries saving and loading, and a real gamepad.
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
