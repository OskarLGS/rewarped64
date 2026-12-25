# 14. In four megabytes?

An N64 comes with 4 MB of memory. A small box sold apart, the Expansion Pak, makes them 8, and our ROM needs it. This chapter is a study: where the 8 MB go, how much of its own memory the game really uses, what could be given back, and whether all that adds up to a ROM for a console without the box. Only one step of it has been taken (the 128 KB below). All of it is about the USA disc on 25-12-2026.

**The short answer: no, not at the speed and with the picture we have today.** Every idea here together ends some 340 KB over. With pictures of 320 dots across instead of 512 it is still some 100 over. Only with two of those in memory instead of three does it fit, by about 40 KB, which is less than the error of the sum, and with two pictures the game slows down by a quarter to a third. But the steps are worth taking for the 8 MB build too: the first ones give more than one megabyte for better graphics.

A word on the figures: **(m)** is measured, **(e)** is estimated, that is, worked out from sizes or from a trial of something similar. 1 KB is 1,024 bytes, 4 MB are 4,096 KB.

## Where the 8 MB go

Inside level 1, before this chapter's step (m; the heap's rows are the sizes the source asks for, and they add up to what the ROM says is left):

| What | KB |
|---|---|
| **The program** | **1,280** |
| The game's code written by hand (52 of them, scenery and objects) | 466 |
| The rest of the runtime (115) and what is only for the console (53) | 168 |
| The generated ways in: small functions by which one piece of code finds another by its original address | 131 |
| The SDK (82) and the C library (73) | 155 |
| Tables of those ways in: one entry for each word of the original's code | 234 |
| Other constants, small programs for the RSP, small variables, gaps | 126 |
| **Variables with a size fixed when building** | **835** |
| Room for the code of the level being played | 208 |
| What we remember of the scenery's polygons | 128 |
| Ring and output of the sound | 132 |
| One page of the disc, unpacked | 64 |
| Recordings on their way to the mixer | 50 |
| Notes of which level code is where | 40 |
| Models, tiles, poses, corners, texture lines | 105 |
| Everything else | 108 |
| **A gap**, because the game's memory must begin at a multiple of 64 KB | **61** |
| **The game's own memory**, the PSX's 2 MB | **2,048** |
| **Asked for while starting (heap)** | **2,553** |
| Three pictures of 512 by 240 | 720 |
| Objects on their way to the RSP | 512 |
| The scenery's polygons, ready for the RSP | 384 |
| Textures cut into tiles | 376 |
| Triangles ready to draw (233), runs of commands (100), scenery lists (37) | 370 |
| The SDK's drawing buffers (128) and queue (32) | 160 |
| The rest | 31 |
| **Stack** | **64** |
| **Free** | **1,351** |
| All | 8,192 |

In the moment between two levels 418 to 455 KB are free instead of 1,351. That is not a greater need: nearly all the difference is up to 14 pages of the next level (896 KB) unpacked before the game asks for them, only if there is memory for it. Without that memory the loading is slower and nothing else changes.

So the ROM needs 6,841 KB, and **2,745 have to go**.

## What the game uses of its 2 MB

The PC can tell. The trace has a new switch, `R64_TOUCHED=<from>,<step>`: it takes away the permission to read and write the game's memory, notes the 4 KB piece at each fault, gives that piece back, and starts again every `step` frames. `tools/touched.py` adds the logs up. It ran the way the console does, 6,000 frames of each of the 42 level files played by the robot of chapter 5, and the whole recorded game from power-on. All of this is measured.

| Part of the 2 MB | KB | What happens to it |
|---|---|---|
| The kernel's | 64 | 52 never touched |
| The original program: code | 308 | our own code does its work; 252 never touched in any run |
| The original program: data and variables | 72 | used |
| The game's heap, outside the pages | about 250 | 52 to 208 touched in a second |
| Page slots | 1,280 to 1,344 | below |
| Stack | 4 to 8 | used |

(The rows are rounded to whole pieces, and the slots' number changes with what the program takes at start.)

**The code nobody reads.** With all of it rewritten (chapter 11), the original's machine code lies there for nothing: a few constants among it are still read, and one small function is still interpreted. Together with the kernel's part there are holes of 140, 52, 52, 44 and 12 KB.

**The page slots.** The level files are made of 64 KB pages, and the game keeps 20 or 21 of them in memory. It holds on to some 12 to 16 at a time on average, and to all of them when it changes place. But it only looks at a part of each: in any one second 87 to 363 KB on average of the pages it holds, and half of a page's pieces are never looked at while it is there.

*Can it live with fewer slots?* We told it at power-on that it had less memory. It does not adapt: it waits for ever for a page that has nowhere to go. One level file stops with one slot less than today, others with 17 or 18, and the easiest play with 16. **Slots cannot simply be taken away.**

*Can it live with smaller ones?* This is the idea with the most to give. The game goes on believing that it has 21 pages, but only the 4 KB pieces it touches are there. The console's address translation notices a touch of a piece that is missing, as it already does for the hardware's addresses (chapter 6), and the piece is brought from the cartridge in place of the one longest unused. Played over the logs, for the slots alone and once a level is loaded:

| Pieces kept | Pieces brought per frame, mean of a level | One frame in a hundred brings more than |
|---|---|---|
| 256 KB | 0.34 to 1.71 | |
| 384 KB | 0.08 to 0.36 | 2 to 7 |
| 512 KB | 0.03 to 0.18 | |

(Four of the runs: the recorded game and three level files, one of them the hardest seen.)

Two things stand in the way, both measured:

- **The pages in memory are not the pages of the disc.** The game writes in them after loading: 14,000 to 25,000 words, spread over half the pieces. Up to a fifth are addresses inside the same page, which can be worked out again. The rest seem to be references to textures, changed each time a texture moves. A piece cannot just be thrown away: what was written has to be remembered (110 to 150 KB (e)) or done again.
- **The cartridge is nearly full.** Pages are packed whole. To unpack 4 KB alone it has to be packed alone, and that packs worse: 59% of its size against 50% (a sample of 465 pages), some 6.4 MB more, and it does not fit. In blocks of 8 KB, 56%, it just fits. And one 4 KB piece takes about 10 ms to unpack with the compressor we use (e, from chapter 8's times): a frame lasts 17.

## The ways to give memory back

| What | KB | Time it costs | Risk |
|---|---|---|---|
| Smaller room for level code: 208 KB to 128 | 80 (m) | none (m) | none seen; **done** |
| Generated ways in, and their tables | 131 (m) + 220 (e) | none, perhaps a gain | small; **done** |
| Half the room for the scenery's polygons and for objects | 448 (m) | 4 to 55 ms of each second of the game's work (m) | small: pictures not compared yet |
| Our own variables in the holes of the original's code | 288 (e; untouched: m) | none | medium: any road left to the original's code must be found first |
| Pictures of 216 rows | 72 (e) | none | small: our own setting of the video registers |
| Two pictures instead of three | 216 to 240 (m) | 30 to 57% more for everything (m) | the game no longer runs at full speed |
| Pictures 320 dots across | 243 with three, 162 with two (e) | none; a gain on a console | a coarser picture: the player sees it |
| Code for menus, start and saved games, brought when needed | 60 (e) | a moment on entering a menu | medium |
| SDK and C library: what only serves for messages | 80 (e) | none | small |
| Smaller sound ring (40), one drawing buffer less (64), gaps closed (60) | 164 (e) | waits, if cut too far | small |
| Pages by pieces of 4 KB | 750 (e), and 60 of the page being unpacked | much, on entering a place | high |
| The rest of the game's heap by pieces | 50 (e) | little | goes with the one before |

Why some are the size they are:

- **Pictures of 216 rows.** The game never draws in the first 12 rows of the 240 nor in the last 12: none lit in some 8,400 pictures of the recorded game nor in five level files (m). The SDK always makes 240, so the video registers would have to be ours.
- **16-bit pictures** are what we have already; nothing to win there.
- **Two pictures.** One is on the screen. With three, the next is drawn while a finished one waits for the screen's turn. With two, nobody can begin until that turn comes. Our own work did not change at all, and still 60 frames went from about 1,000 ms to 1,500 in level 1, 1,502 in `03`, 1,574 in `10`, 1,445 in `17` and 1,294 in `05` (m): a picture that misses the turn by little waits for a whole one more. It might be softened by asking for the picture later, when the game has done its sums and only drawing is left; not tried.
- **Tables to the cartridge.** Nearly all of the big ones belong to the ways in and go with them: 15,457 of their 79,729 entries are in use, so even alone, stored without the empty ones, they would give 157 KB (e). The rest, some 40 KB, are read all the time.
- **Code by pieces.** Inside levels nearly all the game's code runs: 277 KB of its 366 are called in one level file or another, 23 only at the start and in menus, 66 never in our runs (m). So overlays (code that takes turns in one room) give little.
- **Unpacked twice.** Only the page being unpacked (64 KB) and the pages kept ahead between levels, which are a luxury.

## The steps that are done

Both were done apart from each other, and the tables above are from before them. Together they give 512 KB: 1,351 KB free in level 1 became about 1,800. The room for level code ended at 104 KB, because the ways in that lived inside the pieces went too (chapter 11, "Batch 28"). What follows is the first of them, measured alone.


The code of the level files is 58 pieces, 373 KB. They take turns in a room, and it had 208 KB. No level uses more than 117, and the tool that gives each piece its place (`tools/levelcode.py`) finds one for all in 128 KB with practically nothing thrown out to come back: 5 instructions over all the runs, against 11,000 with 112 KB. One number in `n64/Makefile`, `LEVEL_ROOM_KB`. What it gives is 80 KB, and 128 in practice, because the gap before the game's memory got smaller at the same time.

| From a snapshot, ms per 60 frames, mean and worst (m) | Before | After | KB left before | After |
|---|---|---|---|---|
| Level 1, recorded game | 1,003, 1,037 | 1,004, 1,038 | 1,351 | 1,479 |
| Level file `03` | 998, 1,005 | 998, 1,013 | 1,351 | 1,479 |
| Level file `18`, leaving the level | 1,036, 1,215 | 1,036, 1,216 | 418 | 546 |

## The plan

Each step is of use by itself in the 8 MB build. What is needed starts at 6,841 KB and must end under 4,096.

| Step | KB | Needed after it |
|---|---|---|
| 1. Room for level code (done) | 80 (m) | 6,761 |
| 2. Ways in and their tables (done) | 351 (131 m, 220 e) | 6,410 |
| 3. Half the room for scenery and objects | 448 (m) | 5,962 |
| 4. Pictures of 216 rows | 72 (e) | 5,890 |
| 5. Messages out, sound ring, drawing buffer, gaps | 244 (e) | 5,646 |
| 6. Our variables where the original's code was | 288 (e) | 5,358 |
| 7. Menus and start brought when needed | 60 (e) | 5,298 |
| 8. Pages by pieces, 384 KB of them | 860 (e) | **4,438** |

(The 128 KB of the first step are its 80 and 48 of the gap, which is counted in step 5.)

It is 342 KB too much. From there only the picture is left to pay with:

| And then | Needed | Of 4,096 | Speed |
|---|---|---|---|
| Two pictures of 512 by 216 | 4,222 | 126 over | two thirds to three quarters |
| Three pictures of 320 by 216 | 4,195 | 99 over | as now |
| Two pictures of 320 by 216 | 4,060 | 36 to spare | two thirds to three quarters |

**So: steps 1 to 7 are good work whatever happens**, some 1,540 KB that the 8 MB build can spend on a depth buffer (240) or on a sharper picture. **A 4 MB build does not fit at full speed, with what is known today.** It fits only on paper: with every step at its full value, two coarser pictures, a cure for the waiting they bring, and step 8, the hardest in this list, working in every level. The player would lose sharpness from side to side and, without that cure, speed; and would wait longer on entering places. The level files that need all their slots at once, and `10`, which brings the most pieces, would be the first to stutter. No level is known to be impossible; none is known to fit.

Two levers were not tried because nothing measured says how far they go: the tiles (376 KB) and the ready triangles (233). If both could be halved, 300 KB more, three pictures of 320 dots would fit with some 200 to spare, at full speed. That, and not two pictures, looks like the road.

## The experiment that decides

Everything hangs on step 8: without it the best of those tables is some 800 KB over. It can be tried on the PC without touching the console: a pool of 384 KB for the slots, the pieces taken away in earnest, brought back from the pack and mended with what the game had written in them. Three answers are needed:

1. **Does the game end in the same state** over the recorded session and the 42 level files? If its writes cannot be told apart and kept in some 130 KB, there is no 4 MB build.
2. **Does the pack fit** in blocks of 8 KB? Make it whole, not a sample.
3. **How long is the worst frame?** Pieces brought times the console's time for one. With 7 pieces of 10 ms in a frame it stutters, and a quicker compressor does not fit the cartridge. Bringing pieces before they are needed is the way out, if there is one.

If the first answer is no, stop there and keep steps 1 to 7.

## What this does not know

- The robot does not play like a person and does not finish levels. "Never touched" means never in these runs.
- The pool's figures come from a simulation over what was touched in each stretch of frames, not from pieces really brought. Changes of place are where they are worst.
- Half the room for scenery and objects was timed at five moments and its pictures were not compared. If a level needs more at once, something would be missing from the picture.
- All times are ares', which does not count what the graphics chip takes to paint nor its fight with the processor for memory. Nothing here has run on a console, with 4 MB or with 8.
- The estimates are more likely to shrink than to grow: it is easy to forget what the new way needs for itself.

## Looking for yourself

```sh
make                                                    # Linux: the switch uses its way of catching faults
R64_NATIVE=objects R64_CD=direct R64_HW=direct R64_NODRAW=1 R64_TOUCHED=14820,60 \
  build/pc/trace extracted/usa/SCUS_942.44 build/usa/quick.pack 999999 build/level1s.rec > touched.log
python3 -I tools/touched.py touched.log
```

With a step of 60 frames or more it also says which pieces are no longer as on the disc. `R64_READERS=<first>,<last>` names who reads a stretch of memory: that is how the few users of the original's code were found.
