# Rewarped 64

<p align="center"><img src="assets/logo.png" alt="Rewarped 64 logo" width="360"></p>

Tools to statically recompile a PSX platform game from **your own copy of the disc**, with the goal of running it on PC and on N64 (emulator and real hardware with the Expansion Pak).

This is a personal, non-profit project. It is not affiliated with the rights holders of the game or with the console manufacturers.

## What is and is not here

- **Included**: analysis and extraction scripts, the runtime that stands in for the console, and the documentation.
- **Not included**: disc images, game files, game code or generated ROMs. None of that is stored in this repository or distributed. You need your own dump of the original disc.

## Which discs

The game is the third of its series, the one that travels through time, released for PSX in 1998. Discs are told apart by the product code printed on them, which is also the name of the executable on the disc. Nothing here is written for one particular disc: the tools read whatever executable and level files they are given, and each disc gets its own translation (`make REGION=<folder>`).

| Disc | Product code | State |
|---|---|---|
| North America | SCUS-94244 | The reference. First level played to the end by a person. All 42 level files entered and run by the automatic test: translated code and interpreter agree in every one. |
| Europe | SCES-01420 | First level played to the end by a person. All 46 level files pass the automatic test. 50 Hz picture. Its N64 ROM, with the language chosen when it is made, starts and plays by itself in twelve level files at full speed (27-12-2026, in the emulator); nobody has played it. |
| Japan | SCPS-10073 | All 42 level files pass the automatic test. Its N64 ROM starts, saves, and plays by itself in eight level files at full speed (27-12-2026, in the emulator); nobody has played it. |
| Japan, shop demo | PAPX-90070 | Builds unchanged. All 14 level files pass the automatic test. Not played by a person. |

To check which disc you have, compare the SHA-1 of the whole image (a raw `.bin` with 2,352 bytes per sector, single track) or of its executable (the file on the disc named after the product code, as `tools/isols.py` extracts it):

| Product code | SHA-1 of the whole image | Executable | SHA-1 of the executable |
|---|---|---|---|
| SCUS-94244 | `ae57f60f577c610476c7b8885bd76a6bea20d9de` | `SCUS_942.44` | `ffa9252384eb16ce5ae14061bb87c86701ab4893` |
| SCES-01420 | `ce227fdc987bf35432b6ed0bf09348e6dd4e6b4c` | `SCES_014.20` | `275fd893e4518a1b2bdfa7801df06fcdbf10d09f` |
| SCPS-10073 | `437138866b50cb7bb8af82cce61470f85388050c` | `SCPS_100.73` | `9514bf0b74c6a20666ecdc9aae03ccefb3c03bcf` |
| PAPX-90070 | `ae6cde6f3b6a7e232d6902eb1caca52c5e923b37` | `PAPX_900.70` | `2649957ccf276bafff2c2e898642399ded4e5ead` |

An image that came as `.ecm` must be unpacked first (`tools/unecm.py`, which rebuilds it bit for bit and checks it against the checksum inside the file). The image hash depends on how the disc was dumped; if yours differs, the executable's hash is the one that decides.

Other pressings (reprints, budget re-releases) have not been tried. A program refuses to start with an executable other than the one it was translated from, so a mismatch shows at once and cannot go wrong quietly.

## Documentation

The documentation is the main product of this project: it is written so that someone who has never done this can follow how a console game is taken apart and made to run elsewhere.

Just want to play? The [player guide](docs/guide.md) goes from your disc to a PC program or a ROM. New to all this? Start with the [overview](docs/overview.md), one page with two diagrams, and keep the [glossary](docs/glossary.md) at hand.

1. [The disc](docs/01-the-disc.md): how a PSX disc image is laid out, what is on it and how big it is.
2. [The executable](docs/02-the-executable.md): the program format, how functions are found, and what cannot be known ahead of time.
3. [Running it](docs/03-running-it.md): the interpreter, the BIOS and hardware replacements, and what the boot trace shows.
4. [Translating to C](docs/04-translating-to-c.md): the static recompilation itself, how it copes with code that will not sit still, and how it is checked.
5. [Testing every level without playing](docs/05-testing-every-level.md): how to get into any level from a cold start, a player that does not look, what each level file holds, and what the test found.
6. [N64: first steps](docs/06-n64-first-steps.md): the tools, installing them, the smallest possible ROM, and how to check it from a script.
7. [A map for porting](docs/07-porting-map.md): what is shared and what a new platform must supply, where the time goes, and how big the translated code is on the N64.
8. [Fitting the cartridge](docs/08-fitting-the-cartridge.md): what the disc is made of, and how the whole game goes into a 64 MB ROM without changing what it reads.
9. [Drawing with our own code](docs/09-drawing-natively.md): how the game turns a level into a picture, our replacement for the scenery routine, and how both are run side by side to prove it equal.
10. [Two consoles](docs/10-two-consoles.md): how the two machines differ, what made the game slow on the N64 and what cured it, what a cartridge allows, where the space went, and how much is still translated.
11. [Rewriting by hand](docs/11-rewriting-by-hand.md): how much of the game runs inside a level, how a function is written again by hand and compared with the original at every call, the traps, and the lists of what is done.
12. [The first two games](docs/12-the-first-two-games.md): the elder two of the series with the same tools: what was missing for them to start on the PC, and whether they would fit in a cartridge.
13. [Progress videos](docs/13-progress-videos.md): filming the N64 build at the console's own speed, however slow the emulator goes.
14. [In four megabytes?](docs/14-in-four-megabytes.md): where the console's memory goes, how much of its own the game uses, and how a build that runs without the Expansion Pak came out of it.
15. [A page of options](docs/15-options.md): the player chooses the picture's size, smooth edges, trembling corners and the language, from a page of our own inside a game that knows nothing about it.

Also: [the roadmap](docs/roadmap.md), what comes next step by step; [decisions and their reasons](docs/decisions.md); and [saving on a Controller Pak](docs/controller-pak.md), a design put off until later.

## Status

**The game is playable on PC, with sound, running as translated C code.** All of the game's code is translated to C ahead of time: the executable (1,228 of the 1,296 functions found, 76,817 instructions; the rest is data that looked like code), the machine code hidden inside the level files and a small code file loaded at run time. Our interpreter remains as the reference and as a fallback; in the recorded sessions it has nothing left to run. Around it sit our own replacements for the BIOS, the interrupt system, the timers, the CD drive, the controller port and memory card, the sound chip, the 3D coprocessor and the graphics chip. Two levels have been played from start to finish. The controller with sticks and vibration is imitated too, but nobody has tried it with a real gamepad. The European disc builds and runs too (`make REGION=eur`), and its first level has been played through too.

The translated code is checked against the interpreter: after minutes of recorded play, the whole machine state is identical in both. An automatic test enters every level file of all four discs (144 in total) and finds no difference and nothing left for the interpreter to run. Playing covers about three quarters of the executable's code; a second test, which calls every block of translated code with made-up states in both engines, covers practically all of it (all but 7 instructions on the reference disc) and all the code from level files, again with no difference.

The PC version is close to complete; what is left is playing more of the game to find what breaks.

The N64 version runs in the emulator, with sound, controller, Rumble Pak and saving, and practically at the original's speed (25-12-2026, USA disc). Measured with the automatic player in 41 of the 42 level files: 60 video frames, a second of the game, take from 1.00 to 1.05 seconds; only the second in which a level is left, while the next is loaded, goes up to 1.4. The emulator does not count the time the graphics chip takes to paint, and nobody has tried it on a real console yet. All the code it carries, of the executable and of the level files, is by now rewritten by hand, each function compared with the original: nothing translated is left in the ROM ([chapter 11](docs/11-rewriting-by-hand.md)), and scenery, objects, land and sea are worked out by the console's second processor ([chapter 9](docs/09-drawing-natively.md)). There is no imitation of the CD drive, the controller port or the clock interrupts, and no copy of the original's sound and video memory: recordings and textures are read from the cartridge when they are wanted ([chapter 6](docs/06-n64-first-steps.md)). It needs the Expansion Pak. The European disc has its ROM too, with all of this. From the title's menu or the pause a page of our own lets the player choose the picture's size (up to 640 by 480), smooth edges and the original's trembling corners ([chapter 15](docs/15-options.md)). What still looks different is mostly light: glows and explosions are paler than the original's. A person has played several levels on the emulator with an older version. The first two games of the series run too, slower ([chapter 12](docs/12-the-first-two-games.md)).

No pictures of the game are included here: they are the game's artwork.

## Two flavours

The plan is one code base with two ways of running it. **Vanilla** behaves like the original, wobbly polygons and warped textures included, and is the reference for every check. **Enhanced** takes liberties: perspective-correct textures, other resolutions, steadier geometry, faster shortcuts. On the PC only vanilla exists today; on the N64 some of those liberties are the player's to choose ([chapter 15](docs/15-options.md)).

## Usage

Requires Python 3 for the tools, and GCC, Make and SDL2 for the runtime (on Windows: MSYS2, UCRT64 shell). Put the disc image in the repository root (git ignores it). On Linux the commands are the same with `python3` for `python` and without `.exe`.

```sh
python -I tools/unecm.py "<image>.bin.ecm" "<image>.bin"     # only if it comes as .ecm
python -I tools/isols.py "<image>.bin" extracted/usa          # list and extract the files
python -I tools/nsfstat.py extracted/usa                      # level size by page type
python -I tools/entrystat.py extracted/usa                    # size by entry type
python -I tools/analyze.py extracted/usa/<executable>         # functions and hardware usage
python -I tools/dis.py extracted/usa/<executable> <address>   # disassemble

make                                                          # build everything for the PC (make REGION=eur for files extracted to extracted/eur)
make test                                                     # check the imitated hardware, no disc needed
make check IMAGE="<image>.bin" REC=<recording>                # translated code against interpreter over a recorded session
build/pc/rewarped.exe extracted/usa/<executable> "<image>.bin"    # the game in a window
build/pc/trace.exe extracted/usa/<executable> "<image>.bin" 600   # boot trace, no window
python -I tools/vram2png.py build/pc/vram.bin build/pc/vram.png   # look at video memory
```

## Plan

1. Analysis of the disc and the executable. *(done)*
2. Runtime: interpreter, BIOS, interrupts, CD drive, 3D coprocessor, graphics chip. *(playable on PC with sound)*
3. Recompilation of the code to C, checked against the interpreter. *(done: executable, level files and the extra code file)*
4. Hardware layer for N64 with [libdragon](https://libdragon.dev), tested in [ares](https://ares-emu.net). *(USA disc: running at nearly full speed, all of it by hand; what is left is in the [roadmap](docs/roadmap.md))*
5. Real console.

Optional goal, reached for the USA disc on 19-12-2026: the N64 ROM fits a 64 MB cartridge, the size of the largest games actually released for the console (62.1 million bytes since recordings and textures are left uncompressed, or 64.5 with the pack that loads faster; nothing of the game left out; chapter 8).

