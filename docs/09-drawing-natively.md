# 9. Drawing with our own code

Chapter 6 ended with a number: inside a level the N64 needs seven times the speed it has, and more than half of the time goes into one job, turning the level into drawing commands. No tuning of translated code gives that. The job has to be understood and written again.

This chapter covers the two big pieces: the scenery, and then the objects.

## How the game draws a picture

Three stages, the same for everything on the screen:

1. **Geometry to commands.** Hand-written routines take corners, colours and textures from the level's data, have the 3D coprocessor project the corners, and write a command for the graphics chip for each polygon: what colour, where, with which piece of which texture.
2. **Order.** The graphics chip has no depth buffer: whatever is drawn last is on top. So each command is hooked into an *ordering table*, an array of 2,048 linked lists, one per slice of depth. Nothing is sorted: a polygon's depth says directly which list it joins.
3. **Off it goes.** At the end the chip is pointed at the far end of the table and follows the links by itself, far to near.

Objects (the hero, crates, enemies) and scenery go through different routines in stage 1 and meet in the same table.

## The scenery's secret: somebody already did the hard part

How does a machine of that age decide which of a level's thousands of polygons can be seen? It does not. The level's makers did it beforehand, on much bigger computers. The camera in these levels moves along a fixed path, and for every point of the path the disc carries a list of exactly the polygons visible from there, already ordered by distance. (To save space, most lists are stored as changes from the previous one. They are the 15.9 MB of "draw order lists" of chapter 8.)

That answers a question left open there. The lists hold **order and visibility**. The N64's depth buffer could replace the first but not the second, and without the second the console would have to draw, or at least examine, everything behind every hill. The lists stay.

It also explains what the routine does with the list. It walks it from the nearest polygon to the farthest, and for each:

- finds its corners: three or four numbers pointing into a table of corners packed in six bytes each (position relative to its piece of scenery, and a colour chosen from a palette);
- projects them, and drops the polygon if all its corners are past the same edge of the screen;
- works out its depth, and with it which list of the table it joins. In the usual mode a polygon may never land nearer than the one before it: the makers' order wins over the arithmetic;
- finds its texture. A texture can be animated (a series of pictures, chosen by a clock), and can exist in up to four sizes, the smaller ones for far away;
- writes the command.

## Effects are replaceable parts

The routine does not call its inner steps directly. It jumps to addresses kept in a block of parameters: one for "project a triangle", one for "colour a four-sided polygon", one for "join the table", and so on. A level with water plugs in versions that make some corners bob along a sine wave; a dark level, others.

That makes replacing it easier than it looks. Our routine reads the same addresses. If it knows them it does the work; for anything else it answers "not mine" and the translated routine runs as always. Effects could be added one at a time, and nothing was ever drawn wrong for lack of one.

The plain set and the water came first. Then the rest:

- **Glittering water**, in level files `02`, `04`, `0E` and `1C`.
- **Two lamps**, in `24` and `25`: each corner is lit by its distance to two lights. Only the lamps that reach a polygon's first corner count for that polygon; if none does, and no corner is marked, the original draws a plain black patch.
- **Darkness**, which the code knows how to draw but no level of any disc was seen asking for. It was written all the same and tested by forcing it on.

One mistake of the original had to be copied along with the rest: with lamps it stores a colour on top of its table of texture sizes, and then reads the table. The result is on the screen, so ours does it too.

## Ours

`runtime/world.c` began as about 200 lines of C (the effects add some more) for what the original does in some 1,000 instructions, and it produces **the same commands and the same table, word for word**. It is quicker for two reasons:

- It is written in the host's terms, instead of imitating another processor instruction by instruction.
- It remembers corners. Neighbouring polygons share them, and the original, short of memory, projects each again every time. Ours keeps the last thousand or so.

It is reached from the translated code: `tools/recomp.py` recognises the routine by its first instructions (so it works on any of the discs, wherever the routine sits) and adds one line there: if native routines are on, and this one can do the job, return.

The switch is `native_on`. Off, nothing changes: the reference session ends in the usual state. On, the state at the end is different even when the picture is the same, because the routine leaves different leftovers in registers and work memory, and takes no time on the game's clock. So the usual test cannot judge it. It needs one of its own.

## Both at once, and compare

With `R64_NATIVE=check` the trace program does this every time the game draws the scenery:

1. copy the whole memory;
2. run our routine, keep the result, put the memory back;
3. run the original;
4. compare the commands, the 2,048 entries of the table, and the place where the next command would go. Any different word is printed.

The original's result is the one kept, so the game goes on as if nothing had happened.

| Run | Times drawn | Left to the original | Different |
|---|---|---|---|
| USA, recorded session, 21,157 frames | 8,900 | 2 | 0 |
| USA, all 42 level files, automatic player | 140,685 | 38 | 0 |
| Europe, all 46 | 136,295 | 44 | 0 |
| Japan, all 42 | 148,433 | 26 | 0 |
| Japanese shop demo, all 14 | 40,799 | 13 | 0 |

Zero differences can also mean a test that does not look. So one digit was broken on purpose (the divisor that averages a triangle's depth, by one part in 1,365): 8,371 of the 8,900 drawings came out different, and the first report pointed at a link in the table.

What was still left to the original were empty lists (checked on the USA disc; on the others there are as few, but the reason was not printed). Since 25-12-2026 those are ours too, and the N64 build of the USA disc has no translated scenery at all: chapter 11, "Never left to the original", goes through each reason to give up.

The first run on the European disc was a lesson in what one disc can prove: nearly every drawing was different. Its picture is taller, so the bottom edge past which polygons are dropped is at 257 and not at 217. We had written 217 as a number, and on the USA disc it was never wrong. It is now read from the game's own instructions.

```sh
R64_NODRAW=1 R64_NATIVE=check build/pc/trace.exe <exe> <image> 999999 build/level1b.rec
```

## The shadow that landed on the screen

The picture from inside level 1 that chapter 6 was waiting for arrived, and the hero still stood on a dark square. The transparency was not to blame this time.

The hero's shadow is made in two steps. First the game draws him again as a flat silhouette, seen from below, **into a corner of video memory that is never shown**. Then it uses that corner as a texture, laid over the ground. On the original both steps are the same thing, drawing into video memory. Our console version sent every drawing command to the screen, so the texture was never made.

`gpu.c` now looks at where the game has told the chip to draw. If it is below the picture on display, the drawing is a texture in the making: the software version of the chip draws it into our copy of video memory, and the tiles made from that area are forgotten. The software drawing of triangles also got cheaper, since now it runs on the console: the test of which side of each edge a pixel lies on is carried along the row by additions instead of being worked out afresh. On the PC, video memory at five points of the reference session is identical before and after.

## A picture used again

The scene before level 1, two talking heads in front of a swirl, ended on the console in a mess: every second picture without the heads, and a dark diamond under them that turned black as the scene faded. On the PC it was right.

The scene is not drawn to the end. From some frame on, the game stops drawing the heads and the swirl and instead **reuses the picture it showed last**. Each new picture is made with seven commands: a copy of the whole picture on display into the one being drawn (a copy inside video memory), a dark see-through diamond in the middle, and four textured quadrilaterals whose texture is the picture on display, turned and a little smaller. Picture after picture, the last one twists into the middle and darkens: the whirl into the level.

On the original, pictures live in video memory like everything else, so this is ordinary drawing. On the console, our pictures are drawn by its own hardware into its own buffers, and the game's video memory never sees them. So the copy copied nothing (what the console's buffer held was whatever an older picture had left there: with three buffers and the game's two, one picture in two still had the heads) and the texture read a black part of video memory.

Now `n64/draw.c` remembers the last two pictures it finished, and which part of the game's video memory each stands for:

- **A copy** from one of them into the picture being drawn goes from buffer to buffer, after waiting for the hardware to finish what it was sent before.
- **A four-sided textured polygon** whose texture is one of them is drawn straight from that picture. Through our usual road it would have been a single tile: a quarter of the picture is 256 by 120 texels and a tile holds 32 by 32, so it was shrunk eight times, and the whirl came out in big blocks that, each picture sampling the last one again at the same coarse grid, hardly moved. Instead the polygon is cut into pieces of 32 by 32 texels, each loaded from the picture into the hardware's texture memory and drawn as two triangles; the corners of each piece come from the polygon's own corners (the four of the whirl are exact parallelograms). (It was thought that black texels were not drawn, and black pixels were given the see-through bit first. The first two games still do; the third did until 24-12-2026: see "The hole in the whirl".)
- **Any other primitive** textured with a picture would read black: since 21-12-2026 the console keeps no pictures in its copy of video memory (next section). Never seen: in the recorded sessions and the 42 level files only the whirl's quadrilaterals take a picture as their texture.

Also, a texture of direct colours (no palette) whose texels mostly carry no see-through mark is now drawn solid, as the original does with those texels and as was already done for textures with a palette. A copy from anywhere other than a picture (a texture copied onto the screen) is still not drawn: not seen so far.

## A photograph that is light

The publisher's logo in the opening is a photograph in pieces of 64 by 64 dots, some with 256 colours and some with colours written directly, and the game draws them with the mode that *adds* to what is behind. Over black, adding is the same as painting, and that is how the original shows it. Ours came out greyish, each piece with a tint of its own, and with teeth. Two shortcuts that are right for everything else met there:

- **A light has one colour.** The hardware's blender cannot add without running past white, so what adds is drawn with one colour for each piece of texture, and how much of it in each dot (chapter 6). That is what a glow is. A photograph of a globe is not.
- **A big patch is halved.** The hardware holds 4 KB of texture. 64 by 64 dots of 256 colours are that, and the palette wants half of the room, so the tile was made with every second dot.

Now that model does not go to the second processor with the other objects. It is drawn as commands, with a mark in a bit that says nothing (`PHOTOGRAPH`), and `n64/draw.c` cuts each triangle along the lines between tiles of 32 by 32 and paints every part in its own colours. Black dots are left out. It is told from the rest by what no other model of the game has: textures of direct colours that add. Big textures of 256 colours that add there are in some ten level files, over bright scenery, and painting those would put a picture where there should be a glow, so they stay as they were.

It had been wrong since the first ROM and no check said so: the opening was compared by how much of the picture is lit, and all of it was.

## Only the half of video memory that holds textures

The original's video memory is 1 MB: a grid of 1,024 by 512 pixels. On the console it was copied whole, and it was the largest thing in the program's memory after the game's own 2 MB, at a time when about 100 KB were left and the next step, a depth buffer, needs about 245 KB. But on the console the pictures are drawn by its own hardware into its own buffers, so much of that copy was never used. Before cutting it, what the game does with its video memory was measured on the PC (a counting version of `gpu.c`, run over `level1b.rec`, the author's second and third games, and the 42 level files, each the way the console runs it):

- **Pictures** take the top 240 rows: two of 512 by 240 side by side, the one shown and the one being drawn. Rows 240 to 255 are never written.
- **Textures and palettes** are uploaded into the bottom 256 rows, in blocks of 256 by 128 pixels (64 KB, one texture page of a level file) and a few small pieces; the eight blocks that fit there are all used, so these 512 KB are all texture.
- **Copies** inside video memory only ever go from one picture to the other (the whirl into a level, above).
- **Drawing into video memory** that is not a picture is only the hero's shadow, drawn into the texture rows (chapter 6).
- **Reading back** into main memory: four times in the author's third game, all from the texture rows.
- **A picture as a texture**: only the whirl's quadrilaterals, which are drawn straight from the console's own pictures.

So the console now keeps only rows 256 to 511 (`GPU_KEPT` in `runtime/r64.h`): `gpu.c` writes anything above them nowhere (and says so once) and reads it as black; `n64/draw.c` reads every row through `gpu_row`. The PC keeps all of it, as the original. Half a megabyte more for the rest of the program: a ROM built for playing has 587 KB free once the game runs instead of 75 (624 instead of 112 at the start), one built to start from a snapshot 524 instead of 12.

**Checked:** pictures of the console, before and after, sampled every 30 pictures (a sum of each, printed beside the count of lit pixels): identical from frame 2,995 to 6,457 of `level1b.rec` (the hub, the whirl and level 1, started from a snapshot) and from 16,152 to 16,392 of the author's third game (the screen to name a saved game). The same from power-on over the author's second game, with its card: 175 samples, frames 95 to 10,596 (talking heads, whirl, level 1 and on), all identical. The start-up screen still runs on a console without the Expansion Pak, where it now borrows only half a megabyte. On the PC, a version that keeps only the bottom half (forced on) ends the reference session with the same state as the whole one and the same bottom half of video memory; `make check` and `make test` as before. Speed, seconds per 60 frames, the same ROM before and after: level 1 (4,860-5,400) 2.21 and 2.21, the hub (3,180-3,360) 1.98 and 2.03, the name screen (16,200-16,380) 3.91 and 3.92. The hub's 3% is not explained by the change (nothing it does got slower there) and is under the 5% that where code falls in the cache can move a ROM by itself (chapter 6).

A trap on the way: the number of rows kept was first an `enum`, and `gpu.c` chose between its two versions with `#if GPU_KEPT`. The preprocessor knows nothing of enums and takes an unknown name as 0, so the console got the half-size array and the code for the whole one: every upload to the bottom half landed a quarter of a megabyte past the end of the array, on top of whatever came next. The hub came out with the sky in dark blocks and the hero in the wrong colours. A zone of zeros placed after the array on the PC, checked after every command, found the culprit in one run. It is a `#define` now.

**Not done: converting textures when they are uploaded, or when the cartridge is built.** What a block of texels means is decided by each primitive, not by the upload: the same bytes are read as 4-bit or 8-bit indices, through whichever palette the primitive names, and palettes are themselves rows of pixels. A converted copy would be at least as big as the 512 KB kept, and the tiles would still be made per primitive. What would save memory and time is the console's drawing chip loading a tile's texels straight from the kept rows (it can load a rectangle out of a wider picture), so that only palettes are converted and the 350 KB of tiles shrink to almost nothing. That needs the programs of the second processor that draw the scenery and the objects, which today load each tile as one block, to load rectangles instead.

**The screen to name a saved game** keeps the drawing chip busy 93% of the time with 16,000 texture loads per 60 frames (chapter 6). A log of every load there shows why: the letters take turns between a 64 by 32 tile of the font and its two 32 by 32 halves, and almost every letter (571 of 600 logged) comes after a list of objects, which the second processor draws with textures of its own, so the chip's texture memory has to be filled again. Tried: when a primitive needs a small tile that lies inside the big one already loaded, use the big one. Loads went down by 15% (16,073 to 13,604 per 60 frames), but the letters are light that adds, whose colour is worked out from the texels of the first primitive that needs each tile (`light_of`), so their colours changed slightly; and the screen did not get faster, because there the main processor sets the pace, not the drawing chip (3.9 s per 60 frames of game code; the chip is never waited for). Dropped. The loads after each list of objects would go if the second processor's programs told which tile they left loaded.

### A full shelf

Level file `05` converted some 3,500 pieces of texture a second, picture after picture, while nothing in video memory changed. The cache has room for 192 small tiles (32 by 32 texels of 4 bits) and 96 big ones. Counted on the console, a picture of that level needs up to 166 small ones and 53 big: they fit. So why make any again?

Because of what happened when a place was needed and none was free. The hardware draws behind the processor, so a tile used in this picture or in the last one may not be written over: as the camera moves, those of two pictures together pass 192. Then the program waited until everything sent was drawn, after which any place is safe to take, and went on taking them round and round, **any** of them: also the ones this picture had already asked for, which the next one was going to want again. Those had to be made again, in the places of others, and so on: some 150 tiles made again and one wait for the hardware in every picture, for as long as the level lasted. Nothing was wrong with the size of the shelf; it was emptied by hand each time.

Now, in `place` (`n64/draw.c`):

1. the next place, round and round, that neither this picture nor the last one has used, as before (since 25-12-2026 one taken by chance: chapter 6, "The heaviest moments");
2. for a small tile, if there is none, a big place in the same condition. The programs of the second processor find a small tile's palette right after its texels, whatever the place, so nothing else had to change;
3. if there is none there either, wait once, and take the ones of the last picture that this one has not asked for. No more waits in that picture;
4. only if one picture needs more than there are, what was done before.

Milliseconds per 60 frames, mean of six lines, the same ROM without and with it, and pieces converted in each line:

| Level file `05` | Before | After | Pieces before | Pieces after |
|---|---|---|---|---|
| from frame 6,000 | 2,583 | 1,908 | 45 to 4,450 | 7 to 53 |
| from frame 9,000 | 2,703 | 1,939 | 1,922 to 4,855 | 30 to 48 |

With the functions placed again after that day's merge (chapter 6) they are 1,595 and 1,613.

Tried first: taking always the one that had gone longest unused. It is what one would do by the book, and it is wrong here: when the tiles go round in the same order in every picture, the one longest unused is the next to be asked for (2,300 pieces a line instead of 3,700), and looking for it reads all 192 places each time.

Of eight other level files counted, the one that needs the most is `13`, 159 small tiles in a picture; none of them was in this trap at the moments looked at.

`n64/test_draw.c` had stopped compiling and compiles again. It now tests the third game's drawing (the lights of the first two have no reference there), knows the mode that doubles a texture's colours, and has a case for this: a picture that needs 172 small tiles, coming after others with tiles of their own, must make none again from the third time on.


## The objects

The hero, the crates and the enemies are drawn by another loop, replaced by `runtime/objects.c`. A model is a list of words, one per corner, that form strips and fans: each new corner makes a triangle with the two before it. The work is in the corners.

**Corners are packed, and there are many copies of them.** An animated model is not a skeleton that bends. It is a series of poses, and each pose holds the position of every corner: three bytes per corner, or a stream of bits with only the difference from one corner to the next. To look smoother than the number of poses allows, half of the time the game draws the middle point between two of them, so it unpacks both.

**Corners are used again.** The list can say "keep this corner in place 12" and later "the one in place 12". The original keeps it as it is in the model and projects it again at every use. Ours keeps it projected as well: over all the levels of the USA disc, 168.6 million projections for 306.2 million requests.

**Commands come in kinds.** Plain; with two depths, for models that must be in front of and behind something at once; the flat silhouette of the shadow; and two polished ones, where the model gives a direction instead of a colour and the light is worked out per triangle, with a white glint from a table. Three more kinds were left to the original at first, one call in 200; they were written later.

The comparison is the same as for the scenery:

| Run | Objects drawn | Left to the original | Different |
|---|---|---|---|
| USA, recorded session | 100,623 | 220 | 0 |
| USA, all 42 level files | 1,567,210 | 8,591 | 0 |
| Europe, recorded session | 50,954 | 199 | 0 |
| Japan, recorded start | 7,715 | not noted | 0 |

With one bit of one coordinate broken on purpose, 65,060 of some 100,000 objects came out different. The other level files of Europe and Japan have not been run. The loops for reflections in water, for models cut by the water, and for the unclipped flat mirror came later: see "Reflections in water" below.

## What it gained

First the scenery alone. Two ROMs from the same code, one built with the switch off (`EXTRA=-DNATIVE=0`), playing the same recording in the emulator. Time for 60 video frames, in milliseconds, standing in level 1:

| Video frame | The game's routine | Ours |
|---|---|---|
| 5,160 | 15,397 | 12,904 |
| 5,220 | 15,526 | 12,987 |
| 5,280 | 15,398 | 12,888 |

A sixth less. It was a third of the game's instructions there, so why not a third of the time? Because most of the time was never the game's: it is what we do with its commands afterwards, and that has not changed yet. (The emulator's clock can be trusted for this: the same ROM run alone and next to another emulator printed the same times to the millisecond.)

And the shadow now has the hero's shape.

Then the objects, on top of two other pieces of work that the profile asked for (a cheaper 3D coprocessor, chapter 3, and small savings in the clock, the sound and the way drawing lists are read). Same recording, same stretch of level 1, each row with all the ones above it:

| | Seconds per 60 video frames |
|---|---|
| Everything translated | 15.4 |
| Scenery by our code | 12.9 |
| Quick coprocessor | 11.1 |
| Small savings | 9.8 |
| Objects by our code | 8.7 |
| Our own commands for the console's chip (chapter 6) | 6.1 |
| Code and data placed by hand, no useless questions or waits (chapter 6), the short cut below | 4.2 |
| Corners projected with no extras (below) | 4.0 |
| Smaller translated code (chapter 6) | 3.7 |
| Needed | 1.0 |

The first try at the objects' row showed exactly the same times as the row before, to the millisecond. No change is worth exactly nothing: the ROM had been built with the translated code from before the change. The emulator repeats itself so well that two equal measurements mean two equal programs.

## A short cut for our own polygons

The commands were made only to be taken apart again: `n64/draw.c` read each one back, looked at all its texture coordinates to find which patch of which page it used, searched for that patch among the converted ones and worked out every colour. The routine that wrote the command knew most of that.

So on the N64 our two routines now hand each opaque textured polygon over before it goes into the list (`gpu_prepare`). Its words are rewritten in place with what the console wants: colours in its order, places in quarters of a pixel, coordinates inside the converted tile. Which tile it is gets remembered by the texture coordinates, since they come from a table and are the same picture after picture. When the list is sent, the words only have to be copied.

Two details made it fit:

- **Not one word more.** The game's buffer for commands has a size, and it is not ours to change. The tile's number travels in the top bytes of the colours, which an opaque polygon does not use.
- **The texture may change between writing and drawing.** The game uploads textures in between. A tile whose video memory changed is converted again at the last moment, and one whose place was given to another is recognised by a small counter, and not drawn.

The test on the PC (`n64/test_draw.c`) sends half of its random polygons this way and asks for the same words as the long road; it also keeps some for the next picture, and spoils textures in between. Three faults put in on purpose were caught.

It was worth less than expected: 1.4% of the time. Finding the tile again was cheap; the rest of the work only moved.

### Triangles in runs, and the hero's shadow

On 22-12-2026 a level had two kinds of picture: those with everything handed over as lists, and those where thousands of triangles still came as commands (reflections, cut models and the like: 3,000 to 10,000 every 60 frames in the stretch of `level1s.rec`). Each went to the second processor through its queue: 26 words and three headers, written one by one to memory that the cache does not cover. Counted on the console: some 2,500 of the processor's cycles for every triangle, the waits for room in the queue included.

The program that draws the scenery already knew how to take triangles from main memory: the objects', which the other program leaves there ready but for being moved, in chains. So now `n64/draw.c` leaves the commands' triangles in that same form (`run_add`, 48 bytes each, through the cache), and a run of them, however long, is one command of six words (`send_run`). Nothing changed in the second processor's program. It finds the chains through a table with one entry for each depth; here the table never changes, and says that at "depth" n there is the chain that begins at triangle n.

The rule that comes with it: a run is only on its way once it is sent, so whatever else goes to the hardware must send it first (`draw_flush`): the scenery's lists, fills, copies, the end of the picture, and any wait for the hardware. One case was easy to miss. Within a run a palette is loaded once, however many tiles share it, so if the game puts another one in the same place the run has to end there. `n64/test_draw.c` now draws every other picture this way and against the same reference, and fails if that line is taken out.

The profile gave another name away. `triangle`, 2.8% of the time, was not the console's drawing: it was the software graphics chip of the PC build, still drawing the hero's shadow in video memory, and with what goes with it 6% of the level. The figures below include a shorter way for that, which lasted a few hours: at the same time the shadow was being given to the drawing hardware ("Drawing the shadow on the console's graphics hardware", below), which is better, and is what stayed. What also stayed: forgetting the tiles made from a piece of video memory that changes looked at all 288 tiles, 48 bytes apart, three times a picture; their rows now sit together.

The two pieces of work met in one more rule: the triangles waiting in a run are always for the place the hardware draws in now. So the picture's run is sent before the hardware turns to the shadow's surface, and since that is the rule, the shadow's own few hundred triangles go as a run too, sent before it turns back (1,415 to 1,359 ms per 60 frames of level 1, one ROM each). The test makes shadows among the other triangles and stops if the place changes with a run waiting.

Milliseconds per 60 frames, `level1s.rec`, frames 14,940 to 15,300, the translated code pushed by five different amounts (chapter 6, "How much a measurement is worth"):

| Pushed by | 0 | 0x400 | 0xC00 | 0x1800 | 0x2800 | Mean |
|---|---|---|---|---|---|---|
| Before | 2,050 | 2,133 | 2,092 | 2,011 | 2,097 | 2,077 |
| After | 1,881 | 1,943 | 2,095 | 1,956 | 2,021 | 1,979 |

4.7% less on average; at one of the five nothing at all, where the hundred milliseconds saved in drawing were lost again to what fell on top of what in the caches. The pictures are the same: the sums of the 14 that the ROM prints on the way do not change. It takes 100 KB for two pictures' worth of 1,024 triangles; what does not fit goes through the queue as before (`EXTRA=-DNO_RUNS`: all of it).

## Asking only for what is needed

To project a corner our routines gave the original's coprocessor its command, imitated whole: the place on the screen and the depth, but also how much fog there is, a word of error flags, a queue of the last three corners and a dozen registers left as the real one leaves them. Ours read two numbers. `gte_point` in `gte.c` works out those two and nothing else, and sends the odd cases (a corner behind the camera, a number that does not fit) the long way.

The coprocessor's test compares it with the reference in 165,000 of its random situations, and the drawing of three discs still matches the original word for word. Inside level 1, 60 video frames went from 4.2 to 4.0 seconds: 5% for thirty lines.

## The second processor does the geometry

Up to here the main processor still turned and projected every corner, and the second one (the RSP) only worked out the edges of triangles. But turning and projecting is what that processor was made for: it does the same sum on eight numbers at once.

**What has to be decided every picture, and what does not.** A count over the recorded session and 42 levels: the scenery is some 200 to 650 polygons a picture, and only 1 to 4 of them were not in the picture before. A level shows a few thousand different ones in all. So everything about a polygon that does not depend on the camera is worked out once, when it first appears, and kept in a *record* of 64 bytes: its corners as they are in the level, its colours as the console wants them, its texture already converted, and where in it each corner falls.

What is left for the main processor is a list: which records, from far to near, and the place of each in the ordering table. It needs a depth for that, and takes that of the polygon's middle: one sum in place of four projections. Textures of several sizes have a record for each; water, and textures that move, get one for the occasion.

**What the RSP does with each** (`n64/rsp_scene.S`): bring the record from memory, turn the four corners together, project them, drop the polygon if it is outside the screen, load its texture if it is not the one already loaded, and hand the triangles over. While it works on one, the next is on its way. The division is the one step that cannot be done for four corners at once: the hardware gives an inverse good to nine bits, one at a time, and a round of Newton's method makes it good enough.

**Among the objects.** The commands of the objects stay in the game's table, and the scenery is no longer there. So whoever walks the table (`hw.c`) has to stop on the way: before the commands of one place in the table go out, the part of the scenery that lies behind it does.

**Finer than the original.** Places on the screen come out in quarters of a pixel, where the original cuts them to whole ones. Far scenery trembles less when the camera moves. (Since 27-12-2026 the player can have the whole pixels back: [chapter 15](15-options.md), "Shapes that tremble".)

How it was checked:

- The same list drawn on the PC in plain C (`runtime/scene_ref.h`, `R64_NATIVE=scene` in the trace) against the commands of `world.c`. At six moments of the session, at most 0.11% of the pixels differ: polygons that swap places because the depth of the middle is not exactly the average of the depths (since 21-12-2026 it is the game's own depth: see "Dark streaks in the water").
- Every level file of the USA disc, played by the automatic player: at the last picture at most 0.61% of the pixels differ. This is the check that found the one serious mistake. Lists were matched with the game's tables by turn, and entering some levels the game fills a table that it never draws; from then on all the scenery was missing. The recorded session never does that. Now each list is found by its table.
- The same picture from inside level 1 out of two ROMs, with and without: 1.3% of the pixels differ by more than 6 steps of 31, at the edges. The author looked at both and saw no difference.

Inside level 1, 60 video frames take 3.3 seconds instead of 3.75; the stretch of the session where it pays most, 0.95 instead of 1.66. (Measured with an option, `NO_SCENES`, that went back to the old way; taken out on 25-12-2026.)

**What it cost elsewhere.** The first ROM was 8% *slower* wherever there is no scenery at all, and the first explanation, one function that had fallen outside its place in the instruction cache, was wrong: with that corrected nothing changed. Comparing a profile of two ROMs function by function found the real ones. Making room for the new code had put `draw_prepare` on top of the objects, which call it all the time; the sound mixer had moved on top of its own unpacker; the busiest translated function had landed, by chance, on the start of every block; and the walk over the table looked for scenery at each of its 2,048 places. The first three are now placed by hand in `n64/code.ld`, and the search is made once per place that holds something. What is left is between 1% and 7%, depending on the scene.

### Dark streaks in the water

Playing level 1 on the console, the author saw some polygons in the water pits look darker or lighter than the rest. His own game, replayed on the PC, showed where that came from. Objects near water are drawn a second time, upside down, as their reflection, and the game puts those triangles in the ordering table itself. The water is drawn after them, half transparent, and covers them. The list described above put each polygon of the scenery at the depth of its middle, and one in six landed a place or two farther back than the game puts it. Some of the water was then drawn *before* the reflections beneath it, and those showed through as dark streaks. The PC drawing the console's lists (`R64_NATIVE=scene`) showed the same streaks, so it was the order and not the console's way of drawing.

Now each polygon gets its place the way the game works it out: the depths of its corners, added and scaled as the 3D coprocessor does. That depth needs no division, so it costs three multiplications a corner. Polygons that never move take their corners from their record, so the game's memory is not read again. Something else counted too: the game leaves out a polygon that is completely off the screen, and such a polygon does not count for the rule "never nearer than the one before". Telling whether it is off the screen seemed to need the division. It does not: "left of the screen" is "the projected x is below zero", and multiplying both sides by the depth gives a comparison of products. The division is done only when a corner is so near that the shortcut is unreliable. Of each polygon only the corners up to the first one found on the screen are looked at.

Checked with `tools/samepicture.py` over all 42 USA level files. The worst difference between the lists and the game's own commands was 0.62% of the pixels (level file `11`) and is now 0.12%; `11` is now 0.00%. The water pit of the author's game no longer shows the streaks; a few thin specks are left. They cost something: replaying the author's game on the console, 5% more time, in level 1 as much as at the water. The profile shows about 4% in the new work and in the function that picks textures for the waves. The rest is likely where the code fell in the instruction cache. Kept, because the picture is right now; the reflections themselves are native now (below), which wins back part of it.

### Choosing the polygons: what stays on the main processor

The RSP was idle three quarters of the time inside level 1 then (on 25-12-2026 it is busy 70% of it: chapter 6, "How busy each processor is"), and choosing the scenery's polygons for its lists (`hand_over` in `world.c`) looked like work it could take: the same few sums for every polygon. Before moving anything, each step was timed on the console itself (the processor's cycle counter read between the steps, added up over 60 video frames). Inside level 1 (frames 5,040 to 5,100 of the recorded session), in milliseconds of the 2,245 those frames took:

| Step | ms |
|---|---|
| Finding the polygon's record (the game's list, the table of known polygons) | 74 |
| Its depth, from its corners | 191 |
| Whether it is off the screen (only where it decides the order) | 26 |
| The record for its texture size, whether the texture is still loaded, records made again for water | 118 |
| Emptying the game's table for the objects | 14 |

The depth stood out: three multiplications a corner should not take a third of a millisecond per hundred polygons. A count on the PC said why. In level 1, 88% of the polygons have a texture in four sizes, the smaller ones for farther away. Such a polygon has one record per size, chosen by its depth, so its corners were never kept in a record of its own: every picture they were read again from the game's memory, a dozen instructions and often a cache miss per word. The entry that stands for the polygon as a whole has a record of 64 bytes that is never drawn; now it keeps the corners, and the depth reads them from there like that of any other polygon. The depth went from 191 to about 100 ms.

Keeping the records where the processor caches them, so that reading the corners would be quicker, was tried too: the depth took 133 ms instead. A few thousand records of 64 bytes go through a cache of 8 KB and push out what the rest of the program needed.

**Why the RSP does not take it.** The main processor needs the depth of each polygon in the same picture, for two things. It decides which record goes to the list (which size of the texture), and it decides the polygon's place in the game's table, and those places are what the walk over the drawing list (`hw.c`) uses to put the game's own commands (sprites, the hero's shadow) between the stretches of scenery. The RSP takes its work in order from one queue, which at that moment holds the drawing of the picture before and the sound. Asking it for the depths and waiting for the answer would mean waiting for all of that, and waiting on it has already been seen to lose the wake-up (chapter 6). To move the work, the RSP would have to pick the size of the texture itself, which needs the records of all four sizes made beforehand (four times the records: there is no memory for them), and split the list among the game's commands itself. At most it would save the depth and the off-screen test, about 130 ms of the 2,245 after the change above, and most of that cost is waiting for memory, which the RSP's transfers would have to pay too. Not done.

Measured with snapshots, the same ROM with and without the change, milliseconds per 60 video frames:

| | Without | With |
|---|---|---|
| Level 1 (frames 4,920 to 5,400, average) | 2,241 | 2,166 |
| Level hub (frames 3,240 to 3,360, average) | 1,825 | 1,832 |

3.4% less in level 1, which is what the timer says the depth gained. Nothing in the hub, where few polygons have textures of several sizes. Same memory left. The lists are the same as before: on the PC, `R64_NATIVE=scene` from frame 4,800 to the end of the session leaves video memory exactly as it did before the change, and `tools/samepicture.py` over the 42 USA level files still gives 0.12% at most.

### The same choice, with fewer trips to memory

On 22-12-2026 the profile gave this work, all its functions together, 14% of level 1 once more: 23,000 polygons every 60 frames at more than a thousand cycles each. The sums are some two hundred instructions. The rest was waiting: for the entry in the table of known polygons (16 bytes, in one of two places), for that of its texture's size (another place of the same table), and for the corners, three readings from the records, which are not kept in the cache. With memory to spare now, the table's entries went from 16 bytes to 32, and hold what makes most of those trips unnecessary:

- **The size it had in the last picture.** Nine in ten polygons have textures of several sizes, and in 60 frames only some 200 of 20,000 change from one to another. While it does not change, the polygon's own entry says which record to draw, and the other is not even looked at.
- **The sum of its corners instead of its corners.** The game's depth of a polygon is the sum of its corners' depths, each cut to a whole number. Cut at the end instead, the sum of the corners is one point, and turning one point costs a quarter of turning four. The two results differ by 3 at most, and the depth is then divided by 32, so nine times in ten both ends of that doubt fall in the same place of the table and there is nothing more to ask. In the tenth, unless the polygon is nearer than the last one anyway, the corners are fetched and it is done as before. For this to be exact no corner may be behind the camera, so the entry also keeps how far the farthest corner is from the middle.

One mistake is worth telling. An entry that belongs to a size counts as used when its polygon is, or its place would be given to somebody else. But a polygon out of the picture for a while loses that protection, and when it came back, first off the screen and then on it, it still believed its note: it drew a stranger. No picture of level 1 showed it. What did was comparing every list with the ones from before the change, polygon by polygon and record by record, on the PC: 1.98 million polygons in the session to level 1. With that mended 80 differ (corners of the water a few units away, where a polygon found no place in the table), and in level files `11`, `0A` and `03`, 16, 0 and 0 of 3.4 million.

Two smaller things on the same road: the walk over the game's drawing list goes over the empty places of the table, nine in ten, four instructions each, and asks for scenery once per place and not once per command; and the table is emptied four words at a time.

`hand_over` and what it calls to find the polygons went from 611 samples of the profile to 433, and the whole of `level1s.rec` with this, the new placement of the code (chapter 6) and the change of the clock, from a mean of 1,979 to 1,763 ms per 60 frames over five placements (1,733 to 1,824). It costs 64 KB.

Those figures are from the morning's program. Put together that afternoon with the reflections of `8003EC88` on the second processor and the shadow on the drawing hardware (below), level 1 takes a mean of 1,345 ms per 60 frames over five placements (1,324 to 1,370), where the same program without this section, without the runs and without the clock's change takes 1,534 (1,507 to 1,570).

The second game's routine shares `hand_over`, with two differences: its corners go four times as far, so their sums with the scenery's place may go round 16 bits, and of four corners it averages the last three. The short way takes that into account (an entry notes its highest corner, and each piece of scenery says up to which one nothing goes round) and is not used by the effects that need every corner's distance. In the three games the lists are the same as before, record by record: 1.95, 1.87 and 0.90 million polygons, 0 different.

### The effects too

Until 23-12-2026 only plain scenery and simple waves went to the second processor as a list. With any other effect the main processor turned every corner, worked out every colour and wrote every command, as in the first version of this chapter. In a level under water, or one lit by lamps, that and what follows from it was a third to a half of all the time.

**Which effects there are.** Counted on the PC over the 42 level files, ten seconds at each of two moments. Only two took the long road:

| Effect | Level files | Polygons in a picture's list |
|---|---|---|
| Glittering water, with a backdrop | `02`, `04`, `0E`, `1C` | 340 to 610 |
| Two lamps | `24`, `25` | 320 to 680 |

Every polygon in them had one texture that never changes: no series of pictures, no four sizes. So everything about such a polygon can be kept in its record for good, as with plain scenery. What changes is only where some corners are and how bright they are, and that comes from a few numbers.

**What goes where.**

- **In the record, for good:** the corners, the texture, and the colours as the level has them. Also two marks for each corner that say what it takes part in (does it move with the waves? does it shine?). A record is 64 bytes and all of them were taken, but places in the level are multiples of 4, so the two lowest bits of a corner's depth were always 0. The marks travel there.
- **In a block of 560 bytes for each picture** (`SceneEffect`): where the two lamps are, or the waves. A wave looks like a long sum for every corner, but which part of it a corner is in is a number from 0 to 63 and nothing else. The main processor works out those 64 cases once a picture, and a corner only has to look its own up.
- **In the second processor** (`n64/rsp_scene.S`): it moves the corners before turning them. Polygons outside the screen are dropped as before, and only for the others does it work out the colours. Both effects end in the same sum, "this colour, so far on its way to that one"; for the lamps the other colour is black.

The main processor still chooses the order, as for plain scenery. For a polygon that the waves move it uses the same table of 64, because the game orders by where the corners are after moving. The backdrop needed one more thing. The first piece of scenery goes behind everything, wherever it comes in the game's list, so its polygons are set aside and put in front of the list at the end, which is what is drawn first.

Plain waves (`0A`, `0C`, `0F`, `10`...) now go the same way. Before, each of their polygons that moved had a new record written in every picture.

**What the pictures caught.** Three mistakes that no number had shown:

- *A test that compared nothing.* The first comparison on the PC gave 0.00% of difference in every level, which looked perfect. To see whether the test could fail, the light was taken out on purpose, and it gave 0.00% again: a switch had left the new code out of the PC's program. If a test has never failed, make it fail once before believing it.
- *Shafts of light too bright.* A see-through polygon that adds light has a texture made for it, sometimes already doubled, and the new road doubled all of them again. Seen on the console beside the original.
- *Everything a little brighter.* The original cuts a colour to a whole number and then the console doubles it. Doubling first and cutting later is brighter by half a step on average: too little to see in one place, but 26% of the pixels were brighter than the original's where it had been 14%.

**How it was checked.** The PC draws the same lists with the same rules written in plain C (`runtime/scene_ref.h`), and its pictures were compared with those of the game's own code. In level `24`, whenever both had drawn the same moment, not one pixel was different. In `04` 0.23% were, nearly all by one step of 31. On the console the pictures are as far from the original's as the plain scenery's are: places fall in quarters of a pixel and not in whole ones, which shifts textures slightly (in `24` the mean distance goes from 0.26 to 0.43 steps of 31). To be sure that it was only that, a ROM was made that cuts places to whole pixels. In it whole polygons came out equal to the old road's, light and all, and the others were only shifted.

**What it gained.** Milliseconds per 60 frames (1,000 is full speed), mean of seven lines from 120 frames after each moment. The first column is the program as it was, the other two are both programs with their functions placed for them by the same tool (chapter 6, "Placed from what really happens"):

| Level file, frame | As it was | Before, placed again | After, placed again | |
|---|---|---|---|---|
| `02`, 6,000 | 1,696 | 1,747 | 1,425 | -18% |
| `02`, 9,000 | 2,145 | 2,205 | 1,737 | -21% |
| `04`, 9,000 | 2,034 | 2,081 | 1,404 | -33% |
| `1C`, 6,000 | 1,757 | 1,798 | 1,255 | -30% |
| `24`, 6,000 | 1,896 | 2,116 | 1,307 | -38% |
| `25`, 6,000 | 997 | 1,069 | 1,004 | at full speed |
| `0A`, 9,000 (waves) | 1,249 | 1,174 | 1,086 | -7% |
| `10`, 6,000 (waves) | 1,745 | 1,672 | 1,506 | -10% |
| `0F`, 9,000 (waves) | 1,225 | 1,207 | 1,186 | -2% |
| Level 1 (`level1s.rec`) | 999 | 998 | 996 | the same |

In `24` six of the seven lines are at full speed, and the seventh, 3.2 seconds with or without this, is something else.

How far to trust the last column: eight level files that never ask for this scenery at all (`05`, `0D`, `13`, `17`, `19`, `1F`, `21`, `27`) also came out 6 to 10% faster, so that much can be the luck of the placement alone. The levels with waves are within it; for them the profile would have to say how much is real. No level file measured was slower by more than 0.3%.

`02` was hoped to lose a third and does not. What it has left is the surface of the sea, which the game draws with other routines of its own that still go corner by corner and command by command: about a third of a second of every one and a half.

**It has to be placed again.** The routine that makes the lists outgrew the place it had in `n64/code_usa.ld`. Everything after it then moves on by 16 KB at a time, and until `tools/cachetrace/again.sh` is run there are 64 KB of memory less (384 KB left and not 448) and levels with waves lose up to 2%.

**What is left.** The program for the second processor takes 3,888 of its 4,096 bytes, so there is room for some 50 instructions more; its working memory is just over half full. Darkness, which no level has been seen asking for, stays on the long road, and so do the second game's lamps and flashes: the program for the first two games is another, without any of this. One detail is not imitated in the lists. With lamps the original spoils a piece of its table of texture sizes (above), which would change the size of some textures; no polygon of those two levels has more than one size.

## The objects too

The scenery went to the second processor because its polygons never change. The objects' corners change with every step of an animation, each object has its own turn and place, and a picture has many. So first, a count over the recorded session (10,039 pictures):

| | Per picture, on average | At most |
|---|---|---|
| Objects | 9.2 | 30 |
| Triangles in their lists | 919 | 4,709 |
| Triangles drawn | 473 | 3,500 |

Half of the triangles are dropped, nearly all for facing away. But the number that decided the design is another: in the whole session there are only **248 models and 896 poses**. A level has between 5 and 94 models. What looked like something always new is a small set that comes back.

**What is kept.** A model's list is walked once, and its triangles are kept with their colours as the console wants them. A pose is unpacked once. Both live in one piece of 192 KB that is given out round and round, and what is older than half a turn is made again. Per object and picture the main processor only looks whether its textures are still there, adds up its colours to see whether they changed, and writes a block of 112 bytes: which model, which poses, where.

**What the RSP does** comes in two halves, because an object's triangles do not go out in the order of its list: each has its own place in the picture's table, among the scenery and the other objects.

1. `n64/rsp_object.S`: middle point of the two poses, turn and project the corners eight at a time, drop what faces away, work out the place from the average depth, mix in the fog, and hang each triangle, ready to draw, from its place in a second table of our own.
2. `n64/rsp_scene.S`, which already walked the scenery from far to near, takes in each place first the objects' triangles and then the scenery.

Left to the old way: the flat shadow, the polished kinds (until 24-12-2026: "The objects that were left", below), and whatever does not fit in memory (models of more than 448 corners too, at first: see "A model too big for the RSP" below). In the recorded session 84,394 objects go the new way and 4,733 that could have gone do not.

How it was checked:

- `R64_NATIVE=objects` in the trace draws the same lists on the PC in plain C (`runtime/scene_ref.h`), against the commands of `objects.c`. Seven moments of the session: at most 0.12% of the pixels differ, the same as with the scenery alone.
- `tools/samepicture.py` does it for every level file, played by the automatic player. At most 0.62%, in level file `11`; the next is 0.12%.
- Pictures out of two ROMs, with and without, at four moments (opening, title, level 1): at most 0.27% of the pixels differ by more than 6 steps of 31.

Two mistakes are worth telling. **The sky went black** in seven level files, up to 40% of the picture. The obvious suspect was a colour that changes by itself, and the sum of the colours was added for that; the picture stayed black (the sum stays, as a safeguard). The sky is an object in the farthest place of the table, the same place where the order to clear the screen travels: ours was drawn first and then wiped. And **a crate with a question mark lost it** in the ROM only: two crates of one picture share the model and not the texture, and the second was written over the first before the RSP had read it. The PC's version draws at once, so it could not show it.

Time for 60 video frames, the same code with and without (an option of then, `NO_OBJECTS`), in milliseconds:

| Stretch of the session | Without | With | |
|---|---|---|---|
| Level 1 (frames 4,800 to 5,400) | 3,334 | 2,734 | 18% less |
| Opening and title (600 to 1,560) | 1,948 | 1,842 | 5% less |

A second pair of eyes built its own two ROMs, with one more line of code, and found the same gain in level 1 but none in the opening (1,827 with, 1,820 without): that 5% was other code falling in better places of the cache, not ours. In five other levels it is between 13 and 29% less. Giving the new functions a place of their own in `n64/code.ld` was tried twice and made the opening 6% slower, so they have none.

**What the PC could not see.** Level files `23`, `04` and `11` in the ROM showed lightning and glows at half their strength. A light, for this console, is a colour at its brightest plus a fourth value that says how much of it to add; fog was being mixed into both, so it dimmed every light twice. Now each texture says whether its fog may touch the colour. The PC's drawing does not split light that way, so no comparison made there could have found it: somebody had to look at the ROM in other levels.

**Where it did nothing, and why.** At first, in 12 of the 42 level files no object went the new way, nor in the scene where a huge head talks before a level: the objects need a list, the scenery made it, and there either the scenery uses effects that are not handed over or there is no scenery at all. Nothing in the idea asks for that. Now the first object of a picture that finds no list starts an empty one.

That brought three things to light, all found by playing every level file on the PC with both ways of drawing:

- **The sky over the hills.** In the levels with planes the far hills go as commands and the sky as an object, both in the farthest place of the table. The objects of a place were drawn after its commands (so that the order to clear the screen would not wipe the sky), and the sky covered the hills. Now each list remembers which command was first in that place when its last object was handed over: what came later is drawn before the objects, what was already there, after. That is the order the game asked for.
- **A model half prepared.** A model seen for the first time in a picture with no room left was noted down as known, without its triangles. The next picture believed the note and read whatever there was. This one had been there from the start; it took pictures with many objects to show it.
- **Too many triangles.** A picture could hold 1,536 triangles of objects, and the reference session needs 1,743 at one point, the most seen anywhere. Now 1,792 fit, for 24 KB more.

Milliseconds per 60 video frames, before and after, in ares:

| | Before | After |
|---|---|---|
| Opening and title (frames 600 to 1,560) | 1,517 | 1,191 |
| The talking head (3,900 to 4,560) | 2,188 | 1,955 |
| Level 1 (4,800 to 5,400) | 2,354 | 2,268 |
| The whole session up to 5,400 | 2,450 | 2,271 |

In two of those 12 level files, `0D` and `1C`, played by the automatic player, only 2.5%, and in some stretches of `0D` it is up to 3% slower: scenery as commands and objects as lists take turns, and each turn sets the drawing hardware up again (12,800 changes of mode per 60 frames instead of 2,900). Handing over the scenery of those levels is what is left there.

After it, the last pictures of all 42 level files drawn both ways on the PC differ by 0.62% of the pixels at most. Two pictures out of ROMs with and without objects on the RSP (the talking head and `0D`): 0.56% and 0.30% of the pixels differ by more than 6 steps of 31, all of them on edges, where the RSP places corners to a quarter of a pixel.

**A model too big for the RSP.** In the scene with the huge talking head nothing was gained: the head has more corners than the 448 the RSP has room for in its 4 KB of memory, so it went the old way, and it is nearly all there is in the picture. Now a model like that is cut in parts when it is first seen, each part a run of consecutive triangles whose corners lie within 448 of each other, and each part is handed over as if it were an object: same poses, read from its own first corner on. Up to 6 parts; the biggest model of the 42 level files needs 6 (735 triangles, 829 corners).

The first ROM made that way stopped with an error of the drawing hardware, though every check on the PC passed. The RSP reads from the console's memory only from addresses that are multiples of 8, a triangle of ours takes 20 bytes, and a part that began at an odd triangle began at an address that is not. Parts now begin at even triangles, and the PC's reference stops if it is ever given an address the RSP could not read: that check found the mistake at once when run against the first version.

Room was made too: a picture may hold 2,816 triangles of objects, of which 2,176 drawn (the rest face away or fall outside: at least one in four, measured over all 42 level files, where the most drawn in one picture is 2,076). (Since 25-12-2026, with the hero's shadow among them, 3,072 and 2,400.)

| Milliseconds per 60 video frames | Before | After |
|---|---|---|
| The talking head (3,900 to 4,560) | 1,954 | 889 |
| Opening and title (600 to 1,560) | 1,190 | 1,198 |
| Level 1 (4,800 to 5,400) | 2,268 | 2,265 |
| The whole session up to 5,400 | 2,271 | 2,086 |

The picture of that scene out of the old and the new ROM: no pixel differs by more than 6 steps of 31. All 42 level files on the PC, both ways of drawing: 0.62% at most, as before.

It nearly cost 100 KB of memory for 9 KB of tables: the game's own memory has to begin at a multiple of 64 KB, and those 9 KB pushed it over one. A table of messages already printed, four times longer than it needed to be, paid for it; 104 KB are left at the worst moment of the session.

Not checked: a real console, and most levels in the ROM.

## Reflections in water

Some levels have water you can see into: the hero and the crates near it show upside down in it, and an object standing in it looks darker below the surface. The console has no mirrors. The game draws every object near the water a second time, flipped about the water's height, and cuts the triangles where they cross the surface, so that the part above and the part below can look different.

It does that with two more copies of the object loop (`8003FC88` and `8003DC88` on the USA disc), entered from a few short routines that set them up. Per triangle, the first one:

1. fetches the three corners. They may come **turned** first by a matrix the preparation leaves in the coprocessor (in the place meant for the light), so that "up" is one coordinate and the water is simply a height;
2. projects them twice: as they are, and **mirrored** (height becomes twice the water's height minus height);
3. for each of the two, looks at which corners are above and which below the water. If all are on one side, the triangle goes whole. If not, it finds the two points where edges cross the surface (a division per point: how far along the edge, and the same share of the colour and of the texture place), projects them, and sends **three pieces**: the corner alone on its side makes one triangle with the two crossings, and the other two corners make a four-sided shape, sent as two triangles;
4. before each piece, a routine chosen by the preparation decides what to do with it, by the side of the water its first corner is on: darker (the colours shifted down), dropped on one side, or darker by a quarter and moved three pixels to the right (a ripple).

The second loop does the same without the mirrored drawing: an object standing in the water, cut at its surface.

`runtime/objects.c` does both (`reflect_or_cut`), reached from the places that jump into the loops (`is_reflection` and `is_cut` in `tools/recomp.py`). Two things had to be copied exactly, because the commands must be the same word for word:

- **The coprocessor's queue.** The original keeps the last three corners on the screen inside the coprocessor and swaps the mirrored set in and out of it. The "ripple" routine moves the corners three pixels *inside that queue*, so the next triangles of the strip, which share two corners with this one, inherit the move, except when the triangle was cut, because cutting puts the queue back as it was. Ours keeps the queue the same way instead of working out the corners afresh.
- **The division.** The game divides with the processor's integer division; division by zero and the one quotient that does not fit give what the processor gives.

Checked with `R64_NATIVE=check` (both run at every call, commands, table and scratchpad compared):

| Run | Reflections | Cut objects | Different |
|---|---|---|---|
| USA, `level1b.rec` | 1,406 | 19 | 0 |
| USA, a person's game to the end of a water level (compared from frame 9,300 to 10,300) | 1,257 | 19 | 0 |
| USA, all 42 level files | 18,354 | 17,695 | 0 |

The first version differed in 281 of 281 calls: one routine darkens what is under the water only in the mirrored drawing, and it learns which drawing it is in from a word the loop writes (scratchpad `0x6C`), not from its arguments.

A trap for checking: the check runs the original as well, and the original takes time, so a game recorded with our routines on (as the N64 plays) goes another way from the first check on. The person's game never reached the water pit under `R64_NATIVE=check`. `R64_CHECK_FROM=<frame>` starts comparing at that frame, and the game stays in step up to there.

On the N64 the memory was the hard part. The new code first pushed the game's own memory over a 64 KB step and left 40 KB free instead of 104. The reflection code is compiled for size (`SMALL` in `objects.c`), and so are a few routines that run once per model; the corners are turned by the coprocessor itself instead of by our own multiplication; the cut is a table of pieces instead of three copies of the same code; and each translated function calls the native from one place. Now 104 KB are free again, as before.

Measured in the emulator, unthrottled, with the same person's game in the ROM, seconds per 60 frames (without the change, with it):

| Stretch | Without | With |
|---|---|---|
| Frames 4,980 to 5,280 | 3.22 | 2.51 |
| Frames 5,880 to 6,360 | 3.16 | 2.78 |
| Frames 9,600 to 10,320 (a water level) | 1.71 | 1.77 |
| Whole game, 10,320 frames | 2.09 | 2.08 |

Two stretches gain a lot, and the water level loses 3%. A loss that small may be no more than where code and data fall in the console's caches (chapter 6), and it was not looked into: the build that measures where the time goes no longer had the memory to start.

### Cut by the second processor

A robot (`runtime/main_explore.c`) that plays level 1 to its end showed what the first minute hides: past the middle there is water, and there a second of the game took up to two on the console. A fifth of that was the routine above, on the main processor, while the objects with nothing to cut had long gone to the second one (`n64/rsp_object.S`).

What the game asks for was counted first, over that game and the level files with water (`0A`, `0C`, `0F`, `10`): of the four routines that decide what happens to a piece, the reflections use only one in those games, "drop what is on the other side". So nothing is ever drawn in three pieces there: of a triangle that crosses the surface only one side is seen, one triangle or a four-sided shape.

Such an object is now handed over twice, like the flat mirror's (next section): upside down, with its colours darkened, and as it is; both times with the height of the water and the order to keep what is above it. The second processor turns and projects each corner as always and also notes how high it is, still in the model's own upright. A triangle with all its corners on the wrong side is dropped; one that crosses is cut **on the screen**: for each edge that crosses, the share of the way at which it does comes from the two heights, and with that share go the place, the colour and the coordinate in the texture. One triangle or two come out, with the diagonal that the game would have chosen.

What still goes the old way: corners turned by a matrix first (2 to 10% of the cases in those levels; until 24-12-2026: "Few calls, many triangles", below), the ripple and the other routines, objects cut without a reflection, and models in parts of more than 296 corners (the heights live where the corners beyond that would be).

It is not the same to the last pixel. The game cuts in space and projects the new corner; here the corner is found between two projected ones, so within a triangle that goes away from the viewer it falls a little to one side. And the game darkens the new corners, while here the darkening came first. `tools/samepicture.py`, the lists against the commands: `0A`, `0B`, `0C` and `3B` 0.00%, `1D` 0.01%, `10` 0.09%, and `0F`, all water, 1.12% of the pixels, over the 1% at which that tool complains (0.40% before). Looked at side by side: only the faint reflections change, most by one step of colour, 332 pixels of 245,760 by more than 40 of 255. Working out the share with the depth taken into account made no difference, and was taken out again.

**Painted once is enough.** With that in place, the same second still spent 100 ms preparing models that had been prepared already. The darkened copy of a model's triangles was made again for each object after the first that used the same model in a picture (a row of crates, a line of fruit): a precaution copied from the case where the textures change in between, which has a check of its own. Without it, in 640 frames there, models painted went from 606 to 76, and the memory given out to them from 1,856 KB to 856.

Milliseconds per 60 frames on the console, in the slowest stretch of the robot's game:

| Until frame | Before | Cut by the second processor | Placement made again | Painted once |
|---|---|---|---|---|
| 19,020 | 1,901 | 1,649 | 1,448 | 1,346 |
| 19,080 | 1,929 | 1,540 | 1,340 | 1,257 |
| 19,140 | 2,133 | 1,824 | 1,622 | 1,535 |
| 19,200 | 1,591 | 1,482 | 1,261 | 1,190 |
| 19,260 | 1,560 | 1,547 | 1,294 | 1,269 |
| 19,320 | 1,283 | 1,291 | 1,111 | 1,110 |
| 19,380 | 1,366 | 1,366 | 1,178 | 1,175 |
| 19,440 | 1,578 | 1,374 | 1,192 | 1,195 |
| 19,500 | 1,649 | 1,411 | 1,220 | 1,223 |

("Placement": chapter 6, "Placed from what really happens". The program had changed under it with the last merge, and the old order left holes: making it again also gave back 128 KB.) Of the 1,521 ms left in the worst second, 300 are pages being unpacked while playing and 145 the choice of the scenery's polygons; nothing else passes 41.

**The missing corner of a beach (25-12-2026).** In a level on the sea the sand went black at the bottom of the screen, nearest the camera. The PSX's graphics chip draws no triangle over 1,023 pixels wide or 511 tall, and `rsp_object.S` keeps that rule. But it asked before cutting at the water, and the original's chip only ever sees what is left after the cut: a triangle of beach that goes on far under the sea was 686 lines tall, and a small part of it was over the water. Now one that crosses the water is not asked. (What is left of it is not measured again: something the original leaves out for its size could show here. Not seen.) Reading that code showed another mistake: the note "this one is being cut" was written for every object, and in one that is not cut its place in memory is the depth of corners 340 and 341, so a big model could have a triangle in the wrong order.

### The third loop: a flat mirror (`8003EC88`)

A third copy of the object loop sits `0x1000` bytes before the water reflection (`8003EC88` on the USA disc), reached from `8003F360` when the mirror plane lies above its far threshold (both two-pose models and one-pose models jumping in at `8003F354`). Unlike the water reflection, it does not cut triangles along the surface. For every triangle it draws two passes:

1. **Mirrored**, with every corner's vertical coordinate reflected about the height stored in scratchpad `0x138`, the front/back flag flipped, the depth base at `0xF8`, and every corner colour shifted right and masked by the values at `0x128` and `0x12C` (half brightness in level 1, quarter brightness in some other levels).
2. **As it is**, with the original colours and the depth base at `0xF4`.

It was the hidden cause of `f_8003D2C0` sitting at the top of the level 1 profile (4.2% at frame 15,000 of `build/level1s.rec`): `tools/recomp.py` hooked only `8003FC88` and `8003DC88`, so the loop ran translated and interleaved CPU-projected triangles with the RSP's scenery.

`runtime/objects.c` now handles it (`native_mirror` / `mirror_floor`), hooked from `tools/recomp.py` (`is_mirror`, excluding the loop's own back-edge). On the PC reference path it reproduces both passes word for word. When `object_hooks.draw` is present (on the N64, and under `R64_NATIVE=objects` on the PC), both passes go straight to the existing `n64/rsp_object.S` with no change to its microcode: reflecting `y` about `L` before the rotation is the same as negating the middle column of the rotation matrix and subtracting `L` from the model's `y` origin, and the darkened pass gets its own prepared triangle buffer (`faces_m`) with the shifted and masked colours. Any case the RSP path cannot represent (a fractional `L`, an origin or matrix entry that would overflow 16 bits, or no room left in the frame's object ring) falls back cleanly to the C loop.

Checked on the USA disc:

- `R64_NATIVE=check` (mirror loop checked against the original, with `native_world` and `natives.c` bypassed for speed): 442 calls in `build/level1s.rec` from `frame14820-n64.snap` (frames 14,820–17,000), 0 left, 0 different; across the 7 of 42 USA level files that enter `8003EC88` with the automatic player (`0A`: 47, `0B`: 1,273, `0C`: 618, `0F`: 4,318, `10`: 904, `1D`: 7, `3B`: 47), 7,214 calls, 0 left, 0 different (including plain-byte poses and quarter-brightness shifts).
- Broken on purpose (`shift + 1` instead of `shift`): caught immediately at frame 14,958 (`30034141` against the original `30070707`).
- `make check IMAGE=usa.bin REC=build/level1s.rec` ends in `8B5E649D93B2ECAC` in both engines; `make test` passes.
- `tools/samepicture.py` (`way=objects` vs `way=1`) across the 7 levels that use it: `0F` 0.40%, `10` 0.11%, `0B` 0.01%, and `0A`, `0C`, `1D`, `3B` 0.00%.

On the console (ares, built identically from `frame14820-n64.snap` and `build/level1s.rec` against `HEAD`), milliseconds per 60 frames:

| Frame | Before | After | Difference |
|---|---|---|---|
| 14,880 (caches filling) | 1,884 | 1,877 | -7 (-0.4%) |
| 14,940 | 2,427 | 1,819 | -608 (-25.1%) |
| 15,000 | 2,873 | 1,765 | -1,108 (-38.6%) |
| 15,060 | 2,319 | 1,815 | -504 (-21.7%) |
| 15,120 | 2,119 | 1,733 | -386 (-18.2%) |
| 15,180 | 2,709 | 1,590 | -1,119 (-41.3%) |
| 15,240 | 2,014 | 1,529 | -485 (-24.1%) |
| 15,300 | 1,523 | 1,522 | -1 (-0.1%) |
| **Mean (14,940–15,300)** | **2,283.4** | **1,681.9** | **-601.6 (-26.3%)** |

On frame 15,180, where the mirror runs every game frame, removing the CPU-emitted triangles also stopped the drawing chip from thrashing between commands and RSP lists: mode changes dropped from 1,534 to 245 (-84%), texture loads from 613 to 216 (-65%), and drawing overhead from 233 ms to 60 ms (-74%). On frames 15,300 and 15,360, where the loop did not run, times were virtually identical (1,523 vs 1,522 ms, and 1,346 vs 1,346 ms), confirming there was no cache-placement drift. Five of the ten sampled pictures (`7410`, `7530`, `7620`, `7650`, `7680`) matched bit for bit; the other five, taken while the mirror was active, differed by 1 to 12 lit pixels out of 122,880 from quarter-pixel placement on the RSP. Free memory stayed at 488 KB (`text` +3,136 bytes, `data` +8, `bss` +4,104; `n64layout.py` clean).

### The hero's shadow from the cache

With the flat mirror moved to the second processor, a fresh N64 profile of level 1 (at frame 15,000 of `build/level1s.rec`, 5,354 samples) showed the old suspected loops gone (`8003D0FC`, `8003E0B8` and `80040A9C` at 0.00%, `8003D2C0` at 0.07%). The largest remaining drawing cost was no longer translated code at all, but the hero's shadow (`SILHOUETTE`): it was 100% of the objects still taking the CPU path in `runtime/objects.c` (995 calls, 219,209 triangles drawn from frame 14,820 to 17,000) and about 12.3% of all N64 CPU time once the software graphics chip's `triangle` (3.1%) and `fill` (1.2%) were included. Across all 42 USA level files played by `tools/autoplay.py` (8,000 frames), 803,419 of 925,679 object calls (86.8%) already went to the RSP and only 3,775 (0.4%) fell back to translated code (`+7700` in levels `03` and `13`, `-356` in `04` and `27`, `+11796` in `13` and `1F`); almost all of the remaining 43.4 million CPU-path triangles were shadows (plus the shiny objects in level `03`).

Every shadow model and pose is already unpacked and cached in `object_hooks.memory` by the RSP path of the hero's normal drawing pass (995 of 995 hits in level 1). `sil_draw` in `runtime/objects.c` takes that fast path when `SILHOUETTE` runs with `object_hooks.draw` set and the model and poses are fresh: it reads the already-unpacked coordinates directly from the block layout, unifies one-pose and two-pose decoding (pointing the second pose at the first when there is only one), skips colours and textures completely, keeps the ordering-table head in a local variable, and writes the four-word flat-triangle packets straight into the output buffer. The temporary screen-coordinate array lives on the stack marked uninitialised (skipping the compiler's automatic pattern fill on every shadow) and the model check reads the first list word directly, so `.bss` does not grow by a single byte and free memory stays at 616 KB.

Checked on the USA disc against the MIPS interpreter, word for word: 816 of 816 shadows in level 1 (from `frame14820-n64.snap`) with 0 differences (and an earlier version checked 16,861 shadows across level 1 and nine heavy levels: `02`, `03`, `06`, `07`, `0F`, `11`, `14`, `20`, `28`, 0 differences). Breaking one bit of a projected coordinate was caught on the first shadow. On the N64 (`ares`, `frame14820-n64.snap`, `build/level1s.rec`), the seven-window mean for frames 14,940–15,300 dropped from 1,725.1 ms to 1,653.3 ms (-71.9 ms, -4.2%) with all 14 sampled pictures identical bit for bit and 616 KB left free. (An inline version with a static array reached 1,625.7 ms, -99.4 ms, but pushed `.bss` across a 64 KB alignment boundary down to 552 KB free; placing `sil_draw` in `group 2` of `n64/code.ld` without colliding with `native_objects` is left for a follow-up.)

### Faster shadow rasterisation

The other third of the shadow's time lived inside the software graphics chip (`runtime/gpu.c`), which clears the shadow box with `fill` (1.2% of N64 CPU time) and draws its flat opaque triangles with `flat_triangle` (inside `triangle`, 3.1%). Two small changes sped up both without changing a single pixel:

- `flat_triangle` separates the common opaque, unmasked case so the colour and edge steps are hoisted out of the inner loops and the per-pixel blending/mask check is gone. (An earlier edge-tracking variant added more branches, ran slower on the N64, and was dropped.)
- `fill` uses `memset` for black rows and 32-bit stores for non-black rows whenever the rectangle stays within the 1,024-pixel row width (`x0` and `w` are already multiples of 16 pixels, and both `gpu_kept` and `spare` are 8-byte aligned).

Verified with `make test` (`test_gpu`: 10,920 checks), `make check` (`8B5E649D93B2ECAC`), and a byte-for-byte comparison of video memory on PC (identical, `AAF4FB29B4062738`, frames 14,820–17,000 with `R64_NATIVE=objects`). On the N64 (`ares`, `frame14820-n64.snap`, `build/level1s.rec`), on top of `sil_draw`, the frames 14,940–15,300 mean dropped from 1,653.3 ms to 1,602.0 ms (-51.3 ms, -3.1%; **-123.1 ms, -7.1%** combined against 1,725.1 ms), reaching -81 to -89 ms in frames 15,480–15,600 and only -22 ms at frame 15,900 where little shadow drawing happens. Free memory stayed at 616 KB, all 14 sampled picture sums matched bit for bit, and dumped frame 15,001 (`sum 3B23822A`) had 0 different pixels out of 122,880 (`512x240`), inspected visually.

### Drawing the shadow on the console's graphics hardware

Even after `sil_draw` and the faster `flat_triangle` and `fill`, a fresh N64 profile of level 1 (`-DPROFILE=15000`, 4,939 samples) showed the shadow still costing roughly 8–10% of CPU time — well above the threshold for moving it to the console's graphics hardware: `triangle` in `gpu.c` (3.89%, 192 samples), `convert` in `draw.c` (2.17%, 107 samples; ~30 of the 43 tiles converted per 60 frames were the shadow taking the slow shrunk loop), `draw_written` (1.54%, 76 samples; each shadow fill and clip change scanned all 288 tile entries, 13.8 KB, thrashing the 8 KB data cache), `memset` from `fill` (1.09%, 54 samples; clearing the 8 KB shadow box), and `sil_draw` (0.93%, 46 samples).

Probing the actual shadow commands in level 1 (frames 14,820–17,000) and five other USA level files (`02`, `03`, `0F`, `11`, `20`) also corrected an earlier assumption: of 219,204 shadow triangles in level 1, 5,197 had zero area, all 214,007 remaining triangles fell **inside** the clip box, and **zero** fell outside (so an early clip-box exit in `triangle()` would not have fired for the shadow). Across all six levels every shadow followed the same pattern: a black `64x64` fill aligned to 64 pixels in the texture half of video memory (`(256, 448)` in most levels, `(0, 320)` in `11`, `(512, 320)` in `03`), opaque flat triangles of colour `0x20204088` (`0x1111` in 15-bit pixels, which doubles as four 4-bit texels of palette index `1`), and two subtract-blended `0x2E` textured quads sampling that `256x64` 4-bit region with a palette whose entry `1` is near-white and marked semi-transparent (`FBDE`). Under the old tile path, shrinking `u=0..255` by four (`s=2`) shrank `v` by four as well, compressing the shadow vertically into 16 rows.

Because the RDP natively supports 8-bit intensity (`FMT_I8`) render targets and a `64x64` `FMT_I8` buffer is exactly 4,096 bytes (one full TMEM), `runtime/gpu.c` now passes matching `64x64` shadow fills and `0x20204088` triangles through a `gpu_shadow` hook to `n64/draw.c` (`draw_shadow`), bypassing `gpu_written`, software rasterisation, and `convert`. When command `0xE3` returns clipping to the screen (or on `draw_command`/`draw_begin`), `shadow_end` switches the render target back to the main framebuffer. When a `0x2E` quad samples the valid shadow box, `from_shadow` loads the 4 KB `FMT_I8` surface with a single `LOAD_BLOCK` and draws it with `mode 14` (`TEX_SHADE`, `MULTIPLY`, `alphacompare(1)`, `TLUT_NONE`) and the palette entry's brightness multiplied by `paint()`'s double scaling for subtract-blended textures. Any upload overlapping the shadow box clears `sh_valid` in `draw_written`, and anything that does not match falls back to the software path. To limit ROM growth on the N64, the rarely-used software rasteriser in `gpu.c` is marked `SOFT` (`-Os` under `R64_SMALL`) and `shadow_end` calls `__rdpq_set_scissor` directly without the macro's assert strings.

On the N64 (`ares`, `frame14820-n64.snap`, `build/level1s.rec`), tile conversions fell from 40–43 per 60 frames to 0–11 (0 in frames 15,120–15,300), and the frames 14,940–15,300 mean dropped from 1,602.0 ms to **1,487.7 ms** (-114.3 ms, -7.1%; **-237.4 ms, -13.8%** combined against 1,725.1 ms), reaching 1,142 ms (52 frames per second) at frame 15,360. On dumped frame 15,001, 283 of 122,880 pixels differed (0.23%), all inside the hero's shadow (`x=219..278, y=181..226`): inspected visually side by side, the hero's shadow keeps the exact same position and darkness as before (and as the enemy's shadow) while gaining 4x vertical resolution — hands, ears, legs, and feet all appear sharply at 1:1 `64x64`. An earlier version that scaled alpha once instead of twice like `paint()` showed 913 differing pixels and a visibly washed-out shadow, confirming the comparison caught it. One side effect: the extra code initially pushed `.data` past `801EC000`, shifting `.sdata` and `.guest_ram` up by 64 KB (`548 KB` free vs `616 KB` minus the 4 KB `shadow_px` buffer); `SOFT` brought `.data` to `0x1F0` bytes past `801EC000`.

### Its triangles in one packet

With the drawing on the graphics hardware, what was left of the shadow was carrying it there: 218 triangles a picture, each a command of its own in a packet of its own in the game's list. For each, the walk over the list, the measuring of the command, the question whether it is for a texture, whether it is the shadow, whether its box is the same as the last one's. 95 ms of every 1,076 for one shadow (22-12-2026, with everything it calls).

Now `sil_draw` writes them in packets of up to 84 under a number the original chip does not know (`GPU_SILHOUETTE`, like `GPU_PREPARED` before it): one word and then three corners each. `gpu.c` hands a packet over whole (`gpu_silhouette`), the questions are asked once, and what does not fit the usual case is done one by one as the command it stands for. All are opaque and of one colour, so it does not matter which goes first.

| Milliseconds per 60 frames, level 1 | Before | After |
|---|---|---|
| By hand (`LAYOUT=hand`), mean of four placements | 1,220 | 1,205 |
| As it is built (chapter 6, "Placed from what really happens") | 1,076 | 1,060 |

In the count of cycles what the shadow takes went from 95 ms to 65; what is left is turning its corners and writing the triangles down for the second processor. The first four lines, the ones not yet at full speed, gain 2%. Video memory is the same on the PC after 180, 480, 1,180 and 2,180 frames with the objects as lists (`R64_NATIVE=objects`), and the pictures of the console have the same sums.

### Placing `sil_draw` in `group 2` and reclaiming 64 KB

With the shadow moved to the RDP, `sil_draw` (0x7A4 bytes at `-O2`) still collided with `native_objects` in the 16 KB instruction cache and `.data` sat `0x1F0` bytes past `801EC000`. Marking `sil_draw` and `find_pose` as `SMALL` (`-Os`), dropping redundant arguments from `find_pose`, simplifying the `0xFFFEFFFF` wrap mask to `~0x10000u`, writing the five-word shadow packet from a single `MEM_AT(out)` base pointer, and inlining the four-instruction `cache 0x0D` hint for 20-byte writes (`!((out + 4) & 8)`) shrunk `sil_draw` to `0x610` bytes (1,552 bytes) so it fits inside `group 2` of `n64/code.ld` with 24 bytes to spare and no overlap with `native_objects` (and no out-of-line call to `about_to_fill`). Better yet, placing `.text.sil_draw` into the alignment gap before `group 2` reduced `.text` by 1,632 bytes, snapping `.sdata` back to `801EC000` and `.guest_ram` back to `80350000` — reclaiming the entire 64 KB step (**612 KB free**, exact `-4 KB` for the `shadow_px` buffer). Verified word for word against the MIPS interpreter on level 1 (`frame14820-n64.snap` to frame 17,000): 792 of 792 shadows checked, 0 differences; breaking one bit of `a_xy` was caught on the first shadow (`00230021` vs `00230020`). On the N64 (`ares`, `frame14820-n64.snap`, `build/level1s.rec`), the seven-window mean for frames 14,940–15,300 was **1,507.4 ms** (all 13 sampled picture sums identical bit for bit to the Step 1 build): +19.7 ms (+1.3%, inside the 2% cache-placement band) compared with `sil_draw` at `-O2` outside `group 2` (`1,487.7 ms`, `548 KB` free), and still **-94.6 ms (-5.9%)** faster than `1,602.0 ms`.

## Who still asks the coprocessor, one point at a time

After the scenery and the objects, the console's profile still gave the emulated 3D coprocessor about 5% of the time inside level 1 and 10% at the level hub: `gte_point`, `gte_project`, `gte_multiply` and their helpers. The profile says which of our functions is busy, not who called it, so the trace program counted, for each caller, how often it asked for each command, running the game the way the N64 does (`R64_NATIVE=objects R64_NODRAW=1`, from snapshots, 600 video frames of level 1 and 300 of the hub). The answer was not the one expected:

| Asked for | Level 1 (frames 4,800-5,400) | Hub (3,060-3,360) |
|---|---|---|
| One corner, `gte_point` | 1.16 million: 1.07 of them the PC's own drawing of the lists, which the RSP does on the console; 89,000 the objects still drawn the old way (the shadow and the polished kinds, see above) | 366,000, the same split |
| A matrix product, `gte_multiply` | 75,000: 72,000 from one routine, three per call (below) | 11,000 |
| A projection, `gte_project` | 15,000, from three small routines that draw flat things (`8003D470`, `8003DEF4`, `8003E39C`) | 79,000: **68,000 from the stars** |

The hand-written routines are not one big user, then, but a handful of small ones, each worth one or two percent at most. One stands out at the hub, and the profile had hidden it: the first translated function in the console's program shares its address with a label of `n64/code.ld` (`guest_code`), and `tools/n64prof.py` printed the label's name. It now leaves that label out.

### The stars

The hub and the opening have a starry sky, drawn by a hand-written routine (`80043310`, USA) that is a quarter of all the translated instructions run at the hub. Each star is a dot of one pixel, in a shade of grey, all of them hung from one place of the ordering table. 501 of them, every picture.

The sky never changes. The stars come from a small random number generator that starts from the same two numbers at every call: for each star three numbers for a direction (the second made positive, so all are above the horizon) and a fourth for the brightness. The direction is scaled to a length of about 4,096 with a cheap estimate of its length (the largest of the three plus a quarter of each of the others) and one division. Then the coprocessor projects it with the translation set to zero, so that the stars stay put however far the camera goes, and only turn with it. A star is left out if the coprocessor had to cut its depth (behind the camera), or if it falls below the picture or right of it; left of it and above it are left to the graphics chip, which clips.

`runtime/n_draw_stars.c` does the same:

- **The sky is worked out once**, for a given number of stars and the two parameters that shape it, and kept (4 KB, taken from the heap on first use: 8 bytes a star): direction, depth and colour of each star, and what the original leaves in `v0`, `hi` and `lo`.
- **Behind the camera is one row.** With no translation the depth is the third row of the rotation times the direction; below zero (or past 65,535) the coprocessor would cut it and the star is dropped without projecting it. Half the sky is behind the camera at any moment.
- **The rest go through `gte_point`**, which leaves nothing in the coprocessor. Only the last four stars go the coprocessor's own way, because the original leaves the coprocessor's queues full of the last stars: the queue of depths holds four, the one of places three.

Checked with `R64_NATIVE=check` (commands, ordering table, coprocessor and registers compared at every call): 0 differences over `level1b.rec` (1,602 calls) and over the 42 USA level files played by the automatic player (12,267 calls). Broken on purpose: one of the shade's bits (every call different), the bottom edge one row up (1 call in 135 at the hub), the depth test a little wrong (23 in 135), all stars projected the short way, and only the last three or two the coprocessor's way (in each case every call differs, in the coprocessor's queues). A first version that sent stars behind the camera to `gte_point` too did not show the last of those: `gte_point` takes the long way for them and fills the queue itself, and at the hub the fourth-last star is behind the camera.

On the console, from the snapshot of the hub, milliseconds per 60 video frames, the same code with and without the line in `runtime/natives.txt`:

| Frames | Without | With |
|---|---|---|
| 3,120-3,180 | 1,819 | 1,691 |
| 3,180-3,240 | 2,436 | 2,302 |
| 3,240-3,300 | 1,791 | 1,661 |
| 3,300-3,360 | 1,695 | 1,567 |
| Level 1, 4,860-5,400, where there are no stars (mean) | 2,261 | 2,217 |

6.7% less at the hub, against 1.9% in level 1 where the routine never runs: that much is only where code falls in the caches. The opening has the same sky. From a snapshot at frame 600, the stretch from 780 to 1,560 took 1,380 ms per 60 frames on average without and 1,147 with, 17% less; and that understates it, because the console now reaches full speed in most of that stretch, where the ROM waits for the sound and every 60 frames take one second.

The first version kept 12 bytes a star (6 KB) and stopped the ROM made from the opening's snapshot at frame 800: "packed disc: no memory". A ROM built with a snapshot has 40 KB left before the first page is unpacked, and the unpacker then wants 28 KB of it in one piece. At 8 bytes a star it runs. The ROM for playing, from power-on, has 68 KB left from frame 120 on, against 76 without the stars (the rest is code, and the heap's own bookkeeping).

### Specks that fly past

A brother of the stars (`80043050`, `runtime/n_draw_streaks.c`), and a third of all the time in level file `05` (24-12-2026): a cloud of short lines around the camera. Each has two ends, and the original projects both, with a third corner that is always the camera itself and is never used. It is also the most expensive one: at no distance at all, every shortcut of our coprocessor fails.

- The random numbers are the same in every picture, so they are kept, 4 bytes a speck.
- Both ends move by the same amount, so the second one's place is the first one's less a constant: 9 products and not 27.
- Behind the camera, or with both ends off the same side of the screen: dropped before any division.
- The registers are left as the last speck leaves them, with one real command at the end.

Some 340 ms per 60 frames, with the coprocessor's part, became 62. No difference from the original in 1,579 calls, and the console's pictures are the same to the pixel.

### A matrix product that gained nothing

The busiest user of `gte_multiply` was a routine of 46 instructions (`80041F18`, and `80041EF0`, which first loads the rotation from memory): the coprocessor's rotation times another matrix, which becomes the rotation. Every object is drawn after a few of them (its turn, the camera's, a tilt), some forty times a picture. It is entered in the middle of a translated function, where `scale_to_fit` (chapter 11) jumps into it at its end, so the translator now accepts a line of `runtime/natives.txt` for a way into the middle of a function too (summed from that address to its first return). `runtime/n_multiply_matrix.c` does the three columns in plain sums and sets every register the original leaves; 0 differences over `level1b.rec` (346,619 and 115,626 calls) and the 42 level files (4.3 and 1.4 million).

On the console it was 0.6% *slower* in level 1 (2,247 against 2,261 ms per 60 frames) and the same at the hub (1,936 and 1,935). The profiles of both ROMs say where it went: `gte_multiply` fell from 1.3% to under 0.8%, and our sums (`column`) took 1.5%, for some 2,400 calls in 60 frames. Hundreds of cycles a call for three short sums is not arithmetic: most likely it is the cost of bringing code into the instruction cache, which ours, new and called from all over, pays as much as the old one did (not proven). So it is marked `pc` and stays out of the N64 build, like the first logic functions of chapter 11 were.

**Afterwards** (22-12-2026) it did gain. The figures for the misses of each cache (chapter 6, "Two stacks in one place") say that the guess above was right: of the 57 ms in 1,280 that this product, its three calls to `gte_multiply` and the ways into them took in level 1, 31 went on bringing code into the instruction cache. So there was nothing to win in the sums, but there was in the road. A line of `runtime/natives.txt` that names a way into the middle of a function was only looked at once inside that function, after finding the way in by its address; now a caller that names the place calls ours straight, like any other ("Calling ours straight", chapter 11). And ours is now one function with one loop, a row of the product at a time, where it was a function called three times. The routine's last five instructions, which others jump to with a matrix of their own to make it the rotation, are two more ways in (`set_rotation`), called as often as the product.

| Translated code pushed by | 0 | 0xC00 | 0x1800 | 0x2800 | mean |
|---|---|---|---|---|---|
| Before | 1,251 | 1,236 | 1,230 | 1,237 | 1,239 |
| After | 1,215 | 1,230 | 1,198 | 1,239 | 1,220 |

1.5% less; in the count of cycles, 57 ms became 26. 0 differences in 134,000 calls of the four in `level1s.rec` and in 19.6 million over the 42 level files; with one bit wrong on purpose in two places the check found 58,861. The states of both engines are the usual ones.

## Checking all 42 levels of the third game

On 22-12-2026 every level file of the USA disc was compared visually against the PC software graphics chip, four pictures a hundred frames apart from the snapshots at frame 6,000 (`build/tour3/6000/sheets/`). Forty-one rendered gameplay or menus (`3A` drew zero primitives at frame 6,000 and stayed blank). Three fixes from the first two games' work (chapter 12) went straight into the third game, one commit each:

- **Two-band screen clears (`f228afe`).** Levels `03`, `0D` and `19` clear the screen in two horizontal bands (ground and sky: `33+183`, `76+140` and `95+121`). Because the window height check only ran under `R64_FIRST_GAMES`, the short sky band shrunk `window_h` and clipped the whole level to a narrow strip. Taking the height from any full-width fill with `y + h >= 128` (and drawing only the requested band, avoiding overdraw) brought `gt80` (share of pixels differing by more than 80 in L1) down from `83.7%` to `3.3%` in `03`, `87.7%` to `5.0%` in `0D`, and `89.3%` to `4.5%` in `19`.
- **Overbright textured colours, modes 8 and 9 (`7ea313b`).** Warp room titles (`04`, `0A`, `18`, `1B`, `1E`, `23`), HUD counters (`0B`, `0D`, `10`, `13`, `14`, `15`, `17`, `19`, `1A`, `1F`, `20`, `22`, `24`, `25`), the save/name screen (`3C`), the credits (`29`), sunlit sandstone (`16`) and the clock in `26` use vertex colours above `0x80` (`> 1.0x`), which were clamped to `1.0x`. Enabling the 2-cycle `2 * TEX0 * SHADE` modes in `n64/draw.c` and `n64/rsp_scene.S` uncovered an RDP colour-combiner wrap: on level `26`'s bright orange lava (`orig=(255,139,0)`), `2 * TEX0 * SHADE` reached `1.5` (`384/255`) and wrapped red to `0`, turning the lava neon green (`(0,144,0)`). Recording each tile's brightest channel (`Tile.bright[3]`) in `convert()` and capping overbright vertex colours below `184 * 255 / bright[i]` fixed the wrap completely: `26` dropped from `11.7%` (`5.2%` before overbright) to `0.9%–1.0%`, `16` from `19.2%` to `2.1%–2.5%`, `29` from `10.1%` to `2.4%`, `3C` frame 6,360 from `3.6%` to `0.6%`, and `04` from `27.8%` to `14.1%`.
- **1:1 upright HUD quads.** The names and portraits of the bosses in `06` (an `I` read as `!`) and `07` (an `R` read as `A`, blocky portrait) suffered from RSP triangle setup drift. Enabling `first_rect_quad()` for the third game sends upright flat-shaded `0x2C`/`0x2E` quads with channels `<= 128` as RDP texture rectangles; both zoomed boss banners now match the original to the pixel (`06` `gt80` `6.7% -> 5.5%`, `07` `4.95% -> 4.50%`, `8.94% -> 8.22%`, `13.39% -> 12.66%`).

**Why `add_to_ground` was reverted.** Bringing the first two games' `add_to_ground()` directly to the third game caused a positive feedback loop on persistent additive layers: on level `02`'s underwater surface, reading `shown[1]` (which already contained the previous frame's additive water glow) and adding the light again with `a` near `255` snowballed to solid white (`gt80` rose from `16.3%` to `23.9%`, `gt150` from `0.5%` to `16.8%`). It stays under `R64_FIRST_GAMES`.

**Checked:** `make test` passes (GTE, SPU, GPU, pad). Level 1 (`level1s.rec`, seven lines `14,940–15,300`) averaged `1,099.7 ms` per 60 frames (`+0.7%` against the `1,092 ms` of the evening of 22-12-2026, `320 KB` free vs `384 KB` before: the small `.bss` and code additions crossed a 64 KB alignment boundary). The first two games' reference pictures are unchanged to the pixel (`0/122,880` different on `usa1` `3,151`, `usa1` `9,800`, and `usa2` `8,701`). Not checked: `levels.sh` across all 42 levels after the fixes, and `tools/sweep.py` (no file in `runtime/` changed).

**Left open in the third game:** additive lights dimmer/paler without `add_to_ground`, the PC trace corruption on `2A` (unimplemented GPU commands `FF/06/0A/E0` in `gpu.c`; the N64 side renders the cutscene), and `3A` (zero primitives at frame 6,000).

## Follow-up fixes and checks (23-12-2026)

Three further fixes went into `n64/draw.c`, one commit each:

- **Mixed solid and see-through textures (`f59b941`).** On the PSX a texel's top bit says whether it mixes with what is behind; the rest stay solid. In the jet ski levels (`03`, `0D`, `19`, `21`, `26`, `27`) several paletted textures mix both kinds in the same tile (e.g. buoys and wake spray with `50%` solid and `24%` additive texels). When `command()` draws a blended paletted tile whose palette has both kinds, `is_mixed_tile()` (`noinline`) samples an `8x8` grid from cached guest VRAM; if both kinds reach at least 6 of 64 samples (`~10%`), the tile splits into a solid-only twin (marked entries transparent, drawn first with `draw_solid_pass()`, `noinline`) and the blended tile (plain entries transparent, drawn second). Keeping both helpers `noinline` preserves instruction-cache fit in `command()` and `convert()`: measured with `ct` over frames `6,120–6,480`, `0D` went from `2,171` to `2,155 ms` (`-0.7%`) and `27` from `2,358` to `2,370 ms` (`+0.5%`). The buoys and jet-ski wake edges now match the original (`0D` `gt80 12.72% -> 12.70%`, `27` `17.89% -> 17.85%`, `21` `12.85% -> 12.78%`; `03` dropped from `3.59%` to `0.89%` combined with overbright and `first_rect_quad()`). The broader ocean surface in `0D`, `21` and `27` turned out to be purely additive (`pal(0/256)`), not mixed.
- **Whirl transition blended at 50% (`10cb17b`).** In level `1B`, `from_picture()` forced `0x2E` half-blend quads (`tp=0x100/104/108/10C`, `abr=0`) opaque with `set_mode(6)`, replacing the motion-blurred whirl with a solid zoomed frame. Respecting bit 1 of the opcode when `(page & 0x60) == 0` (`set_mode(14)`, `alpha=127`) restores the swirling trail (`1B f=6,260`: `mae 50.70 -> 26.44`, `gt80 71.75% -> 33.42%`). A flat dark centre diamond (`16,16,16`) remains because `paint()` doubles subtract alpha twice (`4x`) on `0x2E tp=0x150 c0=0x080808`; left unchanged here because shadows rely on the same scale.
- **Tile pool exhaustion in `05` (`e432712`).** Level `05` needed `193` unique `SMALL` tiles in frame `6,160` against a pool of `192`, wrapping `place(1)` every picture from frame `6,128` onward (twice in frame `6,142`, bumping `now += 4` and overwriting live object and HUD tiles: the robot, the minigun and the boss's portrait were garbled at `f=6,161`). Raising `SMALL` from `192` to `256` (`+35 KB` heap, `286 KB` left in level 1) and making `place()` do a first `draw_wait()` pass that only evicts finished command tiles (`t->used <= now`) before ever bumping `now` protects unsent scenery and object tiles (`t->used > now`). `solid_twin()` also pins its parent mixed tile while allocating. `05 f=6,161`: `mae 17.04 -> 9.73`, `gt80 22.89% -> 13.03%`, `gt150 10.03% -> 4.35%`; all corrupted textures are gone.

**Frame 9,000 spot check (12 of 42 levels).** `build/tour3/capture9k.sh` (two captures per level: `9,060` and `9,260`) inspected `02..0F` before stopping under heavy shared-machine load (`12.75–20.85`). No new non-additive bug appeared: `03` (`gt80 1.05%–2.32%`), `04` (`2.67%–4.30%`), `07` (`1.32%–1.90%`), `0A` (`0.40%–0.65%`), `0B` (`2.55%–2.70%`), `0C` (`0.39%–0.67%`) and `0F` (`2.01%–2.28%`) closely match the original, and `05` is clean in both frames. All remaining large differences (`02`, `05 f=9,061` `gt80 45.17%`, `06`, `0D f=9,261` `34.88%`, `0E`) are additive light. Levels `10..3C` at frame `9,000` were not checked.

**Additive light experiment (`WHITER=0`, not applied).** Removing the `25%` whiteness term (`WHITER=0`, without reading `back`) improved four of five tested scenes: `27 f=6,161` (`gt80 17.85% -> 5.27%`), `0D f=9,261` (`34.88% -> 27.34%`), `02 f=9,060` (`15.56% -> 14.00%`) and `04 f=9,061` (`4.30% -> 3.37%`). However, on `05 f=9,061` it worsened the stacked explosion beam (`gt80 45.17% -> 52.84%`, `mae 28.89 -> 36.28`), turning the salmon glow into opaque dark red without a bright yellow-white core because `back` is never added. Following the rule that a change must improve every level, `WHITER=1` was left untouched. Side-by-side comparisons (`original | WHITER=1 | WHITER=0`) are kept in `build/fixes/additive/cmp-w0-*.png`. Probing the sunset ocean palette `clut=40E0` (`27`, `21`) also showed why its colours collapse: it holds `113` red/orange entries alongside `78` blue/purple entries, so `light_of()` locks onto whichever narrow strip is seen first.

**Checked:** `make test` passes. Level 1 (`level1s.rec`, seven lines `14,940–15,300`) averaged `1,113.1 ms` per 60 frames (`+1.9%` vs the `1,092 ms` of the evening of 22-12-2026, `+1.2%` vs `1,099.7 ms` before this batch; `286 KB` free). `usa1` `3,151` (`513 KB` free) and `usa2` `8,701` (`194 KB` free) match `in9-*` to the pixel (`0/122,880` different). `levels.sh` (`agy5 6000`, all 42 levels, `n=7` lines each) ran cleanly with `254–323 KB` free; as a trend against `speed2b.table` (a different branch with its own `code.ld`), mean delta is `+12.6%`, with `05-6000` dropping from `2,167` to `1,791 ms` (`-17.4%`) after eliminating `SMALL=192` wraps, while `13`/`17`/`1F` are `2,969`/`2,372`/`2,499 ms` on this branch (`tiles converted 0–2`, not `place()` stalls). Not checked: `usa1` `9,800` (exceeded 600 s in `ares` from `frame3000.snap`), frame `9,000` levels `10..3C`, and `tools/sweep.py` (no `runtime/` file changed).

## The land and the sea

Three kinds of level have no ground made of polygons in the level file: those flown over by plane, those driven over the sea, and, seen from below, the surface of the water in those swum through. Their ground is a grid worked out again in every picture around the camera, by two long routines written in assembly by hand (USA `800435DC`, the land, and `80043FFC`, the sea) which, with what their commands cost afterwards, took from 600 to 900 ms of every 60 frames on the console.

Both walk the same grid: 48 cells by 48 with the camera in the middle, of which only the half in front of it is looked at, 25 rows from the farthest to the camera's own. A turn of the camera is taken in quarters: rows run along x or along z, and count up or down; a table in the program says which columns each of the 25 rows has, narrow far away and wide near (the half is really a wedge). The corners are made as they are needed and kept, one for each column, until the next row has used them too.

- **The land.** A cell is 1,024 units wide. A map of 64 by 64 corners, repeated for ever, gives a height and a colour for each. The picture on a cell depends only on its place in a pattern of 8 by 8, also repeated: 64 pieces of texture of 32 by 32 texels. Between two distances from the camera the land fades away. The PSX cannot fade a textured polygon to nothing over whatever is behind it, so a cell there takes three commands: a flat grey polygon that takes light away from what is behind, more the nearer the cell, and over it the textured one, its colours going to black, that adds its light.
- **The sea.** A cell is 256 units wide and its corners move. There are 28 tables of 32 by 32 corners, one for each eight ticks of the clock, and in between two of them are mixed. A corner's word is a height, a place in the sea's one texture (64 by 64 texels) and how much light there is; the polygons only add light to what is behind. Another map, of 256 by 256 cells, says how high the waves are in each, whether there is sea in it at all, and along the coast in which half of it.

**First, the same words.** `runtime/n_surface.c` has both routines rewritten in C (one walk, with two ways of making a corner and two of drawing a cell), and `R64_NATIVE=check` compares every command, the ordering table and what is left in the scratchpad. One mistake was caught by it (two bits of the height that the original drops).

**Then, without words.** That version does as much work as the original: a thousand corners projected one by one, several hundred polygons written as commands, read again by the drawing code and turned into triangles. But nothing in the grid depends on anything the main processor has to decide. So on the console it only says where the camera is and which way it looks, where the maps are in the game's memory, and which columns each row has: about 2 KB. The second processor does the rest (`n64/rsp_surface.inc`, which makes two programs, `rsp_land.S` and `rsp_sea.S`):

1. For each line of corners it brings in the piece of the maps it needs. When rows run along x that is a stretch of memory; when they run along z it is one word out of every row of the map, which the console's memory hardware can fetch in one order too (so many bytes, so many times, so far apart).
2. Eight corners at a time: height, colour or light, how much the distance leaves of it, and the projection of `rsp_object.S`.
3. With two lines made, the cells between them: those outside the screen or faded to nothing are dropped, and each of the others becomes two triangles in the same form as an object's, chained to its place of the picture's table. `rsp_scene.S` draws them among the objects and the scenery without knowing the difference.

It takes 3.0 ms a picture there, while the main processor goes on with the game.

Two things are done as the N64 can and the PSX could not. A cell of land that fades is one polygon really mixed with what is behind, instead of three commands. And the whole sea is drawn from one tile, without loading another. Its texture has 256 colours, and with a palette of that size only 64 by 32 texels fit in the console's texture memory, so the tile has every other row of it. (A tile of 16 colours holds all the rows, and was tried first: the foam's soft edges became hard steps.)

It is also the first thing here that adds light and keeps its colours. The console mixes with one amount for red, green and blue, so everywhere else a texture of light becomes amounts of one single colour, the average of its texels. For one spark it does; the whole sea came out grey, and at sunset, where it is red here and blue there, brown. But what the sea adds its light to is almost nowhere anything but black. So its texture is drawn as it is, and the light that a corner has is how much of the sea covers what is behind: over black that is the same sum. The console's sea now looks like the PSX's.

The triangles share the memory of the objects': 2,176 places, of which the last 800 (land) or 1,000 (sea) are for the surface in a picture that has one. In stretches of 25 seconds of the ten levels, taken at two moments of each, at most 350 cells of land and 463 of sea were on the screen, and 950 triangles of objects.

The corners of the land's 64 patterns and the map of the coast are gone through by the main processor in every picture; that, the list of lines and the sending are all that is left of it there.

On the console, milliseconds per 60 video frames, from snapshots of each level taken at two moments of a game played by the automatic player (mean of the seven lines from 120 to 480 frames after each):

| | Before | After |
|---|---|---|
| Flown over: `13` | 2,555 and 2,658 | 1,725 and 1,810 |
| `17` | 2,012 and 2,003 | 1,189 and 1,226 |
| `1F` | 2,172 and 1,901 | 1,366 and 1,171 |
| On the sea: `0D` | 1,898 and 1,990 | 1,097 and 1,234 |
| `19` | 1,814 and 2,074 | 1,011 and 1,185 |
| `21` | 1,859 and 2,057 | 1,049 and 1,189 |
| `27` | 2,107 and 2,364 | 1,277 and 1,463 |
| Under water: `02` | 1,699 and 2,148 | 1,070 and 1,343 |
| `0E` | 1,682 and 2,109 | 1,056 and 1,362 |
| `1C` | 1,760 and 1,906 | 1,237 and 1,273 |

Most of what is left of `13` is the interpreter running code from its level file (a third of its time before). Level 1, which has neither, takes what it took (997), and the memory left is the same, 384 KB.

Two more routines that belong to the sea were written by hand after that (`runtime/n_floats.c`): how high the sea is at a place (`800450D4`), and the little flat pictures that float on it (`800452A0`). 0 differences, but the levels on the sea came out 0 to 2% slower with them, so they are marked `pc` and stay out of the N64's program.

**How it was checked.** The two programs cannot be compared word for word with anything, so there were three nets. The plain version is compared with the original at every call (`R64_NATIVE=check`). `runtime/scene_ref.h` has the grid, the cells and their places in the table done again in plain C from the same few numbers the second processor gets, and draws them with the original's commands: `tools/samepicture.py` compares that with the original. And the console's own pictures were compared by eye with those of the same moment drawn the old way. The second net caught a wrong half of the cells along the coast; the third, texture coordinates taken from the wrong place, a register used twice, and something older than all this:

**Eight bytes off.** All that was not enough. The first version drew huge slopes at the sides of the land, now and then, and the three nets let it through: the first two never run the second processor's program, and the few pictures looked at happened to be good ones. The sixteen bytes where the program keeps the heights of eight corners did not begin at a multiple of 16, and the instruction that loads a whole vector stops at the next one. Four corners of every eight kept what was in the register before: the places on the screen of the last eight, which as heights are almost right far away and enormous near the camera. So there is a fourth net now: `EXTRA=-DCHECK_SURFACE` makes the console work out every triangle again in plain C (`runtime/surface_ref.h`, the same file the PC draws from) and look for it among those the second processor has left in memory. With the mistake it found 1.8% of level `17`'s triangles; without it, all but some 0.1% (cells right at the edge of the screen, which the two round differently), at most three quarters of a pixel away.

**The picture was 70 rows too low.** The game clears a picture with one fill of its whole window, and the N64's drawing code took the height of the picture from it (chapter 6). On the sea there are two: the sky's 75 rows, and the rest. The first one was taken for the whole: everything was drawn 70 rows farther down, in a band 75 rows high. Now it is how far down a fill reaches that counts, and only if it is past row 128.

## One step too light

The sand in the shade of the first game's beach has faint ripples in the original, and on the console it was flat. The ripples are one step of green, 3 against 4 out of 31. That was not a fault of the sand: over nine pairs of pictures, one dot in five came out a step lighter than the original's, and only one in twelve darker. The original multiplies a texel of 0 to 31 by the colour and cuts what is left under a step. This console first makes the 31 a 255, a little more than 31 steps of 8, and then multiplies: the same sum with 3% more, which often is enough for the next step. `paint` (`n64/draw.c`) now takes that 3% off the colour. Mean distance to the original, in steps, over four pictures each: level file `12` 0.505 before and about 0.32 after; `0B` 0.963 and about 0.96, where what counts is the hero's place, not the colours.

With the third game as it was on 24-12-2026, ten level files and 29 pictures, all of them nearer: dots a step lighter from 22% to 9%, a step darker from 4.6% to 5.7%, mean distance from 0.58 to 0.45. Colours are worked out in four places, and it had to go in each: `paint`, the objects' short way (`draw_prepare`), the land (`rsp_surface.inc`) and the scenery with effects (`rsp_scene.S`). Light that is added is left as it was.

## The objects that were left

On 24-12-2026 the two slowest level files, `10` and `03`, were asked who still drew the old way. A few counters in the PC's trace answered, and none of it was what the profile's names suggested:

- **Reflections of big models** (`10`). A model cut along the water may have 296 corners in the second processor's memory, not 448, because the heights need room too. Models had been made in parts of 448, and one with a bigger part went back to the main processor whole: nearly half of the reflections. Now a model that is met at the water is made again in parts of 296.
- **Polished things** (`03`: a ring of crystals, some 480 triangles a picture). The model gives each triangle a direction instead of a colour, and the light depends on how the thing is turned. Only that part has to be done anew for each picture: the main processor works out the colour of each direction once (`polished` in `runtime/objects.c`), writes it into a copy of the triangles, and the second processor does the rest as for any object. The few seen from both sides, one triangle in 700, still go the old way.
- **A head of 829 corners** (`03`). Room for more parts did not help, because one triangle goes back to a corner more than 448 places behind. No run of consecutive corners holds that. Now such a corner is written a second time where it is asked for again (`nearer`), and the model fits.

The bits of a packed pose are now taken out in one loop that keeps all it needs in registers (`unpack`): in `10`, 12 ms per 60 frames instead of some 85.

| Level file, from frame | Mean, before | Mean, now | Worst second, before | Now |
|---|---|---|---|---|
| `10`, 6,000 | 1,451 | 1,098 | 1,668 | 1,306 |
| `03`, 6,000 | 1,312 | 1,031 | 1,488 | 1,206 |
| `03`, 9,000 | 1,547 | 1,104 | 2,154 | 1,799 |
| `0B`, 14,820 | 1,016 | 997 | 1,068 | 1,034 |

Milliseconds per 60 frames over seven seconds, in ares, which does not count the drawing chip's time. The objects' memory went from 192 to 512 KB; 888 KB are left at the least of the moments timed.

**Grey crystals.** The PC's reference draws from the same lists and agreed with the original to 0.00%. On the console the crystals that caught the light were grey: a glint takes a colour past 128, twice the texture's own brightness at most, and the objects' road stopped at 128. The commands' road had a mode for that and the objects' has it now, for polished things. Once more it took a picture out of the console (`tools/look.py`).

**The whirl stopped the console.** Since 23-12-2026 the see-through whirl into a level asked its texture for something, and it has none: it is drawn from a picture. A null pointer, and the console stood still. No test went through a whirl from its beginning. Its picture is also made ready through the cache now, 512 words at a time. Still to be looked at: in the whirl of `10` the middle is darker than the original's (the same before and after this change).

**Clouds one flies into (`13`, 26-12-2026).** The heaviest second known of the whole game (chapter 6, "The heaviest moments") was a bank of clouds: one object of some 500 triangles, drawn in every picture for two seconds, and each triangle a command of its own, made and read again by the main processor. The reason is how the game keeps a cloud from filling the screen when the plane goes through it. Clouds add their light to what is behind them. Up to a depth of 3,072 a corner adds nothing; from 5,120 on, all of its colour; between the two, a share that grows evenly. A triangle with nothing left in any corner is not drawn.

That is a fog towards black that goes the wrong way round, thicker the nearer, and different in each corner of a triangle. `rsp_object.S` already mixed fog into the three corners, but with one number for the whole object. Two things made the change small:

- **The depth was there already.** The program keeps for each corner its depth times two thirds, to find the triangle's place in the picture's table. The fog comes from that number: a subtraction, two limits and a multiplication, for the three corners at once. Nothing more is kept for each corner, which matters with some 100 bytes left of the program's 4,096 of data.
- **The mixing did not change.** It takes its number from a register with a place for each corner. For an ordinary object the same fog is put in all of them once, before its first triangle, and what it pays for the novelty is one question for each triangle it draws. The program grew by 16 instructions, 64 bytes.

`hand_object` hands these over like things made of light, as a look of their own (`FADES` in `runtime/objects.c`; `fade` in `ObjectCall`). It does so only when they fade to black and the depths are averaged as usual, the only case met; any other would go by commands as before.

Work in milliseconds per 60 frames, mean and worst second, the same code without the change and with it:

| Moment | Before | After |
|---|---|---|
| `13s1:9960` | 768, 1,166 | 719, 755 |
| Level 1, `play` | 628, 693 | 647, 716 |
| `10`, from 6,000 | 754, 781 | 780, 810 |

The other two draw nothing of this kind, and are 3% slower. The program for the second processor asks one question more for each triangle, far too little for that, so the likely cause is where functions fell in the cache. It was not proved: they have to be timed again once the code has been placed anew (chapter 6).

Pictures of three frames out of the console, with the clouds whole and half faded: 0.44, 0.61 and 0.48 steps of 31 from the original, the same as before the change. On the PC, commands against the second processor's way: 0.01% of the pixels differ in `13`, 0.00% in `03` and `05`; `1C`, 1.45%, over the limit of 1%, the same as before the change; `10` could not be compared at the frame chosen, 7,000, neither before nor after. Not seen: a triangle that is left out because nothing remains of it. The plane never came that near.

**What still goes by commands**, counted on the PC over the 76 moments of `build/bench`: light with no texture in `03` (one object of 140 triangles in a picture, on purpose: "Few calls, many triangles", below; since 2-1-2027 only without the rich lights), and now and then an object that arrives when a picture has no room left. None of it was worth more code.

**The fog that also takes from what is behind** (`VEILED`) was in that list, with 12 triangles an object in `27`. Level file `04` begins with an enemy of 240 that appears out of nothing that way, and then it is a third of a second's work (chapter 14, "An enemy out of the fog"; 1-1-2027). In the original each triangle is two: a grey that is subtracted, and then the colour, added, both the weaker the more fog there is. Here (`VEILS`, `runtime/objects.c`):

- With a texture, its own colours cover what is behind, as much as the fog leaves: in clear air all, in thick fog nothing. That is not the same sum, but the original first takes up to half of white from what is behind, and of most things that leaves next to nothing. The fog takes from *how much* of it there is and not from its colour, which the second processor's program already knew how to do for light. So nothing changes from one picture to the next, and the list is made once. (Until 2-1-2027 it was two triangles, as in the original: one black, half of it at most, and one of light. But a light has a single hue here, and the crate of `27` with a yellow question mark on dark red lost its sign and was all salmon.)
- Without a texture it is one. What is behind, less half of white, plus a colour: over a middling grey that is the same as covering it with the colour, and the console does that in one go.

Beside the original, three pictures of that enemy were 0.76, 0.83 and 0.90 steps of 31 apart with the two triangles, and as commands 0.74, 0.78 and 0.87. With the one of now two other pictures of that arrival (`04`, 640x480, with the new look) are 2.00 and 2.02, where the two triangles gave 1.99 and 2.01.

## The hole in the whirl

The middle of the whirl into a level was a flat dark diamond, where the original has a round hole with the level's fire turning in it. The suspect was the shape of the four polygons, taken as parallelograms. A log of the commands (24-12-2026) cleared it: they are parallelograms, to the pixel. Three other things were wrong:

- **The diamond was drawn solid.** It takes light away, with a texture of a single white texel, and that texel is marked as see-through. But a tile of direct colours was judged as a whole, and most of its neighbours are not marked. Now a polygon that uses one texel is judged by that texel.
- **It took too much.** The original takes one step of 31 in each picture, bright or dim; an alpha of 2/32 takes two from what is bright. With 1/32, cut as the blender cuts, it is one step for everything.
- **Black is drawn.** Just before a whirl the game covers the picture with a black polygon that adds nothing, with the bit on that marks every pixel drawn. So all of the picture, black too, is mixed half and half as it turns, and that is what makes the hole round. The console left black pixels out. It no longer prepares the picture for that, and half is now 16 of 32 instead of 15: the loss added up from picture to picture.

Mean difference to the original in `10` from 8,700, in steps of 31: frame 9,005 from 1.93 to 1.20; frames 8,985 and 9,030 are at 1.21 and 1.06. The red specks at the left went too. What is left is mostly light missing from the picture that the whirl starts from (the lightning, the lit platform). Speed: 1,146 ms per 60 frames, worst second 1,525 (1,143 and 1,532 before).

## Light that adds: three faults, and one that stays

Lightning, a beam of fire and an explosion were compared with the original on 24-12-2026. The blender's sum was the suspect (it is front × a + back × (1 - a), because a real sum turns black past white), but two of the faults were elsewhere:

- **Flames over the whole screen** (`05`). The original's hardware refuses a triangle more than 1,023 pixels wide or 511 tall. Near the camera some of an explosion's flames are, and the console drew them: everything went salmon. `rsp_object.S` now leaves them out.
- **Light cut before the fog.** A light's amount is doubled, because 128 means "as it is", and stops at 255. For objects that happened before the fog dimmed it, and the original does it after: a strong light in the distance lost up to a third. Now `rsp_object.S` doubles it after the fog.
- **The beam's colour** (`03`). For commands without texture, the colour of what is behind is added to the light's, which makes the blender's formula a true sum (`over_ground` in `draw.c`). It is read at each corner from an earlier picture. The first two games do that too (`add_to_ground`), and here it once grew white by itself, because the earlier picture already has the light in it. So the light's own share is taken off first. It cannot pass white, whatever is read.

| Level file and frame | Before | Now |
|---|---|---|
| `10`, 8,960 | 1.11 | 1.07 |
| `03`, 6,200 | 0.61 | 0.48 |
| `05`, 6,200 | 5.67 | 2.44 |
| the whirl, `10`, 9,005 | 1.20 | 1.13 |

Mean difference to the original in steps of 31. Time per 60 frames: `03` from 1,041 to 1,065 ms, `05` from 1,143 to 1,120.

**Tried and left out.** The same sum for every light, objects too, done by the second processor as it draws (it fitted in its 4 KB to the last instruction): `03` 0.46, but `05` 2.56 instead of 2.44 (3.04 instead of 2.78 at frame 6,190), and the lightning lost its blue: a texture's light has one average colour here, and what is behind the corners of a big triangle is not what is behind its middle. A real sum only where an earlier picture says that there is room (tried on the PC): some thousands of pixels still wrapped. No white mixed in, and no picture behind: worse in all three.

**What stays.** An explosion is salmon and not red and yellow: a tile that adds keeps only how much each texel adds and how white it is, not its colour.

## Light on a layer of its own

Written on 25-12-2026 as a trial, off. Since 30-12-2026 the player chooses it in our page of options (`LIGHTS`: `SIMPLE` or `RICH`; [chapter 15](15-options.md)). It started as `SIMPLE`, and since 1-1-2027 as `RICH`, by the author's choice. The build for 4 MB does not have it.

**The problem.** To add a light to a picture is a sum for each of red, green and blue, which stops at the brightest. The part of the N64 that mixes with the picture, the blender, does not stop: past the brightest it starts again from black. So we ask it for something else, light × a + picture × (1 - a), which cannot pass. But "a" is one number for the three colours. A strong red light has a high "a", and takes away the ground's green and blue, which a sum would have left alone. Lights that cross lose even more.

**The way round.** Another part of the chip does stop at the brightest, in each colour: the combiner, which puts textures together. It does not see the picture, but the picture is memory like any other, and can be a texture.

1. The big lights are drawn on a second picture, the layer, which starts black. There is nothing there for a light to take away.
2. When something else is to be drawn, the squares of 64 by 16 pixels that the lights touched are drawn again on the true picture, from two textures at once: what was there and the layer.

The combiner is not free of the fault either: it goes round when a result reaches one and a half. So the sum had two steps that cannot get there: picture + 0.45 × light, 1.45 at most, and then that towards white by the light. The result is a little stronger than the true sum in the dark and a little weaker near white. (Since 2-1-2027 it is another: ["Why the big explosions were dull"](#why-the-big-explosions-were-dull).)

**More than one colour in a texture.** Fire goes from red to yellow, and until now a texel had an amount and how white it is. On the layer that second number is a place on a line, from the colour of the dimmest texels to one of three ends: white, pale yellow or pale cyan, whichever fits best (`ramp_of` in `n64/light_ramp.h`).

**Which lights.** Models that are nothing but light, and were once bigger than 2,000 pixels on the screen, go to lists of their own, as the hero's shadow does. Each list has one place in the drawing order: that of the depth of the model's middle. (The original gives every triangle its own.) The game's own commands go there too if they are big. The rest is as it was.

| Moment | Before | Layer | Chip before, mean and worst | With the layer |
|---|---|---|---|---|
| `05`, 6,190 | 2.78 | 1.41 | 512, 671 ms | 570, 807 ms |
| `05`, 6,200 | 2.44 | 1.31 | | |
| `05`, 6,205 | 2.73 | 1.22 | | |
| `1B`, 6,200 | 1.70 | 1.12 | 488, 648 ms | 663, 943 ms |
| `18`, 6,250 | 1.86 | 1.47 | 463, 594 ms | 635, 799 ms |
| `10`, 6,200 (small smoke) | 0.71 | 0.75 | | |
| `13`, 6,200 (right already) | 0.39 | 0.37 | | |

Steps from the original, and the estimate of what the drawing chip takes per 60 frames. The main processor: means of 998, 1,005 and 1,010 ms (`05`, `1B`, `18`) become 1,003, 1,021 and 1,017, and the worst second goes from 1,003, 1,037 and 1,042 to 1,098, 1,086 and 1,099. Memory: 185 KB less.

**What it cost to get there.**

- The first version had a layer as wide as the picture and up to 300 squares a picture: `1B` 1.02 steps, but 1,242 ms of the drawing chip in the worst second. Now the layer has half the columns, and there are 150 squares (`LIGHT_CELLS`). With 230: 1,033 ms.
- When lights at nearly the same distance shared a list, one behind a big ball was drawn over it (`1B`, 2.57 steps, worse than without a layer). Now each has its list while there are squares left, and after that it goes with one *behind* it.
- A red shield came out white with red specks. Its texture is grey, and greys rounded to five bits a colour are a little off, each its own way: "how near white" went from nothing to all by accident. The old way had the same fault, and since 30-12-2026 is mended too.

**Tried on the PC and left out** (the console's formula in place of the exact sum; steps in `05` at 6,201, 2.50 the old way). Each texel's own colour, or the line of colours, mixed straight into the picture: 4.0 and 3.8, worse, because a purer red takes more away. The light's colour plus a fixed 0.3 for the background: 2.2. The layer with today's whitened colours: 2.4; with one pure colour a texture and no white, 0.64. The usual formula of a "screen", a + b - a × b, for the final sum: 1.4 and too pale.

**What is missing.**

- Lights that pile up *on the layer* still take from each other: yellow under red turns orange, and a white flash can go behind a red one (`05` at 6,190).
- A lightning bolt that passes behind and in front of a ball is all in front or all behind.
- Small lights (the smoke and the sparks of `10`) are as pale as before.
- Only a few moments of four levels were looked at, in ares, and no real console.

**Made quick enough, and for every size** (30-12-2026). Three things were missing for it to be more than a trial:

- *The search for the line of colours.* The profile said it at once: with the smoke of `10`, 175 ms in a second. Smoke is a drawing that changes, so each picture had new textures, and for each one 36 lines were tried against up to 81 texels. But the new texture has the same sixteen colours as the last. Now what was found is kept by those colours, and of the texels only the different ones are tried: 28 ms, and in `05` and `1B` nothing that can be seen.
- *The big sizes.* The layer is always half as wide as the picture and as tall as the game's, 320 by 240 at most (by 256 on the European disc). Its lights are drawn by the version of the scenery's program that leaves the height alone, the one that pictures with half the lines use (chapter 15). Only the sum, square by square, is done in the picture's own dots.
- *Changing it while playing.* A model's triangles are kept painted for one way or the other, so when the player changes it they are all forgotten and painted again.

It also came out broken, five days after it was written, and nothing had said so: the option for smooth edges wrote its own drawing modes over the layer's, and a glow became a flat blue disc. Code that is off is not tried by anybody. That is one more reason for the row in the page.

And on the European disc it wrote where it should not (found by reading, on 31-12-2026). That game draws all of its 256 lines and the layer had 240, a figure written by hand: a light at the foot of the picture was drawn, and its squares cleared, up to 10 KB past the layer's end, on whatever the memory held there. `n64/test_draw.c`, built for that disc and with the compiler's checks of memory (`-fsanitize=address`), said it at once. Now it is as tall as the picture (`SCREEN_LINES`).

| Steps from the original | `05`, 6,190 | `05`, 6,205 | `1B`, 6,200 | `18`, 6,250 | `10`, 6,200 |
|---|---|---|---|---|---|
| Simple, 512 by 240 | 2.78 | 2.73 | 1.70 | 1.86 | 0.71 |
| Rich, 512 by 240 | 1.41 | 1.22 | 1.12 | 1.47 | 0.75 |
| Simple, 640 by 480 | 2.91 | 2.81 | 1.88 | 2.03 | 0.76 |
| Rich, 640 by 480 | 1.57 | 1.35 | 1.33 | 1.66 | 0.81 |

(The big size is brought down to the original's to compare, so it can never be at 0: it has detail that the original lacks.)

What it costs, at 512 by 240, with the code placed again for it (`tools/cachetrace/again.sh`: it had been a tenth slower before, for the caches and not for its work):

| ms of 1,000: mean, worst | `05` | `1B` | `18` | `10` | `03` | level 1 |
|---|---|---|---|---|---|---|
| Main processor, simple | 610, 656 | 714, 832 | 708, 848 | 794, 823 | 706, 847 | 653, 721 |
| Main processor, rich | 656, 782 | 746, 866 | 740, 891 | 829, 885 | 714, 859 | 655, 723 |
| Drawing chip, simple | 514, 671 | 487, 648 | 463, 594 | 488, 611 | 429, 467 | 482, 531 |
| Drawing chip, rich | 570, 807 | 663, 943 | 634, 799 | 589, 803 | 447, 487 | 497, 533 |

The drawing chip in `1B` is the tightest, 943 of 1,000 by a calculation that leaves out the waits for the shared memory. So it is the first thing to look at on a real console. For that reason the option started as `SIMPLE`; the author has since seen the pictures and wants `RICH` from the start (1-1-2027). If a console cannot keep up, `SIMPLE` is one row away.

### The heaviest seconds (1-1-2027)

With everything at its best from the start (640 by 480, rich lights, smooth textures and edges, no warping), some seconds no longer fitted in a second. Each option was taken away alone, and the answer was plain: without the rich lights the main processor has the same work as with the original's look, 747 ms of 1,000 in `05` at 640 by 480 and at 512 by 240. The size, the filters and the warping are work for the others. So all that the main processor had gained in work, 158 ms in that second, came from the lights:

- **62 ms waiting for room.** The sum of the layer and the picture goes square by square, and each was seven commands for the SDK, 16 words. The biggest explosion of `05` adds 576 squares in a picture, 9,000 words, and the queue of commands holds 8,000. While the second processor was busy with the scenery, the main one stood at the full queue. Now there is a small program for it, `n64/rsp_light.S`. The main processor says which squares of each row are wanted, four words a row, and the second one writes the same commands as before and sends a row in one go, where the SDK sent them one by one. It has less to do too.
- **54 ms looking for lines of colours.** A fading explosion has a new palette in each picture, so what had been found for the last one was no use. It tries the same 36 lines and comes to the same answer, to the last bit (tried on the PC with 400,000 made-up textures), but what does not change is worked out once, and a line is left as soon as it is further off than the best so far. Now 12 ms.
- **The modes of the sum**, asked from the SDK piece by piece each time. They are worked out once, at the start.

| Worst second, ms of 1,000 | `05` | `10` | `1B` | `18` |
|---|---|---|---|---|
| All of it, before and now | 1,090, 1,006 | 1,034, 1,018 | 1,001, 1,010 | 1,029, 1,002 |
| Main processor's work, before and now | 905, 778 | 1,017, 997 | 985, 952 | 1,014, 976 |
| The same with the original's look | 747 | 962 | 947 | 950 |
| Second processor, before and now | 838, 833 | 785, 743 | 813, 778 | 867, 810 |

(The seconds from frame 6,060 to 6,480, as `tools/bench.sh` does it. The 1,010 of `1B` is a second in which the level ends and the next is read; the ones with lights take 1,001 at most.) The pictures are the same dot by dot, at 640 by 480 in `05` (frames 6,191 and 6,205), `1B` (6,201) and `10` (6,201), and at 512 by 240 in `05`. The drawing chip had the same work as before, over a thousand in `1B` (1,086) even with half the lines: that is the next part.

What is left in `10` is not work but waiting for code: 25 ms more than with the original's look, with no more instructions run. The functions that only work with rich lights were not seen running when the places in the caches were given out, and lie wherever there was room (`n64/code_usa.ld`).

**Tried and left out:** the box around a light, which says which squares it may touch, with its eight corners projected together and its points compared eight at a time. Fewer instructions, and not a millisecond less: it is called seldom, and the bigger routine has to be brought into the cache each time.

### Light only where there is light

**Half the squares were black.** Counted in ares, looking at the layer before each sum: of the squares added, 52% in `05`, 69% in `10` and 51% in `1B` had no light at all. The box around a model is much bigger than what it lights, and the drawing chip was adding black to the picture there.

The main processor cannot know better without projecting the model itself, but the second one does project it. So now, as it draws a light, it notes which squares of the layer each triangle can touch (the box around the triangle, with a dot to spare): 64 bytes for each group of lights, a bit for each column of 32 dots and row of 8 lines. The program that writes the sum puts together the notes of the lights on the layer and leaves out the squares that nobody noted. The main processor says in the same four words which squares are to be added in any case: those of the lights that the game draws with its own commands, which leave no notes. Nothing else follows the closer boxes: the layer is cleared, shared out and limited by the old ones, so what is on it is the same.

| Worst second, ms of 1,000, before and now | `05` | `10` | `1B` | `18` |
|---|---|---|---|---|
| Drawing chip | 981, 978 | 967, 965 | 1,086, 978 | 938, 834 |
| Drawing chip, mean | 801, 791 | 801, 762 | 763, 697 | 734, 660 |
| Main processor's work | 778, 781 | 997, 998 | 952, 952 | 976, 978 |
| Second processor | 833, 849 | 743, 746 | 778, 784 | 810, 818 |
| All of it | 1,006, 1,005 | 1,018, 1,019 | 1,010, 1,003 | 1,002, 1,003 |

The two seconds of `1B` over a thousand, 1,056 and 1,086, are 954 and 978: with the rich lights none of these four goes over now. In `05` part of the gain is not in the table: 88 of its pictures had half the lines, and now 59. In `10` it is the other way round in two seconds (20 and 24 of 30, now all), and that is part of what the chip saves there.

**What changes in the picture.** A square that goes through the sum comes out with all its edges marked as fully covered, so "smooth edges" did nothing there. In the squares now left alone it works: on the screen, 1.4% of the dots change in `1B` (frame 6,201), 2.1% in `18` (6,201), 1.3% in `05` (6,191) and none in `10` (6,201), all of them along edges. That nothing else changes was tried without the smoothing (`EXTRA=-DSMOOTH=0`): not a dot of difference in `05` (6,191 and 6,205), `1B` (6,201) and `10` (6,201) at 640 by 480, nor in `05` at 512 by 240. Such a comparison has to be made on the screen and not in the picture's memory: the smoothing is done by the chip that sends the picture out, and ares does it too. The ROM was made to stop at one picture, and the emulator's window photographed.

**The trap was the cache again.** The first version saved the same on the chip and cost the main processor up to 39 ms, with hardly more instructions: two busy functions had outgrown their places in `n64/code_usa.ld` and a few new variables had moved others. What is only for lights went into a function of its own, called when there is one, and the new notes into memory that was already set aside.

### Why the big explosions were dull

(2-1-2027.) With rich lights the explosions of `05` were still red and salmon where the original's are yellow and white. Instead of trying things on the console, the software graphics chip of the PC was made to keep several pictures at once: the exact one, and others where the big lights go through a layer, each with one of the console's faults and not the others. Then each fault has a number (steps of 31 from the exact picture, mean of five pictures from frame 6,196 on):

| What is done to the lights | Steps |
|---|---|
| Nothing but the layer and its sum, lights in the original's order | 0.80 |
| And every texel's colour on a line between two (the ramp) | 0.87 |
| And the triangles in the opposite order, as ours went: what we had | 0.95 |

So every light reaches the layer, and the sum at the end is not to blame. What is lost is lost **on the layer, among the lights themselves**. An explosion is some seventy triangles, one over another. Each puts its own colour and takes away a part of what was there, and a dim red one over a yellow one takes its green. After a few of them only red is left. Now:

- **Less of each light goes to the layer** (nine tenths, `LAYER_PART`), and the sum gives it back. What takes less away, loses less. How much can be given back has a limit, because the combiner goes round at one and a half: picture × (1 - light) + 0.49 × light in the first step, and the light once more in the second, is 1.49 × light over black and never more than 1.49. The old sum bent towards white too early; this one is a straight line until it stops.
- **Small amounts are not lost.** The blender uses five bits of "a", and cut the other three, so each dim light lost half a step. The chip can add a small pattern before it cuts (dithering), and the mean comes out right. Only for the amount: with the colours dithered as well, every triangle made what was there grow a little, even where it gave no light.
- **The triangles from the model's beginning.** With a true sum the order does not matter; on the layer the last one wins. Ours went from the end of the model's list to its beginning, because each new triangle is put at the head of the chain. For a solid model the depth puts that right, but a light is a single place of the table. Now a light's triangles are written from the end of each part, so they are drawn from its beginning. In this fire that is close to what the original does, which puts each one in its place by depth; for another model it need not be. It costs nothing, and it is the change that is seen most: the yellow heart of the fire is back.
- **The ends of the lines of colours** are purer, (255, 255, 104) and (104, 255, 255): orange has no blue, and with the old ones it had.

In the model all this brings the 0.95 to 0.70 (0.79 without the order). What is missing is still the same fault, smaller. The true cure is a sum for each colour that stops at white, and the blender has none.

**What did not work.** Before looking at the order of the triangles, each group of lights was given two lists, for the "hottest" texture to go last, over the dim ones. It sounds right and it did nothing: the two textures of this fire measure the same (35 and 33), because each has a bright half and a dark half. Only printing those two numbers told it.

### A light that was cut by the floor

In `07` a big flash was cut along a straight line, where the floor begins. Three guesses at its depth had changed nothing. The list of the original's commands said why in a minute: it draws that flash **after everything**, the hero included, though its middle is as far away as the wall behind. The game gives each object a base, from which the depth is taken, and the base of this one is 284 places nearer than the others'. There is a second flash in the very same place, a small one, with the usual base.

Ours knew the base when it put a new list in the order. But lights at about the same depth share a list, and depths were compared without the base: the big flash went to the small one's list, behind the floor. Now it is the places that are compared. That was not enough: with five lights the squares of the picture were used up, and then a light goes with the nearest one in any case. So a light whose base is beyond the end of the table, which is how the game says "over everything", may have its own list with up to twice the squares. The flash now shines over the floor and the hero, and has its white middle back.

### A crystal with a fire in it

In `03` the hero may be caught in a crystal with a fire inside: 140 triangles of plain red and orange light, no texture, three or four of them over every dot. In the original the red reaches the top and stops there, and the green of the next ones goes on adding, so it ends up yellow. Ours was pink and orange: as commands, each triangle took part of what was under it. Now, with rich lights, it goes to the layer, whatever its size. Two things were needed:

- **Light without a texture** has a mode of its own there (number 7), with the amount dithered like the others'. Its green and blue are made a quarter stronger, for what piling up loses.
- **Two places in the order** (`light_pair`). The crystal stands among others, which have some of its light in front and some behind. With one place for all of it, those others came out as if there were no fire around them. So it has two lists, one for its nearer half and one for the other, each with its place in the game's order. The second processor deals the triangles out with what it already had: the place of a triangle in the table is a base less its depth, and here the unit of depth is the distance to the crystal's middle, so that the answer is 0 or 1. The same day the cut was moved nearer. At the middle, nearly all the fire was in front and the crystals in it did not show: one yellow stain, where the original has pink and orange faces among the flames. Thirteen ways were drawn beside the original, moving the cut and the two places (m): in the fire's part of two pictures, 9.6 and 9.5 apart (of 255) with the cut at the middle, 7.6 and 8.0 at 85 hundredths of its distance, and worse again from 80 on; moving the places did not help. It costs the drawing chip no more lights. What stays is that the flames' edge is smoother than the original's, which gives each triangle its own place: that would take more lists, and each is another sum in one of the heaviest moments there are.

The steps are the mean difference from the original, of 31, in two pictures in a row:

| Level file, frames | Before | Now |
|---|---|---|
| `05`, 6,200 and 6,202: explosion | 2.57, 2.29 | 2.20, 2.27 |
| `07`, 6,290 and 6,292: flash | 2.94, 2.55 | 2.45, 2.36 |
| `03`, 5,220 and 5,222: crystal | 1.21, 1.51 | 1.22, 1.27 |
| `27`, 7,200 and 7,202: crate in the fog | 1.83, 1.95 | 1.82, 1.94 |
| `18`, 6,250 and 6,252 | 2.38, 2.33 | 2.36, 2.31 |
| `1B`, 6,200 and 6,202 | 2.59, 2.61 | 2.58, 2.59 |

They are of pictures of 640 by 480 beside an original of 512 by 240, so some two steps are only that.

## Every level with the new look (1-1-2027)

With 640 by 480, smooth textures and edges, straight textures and rich lights on from the start, the level files were looked at again beside the original, two moments of each (some frames after 6,000 and after 9,000; `3A` left out, which ends in a loop of the original's, and `02` at one moment only). Not the picture in memory this time, but ares's window: half of what makes the edges smooth is in the video chip, and a picture printed from memory does not have it. Most are between 0.3 and 2 steps of 31 from the original. What was wrong, and is mended:

- **A black disc on the aeroplanes' noses** (`13`, `17`, `1F`). A texture can have solid texels and texels that only add light, and which of the two a piece is was decided by counting colours in its *palette*. But palettes are shared: the one of the propeller's glow has more solid colours than the other kind, and the glow uses none of them. Now the piece's own texels are counted, 64 of them (`texels_of` in `n64/draw.c`).
- **A gun's sights half see-through** (`05`). Solid lines over a clear glass, in one texture, mixed half and half with what is behind. Drawing in two goes, first the solid texels and then the others, was there for light that adds and for what takes away; now for half and half too.
- **Hardly any shadow on a dark road** (`14`, `15`, `20`). The original takes a fixed amount from the ground; our blender can only keep a part of it, and the part had been measured over grounds of middle brightness. A tenth less of what is nearly black cannot be seen. Now the brightness of the ground at the shadow's corners is read in an earlier picture, and the darker it is, the more of it is taken (`ground_light`). The first formula weighed red, green and blue alike, and over a blue floor (`22`), where only one of the three has anything to take, the shadow was a black hole: the brighter of the three now counts for more.
- **A beam of light that read the wrong place.** To add to what is behind, `over_ground` reads an earlier picture; it did not know that the picture can have more rows and columns than the game's, so at 640 by 480 it took its colours from elsewhere.
- **Lines under the energy bars, brown rims round the portraits, and thin things that disappeared:** [chapter 15](15-options.md#smooth-textures), "Smooth textures" and "Smooth edges".

**What the mending cost, and how it was taken back.** The first version made every second of `05` and `10` 36 ms longer, with next to no more work in it. Two busy functions, `command` and `convert`, had outgrown the room that the list of places leaves them (chapter 6, "Placed from what really happens"), and `command` now lay over the next one in the cache. What is seldom needed went out into functions of its own (`rectangle`, `rim_of`, `solid_or_light`), both ended smaller than they were, and the times came back: 632 ms of work in a second of `05` before and now, 791 and 793 in `10`, and the same worst second in `1B`, 878. So after touching a busy function, look at its size too.

### Nearer to the original for little

A second round, the same day, went through the list of what was left and took what asked for no time of the chip and hardly any memory. The idea behind most of it is the same: if the hardware's formula is fixed, choose what goes into it.

- **A true sum, and a true subtraction.** The blender gives front × a + back × (1 - a), with one "a" for the three colours. But if the front is made *from* the back, front = back + light / a, what comes out is back + light exactly, each colour its own; and with a minus, back - light, just as exact. `over_ground` did it for lights without a texture. Now it does it for those whose texture is one dot and for what takes away, reading the back in an earlier picture at the corners. So the energy bars turn from pink towards yellow over the grass (`13`), as in the original, and the footprints in the snow are violet (`03`), since they take more yellow than blue. Where the ground inside the polygon is not like the ground at its corners there is an error, as big as "a". So the smallest "a" that the sum allows is used. A very big light keeps an even smaller one: with more, the sun's glare over the whole picture (`13`) showed the line between its own two triangles across the sky. And for the panels behind the portraits (`0A`, `28`) the darkest corner stands for all four: one corner was over the portrait's yellow hair, and the whole panel came out brown. (2-1-2027: it was 120 ms of the busiest second of `03`, for the 140 triangles of the crystal there. With rich lights those are on the layer now. For the rest, and for 4 MB: a light of a few dots reads what is behind once and not at each corner; one that adds less than a step of 31 is left alone; and the divisions, up to 18 for a triangle, are products with a table of inverses.)
- **It was tried for every light with a shape too** (rings, foam, sparks) and taken out: 38 ms of every second of `10`, for a difference that could hardly be seen. Those keep the quarter of white that stands for what is behind.
- **Objects brighter than their texture** (`2A`, the fruit of `10`). In the game 128 means "as the texture is", and an object's colours go up to twice that; our combiner multiplies by one at most. It can go twice as far in two cycles a dot, and the scenery does that, but nearly every object has some such colour, and twice the cycles for all of them is more than the chip has left. It is not needed. Most of those textures are dark, so their palette is made as bright as it can be and the corners' colours darker by as much (`lifted`, `Tile.lift`). The product is the same, and there is room over 128. A texture that already has white in it gains nothing: about half of what `03` has over 128 is right now, nine tenths in `10` (counted by area in the lists of the original's commands).
- **A boat's wake in bands** (`0D`, `19`). The sea, which in the original only adds light, is a cover here ("The land and the sea"), so a square of sea drawn after a piece of wake hid part of it. With light that only adds the order does not matter; with a cover it does. The wake goes two squares of the sea nearer in the drawing order (`FOAM_AT` in `runtime/n_wake.c`), on the N64 only.
- **A far building that was grey while it appeared** (`20`). It is a picture of many colours that the game adds to the sky, a little more each time, and here a texture of light has one colour. If none of its texels is dark or a hole it is no light but a picture (`Tile.many`): it is drawn in its own colours, as much of it as the game would add, *in place* of that much of the sky. It is a little darker than the sum and it ends exactly where the whole building begins. Two attempts went nowhere because they were made on the objects' road and on the commands': the list of the original's commands said in a minute that the building is scenery.
- **White rings on dark water** (`10`). Their texture is a grey no brighter than 9 of 31, where one unit less in one colour is already a tenth less. "How near to white" took that for a colour, and made the other texels wholly white. The limit under which a grey is a grey is wider now (`GREYS`), and the rings are the blue-green of their corners. It also took away a step of colour between the pieces of the wake, whose greys were a little pink or a little green.
- **A shadow that turned pale beside a white line** (`14`). The ground's brightness was read at the four corners of the shadow and averaged: with two corners on the painted line, the shadow was pale all over, also on the dark road where the hero was. Now each corner has its own amount, and the shadow goes from one to the other (`ground_light`).
- **Black dashes on the top line** (`0B`, `0D`, `19`, `1D`): not a fault of the picture but of smoothing its edge, [chapter 15](15-options.md#smooth-edges).

These are small things in a big picture, so the mean of the whole hardly moves. Steps of 31 from the original in the piece of the picture where each one is, before and after:

| What | Level file and frame | Before | After |
|---|---|---|---|
| bar | `13`, 9,090 | 4.64 | 3.87 |
| bar | `05`, 6,290 | 3.39 | 2.44 |
| footprints | `03`, 6,200 | 0.72 | 0.64 |
| panels | `0A`, 6,060 | 2.56 | 2.34 |
| panels | `28`, 6,060 | 2.73 | 2.53 |
| colours over 128 | `2A`, 6,060 | 2.41 | 2.18 |
| rings | `10`, 6,100 | 1.03 | 0.97 |
| far building | `20`, 9,090 | 3.09 | 2.92 |
| wake | `19`, 9,090 | 1.18 | 1.10 |
| wake | `0D`, 6,060 | 0.86 | 0.78 |
| shadow | `14`, 6,088 | 0.87 | 0.79 |

**What it costs.** The drawing chip's second is the same (787, 760 and 663 ms in `05`, `10` and `1B`; 784, 761 and 661 before). The main processor's has 16, 21 and 27 ms more of work in it (648, 814 and 847), and is as long as before, 1,001 or 1,002 ms. Of those, some 10 in `10` are the new work itself; the rest is spread over functions that did not change, which wait more for the memory because others moved in the caches, and that is settled when the list of places is made again (chapter 6, "Placed from what really happens"). The program has 3.0 KB more with the Expansion Pak and 1.8 KB without. On the way there the first was 8 KB, for 40 bytes too many: the variables begin at a multiple of 8 KB, and the code had just gone over one.

**Does it flicker?** What is read from an earlier picture could jump from one picture to the next. Eight pictures in a row of `05`, `10`, `14` and `1B`, out of the console and out of the original: for each dot, how much it leaves and comes back in three pictures in a row. Out of the console it is less than out of the original in `05`, `14` and `1B`, because smooth edges and textures tremble less, and about the same in `10`; and in the map of where it happens there is no polygon that stands out.

**With the Expansion Pak taken out** nine level files (`0A`, `10`, `13`, `14`, `18`, `1B`, `1D`, `1F`, `2A`) were looked at from power-on. They are the same picture with paler lights, which is how that build is meant to be.

What stays, because the chip cannot do it or because three attempts did not find the way:

- Small lights of objects are paler than the original's: their sum is done by the second processor, which does not know what is behind.
- A big light is cut by the floor in a straight line in some moments (`07` at 6,290). It was thought to be because all its triangles have the depth of its middle. But neither the depth of its nearest corner, nor half way there, nor the place of its first triangle in the drawing order changed the picture at all, so it is something else: perhaps the floor's own place in the order.
- The bars are still a little darker than the original's, and over snow (`17`) pink where it has them nearly white: the back is known only from a picture where they already are, and where the sum was cut at white nobody can say what was under it.
- What takes the same of the three colours and is big, or is a shape (shadows, a whole picture that goes dark), still takes a part of what is behind and not a fixed amount.
- With twice the lines, a crack of half a dot between two polygons that do not share a corner can be seen as a black hair (`12` at 9,090). The original has the same cracks, and at its 240 lines hardly any dot falls in them. Closing them would mean to know which polygon is beside which, or to draw every one a little bigger, and then the smooth edges would be painted twice.

### The other two discs (2-1-2027)

The European and the Japanese disc were looked at the same way: every level file at a moment after frame 6,000, and besides it the titles, the pause, the screen where a name is written and the names that the hub shows, because what those discs have of their own is mostly text, and a picture of 256 lines on the European one. `tools/look.py` does it with `REGION=eur` or `jpn` and `WINDOW=1`, and now says which three places of a picture differ most: a small thing that is wrong hardly moves the mean. All the texts, counters and bars were right. Four things were not, and all four belong to the three discs:

- **Buoys with a pale belt** (`0D`, `19`, `21`, `27`). A buoy is an upright square of 64 by 64 texels: its upper part is solid, what is under the water only adds light. Such squares go as two strips of 32 rows (`first_rect_quad`), and the question "solid or light?" was asked once for each. The lower strip has a little of the first and much of the second, so all of it was light, and the coloured belt over the water with it. Strips are now drawn in two goes when they have both kinds, as polygons were already. It is a fault of our own making, a day old: before counting the piece's own texels the answer came from the palette, and happened to be right.
- **A pale patch on the pause screen's frame, and two pale bars at its sides.** The frame round the glass is a picture with solid texels for the metal and black ones, marked as "adds light", for the hole. Black light adds nothing: it is the artist's way of saying "here is a hole". But it counted as light, and where the hole was the bigger half the metal was added to what was behind it. Marked texels that are black no longer count when the piece adds or takes (`texels_of`). It also saves a second go where there was nothing to draw in it.
- **Black faces on the crystal of the pause screen.** A polished thing shows its far side through the near one, and the original puts the far side two places farther in the table of what is drawn when (ten for glass). Our program for the second processor took those two places away *before* keeping the result inside the table, and the original after. The crystal of the pause is so near that all of it ends in the table's last place: both sides had the same one, and the dark far side covered half of the near one. Now each of the two has its own last place. They travel with the base in one word, 16 bits each, so the program is one instruction longer and its working memory not at all. This one could be seen on the PC without any console: `R64_NATIVE=objects` showed the same black faces.
- **Duller smoke** (`10`, at 6,060). Widening the limit under which a grey is a grey (`GREYS`, above) mended the dim rings on the water and took the white out of bright smoke, which is a very slightly blue grey. The wider limit is now only for dim textures, which are the ones that five bits round badly.

Writing the third one brought a lesson: the same word was filled in at two other places, for the hero's shadow and for big lights, and both vanished in the next pictures. The mean difference had gone *down*, because the black faces weighed more than the missing glow. It was the picture that told.

| Picture | Before | After |
|---|---|---|
| `19`, 6,060, European | 1.26, worst square 6.9 | 1.16, 3.8 |
| `0D`, 6,060, European | 1.48, worst square 5.5 | 1.51, 3.5 |
| `10`, 6,060, European | 1.67, worst square 7.6 | 1.42, 7.0 |
| pause, 6,150, Japanese | 2.03 | 1.93 |

(The Japanese pause keeps most of its difference in the letters, whose colour goes up and down and is not at the same point on both sides.) The four together are some 470 bytes of program with and without the Expansion Pak.

What stays is what the list above already says, and looks the same on the three discs: small lights paler than the original's (smoke, the white glints of gems and crystals, lightning), and the far hills of `1F`, purple in the original and brownish here, because a veil that takes the same from the three colours takes a part of them on this console.

**With the Expansion Pak taken out** only `0D` was looked at, from power-on, on both discs. The buoys are right there too. One thing was seen on the European disc and is not explained yet: in 12 of 280 photographs of the window the last lines, always from the same one down (some nine tenths of the way), still had the picture before. None on the Japanese disc, nor on the European one with the Expansion Pak. Most likely it is the photograph, taken while the emulator's window was being filled, and not ours, by what the program does: the screen changes picture only in the interrupt at its line 2, before the first line that is seen; if that came late, the cut would be each time at another line, with the new picture below and not the old one; and nothing of ours paints or copies a picture line by line, so one shown too early would lack things all over, not its last lines. It has not been seen on a console, which is where it can be settled.

## Few calls, many triangles

Counted by calls, nearly everything was on the second processor. Counted by triangles it was not, and that is what the main processor pays for (24-12-2026):

- **Reflections of a turned model** (`10`). 49 calls in four seconds, one in six of the reflections, but each of them the whole hero, drawn twice: 37,800 triangles by commands. Their corners are turned by a second matrix before the usual one, so that the water is a height. Two turns, one after the other, are one: the main processor multiplies the two matrices (`two_turns`), and for the picture upside down puts the change of sign and the water's height between them. The second processor only had to learn that "up", for the cut, may be any row of three numbers and not the model's y.
- **Things made of light** (`13` and `03`: one object call in four in `13`; half of those of `03` have no texture). A command routine we had never written (`8003EA9C`): the usual one, but the triangle always adds to what is behind it. It is the same model with another number in its textures (`GLOWS` in `runtime/objects.c`). Those with no texture went back to commands when this was joined with the true sum of the section before: on the second processor the beam of fire in `03` was dull again (0.61 steps from the original, 0.48 by commands), and it costs 27 ms per 60 frames there.

Smaller, in the same round:

- Polygons whose texture has four sizes need two places in the table of known ones, and in level 1 one in twenty-five found both of its choices taken, so its record was written again in every picture. Now it may use the next two places as well (`new_place`): `record` and what it calls, from 37 to 22 ms per 60 frames.
- `hand_over` notes that a polygon is in use a few pictures ahead, one write in place of nine, and keeps in local variables what it asks for with every polygon: 109 to 100 ms in level 1, 132 to 117 in `10`.
- The corners of the hero's shadow are projected in one loop that keeps the matrix in registers (`gte_shape`): the shadow, from some 45 ms to 34 in level 1.
- A page from the cartridge goes from where it was unpacked to the game's memory, and not through a sector of an imaginary disc: about 70 ms less for eight pages.

| Level file, from frame | Mean, before | Mean, now | Worst second, before | Now |
|---|---|---|---|---|
| `10`, 6,000 | 1,099 | 1,029 | 1,306 | 1,084 |
| `13`, 6,000 | 1,174 | 1,081 | 1,271 | 1,164 |
| `03`, 6,000 | 1,035 | 1,013 | 1,214 | 1,098 |
| `03`, 9,000 | 1,101 | 1,093 | 1,777 | 1,712 |
| `05`, 6,000 | 1,136 | 1,104 | - | 1,174 |
| level 1, 14,820 | 992 | 999 | 1,018 | 1,036 |

Milliseconds per 60 frames, in ares' timing, before the code is placed again. Level 1 is at full speed: what it saves it waits. Against the original's commands, `samepicture.py` gives 0.09% in `10` and 0.00% in `03`, `13`, `0B` and `0F`.

The worst second of all, `03` from 9,360 to 9,420, is not play: the hero has just lost a life, and the game brings eight pages before going on. 625 of its 1,700 ms are the LZMA decoder. It would take them spread over the seconds before, or a pack that is quicker to open and does not fit.

Everything of the day joined and the code placed again: `10` 1,005 (worst 1,028), `13` 1,053 (1,128), `03` 1,032 (1,223), `03` from 9,000 1,100 (1,714), `05` 1,089 (1,148), level 1 999 (1,031).

What gained nothing: `polished` and other loops that ask for a hook through a global variable at every triangle got 30 ms *worse* when an unrelated change moved that variable on top of what they write; asking once, before the loop, gives those back and is safe from the next change. And functions that grow out of their place in `code_usa.ld` push everything behind them: +100 to +250 ms at first, in a build that did less work. The grown ones are now at the end of that file, each at the same place of the cache, until `tools/cachetrace/again.sh` is run.

## Beside a portal

In the warp room, next to a portal, one object call in four went back to commands (24-12-2026). All were the portal's glass: polished models whose triangles are seen from both sides, each side with its own look. From the front the glass adds its light; from behind it takes light away (glass) or is solid (other polished things), shines less, and stands a little nearer in the table.

- **Two triangles of one side.** The model's list is walked as before, but such a triangle is written twice: the second is turned round, has its own entry in the texture table and the other base of the table, which a polished model did not use (`BOTH_SIDES` in `runtime/objects.c`). Of the two, the second processor drops the one that looks away, as it always did, so its program did not change. At most 1,032 triangles are drawn in a picture there; there is room for 2,176.
- **What lasts and what passes, apart.** The colours of polished things are written anew for every picture, and in the same memory as the models they made everything in it grow old sooner: models that had not changed were made again. The end of that memory, 128 KB, is now only for what a single picture needs (`object_passing`).
- **The fog's colour.** One model is drawn twice in a picture with two fogs, and its 42 textures were made ready again each time. A polished thing has the fog in its light already, so it no longer asks.
- **The shadow comes before the hero.** In every picture with a new pose, about half, the hero's shadow found the pose not unpacked yet and went the slowest way there is, corner by corner. Now it unpacks the pose itself, and the hero finds it done. This one is for all levels.

| Level file, from frame 6,000 | Mean, before | Mean, now | Worst second, before | Now |
|---|---|---|---|---|
| `04` (beside a portal) | 1,312 | 1,143 | 1,556 | 1,437 |
| `0A` (beside a portal) | 1,224 | 1,115 | 1,446 | 1,391 |
| `02` | 1,014 | 1,010 | 1,112 | 1,091 |
| `10` | 1,063 | 1,096 | 1,131 | 1,171 |

Milliseconds per 60 frames, in ares' timing, before the code is placed again. In `10` a second runs 20 ms fewer of instructions and waits 63 ms more for code that now falls elsewhere in the cache. On the PC the lists agree with the commands: 0.00% of the pixels differ beside the portal of `04` and in `02`, 0.04% in `0A`, 0.11% in `10`.

What gained nothing: remembering the painted colour of each direction, not only the light. Three triangles in four have a direction of their own, so 4 ms went and the mean did not move. It was taken out.

## The slowest levels (24-12-2026)

Level files `27` (the sea at dusk) and `04` from frame 3,600 were over 1.1 seconds per 60 frames. Four things were left on the slow road:

- **Objects standing in water.** Sand banks and floating crates are cut at the water, and what is under it is darker. That is the reflection's cut without the mirror: the object is handed over twice, once keeping what is over the water and once, with the height and its direction turned round, what is under it (`BOTH_HALVES` in `runtime/objects.c`); or once, if what is under it is not drawn.
- **The lists that call the objects.** `drawn_list` (`runtime/n_draw_list.c`) now prepares nearly every kind of entry itself and enters the drawing loops as plain C.
- **Animated scenery.** In `04` some 115 polygons a picture have a texture that is one of 8 or 16 pictures in turn, another one each time. Each was worked out again for the occasion. Now each picture of the series keeps its own record, as each size of a texture already did (`SERIES` in `runtime/world.c`).
- **The hero's shadow** went the slow way whenever its pose had not been unpacked for the object; now it unpacks it.

Milliseconds per 60 frames in ares, with the functions where the old placement leaves them:

| Moment | Mean before | Mean now | Worst before | Worst now |
|---|---|---|---|---|
| `27` from 6,060 | 1,323 | 1,004 | 1,436 | 1,038 |
| `04` from 3,660 | 1,146 | 1,095 | 1,281 | 1,250 |

A quarter to a third of what is left is waiting for code to arrive from memory, so the placement has to be made again: `tools/cachetrace/again.sh` now also looks at a second of each of these two.

**A mistake the checks did not see.** The first version drew the nearest sand bank with the wrong matrix: the one for a turned object was set only on the way through the mirrored drawing. `R64_NATIVE=check` compares the road by commands, not this one, and said 0 differences; the picture beside the original's showed a black hole at once. After the correction the picture of `27` is 0.59 steps from the original, 0.54 before all this: what is left is on the edges and textures of the objects that changed roads, because the second processor places corners in quarters of a pixel and the game in whole ones.

## Made again for nothing

In level file `1B`, 80 to 100 ms of every second went into preparing objects that were prepared already (24-12-2026). A model's triangles and a pose's corners are kept ("The objects too"), so why? Writing down the reason each time gave three:

- **An animated light repainted its whole model.** The colour of a texture that adds light is partly in its triangles' corners. When its next picture has another tint, the model was painted again: 402 triangles, for a lamp of a few. Now only the triangles of the textures that changed (`paint_these`, `walk`).
- **A pose was not recognised.** The packing gives each corner as a difference from the one before, so a kept pose was good only if the corner *before the first* was the same: whatever the last object had left there. But the first corner nearly always comes with all its 8 bits and does not look back; then it does not matter. Poses unpacked in a second: from 67 to between 22 and 32. (5,500 poses accepted by the new rule were unpacked all the same, on the PC: no byte different.)
- **What is in use grew old.** The memory for all this is given out round and round, and nothing is used after half a turn. So a model that never left the screen was made again every half turn. Now, at three eighths, it is copied to the front.

| Milliseconds of `game` per 60 frames, to frame | 3,660 | 3,720 | 3,780 | 3,840 | 3,900 | 3,960 |
|---|---|---|---|---|---|---|
| `1B`, before | 980 | 1,026 | 907 | 821 | 867 | 794 |
| `1B`, now | 906 | 939 | 859 | 780 | 792 | 696 |

It is for all levels: 10 to 50 ms a second in `03`, `10` and `18`. The functions are not placed again yet.

## The hero's shadow is one more object

Four slow moments (`04`, `1E`, `03`, `10`) had one thing in common, spread over five names in the profile: the hero's shadow. Its corners were turned by the main processor (`gte_shape`), its triangles written as commands (`sil_draw`), read again (`draw_silhouette`), written once more for the second processor (`run_add`) and pushed out of the cache: 55 to 146 ms of every second.

The second processor already turns that same model, in that same pose, to draw the hero. So the shadow is now an `ObjectCall` like the others (`sil_list` in `runtime/objects.c`), with three differences:

- **A copy of the triangles,** all white, with no texture and no fog. It is made once per model.
- **A table of its own, of one place.** A white silhouette has no order, so all its triangles hang from one chain. Each shadow of a picture has a number, and that is its place in a short table (`shadow_heads` in `n64/draw.c`), apart from the one of the scenery.
- **A mark in the game's table** where its commands would have been (`GPU_SHADOW_LIST`): on arriving there, with the drawing place already set to the shadow's small picture, the chain is drawn.

**A field left unsaid.** When light that adds came, `ObjectCall` got one field more, "this object is a light", and the function that draws the objects sets it. The shadow's did not. It then had whatever was in that place of the stack, and lights are drawn half as wide: so in some ROMs the shadow was half as wide and to one side, always, and in others it was right, with no change in its own code. It was found by chance on 31-12-2026, looking at something else, and no test could see it, because the PC does not draw shadows this way. Lesson: whoever adds a field to a structure that is filled in by hand looks for every place that fills one.

The first shadow after a change of drawing box still goes the old way, because only its commands tell where that small picture is. (`NO_SHADOW_LIST`, the option it was measured against, is no more.)

Of six pictures out of the console, before and after, three are the same to the last pixel and three differ in 39 to 76, all on the shadow's edge: the second processor keeps a quarter of a pixel where the old way had whole ones.

**Polished things** were the second thing two of them shared (`1E`, `03`). Each triangle has one colour, but it went through memory as three equal ones, by a function made for three different ones that saved registers it hardly ever used. `paint_one` takes a colour and gives a colour; and the sum for red, green and blue is written out three times, for as a loop it went mostly into counting. 80 ms to 64 in `1E`, 70 to 57 in `03`.

| Milliseconds of `game` per 60 frames, six seconds | Mean before | Mean now | Worst before | Worst now |
|---|---|---|---|---|
| `04` from 3,660 | 922 | 809 | 1,030 | 944 |
| `1E` from 6,060 | 882 | 807 | 991 | 905 |
| `03` from 6,060 | 862 | 782 | 1,002 | 924 |
| `10` from 6,060 | 891 | 862 | 939 | 896 |

The functions are not placed again yet, and 210 to 270 ms of each second are waiting for code.

**Tried in `hand_over`, and out again.** Its loop has more to remember than the processor has registers, so it seemed worth giving the usual polygon a loop of its own, that keeps everything in them and leaves the rest to the old one. The lists came out the same, nine polygons in ten stayed in the short loop, and it gained nothing: 145 ms before, 152 after, in `10`. Counting instruction by instruction said why: a third of the time is two waits for each polygon, to bring the 32 bytes of its `Known`, and no loop saves those. Nor did asking whether a polygon's *middle* is on the screen before looking at its corners: it never erred, and cost what it saved. What could still help is making `Known` fit in 16 bytes, one line of the cache. Worked out on 31-12-2026, and left: the misses on `known` are 19.5 ms of each second in `10`, so half of them is 10 at most; the name, the middle, how far the corners reach, the record's number and when it was last used already fill the 16 bytes, with nothing left for the texture and its turn, which are looked at in every picture too (so the second line would be read again); and packing fields in 12 bits costs instructions for each polygon that eat into what is saved.

## What comes next

The depth of every corner, which the original throws away and which correct perspective needs, can now travel with our own polygons. Water reflections and cut models (unlike the unclipped flat mirror above) are still made on the main processor: on the RSP, like the other objects, that work would leave the processor (not tried).
