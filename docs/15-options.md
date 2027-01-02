# 15. A page of options

Until now every choice was made when the ROM was built. This chapter is about letting the player choose: a page of our own, inside a game that knows nothing about it, with the size of the picture, ways to change its look and, on the European disc, the language. It dates from 27-12-2026 (the lights, from 30-12-2026), for the N64 only, and has been run in ares and nowhere else.

| Row | Choices | From when |
|---|---|---|
| Look | as on the PSX, best of N64, your own | at once; with a moment of black if the picture's size changes |
| Picture | 512×240 (the original's), 512×480, 640×480 | on pressing A, after a moment of black |
| Textures | sharp (the original's), smooth | at once |
| Warping | on (the original's), off | at once |
| Edges | sharp (the original's), smooth | at once |
| Shapes | steady, wobbly (the original's) | at once |
| Lights | simple, rich (nearer the original's) | at once |
| FPS counter | off (the original's), on | at once |
| Language (European disc, with two in the pack) | those the cartridge has | at once |

## Two looks, and your own

Seven rows about the picture are many for somebody who only wants the game to look as it did, or as well as it can. So the first row (31-12-2026) sets them all at once:

| | As on the PSX | Best of N64 |
|---|---|---|
| Picture | 512×240 | 640×480; 512×240 where that does not fit |
| Textures | sharp | smooth |
| Warping | on | off |
| Edges | sharp | smooth |
| Shapes | wobbly | steady |
| Lights | simple | rich, in the builds that have them |

**The look is not kept anywhere.** It is worked out each time from the other rows (`look_now` in `n64/page.c`): if they are those of one of the two columns, it says so; if not, "your own". So there cannot be a look that says one thing and rows that say another, whatever the order in which they are touched. Left and right only go to one of the two: "your own" is a result, not a choice. The counter and the language have no say in it.

**What one gets without touching anything is the best of N64** (1-1-2027). Until then a ROM started for the first time was as the original in all but the shapes, and the rest was for whoever went looking for it. Then the author saw the comparisons side by side and chose smooth textures, no warping, rich lights and smooth edges from the start; and, with the Expansion Pak, 640 by 480 by itself: who has put the box in should see it without opening a menu. Without the box there is no room for the bigger picture (640 dots across are 108 KB more for the two, and under 30 KB are free in the worst level) nor for the layer of the lights. There the smooth edges are what makes the picture finer, without a byte more.

Two things had to be thought of:

- *What the cartridge kept from before.* The ROM writes its options at every start, touched or not, so a cartridge used before had "512 by 240, sharp, warping, sharp, simple" kept as if somebody had asked for it. Now what is written carries a mark. Without the mark those are taken as never chosen, and with it they are obeyed. Whoever had left one of them so on purpose has to do it once more.
- *The box that comes and goes.* Without it the size is the original's, and that used to be written too: with the box back, the picture stayed small. Now what is kept is the size that was wanted, and it comes back with the box.

For the old look in a build, to compare times or pictures with those of before: `EXTRA="-DPICTURE_SIZE=0 -DFILTER=0 -DSTRAIGHT=0 -DLIGHTS=0 -DSMOOTH=0"`. The first two games have no page and stay as they were.

A change of size takes the picture away for a moment. The row writes all the values first and asks for the size once, so there is one moment of black and not one for each thing; between two looks of the same size there is none.

With nine rows (ten with two languages) the logo no longer fits above the heading: it stands beside it.

## Where the page goes

The game has a pause menu, but it is a program in the game's own script language, drawn by the game's own objects. Adding lines to it would mean writing new script for each disc. So the page is **ours from end to end**: `n64/page.c` draws it with the graphics chip on top of a finished picture, covering it all, and the game goes on underneath without knowing. While the page is open the game is told that nobody is touching the controller. That is all it takes to keep it still, and it means that nothing of the game's state changes: whoever opens the page and closes it again plays on from the same place.

There are two ways in.

**From the pause, with L.** A word in the game's memory says whether it is paused. Half a second after it changes, when the game's own pause has settled on the screen, a small line says so at the top left: "L: MORE OPTIONS". ("More", because the pause has an OPTIONS of its own, for sound and vibration.)

**From the title, with a third line.** The title's menu says "new game" and "load game". On the USA disc it can also show a third line, the hidden way into the bundled demo of another game, which our cartridges leave out (chapter 8). A word in memory says whether that line is shown, and the menu looks at it when it appears. So we set the word, write our own text over the line's, and the game itself draws it, colours it and moves the cursor to it. We only have to notice that somebody presses the button while the cursor is there. The cursor lives in the menu's object, which can be anywhere in memory; it is found by what is always the same in it, the address of its code. Looking for it takes some 30 ms, so it is done only when a button is pressed, and the place is remembered.

**While the page is open, the title waits.** Left alone for half a minute, the title plays its demo, whatever is being pressed. And the title did not know that there was somebody reading our page over it, so the demo started behind. The menu's object keeps two times: now, and when it came. While the page is open the second is made the same as the first, so the half minute starts again when it is closed. (Tried on the European disc: the page open for 3,900 frames and no demo; closed, the demo came 1,500 frames later. In the original it came after 1,800 whatever one did.)

On the Japanese disc the third line is there already, always shown: "extras", the way to two other programs that the cartridge leaves out (chapter 11, "Japan"). So it only has to be given another text and another errand.

## What it is painted with

- **The sky** is ours, made by `tools/page.py` when the ROM is built: 64 by 48 dots, stretched to the whole screen with the chip's smoothing, which is all that a soft background needs. The stars are drawn one by one, move at different speeds and twinkle.
- **The logo** is the project's.
- **The letters are the game's**, and they are not in this repo. `tools/page.py` takes them from the player's own disc when the ROM is made, as the rest of the game is. They are grey there, and the game colours them from top to bottom; so do we. That alphabet has only capitals, digits and a few signs. The two arrows are one glyph and its mirror image. The Japanese disc has besides an alphabet of its own, the two sets of syllables, 16 dots by 16; there the page is written in them. The little marks that change a syllable's sound (*ka* into *ga*) are letters apart, as in the game, and go beside the one they change.

It all comes to some 165 KB (120 on the European disc, whose logo is smaller), and it is in memory only while the game is paused or the page is open. If there is no memory for it, there is no page, and the game goes on.

## The corner that nobody draws

This was the only hard part. In its pause the game does not draw the scene again: it draws its panels, and leaves the corner with the frozen level as it was. Nor does it ever draw the 12 rows above and below its window. On the original that is fine, because nobody else touches the picture. Our page covers it all, so after closing it the corner showed pieces of the page.

The first idea, to copy that corner from one picture to the next, was wrong: it is not copied, each picture simply still has it. What works is to put a clean picture aside while the game is paused (one copy, as big as the picture, let go when the pause ends) and, after closing the page, to lay it *under* the next pictures, before the game draws its panels: one for each picture that still had the page in it. If there is no memory for a copy of a big picture, it is made in the original's 512 by 240 (1-1-2027); only without memory for that either do those pictures begin black. The European disc needs it: with its 512 lines at 640 dots a picture is 640 KB, the longest free piece of memory in a pause was some 560, and the corner came out black.

If the player chooses another size in the meantime, the copy stays in the old one and is stretched when it is laid down: there may be no room for two. The frozen corner then looks a little coarser or finer than the rest, until the game goes on.

### The place that was too small for what had just left it

On the European disc, going from 640 by 480 to the original's size and back, in one pause, stopped the program (found and mended on 1-1-2027; the USA disc got through the same test). Two mistakes together:

- Before changing, the program asks for the memory of the new pictures to see if it is there. It still asked for two, from when there were two; now there are three, and the SDK stops everything when the third does not fit.
- And the third did not fit in the very place that three as big had just left. A picture must begin at a multiple of 64 bytes, so a few bytes more than it needs are asked for, and what is over is given back. The first time there is free memory behind and nobody notices. Later there is something else there, and the place is exactly as long as the three pictures: too short by less than a hundred bytes.

So now it asks for as many as there will be, and 8 KB are set aside beside the first pictures, and let go for the moment of the change.

## The size of the picture

Everything in `n64/draw.c` is still worked out for the original's 512 by 240. Only at the end, on the way to the graphics chip, is each place made bigger: 5/4 across for 640 dots, twice down for 480 lines. The places of the corners come out in quarters of a pixel (chapter 9), so there is real detail to gain and not just bigger dots: edges and far things are sharper. Textures are the same.

480 lines on a television mean that each of its turns shows every second line. That is how the console makes it, and it can flicker on an old television; an emulator hides it.

What it costs, in four of the heaviest level files. The time is what the graphics chip would need, worked out from its commands as in chapter 6, "And the chip that paints": milliseconds in each second, mean and worst.

| Level file | 512×240 | 512×480 | 640×480 |
|---|---|---|---|
| `03` | 428, 467 | 706, 766 | 788, 850 |
| `0F` | 456, 525 | 697, 773 | 774, 861 |
| `10` | 499, 526 | 804, 886 | 886, 998 |
| `1D` | 549, 620 | 819, 964 | 903, **1,085** |
| Memory left, KB | 2,107 | 1,627 | 1,387 |

A thousand is all there is, and these figures leave out the waits for the memory that the chip shares. So 512 by 480 should hold on a console, just; 640 by 480 is at the limit, and over it in the worst scenes (`05`, 1,276; `1B`, 1,243). **ares does not show it**, because it does not count the chip's time: there all three run the same. What we do about it comes next.

The big sizes keep three pictures in memory, as the small one (since 30-12-2026; before, two: chapter 14 has freed enough). At 640 by 480 some 1,040 KB are left in the level files measured. A third picture matters here: one that takes 40 ms does no harm if those beside it take 25, because there is somewhere to go on painting.

## Half the lines when there is no time

A picture has two turns of the screen to be painted, 33.3 ms. If the busiest scenes need 40, everything slows down in them, which is the worst that can happen to a game: better a softer picture than a slow one. Present-day games do it all the time, under the name of *dynamic resolution*. This is ours (30-12-2026).

**Who measures.** The graphics chip has counters of its own, and one of them, `DPC_PIPE_BUSY`, says for how many of its clocks it has been painting. We read it at the end of each picture (`picture_painted` in `n64/main.c`) and subtract the last reading.

**What is decided.** While whole pictures fit, nothing happens. What each takes over its 33.3 ms adds up, what it takes under them is discounted, and when the sum passes 17 ms the next picture is painted with 240 lines instead of 480. Then we go on measuring the small ones and work out what a whole one would take (between 1.4 and 1.8 times as much: learnt at each change). When it would fit for some 17 pictures it goes back up. If that does not last, it waits twice as long before trying again, up to eight seconds or so, or the picture would be going from sharp to soft and back all the time.

**How a picture has another height.** Nothing is asked of memory: half the lines go in the same place, and the other half of it is not used. Three things had to be known picture by picture that used to be known once:

- *The program that draws the triangles.* It grows the corners' places with numbers that are in its data, and with several pictures on their way those numbers cannot be changed. So it is registered twice with the SDK, the same program with two sets of data, and each picture calls the one it needs (`scene_turn` in `n64/draw.c`).
- *The video chip.* At the start of each turn of the screen, just after the SDK has said which picture comes next, we tell the chip how many lines that one has (`picture_lines`). A whole picture shows its even lines in one turn and the odd ones in the next. One with half the lines is shown entire in both; since the television draws the second turn half a line lower, the chip is asked for the picture half a line on, mixed from the two lines beside it. Without that it would tremble up and down.
- *Whoever reads an earlier picture*: the whirl into a level, and the copies the game makes. They ask that picture how tall it is.

**When.** Only at the moment when the game clears a picture. With the game paused it does not clear it, but draws over what was there (see above), and half of a picture at one height and half at another would be nonsense.

What it gives, at 640 by 480 (mean and worst milliseconds of the chip in a second, 420 video frames from frame 6,060; in brackets, how many of the pictures had half the lines):

| Level file | Always whole | As now |
|---|---|---|
| level 1, frame 14,820 | 798, 858 | the same (none) |
| `03` | 788, 850 | 789, 854 (none) |
| `05` | 898, **1,276** | 774, 966 (28%) |
| `10` | 874, **1,143** | 740, 844 (34%) |
| `1B` | 967, **1,243** | 562, 785 (91%) |
| `18` | 915, **1,055** | 538, 680 (85%) |
| `1D` | 903, **1,085** | 808, 938 (13%) |

No second passes a thousand any more. (That was with simple lights. With rich ones, the start since 1-1-2027, `1B` had two that did, 1,056 and 1,086, all of their pictures with half the lines; since light is added only where there is some, they are 954 and 978: [chapter 9](09-drawing-natively.md#the-heaviest-seconds-1-1-2027).) `18` and `1B` spend nearly all of that time in the room between levels, whose light and glass are the most expensive thing to paint there is.

**How it was tried, and what has not been.** ares paints in no time and its counter says 0, so there the picture is always whole. Two ways round it: `tools/cachetrace` now answers that counter with its own estimate, and there the table comes from; and `EXTRA=-DHALVES=2` changes the height every 20 pictures whatever they cost, to look at it in ares (play, the whirl, the pause and our page, a change of size). `HALVES=0` switches it off. **On a console nobody has seen it yet**, and two things there can be different: whether that counter counts what we believe, and how many of the chip's clocks go on waiting for memory (it counts those too, which is what we want).

**Only with the Expansion Pak.** The big sizes need its memory. On a console without it the page still shows them, says "NEEDS THE EXPANSION PAK", and A does nothing. If one had been chosen before and the box is no longer there, the game starts in the original size. (Today the whole ROM stops at its first screen without the box, so that rule is for the day of the 4 MB build. It was tried with a build that says that there is none: `EXTRA=-DNO_PAK`.)

The size can also be chosen on the first screen, with left and right.

## Smooth textures

A texture is a small picture, 32 or 64 dots wide, and near the camera each of its dots covers many of the screen's. The PSX takes for each dot of the screen the one texel that falls there, so they show as little squares. The N64's drawing chip can take the texels around it and mix them by how near each one is. It is the best known mark of this console's look, and it is made to do it at the same pace: one dot of the screen for each tick, filter or no filter. `cachetrace` counts the same milliseconds for both, but only because its prices do not tell one from the other; that it is really free has to be seen on a console.

Switching it on is one field in the command that sets the drawing mode. Making it look right took three more things.

**Where the middle of a texel is.** Many games of the PSX show thin lines between polygons when somebody adds a filter, because at the edge of its piece of texture each polygon mixes in the neighbour's, and in the video memory of that console everything lies side by side. Here it hardly happens, by luck: the game says "from 0 to 31" for a piece 32 wide, and for the N64's filter a whole number is the *middle* of a texel, not its corner. So at the edges the weight of the neighbour is nil. In the pictures looked at there is no seam.

That luck ends with what is not scenery. The counters, the portraits and the bars are upright rectangles copied dot by dot, and with them the game counts "32 wide, from 0": in a picture of twice the lines, the last line of each fell half a texel past the end and took half of the neighbour's. An energy bar had a green line under it and a black one before its last division. Now, when a rectangle has more dots than texels, they are spread so that the last dot is the last texel (`last()` in `n64/draw.c`).

**What is under a hole.** The leaves, the grass and the fruit are rectangles with see-through texels around the shape. Those texels had colour 0, black, which nobody could see. The filter mixes them with the others, and a dark line would appear around each shape. The first remedy was to give a hole the average colour of its palette. With leaves it is right, for they are all green; but a portrait or a letter has a black outline, and around the black there was a brown or orange rim, the average of a face. So now it is the average of the texels *that touch a hole*, looked for in one row of each four: a dark outline stays dark (`rim_of` and `convert` in `n64/draw.c`). It is as see-through as before.

**When half a hole is a hole.** With the filter a dot can be two fifths see-through. What is solid needs a yes or a no, and the chip's own test asks "more than nothing?": the shapes would grow by up to a texel all round. That test has one threshold for all the modes, and those that mix with the picture want it low, so the amount itself is changed before the test, where the chip puts colours together: *one and a half times the amount, less a half*. Up to a third it is nothing, and from there on something.

The first try was *twice the amount, less one*, which cuts at a half, and every fruit came out inside a coloured square. The chip works that sum out with nine bits, and what goes below minus a half goes round and comes back as a large number. A hole gave minus one: solid. With the gentler sum it gives exactly minus a half, the last one that counts as nothing.

It was off at first; since 1-1-2027 it is on from the start. It looks best with the bigger pictures, and the smooth surfaces are what gains most: water, skies, lava. What a small texture has of drawing, it loses a little.

## Textures that do not bend

The PSX stretches a texture evenly between the corners of a triangle on the screen. On a wall that goes away from the camera that is wrong: its far half should take fewer dots than the near one. The straight lines of the drawing break at the diagonal where two triangles meet, and seem to swim as the camera moves. To do it right the chip must know how far each corner is, and the PSX's was never told.

The N64's drawing chip divides by the distance at every dot, if asked, in the same tick. And the second processor's program for the scenery worked out that distance, and its inverse, for each corner, to put it on the screen, and then forgot both. "Warping: off" makes it write them beside the corner (`n64/rsp_scene.S`). It is sixteen instructions more for each polygon that is seen, and the drawing mode's bit; the program had 120 bytes left, and now it has 24.

Two details. What the routine that sets up the triangles wants is a distance and an inverse whose product is one; ours give a half, because the hardware's inverse comes halved. It is left so: only the proportion between the corners counts, and a product that never reaches one cannot go round when rounding pushes it. And the switch had to be in the program too, not only in the mode's bit, because that routine multiplies the texture's coordinates by the inverse in any case: without the division after it, the picture would be nonsense. With the option off all corners say one, as before.

**It is seen less than one would think.** The people who made this game knew what their console did, and cut near floors and walls into small pieces, where the error is small. Side by side, in six levels, joints on walls seen from the side become straight, and one has to look for them. No hole or seam appeared.

### Objects, the land and the sea too

At first only the scenery had it. Boxes, creatures, the hero, and the land and sea of the open levels went on bending, because their triangles are made by one program of the second processor and drawn by another, and go from one to the other in 48 bytes that were all taken; and the one that draws them had no room left to work out inverses.

First it was measured whether it mattered (1-1-2027). On the PC, for every textured triangle in 600 frames of sixteen moments, how far from its place the worst dot of its texture falls, in dots of a picture 320 wide:

| What | Of its surface on the screen, farther than 1 dot | Farther than 4 dots |
|---|---|---|
| Land flown over (`05`, `13`, `17`) | 61 to 67% | 15 to 30% |
| Sea, from just over it (`27`) | 85% | 67% |
| Sea, from high up (`0E`) | nearly none | none |
| Objects of few triangles (boxes, platforms) near the camera (`05`, `10`, `27`, level 1) | 38 to 96% | 16 to 53% |
| The same, far away (`0A`, `18`, `1E`, `23`) | none | none |
| Creatures and the hero | under 10% in half of the moments, 52% at worst | usually none |

So it did, and most in the biggest things. Three findings made it cheap:

- **No distances have to travel, only proportions.** For a triangle's texture it is enough to know how near two of its corners are *beside the nearest one*. So the nearest goes first, and the other two are numbers between 0 and 1.
- **There were 24 bits free after all.** The link to the next triangle took 32 bits and needs 16, and the address of the texture never uses its first 8. That is 12 bits for each of the two corners: one part in 4,096, where a hundredth of a dot is lost.
- **Zero means one.** The routine that sets up the triangles looks only at the part after the point, and then takes one off it: 0 becomes all ones, "as near as can be". So a triangle with nothing written there is drawn as it always was, without anybody asking about the option, and the triangles that the main processor leaves in the same form did not have to change.

The division is done by the program that makes the triangles, which had room (`n64/rsp_object.S`, `n64/rsp_surface.inc`): it kept a depth for each corner already, to put the triangle in the table. It is only done for those that have a texture (the hero is mostly plain colour) and whose corners differ by more than one part in 128. The program that draws (`n64/rsp_scene.S`) only unpacks: a few instructions more, paid for by copying colours and texture places four at a time. It has the 24 bytes left that it had.

**A trap.** The SDK has two routines that set up triangles, and the first one that one finds reading is not the one that is used. They differ just here: one stops at the most there is, the other goes round. Made for the first, every box came out as a fan of stripes.

What it costs, in ms of each second, as the mean of some seven seconds (in brackets the worst one), with "Warping: off" before and after:

| Level file | Second processor busy, before | After | Work of the main one, before | After |
|---|---|---|---|---|
| `05` (land) | 775 (871) | 797 (881) | 637 (705) | 639 (707) |
| `10` | 696 (748) | 703 (760) | 791 (889) | 792 (891) |
| `1B` | 568 (827) | 577 (851) | 741 (866) | 743 (867) |
| `1D` | 758 (815) | 766 (832) | 700 (774) | 701 (775) |
| `13` (land) | 662 (732) | 685 (762) | 692 (727) | 695 (729) |
| `27`, frame 7,000 (sea) | 673 (838) | 700 (881) | 782 (1,009) | 784 (1,012) |

So 7 to 27 ms of the second processor, which has them to spare, and no memory. The seconds stay where they were: 998 to 1,001 ms on average, though in `1B` and `1D` the worst one has a picture one turn of the screen later (1,018 ms, where it was 1,002 and 1,001). On a console of 4 MB, `05` goes from 1,000 to 1,005 ms, `13` from 1,001 to 1,006 and `1D` from 1,027 to 1,029: one or two pictures a turn later in seven seconds. Looking for the texture first was worth it: without that, between 12 and 32 ms.

**What still bends:** triangles that the main processor draws by itself (sparks, smoke: nearly all face the camera, and there is nothing to correct); and, of an object reflected in water, those triangles that the surface cuts in two.

## Smooth edges

Drawing an edge smoothly usually costs dear: the chip has to read what is already in the picture to mix it with the new colour, and reading takes as long as writing. This console was designed with a cheaper way, half of which is not in the graphics chip at all.

With each pixel of a 16-bit picture the memory keeps a few hidden bits, that only the graphics chip and the video chip can see: how much of the pixel is covered by the triangle that painted it. When the video chip sends the picture to the screen and finds a pixel that is covered only in part, it mixes it with its neighbours by that much. So the edge is smoothed *on its way to the television*.

We were writing "fully covered" always. The option writes the true number, and turns the video chip's filter on (`draw_look`). What is solid needs nothing read back for that, so **the graphics chip has the same work**. What is see-through reads the picture anyway, and leaves the number that was there. In a trial of eight seconds in ares each second took what it took before, give or take 2 ms.

It is not the best smoothing there is. It is done with the neighbours that ended up in the picture, not with what was really behind; the edges between two triangles of one surface are softened a little too; and the picture is a touch softer everywhere, because the same filter stretches 512 dots to the width of the screen gradually instead of repeating some of them. Hence a choice, and not the way it always is. A television's cable softens more than this.

**What was one dot wide disappeared.** Beside that filter the video chip has another, that the SDK asks for with it: near an edge it looks at each dot and its two neighbours and shows the middle one of the three. It is there to take away odd dots that the first filter leaves behind. But for it a thing that is one dot wide *is* an odd dot: the posts of far signs, some of the snow and the sparks were in the picture in memory and not on the screen. It is off now (`smoothing()` in `n64/main.c`), and no odd dots were seen in return. That mistake cannot be found by printing the picture from memory: only with a picture of what comes out of the video chip (`EXTRA="-DDUMP_PICTURE=<frame> -DDUMP_HOLD=700"` keeps it still on the screen for that long, and says so, for something to photograph ares's window).

**The top line of the picture was full of black dashes.** The sky's upper edge is the picture's edge, and its polygons end a little above or below the first line, so some dots of that line are covered only in part. For the video chip that is an edge like any other, and it mixed those dots with what is above them: the black frame. In the picture in memory there is nothing to see, which is why it took a photograph of the window to find it. Now, when all is drawn, a strip that is wholly see-through is painted over the first line and the last (`draw_rim` in `n64/draw.c`): it changes no colour, and the hidden number of those dots becomes "covered".

## Rich lights

In the original an explosion adds its light to what is behind it. The N64 has no such sum, and ours were paler, above all the big ones. "Rich" adds them in another way, on a picture of their own, and comes much nearer. It gives the graphics chip more work: how it is done, and what it costs, is in [chapter 9](09-drawing-natively.md#light-on-a-layer-of-its-own).

## Shapes that tremble

The original's 3D coprocessor gives the place of a corner in whole pixels. When something moves slowly, its corners jump from one pixel to the next, each at its own time, and the shape trembles: it is the look that everybody remembers from that console. Ours keeps quarters of a pixel, so they hardly do.

"Wobbly" gives it back. The program of the second processor (`n64/rsp_scene.S`) has one more number, a mask through which every corner passes: all ones, or all ones but the last two bits. It takes two instructions more for each polygon of the scenery, and as many for each triangle of an object. Our quarters were also moved half a pixel, which on average is what cutting takes away; that has to go when they are really cut.

In one picture of level file `10` drawn both ways, 5,266 of its 122,880 dots change, all of them at edges, and no holes appear: neighbours share their corners, so they are cut the same way. The other half of that look is textures that bend, the row above.

With the bigger sizes the corners are still cut to the pixels of 512 by 240, that is, they jump by more than one dot. That is the original's trembling, only drawn finer.

## The game's own option to centre the picture

The original's options have a row to move the picture sideways, for televisions that showed it off centre. On the N64 it did nothing: the game told the graphics chip where on the television's line the picture starts, and ours paid no attention. Now that number (`gpu_left` in `runtime/gpu.c`) reaches the register of the N64's video chip that says the same thing (`picture_moved` in `n64/main.c`): the width is 2,560 ticks there and 640 dots here, so a quarter of it. Two limits are the console's: on the left the picture must not start before the colour signal of the line has ended, which leaves 10 dots, about 1.6% of the width; on the right it is cut where the line ends. Seen in ares by moving the game's number by hand to both sides, not yet on a television.

## The counter

The pictures shown in the last second, at the top left, in the game's own digits (asked by the author; it was at the bottom left for a morning). The game wants 30. Where the game shows its own marks in that corner, the number goes on top of them.

The page's letters are in memory only while the page may be opened, and the counter is wanted all the time, so it has its own: the ten small digits lie one behind another in the cartridge, 2.5 KB, and are brought the first time that they are needed. Both write them with the same function.

With the game paused it is not drawn. The game does not draw again the corner with the frozen level, so each of the pictures that take turns on the screen would keep a number of its own, and they would flicker. Over a recording it is not drawn either, because those pictures are compared; `EXTRA=-DSHOW_COUNTER` puts it there too, for videos.

## The languages of the European disc

That disc asks for the language in the title too: a third line, changed with left and right. Now that line says "options" in the language in use, and the language is a row of our page. Its headings are in the five languages; the letters have no accents, so neither have the words.

**A cartridge has room for two.** Speech is what takes the room, 5.9 million bytes per language (chapter 8). `only=en+es` in `tools/pack.py` keeps two instead of one, and notes at the end of the pack which ones; the page offers just those. English and Spanish are 61.5 million bytes. With `only=es`, or any other alone, there is nothing to choose, and the title has no third line.

**The game changes its own language.** A variable says which one it is. Written before the menu appears, it is enough: that is how the choice kept in the cartridge comes back. Written afterwards it is not, because the menu has already made its lines of text. So then the page does what a player would: it tells the game that somebody is pressing left or right on that line, as many times as it takes, and the game does the rest. Left and right pressed by the real player on that line are kept from it, since that is done in our page now. From the pause there is no such menu, and the variable is enough. (Until 1-1-2027 it was written there only when the page closed, so the row seemed dead: it went on showing the old language, and would not move again.) Whether the words of the pause already on the screen follow has not been looked at.

Since the same day a ROM made the usual way has one language (chapter 8), and then the row is not there. The page has the other four, in that language: until that afternoon the European ROM still carried the original's sound and video memory and there was no room for them.

### 256 lines

The European game draws 256 lines, where the USA one has 216 with black above and below. A PAL television shows them all; ours had 240, and the counters at the bottom were cut in half. So on that disc a picture has 256 lines (512 in the big sizes), and what the screen does with them depends on the console:

- **On a PAL one**, a line of the picture is a line of the television, as on the PSX, with a little black above and below. The SDK would have squeezed them into the space of 240: two registers of the video chip are written again after it.
- **On an NTSC one** there are only 240 to be had. The chip fits 256 into them by mixing neighbours; without the mixing it would leave out one line in sixteen, and letters show it.

The page was laid out for 240 lines and is stretched to 256. In the ROM's header the region is now PAL, which is how an emulator knows which console to be.

## Where the choice is kept

In the cartridge's save memory, in a sector of the memory card that the card's own format never uses, with a mark and a check. The game does not see it and saved games are not touched. What a ROM started for the first time has is in "Two looks, and your own". `runtime/test_options.c` goes through these rules on the PC with the page's own code, as part of `make test`: a first start with the box and without it, everything chosen the other way, the box taken out and put back, and what an older ROM had kept.

## What it cost when nobody had chosen anything

Nothing, one would say: with the original's size the sums are the same as before. And the pictures were, and so were the milliseconds of level 1, because a second that has time to spare takes a second. The checks before publishing told another story: the second game's river (chapter 12) took 1,657 ms instead of 1,390.

Two causes. That each corner is made bigger by a number that is only known while running costs a little, even when the number is one. The first two games cannot choose, so there it is fixed when building. And, nearly all of it: **the functions had moved**. Which of them share a place in the processor's small memory for code is arranged by hand (chapter 6, "Placed from what really happens"), and the arrangement was made for a program without the page. Arranged again, the river takes 1,381.

The third game had the same illness and hid it. Counting only the work, without the waiting for the screen, its heaviest moments took between 536 and 823 ms of each second before all this, between 605 and 896 with it, and between 542 and 826 now. That margin is what a real console will need for what ares does not count. The lesson: *a time that does not change says nothing while there is time to spare; look at the work.*

## The game under the page

From the title, the page was slow: 1,300 to 1,475 ms for each 60 frames, while from the pause it took what it should. The first two suspects were the page's own letters and its background, and preparing both in advance gained nothing. (One of the two ways of preparing, the SDK's recorded blocks, does not even work here: its check that a block fits in the drawing chip's buffer counts on buffers longer than ours, and stops the program.)

The culprit was not in the page. Under it the title went on being drawn, whole, and then covered: a sky, a floor and several figures that nobody saw. In the pause there is nothing like it, for there the picture is a still one. Now, while the page covers everything, the game's drawing commands are read, because some of them change settings that the next picture needs, but nothing is drawn (`draw_hidden`): 1,003 ms. The first picture after closing it is the game's again.

The same visit to the title showed something about the opening. The pages of the disc that are brought ahead (chapter 8) were let go as soon as our page could be opened, that is, during the whole opening, to leave memory for its pictures. Now they are let go when it is opened. Two halts of the opening, of 560 and 613 ms, went with that: its two worst seconds were 1,503 and 1,605 ms and are 1,310 and 1,035.

## How it was checked, and what was not

By script, in ares, with builds that press the buttons by themselves (`EXTRA=-DPAGE_TEST=1` from a snapshot, into the pause; `=2` from power-on, into the title) and print pictures of what is on the screen:

- pause, L, 640 by 480, smooth, wobbly, close: the frozen corner is whole, the game goes on, and a second takes what it took;
- title: the third line, the page, another size, close, and then "load game" still opens;
- the choice is there after switching off and on;
- without the Expansion Pak (made believe): the big sizes cannot be used, and one chosen before goes back;
- the European ROM with English and Spanish: the page and the menu change language, and the second start is in Spanish. Every sector of its pack was compared with the disc's;
- the European ROM in Spanish alone: the menu's third line, the page without the language's row, and a level on a PAL and on an NTSC console, with the counters whole;
- the textures' row (31-12-2026): four levels at 640 by 480 without and with the filter, side by side, and the page with its seven rows, over a recording that pauses and presses L (`EXTRA=-DSHOW_PAGE`; without it the page stays shut over a recording);
- the look (31-12-2026, USA disc): the page as it starts, "best of N64", and back to "your own" after touching the warping; the size changes once; and level 1 played on with each of the two looks. The widths of the texts in the six languages were worked out from the letters;
- the page on the other two discs (1-1-2027), from a pause in a level: the line "L: MORE OPTIONS" and the page in the five European languages and in Japanese, the ten rows with two languages, and the page as a console without the box shows it. Nothing is cut nor overlaps: the nearest that a name and its value come is 24 of the 512 dots (the look, in French), and the longest line of help takes 396. On both discs the look, the size there and back, closing, and playing on. The pictures in the other four languages are of the Spanish cartridge told that it has another: the page's words are right there and the game's stay Spanish;
- the Japanese ROM: every row of the page, the title's third line, and a game saved with a name, which is there after switching off.

Not checked: any of it on a real console; flicker with 480 lines; how the smoothing looks on a television; the size's choice on the first screen, which nobody has looked at since it was written; and the speech in the second language, by ear. The whirl into a level at 640 dots was seen with a faint seam, and has not been looked at again.
