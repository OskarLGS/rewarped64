# 10. Two consoles

The earlier chapters tell the story in the order it happened. This one steps back: how the two machines differ, what made the game slow on the N64, what the N64 and its cartridge can do better, where the space went, and how much of the game is still an automatic translation. The state is that of 20-12-2026, USA disc.

**Two kinds of figures.** Facts about the hardware are *published*: we read them, we did not measure them, and they carry a link. Everything about speed or size of our program was *measured here*, and speed always in an emulator (ares). Two warnings about that:

- Nothing has run on a real console yet.
- The emulator does not count the time the real drawing hardware takes to fill pixels. Our times are its estimate of how long the processors need, with a fixed price for each trip to memory, whoever else is using it. They say nothing about whether the drawing chip keeps up. Filling pixels can only add time on a real console; by how much is not known.

Terms are explained in the [glossary](glossary.md).

## The two machines side by side

Published figures. Sources: [Copetti's descriptions of both consoles](https://www.copetti.org/writings/consoles/) throughout (the list there leads to the article of each) (the N64's cache sizes, and the size and speed of its cartridges, come from there), the PSX hardware notes on its [processor](https://psx-spx.consoledev.net/cpuspecifications/), [cache and scratchpad](https://psx-spx.consoledev.net/memorymap/), [graphics](https://psx-spx.consoledev.net/graphicsprocessingunitgpu/), [sound](https://psx-spx.consoledev.net/soundprocessingunitspu/) and [disc drive](https://psx-spx.consoledev.net/cdromdrive/), and the N64brew pages on its [processor](https://n64brew.dev/wiki/VR4300), [RSP](https://n64brew.dev/wiki/Reality_Signal_Processor) and [RDP](https://n64brew.dev/wiki/Reality_Display_Processor/Commands).

| | PSX | N64 |
|---|---|---|
| Main processor | MIPS, 33.87 MHz, whole numbers only | MIPS, 93.75 MHz, with floating point and address translation |
| Fast memory beside it | 4 KB cache for instructions; 1 KB scratchpad the program manages itself | 16 KB cache for instructions, 8 KB for data |
| Main memory | 2 MB, plus 1 MB for graphics and 0.5 MB for sound, all separate | 4 MB shared by everything; 8 MB with the Expansion Pak |
| 3D arithmetic | A coprocessor (GTE) with a fixed set of commands | A second processor (RSP), 62.5 MHz, programmable, eight 16-bit numbers at a time, with only 4 KB for its program and 4 KB for its data |
| Drawing | Whole-pixel corners, no depth buffer, textures not corrected for perspective, no filter | Corners finer than a pixel (quarters in height, finer across), depth buffer, perspective correction, filter, edge smoothing |
| Where textures live | In the graphics memory; a 2 KB cache fills itself | 4 KB inside the chip, which the program must fill |
| Mixing with the background | Four fixed ways | One flexible formula, with limits ([chapter 6](06-n64-first-steps.md)) |
| Sound | A chip with 24 voices that unpacks, mixes and adds echo | No sound chip: a program mixes, the hardware only plays the result |
| Storage | CD, about 620 MB, 300 KB a second at double speed, slow to jump | Cartridge, 64 MB in the largest ones sold, about 5 MB a second, no head to move |
| Byte order (known here from making it work) | Low byte first | High byte first |

## What the differences mean for this game

**The processors are cousins, and it helps less than one would think.** Both are MIPS, and the N64's clock is almost three times faster. But the game expects a whole machine around it, and whatever is missing has to be imitated by that same processor.

**Memory is further away.** The PSX reaches its main memory in [6 cycles](https://psx-spx.consoledev.net/cpuspecifications/) of its slow clock, about 180 nanoseconds. On the N64, a value that is not in the cache is [usually quoted](https://www.copetti.org/writings/consoles/) as taking around 640, some sixty cycles of its processor. That figure goes back to a forum thread, not to a manual; our emulator charges 40 cycles for data and 48 for code. In exchange each trip brings a whole line of the cache, not one value. So the N64 is fast while what it needs is in its caches, and very slow when it is not.

**The PSX has specialists, the N64 has generalists.** On the PSX, 3D arithmetic, sound and drawing each have their own hardware. On the N64 one programmable processor, the RSP, does geometry *and* sound *and* prepares triangles, and everything shares one memory.

## What slowed us down, and what cured it

Full speed is 30 pictures a second, which here means that 60 video frames must be ready in 1.0 second. Inside level 1 it started at **15.4 seconds** and is now at **2.27**, about 13 pictures a second. (The first figure is for frames 5,160 to 5,280 of the recorded session, the second the average of 4,800 to 5,400.)

Each row below was measured at its own moment, on its own stretch of the game. They are not to be added up or compared with each other.

| What was slow | Why it hurt here and not on the PSX | Cure | Before and after |
|---|---|---|---|
| Painting pixels in software | The PSX has a chip for it; we imitated the chip with the processor | Painting stopped, and later the console's own chip (RDP) took over | First 53 frames: 13.9 s → 5.7 s without painting |
| Waiting for the next frame | 49% of all instructions were a loop that waits. On the PSX that was free time | The loop is recognised and jumped over ([chapter 7](07-porting-map.md)) | 900,000 turns fewer in the first 53 frames |
| Turning the game's drawing commands into the console's | Different commands, textures in another layout, floating point in the library | Commands written by us in whole numbers, a better cache of converted textures | Level 1: 3.4 s → 0.8 s of every 60 frames |
| The hand-written drawing code | Translated instruction by instruction | Scenery and objects rewritten in C ([chapter 9](09-drawing-natively.md)) | Scenery 15.4 s → 12.9 s; objects 9.8 s → 8.7 s |
| The 3D coprocessor | Every command imitated, side effects included | A short road for the usual case | 12.9 s → 11.1 s |
| Geometry on the main processor | One corner at a time | The RSP turns and projects corners | Scenery 3.75 s → 3.3 s; then objects 3.33 s → 2.73 s |
| Sound | No sound chip, so unpacking and mixing cost processor time | The RSP does both | Level 1: 2.72 s → 2.47 s |
| Waiting for a turn on the RSP | Sound and drawing stood in one short queue | Three lists of sound, a longer queue | 2.51 s → 2.35 s |
| Translated code too big | Far larger than the original, for a small cache and a distant memory | One question per block, registers close at hand | 2.28 MB → 1.44 MB; 4.21 s → 3.96 s |
| A function call for every access to memory | The program cannot know if an address is memory or hardware | The processor's address translation finds out by itself | At frame 5,160: 3.26 s → 3.10 s |

Three stories from that table are worth keeping.

**Most of the work was never the game's logic.** In a played level that logic is 6.3% of the instructions executed. Its hand-written drawing code was 38.8%, and the libraries that drive the PSX's hardware 54.9%, nearly all of it waiting ([chapter 7](07-porting-map.md)). The big gains came from asking "what is this for?" and giving the job to the part of the N64 made for it.

**Where things sit matters as much as what they do.** Each address has one place in the N64's caches, so two busy functions can keep pushing each other out. Moving code by 2 KB, with not one instruction changed, made drawing clearly slower; placing the busiest data side by side gave almost a tenth of the whole ([chapter 6](06-n64-first-steps.md)).

**Being wrong was normal.** The first four guesses about what was slow were all wrong. Giving the sound to the RSP lost when first measured and won later the same day, once the rest had changed. And one gain of 5% was only luck with the caches: a second build of the same thing did not show it. Measure, and measure again when the surroundings change.

## What the N64 can do better

### Already in

- **Steadier scenery and objects.** Corners of what goes through the RSP land on quarters of a pixel; the PSX only knows whole ones, which is why its pictures tremble when the camera moves slowly. In a still picture of level 1 the author saw no difference.
- **Memory to remember things.** The original projects a shared corner again for every polygon that uses it, and unpacks an animation every time. We keep the results: a recorded session of 10,039 pictures needs only 248 models and 896 poses.
- **Saving without a memory card.** The save memory we ask of the cartridge holds exactly one whole PSX card, 128 KB. It is a kind that flashcarts offer and that [no cartridge sold at the time used](https://github.com/meeq/SaveTest-N64): those reached that size only with another one, FlashRAM, which our program does not use.

### Planned

None of these is written. Each would sit behind a switch, so that the faithful picture stays available.

- **Textures that do not bend.** The PSX stretches textures as if every polygon were flat against the screen, so straight lines break. The N64 can correct it if it is told how far each corner is. The original throws that number away; our own polygons can now carry it.
- **A smoothing filter for textures, and smoother edges.** The hardware has both.
- **Higher resolution**, only if speed is left over.

What they cost is not measured. On paper, correcting perspective [does not slow the drawing chip down](https://github.com/DragonMinded/libdragon/blob/trunk/include/rdpq_mode.h), and the filter fits in its [normal mode of up to one pixel per cycle](https://ultra64.ca/files/documentation/online-manuals/man/kantan/step2/2-7.html); what perspective costs is preparing the depth of each corner, which is work for the processors. Higher resolution does mean more pixels to fill, and smoother edges may mean more trips to memory (we found no figure). That is exactly the time the emulator does not count, so it cannot settle those two.

### Only possible

- **The depth buffer.** The hardware has one and the game does not need it. For the scenery, the disc's own lists already say the order, and also which polygons are worth sending at all; objects take their place among them by their depth. A depth buffer sorts out what is in front, but only after everything has been sent to it ([chapter 9](09-drawing-natively.md)).

### And what the PSX does better

Adding light to a picture is exact on the PSX; on the N64 a sum that goes too far past white [wraps around](https://github.com/DragonMinded/libdragon/blob/trunk/include/rdpq_mode.h) and turns dark, so strong glows come out a little pale in our version. And we play sound at 22,050 samples a second to save work, half of the original's rate.

## What a cartridge allows, and what it takes away

**Allowed, and used: the data can be in any order.** A disc drive has a head that must travel, so a game for CD repeats the same data next to each level to avoid jumps. A cartridge answers from any place equally fast. So we keep each thing once, spread anywhere, and put the game's pages together at the moment it asks for them ([chapter 8](08-fitting-the-cartridge.md)). On a disc that would be a terrible idea; here it makes the game fit.

**Allowed, and not used yet: bringing things only when needed.** With the published figures a cartridge delivers about sixteen times more per second than the double-speed drive. Code and data could come in per level instead of waiting in memory. That is the road to a program without the interpreter, and perhaps to one that runs without the Expansion Pak.

**Loading is not as simple as it sounds.** In a recorded session of almost six minutes the game reads 6,571 sectors, 13.5 MB of data: about 44 seconds of a double-speed drive, not counting jumps. A cartridge should make that vanish. But our imitated drive is already about ten times faster than the real one, and when we made it fifteen times faster still, in another run played by a script (4,300 frames, 2,706 sectors), the same point of the game arrived only a quarter of a second earlier. By then the wait is the game's own work. Nobody has compared loading times with a real PSX.

**Taken away: room.** 64 MB in the largest cartridges sold, about a tenth of a CD. Everything must be compressed, and unpacking takes time: about one second more on the first level load of the game, the only one measured, in the emulator. The USA version fits whole. The European one, with five spoken languages, does not: today it is one language per cartridge, or perhaps two. The Japanese one does not fit either.

## Where the space went

From the image of the USA disc to the cartridge, in millions of bytes. Each row starts where the one before ended.

| Step | Change | Left |
|---|---|---|
| The disc image | | 285.0 |
| The wrapping of each sector (2,352 bytes to carry 2,048) | −36.8 | 248.2 |
| Not this game: the bundled demo of another game, and padding | −98.0 | 150.2 |
| Whole pages that appear more than once | −15.6 | 134.6 |
| The same entry inside different pages, and empty ends of pages | −31.3 | 103.3 |
| Compression (LZMA), each entry alone | −42.7 | 60.6 |
| Each sound recording kept once, and compressor settings chosen per piece | −8.0 | 52.6 |
| Our program, and what else the ROM carries | +1.9 | **54.5** |

The measured points are 285, 172.5 (the image cut where the game ends, sectors still wrapped), 149.6 and 134.0 (level pages), 102.7 (their content), 60.6, 52.6 and 54.5. The steps between them are subtractions, and the wrapping is computed. About 0.6 of every "left" from the third to the fifth row is not level pages: the executable, the indexes and other small files.

What that table says:

- **Two fifths of the disc were never the game.** The demo and the padding go without touching anything else.
- **The CD's own habits are the next big piece.** Repeated pages, repeated entries and empty space are 46.9 million bytes, most of them the price of reading a CD in whole pages without jumping about.
- **Compression gives the rest**, and the choice of compressor decided it: in the first version the common zlib gave about 67, too much once our program is added, and LZMA 60.
- **Nothing is lost.** Every sector of the game's own files, rebuilt from the plain pack, is equal to the disc's. (Closing the demo's hidden entrance, or keeping one language, changes data on purpose.)

A 64 MB cartridge holds 67.1 million bytes, so the USA ROM leaves about 12.6 million free. The European pack is 79.7, or 55.4 with one language; the Japanese, 76.6. No N64 ROM size has been measured for those packs.

Two ideas were studied and dropped: storing sound at a lower rate (it would save 0.1), and removing the draw order lists (15.9 before compression), which also say what can be seen.

## How much is still translated

The aim for the long run is a program where all of the game's code has been written by hand, with nothing translated or interpreted ([roadmap](roadmap.md)). This is where it stood on the N64 on 20-12-2026. (Five days later nine tenths of the program and all the code of the level files were by hand: the roadmap keeps the count, and [chapter 11](11-rewriting-by-hand.md) tells how.)

| Part | How it runs today |
|---|---|
| The PSX's own system program, and all its chips | **Ours.** Nothing of the original was ever used |
| Drawing the scenery | **Ours**, arithmetic on the RSP. In up to 12 of the 42 level files it still goes out through the original's commands |
| Drawing objects, the main loop | **Ours**, arithmetic on the RSP. A few kinds still take the older road, and one call in 200 is left to the translated code |
| Drawing: reflections, models cut by a plane, and the rest of the hand-written routines | Translated |
| The game's logic: 580 functions, about 40,900 instructions | Translated |
| The libraries linked into the game: 591 functions, about 26,200 instructions | Translated, except the wait loop, which is skipped |
| Machine code inside level files: 57 pieces, about 35,000 instructions | **Interpreted** on the N64; translated on the PC |
| A small file of code for the memory card, 14 KB | Translated |

So, by size, nearly all of the game is still the original's code: about two thirds of it translated and, inside level files, about a third interpreted. What has been replaced is small: the scenery routine is some 1,000 instructions of the executable's 77,000. But it is the part where the time went. There is no exact count of what remains: a table of functions done and pending is on the list, and until it exists any percentage would be invented.

What remains, in order:

1. **What still costs most.** When last published, at 4.7 seconds per 60 frames, translated code was the first row of the profile: 20% of the time, plus 7% in the memory functions it called, spread over 210 functions. That was about a second by itself, the whole of what there is. It has been made smaller and faster since, and the total has halved, so its share today has to be measured again before choosing what to rewrite next.
2. **The interpreter out of the ROM.** The code of each level would be loaded from the cartridge with the level. Worth under 2% in speed; it is done for the goal itself.
3. **Function by function until none is left.** Each new one is compared with the original on the PC, from the same starting point, as was done with scenery and objects. The libraries are better replaced by what they are *for* than copied: most of them drive chips that the N64 does not have.

The translation is not wasted work. It made the game run from the first day, and every handwritten piece is checked against it. In the end the interpreter stays only in the PC's test program, as the reference that says what the original does.

## What nobody knows yet

- How fast any of this is on a real console, above all the drawing chip filling its pixels.
- Whether a real console accepts everything the emulator does. Address translation and our RSP programs are the first suspects.
- How it sounds and how it feels in the hands. Nobody has listened to the N64 version or played a level on it.
