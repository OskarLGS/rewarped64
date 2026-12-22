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

Yes, both. The largest cartridge ever sold for the N64 held 64 MB, that is 67,108,864 bytes.

| | Packed | ROM | Left |
|---|---|---|---|
| First | 56,663,319 | about 58.1 million | about 9 |
| Second | 63,075,822 | 64,520,192 | 2.6 |
| Third, for comparison | 52.6 million | 54.2 million | 12.9 |

Both packs were compared with their discs sector by sector (`make packcheck`; the first game's 99,786 sectors with data). A cartridge that also saves should stay under 66,977,792 (chapter 6): the second does, with little to spare.

### A compressor from 1996, made again

The second game needed no change in `tools/pack.py`. The first did, because of its compressed pages. Everything in them is also in pages that are not compressed, so for the contents they cost nothing. But the game reads the compressed ones and undoes them itself. Kept as they are, they take 28 million bytes and the cartridge is too small. So they have to be compressed again when the game asks, and come out *the same to the byte*: of another length, everything behind them would be out of place.

The format says how to undo a page, not how it was made. At each point the program looked for a stretch it had already written that is equal to what comes next, and often several are equally long. Which one did it take? A few tries, each compared with the 857 pages of the disc, told it bit by bit:

1. Always the longest: the *size* of every page came out right at once. Only the choice among equals was wrong.
2. The oldest among equals: right for the first 4 KB of a page, then not. So the past was not looked through in order. A well-known way of finding stretches quickly keeps them in a binary tree, sorted like a dictionary; then it is the shape of the tree that decides.
3. That tree, with the usual variations tried by a loop. One gave 3 pages in 27: a single tree, where a stretch that grows too old is replaced by the next one in order.
4. A copy can be 3 to 9 bytes long, or 64, so a match of 30 is worth no more than one of 9. Counting it as 9 changed which is found first: 27 of 27, and 841 of 857.
5. The last sixteen differ near the end of the page. The program compared 64 bytes without looking whether the page had ended. With the rest of the page in sight, 845; with zeros behind the page, all 857.

It is `runtime/pack_old.c`, 100 lines, and only the first game's builds have it. On the console a compressed page has not been timed yet.

## On the N64

Both start in ares, drawn by the console's own hardware, with the CD drive and the controller port imitated as in the third game's first ROMs. Seconds of the console's time for 60 video frames (1 is full speed):

| | At first | On 22-12-2026 |
|---|---|---|
| First, first level (frames 3,120 to 3,660 of a scripted game, from a snapshot) | 3.24 | 1.82 |
| Second, opening scenes | up to 9.5 | 2.6 to 5.2 |

The second one's first gain came from the translator: its busiest drawing loop, 400 bytes that only a table in the data points at, had been left to the interpreter. What made the third game fast is tied to its own routines, which the elder two have in other versions. For the first game the work has begun:

- **Colours by light**, a sixth of its time, have a fast road in the coprocessor.
- **Its scenery** is one hand-written loop of triangles (`80035438`, `runtime/n_first_scenery.c`): 0 differences with the original in 1,430 calls. Written again in C with every corner projected only once, it was hardly faster on the console (1%): its time goes in fetching triangles and corners from all over the memory. So it does what the third game's does (chapter 9) and hands the second processor a list of triangles prepared once. 20% faster. Two things had to be translated between the games. The first turns a piece of scenery and *then* moves it into place, already turned, where the lists expect the place before turning; turning it back gives whole numbers, near enough, since that is what the game started from. And its places on the screen count from the middle of the picture.
- With the PC drawing the same lists (`R64_NATIVE=scene`), 0.2% of the pixels differ visibly from the original's commands.

**A strip of a picture.** The first ROMs of this game were called good because they ran and lit pixels. The first look at a picture from inside the level showed a strip 20 lines high. The height of the picture is taken from the command that clears it, and this game clears it in two goes: the ground, and a band of 20 lines at the top in the colour of the sky. The band came last and was believed. A comparison had been fooled just before in the same way: the run to compare had been stopped for taking too long, so the "same" picture was the other run's own. Now the script says when a run does not finish. Numbers that agree are worth what the look behind them is worth.

- **Its objects** are drawn by another loop of triangles (`8003460C`, `runtime/n_first_object.c`): 0 differences in 10,383 calls, and 8% faster. Here keeping the corners does pay: a model is small, each corner belongs to some six triangles, and its light is kept along with its place. What each triangle adds is a multiplication by its colour.

Left: more of the objects by the second processor, as in the third game; the shadow under the hero, lighter than it should be; and everything of the second's.

## Checked

3,000 frames of each with the same made-up button presses, up to the first level of the first game and the title menu of the second: translated code and interpreter end in the same state (`D9627E25989E948C` and `810A872510FA068C`), from the disc and from the pack. The third game's reference (`level1s.rec`) ends where it always did.

The free test program with a real console's answers (chapter 5) agrees on the first of the new commands and stops before the rest, at a combination of the matrix command that makes no sense and that we do not imitate. Nobody has played either game yet.
