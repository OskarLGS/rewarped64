# 8. Fitting the cartridge

The largest cartridges this console ever got held 64 MB. The disc holds 650. This chapter is about the distance between the two, and it turns out to be short: the whole game, losing nothing, now sits in a ROM of 63.1 million bytes.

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

## Is it the same disc?

Three checks, in growing order of trust:

- `pack.py` does not finish without rebuilding every sector from what it wrote and comparing it with the image.
- `make packcheck PACK=<pack> IMAGE=<image>` does the same with the C reader, the one the game will use: 68,517 sectors with data, all equal. Breaking one line of the decoder on purpose makes it fail.
- `make check IMAGE=<pack> REC=<recording>`: the reference session played from the pack ends in the same state as from the image, in both engines.

## On the console

`make -C n64 IMAGE=../build/usa/disc.pack` builds a ROM of 63.1 million bytes (60.2 MiB) with the whole USA game. In ares it runs as before; the only visible cost is unpacking while a level loads: about one second more on the first load, measured against the cut image. 

**The wait for the drive, measured before removing it.** Our drive hands over a sector every 15,000 instructions, like the original at double speed. A cartridge needs no such wait, so the delay became a number that can be lowered (`cd_sector_delay`; `R64_CDDELAY=<n>` in the trace). Over the first 4,300 frames of a scripted start, 2,706 sectors are read; with the delay fifteen times shorter the same point of the game arrives 14 frames earlier, a quarter of a second, and with a delay of 300 the game's driver cannot keep up and crashes. Loading is paced by the game's own work, not by the drive. The delay stays as it was: nothing worth the risk.

## The other discs

The same tool packs the European disc into 88.1 MB and the Japanese one into 88.4 MB. Both pass the same checks: every sector equal through the C reader (92,245 and 88,702 of them), and a recording played from the pack ends in the state it gives from the image, in both engines. Neither fits a 64 MB cartridge. Speech is the reason: 30.2 MB of the European pack and 26.2 MB of the Japanese one.

## What is left to squeeze

Not needed any more for the USA disc, but the European one has 32 MB more speech:

- Sound and speech at a lower rate. The console plays at 22,050 Hz, so whatever the game plays faster than that carries detail nobody can hear. How much is there? A temporary probe in the sound chip noted, for every recording heard in a sweep of the 42 levels plus the reference session, its size and the fastest it was ever played (USA disc, automatic player, so not every sound of the game):

  | Fastest it is played | Recordings | MB | Saved by storing at 22,050 Hz, MB |
  |---|---|---|---|
  | up to 22,050 Hz | 356 | 2.8 | 0 |
  | 22,050 to 33,075 Hz | 60 | 0.8 | 0.2 |
  | above 33,075 Hz | 168 | 3.4 | 2.0 |

  So 2.2 MB of the 6.9 heard, before compression: worth having, not a solution by itself. Two thirds of the recordings are played at more than one speed (instruments, mostly), so each has to be judged by its fastest use. Nothing has been resampled yet.
- Not the draw order lists (15.9 MB before compression). They also say which polygons can be seen from each point of the camera's path ([chapter 9](09-drawing-natively.md)), and nothing on the console replaces that.
- Shipping one language.
