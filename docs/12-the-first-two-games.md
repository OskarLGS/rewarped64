# 12. The first two games

The third game is the one this project is about. Its two elder sisters came out in 1996 and 1997, from the same people, and share a good part of their code. How much of ours would do for them? The question was asked on 21-12-2026, and the answer came the same night: nearly all of it. Both start on the PC, from the owner's discs.

They are translated apart (`REGION=usa1` and `REGION=usa2`, the names of their folders under `extracted/`; each gets its own programs). In the N64 build what only they need is behind `R64_FIRST_GAMES`, which the third game's ROM does not have: its code stays where it was, to the byte.

## Three discs side by side

| | First | Second | Third |
|---|---|---|---|
| Sectors on the disc | 268,743 | 81,979 | 121,229 |
| The game's own files | 229 MB | 167 MB | |
| Functions in the executable | 877 | 1,083 | 1,296 |
| Instructions | 65,263 | 75,361 | 77,207 |
| Translated to C | all | all but 6 | all |

The files have the same names and shape: levels as a pair, one with the contents (`.NSF`, in pages of 64 KB) and one with the index (`.NSD`).

More than half of the first disc is one file of 320 MB that is not a level. Its bytes look like chance: no compressor takes anything off it, no block of it repeats, and its name is not in the executable. It looks like padding. Nothing asked for it in the runs made so far.

The first game's pages have a trick that the later ones dropped: 857 of its 3,687 are compressed on the disc, with a small scheme of "copy *n* bytes from *d* bytes back". Undone, they are pages like the others, and all 3,687 read well.

## What was missing

Three things, all small:

- **Colours by light.** The first game works out the shade of a corner from the direction it faces and three lamps; the 3D coprocessor has a family of commands for it that the third game never uses. Without them the hero was a white paper figure. The whole family is in now, written twice, once in `gte.c` and once more plainly in `test_gte.c`, and compared with random numbers by `make test`. The N64 build of the third game leaves it out.
- **The oldest way to read the controller**: the kernel puts the buttons of both pads in one word, with their two bytes the other way round.
- **Three places inside the kernel.** The second game's controller library looks up the kernel's table of functions and calls code at a fixed distance from one of them. We have no kernel there, only empty memory, and the processor ran through it up to the program. Each of the three places now has a "return".

## Would they fit in a cartridge?

The largest cartridge ever sold for the N64 held 64 MB, that is 67,108,864 bytes. Our own program adds about 1.7 million to a packed disc.

| | Packed | ROM | Left |
|---|---|---|---|
| First | about 54 million (worked out, not packed yet) | about 57 | about 10 |
| Second | 63,075,822 | about 64.8 | about 2.3 |
| Third, for comparison | 52.6 million | 54.2 | 12.9 |

The second is packed by the same `tools/pack.py`, with no change, and every sector compared with the disc. It fits, with little to spare: a cartridge that also saves should stay under 66,977,792 (chapter 6).

The first needs work in the packer. Taking its pages as the disc has them would keep the old compression, which is worse than ours; so they have to be undone when packing and made again, to the byte, when the game asks. The figure is what the contents of all its pages take once each, compressed as the packer does.

## Checked

3,000 frames of each with the same made-up button presses, up to the first level of the first game and the title menu of the second: translated code and interpreter end in the same state (`D9627E25989E948C` and `00B327B21E2F8E69`), and the second ends there from its packed disc too. The third game's reference (`level1s.rec`) ends where it always did.

The free test program with a real console's answers (chapter 5) agrees on the first of the new commands and stops before the rest, at a combination of the matrix command that makes no sense and that we do not imitate. Nobody has played either game yet.
