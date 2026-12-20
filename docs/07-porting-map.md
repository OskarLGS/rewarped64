# 7. A map for porting

The translated game is the same on every machine. What changes from one platform to the next is everything around it. This chapter draws the line between the two, lists what a new platform has to supply, and describes a tool that tells a porter where the work and the time are, without reading the game's code.

## Three layers

| Layer | Where | Changes per platform? |
|---|---|---|
| **The game**: its code, translated to C | generated into `build/` by `tools/recomp.py` and `tools/recomp_levels.py` | No. Generated again per disc, identical for every platform. |
| **The machine**: processor state and memory, kernel, 3D coprocessor, graphics chip, sound chip, CD drive, controller and memory card | `runtime/` (`interp.c`, `bios.c`, `gte.c`, `gpu.c`, `spu.c`, `cdrom.c`, `pad.c`, `cardfs.c`, `hw.c`) | No, as written: plain C with no system calls beyond reading files. A platform *may* replace a part with something faster of its own. |
| **The platform**: window, sound output, input, files, timing | one file: `main_pc.c` for a PC window, `main_trace.c` for the tests, `n64/` for the console | Yes. This is the port. |

## What a platform supplies

`runtime/main_pc.c` is 180 lines and is the whole PC port. Whatever replaces it must do six things:

1. **Start**: open the disc image and the memory card file, initialise the kernel replacement and the sound chip, load the executable (which answers with the address to start at).
2. **Run one video frame**: call the interpreter loop until it reports that a frame has passed. The machine layer counts time in instructions, not seconds, so this always does the same work.
3. **Show the picture**: ask the graphics chip which rectangle of its video memory is on screen, and put those pixels (15-bit colour) in front of the user.
4. **Play the sound**: take the samples the sound chip produced during that frame (44,100 per second, stereo, 16-bit) and hand them to the sound device.
5. **Read the controller**: set one 16-bit value, one bit per button.
6. **Keep pace**: wait until the frame's share of real time has passed (60 frames a second, 50 for the European disc).

Nothing else in the code base knows what machine it is on. A port that does only this is correct but as slow as the software graphics chip allows; that is fine for a PC and hopeless for a 1996 console, which is where replacements come in.

## What a platform may replace

Each part of the machine layer has a narrow front door, declared in `runtime/r64.h`. A platform can put something else behind the same door:

- **Graphics chip** (`gpu_gp0`, `gpu_gp1`): receives the game's drawing commands as 32-bit words. The PC version rasterises them in software, pixel by pixel. A console or a 3D card would turn the same commands into its own triangles.
- **Sound chip** (`spu_write`, `spu_tick`): could hand voices to hardware that mixes sound itself.
- **CD drive** (`cd_read`, `cd_write`, `cd_dma`): reads sectors of the disc image. On a cartridge, the "disc" is a block of ROM.
- **Memory** (`mem_r32`, `mem_w32` and friends): two megabytes plus a small scratchpad. The one assumption to check on a new processor is byte order: the original machine stores numbers low byte first, and so does a PC; the N64 does not. On such a host memory is kept in groups of four bytes turned over, so that 32-bit numbers need no swapping (`MEM_FLIP` in `r64.h`; chapter 6 tells why, and `make FLIP=1` tests that layout on a PC). Code that copies bytes in or out of guest memory must use `mem_get` and `mem_put`.

The rule for any replacement is the one this project applies to everything: the reference stays, and the replacement is compared with it.

## The map

`tools/funcmap.py` writes one line per function of the executable, with everything that can be known about it mechanically: where it is and how big, which part of the program it belongs to, who calls it and how much it calls, which kernel services it uses (by name), which commands of the 3D coprocessor, which hardware registers, whether it has ever run in play and in the tests of chapter 5, and how much of the run time it takes.

```sh
R64_INTERPRET=1 R64_PROFILE=build/usa/profile.bin build/pc/trace.exe <executable> "<image>.bin" 999999 <recording>
python -I tools/funcmap.py <executable> build/usa/map.md played=<sweep .cov> tested=<fuzz .cov> profile=build/usa/profile.bin
```

The map describes the game's code, so like everything derived from the disc it is generated locally and not part of this repository. What it *shows* can be told.

### Three parts, very different

The executable falls into three stretches, recognisable by style alone (chapter 2):

| Part | Functions | Instructions | Share of the instructions executed in a played level |
|---|---|---|---|
| The game's own logic (compiled C) | 580 | 40,855 | 6.3% |
| Drawing code written by hand in assembly | 125 | 10,123 | 38.8% |
| Libraries linked in (the console maker's kit) | 591 | 26,229 | 54.9% |

More than half of the program, by size, is the game's logic, and it accounts for a sixteenth of the work. This is the part that makes the game *this* game, and it can be carried over untouched and unoptimised.

### Half the work is waiting

One library function of 39 instructions takes **49%** of everything executed. It is the "wait for the next video frame" routine: a loop that watches a counter until the frame interrupt bumps it. The game finishes its frame early and spends the rest of the time going round that loop.

On the original machine that cost nothing: the processor had nothing better to do. In a port it is pure waste, and the easiest saving there is. A port can notice that the program is in that loop and jump straight to the moment it ends, with exactly the same result, since nothing else happens in between. On a PC that halves the processor use; on a slow console it doubles the time available for everything else.

### Then the drawing code

After the wait, the busiest functions are all in the hand-written drawing code: transforming the level's polygons with the 3D coprocessor, sorting them by depth, and building the lists of drawing commands for the graphics chip. Together with the work the graphics chip itself does (72% of the PC build's time, chapter 4), this is where a platform with its own 3D hardware gains: these routines take models and a camera and produce triangles, which is exactly what such hardware is for. Replacing them is the largest single piece of work in an optimised port, and the only one that needs understanding the game's data.

## Size on the N64

The first measurement for the console is not speed but size. The generated C, compiled for the console's processor:

| Translated code | Original size | Compiled for N64, optimised for size | for speed |
|---|---|---|---|
| The executable | 334 KB | 4.1 MB | 6.3 MB |
| Level-file code and the extra code file | about 150 KB | 8.4 MB | not measured |

The console has 8 MB with its memory expansion, and the game's own memory needs 2 of them. So as generated today, the translation does not fit, by a wide margin. The reasons are known and are the translator's doing, not the game's:

- Every block starts with the bookkeeping that keeps both engines in step (chapter 4): charge time, check for an interrupt, check for a pause, land a delayed load. It is written out in full at each of the 14,745 blocks of the executable.
- In level-file code every instruction is its own block, which was the simplest way to keep it exact. That is why 150 KB turns into 8.4 MB.

Both were done the same day, and nothing else changed:

| Translated code, compiled for N64 (size) | As first generated | One short test per block | Runs in level-file code | One counter |
|---|---|---|---|---|
| The executable | 4.1 MB | 2.5 MB | 2.5 MB | 2.3 MB |
| Level-file code and the extra code file | 8.4 MB | 3.9 MB | 2.2 MB | 1.7 MB |
| Together | 12.5 MB | 6.4 MB | 4.7 MB | 4.0 MB |

**One short test per block.** The three rare reasons to leave a block (the host wants control, an interrupt waits, a loaded value is still on its way) now sit side by side in one word of memory. A block asks one question, "is that word non-zero, or is the clock due?", and in the usual case just adds its instructions to the count. Otherwise it calls one shared function that applies the full rule, the same as before.

**Runs in level-file code.** The interpreter charges this code one instruction at a time, and recorded sessions depend on exactly that, so the count could not change. Instead, consecutive instructions are grouped into a *run* that is taken in one go only when nothing could have stopped it inside: no clock tick falls within it and no interrupt is due. When one of those is the case, the interpreter takes the run instruction by instruction. One case is left: a store inside a run can itself make an interrupt due (by writing to the interrupt controller). After each memory access the run checks, and if so hands back the time it charged for the instructions not yet executed and leaves right there.

That last path taught a lesson about tests. Broken on purpose, it changed nothing in a recorded session nor in the sweep of all 42 level files: the game never does that. A path no test runs is not verified, however careful the reasoning. So the made-up-state test of chapter 5 got a new kind of situation (interrupts let through, some waiting behind a closed mask, and registers pointing at the mask): with it the broken version shows 168 differences and the right one none.

The same new situations then found a real mistake in the first change. The shared function answered "carry on" with the number 0 and "leave" with the address to leave at; but 0 is an address too, and an interrupt handler set up from nonsense can send the program there. One block out of 14,745 showed it. No played session ever would have. The answer and the address are now two separate things.

**One counter.** Reading what the compiler produced for the console showed that almost half of it was still the start of each block, about 16 instructions. Every block kept two numbers up to date: the total of instructions run (64 bits) and the countdown to the next clock tick. The total is now worked out from the countdown, so a block updates one. Two guesses turned out worthless when measured, because the compiler was already doing them: moving memory accesses out of line, and keeping a pointer to the registers at hand. Measure before optimising.

4.0 MB of code plus the game's 2 MB fits in 8, with little to spare. Two things remain, and neither is squeezing harder:

- Level-file code is 58 separate pieces (57 from level files plus the extra code file) and a level uses a few of them. On a cartridge, which unlike a CD answers at once, the pieces a level needs can be loaded when it starts.
- A translator that writes the console's own machine language instead of C. Both processors belong to the same family, so most instructions could be copied nearly as they are.

## The cartridge is not a CD

In a recorded session of the first level (almost six minutes) the game reads 6,571 sectors, 13.5 MB of data. A double-speed drive delivers 150 sectors a second, so that is some 44 seconds of reading on the original machine, seeks not counted. The drive in this project answers ten times faster (4 seconds), and a cartridge has no delay to speak of. A port to a cartridge can make loading screens nearly disappear, and can afford to fetch things when they are needed instead of keeping them in memory.
