# 14. In four megabytes?

**How it ended (29-12-2026): yes, in the emulator.** There is a build of the USA disc that plays on an emulated console of 4 MB, in the original's 512 dots, with nothing of the game cut: "The build for 4 MB", near the end. The rest of the chapter is told in the order it happened, and it begins with a "no". It is worth reading for why it was one: the sum was right, and what changed was the ways of doing things that it took for granted.

An N64 comes with 4 MB of memory. A small box sold apart, the Expansion Pak, makes them 8, and our ROM needs it. This chapter is a study: where the 8 MB go, how much of its own memory the game really uses, what could be given back, and whether all that adds up to a ROM for a console without the box. The first two steps have been taken, and the hardest has been tried on the PC ("The experiment that decides", below). All of it is about the USA disc on 25-12-2026; what was learnt two days later is in "Two pictures at full speed", "Smaller caches", "The sum at the end of 27-12-2026" and "The holes given back", near the end, and changes the sum.

**The short answer, on that day: no, not at the speed and with the picture we have today.** Every idea here together ends some 340 KB over. With pictures of 320 dots across instead of 512 it is still some 100 over. Only with two of those in memory instead of three does it fit, by about 40 KB, which is less than the error of the sum, and with two pictures the game slowed down by a quarter to a third (no longer: see below). But the steps are worth taking for the 8 MB build too: the first ones give more than one megabyte for better graphics.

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

(Both have been answered since, better than these estimates: "The experiment that decides", below.)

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
| Pages by pieces of 4 KB | 740 (1,344 less a pool of 512, 80 of what the game wrote and 12 of tables and block: m, on the PC), and 60 of the page being unpacked | much, on entering a place; now and then while playing | high on the console; on the PC it works |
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
| 8. Pages by pieces, 512 KB of them (planned with 384; the sum is the same within 10 KB, see below) | 860 (e) | **4,438** |

(The 128 KB of the first step are its 80 and 48 of the gap, which is counted in step 5.)

It is 342 KB too much. From there only the picture is left to pay with:

| And then | Needed | Of 4,096 | Speed |
|---|---|---|---|
| Two pictures of 512 by 216 | 4,222 | 126 over | two thirds to three quarters |
| Three pictures of 320 by 216 | 4,195 | 99 over | as now |
| Two pictures of 320 by 216 | 4,060 | 36 to spare | two thirds to three quarters |

**So: steps 1 to 7 are good work whatever happens**, some 1,540 KB that the 8 MB build can spend on a depth buffer (240) or on a sharper picture. **A 4 MB build does not fit at full speed, with what is known today.** It fits only on paper: with every step at its full value, two coarser pictures, a cure for the waiting they bring, and step 8 working on the console as it does on the PC. The player would lose sharpness from side to side and, without that cure, speed; and would wait longer on entering places. The level files that need all their slots at once, and `10`, which brings the most pieces, would be the first to stutter. No level is known to be impossible; none is known to fit.

Two levers were not tried because nothing measured says how far they go: the tiles (376 KB) and the ready triangles (233). If both could be halved, 300 KB more, three pictures of 320 dots would fit with some 200 to spare, at full speed. That, and not two pictures, looks like the road.

## The experiment that decides

Everything hangs on step 8: without it the best of those tables is some 800 KB over. So it was tried on the PC, without touching the console, before spending weeks on it.

**The answer: the idea works, but not with 384 KB. With 512 it does**, and since the game writes less than we feared, it saves the same as planned. So step 8 is possible and the verdict does not move: with today's picture everything together is still some 340 KB over.

**How it is done.** `R64_POOL=<KB>` in the trace program (`runtime/trace_pool.c`). The game believes that its 20 or 21 pages are there. In truth only as many pieces of 4 KB as we allow have their contents; all the others are filled with rubbish and closed with the host's memory protection. When the game touches a closed one the host stops it and calls us. We take away the piece longest without use, putting apart the words that are no longer as on the disc, and make the wanted one again: the disc's contents, and over them the words put apart the last time. A page that the game loads is not copied to memory at all: it comes in pieces, as they are touched. Pages of textures and sound do not count but for their first piece, because the console keeps what they hold in the cartridge already.

**1. Does the game end in the same state? Yes, always** (m). The recorded game: the same number for the whole machine every 1,000 frames and at the end, frame 17,000, also with the pictures drawn. And the 42 level files, 6,000 frames each with the robot, with pools of 384, 512 and 640 KB: 42 of 42 each time. That says nothing unless pieces really go and come, so: in the recorded game 4,353 were taken away and 3,190 brought, with 379,000 written words put back. And when we lose one word in a hundred of those on purpose, the state at the end is another; when we lose them all, the game does not even get to the end.

*What the game wrote* takes 77 KB at most in 384 KB of pool, 68 in 512, 61 in 640 (m, as lists of places and words, the most in any moment of any run). The budget was 130. Working out again the addresses inside the same page, instead of keeping them, would save 8 KB at most: not worth it.

**2. Does the pack fit? Not in the way we thought; in another, yes** (m, the whole disc). Room for the pack: 66.25 million bytes, the cartridge's limit less the program.

| How it is cut | LZMA | aPLib |
|---|---|---|
| Each page in blocks of 8 KB | 68.9 million: 2.6 too many | 76.9 |
| Each entry alone, as today, but the long ones cut every 8 KB | **60.2** | 67.1 |

The pages lose because the same entry sits in the pages of many levels, each time in another place. The pack of today keeps it once; blocks of pages keep it again and again. So the entries stay as the unit. It has a price: a piece of 4 KB touches 1.8 compressed bits on average, not one. The room left lets 92% of them have aPLib, the quick compressor. With the console's times for each compressor (chapter 8's, measured there; the product is an estimate), **a piece takes 5.8 ms on average**, one in ten more than 8.6, and the worst 45.

But that spends all the room, also what goes now to the pages that are kept uncompressed so that a level is left sooner (chapter 8).

**3. How many pieces a frame?** (m; robot, 42 level files, some 150,000 frames of play; the ms are (e), at 5.8 each. A frame lasts 17 ms, a picture usually two frames.)

| Pool | Pieces a frame, mean | One frame in a hundred brings at least | Frames with 3 or more (17 ms) | Worst frame |
|---|---|---|---|---|
| 384 KB | 0.18 | 3 (17 ms) | one in 90 | 121 (0.7 s) |
| 384 KB, without level file `1D` | 0.09 | 2 (12 ms) | one in 125 | 121 (0.7 s) |
| 512 KB | 0.04 | 1 (6 ms) | one in 310 | 82 (0.5 s) |
| 640 KB | 0.03 | 1 (6 ms) | one in 550 | 30 (0.2 s) |

*384 KB is not enough.* In stretches of level file `1D` the game touches more than 96 pieces in a single frame. Then each piece is thrown out just before it is needed again, and nearly all of them come in every frame: some 100, more than half a second each. No quicker compressor mends that. With 512 KB the same file brings 0.14 a frame.

*512 KB is playable but not smooth.* Half of the level files have a frame of 10 pieces or more somewhere (60 ms), and the worst of all, in `0F`, 82. Some of those halts are not new: when the game asks for a page in the middle of a level the console stops today too, 34 to 54 ms at best.

*On entering a place* the game asks for some 29 pages at once and touches 300 pieces of them, with 512 KB: 1.7 s in the middle level file and 3.6 in the worst (e). With 384 it is 2.2 and 4.8, because some come twice. Today's 29 pages take between 1.0 s, if all had aPLib, and 4.5, if all had LZMA. So about the same as now, not worse.

*A hidden cost.* To know which words the game wrote, a written piece has to be compared with the original when it goes away, and that means unpacking it again. With 512 KB it adds a third to the pieces while playing (0.058 a frame instead of 0.043), and more on entering.

*Bringing pieces ahead* was tried in the simplest way: with each piece its neighbour in the page. It does harm with a small pool, because what comes uninvited throws out what is in use: with 384 KB `1D` went from 4 pieces a frame to 58, and `1E`, which had no trouble, from 0.1 to 3.4. One more piece ahead in each frame changed little (tried on the recorded game only). A better guess might help; this one does not.

**What it means.** The step needs 512 KB of pool, 80 for what the game wrote and a dozen for tables and the block being unpacked: 740 KB saved of 1,344, against the 750 the plan had. It is not needed for the 8 MB build, and it is not enough for a 4 MB one: what is missing is the picture's memory, as before. If tiles and ready triangles could be halved (above), this step would be the next one, and it is no longer the great unknown.

## Two pictures at full speed

*27-12-2026.* The table above says that with two pictures instead of three everything takes a third to a half longer. That was for want of care, not of memory. The game asks for a picture to be shown only when it has done the sums of the next one, and by then the picture has been finished for some 30 ms. With three nobody notices; with two, those 30 ms are what makes it miss the screen's turn.

So now the picture is handed to the screen as soon as the last of its drawing lists has been sent (a picture has two), without waiting for the game to say so (`gpu_list_sent`, `list_sent` in `n64/main.c`). The build is `EXTRA=-DSCREEN_PICTURES=2`.

In 18 moments of the heaviest known, the mean of a second is within 10 ms of what it was with three, but for level file `1D`, 19 ms more (m). **225 KB back, at the same speed and with the same picture.** Three is still what is built unless asked, because ares does not count the graphics chip's time, and a chip that is late has less room with two: that has to be seen on a console. The big sizes of chapter 15 always use two.

On the way a mistake came out that three pictures had too: a game that clears its picture in two stretches made ours believe that the picture had shrunk, and black bars showed. In the worst moment found the average difference from the original's picture went from 4.49 steps of colour to 0.41.

## Smaller caches

*27-12-2026.* The tiles, the triangles ready to draw, the scenery and the objects each have a room of their own, whose size was chosen when there was memory to spare. Each can now be set (`EXTRA="-DBIG_TILES=80 -DSMALL_TILES=160 -DRUN_ROOM=640 -DSCENE_ROOM=2048 -DOBJECT_ROOM=0x40000"`), and `COUNT_ROOM` says how much of each is in use.

| Cut | KB back | Price |
|---|---|---|
| Tiles: 80 big and 160 small instead of 128 and 256; ready triangles: 640 a picture | 226 (m) | little |
| Half the room for the scenery's polygons and for objects | 414 (m) | up to 17% more work in the worst moments (m) |
| Two pictures instead of three | 225 (m) | none seen in ares |

That is 865 KB. In the 42 level files at most 142 small tiles and 73 big ones were in use at once. Halving the scenery has a trap: with fewer polygons kept, more have to be made just for one picture, and 2,059 were seen at once where there was room for 2,048. The ones too many would be missing from the picture. There is room for 2,304 in that build.

None of the first two cuts is on: their price in time has to come down first.

**And the sum?** It is less far away, and still far. A ROM for 4 MB is some 2,180 KB over today; these are 865 of them. The author has asked for it without losing anything in picture, speed or content, and says why it should be possible: the original did it with 3.5 MB. What is left has to come out of our own overhead and of the pages by pieces.

## The sum at the end of 27-12-2026, and a short cut that is not one

Inside level 1 the ROM leaves 1,913 KB free today (m), so it needs 6,279, and **2,183 have to go**. What is known to give them:

| What | KB |
|---|---|
| Two pictures, smaller tiles and triangles, half the room for scenery and objects ("Smaller caches") | 865 (m) |
| The game's pages by pieces of 4 KB, brought from the cartridge | 740 (m, on the PC) |
| Memory for other things where the original's code and the kernel's lie unused | 288 (e) |
| Messages out, smaller sound ring, one drawing buffer less | 184 (e) |
| Menus and start brought when needed | 60 (e) |
| Two pictures of 216 rows | 48 (e) |
| **All** | **2,185** |

For the first time the sum reaches, with the whole picture. But it reaches with 2 KB to spare, a quarter of it is estimated, and the smaller caches still cost up to 17% more work in the worst moments. On paper it fits; nothing more can be said.

**A simpler way to the holes** (done the next day: below)**.** Now that all the code is ours, everything reaches the game's memory through one name, `ram`. If that name were an address that the console translates, each piece of 4 KB could have memory behind it or not, and what the holes free would go to the heap, without moving our variables one by one. It is the same machinery that the pages by pieces need. What it has to mind: the second processor and the cartridge do not translate addresses (the map of land and sea cells, in `n64/draw.c`), and each translation that is missing costs time.

**The short cut that is not one.** With that, could the pages do without coming and going? A free place needs no memory, nor does a page of textures or sound but for its head, and a page may end before its 64 KB do. `R64_HELD=<file>` in the trace writes down for each frame how much that leaves. In the 42 level files, 6,000 frames each with the robot (m):

| Memory the places need | KB |
|---|---|
| Half of the frames | 1,104 or more |
| The most (level file `04`: all 21 places taken, by full pages) | 1,428 |
| Level files that need more than 768 at some moment | 37 of 42 |

No: the places are full of real pages nearly all the time, and pages of textures and sound hardly stay in them. (1,428 is more than 21 times 64 because pages do not start at a multiple of 4 KB, and touch one piece more each.) So pages by pieces, brought again from the cartridge, cannot be avoided. That needs the pack cut in blocks of 8 KB, measured above to fit.

## The holes given back

*28-12-2026.* The "simpler way to the holes" is written, and it is what the ROM of the third game does now. **304 KB more are free in level 1, with the same picture and at the same speed** (m: 1,864 KB free without it and 2,168 with it, the same source built both ways; the placement of the code moves these figures by 16 KB steps).

**What the game looks at.** The first 384 KB of its memory are the kernel's and the original program. Counted with `R64_TOUCHED` over the recorded game and the 42 level files, once they are running: 18 pieces of 4 KB out of 96. Most are only read: tables that lie among the code, and a few numbers of the kernel's. Only 8 were written in the recorded game (m).

**How it is done** (`n64/guest.c`, `n64/mem.S`; the switch is `R64_PIECES`, and `make -C n64 PIECES=` builds without it).

- `ram` is no longer a variable of 2 MB. It is a number, 40000000, one of the addresses that the processor looks up in its translation table before going to memory. All our code already said `ram + something`, so nothing in it had to change.
- From 384 KB on, the game's memory is always there, in one stretch, in 13 entries of the table with two pages of 64 KB each. They stay in it, so those addresses cost nothing.
- Below, nothing is there at first. An instruction that touches a missing piece stops with an exception. We find a place for the piece, fill it with what the executable in the cartridge has there (or zeros, outside it), write the entry, and the instruction is tried again. Whoever it belonged to does not notice.
- There are 20 places, 80 KB. When all are taken, the oldest piece that nobody has written goes: it can always be brought again. To know which were written, a piece is first given for reading only, and the first write stops too.
- 12 pairs of pieces are in use and the table has 18 entries left for them. So once a level runs, hardly any instruction stops: 155 pieces were brought in 5,000 frames, 152 of them before the first second was over.

Nobody made a list of holes, and none is needed: a piece that some corner of the game asks for that our runs never saw just comes, in about a millisecond.

**Two things to mind.**

- *The data cache.* It holds 8 KB and finds things by the lower 13 bits of the address, but a piece is 4 KB, 12 bits. A place seen by its real address and by the game's could be in two spots of the cache at once, with two different contents. So an even piece only goes to an even place.
- *Who does not translate.* The second processor reads the land's and the sea's maps straight from the game's memory. It has to be told where they really are: `guest_physical`. (They are in the part that is in one stretch.)

**Checked.** 82 pictures of the recorded game were compared between the two builds (m). 4 were not the same, all of the title screen, where something moves with the real time: the build without pieces, made twice, differs from itself in the same way. The heaviest moments do the same work as before: level file `27` at its worst, 739 ms of 1,000 in the mean second and 947 in the worst, against 742 and 952.

On the way, a trap in our own tools: the first comparison said "no difference" because `make` had not built anything again, and the same ROM had been compared with itself. The new option was missing from the list of those that force it (`build/n64/options`). What gave it away was the memory left, the same in both.

This is also the first half of the pages by pieces: the exception, the places and the entries are the same. What is missing for the level pages is keeping what the game wrote in them, and a pack that can be unpacked by blocks.

## The level pages by pieces

*29-12-2026.* The second half is written as well, for the USA disc: **all of the game's 2 MB live in a pool of 896 KB**, and nothing of the game was cut. It is not the ROM one gets by default: `make -C n64 POOL=896`, with a pack made with the option `cut`. With it 2,896 KB are free in level 1 of the 8 MB (m), against 2,168 without; for a console of 4 MB some 1,200 KB still have to come from elsewhere ("The sum at the end", above).

**How it is done** (`n64/pool.c`; its head says it too). The same exception as before now serves all the memory, with three kinds of pieces:

- *The program's*, as in "The holes given back".
- *The level pages'.* When the game asks for a page of 64 KB, nothing is unpacked: we only write down which page is in which place, and where in the pack each 4 KB begin. A piece is made when it is touched. When its place is wanted for another, it goes, and what the game had written in it is put apart.
- *The rest*: heap and stack. They stay.

The piece that goes is the one longest unused. The processor does not tell which those are, so at every picture we close the pages' pieces: the first touch of each stops for an instant (some 2,000 times a second in all; since 31-12-2026 a third of that, "Which piece goes"), opens it, and leaves the picture's number beside it.

**A pack that can be opened in the middle.** A compressed entry can only be unpacked from its start, and entries were up to 64 KB long. `cut` stores them in blocks of 8 KB, each compressed by itself. The three last blocks unpacked are kept, because the piece beside is often asked for next. `runtime/test_pieces.c` makes 125,340 parts of pages alone and compares them with the whole pages: 0 differ.

**What the game writes in its pages.** Much more than we thought: in the worst level file 25,000 words over all its pages. Stored as they are, with their place, that is 159 KB, more than what there was to win. But looking at them, 19 in 20 are what the pack had *plus a number that others had added too*: where the page landed, or which place a texture was given. So we keep differences, and remember the last five: most words take one byte, which says how far the word is from the last one and which of the five numbers to add. **35 KB for all the pages of the worst level**, all of them written at once.

To know what was written one has to unpack the piece again and compare. That is half of what a written piece costs, so when a picture ends with time to spare, one of the pieces that has rested is compared then. If it is wanted out later, it just goes.

**What it costs.** Milliseconds for 60 frames (1,000 is full speed), from the second second on (m):

| Moment | Mean | Worst second | Work, mean | Work without the pool |
|---|---|---|---|---|
| Level 1, recorded game | 1,003 | 1,037 | 697 | |
| `03:9000` | 1,020 | 1,147 | 694 | |
| `1D` | 1,034 | 1,213 | 798 | |
| `27s1:7140` (the heaviest) | 1,046 | 1,236 | 904 | 739 |
| `10` | 1,075 | 1,322 | 954 | 784 |

A second in which few pieces come costs almost what it did. What is dear is a piece: some 9 ms, and twice that if its block is one of those with the slower compressor. The heaviest second of `27s1` brings 30 and loses 266 ms on them. So the pool is not yet at full speed everywhere, and what decides is how many pieces come at the same moment, not how many there are. On the other hand loading a level is *faster* than before (1,492 ms against 1,908, and 1,141 against 1,603): what is not looked at is not unpacked.

**Checked.** The whole recorded game, 82 pictures against the normal ROM's: 3 differ, all of the title's animation, which goes with the real time.

**Three mistakes worth telling.**

- It seemed clever to send away first the pieces nobody had written, as they are cheaper to lose. It made everything slower: they were the ones in use. Longest unused, and nothing else.
- With one pack two moments stopped for lack of room for the words put apart, and with another they did not. The pool was blamed for a morning, and the unpacking after it. It was the measuring program: with a cartridge longer than 64 MB, the four bytes through which a ROM asks whether anybody hears its messages lie in the middle of what is being read. They fell in the compressed snapshot, everything after them came out wrong, and each word that did not match looked like something the game had written. The repair is in `tools/cachetrace/ares.patch`. The clue: the same code with the same level failed or not depending on *where in the cartridge* things were.
- The second processor reads the land's and the sea's maps and knows nothing of pieces. They are copied for it first (`surface_map` in `n64/draw.c`).

## The build for 4 MB

*29-12-2026.* **It starts, and it plays, on an emulated console with 4 MB.** The recorded game goes from power-on to its end, 17,000 frames, on ares without the Expansion Pak, with the same picture and at nearly the same speed. `make -C n64 FOUR=1`, with the pack of the section before. For the USA disc first; the other two came a day later ("The other two discs"). Not tried on a console.

With the level pages by pieces 5,296 KB were needed, 1,200 too many. This is where they came from (m):

| What | KB back |
|---|---|
| Two pictures instead of three ("Two pictures at full speed") | 240 |
| Room for the scenery and for the objects, half; scenery for one picture, 1,536 polygons and not 2,304, because with two pictures only two can be waiting | 462 |
| Tiles: one stretch of 560 small units, not 128 big places and 256 small ones | 161 |
| Ready triangles of the commands: 192 a picture. What does not fit takes the slower way (528 since 30-12-2026, below) | 78 |
| No room for a whole page: the few who read a page by sectors get them made from parts | 64 |
| The drawing commands' two buffers, 32 KB each | 64 |
| Pictures of 216 rows, what the game draws | 48 |
| The stack: some 6 KB are used at most, and 64 were kept: 16 | 48 |
| The sound lists' ring, 1,536 entries and not 2,560 | 32 |
| Room for words put apart, 40 KB | 8 |

Some 16 KB are left over. Little, but nothing asks for more once the game has started: who needs memory for a while borrows it from the pool.

**How the less obvious ones are done.**

- *The drawing commands' buffers.* The SDK gives them 64 KB each and has no option. The length is a number inside the second processor's programs: "load 10000, add it". Before they are started we look for those two instructions, one behind the other, and change the first to "load 8000" (four places in all); then the places of the two halves are written in that processor's memory, while it sleeps. If anything is not where it was, the program stops and says so. On a console, when the drawing chip is more than 32 KB of commands behind, the second processor will wait for it, where it used to wait at 64. ares cannot show what that costs.
- *Pictures of 216 rows.* Our drawing already knew that the game's picture may be lower than the screen, and centres it. So the picture is made of 216 and the video chip is told to show it where the middle 216 of the 240 were.
- *Tiles that take what they need.* This went through three stages. With 80 big places the company's animation at the start came out with other things' textures in it: it wants 92 in one picture. So five small places in a row could become a big one and go back. That mended the animation, but three level files ran at half their speed (below): they want up to 197 small ones and 97 big ones, and each tile that has to be made again reads its texels from the cartridge again. Then we counted by kinds. A tile of 32 by 32 in 256 colours is 1.5 KB and had a place of 2.5. Now there are no places: there is one stretch of units as big as the smallest tile (544 bytes), and each kind takes as many in a row as it needs, 1, 3, 4 or 5 (`find`, `n64/draw.c`). Small ones are given out from one end and the others from the other, or the small ones would end up scattered with no four in a row left between them. The busiest level needs 542 units at once; the company's animation, 388.
- *Objects that do not grow old so soon.* The models and poses in use live in a ring that is written round and round, and nothing older than half a turn is trusted, because the second processor may still have to read what is being written over. In half of 192 KB there was no room for the 100 KB that one level shows at once: every model was too old each time it was wanted, all of them were made again, and that made the others old. It ran at 1,400 ms a second, with nothing in the log to say why. Two pictures instead of three allow less in reserve for what is written anew in each (40 KB, not 64), and a picture on its way can take a quarter of the ring at most, so 9/16 of a turn is still safe. With the same memory: 1,010 ms.
- *The pool lends.* When the game leaves a level it writes a few textures itself: 64 blocks of 512 bytes, for three seconds. Asked of the general memory, the game stopped there. Now they live in pieces of the pool, which go back to it afterwards (`guest_lend`, `n64/pool.c`).

**Four mistakes that only some levels showed.**

- *A piece shared by two pages.* The places for pages do not begin at a multiple of 4 KB, so a page's first piece and its last are shared with its neighbours. When a page comes, those two are brought first, with what they had. In two of the level files, bringing the second sent the first away, and what had been written in it was put apart as "the old page, plus these differences". Then the new page took the place, and the differences were added to the wrong page. The level stopped with "there is no such instruction" in a script. Now the first cannot go while the second comes. `EXTRA=-DCHECK_POOL` (it wants 8 MB) found it: each piece that goes is also kept whole, and compared when it comes back.
- *A read of nothing.* The original sometimes reads through a pointer that is null, and gets something harmless. Here that is an exception, and we answer it, but only for code that lies in a certain stretch of the program. Functions that the placing lists do not name fell outside it. The lists now end with a line that takes all of them (`tools/cachetrace/layout.py`).
- *A picture that is never shown.* One level file stopped on its first pictures, with the second processor reading corners through all the memory. The orders for the objects of a picture have two places that take turns, since the picture before the last has been drawn by then. But when that level comes in, the game prepares three pictures in a row and shows only the last one. Nobody waits for a picture that is not shown, and the third wrote over the orders of the first while they were being read. Now, when one is dropped, we wait for what it had sent (`dropped`, `runtime/world.c`). The normal build has four places and never showed it.
- *Tiles thrown away too soon.* When there was no room, a tile went that had not been asked for in the last two pictures, any of them by chance. With room to spare that is good enough. Here many of them were wanted again a picture or two later: one level file made 180 tiles again every second, and with them the polygons that use them. Giving the tiles more room alone did not help, which pointed the wrong way for a while; counting *how old* each one was when it went showed it at once. Now those go first that have rested for eight pictures: about 60 a second, and 90 ms less in each.

**How it was checked.** `tools/cachetrace` has a console without the box too (`NOPAK=1`). In ares, 177 pictures of the recorded game were compared with the normal ROM's: 8 differ. Five are of the title's animation, which goes with the real time; looked at in one frame, the two builds give the same. The other three are one still picture of the start, where seven dots of nearly black are black.

**The 42 level files**, each from power-on on an emulated console of 4 MB, played at random up to frame 4,800 (m; seconds from frame 3,000 on, 1,000 ms is full speed):

| Mean | Level files |
|---|---|
| up to 1,010 ms | 25 |
| 1,011 to 1,032 | 6 |
| 1,050 to 1,094 | 10 |
| does not get there | 1, `3A` |

`3A` is a scene that hands on to a level; entered by itself it asks for level 0, which does not exist, and the original on the PC stops at the same moment. Of the ten slow ones, five (`18`, `1B`, `23`, `28`, `3C`) owe it to one second of 2.6 to 3.1 s, in which another level comes in and some 250 to 300 pieces are made at once. The others (`04`, `10`, `17`, `1D`, `2A`) are slower while playing, with 1.2 to 1.5 s in their worst second. 12 to 16 KB of memory were left, and no sound was lost.

How long a tile must rest is a compromise: with eight pictures (up to frame 4,600) `04` takes 1,080 ms and `17` 1,052; without the second half of the search `17` goes down to 1,014 and `04` up to 1,153. Neither was good at both.

**The page of options** wants 390 KB while it is open: a clean copy of the picture, and its letters. The copy borrows the scenery's polygons, because while the game is paused it draws no scenery, and they are made again afterwards. The letters live in 42 places in a row of the pool: whoever was there and can go, goes, and the rest move (`guest_lend_room`). The larger pictures say there that they need the Expansion Pak. Writing this showed a mistake that no recording could: with a person playing, the page looks in every frame at each place for level pages, to know if the title is there. With the memory by pieces, looking brings the piece. Now each page is looked at once, when it comes. And a test with the page opened in the middle of a level found another: choosing smooth edges closed the screen and made its two pictures again, of the same size. The second did not fit in the place it had just left, for a few bytes the SDK asks for around it, and the game stopped. Smoothing is three bits of the video chip, so now only those are written (`smoothing`, `n64/main.c`), and in the normal build the screen no longer goes black for it either.

**What is missing.** The heavy moments are slower than in the normal build (the table of the section before, plus what the smaller rooms cost). And a console.

## One ROM for both

*30-12-2026.* The author wanted a single ROM, for whoever has the Expansion Pak and whoever has not. There were two ways.

**One program that adapts** would read how much memory there is and size its rooms accordingly. But the two differ in more than sizes. With 8 MB the game's memory lies in one piece, and reading it is one instruction; with 4 it is spread over a pool, and every read may find that its piece is not there. A program that can do both does the second always, and the console with more memory pays for the one with less.

**Two programs in one cartridge** costs room, and little of it. Nearly all the ROM is the disc: textures, recordings and pages, the same for both. What each has of its own is its code, 0.6 MB packed, and the translated pieces of the level files, 0.25. So neither loses anything: each is the program it was.

Somebody has to choose. The SDK's boot code loads the first program it finds in the ROM and jumps to it. Now that first one is 2 KB long (`n64/choose.c`): it reads how much memory the boot code counted, finds the right program in the ROM's table of contents, brings it, unpacks it and jumps. It uses nothing of the SDK, because the program that comes expects to find the memory as the boot code leaves it, all zeros, and its notes untouched. That includes the place where the chooser itself was, and a program cannot wipe itself while it runs from there: its last steps are copied to the second processor's memory and run from it, as the boot code does with its own first ones.

The pack has to be the one in pieces of 8 KB that the pool needs. With 8 MB it makes no difference: five moments of the game take the same work, to a millisecond in a second. It is 64.0 MB long and not 64.8, to make room for the second program (63.9 on the other two discs, whose programs and level files are larger), and the ROM is between 66.3 and 66.9 million bytes.

`make -C n64 both` builds it, and `tools/verify.sh` starts it on both consoles. The USA one was seen in ares too, with the Expansion Pak and without. Not tried: a real console, and above all a flashcart whose menu loads ROMs its own way.

## The other two discs

*30-12-2026.* The European and the Japanese game are the USA one with other numbers, so the program for 4 MB should have been a matter of building it. It built, and stopped on both for lack of memory.

**Holes in the program.** Where each function sits is chosen so that those that run together do not throw one another out of the instruction cache (chapter 6). If a function grows past the place of the next, what follows moves on by a whole turn of the cache, 16 KB, and the hole stays empty. With 8 MB nobody notices. In the Japanese program there were three such holes, 48 KB, when all there is to spare is 30. And it was not only that disc: adding a counter to look at something opened three as well. Filling them by hand after each change would be forgotten one day, so now `make` does it: with `FOUR=1` the program is linked twice. The first time only says how long everything is; `layout.py refill` puts functions that hardly ever run in the holes, and the second link is the good one. From 62 KB of holes to 12, and it takes a few seconds. Each disc now has its own list of places, made from what it really runs (`code_eur.ld`, `code_jpn.ld`); before, both used the USA one. That is worth 2 to 7% with 8 MB too.

**European pictures are taller.** There the game draws 256 lines, all of them, so its two pictures take 80 KB more. The pool pays for it: 816 KB, not 880.

**An opening at 1,150 ms.** The Japanese title ran slower than full speed on 4 MB, and at 800 with 8. The game draws some things, letters and flat shapes above all, with commands of its own, not as objects. We keep their triangles ready for the drawing chip, 192 in each picture; the rest go one by one through a queue, which is slower. That title wants 496. One place in the USA's levels wants 527 and passages between scenes more than a thousand, but only for a moment. With room for 528 the title does its work in 885 ms, and is at full speed.

Those 32 KB had to come from somewhere. Half came from the ring of sound lists: since the envelopes are written as straight lines (chapter 6), the longest list of the 42 level files is 409 entries, so 1,024 are enough where there were 1,536. The other half is 16 KB less of pool.

**Six level files of each disc**, played at random from power-on, without the Expansion Pak (m; seconds from frame 3,000 to 4,500, or 4,000 in Europe; with the test's counters in, which take some time themselves):

| Level file | Japan, mean | worst | Europe, mean | worst |
|---|---|---|---|---|
| `03` | 1,013 | 1,233 | 1,209 | 1,282 |
| `04` | 1,148 | 4,007 | 1,243 | 1,621 |
| `10` | 1,037 | 1,303 | 1,234 | 1,442 |
| `1D` | 1,098 | 1,373 | 1,214 | 1,362 |
| `2A` | 1,045 | 1,420 | 1,242 | 1,802 |
| `27` | 1,000 | 1,051 | 1,200 | 1,273 |

Full speed is 1,000 ms in Japan and 1,200 in Europe, where televisions show 50 pictures a second. That fifth more of time makes Europe the best of the three with 4 MB. The seconds of 1.6 to 4 are another level coming in. About 30 KB are left on each disc.

**What it is not.** All of the game's memory now goes through the processor's address table, which has 32 entries, and we feared that fetching them was what makes the levels slower than with 8 MB. Counted (`EXTRA=-DCOUNT_REFILLS`): at most 7,300 a second in the three heaviest, some 10 ms. What is left is what the smaller rooms make us do twice, and the pieces brought from the cartridge, 6 to 18 ms each.

## Shorter loads

*30-12-2026.* With 4 MB, entering a level or going from one to another took from 2.5 to more than 5 seconds. A profile said "bringing pieces", which was no news. So we wrote down every piece that came, in which frame, and what it cost (`EXTRA=-DLOG_PIECES`), and three things came out that no total had shown.

**The same piece, 180 times in one picture.** The piece that goes is the one longest unused, and that is measured in pictures. But a level comes in within one very long picture, and there every piece is equally old. In a tie the first one on the list went. It was always the same place, and what had been there was often wanted next: two pieces threw each other out hundreds of times, half a second at a time. Now a tie is settled by turns, as the hand of a clock goes round, and when a picture has brought as many pieces as a quarter of the pool, all are closed in the middle of it, so that it can be seen again who is in use. The worst load of the USA disc went from 5.3 s to 2.7.

**Seventy pieces cost as much as the other six hundred.** The pack keeps most entries in one of two ways: LZMA, smaller, some 20 ms for a block of 8 KB, or aPLib, some 4. Which gets the faster one was decided by how much time it saves for each byte it adds, as if all were wanted equally often. They are not: some 60 blocks come in every level, two or three times. `tools/seen.py` counts the log of the levels played by the robot and writes how many times each entry was wanted (`tools/seen.txt`, by the entry's sum, because the three discs share half of them or more), and `pack.py ... seen=tools/seen.txt` weighs the saving by it. Not by much: the robot does not get to the end of the levels, and a player does. What only one level wants once should not go slow because the robot never saw it. The pack is as long as before.

**The other discs had troubles of their own.**

- *A level's own code, interpreted.* In a few levels of the Japanese and the European disc, whole seconds took four and a half with hardly any piece coming. The profile showed the interpreter, which should have nothing to do. The code of the level files is kept in the cartridge and shares 104 KB of memory; which pieces must not share a place is worked out from a list of what runs in each level, counted on the USA disc and carried over to the others by comparing their code. The largest piece, the one that runs in every level, is not in a level file but in a file of its own, and was left out of the comparison. So it was given a place shared with others, and when both were wanted, one of them was interpreted. It is one line in `tools/handfor.py`. It happened with 8 MB too. There those two discs now have 192 KB for this, because more of their pieces are translated and not by hand, and those are longer. (Since 31-12-2026 all is by hand there too, the pieces are as short as the USA ones, and 104 KB are enough on the three.)
- *The gestures of four other languages.* The European pack with one language had 12 MB more to compress than the USA one, so nearly all of it was left with LZMA. Most of that was in one file, the scenes in which the characters speak. The voices of the other languages were already replaced by silence (chapter 8), but each language also has its own movement of faces and hands, 62 sets for each of the five. The scripts only ask for those of the language that is kept. The others are now copies of it, which the pack stores once: 7 MB less, and from 37 MB with LZMA to 23. Whether faces still go with voices could be seen without waiting for a player (31-12-2026): `R64_POKE` goes straight into the level file of those scenes, and the PC plays it from the disc, with the language set to Spanish as its menu would, and from the pack. All 1,444 pictures are the same, and so is the sound, to a few units in 65,536. With the disc in English 549 pictures differ, so it is the faces that are being compared. That is one scene, not the 62.

**The result** on 4 MB, from power-on and played at random (m). "Entering" is the slowest 60 frames on the way into the level; "after", the slowest from frame 3,000 to 4,500, which in `04`, `1B`, `18` and `23` is a change of level. "Before" has the first of these repairs already, the turns, but not the rest. In milliseconds; full speed is 1,000, and in Europe 1,200:

| | USA, entering | after | Japan, entering | after | Europe, entering | after |
|---|---|---|---|---|---|---|
| `03` | 2,209 → 1,673 | 1,032 → 1,036 | 2,935 → 2,290 | 1,235 → 1,168 | 4,186 → 2,001 | 1,331 → 1,235 |
| `04` | 2,424 → 1,754 | 1,420 → 1,322 | 3,023 → 2,023 | 4,246 → 2,039 | 3,793 → 1,943 | 4,534 → 2,122 |
| `10` | 2,818 → 1,880 | 1,151 → 1,120 | 3,836 → 2,482 | 1,313 → 1,247 | 4,637 → 2,214 | 1,497 → 1,282 |
| `1D` | 2,975 → 2,107 | 1,130 → 1,084 | 3,698 → 2,634 | 1,361 → 1,263 | 6,575 → 2,889 | 1,482 → 1,242 |
| `1B` | 2,571 → 1,797 | 2,861 → 1,850 | 3,217 → 2,328 | 3,774 → 1,957 | 4,811 → 2,156 | 4,238 → 2,104 |
| `18` | 2,858 → 2,023 | 3,024 → 1,914 | 3,456 → 2,526 | 3,778 → 2,022 | 4,651 → 2,306 | 4,452 → 2,103 |
| `23` | 2,691 → 1,938 | 3,216 → 1,904 | 3,449 → 2,514 | 4,495 → 2,089 | 5,779 → 2,524 | 5,183 → 2,127 |

**What is read when a level is entered** (31-12-2026). The Japanese disc was still the slowest. A list of its pages and how each is packed said why: nearly half of what `1B` unpacks to begin was left with LZMA. The counts in `tools/seen.txt` came from the USA disc, and what only the Japanese one has counted for nothing. Now all three are counted, and without the console: the PC's model of the pool (`R64_POOL`) says which pieces of 4 KB are asked for, 40 levels of a disc in two or three minutes. Added to that is the list of whole pages that a console with 8 MB brings, for the ROM is one for both. What comes together with much else counts ten times: when a level is entered everything stands still, for every player.

Four things went wrong on the way, and all of them looked like progress in one number:

- *The same screens, forty times.* Every run begins with the title. Counted each time, those pages took the room from the levels. So there is a limit to what a page can count.
- *Good for 8 MB, bad for 4.* The first pack, made from whole pages, took 0.8 s off the worst load with 8 MB and added 0.4 to 1 s to entering a level with 4. A console with 4 MB asks for a few pieces of a page, not all of it, and the room had gone to the rest. Now two sums, one for each console, are looked at for every trial.
- *Three discs added up.* What they share was counted three times and pushed out what is of one alone. A player has one disc: the larger of the three counts is taken, not their sum.
- *The way in, at the price of play.* With a level's way in counted ten times and a piece asked for in play only once, the Japanese `2A` got halts of 160 ms in play where they had been of 70. A slow way in is mostly black; a halt in play is seen. So a piece that comes alone counts twelve now. By the PC's sums, the halts in play are shorter than before any of this on the three discs, and the ways in lose 1 to 4% of what they had gained.

There was also some room nobody was using: the ROMs were 600 KB under the limit, and the packs are that much longer now. The worst 60 frames with 4 MB, in milliseconds, before and after (on the USA disc "before" is the table above):

| | USA, entering | after | Japan, entering | after | Europe, entering | after |
|---|---|---|---|---|---|---|
| `04` | 1,754 → 1,638 | 1,322 → 1,199 | 2,023 → 2,042 | 2,063 → 1,888 | 1,983 → 1,827 | 2,063 → 1,789 |
| `10` | 1,880 → 1,739 | 1,120 → 1,120 | 2,458 → 2,349 | 1,252 → 1,301 | 2,183 → 2,033 | 1,290 → 1,290 |
| `1D` | 2,107 → 1,889 | 1,084 → 1,070 | 2,583 → 2,417 | 1,254 → 1,298 | 2,859 → 2,538 | 1,262 → 1,265 |
| `1B` | 1,797 → 1,626 | 1,850 → 1,618 | 2,290 → 1,909 | 1,907 → 1,811 | 2,149 → 1,948 | 2,044 → 1,766 |
| `18` | | | 2,542 → 2,391 | 2,006 → 1,856 | 2,384 → 2,083 | 2,083 → 1,823 |
| `23` | | | 2,440 → 2,146 | 2,092 → 1,906 | 2,524 → 2,203 | 2,090 → 1,820 |

The table was made before the fourth repair. After it, on the Japanese disc: `10` 2,348 and 1,268, `1D` 2,433 and 1,240, `1B` 1,997 and 1,812, `04` 2,042 and 1,918. The worst second of `2A` in play is 1,336 ms; it was 1,278 before all this and 1,464 before the repair. What it does with 8 MB is in [chapter 8](08-fitting-the-cartridge.md#the-next-pages-ahead-of-time).

**The draw order lists take half the room** (31-12-2026, later that day). What they repeat is no longer in the cartridge, and nearly all the rest now unpacks the quick way: [chapter 8](08-fitting-the-cartridge.md#the-lists-that-say-everything-twice) tells how. The worst 60 frames with 4 MB, from power-on, against the last figures above:

| | Entering | After |
|---|---|---|
| Japan, `1B` | 1,997 → 1,638 | 1,812 → 1,583 |
| Japan, `1D` | 2,433 → 1,982 | 1,240 → 1,251 |
| Japan, `04` | 2,042 → 1,521 | 1,918 → 1,655 |
| USA, `1B` | 1,626 → 1,516 | 1,618 → 1,591 |

The 4 KB of code that read them pushed the USA program over a step of 16: it leaves 13 KB in `1B` where it left 24. A pack made this way has no entry with the settings of LZMA that ask for most memory, and that gave 5 back; the rest came from the next part.

### Holes between the variables

*31-12-2026.* Making the placement of the code again did not bring those 11 KB back: they were not in the code. Listing every variable with its address and its length, and printing where one does not begin where the last one ended, showed 25 KB of nothing in the USA program, and one culprit. `level_room`, where the level files' code is brought, starts at a multiple of 16 KB (a whole turn of the instruction cache, so that each piece falls where it was meant to). It was one variable more among the others, and the linker starts a *section* where its most demanding variable asks: so all of them began at a multiple of 16 KB, with 12 KB empty before, and there were 8 more just before `level_room` itself.

Now it is in a section of its own, after the rest (`n64/Makefile`). The hole that is left before it is another with every build, 0 to 16 KB, and it is used too: `lasting` (`n64/levels.c`) gives it to lists that are made once and never given back, two of the scenery's, if they fit.

In `1B` the USA disc leaves 32 KB now, where it left 13 (m).

| Where the program ends, 4 MB | Before | Now | And lists in the hole |
|---|---|---|---|
| USA | 80162C30 | 8015E000 (19 KB) | none fits, it is under 1 KB |
| Europe | 8015EC30 | 8015E000 (3 KB) | two, 11 KB |
| Japan | 80166C30 | 80166000 (3 KB) | two, 11 KB |

It also puts something right that nobody had noticed. The variables everybody uses are meant to follow the small ones without sharing a line of the data cache with them (chapter 6, "Where the data sits matters"); the jump of 12 KB had taken them to the same lines as the first of the small ones.

**A second hole, and one piece too long** (2-1-2027). Three changes that passed their own tests stopped the USA program for 4 MB at the first level once they were together: "no memory". They were 3 KB of program more and 12 of sound kept, and 10 were to be left. Two things were behind it (m):

- *The program had grown by 3 KB and taken 10.* `level_room` had jumped to the next multiple of 16 KB, and there was a second hole nobody had counted, before the small variables, which start at a multiple of 8 KB: 7.5 KB. Now `lasting` gives both, the one with more room first, and two more lists that are never given back live there (the sheets' names and the heads of the triangles' runs).
- *There were 31 KB free, and the 23 that were asked for did not fit.* The unpacker's table is one piece, and it was asked for when the first compressed entry came, with the heap already in bits. Now it is asked for when the pack is opened (`pack_open`).

Level `1D` from power-on goes again, with 8 KB left at the least. What it teaches: the free memory that the program prints is a sum, and says nothing of the longest piece; and the memory of each change cannot be added up by hand, because the holes jump. So the runs from power-on are made again whenever branches are joined, and not only on each.

Of what is left, about half is not the pool: with 8 MB a level takes more than a second to come in too. Twelve level files of each disc were timed. The slowest while playing are still `1D` and `04`: means of 1,022 and 1,038 ms on the USA disc.

## What was left over

*31-12-2026.* With the holes filled, the USA program for 4 MB leaves 78 KB, and the other two discs some 30. That is memory paid for and not used, while two level files, `04` and `1D`, still had seconds over the 1,000 ms. The first idea was to give it to the pool, which is what everything waits for. It hardly helps: with 40 KB more of pool the worst second of `04` goes from 1,277 to 1,250. What a level wants in a moment is either well under the pool or well over it.

A profile of those seconds showed two other things that the program for 8 MB does once and this one does again and again:

- **Textures looked for in vain.** The drawing chip wants textures in an order of its own, and we keep the ones already turned round, each in one to several places of memory. When none is free, one that nobody has wanted for some pictures goes; if there is none, one that this picture does not want. Each of those searches goes through the whole list, and in the worst seconds most of them ended in "none": in one that made 178 textures, looking for a place took 54 ms. Now "none" is remembered until the next picture, and there are more places: 608 in the USA program and 592 in the others, where there were 560.
- **Scenery worked out again.** The scenery's pieces are kept as they were worked out, if they are looked at from nearly the same place. In the USA program 2,432 of them fit now, and not 2,048.

| Second, 4 MB, USA | Before | After |
|---|---|---|
| `04`, frame 3,360 | 1,277 | 1,166 |
| `04`, frame 3,000 | 1,103 | 1,070 |
| `1D`, frame 3,000 | 1,053 | 1,020 |
| `1D`, frame 3,420 | 1,020 | 1,003 |

One of the two alone gives less than half of that: the searches remembered, 1,259 in the first line; 640 places, 1,170 there but nothing in `1D`; scenery alone, nothing in `04`. In the other ten level files that were timed before and after, nothing changes by more than the noise: they were waiting for the cartridge, not for this.

Two traps. **"Memory left" is printed too early:** 44 KB more are taken after it, when the first level comes in. Two sizes that fitted on paper stopped with "no memory for the scenery's lists". And a list is not only its entries: `SCENE_MAX`, how many pieces of scenery one picture may have, had room for 2,048; the most seen is 949, so here it is 1,408. That paid for part of the rest. 20 to 24 KB are left on the USA disc, in every level file.

**All of them.** The 41 level files that can be entered on the USA disc were played at random for 9,000 frames each, from power-on, without the Expansion Pak. None stopped. From frame 3,000 on:

- 24 have a mean under 1,010 ms, and only 6 are over 1,022: `10`, `1A`, `1D`, `07`, `23` and `24`, the worst 1,035. That includes the changes of level, of 1.7 to 1.9 seconds, which most of the slower ones have.
- Of 101 stretches of 60 frames in each, the heaviest, `1D`, has 23 over 1,030 ms and 5 over 1,100. `10` has 21, `04` 17, `11` 16, and no other more than 14.

The other two discs, the same day, 4,500 frames each: the 41 of both run to the end, none stopped. Means from frame 3,000 on:

- **Europe** (full speed: 1,200): 35 under 1,210 and the worst, `2A`, at 1,236 (1,199 since that afternoon: chapter 6, "A list for each disc"); 37 to 40 KB left.
- **Japan**, before its shorter loads: 27 under 1,010, the worst, `1D`, at 1,079; 21 to 25 KB left. After them only the seven of the table in "Shorter loads" were timed again: `1D` 1,084, the rest up to 1,044.

## Which piece goes

*31-12-2026.* The slowest seconds while playing were looked at again, on the USA disc: what is a second over the 1,000 ms made of, in the build for 4 MB? A profile of each, beside the same second with 8 MB (m). For the worst, `04` at frame 3,420, it says something we did not expect: **most of it is not the 4 MB.** With 8 MB that second takes 990 ms. The other 170 are:

- some 90, pieces coming: 20 of them, some from blocks with the slow compressor (some 20 ms each)
- some 50, textures turned round again, because fewer are kept
- some 40, scenery worked out again, for the same reason

In `1D` it is even clearer: seconds of 900 ms of work in which not one piece comes.

**Asking who is in use cost more than bringing.** To know which piece is the oldest, all were closed at every frame, and the first touch of each stopped the processor to open it: in `1D` 3,000 times a second, from 13 to 25 ms, also in the seconds in which nothing came and nobody had to go. Now they are closed every eight frames, or at the next one if four pieces have come. That is just as good for choosing: who has not been touched since they were closed is still older than who has. The stops go down to a third or a quarter. The program's own pieces are closed too now. They never were, so they went in the order in which they had come, in use or not.

**What is dear stays longer.** Between two pieces that have rested about as long, the one that goes is the one that costs less to make again: the age is divided by its cost, plus 3 ms. Except among those in use since they were last closed. There it goes by turns as before, or the cheapest would come and go many times within one long picture.

**Most of what comes is not compressed at all.** We had not looked: of the bytes of pieces that come while playing, about two thirds are stored as they are. They were copied by way of a small buffer, over a piece filled with zeros before, and each word was turned round by a call to a function. Now they go straight to their place.

From power-on to frame 4,500, without the Expansion Pak, seconds from frame 3,000 on (m):

| | `04`, before | after | `1D`, before | after |
|---|---|---|---|---|
| Work, mean | 773 | 754 | 835 | 810 |
| 60 frames, mean | 1,028 | 1,022 | 1,019 | 1,016 |
| 60 frames, worst | 1,198 | 1,183 | 1,078 | 1,049 |
| Entering the level | 1,638 | 1,586 | 1,889 | 1,805 |
| Pieces opened in a second | 1,622 | 472 | 2,766 | 754 |

Every one of those 50 seconds has less work than before, from 10 to 35 ms. It is a modest gain, and the worst of `04` is still well over. The two builds count the same polygons, triangles and pixels in every second. The build with 8 MB is the same code as before, to the letter.

And from snapshots, frame 6,000 on (the first second left out, for it is the snapshot being put in place), work in six seconds and the worst 60 frames (m):

| | Work, mean, before | after | Worst 60 frames, before | after |
|---|---|---|---|---|
| `1D` | 885 | 847 | 1,137 | 1,103 |
| `10` | 903 | 877 | 1,101 | 1,083 |
| `03` | 747 | 717 | 1,016 | 1,010 |
| Level 1, recorded game | 749 | 718 | 1,039 | 1,036 |

One of those 24 seconds has more work than before (`10`, frame 6,240, 23 ms): it brings two pieces more. The European and the Japanese disc use the same code and were not timed.

**How ways of choosing were tried: on the PC.** A build and a run take a quarter of an hour, so few ideas get tried. `R64_POOL_OPENS` writes down each piece that the game touches in each frame, whatever the pool did, and `tools/poolsim.py` plays that list again with other rules, in seconds. With 125 places for the level pages it brings about as many pieces as the console does in the same seconds. What it said of the ideas that were left:

- *Bringing the pieces beside the last one, in the time left over.* Dropped. A third to a half of those brought go again without having been used, and they push out others. The time lost on pieces in 10,000 frames goes from 21.6 to 20.6 ms a second in `04` and gets worse in `1D` (33.4 to 34.8) and `10` (18.5 to 19.0).
- *Keeping five unpacked blocks and not three.* 2 to 3% less time on pieces, for 16 KB of the 24 that are left. Not worth it.
- *Closing the pieces seldom, no matter what comes.* As good as every frame, nearly; with the rule of the four pieces, the same.
- *What a written piece costs twice, counted twice.* No difference on the PC. On the console, from a snapshot, it was worse: there everything starts as written, and what nobody wanted stayed.

What is left for those seconds is work that the 8 MB build has too. Of what belongs to the 4 MB, the largest single thing is the slow compressor: one block with LZMA is worth five of the others.

## One place for each polygon, not two

*31-12-2026.* The Japanese disc was the slowest with 4 MB, `1D` above all: seconds of 1,200 ms. One of them (frame 4,440) was profiled from power-on with 4 and with 8 MB, both at once (m). What the 4 MB add to the processor's work there, in ms: some 105 working out scenery and textures of its polygons again, some 70 bringing pieces, some 30 turning textures round. So the largest part was the scenery's own store, and before making it bigger we looked at what is in it.

A polygon is kept as a record that the second processor can draw as it is (chapter 9). Many textures of the scenery exist in four sizes, for near and far. Such a polygon had a record for each size it was seen in, and *one more, its own, that was never drawn*: it only kept the corners, to work out how far the polygon is. Two places, then, for most of what is seen. Now its own record is dressed for the first size that is wanted, and drawn. The corners are in it as before. Only when the polygon comes nearer and wants another size does it take a second place, and a few pictures later, when nobody can still be reading its own, that one is dressed again for whatever size is wanted then.

| `1D` from power-on, 4 MB, frames 2,760 to 5,000 (m) | Work, mean, before | after | 60 frames, mean, before | after | worst, before | after |
|---|---|---|---|---|---|---|
| USA | 833 | 785 | 1,015 | 1,011 | 1,062 | 1,052 |
| Europe (full speed: 1,200) | 913 | 829 | 1,202 | 1,200 | 1,328 | 1,310 |
| Japan | 921 | 830 | 1,058 | 1,037 | 1,211 | 1,183 |

It takes no memory. Making the store bigger instead (2,304 places and not 2,048, for 27 KB) had given 25 ms where this gives 91. And on top of this, what is left free now is worth little: 20 KB more of textures, or 22 shared between both stores, 6 to 9 ms in Japan and nothing in the USA. So the sizes stay, and the margin too. With 8 MB, where everything fits, it is a little less work or the same: 774 to 767 in `10`, 717 to 699 in `1D`, 653 to 647 in level 1, and 670 to 683 in `27`.

**Checked** with nine pictures out of ares, before and after: seven are the same to the last pixel, one differs in a single point by one step of colour, and the last, taken with a store made four times smaller on purpose, in 45. There the new one is the better: 10 pixels away from the picture with room for everything, where the old one was 55 away.

## The slowness that we brought ourselves

*31-12-2026.* With 4 MB, even quiet seconds with 200 ms to spare took 1,019 or 1,020 ms, never 1,003 as with 8 MB, and the sound ran dry every second or two: 40 ms of silence each time. So regular a thing is not the game's.

With three pictures in memory, one that is late is made up for: the next ones are already waiting. With two it is not: the next can only be begun when the screen lets go of the last, so each time the game misses a turn of the screen, it is a sixtieth of a second behind for good. The sound that is kept goes down by as much each time, until there is none.

What came late once a second? The first suspect was our report of the speed, 1 KB of text every 60 frames. Measured: 1.2 ms, and writing it every 600 changed nothing. The second was it: while a *recording* plays, every 30 pictures the program stopped, waited for the picture to be finished and read all of it, for a sum that tells two builds apart. Some 20 ms. With 8 MB it went unnoticed; with 4 it cost a turn of the screen each time. In a person's game it never happens.

Now that sum has to be asked for (`EXTRA=-DSUMS=1`). `1D` from power-on, 4 MB, frames 2,760 to 5,000 (m):

| | 60 frames, mean, before | after | Times the sound ran dry since power-on, by frame 4,140 |
|---|---|---|---|
| USA | 1,011 | 1,003 | 13, 9 of them while the level is brought |
| Japan | 1,037 | 1,025 | 32, where there were 52 |

So every time in this chapter that was measured over a recording with 4 MB is up to some 17 ms a second too long, those of the tables above among them. The work is not: that is counted apart. What is left in Japan are seconds that are really too long, and after them the sound that was lost does not come back either.

## Two models for one chair

*1-1-2027.* What was left in Japan's `1D` were seconds that were really too long, with no piece brought and no texture made. Their profile had a function near the top that should hardly run: `walk`, which goes through a model's list and makes its triangles, 55 ms of a second. And 40 with 8 MB. A model is walked once and kept. The counter said 20 to 40 models walked in each of those seconds, where the USA disc had 5 to 10.

So each walk wrote down why: 189 times in the run, the same two models, in turns. A kept model is looked for by its address, which gives it one of 128 pairs of places. Three models of that level fell in the same pair. Whenever two of them were in sight with the third, each put out another, in every picture, for good, while nearly all of the table was empty. It is a matter of luck with addresses, and each disc has its own; no level of any disc is safe from it, nor is the build with 8 MB.

Now, when both places hold something that is being shown, the two beside them are looked at as well. The poses were kept in the same way and have it too. It costs nothing when the first look finds it, which is nearly always.

| Japan, `1D` from power-on, 4 MB, frames 2,760 to 5,000 (m) | Before | After |
|---|---|---|
| 60 frames, mean | 1,025 | 1,005 |
| Seconds over 1,050, of 38 | 12 | 2 |
| Work, mean | 823 | 794 |
| Times the sound ran dry in them | 20 | 4 |

On the USA disc, which was lucky there, nothing changes: 1,003 and 1,004. One of the two slow seconds left, the worst (1,180), brings 18 pieces at once.

## An enemy out of the fog

*1-1-2027.* All of Japan's level files were then timed with 4 MB, from power-on to frame 4,500. Of 40, 34 keep a mean of 1,007 ms or less over the last half minute, and what the others have is one second of 1,450 to 1,550: the level file being loaded again, with the screen black. What is left is the first seconds of a level, and `04` has the worst: five in a row between 1,120 and 1,370.

The first of them was too long with 8 MB as well, so memory was not the reason. Its profile was a third commands, the slow way, where a level should have next to none. An enemy of 240 triangles appears there out of nothing, in a fog of a kind that had been left as commands because nobody had seen more than 12 triangles in it. Now it goes as the other objects do (chapter 9, "What still goes by commands").

That second went from 1,304 ms to 1,003, and the next ones got *slower*: 1,120 to 1,254, 1,139 to 1,212. The shadow of an object is made with the list kept of its model, looked for by the model's address. But once the enemy is all there it stops being a thing in the fog, and then the same model has two lists: the one of before, that nobody brings up to date any more, and the good one. The shadow took the first that it found, saw that it was old, and went the slow way, all its triangles one by one. Now it takes the one seen last.

| Level file `04` (ms) | Before | After |
|---|---|---|
| Japan, 4 MB, from frame 2,220: six seconds | 1,344, 1,276, 1,120, 1,371, 1,137, 1,019 | 1,017, 1,256, 1,075, 1,286, 1,083, 1,002 |
| Times the sound ran dry, to frame 4,500 | 31 | 21 |
| USA, 8 MB: work of the worst second | 838 | 511 |

The two that are still long make 270 and 300 textures each: the camera flies through the level. Two ways of making them cheaper were written and timed, and **neither stayed**. Looking for a free place in one byte for each place, and not in the textures' own notes: 49 ms down to 39. Letting the next blocks of a texture come from the cartridge while the palette and the rows before them are made: the waits went from 96 ms to 69, but the processor then waited for the first block somewhere else, and of a second of 1,250 it all took away 5 to 7.

## The lists of the page to come

*1-1-2027.* All the level files of the three discs had now been timed with 4 MB, from power-on to frame 4,500. Nearly all keep full speed over the last half minute, and the few others have in it a second of loading, under a black screen. What is left while playing are single pictures that take 80 or 100 ms: four or five turns of the screen at once, and a hole in the sound. They come when the hero walks into another part of the level. The game asks for the page of that part in the very picture that first uses it, and with 4 MB its pieces are made as they are touched: five to seven blocks of draw-order lists in one picture, 8 to 12 ms each.

**Quicker lists.** `unlist` (chapter 8) took most of its time in two things. Most of a list is the same as at the point before, and that was copied name by name: now four at a time. And each new name was three calls to functions, with a fourth to move a few bytes: now one. The worst picture of USA's `11` went from 96 ms to 81. This is for both memories. Checked by adding up every list of the three packs, 8,332 blocks, made the old way and the new: the same.

**Ahead of time.** The pages of a level come in the order that they have on the disc: after one, the next. So what each picture has left over, which most have, goes into the lists of the next two pages. A list takes longer than what is left in one picture, so it can stop half way and go on in the next; if something else of the cartridge is wanted in the meantime, it is finished first, because both use the same tables.

Ten blocks are kept, in pieces of the pool that are free, or that nobody has wanted in two seconds and need no writing back. First it was fourteen blocks, four pages ahead, and pieces left alone for one second. That helped most levels and made `1D` worse, the one with the least to spare: what was lent to the lists was missed elsewhere. When the pool needs its pieces for something large, or the level changes, all are given back.

With 4 MB, from power-on to frame 4,500; the seconds (60 frames) from 2,760 on, before both changes and after (m):

| | Mean | Seconds over 1,030 | The worst | Times the sound ran dry since power-on |
|---|---|---|---|---|
| USA `0F` | 1,008 → 1,004 | 3 → 0 | 1,086 → under 1,030 | 6 → 3 |
| USA `2A` | 1,005 → 1,003 | 2 → 1 | 1,103 → 1,037 | 4 → 3 |
| USA `11` | 1,008 → 1,008 | 4 → 3 | 1,170 → 1,221 | 6 → 3 |
| USA `1D` | 1,005 → 1,005 | 2 → 2 | 1,061 → 1,061 | 14 → 14 |
| Japan `1D` | 1,006 → 1,008 | 1 → 2 | 1,158 → 1,189 | 15 → 16 |

So it is worth having where the hero walks from page to page, and worth nothing where he does not: in Japan's `1D` four lists were made and none was used. The price shows in the worst second of `11`, where 62 pieces are brought and not 53. The guess was that the lists were sitting on places that were needed just then, so they were made to give them up whenever the pool was about to send away a piece used in the last half second. It changed nothing there (1,237), nor in the other four, and it was taken out. Why those nine pieces more, the next section tells.

`EXTRA=-DCHECK_LISTS` makes each list again when it is used and stops if it is another: none was. The report of each second says how many were made ahead and how many parts were taken from them.

## Pieces brought to be thrown away

*1-1-2027.* The worst second of USA's `11`, the one that ends at frame 4,500, was looked at piece by piece: which comes, who touches it, when it went last and what it pushes out, and how long each picture takes.

**What happens in it.** The hero dies, or so it looks from the numbers: the picture closes to black, he is put back at a place where he was before, and the picture opens again. All the work of that change falls in three pictures, all three black (the PC's are 0% lit there): 105, 53 and 169 ms, where there is room for 33. With two pictures in memory what is late is not made up for ("The slowness that we brought ourselves"), so the second is as much longer. The rest of it runs at full speed and even waits: 222 ms of it for the sound's output. Nothing of this is seen; it is heard, or it is only a wait.

**Who brought the pieces.** To put the hero back the game asks for a level page that had left. It is given the place of another that is wanted too, that one the place of a third, and the third that of a fourth: three pages go in those pictures. When a page goes, the game walks over its items once more: from each it reads its name, to write in the level's index that it is not in memory now, and its kind, for one kind has something to do before it leaves. Each item is in another place of the page, so that farewell touches nearly all of its pieces. In the original they are in memory. Here most had gone long before, so **17 of the second's pieces were made only to be read once and thrown away with their page a moment later**: 75 of the 170 ms that its pieces took. And each of them took the place of another that was wanted right after.

That explains the nine pieces of the section before too. With twenty places lent to the lists, the pool has fewer for the rest. At frame 4,349, as another page came, it sent away three pieces that the game had not looked at for 1,586 frames: a good choice, and nobody would have missed them. But they were of a page that left at 4,479, and its farewell made all three again. They were of the slow compressor's, 16 to 19 ms each, 55 in all. Making the lists give way to pieces used in the last half second could not help: these were the oldest of all.

**The repair.** When a page comes, its items are looked at anyway. So what the farewell will ask is written down then: between which two lines of the index its items are, how many, and where in the page is the flag that the special kind looks at (32 bytes a page, with room for eight flags, the most that a page has on the three discs). When it leaves, those lines are found by where they point, and no piece is touched. If the flag is raised, or the hero holds something of that page, or the lines are not as many as they were, it is done the old way. The flag may have been written and its piece be away: what the game wrote is kept apart as differences, and one word can be looked up among them without making the piece (`guest_changed`, `n64/pool.c`). `page_finished` and `unload_unseen` in `runtime/n_page_*.c`. It is in both memories, and with 8 MB it only saves a few reads.

With 4 MB, from power-on to frame 4,500, the same source with and without it; seconds (60 frames) from 2,760 on (m):

| | Mean, before | after | The worst, before | after | Times the sound ran dry since power-on |
|---|---|---|---|---|---|
| USA `11` | 1,008 | 1,006 | 1,220 | 1,153 | 3 → 3 |
| USA `1D` | 1,005 | 1,005 | 1,060 | 1,059 | 13 → 14 |
| USA `2A` | 1,003 | 1,003 | 1,037 | 1,070 | 3 → 3 |
| USA `0F` | 1,003 | 1,005 | 1,036 | 1,037 | 3 → 3 |
| Japan `1D` | 1,008 | 1,007 | 1,202 | 1,207 | 16 → 14 |

So it mends `11` and the rest stay as they were: where no page leaves, there is nothing to save. What moves in them by some 30 ms is one picture that falls at one side or the other of a turn of the screen.

**Japan's `1D` is another thing with the same face.** At the same frame, by the same buttons, the screen fades there as well, and the three late pictures are the same ones. But no page leaves. Of their work, 67 ms are pieces (19, more than half of it in four blocks of the slow compressor) and some 190 are not: everything in the new place is worked out for the first time. That is not touched.

**What is left in `11`:** 92 ms of pieces in those three pictures, 34 of them in three pieces that we took for the slow compressor's (they are draw order lists: next section), and the same first look at the new place.

**Checked.** Ten thousand frames of `11` on the PC with each function beside the original: 0 different, 106 pages thrown out. The console counts the same polygons, triangles and pixels in that second with and without. The looking up of one word was compared with the whole piece for 128 written pieces as they left, all their words: the same. A page that leaves with its flag raised did not happen in any run.

## Which blocks go quick

*1-1-2027.* The pieces that hurt most while playing were put down to LZMA, here and in "Which piece goes", and the plan was to choose better which blocks go without it. First, which blocks are they? `EXTRA=-DLOG_BLOCKS` writes down every block that is unpacked, its number in the pack and its time. In the last half minute of USA's `11` and Japan's `1D`:

| | USA `11` | Japan `1D` |
|---|---|---|
| LZMA | 2 blocks, 6 ms | none |
| aPLib | 128 blocks, 277 ms | 59 blocks, 121 ms |
| Draw order lists | 19 blocks, 149 ms | 22 blocks, 177 ms |

**It was not LZMA.** Since the lists take half the room (above), it is hardly in the packs, and nearly never in play. The dear blocks are the lists themselves, 7 to 11 ms each, and in the packer's eyes they cost 4: its prices were of another day. Nobody had asked what each was made of, only whether it was "one of the quick ones". The same prices said that a block that LZMA takes down to a twentieth is quicker with it than with aPLib, and it is the other way round (4 ms and 1.5): that is why there were 148 of them in the USA pack and 833 in the European one. The prices now, in ms, with both lengths in KB:

| | Each | Packed | Unpacked |
|---|---|---|---|
| LZMA | 0.9 | 3.8 | 0.2 |
| Draw order lists | 0.5 | 2.44 | 0.25 |
| aPLib | 0.06 | 0.43 | 0.165 |
| As it is (only what is asked for) | 0.04 | 0.25 | |

**The choice, made again.** A list can now be left as it is too: 3 KB more, and 6 ms less. Each block goes the way in which its time and its bytes cost least together, at the one price for a byte with which the pack comes out as long as it has to. How much each is wanted comes from the PC: what the game touches in each frame, 41 level files on each disc for 9,000 frames, and over that the console's pool (`tools/seen.py`, `tools/poolsim.py`). What makes a picture late counts 1, what falls where there is time to spare 0.3, and what comes with a level, under a black screen, 0.6.

Three traps:

- *The judge had seen the exam.* The list of before was made from the recording that we time with. So it was good at that one, and any other list looks worse than it is. The new one is made from other seeds of the robot (11, 12 and 13, one for each disc) and was compared with seed 21, that neither had seen, and with the old recording (seed 1), which helps the old list.
- *The larger of the three discs' counts*, as before, filled the USA pack with what only others had wanted. It is the average now.
- *What is added up forgets the small.* What every level has was wanted forty times, and took the room from what one level has alone: `2A`, a short scene, got slower. So it is the square root of the count that weighs.

With 4 MB, from power-on to frame 4,500, seconds from 2,760 on (ms; full speed 1,000, in Europe 1,200). "Pieces" is all that they took in those 30 seconds or so; the first four runs are the fair ones:

| | Mean | 30 over full speed | The worst | Pieces | Times the sound ran dry | Entering the level, worst |
|---|---|---|---|---|---|---|
| USA `11`, seed 21 | 1,003 → 1,003 | 2 → 2 | 1,037 → 1,036 | 232 → 186 | 3 → 1 | 1,374 → 1,342 |
| USA `1D`, seed 21 | 1,006 → 1,006 | 4 → 4 | 1,070 → 1,053 | 173 → 110 | 13 → 9 | 1,724 → 1,624 |
| USA `04`, seed 21 | 1,006 → 1,007 | 7 → 6 | 1,071 → 1,075 | 429 → 463 | 6 → 6 | 1,436 → 1,469 |
| Japan `1D`, seed 21 | 1,006 → 1,005 | 4 → 4 | 1,070 → 1,070 | 193 → 134 | 16 → 13 | 1,756 → 1,738 |
| USA `11`, seed 1 | 1,006 → 1,005 | 3 → 3 | 1,137 → 1,120 | 389 → 304 | 3 → 1 | 1,356 → 1,324 |
| USA `2A`, seed 1 | 1,003 → 1,003 | 1 → 1 | 1,036 → 1,069 | 386 → 418 | 2 → 1 | 1,168 → 1,202 |
| Japan `1D`, seed 1 | 1,007 → 1,005 | 1 → 1 | 1,186 → 1,155 | 328 → 244 | 15 → 13 | 1,772 → 1,766 |
| Japan `2A`, seed 1 | 1,003 → 1,003 | 1 → 1 | 1,071 → 1,077 | 455 → 540 | 5 → 5 | 1,235 → 1,284 |
| Europe `1D`, seed 1 | 1,200 → 1,200 | 1 → 0 | 1,282 → 1,226 | 474 → 351 | 13 → 10 | 2,424 → 2,206 |
| Europe `2A`, seed 1 | 1,199 → 1,201 | 0 → 0 | 1,217 → 1,222 | 392 → 407 | 4 → 3 | 1,372 → 1,372 |

**What it is worth:** less than hoped. a twelfth less time in pieces over these ten runs (an eighth in the four that neither list had seen), 62 silences of the sound where there were 80, and levels that come in 30 ms sooner on average. Six of the ten bring their pieces in less time. The other four, `2A` on each disc and `04`, take more, and enter up to 50 ms later: the room is the same, and what one level gains another gives. The pictures that are late are late for other work too, so means and worst seconds hardly move. With 8 MB, the slowest second on the way in: USA `1B` 1,497 → 1,543, Japan `1D` 1,692 → 1,653.

**Checked:** every sector out of each new pack is the same as out of the one before (and on the Japanese disc as on the disc's image), and so is every part made alone. By the PC's sums with seed 21, pictures with more than 15 ms of pieces: 52 to 36 in seven level files of the USA disc, 56 to 46 in four of Japan's.

Two things to know. mkasset does not give the same bytes each time for the same block, a few more or less, so two packs made alike differ by some KB in length. And the two level files between levels (chapter 8) still count four times, before the root: nobody has measured whether that is right.

## A picture begun before there is where to paint it

*2-1-2027.* With 4 MB the sound still ran dry, some dozen times in the first 4,500 frames of `1D`, and entering a level had seconds of up to 1.7 (2.3 in Europe, where 1.2 is full speed). Before touching anything, when? `EXTRA=-DLOG_FRAMES` writes a line for each frame, with its time and how much sound is left, and another for each silence, with its length. In the USA's `1D`:

| Where | Silences (ms) | The picture that brought it |
|---|---|---|
| Menus, before the level | 23, 19 | one of 100 to 150 ms |
| The level comes, under a black screen | 621, 32 | one of 703 ms |
| Entering it, already to be seen | 95, 68, 53, 52, 37 | each of 48 to 96 ms: the camera looks at a place for the first time |
| In play | 40, 41, 54, 28 | each of only 40 to 60 ms |

The last row is the one that says something. A picture has 33 ms, and 158 ms of sound are kept: how can one of 40 empty it? Because it was not full. In quiet seconds, with a third of the time to spare, there were 40 to 58 ms of sound left, always the same, for ever.

**The cause.** "The slowness that we brought ourselves" left it half said: with two pictures in memory, what is late is not made up for. The next one cannot be begun until the screen lets go of the place it needs, so each picture waited some 8 ms for the screen with its work done and time to spare. The game went exactly as fast as the screen and not a hair more. What a late picture took from the sound never came back, and the next small one found it empty.

**The repair: the place is not needed yet.** To *write* the commands of a picture the processor does not need where it will be painted to be free, only to know which place it will be; and with two it is always the other one. So `picture_place` (`n64/main.c`) gives it at once, and if the screen still has it, the first command in the list is a gate: the second processor stops there while a certain signal is raised, and the screen's interrupt lowers it when the place is free. The signal is one that the SDK keeps for a queue that nobody uses here. The processor writes meanwhile. Two things not to get wrong:

- *Never more than one ahead.* There is room for what two pictures read (`SCENE_MOST`), and the third is written over the first: so while the gate of the last picture is still shut, the next one waits, as before.
- *The second processor shuts the gate behind it, not the main one.* If the main one did, it could shut it again before a picture that had just been let through had passed, and both would wait for ever.

Now the game can go faster than the screen while it has sound to win back, the same as with three pictures. So these two also take the queue that gives each picture its two turns (chapter 6, "Two turns each"). With three, while the sound is short, pictures go as they come. Here only one in three goes early, unless less than 67 ms are left: the game gains a sixth, and it hardly shows. Of 900 pictures in play, `1D`, those that stayed 1, 2, 3 and more turns: 29, 843, 25, 3 before; 11, 886, 3, 0 now.

**Three smaller things**, for the silences on the way in, which are not for want of catching up but longer than what there was:

- *More sound when a level comes.* What is ahead is known: some seconds with all the time in the world, and then one late picture after another. So for four seconds up to 290 ms are kept and not 158, and then a piece of 8 ms is given back every half second. 12 KB.
- *The sound's interrupt helps itself.* In a long picture two frames of sound were often ready, mixed by the second processor, and nobody handed them over until the picture ended. Now, when 33 ms or less are left, the interrupt of the sound chip takes them (`fed`, `n64/sound.c`).
- *Pieces that come as they are.* The cartridge takes 0.8 ms to bring 4 KB, and turning its words round another 0.4. Now it comes in four parts and each is turned while the next one is on its way (`whole_piece`, `runtime/pack.c`). And what has to be zeros is no longer read from memory first to be written over (`emptied`, `n64/pool.c`). With time to spare several written pieces are tidied up in one picture, where it was one.

With 4 MB, from power-on to frame 4,500; means and worst from 2,760 on, in ms for 60 frames (full speed 1,000, in Europe 1,200; m):

| | Mean | The worst | 30 over full speed | Entering, worst | Silences: menus | the level comes | entering it | in play |
|---|---|---|---|---|---|---|---|---|
| USA `1D` | 1,005 → 1,000 | 1,063 → 1,059 | 1 → 1 | 1,695 → 1,618 | 2 → 0 | 2 → 1 | 5 → 0 | 4 → 0 |
| USA `11` | 1,005 → 1,007 | 1,137 → 1,055 | 3 → 2 | 1,324 → 1,304 | 2 → 0 | 1 → 1 | 0 → 0 | 1 → 0 |
| USA `2A` | 1,003 → 1,005 | 1,070 → 1,036 | 1 → 1 | 1,189 → 1,170 | 1 → 0 | 1 → 1 | 0 → 0 | 0 → 0 |
| USA `04` | 1,011 → 1,008 | 1,171 → 1,154 | 5 → 2 | 1,489 → 1,456 | 1 → 0 | 1 → 1 | 0 → 0 | 5 → 1 |
| Japan `1D` | 1,006 → 1,009 | 1,187 → 1,178 | 2 → 1 | 1,755 → 1,671 | 4 → 2 | 1 → 1 | 12 → 3 | 1 → 1 |
| Europe `1D` | 1,199 → 1,204 | 1,262 → 1,254 | 1 → 2 | 2,283 → 2,212 | 2 → 1 | 1 → 1 | 10 → 3 | 0 → 0 |

57 silences are 17 now, and 11 in play are 2. The seconds of entering a level are only 1 to 5% shorter: they are work, not waiting. With 8 MB nothing changes that can be measured (USA `1D`: mean 1,001 and 1,001, worst 1,046 and 1,045, three silences, 1,642 and 1,640 on the way in).

**What it costs.** 12 KB of memory, of 22 that were free in the USA's `1D`, nearly all for the sound. In the first seconds of a level what is heard comes up to 130 ms later than before, and that is given back in the next eight, a picture that stays a turn too many now and then: 130 ms in all, in seconds of 1,020 to 1,050 where there were 1,003. They had been won while the level came. And between a button and its picture there is a little more, as there always was with 8 MB: that is what having something in hand means.

**What is left.** The silence when the level comes: one picture of some 650 ms, with the screen black and the sound almost so too (its loudest is 800 of 32,767). Of those, 146 are waits for the cartridge, 92 unpacking and 60 putting pages together; no store of sound is that long, and there is nobody else to do the work. And in Japan and Europe the pictures just after it, the first of the level to be seen, which have no time to win anything back.

**Tried and left out.** Bringing ahead, in the time to spare, pieces of the pages that had just come: worked out on the PC for four levels, 589 to 600 ms of pieces where there were 599. Half of them were never used, and each had sent away another that was.

**Checked.** In ares with 4 MB, one picture of each 180 frames and then twelve in a row in `1D`, eight in `11`, beside those of the program as it was: the same, every dot, but for a box that changes its face by a clock (it did so in either program, at one frame or the next) and three dots in one picture. The 8 MB program runs as before, and that of the first two games is built. To compare: `-DBEGIN_EARLY=0`, `-DLOW_SOUND=-1`, `-DSOUND_MOST=19` are how it was. On a console the drawing chip takes its time, which ares does not count, so what can be won back in each picture will be less.

## Played by a person, and played again

On 2-1-2027 the author played the European ROM with 4 MB on a PC of their own, for the first time more than a few minutes, and came back with six things: black bits on the ground of the first level, a sign on some crates that flickered, arrows on some ramps that did too, a level that fell to 20 pictures a second, the line of our options missing from one pause, and the title's demo starting behind our page. And with a file: all that the program had printed.

**The file is the game itself.** Each time a button changes, the program prints which ones are pressed and from which frame on. `tools/padlog.py` turns those lines into a recording, and the same ROM, given it, plays the same game: 34,500 frames later, every second had had the same number of polygons as on the author's PC, and the slowest seconds took the same time within 2%. So nothing had to be reproduced by luck. Whatever was seen can be looked at again with any meter switched on (`LOG_TILES`, `LOG_BLACK`, `PROFILE=` with several frames, `DUMP_LIST=`).

**Textures thrown away while they were needed.** The textures made ready for the drawing chip share one stretch of memory, cut into units. A big one wants five in a row. In the worst moment 439 units of 592 were in use, so there was room, but not five together anywhere. Then the program did what its comment said, "one picture needs more than there are: any": it took one of this same picture. What had been sent was drawn first, so nothing came out wrong there. But the game prepares some polygons some time before it sends them, and those remembered a texture that was gone. They were left out: 23 of them in a hundred frames. A polygon left out for one picture is a flicker, and that is the sign, and the arrows.

What changed:

- A texture that has to go although it is in use leaves its name in a short list. A polygon that asks for it finds it there, and it is made again. In the same game, polygons left out: none; textures made again for one: 17.
- When it comes to that, all that has been sent is drawn and only *one* goes. Before, the count of pictures jumped by two, and with that every texture of the picture looked old and could go.
- And not always the same one. The first version took the last units of the stretch every time, so the same number went round and round. A polygon says "the texture number so, in its turn so", and the turn has five bits: after 32 times it is the same again, and then the polygon got somebody else's texture. The test on the PC (`test_draw`), which asks for far more textures than any level, caught it. Now each goes after the one before.
- The European program has 616 units and the Japanese 600 (both had 592), out of memory that was left over. The USA one went from 608 to 596: the new code is 2 KB longer, and there it no longer left a hole where one of the scenery's lists used to fit (6 KB), so the program stopped at the start.

**And making them, quicker.** Some levels make hundreds of textures a second with 4 MB. Each was read from the cartridge, put the right way round for the processor, and then put back as it was, because the drawing chip wants the order that the cartridge has. Now the bytes go straight (`gpu_raw`). The colour for the rim of a cut-out shape was looked for texel by texel, and now 8 or 16 at a time, for most are all hole or all solid. And brightening an object's palette did three divisions for each colour, and now one table of 32. Compared with the old way, texture by texture, in the first level: 700 textures and 600 rims, all the same. (The rims again after a last rewrite, on the PC: 800,000 invented ones, all the same.)

| The worst second of the slow level | Before | Now |
|---|---|---|
| For 60 frames (1,200 is full speed) | 1,579 ms | 1,454 ms |
| Textures made | 350 | 316 |
| Drawing commands | 565 ms | 469 ms |

That is the one second where textures were most of it, and it is not the cure of the level. Over the whole game (558 seconds from frame 1,000 on) the mean goes from 1,208 to 1,206 ms, and those over 1,230 are 55 before and 55 now. What is left is spread over all the program. How many textures are made also depends on chance: with 624 units, which left too little memory, the same second made 261 and took 1,392 ms.

**The page that did not come.** Our options borrow 168 KB in a row from the game's memory, and always asked for the last ones. What is lent to something else cannot be moved, and in the room where levels are chosen, after some levels, eight pieces of it were there: no page, and no line saying that there is one. Now it takes any stretch where nothing is lent.

**The black bits are the original's.** They are dashes one dot high and 10 to 30 long, in the distance, where two rows of the ground's polygons do not quite meet and the black behind shows. The reference, with the original's drawing, has them in the same places. In the first 1,300 frames of that level 538 of its 675 pictures have some. (Chapter 9 tells of the same cracks with twice the lines.)

## What this does not know

- The robot does not play like a person and does not finish levels. "Never touched" means never in these runs.
- The pool runs on the console since 29-12-2026 (above), but only a few level files have been timed with it, and none has been played by a person.
- "Longest without use" is known on the PC frame by frame. The console's address translation knows it more roughly.
- All times are ares', which does not count what the graphics chip takes to paint nor its fight with the processor for memory. Nothing here has run on a console, with 4 MB or with 8.
- The estimates are more likely to shrink than to grow: it is easy to forget what the new way needs for itself.

## Looking for yourself

```sh
make                                                    # Linux: the switch uses its way of catching faults
R64_NATIVE=objects R64_CD=direct R64_HW=direct R64_NODRAW=1 R64_TOUCHED=14820,60 \
  build/pc/trace extracted/usa/SCUS_942.44 build/usa/quick.pack 999999 build/level1s.rec > touched.log
python3 -I tools/touched.py touched.log
```

Other ways of choosing the piece that goes, without a console ("Which piece goes"; the image is the raw one, the pack one made with `cut`):

```sh
R64_POOL=700 R64_POOL_OPENS=04.opens R64_POKE=80014BC8,5,04,1 R64_NATIVE=objects R64_CD=direct R64_HW=direct R64_NODRAW=1 R64_MUTE=1 \
  build/pc/trace extracted/usa/SCUS_942.44 "<image>.bin" 99999 build/bench/auto.rec
python3 -I tools/poolsim.py build/usa/both.pack q1,now,c3+q8+m4+b5 04.opens
```

What each piece costs while playing (each log is a ROM's that starts in one level file, chapter 3's `LEVEL`):

```sh
make -C n64 -j8 FOUR=1 BUILD_DIR=../build/n64seen REC=../build/bench/auto.rec IMAGE=../build/usa/both.pack EXTRA="-DLOG_PIECES -DLEVEL=0x04 -DLEVEL_LOADER=0x80014BC8"
NOPAK=1 $CT n64/rewarped64.z64 - 6000 6000 > 04.log
```

Which blocks are unpacked, and what each costs: the same with `-DLOG_BLOCKS`.

The list for the pack, on the PC: for each disc and level file, what the game touches (Japan: `R64_POOL_SLOTS=80061458`; Europe: `800611B8`; `R64_POKE` as in chapter 3). Some 10 MB each, 1 with gzip. Time with a seed that is not among them:

```sh
python3 -I tools/autoplay.py s11.rec 9000 11
R64_POOL=880 R64_EVEN=1 R64_POOL_OPENS=04.opens R64_NATIVE=1 R64_NODRAW=1 R64_HW=direct R64_CD=direct R64_MUTE=1 R64_POKE=80014BC8,5,04,1 \
  build/pc/trace extracted/usa/SCUS_942.44 "<image>.bin" 999999 s11.rec
python3 -I tools/seen.py build/usa/both.pack *.opens + build/jpn/both.pack <its logs> + build/eur/es-both.pack <its logs> > tools/seen.txt
```

The pool, and the size of a pack in blocks (this one takes most of an hour):

```sh
python3 -I tools/pool.py build/pc/trace extracted/usa/SCUS_942.44 "<image>.bin" 80014BC8 384 512 640 rec=build/level1s.rec
python3 -I tools/pool.py build/pc/trace extracted/usa/SCUS_942.44 "<image>.bin" 80014BC8 384 512 640       # the 42 level files
python3 -I tools/packblocks.py build/usa/cart.pack room=66250000                                      # with N64_INST set
```

The pool on the console:

```sh
python3 -I tools/pack.py "<image>.bin" build/usa/pieces.pack nodemo quick=65000000 sounds textures cut
gcc -O2 -DR64_POOL -Iruntime -o build/test/pieces runtime/test_pieces.c && build/test/pieces build/usa/pieces.pack
make -C n64 -j8 POOL=896 BUILD_DIR=../build/n64pool IMAGE=../build/usa/pieces.pack
POOL=896 PACK=$PWD/build/usa/pieces.pack sh tools/bench.sh 27s1:7140 10 play
```

With a step of 60 frames or more `R64_TOUCHED` also says which pieces are no longer as on the disc. `R64_READERS=<first>,<last>` names who reads a stretch of memory: that is how the few users of the original's code were found.
