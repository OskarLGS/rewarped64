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

## Closing the door to the other demo

The pack leaves out the bundled demo of another game, but the game still had a way into it: a sequence of nine buttons on the title screen adds a third line to the menu, and choosing it starts the demo's program. With the files gone, that ended in a black screen for ever.

Finding the place took four steps, all with tools that already existed:

1. **Press it by script.** A recording with the sequence, played on the PC, shows the third line. (Pressed too early it does nothing: the title's letters are still falling.)
2. **Compare two memories.** The same recording with a wrong last button, and both memories dumped a moment after. Among the differences, one word goes from 0 to 1.
3. **Ask who wrote it.** The interpreter can report every write to an address. The writer was the interpreter *of the game*: much of its behaviour is not machine code but scripts, in a small language of its own, stored in the level files. Its registers at that moment point at the script instruction being run.
4. **Read around it.** Just before comes the same block eight times, with a counter: "if the count is 1 and this direction is pressed, add one", and so on. Then: "if the count is 8 and this button is pressed, add the line".

So one number is enough. `pack.py` with `nodemo` turns that 8 into a 15, which the count never reaches. The question appears exactly once on the USA disc and once on the European one, in the file of the title screen, and the script refuses to go on if that is not so. The Japanese discs do not have it.

Checked on the USA disc: with the sequence, the plain pack shows the third line and the new one does not; loading and starting a game from that menu work; the reference session ends in its usual state in both engines. The European pack was made and not played, and this page said so. It did not work: the European game adds up every page it loads, compares the sum with one written in the page, and asks for the page again if they differ, for ever. Changing a number without changing the sum was enough to hang it. `pack.py` now makes the sum again (`seal`). "Not tried" is worth writing down: it is where the next person should look first.

## One language

The European disc speaks five languages, and speech is 30 of its 88 MB. `pack.py <image> <out> only=es` (or `en`, `fr`, `de`, `it`) keeps one:

- **Speech.** The same line exists five times, with names that differ in the first letter. Four of the five become silence of the same length. Nothing changes size or place, so every index on the disc stays right, and silence compresses to nearly nothing.
- **Which language it is.** The game keeps it in a variable, and its scripts ask for it with one instruction, always the same. The packer turns that question into a fixed answer. The program itself is not touched.
- **The menu.** The title screen draws a third line, the language, once per language. Those instructions now jump over it.
- **The opening scene** exists five times, with its own lip movements. All five places hold the chosen one.

The packs took 63.1 to 63.3 million bytes, whatever the language, against 88.1, and the Spanish ROM 65,830,912, just under the 67,108,864 of a 64 MB cartridge. With sound kept by recordings the Spanish pack takes 55.4 million.

How we know it works: the titles of the five packs were looked at; the sound of the opening, in English, Spanish and German, is the same sample by sample as the original disc's set to that language by hand; every level file of the Spanish pack ends in the same state in both engines; and a pack made wrong on purpose, whose scripts ask for speech that is gone, does not hang. `tools/test_pack.py` checks the changes on made-up pages, with no disc. Nobody has listened to it or played it.

## The other discs

The same tool packs the European disc into 79.7 MB and the Japanese one into 76.6 MB (88.1 and 88.4 in the first version). Both pass the same checks: every sector equal through the C reader (92,245 and 88,702 of them), and a recording played from the pack ends in the state it gives from the image, in both engines. Neither fits a 64 MB cartridge. Speech is the reason: 30.2 MB of the European pack and 26.2 MB of the Japanese one.

## What is left to squeeze

Not needed any more for the USA disc, but the European one has 32 MB more speech:

- ~~Sound and speech at a lower rate.~~ Studied, and not worth it. The console plays at 22,050 Hz, so detail that only shows above that could go. This page once said 2.2 MB could be saved, from a probe that noted the fastest speed at which each recording was heard. It was wrong twice:

  - The probe also counted what nobody hears: the chip being reset, and the last moments of a note already at the speed of the next one. Without those, what is heard above 22,050 Hz is 0.58 MB of recordings, not 2.58.
  - The speed that matters is the *slowest*, not the fastest. An instrument plays the same recording for many notes, and in the low ones all its detail is heard. Of the 112 instrument recordings that ever go above 22,050 Hz, 81 play at more than one speed.

  Reading the speeds from the game's own scores, instrument tables and scripts instead of listening, 35 recordings of 885 always play faster. Storing them lower would save 0.10 MB after compression, and they would have to be encoded again. Every line of speech is already stored at 22,050 Hz or just under. (For a few sound effects the speed foretold from the scripts was exceeded in test runs; none of them is among the 35.)
- A compressor made for this sound format, instead of a general one. A model written to measure it gave 18.0 MB where LZMA gave 19.3, counting whole entries. Not built.
- Not the draw order lists (15.9 MB before compression). They also say which polygons can be seen from each point of the camera's path ([chapter 9](09-drawing-natively.md)), and nothing on the console replaces that.
- Shipping one language is already implemented above (`only=`); making all five European languages fit at once would need a lossy voice compressor.
