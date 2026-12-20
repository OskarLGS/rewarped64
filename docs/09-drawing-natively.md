# 9. Drawing with our own code

Chapter 6 ended with a number: inside a level the N64 needs seven times the speed it has, and more than half of the time goes into one job, turning the level into drawing commands. No tuning of translated code gives that. The job has to be understood and written again.

This chapter covers the first piece: the scenery.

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

That makes replacing it easier than it looks. Our routine reads the same addresses. If they are the plain set, or the water set, it does the work; for anything else it answers "not mine" and the translated routine runs as always. Effects can be added one at a time, and nothing is ever drawn wrong for lack of one.

## Ours

`runtime/world.c` is about 200 lines of C for what the original does in some 1,000 instructions, and it produces **the same commands and the same table, word for word**. It is quicker for two reasons:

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

| Run (USA disc) | Times drawn | Left to the original | Different |
|---|---|---|---|
| Recorded session, 21,157 frames | 8,900 | 2 | 0 |
| All 42 level files, automatic player | 140,685 | 16,182 | 0 |

Zero differences can also mean a test that does not look. So one digit was broken on purpose (the divisor that averages a triangle's depth, by one part in 1,365): 8,371 of the 8,900 drawings came out different, and the first report pointed at a link in the table.

The 16,182 left to the original are nearly all in four level files, `0E`, `1C`, `24` and `25`, which use effects not written yet. The other discs have not been run through this comparison.

```sh
R64_NODRAW=1 R64_NATIVE=check build/pc/trace.exe <exe> <image> 999999 build/level1b.rec
```

## The shadow that landed on the screen

The picture from inside level 1 that chapter 6 was waiting for arrived, and the hero still stood on a dark square. The transparency was not to blame this time.

The hero's shadow is made in two steps. First the game draws him again as a flat silhouette, seen from below, **into a corner of video memory that is never shown**. Then it uses that corner as a texture, laid over the ground. On the original both steps are the same thing, drawing into video memory. Our console version sent every drawing command to the screen, so the texture was never made.

`gpu.c` now looks at where the game has told the chip to draw. If it is below the picture on display, the drawing is a texture in the making: the software version of the chip draws it into our copy of video memory, and the tiles made from that area are forgotten. The software drawing of triangles also got cheaper, since now it runs on the console: the test of which side of each edge a pixel lies on is carried along the row by additions instead of being worked out afresh. On the PC, video memory at five points of the reference session is identical before and after.

## What it gained

Two ROMs from the same code, one built with the switch off (`EXTRA=-DNATIVE=0`), playing the same recording in the emulator. Time for 60 video frames, in milliseconds, standing in level 1:

| Video frame | The game's routine | Ours |
|---|---|---|
| 5,160 | 15,397 | 12,904 |
| 5,220 | 15,526 | 12,987 |
| 5,280 | 15,398 | 12,888 |

A sixth less. It was a third of the game's instructions there, so why not a third of the time? Because most of the time was never the game's: it is what we do with its commands afterwards, and that has not changed yet. (The emulator's clock can be trusted for this: the same ROM run alone and next to another emulator printed the same times to the millisecond.)

And the shadow now has the hero's shape.

## What comes next

The commands are still made only to be taken apart again: `n64/draw.c` reads each one back and turns it into the N64's own. The next step is to skip that for the scenery: keep a short list of polygons in our own form, with the depth of every corner, which the original throws away and which correct perspective needs. Then the same treatment for objects.
