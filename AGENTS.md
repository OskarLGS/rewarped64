# Rewarped 64

Static recompilation of a PSX game, from the user's own copy of the disc, to run it on PC and on N64 (ares emulator and real console with Expansion Pak and flashcart). Personal project: all work is done on the user's own disc images and nothing that comes out of them enters the repo.

**The repo is public** (GitHub `OskarLGS/rewarped64`, an exception to the Forgejo rule). Before every commit, check that no disc image (`.bin`, `.cue`, `.iso`, `.ecm`…), game file, disassembly, recompiled code or personal data is staged.

**Everything in this repo is in English**: README, docs, comments and commit messages. Replies to the author in chat stay in Spanish.

**Documentation is the main product.** The project is educational: every step must end up explained in `docs/` (numbered chapters, written for someone who has never done this), with the README index and status kept current. Explain in our own words: no listings of the game's code, no dumps of its data. A change is not finished until its chapter is.

Common rules and knowledge: `~/cerebro/AGENTS.md` (do not repeat here what is already there).

## Estado
<!-- Field names stay in Spanish: ~/cerebro/herramientas/estado.py parses them. -->
- **Familia:** personal
- **Publicado:** not released
- **En curso:** the third game on the N64, all code by hand; since 27-12-2026 the European and Japanese discs too, at full speed (what is left of them: `docs/roadmap.md`, "Three discs, the same game"). USA disc: On 26-12-2026 in ares: 41 of the 42 level files between 998 and 1,042 ms per 60 frames at frame 6,000 (1,000 is full speed; `3A`, entered by itself, ends in the original's own endless loop at `800210FC` and cannot be timed), some 2,170 KB left since 28-12-2026 (chapter 14, "The holes given back"); of the heaviest moments found in whole runs (chapter 6, "The heaviest moments") none passes 1,000 ms of work in its worst second since 27-12-2026 (`27s1:7140`, 958); the only seconds well over (up to 1,361) is the loading when a level is left, under a black screen. On 27-12-2026, after placing the code again: 640 to 778 ms of work in `03`, `10`, `17` and level 1. The sound effects, nearly all missing until that day, are heard (chapter 6, "Sounds that died at birth"). All by hand: nothing translated is left in the ROM, neither of the program nor of the level files (`runtime/natives.txt`, `level_natives.txt`; `docs/roadmap.md` keeps the count). **The ROM of the USA disc needs a pack made with `nodemo sounds textures`** (chapter 6, "The recordings stay in the cartridge" and "The textures stay in the cartridge"; `quick` too for the shorter loads: chapter 8). After joining branches look at each level's picture beside the original's: times and states do not show what is drawn. ares does not count the time the graphics chip takes to paint; worked out from its commands with prices measured on consoles, 671 ms of 1,000 in the worst second of 41 level files (chapter 6, "And the chip that paints"; `tools/bench.sh` prints it), without the waits for the memory it shares. The first two games run too (chapter 12): beach 1.12 s, river 1.39. A page of options of our own (chapter 15: title's third line, or L in the pause): size up to 640x480, smooth edges, wobbly corners; on the European disc one of two languages. Light that adds, near the original's, is written but off (`EXTRA=-DLIGHT_LAYER`, chapter 9): it is too slow yet, and the author has the comparison to judge
- **4 MB:** since 29-12-2026 `FOUR=1` plays 41 of the 42 level files on an emulated console without the Expansion Pak, nothing cut (chapter 14, "The build for 4 MB"); left: loads of some 3 s, the other discs, a real console. What the 8 MB are then for: `docs/roadmap.md`, phase 3, step 7
- **Siguiente:** in this order (the author, 24-12-2026): 30 pictures a second steady, with a margin (work of about 800 ms per 60 frames); every function by hand and what is no longer used taken out; only then the 4 MB build and better graphics (light that adds, duller than the original's in the big explosions, among them). Nobody has tried it on a real console, nor tried the sticks on the direct controller road. Traps of functions by hand: `runtime/parts.h`, `tools/callargs.py`, and the line "would stop the N64" in a check's output

**The European and Japanese versions must have everything the USA one has** (asked 27-12-2026; it replaces "the USA disc only" of 20-12-2026): no drive nor sound chip imitated on the N64, all code by hand, recordings and textures in the cartridge, the page of options. How far it is: `docs/roadmap.md`, "Three discs, the same game". Day to day, changes are still checked on the USA disc; the other two when something of theirs changes and before a release.

## Goals
**The plan, in order, with what "done" means for each step, is `docs/roadmap.md`: keep it current.** What the author asked for, and still rules:
- **All of the game's code by hand** (20-12-2026; every function, used or not: 24-12-2026), each compared with the original. The translator and the interpreter stay for the tests on the PC.
- **On the N64, the best playable experience, not fidelity of the code** (19-12-2026): as if written for the console, using what it does well (RSP, RDP, cartridge). No need to imitate the PSX's hardware there.
- **The PC's exact build is the reference** ("vanilla") and must stay whole: drive, controller port, software graphics chip, interpreter, translated code. Liberties ("enhanced") live in the hardware layer, behind switches.
- **A ROM under 64 MB**; dropping the other game's demo, or one language only, is acceptable. Later, a build for 4 MB without the Expansion Pak, and a settings screen with two looks (`docs/roadmap.md`, phase 2, step 9).
- **ares is the reference emulator** (strict); Project64 must run the ROM too; real hardware comes last.
- **Names:** in everything public the game is named only by product code and description, never by its title, nor its characters or levels; the consoles are "PSX" and "N64"; the other game is "the bundled demo of another game". "PS-X EXE" stays: it is the literal name of the file format.

## How to run
On Linux (the GPU-LINUX machine): `make -j8` for the PC (`build/pc/rewarped`, `build/pc/trace`), and for the N64 `. build/tools.env; export PATH=$N64_INST/bin:$PATH` before `make -C n64`. `build/tools.env` (not in git) says where the toolchain (`N64_INST`), ares (`ARES`) and cachetrace (`CT`) are. The disc images are in the repo root, the packs in `build/<disc>/`. Of the recordings only `build/level1s.rec` can be made again anywhere (`tools/level1s.py`); the ones played by hand are not on every machine.
```sh
python3 -I tools/isols.py "<image>.bin" extracted/usa          # the disc's files (first tools/unecm.py, if it is an .ecm)
make -j8                                                       # PC, USA; REGION=eur, jpn, jpn-demo, usa1, usa2 for the others
build/pc/rewarped extracted/usa/SCUS_942.44 "<image>.bin"      # play (a third argument N: N frames without a brake, and the speed)
build/pc/trace extracted/usa/SCUS_942.44 "<image>.bin" 600 [recording]   # 600 million instructions, and the state's sum at the end
python3 -I tools/pack.py "<image>.bin" build/usa/quick.pack nodemo quick sounds textures   # the pack the USA ROM needs (cart.pack: without quick)
make -C n64 -j8 IMAGE=../build/usa/quick.pack                  # n64/rewarped64.z64: never commit nor publish it
timeout 150 $ARES --setting Input/Defocus=Block n64/rewarped64.z64   # what the ROM prints comes out in the terminal
```
- **From a snapshot**, to look at or time a place: `make snapshot IMAGE=<pack> REC=build/level1s.rec FRAME=14820 N64=1`, then `make -C n64 SNAPSHOT=... REC=... IMAGE=...` (absolute paths, or from `n64/`). Compare times only between ROMs that both have one, or both not.
- **Europe on the N64** (chapter 11, "The other two discs"): pack with `only=es sounds textures` (one language per ROM), then `make -C n64 REGION=eur BUILD_DIR=../build/n64eur IMAGE=../build/eur/es.pack`. `REGION=eur PACK=<absolute path> sh tools/bench.sh 03` times it; full speed is 1,200 ms there.
- **Japan on the N64:** pack with `sounds textures`, then `make -C n64 REGION=jpn BUILD_DIR=../build/n64jpn IMAGE=../build/jpn/cart.pack`. Each disc has its build folder; make stops if another's is given.
- **After changing what is `spare`**, or anything of another disc: `python3 -I tools/reach.py <exe> <extracted folder>` for each disc; its line "on the line spare and in no group that allows it" must say none.
- **Options of the N64 build** go in `EXTRA="-D..."`: `PROFILE=<frame>` (with `tools/n64prof.py`; `PROFILE_WAITS`), `DUMP_PICTURE=<frame>` (`DUMP_COUNT`, `DUMP_STEP`), `LEVEL=0x23` (straight into a level file, with a recording of `tools/autoplay.py`), `SHOW_STATE`, `SHOW_COUNTER` (the counter from the start and in replays), `KEY_LOG` (each sound that a voice starts, to compare with a trace built with `CC="gcc -DKEY_LOG"`), `SOUND_CHECK`, `CHECK_SURFACE`, `LIGHT_LAYER` (big lights added for real: docs/09, a trial; `LIGHT_CELLS=<n>`, `LIGHT_GREYS`), `NO_PREPARE`, `REC_DUALPAD`, `HALVES=2` (the big sizes change height every 20 pictures, to see it in ares: docs/15; 0: never), `SPLASH_PRESS=a`, `DUMP_SPLASH`; `PICTURE_SIZE=0..2`, `SMOOTH=1`, `WOBBLE=1` (what the page chooses), `PAGE_TEST=1` (its buttons by script, from a snapshot; `=2` from the title), `NO_PAK`; for less memory (chapter 14) `SCREEN_PICTURES=2`, `BIG_TILES`, `SMALL_TILES` (with `FOUR=1` it is `TILE_UNITS=<n>` instead), `RUN_ROOM`, `SCENE_ROOM`, `OBJECT_ROOM`, `COUNT_ROOM`; `CHECK_POOL` (each piece compared when it comes back; 8 MB only), `PAGE_FROM=<frame>` (`PAGE_TEST=1` with a recording from the start). On make's line: `REGION`, `BUILD_DIR` (one for each region, no hyphen in its name), `DRIVE=1` and `HW=1` (the PSX's drive and controller port back; the first two games set them), `CHECKS=1`, `FOUR=1` (the 4 MB build, chapter 14: the pack of `POOL=`, its own `BUILD_DIR`; `ROOMS="-D..."` changes the sizes of its rooms), `LAYOUT=hand`, `POOL=896` (the way to 4 MB: all the game's memory by pieces, chapter 14; wants a pack made with `cut`, and `bench.sh` takes it from the environment), `SOUND_CART=`, `TEXTURE_CART=`, `STICKS=`, `PIECES=` (all of the game's 2 MB in memory: chapter 14).
- **The trace's switches** (`R64_...`, environment) are in chapter 3, "The trace's switches"; recordings by script in "Playing without hands", there too.
- **The first two games** (chapter 12): `REGION=usa1` (`SCUS_949.00`), `usa2` (`SCUS_941.54`). Their own code is behind `R64_FIRST_GAMES` and `R64_OLD_PAGES`: nothing of it may enter the third game's ROM.
- **On Windows**, from MSYS2's UCRT64 shell; from another one `MSYSTEM=UCRT64 /c/msys64/usr/bin/bash.exe -lc "cd <repo> && make"`. MSYS2's `gcc` or `make` called straight from Git Bash fail with "Cannot create temporary file in C:\WINDOWS\". MSYS2 has no Python: the Makefile looks for `/c/Python3*/python.exe` (`PYTHON=` to say another). SDL2 and the N64 tools: chapter 6, "Installing on Windows", and `docs/guide.md`.

## Checking a change (asked by the author, 24-12-2026: fewer repeated measurements, fewer tokens)
- `sh tools/verify.sh` before a push, once, on everything joined: it runs only what the changed files need, remembers what passed (`build/verified`) and prints a line per check. Read a log of `build/verify/` only for a line that says BAD. Not the same tests by hand, nor in each branch and again after joining.
- While working, only the one test that can show the mistake at hand.
- Speed: `sh tools/bench.sh 10 03:9000 play` times moments of any level side by side after one build, a minute or two; `PROF=1` says where a second of each went; `TASKS=1` the same by task, with the RSP and the drawing chip (wants a cachetrace built since 26-12-2026); `SAVE=1` keeps the figures to compare the next with. Look at the profile once, write several changes, time once.
- Pictures out of the console: `python3 tools/look.py <out.png> 03@6200 10:8700@9005`, beside the original's (cachetrace has no drawing chip: its pictures are black). A console of 4 MB: ares with `--setting Nintendo64/ExpansionPak=false`, cachetrace with `NOPAK=1` in the environment (even empty it counts: `unset` it). Both read `N64_INST`, `CT` and `ARES` from `build/tools.env` if it is there.
- Sound out of the console: `sh tools/listen.sh <rom> <seconds> <out.wav>`; and `voices let go unheard` in what the ROM prints must be a multiple of 24 (chapter 6, "Sounds that died at birth"). Which sounds are started says nothing about which are heard.
- `sh tools/natives_levels.sh` after joining a batch of functions by hand, once: the comparison with the original in all 42 level files (`verify.sh` does it only over the recording of one). It wants the snapshots of `tools/bench.sh`.
- `tools/cachetrace/again.sh` (20 minutes) and the table of the 42 levels only after a change that adds or moves busy code, once, at the end; not for colours, texts or fixes.
- Pictures: two or three levels that the change touches, one sheet beside the original; numbers in one line. All 42 only when how pictures are made changes for all.
- Agents: one or two at a time, each with its own part, told not to run the complete checks: whoever joins runs them once.
- By hand, when only one is wanted: `make test` (no disc); `make check IMAGE= REC= [REGION=]` (both engines over a recording); `python3 -I tools/sweep.py <trace> <exe> <image> <load function> fast=1` (every level file; load function `80014BC8` USA, `80014C70` Europe, `80014D20` Japan, `80014C78` its demo); `tools/fuzz.py` and `tools/fuzz_natives.py` (made-up situations); `tools/samepicture.py` (pictures, ours against the original's); `R64_NATIVE=check` (each function by hand against the original; chapter 11, "How it is checked, and the traps"); `python3 -I tools/n64layout.py <nm -S -n of the ELF>` (what the cache lists ask for).
- **States that must come out**, both engines, nothing by hand switched on: `level1s.rec` `ED43F2241F8C0164`, `first1.rec` (first game) `339E454AC2DACE79`, `second1.rec` (second) `EDFC1F16CA4D912A` (`build/verify/states` after `tools/verify.sh`). All changed on 27-12-2026, when the fall of the envelopes was rounded as the chip does it (chapter 3, "Bugs worth remembering"): the older ones that some chapters quote are of before. Of `level1b.rec` and `eur-level1.rec`, which are on another machine, the new ones have not been taken. The build with `FEW=1` has others, which change when a function is added to `natives.txt`. With `R64_NATIVE`, `R64_CD` or `R64_HW` on the state is another by design.
- A mistake in what both engines share (clock, sound, graphics chip) does not show by comparing them: compare with the states of the build before too. Two ROMs that time the same to the millisecond are the same code: check that the change is in. A difference under 2% is where things fall in the caches (chapter 6, "How much a measurement is worth").
- Level code where play does not reach: `tools/visit_level.py` (chapter 11, "Visiting a level") sends the hero to the listed things of a level; with `native=levels` (`R64_NATIVE=levels`) only the level code is compared, about as quick as `=1`. On 25-12-2026: 1,369 of 1,753 places in play, 1,432 with things made by calling the game's function, 0 different.

## Layout
- `tools/` — for the disc images (`isols.py`, `pack.py`, `unecm.py`...), the translators (`recomp.py` for the executable, with `recomp_ways.py`, what the N64 carries in its place now that all is by hand; `recomp_levels.py` for the code in level files, `analyze.py` that finds the functions), the tests, and what looks at the N64 (`bench.sh`, `look.py`, `cachetrace/`). Each says at its top what it does and how it is called.
- `runtime/` — C that runs the game on both machines: `interp.c` (interpreter, memory, the road into translated code), `bios.c` (the kernel), `hw.c` (clock, interrupts, DMA), `cdrom.c` (the drive; not in the USA ROM), `pack.c` (image or pack), `pad.c`, `cardfs.c`, `spu.c`, `gte.c` (3D coprocessor), `gpu.c` (software graphics chip), `snapshot.c`; `main_pc.c` (the window), `main_trace.c` (the test program), `main_explore.c`; `spu_cart.c`, `gpu_cart.c` (sound and textures left in the cartridge); `test_*.c`.
- The game by hand: `runtime/n_*.c` with its list `natives.txt`, the level files' in `runtime/l_*.c` with `level_natives.txt`, `world.c` (scenery) and `objects.c`; written with `parts.h` and `stretch.h`, called and compared by `natives.c`.
- `n64/` — the console's program: `main.c`, `draw.c` (RDP), `page.c` (the options; painted with what `tools/page.py` makes), `sound.c`, `levels.c`, `rsp_*.S` (the second processor), `mem.S` and `guest.c` (translated code's ways to memory), `code_*.ld` and `data.ld` (what goes where in the caches; `code_*.ld` written by `tools/cachetrace/again.sh`).
- `docs/` — the chapters `01` to `15`, `guide.md` (for players), `overview.md`, `glossary.md`, `roadmap.md`, `decisions.md`, `controller-pak.md` (a design, not written yet).
- `assets/` — the project's own logo, made by the author with an image generator, and the Windows icon derived from it.
- `extracted/` and `build/` — the disc's files, and everything generated; both ignored by git. `build/usa/recomp*.c` is the game's code in another language, `build/pc/vram.png` its artwork, a `.wav` its music: never commit or publish them.

## Gotchas
Building:
- **Never `N64_CFLAGS+=...` on make's command line**: it replaces the SDK's options and the ROM is silently 10-15% slower. Use `EXTRA=`; objects are rebuilt when it changes.
- Never build the PC and the N64 at the same time after changing `tools/recomp*.py`. On Windows, nor a PC program while a trace of it runs.
- `n64/Makefile` remembers `IMAGE`, `REC` and `SNAPSHOT` by name, not by content, and does not remember `STICKS`: after changing those, delete `build/n64/rewarped64.dfs`.
- After joining branches that add functions, `tools/cachetrace/again.sh`: an old placement has cost 15 to 20% and 128 KB.
- `tools/dis.py` hides Python's own `dis`: scripts that import from `tools/` use `sys.path.append`, never `insert(0`. Run them with `python -I`, and from outside `extracted/`.
- A ROM that saves must stay under 66,977,792 bytes (flashcart). ares stops printing what the ROM says when it is over some 60 to 64 MB.
- ares pauses, saying nothing, when its window loses the focus: always `--setting Input/Defocus=Block`. It writes the save file only when its window is closed, not when killed.
- Recordings are tied to the build that made them, and played with the plain controller unless told otherwise.
- Run the trace with `timeout`: a mistake in the kernel's part can make it go on for ever.

In the N64's code:
- `ram` in the third game's ROM is an address that the processor translates (chapter 14, "The holes given back"): the cartridge and the second processor need `guest_physical`, and nothing that runs inside an exception or an interrupt may touch it. In the first two games it is a variable that starts at a multiple of 64 KB: there a few KB more of code can cost a step of 64. `scratch` starts at a multiple of 8 KB.
- `rspq_write` takes 12 words at most, and a raw RDP command is always two. Never `rspq_wait` or `display_get`: the wake-up can be lost (`draw_wait`, `display_try_get`). What was handed to the RSP or the RDP in this picture or the last must not be written over: they read it later.
- A C function called from translated code that may touch the countdown is wrapped in `OUT` (`r64.h`). Whoever sets `interp_stop`, `hw_irq`, `interp_load_reg` or the interrupt mask calls `interp_attend`; the true countdown is `interp_left`.
- Time is charged by blocks at their start, by the same table in the interpreter and in translated code: change both or neither.
- `GPU_KEPT` is tested with `#if`: it has to be a `#define`, not an enum.
- Before `splash()` nothing may need more than the megabyte it is lent: it has to work without the Expansion Pak.

Functions by hand (all in chapter 11, "The traps"):
- Memory through `mem_w8/16/32` or the words of `parts.h`; a hardware register through `chip_r16`, `chip_w16` or the `_slow` ways. The line "would stop the N64" in a check's output is a mistake to mend.
- `CALL` for functions of the program, with every argument the called one reads (`tools/callargs.py`); `CALL_AT` for code that comes from the disc.

Written twice, change both:
- How an upload of sound is cut: `pieces()` in `tools/pack.py` and `rec_upload` in `runtime/spu_cart.c`.
- The size of a chunk of sound: `PLACES` in `n64/rsp_sound.S` and `sum[]` in `runtime/spu_list.h`; `OBJECT_CUT_CORNERS` in `runtime/r64.h` and the same figure in `n64/rsp_object.S`.
- Addresses in our C are the USA disc's, written whole (`0x80019AAC`, never base and offset): `tools/handfor.py` changes them for the other discs.
- Any change to a page in `tools/pack.py` needs `seal()`: the European game checks the page's sum and asks again for ever.

## Decisions
In `docs/decisions.md`, with their reasons.
