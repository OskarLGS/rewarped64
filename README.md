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

The original program boots and runs its main loop inside our interpreter, with our own replacements for the BIOS, the interrupt system and the CD drive. It loads its files from the disc image. **Nothing is drawn or heard yet**: the graphics chip, the 3D coprocessor and the sound chip are placeholders, and the translation to C has not started.

## Usage

Requires Python 3 for the tools, and GCC and Make for the runtime (on Windows: MSYS2, UCRT64 shell). Put the disc image in the repository root (git ignores it).

```sh
python -I tools/unecm.py "<image>.bin.ecm" "<image>.bin"     # only if it comes as .ecm
python -I tools/isols.py "<image>.bin" extracted/usa          # list and extract the files
python -I tools/nsfstat.py extracted/usa                      # level size by page type
python -I tools/entrystat.py extracted/usa                    # size by entry type
python -I tools/analyze.py extracted/usa/<executable>         # functions and hardware usage
python -I tools/dis.py extracted/usa/<executable> <address>   # disassemble

make                                                          # build the boot trace
build/pc/trace.exe extracted/usa/<executable> "<image>.bin" 600
```

## Plan

1. Analysis of the disc and the executable. *(done)*
2. Runtime: interpreter, BIOS, interrupts and CD drive. *(boots; graphics, 3D coprocessor and sound pending)*
3. Recompilation of the code to C, checked against the interpreter.
4. Hardware layer for N64 with [libdragon](https://libdragon.dev), tested in [ares](https://ares-emu.net).
5. Real console.

Optional goal: make the N64 ROM fit a 64 MB cartridge, the size of the largest games actually released for the console.

