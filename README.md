# Rewarped 64

Tools to statically recompile a PSX platform game from **your own copy of the disc**, with the goal of running it on PC and on N64 (emulator and real hardware with the Expansion Pak).

This is a personal, non-profit project. It is not affiliated with the rights holders of the game or with the console manufacturers.

## What is and is not here

- **Included**: analysis and extraction scripts, the runtime that stands in for the console, and the documentation.
- **Not included**: disc images, game files, game code or generated ROMs. None of that is stored in this repository or distributed. You need your own dump of the original disc.

## Documentation

The documentation is the main product of this project: it is written so that someone who has never done this can follow how a console game is taken apart and made to run elsewhere.

1. [The disc](docs/01-the-disc.md): how a PSX disc image is laid out, what is on it and how big it is.
2. [The executable](docs/02-the-executable.md): the program format, how functions are found, and what cannot be known ahead of time.
3. [Running it](docs/03-running-it.md): the interpreter, the BIOS and hardware replacements, and what the boot trace shows.

Also: [decisions and their reasons](docs/decisions.md).

## Status

**The game runs in a window on PC.** The original program runs inside our interpreter, on our own replacements for the BIOS, the interrupt system, the timers, the CD drive, the controller port, the 3D coprocessor and the graphics chip. It loads its files from the disc image and renders in real time, about four times faster than needed.

Still missing: sound, memory cards, and the two things the project is really about, the translation to C and the N64 port. Keyboard input is wired but has not been tried by a person yet.

No pictures of the game are included here: they are the game's artwork.

## Two flavours

The plan is one code base with two ways of running it. **Vanilla** behaves like the original, wobbly polygons and warped textures included, and is the reference for every check. **Enhanced** takes liberties: perspective-correct textures, other resolutions, steadier geometry, faster shortcuts. Only vanilla exists today.

## Usage

Requires Python 3 for the tools, and GCC, Make and SDL2 for the runtime (on Windows: MSYS2, UCRT64 shell). Put the disc image in the repository root (git ignores it).

```sh
python -I tools/unecm.py "<image>.bin.ecm" "<image>.bin"     # only if it comes as .ecm
python -I tools/isols.py "<image>.bin" extracted/usa          # list and extract the files
python -I tools/nsfstat.py extracted/usa                      # level size by page type
python -I tools/entrystat.py extracted/usa                    # size by entry type
python -I tools/analyze.py extracted/usa/<executable>         # functions and hardware usage
python -I tools/dis.py extracted/usa/<executable> <address>   # disassemble

make                                                          # build everything
make test                                                     # check the 3D coprocessor
build/pc/rewarped.exe extracted/usa/<executable> "<image>.bin"    # the game in a window
build/pc/trace.exe extracted/usa/<executable> "<image>.bin" 600   # boot trace, no window
python -I tools/vram2png.py build/pc/vram.bin build/pc/vram.png   # look at video memory
```

## Plan

1. Analysis of the disc and the executable. *(done)*
2. Runtime: interpreter, BIOS, interrupts, CD drive, 3D coprocessor, graphics chip. *(the game runs in a window on PC; sound pending)*
3. Recompilation of the code to C, checked against the interpreter.
4. Hardware layer for N64 with [libdragon](https://libdragon.dev), tested in [ares](https://ares-emu.net).
5. Real console.

Optional goal: make the N64 ROM fit a 64 MB cartridge, the size of the largest games actually released for the console.

