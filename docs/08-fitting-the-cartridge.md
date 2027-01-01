# 8. Fitting the cartridge

The largest cartridges this console ever got held 64 MB. A disc holds about 620. This chapter is about the distance between the two, and it turns out to be short: the whole game, losing nothing, now sits in a ROM of 54.5 million bytes (63.1 in the first version).

## What is on the disc

Measured on the USA disc (`tools/isols.py`, `tools/nsfstat.py`, `tools/entrystat.py`):

| What | MB |
|---|---|
| A demo of another game | 55 |
| Padding (a file of nothing, to push data to the fast outer edge of the disc) | 42 |
| Level files | 149.6 |
| The executable | 0.3 |

There are no video files: the opening is drawn in 3D like everything else. The first two rows are not the game and simply go.

## What is in a level file

A level file is a row of 64 KB *pages*, and the game never reads anything smaller than a page. Most pages are a small table followed by *entries*: a piece of scenery, an animation, a zone of the level, the code of an object. The rest are textures (a page is one texture sheet) and sound.

Three kinds of waste show up when you count:

1. **Whole pages repeated.** The same page sits in several level files: the hero's animations travel with every level. 149.6 MB become 134.
2. **Entries repeated inside different pages.** Two pages that are not equal byte for byte often share most of their entries, packed in a different order or with different neighbours.
3. **Slack.** Entries rarely fill a page; the end is zeros. 8.9 MB of zeros in all.

Counting each distinct entry once and no slack, the content is 102.7 MB:

| Pages | Content, MB | Compressed, MB |
|---|---|---|
| Entries (zones, draw order lists, scenery, animations...) | 70.1 | 37.3 |
| Instruments of the music | 9.3 | 7.2 |
| Sound effects | 7.2 | 5.7 |
| Speech | 8.2 | 6.4 |
| Textures | 8.0 | 3.2 |

(`tools/packstat.py` prints this table.) The music itself is a score, well under a megabyte; what weighs is its instruments.

## The trick: store entries, serve pages

The obvious way to use that is to teach the game to load entries instead of pages. That means changing the game. There is a way that changes nothing: keep each distinct entry once, compressed, and keep for every page a *recipe*: its table, and which entries follow. When the game asks for a sector, find the page it belongs to, rebuild the page from its recipe, and hand over the 2,048 bytes. The game reads exactly what it read from the disc.

`tools/pack.py` writes that file from a disc image: 2,282 pages as recipes, 7,674 entries, 60.6 MB. Sectors that belong to nothing kept (the other demo, the padding) read as zeros. `runtime/pack.c` reads it, on the PC and on the console alike; `cdrom.c` notices from the first four bytes whether it was given an image or a pack.

On a disc this would be a terrible idea: an entry here, an entry there, and the drive's head spends its life travelling. A cartridge has no head. That is the kind of thing the goals mean by using each platform's strengths.

## Choosing the compressor

With the common zlib the pack comes to about 67 MB: over. LZMA gets 60. So the choice was made by the number, and the price is a decoder: libdragon has none to call on a buffer, and the PC build should not grow a dependency for this, so `pack.c` carries its own, about a hundred lines. Only the decoder: the packing is done by Python's standard library.

LZMA in one paragraph: the data becomes a sequence of decisions ("a new byte" or "copy *n* bytes from *d* bytes back"), and every decision is a sequence of bits. Each bit is written with an arithmetic coder, which spends less than one bit on a bit it expected; and what it expects comes from a counter per situation that keeps learning as it goes. The decoder keeps the same counters, so it expects the same things. The window is 64 KB, the size of a page, so the history is the entry being unpacked and nothing else has to be kept.

Each entry is compressed alone. Compressing a level in one piece would be smaller still, but then reading one page would mean unpacking everything before it.

## Eight megabytes more, for nothing

The figures above are those of the first version. Looking again at the sound, only to see whether it could be made smaller, showed two things that had been missed.

**The same recordings, again and again.** A sound entry is a bag of recordings, and every level brings its own bag. Two bags are seldom equal, so as entries nothing repeats; but the recordings in them do. The instruments are 1,842 recordings of which 577 are distinct; the effects, 3,939 and 1,042. Only speech hardly repeats. The sound format marks the last block of every recording, so the packer can cut there without knowing anything else about the bag, and keep each recording once. If a cut is wrong nothing breaks: the pieces always add up to the entry, they are only less likely to be found again.

| Compressed, MB | Whole entries | By recordings |
|---|---|---|
| Sound effects | 5.7 | 2.3 |
| Instruments | 7.2 | 3.6 |
| Speech | 6.4 | 6.2 |

**One setting does not suit all.** LZMA guesses each byte from a few bits of the one before and from its place in a group of 2, 4, 8 or 16 bytes; how much of each is a setting. The usual one is made for text and programs. Most of the game's tables are words of 4 bytes, and its sound comes in blocks of 16. The packer now tries four settings on every piece, keeps the smallest, and writes which one it was next to the length. That is worth a little over one megabyte.

Together: the USA pack goes from 60.6 to 52.6 million bytes, the European from 88.1 to 79.7, the Japanese from 88.4 to 76.6, and the European in Spanish from 63.3 to 55.4. Not one bit of the game is different. The same cut was tried on everything else, at places chosen by the content itself: there was little left to find (70.1 MB become 67.2).

## Recordings left as they are

Everything above was about making the cartridge smaller. This goes the other way, on purpose. The sound chip of the PSX is fed with recordings in its own compact format, blocks of 16 bytes that give 28 samples, and the N64 unpacks that format as it plays. If those blocks lie in the cartridge as they are, the console can read them straight from there while they sound, and needs no copy in memory ([chapter 6](06-n64-first-steps.md#the-recordings-stay-in-the-cartridge)). Compressed on top with LZMA, it could not.

`python -I tools/pack.py <image> <out> nodemo sounds` makes such a pack (add `fast` for the quicker compressor). Three things change:

- **Where sound is cut.** Until now a wrong cut did no harm: the pieces still added up to the entry. Now the console has to find the same pieces in what the game uploads, so the packer first works out what that is. Of a page of sound effects the game uploads the whole page, table and all; of an entry with instruments or speech, only its data. From there, the rule is in the blocks themselves: silence apart, a piece ends where a recording does, and the two blocks of the head of each entry are kept out of the recordings.
- **Where it goes.** The recordings, each one once, are the last entries of the pack: uncompressed, one behind another, at a multiple of 16 bytes. To rebuild a page nothing changes, an entry that is not compressed is a thing the pack already had; so any program reads this pack, and the PC does not notice.
- **An index at the end.** For each recording, a sum of its contents (64 bits), where it starts and how long it is, in order of sum. The sums are spread evenly, so the place in the index is a guess with a multiplication and one read of 256 bytes, hardly ever two. The packer refuses to finish if two recordings had the same sum.

| USA, without the demo | Bytes |
|---|---|
| Pack, everything compressed | 52,574,996 |
| Pack, recordings left as they are | 54,255,712 |
| Recordings | 1,006, 14.28 million bytes |
| ROM before and after | 56,344,576 and 58,032,128 |

1.7 million bytes more: the sound compressed badly anyway (it is already compressed), and the new cut finds a few more repeats. It still fits a 64 MB cartridge, and also stays under the size from which the emulator no longer passes on what a ROM prints. With `fast` the pack is even smaller than before, 62.1 million bytes instead of 62.8: aPLib could do little with the recordings.

It also makes the start of a level quicker. A page of sound used to be unpacked, handed to the game, and copied by it to the sound chip; now the unpacking is only a read. A stretch with four pages of instruments went from 982 to 183 ms.

### Textures left as they are

The same for the pages of textures (`textures`, on the same command line; [chapter 6](06-n64-first-steps.md#the-textures-stay-in-the-cartridge)): 122 of them, 8.0 million bytes that compressed took 3.2. They go just before the recordings, and in another order: not row by row but by blocks of 16 bytes by 32 rows, because what the console wants of a page is a small square, and that way it is all together. `pack.c` puts the rows back in order when the game reads the page. An index at the end has the name and the checksum of each, which the pages themselves carry in their first words.

The USA pack is then 59,036,752 bytes and the ROM, 62,144,512. That is under the 66,977,792 bytes of a flashcart, with little to spare.

## Is it the same disc?

Three checks, in growing order of trust:

- `pack.py` does not finish without rebuilding every sector from what it wrote and comparing it with the image.
- `make packcheck PACK=<pack> IMAGE=<image>` does the same with the C reader, the one the game will use: 68,517 sectors with data, all equal. Breaking one line of the decoder on purpose makes it fail.
- `make check IMAGE=<pack> REC=<recording>`: the reference session played from the pack ends in the same state as from the image, in both engines.

## On the console

`make -C n64 IMAGE=../build/usa/disc.pack` originally built a ROM of 63.1 million bytes (60.2 MiB) with the whole USA game (54.5 million bytes after keeping sound by recordings, described above). In ares it runs as before; the only visible cost is unpacking while a level loads: about one second more on the first load, measured against the cut image.

**The wait for the drive, measured before removing it.** Our drive hands over a sector every 15,000 instructions, about ten times faster than the original at double speed. A cartridge needs no such wait, so the delay became a number that can be lowered (`cd_sector_delay`; `R64_CDDELAY=<n>` in the trace). Over the first 4,300 frames of a scripted start, 2,706 sectors are read; with the delay fifteen times shorter the same point of the game arrives 14 frames earlier, a quarter of a second, and with a delay of 300 the game's driver cannot keep up and crashes. Loading is paced by the game's own work, not by the drive. The delay stays as it was: nothing worth the risk.

**Unpacking while playing is another matter.** The game does not only read at a level's start: it keeps asking for pages as the hero moves on, and each time something new is about to appear. On the console every such page was a halt, felt as a stutter (the author, 21-12-2026). The ROM now prints, every 60 frames, how many pages it unpacked and how long that took. A page of LZMA took 220 to 370 ms, and nine tenths of that was the decoder itself, not reading the cartridge (measured by timing the reads apart). Two steps:

- The decoder kept the arithmetic coder's state in global variables and decoded each bit in a function: on this processor every bit cost a load and a store. With the state in local variables and the steps written as macros, the compiler keeps it in registers: 155 to 170 ms a page. Same output, checked over the whole pack.
- Still too slow, and LZMA cannot go much further: each bit is a multiplication and a guess that has to be learnt. **aPLib** spells the same decisions ("a new byte", "copy *n* from *d* back") with plain bits and no probabilities to keep. `python -I tools/pack.py <image> <out> nodemo fast` stores every entry with it, compressed by libdragon's `mkasset` (one process per core, under two minutes for the USA disc). The pack grows from 52.6 to 62.8 MB, a ROM of 64.4 million bytes: still under the 66,977,792 a flashcart allows. A page now takes 34 to 54 ms on the console, and the first 60 frames of the game 3.3 s instead of 6.6. The decoder is in `pack.c`, next to the LZMA one: the top byte of an entry's length says which (255 for aPLib), so older packs still read.

LZMA's saving is spread evenly over the entries: keeping it for the thousand that gain most would save 5 MB but leave 43% of the data slow to unpack. So it is all or nothing, and the console needs the speed more than the room.

What is left of those 34 to 54 ms is about half reading the cartridge (some 20 ms a page, close to what its bus gives) and half unpacking. libdragon's own aPLib decoder, written in assembly, was tried in its place (unpacking each entry over its own packed bytes, which needs 4 KB more after the page): the page went from 43 to 41 ms, and those 4 KB pushed the game's memory past a 64 KB step, leaving 40 KB free instead of 104. Not kept. Getting rid of the stutter altogether would take spreading the work over the frames, not making it faster.

## Standing still while it loads

Two halts were left, long after the drawing had become fast: 4 to 5 seconds on the way out of a level, and 1.7 for a second of play in which the hero loses a life. Where the time of the first went (ares' timing, the worst second of three levels):

| | Leaving 1B | Leaving 23 | Leaving 18 | A life lost (03, to frame 9,420) |
|---|---|---|---|---|
| The whole second | 4,343 ms | 5,138 | 5,173 | 1,713 |
| LZMA | 2,122 | 2,759 | 2,733 | 626 |
| Waiting for the cartridge | 542 | 583 | 615 | 72 |
| Into the game's memory, its bytes turned round | 219 | 242 | 281 | 63 |
| Copies on the way (C's files, blocks of texture) | 118 | 133 | 141 | 24 |
| Sums that recognise the sound | 49 | 49 | 58 | - |

(1B, 23 and 18 are level files.) The sums and the game's own set-up are small. And the list of what is read (`R64_CDLOG=1`) says something better: all those halts read **the same two level files**, the room between levels and a short scene shown on the way there and after losing a life. Together they are 2.1 MB of the 70 that the pack keeps with LZMA. Not compressing them costs 0.8 MB.

- **`pack.py ... quick`** leaves the entries of those two files as they are. With the rest of its budget (`quick=<bytes>`, the length of the whole pack) it takes, one after another, the entries that save the most time for each byte they add, and stores them with aPLib or as they are; the others keep LZMA, whose time goes with the packed bytes: 4.4 ms a KB. This is what the chapter said before not to be worth it, because much stays slow; but there was room for a third of it, and a third is better than nothing. The pack goes from 59.0 to 61.4 MB, a ROM of 64.5 million bytes. The format is the same: any program that reads packs reads it. More would fit, but a ROM with a snapshot inside (`tools/bench.sh`) has to stay under the same limit.
- **Read straight from the cartridge.** `pack.c` went through C's files, which copied everything once more. On the N64 it now asks the cartridge itself. The entries stored as they are lie in the pack in the order of the pages, so what is one behind another there is brought in one go; and the last stretch of a page is asked for by sectors, the next one on its way while the one before is put into the game's memory.
- **Texels are not read at all.** A page of textures only passes through the game's memory on its way to video memory, and there only its head is looked at since the textures stay in the cartridge (chapter 6). So only the head is brought (`NO_TEXELS`). Is it true that nobody reads the rest? A PC build filled those pages with a number that means nothing, in nine levels and the recorded session of level 1: at the end the game's memory differed from the usual run's in those pages and nowhere else.

| Worst second | Before | After |
|---|---|---|
| Leaving 1B | 4,343 ms | 1,591 |
| Leaving 23 | 5,138 | 1,695 |
| Leaving 18 | 5,173 | 1,729 |
| A life lost (03, second to frame 9,420) | 1,713 | 1,056 |

The eight pages of the lost life: 728 ms before, 35 now. Of what is left in the first three, some 250 ms are the cartridge and 130 the bytes turned round.

**All that is left of the cartridge, and the other two discs too** (30-12-2026). The Japanese and the European packs had never been made with `quick`: they were some 61.5 MB without it, about what the USA one is with it, and looked full. But that budget was set for ROMs with a snapshot inside, which are for measuring. One to play has room for a pack of 64.8 MB, and `quick=64800000` spends it. Milliseconds of the slowest 60 frames at each place (full speed: 1,000; Europe, 1,200):

| Load | Before | After |
|---|---|---|
| Japan, leaving 1B | 3,357 | 2,073 |
| Japan, from the first screens into the opening | 2,341 | 1,629 |
| Europe in Spanish, leaving 1B | 1,580 and 1,481 | 1,335 and 1,426 |
| Europe in Spanish, from the first screens into the opening | 1,683 | 1,262 |

(Leaving 1B was timed with packs of 65.0 MB, a little longer.) A European ROM with two languages is at the limit already and cannot have it.

Other levels' pages, at their start and in play, gain only what the budget gave them: two thirds of the time LZMA took them is still there. Not done: unpacking a little of the neighbours in each picture before they are asked for, which would hide that too.

**Two more, that evening.** The second in which a level is left and the room between levels comes in still took 1,570 ms from `1B`. Frame by frame, one picture alone took 513 ms and another, five frames later, 185: 28 pages, and seven of them were sound.

- **Recordings are not brought either.** The sound chip's recordings stay in the cartridge ([chapter 6](06-n64-first-steps.md#the-recordings-stay-in-the-cartridge)), and yet their pages were read whole, put into the game's memory, and added up again there to find out which recordings they were. But the pack knows: a page of sound is a list of recordings with some 400 bytes in between (heads and tables). Now only those bytes are brought (`pack_put_sounds`), and it is written down which page landed where; when the game uploads it, the page's list says what went up (`pack_uploaded`, `NO_SAMPLES`). The loop point is found by reading the first and the last block, and the rest of the few recordings that go back to somewhere in the middle. Every level has such pages, seven or eight at its start. Checked on the PC over six level files, 12,000 frames each: every upload worked out both ways gives the same pieces, but for a last half block that nobody plays; and with the recordings really left out, the sound of three (`1B`, `13`, `18`) is the same bit by bit and the game's memory differs only in the places of pages.
- **The room is brought during the scene.** On the way out there is always the same short scene, which asks for its pages at once and then leaves the console three quarters idle for one to three seconds. Twelve pages of the room are asked for whatever its corner. So `pack_ahead` brings one in each idle picture, to memory that is free just then (it leaves 128 KB), and gives it back a second after the room is there. The game asks as always, and finds the page here. A console with no memory to spare brings nothing ahead and loses nothing but time.

| From frame | Worst second, before | Recordings left out | And the room ahead |
|---|---|---|---|
| `1B`, 3,600 | 1,570 ms | 1,415 | 1,307 |
| `18`, 3,960 | 1,643 | - | 1,377 |

Of what is left over a normal second, some 100 ms are the copy into the game's memory with its bytes turned round, 30 the level's own code from the cartridge, and the rest the game setting up the room.

### Does anybody see it?

With everything else at full speed, those two are the only moments still over: 1,365 ms the worst second leaving `18` (1,049 on average), 1,223 leaving `1B` (1,033). Before taking more off, a question that should have come first: what is on the screen meanwhile? A second of 1,365 ms says nothing of that. So the trace now says of each picture when it is shown and how much of it is not black (`R64_PICTURES=1`), and the ROM how long each single frame took (`EXTRA=-DFRAME_TIMES=<n>`, the first n; it also gives `cachetrace` a place to start and stop at every frame).

The time over is not spread: it is one halt, in one frame, when the room between levels is asked for. Leaving a level the picture fades to black, the short scene is read, shown and faded out, the room is read, and that fades in. Both reads are under black, and so is the halt, in silence too: the PC's sound for those frames is all zeros, from the frame after the one in which the room is asked for.

| | Leaving `18` | Leaving `1B` |
|---|---|---|
| The room asked for: that frame | 373 ms | 298 ms |
| The scene asked for: that frame | 111 | 112 |
| Refreshes of the screen (60 a second) with no new picture, at the worst: all black | 23 | 18 |
| Black before the scene, console | 13 refreshes | 12 |
| Black before the scene, original | 74 | 75 |
| Black before the room, console | 37 | 27 |
| Black before the room, original | 338 | 323 |

For the original's lines the PC played from power-on with its drive at the PSX's pace, 150 sectors a second (`R64_CDDELAY=152000`, that is 380,000 instructions a frame times 60, shared among 150). They are a little kind to it: our drive finds any place at once, the real one has to move its head. The black that took it 5.4 to 5.6 seconds takes the console 0.5 to 0.6, and nobody can tell 23 black refreshes from 23 others. Outside the black each way out has one picture that comes after four refreshes instead of two, and that one waited for the sound or the screen, not for work.

What the halt is made of (the profile of its frame, milliseconds; it adds up to a little less than the clock says):

| | Leaving `18` | Leaving `1B` |
|---|---|---|
| Everything | 358 | 280 |
| Into the game's memory, bytes turned round (`mem_put`) | 96 | 82 |
| Asking the cartridge and waiting for it | 65 | 21 |
| The game's lists of the pages that came in, and the picture's own scenery and objects: some forty functions, none over 15 | 197 | 177 |

The difference between the two is the scene's length: in 27 frames there is time to bring seven pages ahead, in 53 all fourteen. That is also where the memory went: 327 KB left, then 290, instead of 1,223, are those fourteen pages (896 KB) waiting for the room, and two seconds after it is there they are given back (1,186). It asks first whether 128 KB would be left over, so it is never short for them.

So nothing more was done here. What could be done, and was not: pages kept in the cartridge with their bytes already turned round could go straight into the game's memory, some 80 ms less, for another kind of entry in the pack; two pages ahead in each picture of the scene would save at most the 78 between the two columns, and only when the scene is short; but their 27 ms and the picture's own 7 do not fit in the 33 that a picture has, and the scene, unlike the halt, is seen.

### The next pages, ahead of time

All that was about the way out of a level, under black. But a level does not come in whole: the game asks for its pages as the hero walks, and that is with everything in sight. (30-12-2026.)

A page with textures or recordings costs little, for they are read from the cartridge. One packed tightly takes 100 to 160 ms to unpack: three to five pictures. In level 1, as a person played it, that happened some forty times, now and then with three or four pages one after another: half a second standing still, on a console that in the pictures before and after had a third of its time free.

The disc's own order gives the answer. Its makers laid each level out in the order in which it is walked through, so that the drive's head had little way to go; so after page 40 comes 41. And with 8 MB there are 2 free. So `pack_ahead` (`runtime/pack.c`) uses what is left over in each picture, 12 ms at most, to unpack the next page that is worth it:

- **A little at a time.** 160 ms do not fit in 12. The two unpackers can now stop, write down where they were and go on in the next picture: they look at the clock every 256 bytes.
- **Two thirds of the places for what comes, one third for what has been.** Up to 32 pages are kept, while 256 KB are left over for everything else. Those behind serve when the hero turns back.
- **Not all pages.** One with less than 3 KB to unpack comes soon enough by itself.
- **If the game asks for the one that is half made**, only the other half is waited for.
- **The memory is only lent.** When the game is paused, or our page is opened from the title, all of it is given back, for there our page of options may want it, or a larger picture.

The room between levels is still brought during its short scene, by the same road. (On the European and Japanese discs since 31-12-2026: the pages were found by comparing the names of what is in them.)

| 16,800 frames of level 1, played by a person | Before | Now |
|---|---|---|
| Pictures that took over 100 ms | 52 | 19 |
| Time lost in those over 50 ms | 26.1 s | 17.7 s |
| Frame 450 | 653 ms | 78 ms |
| Frame 1,310 | 719 ms | 83 ms |
| Frame 3,620 | 436 ms | 63 ms |
| Frames 5,480 to 5,500 | 638 ms in three halts | 42, 62 and 28 ms |

(Of the time lost in that table, most is not lost at all, but waited: "Two turns each", [chapter 6](06-n64-first-steps.md#two-turns-each).)

Of the 19 left, some are the start of a level or its end, under black. Some are the hero sent back to where he last was safe, or a jump far ahead in the file: there is no guessing those. The others are not pages, but a scene that begins with everything new in it.

To check it, for a whole recording each page that was given out was compared with the same one unpacked in one go: 928 times, no difference.

**The cartridge while the processor works** (31-12-2026). A packed page was read 2 KB at a time, and the processor waited for each. Now the 2 KB are two halves: while one is unpacked the other comes. It takes 30 to 70 ms off a load of 1.7 to 2 seconds. More came from choosing again what is packed the quick way, by what is read when a level is entered ([chapter 14](14-in-four-megabytes.md#shorter-loads)). With 8 MB, the worst 60 frames, both things together:

| | Before | Now |
|---|---|---|
| USA, entering `1B` | 1,679 ms | 1,549 |
| Japan, entering `1B` | 1,989 | 1,705 |
| Japan, `1B` begun again | 2,559 | 1,930 |
| Japan, the same in `23` | 2,685 | 1,839 |
| Europe, `1B` begun again (full speed: 1,200) | 1,323 | 1,307 |

## The lists that say everything twice

*31-12-2026.* The Japanese disc had the longest loads of the three, and the belief was that its speech was to blame: it takes so much of the cartridge that less is left for what unpacks quickly. That had never been checked. It is true, and it was not the way out.

**Where the cartridge goes.** The packs of the USA and the Japanese disc are as long as each other, 64.5 million bytes. The difference is in what is left over once everything that has to be there is there, all of it as small as it gets. That rest is what `quick` spends:

| Million bytes | USA | Japan |
|---|---|---|
| Speech, as it is | 8.15 | 9.89 |
| Effects and instruments, as they are | 6.13 | 6.26 |
| Textures, as they are | 8.00 | 8.00 |
| What is no level file (the program, small files) | 0.64 | 0.90 |
| Everything else, with LZMA | 36.97 | 37.27 |
| Left for unpacking quickly | 4.25 | 1.79 |

Of the 2.46 that Japan has less, 1.74 are speech. And with so little left each million counts for much. This is what the pieces that a console with 4 MB asks for while it enters a level would cost to unpack, by our sums and on average over the 40 level files, if the Japanese cartridge were that much larger (`tools/pack.py`'s choice made again each time):

| Millions more | 0 | 1 | 2 | 4 | 6 | 8 |
|---|---|---|---|---|---|---|
| Entering, 4 MB: worst second, mean | 845 ms | 525 | 409 | 331 | 326 | 313 |
| the slowest level | 2,435 | 1,067 | 803 | 549 | 535 | 523 |
| Pages asked for at once, 8 MB: mean | 722 | 480 | 407 | 357 | 353 | 343 |

So two million would do most of it, and after four there is nothing more to gain. Where to find them?

**Not in the speech.** It is a seventh of the pack, but it is played straight from the cartridge by the sound program, so it has to lie there as the chip wants it. The gain was in what weighed most among the rest. Counted by type of entry, *with* LZMA, the first was not scenery nor animation but the draw order lists: 11.8 millions, 15.9 before compressing. A compressor that only takes off a quarter is a compressor that does not understand what it is given.

**What a list says.** For each point of a camera's path there is a list of the polygons that are seen from there, in order. The first is whole; then come the changes from each to the next; and at the end the last list, whole again. A change says which places are taken out, *with the polygon that was there*, which polygons go in and where, and which change places. Why say what goes away, if whoever has the list can look? Because the hero can walk back: read backwards, what went away is what comes. And the last list is there to start from the other end. On a disc, where nothing could be worked out while loading, that was right.

But a whole entry is unpacked at once, and whoever unpacks it can follow the path as the game does. Then the polygons that go away are known before being read, and so is the last list: it is where one ends up. Neither has to be in the cartridge. So it is on the whole disc, but for 39 numbers in 15 blocks of 2,921, and a correction says those. What is left are small numbers (how far the next change is, how many) and the polygons that come in.

**And for those, no LZMA.** Each kind of number has a table of codes, short for what is frequent (Huffman's, of 1952), and the tables are the same for the whole pack. The high byte of a polygon's name says little new: it is written as its place in a row in which the last used go first. Together that takes *less* room than the same numbers with LZMA, which has to learn each block's habits from nothing, and it is far quicker: one look in a table for each number instead of eight guesses for each byte.

| Draw order lists, Japan | Million bytes | A block of 8 KB on the console |
|---|---|---|
| As they are | 15.9 | 2 ms |
| LZMA | 11.8 | 26 |
| aPLib | 14.1 | 4 |
| What they say, with codes | 7.0 | 4 |

`tools/lists.py` writes them and explains each bit; `unlist` in `runtime/pack.c` reads them. With `cut`, a page is made by pieces of 8 KB at most, so a long entry is parted where one of its items ends, and each part but the first starts with the list as it is by then: some 700 bytes each, and with them it still is 7.0. An entry that is not laid out as the others goes the usual way: 14 of 2,006.

(Since 1-1-2027 those that are wanted most while playing are left as they are, if there is room: [chapter 14](14-in-four-megabytes.md#which-blocks-go-quick).)

**What it gives.** 4.6 million bytes, for nothing, and about as much on the other two discs, whose lists are nearly the same. `quick` turns them into speed: in the Japanese pack what is left with LZMA goes from 25.8 millions to 3.7 (in the USA one, to 0.1). By the same sums as above, in milliseconds:

| | USA | Japan | Europe, Spanish |
|---|---|---|---|
| Entering, 4 MB: worst second, mean | 357 → 271 | 843 → 342 | 447 → 333 |
| the slowest level | 794 → 707 | 2,435 → 706 | 829 → 632 |
| Pages asked for at once, 8 MB: mean | 394 → 339 | 721 → 360 | 413 → 340 |
| the slowest level | 538 → 455 | 1,380 → 476 | 543 → 452 |

And on the console, the Japanese disc, the slowest 60 frames of the way in: `1B` with 8 MB, 1,831 → 1,581 ms, the same program with one pack and the other. With 4 MB, [chapter 14](14-in-four-megabytes.md#shorter-loads). It no longer is the slow one of the three. Of those 1,581 ms, some 400 are still unpacking, half of it the lists (since 1-1-2027 `unlist` is quicker: [chapter 14](14-in-four-megabytes.md#the-lists-of-the-page-to-come)). It was first 10 KB of code, which 4 MB have no room for; now it is 4, and no slower to speak of.

Checked: every sector that the C reader gives from the new packs against the old packs', on the three discs, and against the image on the Japanese one, 85,228 with data. Doing that showed that `make packcheck` had not been checking much for some time: a variable used for two things had ended the loop at the first sector left out on purpose, the 287th with data. (With `nodemo` or `only=` it stops at the first page that those options change, as it should.)

**And lower quality for the speech?** Only on paper: that is for somebody's ears to decide. It is stored at 22,050 Hz. At 16,000 it would take 7.2 millions instead of 9.9, at 11,025 it would take 4.9; that is 2.7 and 4.9 more for `quick`. Before the lists that would have been worth 400 ms and more in each load. Now, by the table above, what is left to win is some 10 to 30 ms: not worth a voice that sounds worse. (Coded again at 16,000 Hz, three lines differ from the original by 13 to 22 dB under the voice; at 11,025, by 8 to 19.)

## No drive

Everything above still pretended to be a CD drive. The game's code includes the CD library its makers linked in, and that library talks to the drive through four hardware registers: it sends a command ("go to this place", "read"), the drive answers with an interrupt, each sector arrives a while after the last one and is copied into memory by DMA, and the game asks now and then how many sectors are still to come. `cdrom.c` played the drive's part, register by register, with made-up delays. On the N64 that is work for nothing: the data is in the cartridge, and the cartridge does not need to be waited for.

**Finding the library.** Its routines print messages when something goes wrong, and the messages name them: "CD_sync", "CD_cw", "CdRead: retry...". Looking for the code that loads the address of each message found the library: a block of about 30 functions near the end of the executable. Then, for every function in that block, the calls into it from outside the block. The game uses seven of them, from seven functions of its own:

| Call | What the game uses it for | What ours does |
|---|---|---|
| `CdInit` | once, at start | nothing to set up: answers "ready" |
| `CdControl`, `CdControlB` | set the position of the next read; seek there in advance; stop | keeps the position; the rest needs nothing |
| `CdSync` | is the last command finished? | yes |
| `CdRead` | read so many sectors from that position into memory | reads them all, there and then |
| `CdReadSync` | how many sectors of the read are still to come? | none |
| `CdDataSync` | is a copy still on its way? | no |

The game reads in three ways: a whole file at once, waiting for it (the extra code file, for example); a few sectors, waiting; and the level files' 64 KB pages, without waiting, asking at every picture whether the page has arrived. All three go through those seven calls, so taking those seven takes the drive away. A few library functions with no hardware in them stay as they are: turning a sector number into the drive's minutes and seconds, and a switch for its messages.

**Why the library and not the game's functions.** The game's seven callers do more than read: one also asks for memory to read into, others retry when the drive reports an error. The library is the narrowest door, and every read passes through it.

**How they are hooked.** Like the functions rewritten by hand ([chapter 11](11-rewriting-by-hand.md)): a line each in `runtime/natives.txt`, marked `cd`, and the C in `runtime/n_cd.c`. Two differences. They have a switch of their own, `cd_direct` (the trace and the window: `R64_CD=direct`; the N64: always), because the other functions by hand are about drawing and these are about loading, and either may be wanted without the other. And they are not compared with the original at every call (`R64_NATIVE=check`): the original waits for a drive and ours does not, so the two can never agree. The interpreter takes the same seven calls when the switch is on (`cd_hook`, a table the translator writes), so that the two engines still play the same game and can still be compared with each other.

**What the game sees.** The same data in the same places, sooner. Checked on the PC over the reference session (`build/level1b.rec`):

- `R64_CDDATA=1` prints, for every piece of data that lands in memory, where and a sum of its bytes. The first 6,507 sectors arrive in the same order, at the same addresses, with the same contents, with the drive and without it. The drive's run reads 64 sectors more at the end, by which time the two runs are no longer in the same place of the game (below).
- Reads are asked for up to 35 video frames earlier, and the game catches up at moments of fixed length (a scene that plays for so many frames, a fade): at frames 1,506, 3,805, 10,522 and others the same read is asked for at the same frame in both.
- Pictures at the same frames show the same place and moment (frames 1,700, 5,000 and 10,600 looked at; at 3,400, in the hub, the hero is a few steps behind and a door has not lit up yet).
- Memory is not the same, and cannot be: the page cache puts pages in different slots when they arrive at other times. At frame 3,400 some 39,000 of 524,288 words differ, most of them inside pages.
- Both engines with the switch on: `R64_CD=direct make check ...` gives `0021A03D254ED451` in translated code and in the interpreter (`E342CB5A445ECF03` before the controller's waits were skipped and natives were called straight; `R64_NOSKIP=1` gives the same). Without the switch the reference is untouched: `D7EDB7AB1F403068`.
- All 42 USA level files: `R64_CD=direct python -I tools/sweep.py ... fast=1`, the same state in both engines and every state different.
- A recorded game is a person's game: the same button pressed at the same frame, when the game is no longer at the same place, does something else. Over the reference session that never happened (the hero walks through level 1 as recorded). The author's sessions on the PC read the same pages in the same order until frame 8,861 (session 2, 72 of 96 reads) and frame 7,397 (session 3, 89 of 137); from there they go another way.

**On the console.** The N64 program is now built without `cdrom.c` (`make -C n64 DRIVE=1` puts the drive back, to compare). Its place in `hw.c` is taken by checks that stop the program if the game ever touches the drive's registers. A snapshot made on the PC keeps the drive's part only when the drive was in use; the console refuses one that has it (`make snapshot N64=1` now makes them without the drive). Older snapshots stop at once with "made by another version". The reference session and the author's sessions 2 and 3 (with the memory card he started from, `build/play/rewarped64.ram.bak`) play to their end in ares without the drive, from power-on, with no stop and no error; sessions 2 and 3 go their own way after frames 8,861 and 7,397, as on the PC, so what they show from there is not what was played.

Start of level 1 in `level1b.rec`, from a snapshot at frame 3,000, seconds of the console's time per 60 frames:

| Frames | With the drive | Without | Pages unpacked (with / without) |
|---|---|---|---|
| 3,000-3,060 | 2.26 | 3.71 | 5 / 25 |
| 3,060-3,120 | 5.62 | 2.60 | 27 / 7 |
| Both | 7.87 | 6.31 | 32 / 32 |

1.6 seconds less, and the long stall split over two stretches. What is left is the same 32 pages unpacked (1.5 s) and the game's own work of setting up the level. After the load the speed is the same: a third ROM, with the drive linked but not used, plays the same game as the one without it at the same speed, within the few per cent that moving code and data around always costs or gains (chapter 6, "Where the data sits matters more").

Over the whole session (21,157 frames, played to its end on the console without the drive): 675.7 s of the console's time. The ROM with the drive was stopped at frame 10,800; up to frame 10,200 the two took 323.1 s and 316.9 s, 2% less without it (the rest of the frames differ both ways by a few per cent, the usual noise of a different layout).

Memory: the program is 4.7 KB of code and 2.4 KB of data smaller. The free memory it reports stays at 104 KB, because the game's memory starts at the next multiple of 64 KB (chapter 6); what changed is the room left under that step before it moves: 15 KB instead of 4.

## Closing the door to the other demo

The pack leaves out the bundled demo of another game, but the game still had a way into it: a sequence of nine buttons on the title screen adds a third line to the menu, and choosing it starts the demo's program. With the files gone, that ended in a black screen for ever.

Finding the place took four steps, all with tools that already existed:

1. **Press it by script.** A recording with the sequence, played on the PC, shows the third line (`700:start 1000:start`, then up, up, down, down, left, right, left, right and square, 12 frames apart from frame 2,300 on). (Pressed too early it does nothing: the title's letters are still falling.)
2. **Compare two memories.** The same recording with a wrong last button, and both memories dumped a moment after. Among the differences, one word goes from 0 to 1.
3. **Ask who wrote it.** The interpreter can report every write to an address. The writer was the interpreter *of the game*: much of its behaviour is not machine code but scripts, in a small language of its own, stored in the level files. Its registers at that moment point at the script instruction being run.
4. **Read around it.** Just before comes the same block eight times, with a counter: "if the count is 1 and this direction is pressed, add one", and so on. Then: "if the count is 8 and this button is pressed, add the line".

So one number is enough. `pack.py` with `nodemo` turns that 8 into a 15, which the count never reaches. The question appears exactly once on the USA disc and once on the European one, in the file of the title screen, and the script refuses to go on if that is not so. The Japanese discs do not have it.

Checked on the USA disc: with the sequence, the plain pack shows the third line and the new one does not; loading and starting a game from that menu work; the reference session ends in its usual state in both engines. The European pack was made and not played, and this page said so. It did not work: the European game adds up every page it loads, compares the sum with one written in the page, and asks for the page again if they differ, for ever. Changing a number without changing the sum was enough to hang it. `pack.py` now makes the sum again (`seal`): it starts at `0x12345678`, and for each byte of the page, with the four of the sum itself taken as zeros, the byte is added and the whole turned left by three bits. "Not tried" is worth writing down: it is where the next person should look first.

## One language

The European disc speaks five languages, and speech is 30 of its 88 MB. `pack.py <image> <out> only=es` (or `en`, `fr`, `de`, `it`) keeps one:

- **Speech.** The same line exists five times, with names that differ in the first letter: S, F, G and I, and for English E, except in file `3B` (U) and `3C` (T). Four of the five become silence of the same length. Nothing changes size or place, so every index on the disc stays right, and silence compresses to nearly nothing.
- **Which language it is.** The game keeps it in a variable (`80069304`: English 0, Spanish 1, French 2, German 3, Italian 4, times 256), and its scripts ask for it with one instruction, always the same. The packer turns that question into a fixed answer. The program itself is not touched.
- **The menu.** The title screen draws a third line, the language, once per language. Those instructions now jump over it. (To get to it on the original disc by script: `2400:down 2440:down` and no other button, then right or left.)
- **The opening scene** exists five times, with its own lip movements. All five places hold the chosen one.

The packs took 63.1 to 63.3 million bytes, whatever the language, against 88.1, and the Spanish ROM 65,830,912, just under the 67,108,864 of a 64 MB cartridge. With sound kept by recordings the Spanish pack takes 55.4 million.

How we know it works: the titles of the five packs were looked at; the sound of the opening, in English, Spanish and German, is the same sample by sample as the original disc's set to that language by hand; every level file of the Spanish pack ends in the same state in both engines; and a pack made wrong on purpose, whose scripts ask for speech that is gone, does not hang. `tools/test_pack.py` checks the changes on made-up pages, with no disc. Nobody has listened to it or played it.

On the N64 (21-12-2026, in ares): the Spanish ROM starts, shows its title menu in Spanish with two lines and no language, and left alone runs its opening past frame 9,600. It needs the CD drive built in (`make -C n64 REGION=eur DRIVE=1 ...`): the CD library's calls done by hand ("No drive", above) are only known by their place on the USA disc, so without it the game stops at once with a message that says so. No level has been played on it. (Since 27-12-2026 it needs no drive: [chapter 11](11-rewriting-by-hand.md), "The other two discs".)

**Two languages** (27-12-2026). `only=en+es`, or any other pair, keeps two: 61.5 million bytes for those, and three do not fit. The first is the one it starts in. With two the scripts go on asking which language it is and the title keeps its third line, because now there is something to choose; the chooser is in our own page of options ([chapter 15](15-options.md)). The opening scene of each stays where it was. The pack ends in a line that says which languages it has (`R64L`; the layout is at the top of `tools/pack.py`). Checked: every sector, and in ares the title and the page in both. Not by ear, and no level played.

**One is what a ROM gets** (decided by the author the same day). With `sounds textures`, which leave the recordings and the textures where the console can read them, one language is 61.8 million bytes and two do not fit. So whoever makes the ROM chooses, `only=es sounds textures`, and in the menu there is nothing left to ask.

**The answer that hid the code.** The packer answers the scripts' question by writing over it, and the hero's scripts ask 29 times. The console knows each piece of a level's machine code by a sum of all its words (chapter 6), and in those pieces script and machine code lie side by side: with another word in the middle the sum was another, the piece was not recognised, and the interpreter did its work, correctly and slowly. In level file `1F` that was 2,109 ms for every 60 frames instead of 1,198. It showed only in the times. Now each piece also says how many questions it has and how much each weighs in the sum, and a piece that differs by exactly the same answer in all of them is taken for what it is.

## The other discs

The same tool packs the European disc into 79.7 MB and the Japanese one into 76.6 MB (88.1 and 88.4 in the first version). Both pass the same checks: every sector equal through the C reader (92,245 and 88,702 of them), and a recording played from the pack ends in the state it gives from the image, in both engines. Neither fits a 64 MB cartridge. Speech is the reason: 30.2 MB of the European pack and 26.2 MB of the Japanese one.

**The Japanese disc does fit** (27-12-2026). The author asked why one language should take 26 MB when each of the five European ones takes 6. It should not. The disc has 10 MB of speech, 13 minutes, against 8 MB on the USA one: it adds spoken hints (below), and those are copied whole into each of 22 level files. The packer keeps what repeats once, but here it did not see that it repeated. A line of speech on this disc has 128 bytes more behind the sound, which no other disc has. The packer took the last part of a line for its sound, so the sound itself stayed glued to the head of the page, and the head has the page's own number: every copy looked different. Cut at the first part, the whole game with recordings and textures left as they are (`sounds textures`) is 61.5 MB, less than what the cartridge takes and with nothing lost. The USA pack is the same to the byte. The number had been written here as a fact about the disc for a week; it was one about the tool.

**The hints only Japan hears.** The Japanese version talks more. Besides having all its speech in Japanese, it has 51 short lines that no other version has, 2 minutes and 38 seconds in all, 3 seconds each. According to the players' wikis, they are advice: when the hero sets free from its crate the mask that protects them, the mask tells the player something useful, and it already did so in the two games before. The disc agrees in how they are spread. 37 lines are in all of the 22 level files that have hints, for they can come up anywhere. The other 14 belong to one level (two of them have two), and only that level carries them. One file, `26`, has all 51. The lines are numbered one after another, up to 57 with six numbers missing. Written down by a speech recogniser on this machine, they say just that sort of thing (how to jump further, which crates not to touch, which coloured gem opens what), and quite a few are jokes. No line of speech on the three discs is left over: every one is asked for by some script.

Why copy them 22 times? On a CD room is cheap and moving the laser is not: with everything a level needs in its own file, nothing has to be looked for elsewhere on the disc while playing. The copies take 43 MB of a disc of 650. On a cartridge it is the other way round, any place is as near as any other, and one copy serves everybody. The same data, laid out in two ways, because the two machines pay for different things.

Behind each of those lines, and of no other speech, come 128 bytes that are not sound. We do not know what they are for. They are what fooled the packer.

Since the same evening that pack is a ROM that starts and plays (chapter 11, "Japan"). Left out of it are the disc's extras, two programs that are not the game: a player with four trailers, 64 MB, and a menu of little programs for the PSX's pocket memory card.

## What is left to squeeze

Not needed any more for the USA disc, but the European one has 32 MB more speech:

- ~~Sound and speech at a lower rate.~~ Studied, and not worth it. The console plays at 22,050 Hz, so detail that only shows above that could go. This page once said 2.2 MB could be saved, from a probe that noted the fastest speed at which each recording was heard. It was wrong twice:

  - The probe also counted what nobody hears: the chip being reset, and the last moments of a note already at the speed of the next one. Without those, what is heard above 22,050 Hz is 0.58 MB of recordings, not 2.58.
  - The speed that matters is the *slowest*, not the fastest. An instrument plays the same recording for many notes, and in the low ones all its detail is heard. Of the 112 instrument recordings that ever go above 22,050 Hz, 81 play at more than one speed.

  Reading the speeds from the game's own scores, instrument tables and scripts instead of listening, 35 recordings of 885 always play faster. Storing them lower would save 0.10 MB after compression, and they would have to be encoded again. Every line of speech is already stored at 22,050 Hz or just under. (For a few sound effects the speed foretold from the scripts was exceeded in test runs; none of them is among the 35.)
- A compressor made for this sound format, instead of a general one. A model written to measure it gave 18.0 MB where LZMA gave 19.3, counting whole entries. Not built.
- ~~The draw order lists~~ (15.9 MB before compression): done, above. They cannot go altogether, though: they also say which polygons can be seen from each point of the camera's path ([chapter 9](09-drawing-natively.md)), and nothing on the console replaces that.
- Shipping one language is already implemented above (`only=`); making all five European languages fit at once would need a lossy voice compressor.
