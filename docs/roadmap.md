# Roadmap

What is left, in the order it should be done, written so that someone (or an agent) who was not here can pick any step and know when it is finished. `AGENTS.md` has how to build and check, and the traps; `docs/decisions.md` has the reasons; this file has the plan.

**The order, since 24-12-2026 (the author):** 1. a steady 30 pictures a second; 2. all the code by hand ("Long term", below) and the project cleaned of what it no longer needs; 3. the build for 4 MB, and better pictures.

## Where we are

- **PC:** playable with sound. All code translated to C and checked against the interpreter on four discs (recorded sessions, a sweep of every level, a test of every function).
- **N64 (ares), USA disc, 25-12-2026:** practically at the original's speed. 41 of the 42 level files take 997 to 1,049 ms per 60 video frames; the second in which a level is left, up to 1,361. (On 20-12-2026 level 1 took 2.27 s, and 15.4 at first.) Scenery, objects, land, sea and sound by the second processor; saves and loads games.
- **By hand:** all of the executable's code that the ROM carries (95% of its instructions; the rest are libraries it does without) and all the code of the level files ("Long term", below, keeps the count).
- **Cartridge:** the whole USA game in a ROM of 62.1 or 64.5 million bytes (chapter 8; 54.5 before recordings and textures were left uncompressed for the console to read them from there).
- **Nobody has yet:** run it on a real console or on Project64, judged its sound, used a real gamepad. A person has played several levels in ares, with an older version.

## Three discs, the same game

Asked by the author on 27-12-2026: the European and the Japanese versions must have absolutely all that has been done for the USA one. (Until then, since 20-12-2026: the USA disc only, the others at the very end.) That means, on the N64: neither the CD drive nor the sound chip's memory imitated, all the code by hand, recordings and textures read from the cartridge, functions placed for the cache, the page of options.

The three are nearly the same program. `tools/otherdisc.py` finds where each of our functions is in the other two, and `tools/handfor.py` makes a copy of our code with that disc's addresses, under `build/`. `runtime/natives_discs.txt` says which functions were looked at one by one. State on 27-12-2026:

- **Europe:** its ROM runs without drive and without sound chip, all the program by hand, at full speed with a third of the time to spare ([chapter 11](11-rewriting-by-hand.md), "The other two discs"). Left: 157 stretches of the level files' code that go translated, some 65 of them only moved; and a person who plays it.
- **Japan:** the same since that evening: its ROM starts, plays the eight level files tried at full speed, and saves; the page of options is in Japanese (chapter 11, "Japan"). Left: 75 stretches of the level files' code, and a person who plays it.
- Room is not a problem: Europe 61.8 MB with one language, Japan 61.5.

Done when: each of the two starts a ROM without `DRIVE=1`, with nothing translated in it, its 42 level files compared with 0 different, and timed like the USA one.

Whether the five European languages fit a cartridge (measured 20-12-2026): the European pack is 79.7 million bytes, and some 65.1 fit (the program around it takes 2). Speech is 29.5 of it, 5.9 per language, so two languages fit today with nothing lost and all five need speech at half its size: from 3.5 bits a sample to 1.8. No lossless road gives that. It takes a compressor made for voices, undone when the game asks for the page and written again in the sound chip's own format, so that the game notices nothing. Not tried: how it sounds, and how long the console takes to undo a page.

**The choice goes to whoever makes the ROM** (the author's idea, 20-12-2026): an option of the packer, and later of the web interface, between one language at full quality (exists: `only=`), and all five with smaller voices and the game's own language menu. Two languages at full quality fit as well (done 27-12-2026: `only=en+es`, and the page of options chooses between them, chapter 15). Done when: both ROMs are under 67,108,864 bytes, the author has listened to the smaller voices, and loading a level takes no noticeably longer.

## The rules that do not change

1. **PC "vanilla" is the reference.** It must keep giving the same state as the interpreter: `make check IMAGE=<image> REC=build/level1b.rec` prints `D7EDB7AB1F403068` twice. Any change to shared code (`runtime/`, `tools/recomp*.py`) is checked with that, `make test`, and `python -I tools/sweep.py ... fast=1` before it is trusted.
2. **On the N64 the experience wins over fidelity.** Native code replaces translated code wherever the player cannot tell. Each replacement sits behind a switch and is compared with the exact version (picture by eye against the PC's, or state where states are comparable).
3. **Measure before optimising.** Profile first (`PROF=1 sh tools/bench.sh play`); guesses have been wrong five times.
4. **Nothing of the game in the repo.** No disc data, no translated or decompiled game code, no pictures or sound. Our own native routines and explanations in our own words are fine. The game is named only by product code.
5. **A step is finished when its chapter is written** (`docs/`), the README status and `AGENTS.md` are current, and it is committed and pushed.

## Phase 1: the N64 at 30 pictures a second inside a level

Order set by the author on 20-12-2026: real speed first, that is, the translated code (step 5) and the geometry on the console's graphics hardware (step 3). Vibration and drawing fewer pictures come after.

This is the phase that matters; the rest waits for it. Target: level 1 of `build/level1b.rec` at 30 pictures a second in ares (about 2 when this plan was written; practically there since 25-12-2026).

How to measure: `sh tools/bench.sh play` (level 1), or with any level files. To look: `tools/look.py`. (The figures below up to 23-12-2026 are of `build/level1b.rec` played in ares, the `frame N: ... ms for 60 frames` lines from video frame 4,800 to 5,400.)

1. ~~Profile inside the level.~~ Done: chapter 6, "Inside a level, without hands". The drawing routines, the coprocessor they drive and the commands they emit are 57% together.
   - Frame 5,000 looked at: all right but the shadow, a square because its texture was never drawn. Corrected in `runtime/gpu.c` (chapter 9).
   - Linking the translated level code (step 6) gains under 0.5% here: the interpreter's 14% was the hand-written routines' jumps through registers, which go away with step 3.
   - Not worth doing: remembering several unpacked pages in `runtime/pack.c`. Over `level1b.rec` the pages built are 97 whether 1, 2, 4 or 8 are remembered, and no sector at all is read in the profiled frames. The 4% charged to it was the profiler's coarse steps (fixed, 20-12-2026).
2. **Libraries out** (done 25-12-2026: all by hand, chapter 11; what follows is how it was put. After step 3: without the wait loop, which is skipped already, they are 5.8% of the instructions inside level 1, against 83% for the drawing code). 55% of executed instructions are the game's linked libraries (graphics, CD, sound, pad) driving hardware that we then imitate: double work. For each library entry point the game calls, a native function that does the job directly, registered so that translated code calling that address runs it instead (`recomp.py` already has per-function hooks: `RECOMP_SKIP`, the wait-loop hook). Start with whatever the profile puts first. Done when: the profile no longer shows the library, and the picture at frame 5,000 is unchanged.
3. **The drawing code understood and rewritten.** 39% of executed instructions are about 25 hand-written routines between `0x80038E28` and `0x80042ED4` that transform, sort and emit polygons. Understand them (document how in a chapter, in our own words), then write native versions that hand geometry to the console directly. This is where the next three items meet:
   - **The 3D coprocessor's work on the console's second processor (RSP)**, or at least in native floating point instead of imitated fixed-point registers.
   - **Depth kept**, so the graphics chip can correct perspective (the enhancement the author asked for). Its depth buffer is possible too, but replaces nothing: the lists on the disc also say what can be seen (chapter 10).
   - ~~The draw order lists~~: they hold order **and** visibility (chapter 9). They stay.
   - ~~Scenery~~: written, same commands word for word, every effect, on all four discs (`runtime/world.c`, chapter 9).
   - ~~Scenery's geometry on the RSP~~: `n64/rsp_scene.S`, chapter 9; 12% inside level 1.
   - ~~Objects' geometry on the RSP~~: `n64/rsp_object.S`, chapter 9; 18% inside level 1; since that evening also where no scenery is handed over (opening 21% faster), and models too big for the RSP go in parts (the talking head before a level: 0.89 s per 60 frames, was 1.95). Left: the flat shadow. (The polished kinds, and models with corners far apart: done 24-12-2026, chapter 9, "The objects that were left".)
   - ~~The land flown over and the sea~~: rewritten (`runtime/n_surface.c`) and, on the N64, worked out whole by the RSP (`n64/rsp_surface.inc`, chapter 9, "The land and the sea"); those levels take 30 to 45% less.
   - ~~Objects~~: the same (`runtime/objects.c`). Left: three kinds of command (one call in 200) and the loops for reflections and cut models.
   - ~~Drawing without going through the original's commands~~: opaque textured polygons go ready made (`gpu_prepare`, chapter 9); worth 1.4%. Left: see-through ones, and packets of fewer words for the RSP: 36 words go for each four-sided polygon, and the queue they fill has to be cleared every time it is reused (some 4% of the time, not counting the writing). A longer queue to the RSP is in since 20-12-2026, without changing the SDK (chapter 6, "Waiting for nothing").
   Done when: level 1 looks the same at frame 5,000 and the routines are gone from the profile.
4. ~~Sound mixed by the RSP~~, and its recordings unpacked there too (20-12-2026, chapter 6): with both, 9% faster inside level 1 and 14% in the opening. Nobody waits for it any more since it has three lists and a longer queue: another 6% inside level 1. What is left on the main processor: envelopes and writing the list.
5. **A better translator for what stays translated** (of no more use to the USA ROM, where nothing is since 25-12-2026; game logic, 6% of instructions): registers in C locals inside a function, direct calls between translated functions, fewer block checks. Checked like any translator change (rule 1). When the level took 4.7 s it was the first row of the profile (20%, plus 7% of memory functions it calls), spread over 210 functions, and by itself took about as long as the whole second there is for 60 video frames. Its share has to be measured again now that the level takes less than half of that. It must make the code smaller: compiled for speed instead of size it got slower (chapter 6). First half done, 20-12-2026: 37% fewer bytes, 6% faster. Second half of the memory part done, 20-12-2026: the console's address translation finds the game's memory, so that an access is one or two instructions and no call (chapter 6, "Memory without a call"): 5% faster inside a level (3.10 s per 60 frames instead of 3.28), 52 KB less code. Not tried: the same for our own C routines (objects, scenery), which still check every address.
6. **Translated level code linked on the N64.** Overtaken: all of it is by hand and comes from the cartridge (chapter 11). Partly done, 21-12-2026 (chapter 6, "Code from level files"): four pieces chosen by measurement (three of level 1, one that is two thirds of the name screen's level code), and level code recognised by sums, checked again only after memory was written in bulk. Seconds per 60 frames: level hub 1.97 to 1.83, level 1 2.36 to 2.24, name screen 4.23 to 3.81; 104 KB still free. The rest of the pieces stay interpreted: each place needs 90 to 175 KB of them and there are 104, so loading them per level from the cartridge only pays once translated code is smaller. Before: tried on 20-12-2026 with the 11 pieces that run most for their size: 200 KB of memory for 1.8% inside level 1; played at random, the 42 level files run between 0 and 90,000 of these instructions per 60 video frames.

## Phase 1b: the N64 as a machine of its own

Decided by the author on 21-12-2026, after playing level 1 at 9 to 15 pictures a second: the way to 30 is to stop imitating the PSX on the N64. The goal is the game's code completely native and the PSX's hardware no longer emulated: the game adapted to the N64, the CD forgotten. At that point a picture costs the CPU about this much (level 1): a third the translated game, a tenth the PSX's hardware, a tenth geometry not yet on the RSP, a tenth the scenery lists, a twentieth sound, a twentieth interpreted code. No single step halves that; together they do.

What stays the reference: the PC's exact build. Once hardware is no longer emulated on the N64, registers and timings cannot be compared there any more; what is compared is the game's own state (its memory: positions, lives, crates, the scripts' variables) at the same frames of the same recording, and the pictures (`tools/samepicture.py`). Each step keeps a switch back to the emulated way until it has been checked over the recorded sessions and the 42 USA level files.

The steps, in order, each one checked, measured with snapshots and documented before the next builds on it (the ones on different files go side by side):

1. ~~**The CD out.**~~ Done 21-12-2026 (chapter 8, "No drive"): the seven calls the game makes to its CD library are done by hand (`runtime/n_cd.c`), straight from `runtime/pack.c` into the game's memory; the N64 build has no `cdrom.c` (`DRIVE=1` puts it back). Start of level 1, frames 3,000-3,120 of `level1b.rec`: 7.87 s of the console's time with the drive, 6.31 s without; the long stall (5.6 s in 60 frames) is now split, and what is left is unpacking the same 32 pages (1.5 s) and the game's own setup. "Same game state at the same frames" cannot hold: the game asks for pages up to 35 frames earlier and its memory is laid out differently. Checked instead: the same data reaches the same places in the same order, the two engines agree with the switch on, the 42 level files load, pictures at the same frames show the same place, and the recorded sessions play to their end on the console. What would take the rest of the stall: spreading the unpacking over frames, or pages that need none.
2. **Textures converted when the cartridge is built, and the PSX's video memory out** (1 MB). Every texture the game uploads goes into a table of N64 tiles; whatever the game reads back from video memory (the swirl into a level, the shadow drawn as a texture) is found and done in the N64's own way. Done when: the N64 build no longer has the 1 MB of video memory and the pictures of the recorded sessions are as before.
   The memory is out since 24-12-2026, another way: phase 3, step 5. Half done, 21-12-2026 (chapter 9, "Only the half of video memory that holds textures"): measured what the game does with its video memory; the console keeps only the bottom half, where all textures and palettes are (512 KB freed: 587 KB free in a playing ROM), pictures identical before and after. Not done, and why: textures converted on upload or in the pack (the same bytes are read with different depths and palettes per primitive, and the 512 KB are all texture: no memory saved). What would save the rest is the RDP loading tiles straight from the kept rows, which needs `rsp_scene.S` and `rsp_object.S` to load rectangles instead of blocks; then the tile cache (350 KB) shrinks to palettes. The name screen's 16,000 loads per 60 frames do not limit its speed (the CPU does).
3. **Scenery with the N64's depth buffer.** *Put off on 23-12-2026, with figures: on the console, ordering the scenery (`hand_over`) takes 154 ms at most of any of the 37 level files profiled, and almost nothing in the slow ones, whose time goes on the game's own routines for sea and terrain, on scenery with effects and on level code not yet translated. Those first (chapter 6, "All the levels, at last").* The PSX does not know what is in front: it draws from far to near, and the game sorts every polygon into 2,048 places by depth. Our lists copy that order place by place, which is most of their cost on the CPU and was the cause of the dark streaks in water (chapter 9). With the depth buffer, opaque polygons can go in any order and only see-through ones (water, glass, glows) are sorted. The draw order lists on the disc also say what can be seen (chapter 10): that part stays, as the choice of which prepared pieces to draw. The scenery of each level is prepared when the cartridge is built: N64 records, textures converted, cut into the pieces those lists name, so that the RSP draws them and the CPU no longer touches each polygon. Gives perspective-correct textures as well. Needs about 245 KB for the depth buffer at today's resolution: after step 2. The game's own tricks with its ordering table (reflections, shadows) are understood one by one and done the N64's way. Done when: level 1 and the 42 level files look the same as now and `hand_over` is out of the profile.
4. **Sound straight to the RSP**, without the PSX's sound chip in between: what the game asks of the chip (notes, volumes, envelopes) turned into the RSP's lists directly, and the chip's 512 KB of memory gone. Done when: the recorded sessions sound as before (the author listens) and `spu_tick` is out of the profile. Partly done, 21-12-2026 (chapter 6, "Straight to the RSP"): the RSP reads the recordings from the chip's memory itself, a stretch runs over any number of blocks, only playing voices are visited, chunks of 128 sums, samples owed until the game could tell, the three lists in one ring. Same samples to the bit; inside level 1 the sound code went from 5.1% of the main processor to about 3% (`spu_tick` 4.2%, now `run` 2.3%), 6% faster, memory left 60 to 124 KB (snapshot builds). The 512 KB stayed until 23-12-2026 (phase 3, step 5). Left: the envelopes' steps (exact, because the game reads every level every frame; rising and straight ones could go to the RSP as a formula), and the registers themselves, which are the game's sound library talking: they go with "libraries out". Not yet heard by the author.
5. **The rest of the PSX's hardware out** (partly done 21-12-2026, chapter 6 "Without the serial port or timer-2 interrupts"): the eight calls the game makes to its controller library (`libpad`) are done directly in `runtime/n_hw.c` behind `hw_direct` (no serial port, acknowledge delay, `I_STAT` polling at `80049B08`, timer-2 waits at `8004B1E4`, or IRQ handler), and timer 2's seven-instruction increment callback (`8003AE70` -> `8003AE8C` on USA) is stepped straight in `hw_tick` instead of raising IRQ 6 ~17 times a frame (`HW=1` on the N64 puts the old hardware back). Interrupts over frames 0–4,800 drop from 86,799 to 5,236, long-way memory accesses in level 1 from 3,138 to 0, and level 1 from the snapshot from 2,137 to 1,994 ms per 60 frames (−6.7%; 608 KB free in the playing ROM, runs to frame 6,000 in ares). Left: the one vertical-blank interrupt per frame (`8004B710` / `8004BC44` / `80017AD0`), `VSync`'s timer-1/GPU-status reads (`1F801110`, `1F801814`), and DMA channel 2.
6. **Meanwhile, the game's code written by hand**, function by function, by time taken on the N64 ("Long term", below; chapter 11): the translated body leaves the ROM when its replacement covers every case.

Done when: level 1 of `build/level1b.rec` runs at 30 pictures a second in ares.

## Phase 2: N64 complete

1. The author plays it: picture, sound, controller. Fix what is reported.
2. Drawing features missing: texture window (colours that brighten a texture are in: `overbright`, `n64/draw.c`); transparency exact where the approximation shows (two-pass drawing).
3. ~~Saving~~: the whole memory card lives in the cartridge's 128 KB save memory (chapter 6). Left: Project64 and hardware.
4. ~~The other game's bundled demo~~: the hidden way into it is closed by `pack.py ... nodemo` (chapter 8).
5. Project64 runs the ROM. Then real hardware with a flashcart. A ROM that saves in the cartridge should stay under 66,977,792 bytes (chapter 6, "On a flashcart").
6. **Saving on a Controller Pak too** (asked 20-12-2026; put off on 22-12-2026 until after a first version that is the original one to one, because it needs the game's menus changed: `docs/decisions.md`): more games than the cartridge's one card holds. It has 32 KB and each saved game of the original takes a block of 8 KB, so about three fit in one; it shares the controller's slot with the Rumble Pak, so it is one or the other.
7. ~~Vibration with a Rumble Pak, and the analog stick~~ (asked 20-12-2026): the controller with two motors and sticks is imitated (chapter 3); Rumble Pak and stick on the N64 (chapter 6), the gamepad's own on the PC. Left: somebody has to feel it, on both, and say whether the strengths are right (`vibrate` in `n64/main.c`, the call to SDL in `runtime/main_pc.c`).
8. Enhancements, each behind a switch: ~~smooth edges~~ and ~~higher resolution~~ (done 27-12-2026, chapter 15: 512 by 480 and 640 by 480; whether a console is quick enough for them has to be seen on one); bilinear filter of the textures; perspective-correct textures (needs 1.3).
9. **A settings screen on the console, with two looks to choose from** (asked by the author on 20-12-2026). *Begun 27-12-2026 (chapter 15): a page of our own, from the title's menu and from the pause with L, with the picture's size, smooth edges, trembling corners and the European disc's language; kept in the cartridge. Left: the bilinear filter, textures without warping, a single choice for each of the two looks, and the pause's way in on the European disc.* What was asked:
   - *As on the PSX*: the original resolution, corners on whole pixels (they tremble), textures stretched without regard to depth (they warp), no filter. Nearly free: textures are drawn that way today, and only the corners that go through the RSP, now placed to a quarter of a pixel, have to be rounded.
   - *The most of the N64*: the enhancements of step 8, resolution included.
   Each thing can also be switched by itself, and the choice is kept in the cartridge's save memory, without touching the game's own saves. Every setting can be changed while playing (asked 21-12-2026): filter, anti-aliasing, the trembling and warping, resolution included, from a menu of our own drawn over the game's pause screen and opened with buttons the game does not use (L+R+Start, for example), since the game's own pause menu is its script and is not ours to extend. Filter and anti-aliasing apply from the next picture; resolution needs its pictures made again, and the room for the largest one kept free. Done when: both looks can be chosen without building another ROM. How fast each one is has to be measured; the resolution also has to fit in memory.

## Phase 3: the cartridge, all discs

1. ~~Europe and Japan packed~~: 88.1 and 88.4 MB, same states as from the image. Too big for 64 MB: speech alone is 30 and 26 MB. Japan does fit since 27-12-2026, 61.5 MB with `sounds textures`: its speech was 10 MB, kept many times over by a wrong cut (chapter 8).
2. ~~One language~~: `pack.py ... only=en|es|fr|de|it` keeps one language of the European disc, with no selector: 55.4 million bytes in Spanish (chapter 8; limit for a ROM, 67,108,864). Left: try it on the N64, and somebody to listen to it. Decided 27-12-2026: one language in each ROM, chosen by the player when making it, with all the improvements (61.8 MB with `sounds textures`).
3. ~~Sound stored at no more than 22,050 Hz~~: studied, dropped. Only 35 recordings always play faster, 0.10 MB in all (chapter 8; the 2.2 MB once given here were a mistake of the measurement). What did pay, losing nothing: each recording kept once and the compressor's settings chosen per piece, 8 to 12 MB less per disc.
4. ~~Draw order lists removed~~: they say what is visible, not only the order. They stay.
5. **Memory from the cartridge** (the author, 22-12-2026; `docs/decisions.md`), in this order, each behind a switch until it is as good as what it replaces: ~~the sound chip's 512 KB of recordings, read as they sound~~ (done 23-12-2026 for the third game, chapter 6, "The recordings stay in the cartridge": 448 KB more free); ~~the 512 KB of textures~~ (done 24-12-2026 for the third game, chapter 6, "The textures stay in the cartridge"); the game's own 2 MB, piece by piece, brought when it touches a piece that is not there (the console's address translation can tell).
6. Optional, after that: a build for 4 MB, without the Expansion Pak. Studied on 25-12-2026 (chapter 14): 2,745 KB would have to go and 2,403 are in sight, so it does not fit with today's picture and speed. Its steps 1 to 7 (some 1,540 KB; the first two are done) are of use in the 8 MB build. Step 8, the game's pages by pieces of 4 KB, is the end of the step above. Tried on the PC on 25-12-2026: it works in the 42 level files with a pool of 512 KB (not 384), saves some 740 KB and costs a halt now and then. It does not change the sum: the picture's memory (tiles, ready triangles) is what a 4 MB build waits for, so that comes before step 8. On 27-12-2026 two pictures instead of three stopped costing speed (225 KB), and smaller caches were measured (640 KB, up to 17% more work): some 865 KB of the 2,180 that are over. Asked by the author: 4 MB without losing picture, speed or content; so the next thing is to make those caches cheap, then the plan's steps 4 to 8. The same night: 2,183 KB over, and 2,185 in sight, a quarter of them estimated; doing without the pieces from the cartridge was measured and is not possible (chapter 14, "The sum at the end of 27-12-2026"). The game's memory behind translated addresses is done since 28-12-2026: 304 KB back, at no price. Next: the pack cut in blocks of 8 KB, and the level pages by pieces.

## Phase 4: PC and elsewhere

1. The author tries a real gamepad. (Saving and loading: work by script since 20-12-2026, after a fix; chapter 3.)
2. macOS and Linux builds. Linux: the Makefile builds there since 20-12-2026, with the tests that need no disc passing; nobody has run the game on it. macOS: not tried.
3. Coverage: a better automatic player for the functions never entered.
4. "Enhanced" flavour on PC: resolution, perspective, sub-pixel precision, in the graphics layer only.
5. Optional, last:
   - A browser build: the runtime is C and SDL2, so Emscripten should build it; the disc image is picked from the user's own machine, never hosted.
   - Windows 98 (asked 19-12-2026). It needs a compiler whose programs start there (classic MinGW, Open Watcom or Visual C++ 6; the UCRT64 one's do not), SDL 1.2 or DirectDraw and DirectSound instead of SDL2 (which needs Windows XP), and speed: an unmeasured guess of under 5 frames a second on a Pentium II and about 20 on a late Pentium 4.
   - A web interface for the recompilation: drop your own disc image, get the result. How much of it can run in the browser is an open question.
   - The other game's demo as an easter egg. It is another engine, so a second recompilation.
6. Ideas only (19-12-2026, nothing measured): other consoles of the time, with the same rule as the N64, by hand where it pays. Saturn looks hard: quads instead of triangles, weak transparency, 2 MB (6 with its RAM cartridge), each processor slower than the original's. Dreamcast would be the easiest port and adds little.

## Long term: all of the game's code written by hand

Asked by the author on 20-12-2026. The goal is a program in which **100% of the game's code has been rewritten by hand**: nothing interpreted, nothing translated automatically. The translation is the scaffolding that let the game run from the first day, and what each rewritten piece is compared with.

What there is to replace, on the USA disc: the executable (1,296 functions found, some of them guesses, 77,207 instructions), the machine code inside level files (57 distinct pieces, about 35,000 instructions) and the extra code file (14 KB). Done first: the scenery's routine and the main loop of the objects (`runtime/world.c`, `runtime/objects.c`). On the USA disc neither leaves anything to the original any more, and the N64 build carries no translated drawing of models or scenery (25-12-2026, chapter 11).

In this order:

1. **First, what takes most time on the N64.** It is phase 1 of this plan: the profile says which function is next. Each one gains speed and counts towards this goal at once.
2. **Then the interpreter leaves the ROM.** The code of each level is loaded from the cartridge with the level (done), so nothing is left for the interpreter to run. This is done for the goal, not for speed: measured, it gains under 2% (phase 1, step 6). What has to be solved: room in memory for the largest level's code, and the jumps that today only the interpreter can follow. Done when: the ROM is linked without the interpreter and every level file runs.
3. **Once the N64 reaches 30 pictures a second, function by function** until none is left translated: the game's logic, the code in level files, and the libraries (which are better replaced by what they are for than copied: phase 1, step 2). Done when: the ROM is linked without any generated file.

**Decided on 24-12-2026: every function, used or not, and in parallel with phase 1** (it no longer waits for 30 pictures a second). By batches, each on its own branch:

1. Functions that something else already rewritten calls: each one done takes a way out of our code and into the translated one.
2. The rest of what the sweeps enter, area by area, so that whoever writes one has just read its neighbours.
3. The manufacturer's libraries: better replaced by what they are for than copied.
4. What no test enters: compared with the original only in made-up situations (`tools/fuzz.py`), and marked so.
5. The code in level files.

Then: which ones nothing reaches. Done on 25-12-2026: `tools/reach.py` follows from the entry point everything that can name a function, in the program, the level files and the tunes (chapter 11, "Batch 30"). Of 1,223 functions 818 are in use, 156 cannot be reached, 136 only through what the N64 does not have, 99 could be and have not been seen running, and 14 are not known. What is left out is left out of the N64 build, not of the project. **Next there:** play what chapter 11 lists for the 99. **An idea for later:** the same C, with the drawing of a PSX, as a faster version for the original console.

Rules for each function:

- **Compared with the original**, as `R64_NATIVE=check` does today: both run from the same state and must leave the same memory and registers, over the recorded session and every level file, plus made-up situations (`tools/fuzz.py`) for the functions no session enters (406 the last time they were listed). Where ours is different on purpose, as on the RSP, pictures are compared instead.
- **Written from understanding what it does, in our own words**, not the translator's output tidied up: rule 4 above holds, the repo is public.
- **Counted.** A table of how many functions and instructions are still translated, kept here, so that progress can be seen.
- **One way in** (chapter 11): `runtime/n_<name>.c`, listed in `runtime/natives.txt`, called through `native_call`.

| Of the executable (USA), 25-12-2026 | Functions | Instructions |
|---|---|---|
| Rewritten, by `runtime/natives.txt`: a line of their own, or part of one that has it (`parts`, `drops`, `falls`) | 1,144 (88%) | 72,977 (95%) |
| The disc's and the controllers' libraries: not needed on the N64, `n_cd.c` and `n_hw.c` answer in their place | 84 | 3,840 |
| Left: data taken for code, and pieces of one or two instructions that nothing reaches | 68 | 390 |
| All | 1,296 | 77,207 |

(Until that day only the lines' own functions were counted here, 688 and 56,241; the same way they are 689 and 56,629.) Of the code in level files, all 38,457 instructions are by hand (`runtime/level_natives.txt`, chapter 11).

**The interpreter stays, for tests only**: in the PC's test program it is the reference that says what the original does. The translator stays with it as a tool.

## For whoever continues

- Read `AGENTS.md` first: build commands and traps (never `N64_CFLAGS+=` on make's command line; on Windows, make from MSYS2's own shell). The measurements are in the chapters.
- Phase 1 steps 2 and 3 need reading the game's machine code: `tools/dis.py`, `build/usa/functions.txt`, `build/usa/map.md` (`tools/funcmap.py`). They are judgement work, not mechanical.
- Mechanical and safe to do in any order: 3.1, 4.2, 4.3, the checks of rule 1.
- One step at a time, measured before and after, committed when its check passes.
