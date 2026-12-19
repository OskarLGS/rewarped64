# Rewarped 64

Tools to statically recompile a PSX platform game from **your own copy of the disc**, with the goal of running it on PC and on N64 (emulator and real hardware with the Expansion Pak).

This is a personal, non-profit project. It is not affiliated with the rights holders of the game or with the console manufacturers.

## What is and is not here

- **Included**: analysis, extraction and (in progress) recompilation scripts.
- **Not included**: disc images, game files, game code or generated ROMs. None of that is stored in this repository or distributed. You need your own dump of the original disc.

## Status

Analysis stage: reading the disc, measuring the data and finding the functions of the executable. Nothing is playable yet.

## Usage

Requires Python 3. Put the disc image in the repository root (git ignores it).

```sh
python -I tools/unecm.py "<image>.bin.ecm" "<image>.bin"     # only if it comes as .ecm
python -I tools/isols.py "<image>.bin" extracted/usa          # list and extract the files
python -I tools/nsfstat.py extracted/usa                      # level size by page type
python -I tools/entrystat.py extracted/usa                    # size by entry type
python -I tools/analyze.py extracted/usa/<executable>         # functions and hardware usage
```

## Plan

1. Analysis of the disc and the executable.
2. Recompilation of the code to C, with a hardware layer for PC.
3. Hardware layer for N64 with [libdragon](https://libdragon.dev), tested in [ares](https://ares-emu.net).
4. Real console.

Optional goal: make the N64 ROM fit a 64 MB cartridge, the size of the largest games actually released for the console.

Decisions and their reasons are in [`docs/decisions.md`](docs/decisions.md).
