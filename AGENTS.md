# Rewarped 64

Static recompilation of a PSX game, from the user's own copy of the disc, to run it on PC and on N64 (ares emulator and real console with Expansion Pak and flashcart). Personal project: all work is done on the user's own disc images and nothing that comes out of them enters the repo.

**The repo is public** (GitHub `OskarLGS/rewarped64`, an exception to the Forgejo rule). Before every commit, check that no disc image (`.bin`, `.cue`, `.iso`, `.ecm`…), game file, disassembly, recompiled code or personal data is staged.

**Everything in this repo is in English**: README, docs, comments and commit messages. Replies to the author in chat stay in Spanish. The local folder is still called `crash64warped`.

Common rules and knowledge: `~/cerebro/AGENTS.md` (do not repeat here what is already there).

## Estado
<!-- Field names stay in Spanish: ~/cerebro/herramientas/estado.py parses them. -->
- **Familia:** personal
- **Publicado:** not released
- **En curso:** C recompiler, since 19-12-2026
- **Siguiente:** write the MIPS-to-C translator (with run-time dispatch for the 25 functions that need it) and get the recompiled executable to start on PC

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
- `tools/` — analysis and extraction scripts for the disc images.
- `extracted/` — files taken from the discs (ignored by git).
- `build/` — everything generated: function lists, later the recompiled C (ignored by git).

## Measured on the discs (19-12-2026)
- Executable: 334 KB, loads at `0x80010000`, entry at `0x800489F8` (USA `SCUS_942.44`, Europe `SCES_014.20`).
- Levels: `.NSF` files made of 64 KB pages, each with an `.NSD` index. USA 42 files and 149.6 MB; Europe 46 and 201.7 MB.
- The rest of the disc is not the game: a demo of another game (55 MB) and padding (42 MB).
- USA without duplicate pages: 134 MB; with per-page zlib: 79 MB. Unique entries add up to only 68 MB (pages have a lot of slack), so repacking by entry should fit a 64 MB cartridge. Not verified yet.
- Europe is bigger because of speech: 40.9 MB against 8.7 MB (five languages).
- 54 of the 118 object code entries (GOOL) in USA contain what looks like native MIPS (an aligned `jr ra`). The recompiler has to handle that code too, not only the executable.

## Measured on the USA executable (19-12-2026)
- 1,266 functions found and 76,623 instructions reached. 722 of those functions come from guesses (unreferenced prologue, address built in code, or whatever starts right after another function ends): guesses that run into an invalid instruction are dropped, but they are not verified one by one.
- 9.1 KB remain unreached before `0x8005DDC4`: half is data (strings and pointer tables at the start and between the libraries) and there is at least one 1.5 KB block of valid code at `0x80042648` that is never reached.
- 30 jump tables resolved. 44 indirect jumps cannot be resolved before running, in 25 functions (10.5 KB of code, marked `dispatch` in `functions.txt`), almost all in the hand-written assembly between `0x80038E28` and `0x80042ED4`. Seen so far: return addresses kept in registers other than `ra` (`at` is the most common), computed jumps into unrolled loops, tables whose address is loaded at run time, and two thunks that jump through pointers stored above the executable image.
- It barely touches the hardware directly: 39 distinct BIOS calls, 3 timer accesses and 2 to the sound chip; graphics, CD and pad go through the libraries linked into the executable. Heavy use of the scratchpad.
- 3D coprocessor: 9 distinct commands (MVMVA, RTPT, RTPS, DPCS, AVSZ4, NCLIP, AVSZ3, DPCT, GPL).
- The European version has the same structure with shifted addresses (checked only with the first pass of the analysis).

## Decisions
In `docs/decisions.md`, with their reasons.

## Gotchas
- `tools/unecm.py` leaves the error-correction bytes as zeros: the image it writes is good for reading data, it is not bit-identical to the disc.
- Run the scripts with `python -I` and from outside `extracted/`.
