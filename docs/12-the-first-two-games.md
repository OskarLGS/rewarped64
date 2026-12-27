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
| First, title menu (frames 6,780 to 7,200 of a game nobody plays, from a snapshot) | 5.74 | 1.82 |
| First, jungle demo (the same, frames 7,920 to 8,100) | 2.16 | 1.02 |
| First, first level (frames 3,120 to 3,660 of a scripted game, from a snapshot) | 3.24 | 1.29 |
| Second, opening scenes | up to 9.5 | 2.6 to 5.2 |
| Second, its own demo of a river level (frames 8,520 to 8,880, from a snapshot) | 3.88 | 2.11 |

The second one's first gain came from the translator: its busiest drawing loop, 400 bytes that only a table in the data points at, had been left to the interpreter. What made the third game fast is tied to its own routines, which the elder two have in other versions. For the first game the work has progressed across the title menu, the jungle demo, and level 1:

- **Colours by light**, a sixth of its time, have a fast road in the coprocessor.
- **Its scenery** is one hand-written loop of triangles (`80035438`, `runtime/n_first_scenery.c`): 0 differences with the original in 1,430 calls. Written again in C with every corner projected only once, it was hardly faster on the console (1%): its time goes in fetching triangles and corners from all over the memory. So it does what the third game's does (chapter 9) and hands the second processor a list of triangles prepared once. 20% faster. Two things had to be translated between the games. The first turns a piece of scenery and *then* moves it into place, already turned, where the lists expect the place before turning; turning it back gives whole numbers, near enough, since that is what the game started from. And its places on the screen count from the middle of the picture.
- With the PC drawing the same lists (`R64_NATIVE=scene`), 0.2% of the pixels differ visibly from the original's commands.

**A strip of a picture.** The first ROMs of this game were called good because they ran and lit pixels. The first look at a picture from inside the level showed a strip 20 lines high. The height of the picture is taken from the command that clears it, and this game clears it in two goes: the ground, and a band of 20 lines at the top in the colour of the sky. The band came last and was believed. A comparison had been fooled just before in the same way: the run to compare had been stopped for taking too long, so the "same" picture was the other run's own. Now the script says when a run does not finish. Numbers that agree are worth what the look behind them is worth.

**Why the title menu ran at five pictures a second.** Profiling the first game's title menu (`5,743 ms` per 60 frames) showed 39% of the console's time spent converting textures: 11,634 conversions in 60 frames, almost 390 per picture. The still beach backdrop is drawn as 528 textured 8-bit 16×16 rectangles covering the whole picture, combining 46 palettes with 154 unique 32×32 texel patches — 380 distinct tiles in all, which overflowed the 96-slot large-tile pool on every single picture. Under `R64_FIRST_GAMES`, `n64/draw.c` gives textured rectangles their own 448-entry header table backed by shared pools of 256 texel blocks (256 KB) and 128 palettes (64 KB), leaving the original tile array untouched so `rsp_scene.S` keeps its fixed palette offset. Conversions fell from 11,634 to 0, drawing time from `3,439 ms` to `721 ms`, and the title menu sped up from **5.74 s to 2.77 s**.

**Why the menu letters were too dark (first and second games).** Both games tint mid-grey palettes with raw vertex colours up to `255`, which means double brightness (`2.0×`) on the original graphics chip. Clamping values above `127` to `1.0×` halved their brightness, turning orange-gold text muddy brown. Under `R64_FIRST_GAMES`, non-blended textured polygons in `n64/draw.c` with any corner channel above `128` switch to a two-cycle combiner (`2 * TEX0 * SHADE`, clamped to `1.0`). Both the first game's menu labels and the second game's demo labels and timer now match the PC's bright orange-gold-to-red gradient.

**The shadow under the hero.** In the elder two it is two textured triangles that *take* light from the ground, the same amount from any ground. This console's blender cannot take, only multiply (chapter 9), and `paint` chose the multiplier that is right for a ground of middle brightness. On the dark sand of the beach the original's shadow is black, and ours was almost not there. An earlier version of this chapter said it was dark enough, from colours measured at one frame; the pictures side by side said no.

To multiply by the right amount, the brightness of the ground has to be known. The program does not know it, but it has drawn it: `take_from_ground` (`n64/draw.c`) reads a few pixels of an earlier picture where the shadow's corners fall now. The shadow is round, so at its corners there is only ground. From that and the amount to take comes the multiplier. The second triangle of the pair uses the first one's, or the seam between them would show. Looked at in the beach (eight pictures in a row, with a jump in them: it does not flicker) and in the jungle; it costs 1% of the time at most. What still differs is the hue: taking the same from the three colours leaves a dark ground reddish, and multiplying does not. The second game's river has hardly any shadow to look at.

**Light that adds.** When he picks something up the original bursts in yellow: stars, and a glow of many orange layers. On the console it was a pink haze (beach, frame 3,541). The original adds each light to what is there, and a channel that is full stays full: orange over orange has its red full at once, the green goes on climbing, and orange becomes yellow. This console's blender goes part of the way *towards* a colour, so many layers of orange with some white in it (chapter 9) end in just that colour.

But the colour to go towards is ours to choose. Going a part `a` of the way towards *light plus what is behind* gives exactly `light * a` plus what is behind: a sum. So `add_to_ground` (`n64/draw.c`) reads what is behind each corner from an earlier picture, as for the shadow. It is only exact while the sum stays under white; over it the colour has to stop at white and the result falls short. Small lights, the stars, make up for it by going further along the way, in a second layer if one is not enough, and look like the original's. The big glow does not: it is some dozens of layers, and going further with each hid the hero behind it. So the glow is golden now, but weaker than the original's, and yellower at its rim. To have it right the layers would have to be added up apart and put on the picture in one go; not done.

- **Its faded/vertex-coloured objects** (`80034B08`, `runtime/n_first_object_fade.c`) keep their projected corners and compute the per-channel `DPCS` fade in integer arithmetic. Checking with `R64_NATIVE=check` caught two subtle coprocessor state differences: the original never writes the material word to `RGBC` before `RTPT`, and when trailing triangles are culled it leaves `RGBC` and `RGB0..2` from the last drawn triangle. Replaying that last triangle's three `DPCS` commands while preserving `ir0`, `ir1..3`, `mac1..3`, and `FLAG` brings both `first1.rec` (3,227 calls) and `demo.snap + none.rec` (4,950 calls up to frame 10,668) to **0 differences**. Title menu: **2.77 s -> 2.47 s**.
- **Faded objects on the second processor.** Profiling the title menu (`demo.snap`, frame 6,960; 2,437 ms unprofiled after adding modes 8–9) showed `first_object_fade` (**19.7%**) and `gte_project` (**14.7%**) taking **34.4%** of the console's time — the 550-triangle, 539-corner logo exceeded the 128-slot corner cache and thrashed every frame, and its 1,003 triangles per picture also accounted for `command` (10.7%) and `draw_list` (4.5%). Extending `n64/rsp_first_obj.S` and `n64/first_obj.c` with a fade mode (`is_fade`, skipping lighting and applying the exact integer fade formula per channel, and splitting meshes above 480 unique corners into chunks; fast direct path without remapping for `<= 480` corners) cut primitives from **55,980 to 32,670**, drawing from **641 ms to 517 ms**, and the title menu (frames 6,780–7,200) from **2,143 ms** (2,444 ms with modes 8–9) to **~1,816 ms** (**1,793–1,845 ms**, `-15%` vs `2,143`, `-26%` vs `2,444`; `1,694 ms` in the profiled build). At frame 6,901, the N64 picture matches the PC with `1.71%` pixels differing by more than 80 (L1); `R64_NATIVE=check` reports `2,640` calls of `80034B08`, `0` different. Remaining top title-menu costs at frame 6,960: translated game code `20.6%` (`f_8003F720` `4.6%`, `f_800326D8` `3.1%`), `first_obj_fade_draw` `11.3%` (re-building faces and transposing corners every frame), `command` `7.4%`, `first_obj_draw` `4.8%`, `rspq_next_buffer` `4.2%`.
- **Its lit objects** (`8003460C`, `runtime/n_first_object.c`) were rewritten in C first (0 differences in 10,383 calls, 8% faster), and then moved onto the second processor (`n64/rsp_first_obj.S` and `n64/first_obj.c`, `REGION=usa1` only). The RSP program projects and lights up to 480 corners eight at a time, drops behind-camera and back-facing triangles, and chains 48-byte records into `rsp_scene.S`'s shared ready buffer. Supporting up to 1,024 faces and 256 unique material keys (with a generation-stamped hash table) lets both the 638-triangle spinning hero in the jungle demo and the 732-triangle title-menu head run on the second processor. Compiling `n64/first_obj.c` with `-DHAND` and staging each transposed 8-corner pose block on the stack before writing 12 words to uncached memory saved another 10–16 ms per 60 frames. Three early pitfalls were caught and fixed along the way:
  1. `lpv` loads signed bytes shifted left by 8 (not 7), so lighting needed `K16` rather than 32 (before that, lit crates were ~1.44× too bright).
  2. `vmudm` leaves its high product in `ACC_MD`, not `ACC_HI`.
  3. On a big-endian console, `tag`/`how` must precede `tile` in the 48-byte triangle record (`Write_rec`).
  4. When no scenery scene preceded an object (as on the title menu), `s->centred` must be set to `1` so `gpu_scene` does not double-apply the drawing offset.

With the lit objects on the second processor, the first game's jungle demo (`jungle7800.snap`) dropped from **2.16 s to ~1.24 s** per 60 frames (individual windows down to **1.04 s**; RDP busy fell from 84.3% to 49.9% with zero queue waits), level 1 (`frame3000.snap`, `first1.rec`, frames 3,120–3,660) dropped from **1.82 s to 1.31 s** average (frame 3,360 hits **0.98 s**), and the title menu (`demo.snap`, frames 6,780–7,200) dropped from **2.47 s to 2.33 s** (**2.47× faster** than the 5.74 s baseline).

Together with the runs of triangles and the shorter ways of chapter 9, which came from the third game's side the same day, the menu took 2.14 s, the jungle 1.18 and the beach 1.28. With what follows (whole letters, sound, the shadow) they are those of the table. The menu went up to 2.35 for a while, with nothing more to draw, until its faded objects went to the second processor too (below). A run knows eight ways of drawing and all were taken, so polygons with the doubled brightness still go one by one through the queue.

**Missing rows in the jungle demo letters.** At frame 9,800 of the first game's jungle demo, both the title logo's second line and the `PRESS START` label lost rows or shifted on the N64, for two separate reasons in `n64/draw.c`:
- The title logo is drawn as three upright 8-bit indexed quads (`64×64`, `64×64`, and `32×64`), taller than the console's `64×32` 8-bit tile (`kind 1`). `tile_for()` shrank them 2×2 (`s = 1`), dropping every other row and column and turning the second line into doubled chunky rows.
- `PRESS START` uses two upright 4-bit quads (`63×15` on the left, `64×15` on the right). The right half matched the PC, while the left half's RSP triangle setup shifted most rows right by one pixel (rows 213–214 and 216–221; rows 212, 215, and 222 did not shift).

Under `R64_FIRST_GAMES`, `first_rect_quad()` in `n64/draw.c` sends upright flat-shaded textured quads as RDP texture rectangles (`rdpq_texture_rectangle_scaled`) and splits tall 8-bit indexed quads (`32 <= dv < 64`, `du < 64`) into 32-row strips so they stay at full resolution (`s = 0`). Compared with the PC at frame 9,800, every row of both `PRESS START` and the title logo's second line now matches pixel for pixel, with no speed loss.

**Overbright lit faces on objects (the metal crate's pale side).** At frame 9,801 of the jungle demo, the narrow left side of the metal crate appeared pale cream on the PC (`(213, 213, 172)` at `y=145`) and flat grey on the N64 (`(176, 176, 168)`), blending into the front face as if missing. The geometry matched to the pixel: the corner colours lit by `rsp_first_obj.S` were `0xBABA96`, `0xA9A988`, and `0xA0A080` (up to `1.45×` in red and green, `1.17×` in blue), and doubling then clamping to `255` turned them neutral white (`1.0×`). Under `R64_FIRST_GAMES`, `rsp_scene.S` now carries two extra modes (indices 8 and 9 via unused bit 6 of `how`, for paletted and direct-colour `2 * TEX0 * SHADE` in 2-cycle mode), `n64/draw.c` sends overbright polygons through the shared triangle runs instead of flushing the queue, and `rsp_first_obj.S` leaves any non-blended textured triangle with a corner channel above `128` undoubled and switches it to mode 8 or 9. At frame 9,801, the pale side matches the PC (`(216, 216, 176)` at `y=145`, `(192, 192, 152)` vs `(189, 189, 148)` at `y=130`), and pixels differing by more than 80 (L1) fell from `2.47%` to `2.28%`. The third game's ROM is unchanged (`R64_FIRST_GAMES` is off).

Comparing five other frames of the first game against the PC (jungle demo `7,920`, `8,520`, `9,120` from `demo.snap + none.rec`; beach `3,241`, `3,541` from `frame3000.snap + first1.rec`):
- Demo `7,920` (`2.29%` >80 L1): hero shadow is neutral black instead of dark reddish-brown; additive yellow spin sparks are slightly dimmer.
- Demo `8,520` (`1.04%`): hero shadow looks darker/pure black on the warm brown dirt.
- Demo `9,120` (`1.80%`): hero shadow pure black; otherwise the plant, crates, mask, and logo match closely.
- Beach `3,241` (`1.73%`): shadow slightly darker; crab, rock, hero, and sand match closely.
- Beach `3,541` (`4.79%`): the golden additive sparkles (`op=0x2E`, `bl=1`, `rgb=FFFF00`/`FF8200`) appear as a pale washed-out peach haze on the N64 because `paint()` blends `front * a + back * (1 - a)` with `WHITER = 1` and the `WHITENED` combiner instead of true additive blending; left unchanged because that combiner is shared with the third game.

**A 19-second stall when loading pages.** In the beach recording (`first1.rec`), frames 5,580 to 5,640 took **18,913 ms** of console time (`game 18,687 ms`, of which `pages unpacked: 13 in 2,099 ms`). Profiling that window showed **79.1%** of it inside `pack_old_squeeze()` (`remember` 69.5%, `forget` 5.0%, `pack_old_squeeze` 2.3%, `take_over` 2.3%) — the recursive 40 KB binary tree that re-compresses the first game's `0x1235` pages, which had been in `runtime/pack_old.c` since before the branch. The game's own decompressor checks no checksum and skips any `header[2]` padding bytes. Under `#ifdef N64`, `pack_old_fast()` in `runtime/pack_old.c` replaces the tree with a 24 KB hash-chain LZ77 (8,192-entry hash table, 4,096-entry chain, distance-1 RLE fast path, and a 64-byte endpoint check once a match reaches 9 bytes). It produces the exact same compressed size and lossless output on all 857 of the USA disc's compressed pages, saves 16 KB of RAM, and cuts frame 5,640 from **18,913 ms to 7,062 ms** (11,004 ms before the 9-byte endpoint check; 2.1 s of what remains is `build()` unpacking the 13 pages). PC builds keep `pack_old_squeeze()` for byte-exact `packcheck`.

**Not packing what is to be opened at once.** Of the seven seconds that were left of that stop, nearly four went on something absurd: a page came out of our pack, was packed again the way of 1996, and the game's own routine opened it at once. The routine (`80013970`) is now ours (`runtime/n_open_page.c`; 0 differences with the original in the 64 pages of `first1.rec`, both opening pages truly packed). On the console what reaches the game's memory is a note that says which page it is, and our routine copies the page from where it already is. The 60 frames up to 5,640 take 4,538 ms, from 7,184 (and 18,913 at first); 2,491 of them are our own unpacking of 15 pages.

**Lost sound entries in the jungle demo.** Measuring `demo.snap + none.rec` (frames 6,720 to 10,668) showed **1,199,052** sound-list entries in total, with 47 frames overflowing the 1,216-entry usable cap (peak **1,893** at frame 10,002; 7,547 entries lost in that estimate, matching the ~20,000 lost over a longer run). **90%** of all entries (`1,047,748`) and **98%** of every overflowing frame were **exponential `RELEASE` envelopes** (shifts 11–14), which emitted one `Stretch` every 1–4 samples because `runtime/spu.c` only collapsed *linear* release. On PSX hardware, exponential decrease is bit-exact `v -= v >> down` (with `down = shift < 11 ? shift + 1 : 12`). Under `R64_FIRST_GAMES`, bit 7 of `slow` in `Stretch` encodes exponential release in `runtime/spu.c`, `runtime/spu_list.h`, and `n64/rsp_sound.S`, using zero extra memory and leaving the third game untouched. In the jungle demo, total entries fell **6.75×** (`1,199,052 -> 177,675`), exponential release entries fell **40.9×** (`1,047,748 -> 25,621`), the peak frame dropped from **1,893 to 417**, and lost entries dropped to **0**. `test_spu` (300 random runs with `-DR64_FIRST_GAMES`) and N64 `SOUND_CHECK` (frames 9,700–9,960: **220,500 values identical, 0 different**) agree to the bit; jungle demo frames 9,840 and 9,900 also ran **54–67 ms faster** per 60 frames (`1,159 ms` and `1,131 ms`).

Left in the first: caching `FirstFace`/`FirstTex` per model in `n64/first_obj.c` (`first_obj_draw` + `object_texture` take 10.2% in the jungle demo), the first game's script interpreter (`f_800201DC`, 4.4%), and unpacking the 13 pages in `build()` during level loads (2.1 s at frame 5,640).

**Going through a stretch of game in one go.** One picture a fault is slow. `EXTRA="-DDUMP_PICTURE=<frame> -DDUMP_STEP=330 -DDUMP_COUNT=12"` makes the ROM print a picture every 330 frames, and the trace, stopped at the same frames, gives the original's. Twelve pairs of the second game from its title to the river, side by side, showed four things that nobody had seen: the splinters of a crate were olive and not orange; an insect of red and green, and a white glow at the hero's feet, came out pale, the first because light that adds is drawn in a single hue for each texture; and the top edge of the waterfall was smooth, because the original decides texel by texel what is see-through and here it is the whole piece. The splinters were grey textures in a colour up to twice as bright, cut at once: all the solid objects of the second game are now drawn with the doubled brightness of the letters, and so is the scenery that asks for it. For the insect the console must choose: its palette can carry a colour for each texel or an amount of light for each, not both. Light of one hue, the usual, keeps the amounts. When the strongest channel is not the same all over the texture (`light_of`) the colours are kept, nearly solid, and the texels that would add next to nothing are left out. The other two are not right yet. The smoke turned out to be drawn well, and spoilt by the hero's shadow, which falls on it afterwards: it should take a fixed amount from the white and multiplies it instead. The shadow of the first game asks the ground first (above); the second one's is an object, made ready before anybody knows what will be under it.

### The second game: one routine, two editions

The third game's drawing code was not written for it. Its scenery routine is the second game's (`80041E5C`), a year older, and so is its loop for objects. Reading both side by side, line by line, gave a short list of differences and a long one of things that are the same: the lists of what can be seen, how triangles and quads are packed, the water's sine table, the strips of a model, the bits that tell a corner's difference from the one before.

So nothing was written again. `runtime/world.c` and `runtime/objects.c` ask which edition they are in at the places where it matters, through a word, `SECOND`. In the third game's build that word is a plain 0 and the compiler drops the question and what follows it.

| | Second | Third |
|---|---|---|
| Scenery in units of | 1 | 4 |
| Models in units of | 2 | 16 |
| Where a polygon goes in the table | its corners' distances added up, over 32; of a quad, only the last three | the coprocessor's average |
| Textures in four sizes | the size changes at fixed distances | the level says at which |
| How to link a command to the table | one way | three |
| An object's triangle off the screen | drawn, the chip cuts it | left out |
| An object's triangle partly behind | left out | drawn |
| An object standing in the water, cut along its line | each piece is placed by its own distance | all three by the triangle's |

The effects are where they differ most. The game chooses one for each level, by addresses of pieces of the routine:

| Effect | Levels where it was seen |
|---|---|
| Plain; ripple (water) | most; `0D`, `23` |
| Dark: near corners are black, or marked ones come and go. The third game's, with its two marks changed over | `12`, `1A` |
| Two lamps, the third game's with other distances | `0C`, `25`, `27` |
| Fog: from a distance on, towards a colour | `07`, `16` |
| Tremble: marked corners go up and down by a table of sixteen | `19`, `20`, `21` |
| Tint: marked corners towards a colour | `02` |
| Two lamps with a colour of their own, in a place with another | `02`, `1C` |
| Flash: everything towards white or a grey | none |
| One that cuts triangles near a point | none: left to the translated code |

**Checked** with `R64_NATIVE=check`, which runs the original at every call and compares. The recording, 9,000 frames up to that river: 1,404 calls of the scenery 28,110 of the objects and 1,541 of the ones cut along the water, 0 different. The 38 level files, entered one by one (`R64_POKE=80014C68,5,<level>,0`) and played for 3,500 frames by the automatic player: 61,000 calls of the scenery and 320,000 of the objects compared, 0 different. Some paths never came up by themselves, and a check that never gets there proves nothing. It showed when mistakes were put in on purpose: four were caught at once, and the one in "near corners are black" was not. So the marks of the level's corners were changed in memory before both routines ran, and the flash was forced in the same way: then the mistake was caught, and without it there are 0 differences.

**On the second processor.** The scenery goes as the third game's lists. Effects that change a colour with distance are new there: a polygon keeps its record while no corner of it is near enough (or far enough) to change, which is most of them, and otherwise gets one for that picture. The levels with lamps, where everything changes in every picture, still go as commands. The two programs of the second processor are shared too. The one for the scenery needed one thing: places are added letting them wrap around, as the original does, because in these smaller units a corner's number may pass 32,767. The one for objects is built with this game's units.

Drawn on the PC from the same lists (`R64_NATIVE=scene`, `objects`), the last picture of every level file is the same as from commands to the last pixel, but for `07`, where 0.28% of the pixels differ, and five others with less than 0.02%.


Seconds for 60 frames of the river demo, mean of the seven lines from 8,520 to 8,880:

| | |
|---|---|
| Before | 3.88 |
| The scenery as lists | 3.16 |
| The objects too | 2.83 |
| Objects cut along the water, by hand but still as commands | 2.69 |
| With what else changed in the shared code meanwhile | 2.65 |
| Triangles in runs, the clock's steps in advance, fewer trips to memory for each polygon (chapters 9 and 6), the code placed with this game in mind | 2.24 |
| With the 5 hot river-demo level-code pieces linked (`LEVEL_CODE_usa2`) | 2.53 |

The last row is the mean of three placements of the code (2.20 to 2.31; 2.44 to 2.63 for the same three without those changes: 11% less). The first game's level gained more with them, a fifth: 1.55 against 1.95.

Profiling frames 8,580–8,640 of `second1.rec` (5,846 samples; 2,756 ms mean with the profile timer enabled) showed the translated game code at **20.6%**, the shared scenery road in `runtime/world.c` at **22.0%** (`hand_over` 11.1%, `record` 7.0%, `look_up` 2.7%, `take_apart` 1.2%), drawing and tile preparation at **9.6%**, **`interp_run` at 5.6%**, and the water-cut object loop in `runtime/objects.c` at **3.8%** (`second_shades` 1.5%, `second_piece` 1.2%, `second_cut` 1.1%). Because `n64/Makefile` had no `LEVEL_CODE_usa2`, all level-file machine code ran in the interpreter. `R64_UNITS=8520,8880` identified 5 hot pieces totaling 1.31M instructions (`BD03D2000AEB1F23` alone is only 141 words for 538,806 instructions). Linking them brings the 7-window river mean from **2.65 s to 2.53 s** (2,249, 2,328, 2,034, 2,399, 2,428, 2,867, and 3,428 ms), with every picture sum unchanged and **456 KB** free.

Re-profiling the river after the triangle runs and modes 8–9 (`frame8400.snap + second1.rec`, mean of frames 8,520–8,880: **2,131 ms**, down to `30` mode changes and `0` direct tile loads per 60 frames) kept `second_cut` out of the RSP for now:
- At frame **8,640** (`1,755 ms`, `5,679` samples): translated game code **24.4%**, `world.c` scenery **16.2%** (`hand_over` `9.8%`, `record` `3.8%`, `scene_make` `1.5%`, `take_apart` `1.1%`), `pack_sector` **8.7%**, and `second_cut` only **1.6%** (`second_piece` `0.8%`, `second_shades` `0.8%`).
- At frame **8,820** (`2,311 ms`, `7,450` samples): translated game code **26.9%**, `world.c` scenery **14.0%** (`hand_over` `8.3%`, `record` `3.2%`, `scene_make` `1.5%`, `take_apart` `1.0%`), `interp_run` **3.2%**, and `second_cut` **5.6%** (`second_piece` `2.6%`, `second_cut` `2.1%`, `second_shades` `0.9%`), plus part of `command` (`2.8%`), `gte_point` (`2.1%`), `paint` (`1.7%`), `tile_for` (`1.7%`), and `draw_list` (`1.6%`).
- Across frames 8,520–8,880 (`235` calls, `59,446` triangles), `84.6%` (`50,265`) are whole (`7,360` above water, `42,905` below) and `15.4%` (`9,181`) cross the water line, with `0` fogged; `212` of `235` objects straddle the water. Meanwhile `n64/rsp_object.S` uses `4,000 / 4,096` bytes of DMEM (`96` bytes free), so moving water-cut objects to the RSP needs a dedicated overlay or a DMEM rework for a smaller share than `world.c` and the translated code. Not changed yet.

The pictures of the console were looked at beside the PC's (frame 8,700 and those around it, and 8,880): the same scene, the same places. Two differences were there with our routines off too, so they belonged to `n64/draw.c`: a shadow lighter than it should be and letters and figures too dark. Both were put right the same day, with the first game's (above).

The third game pays nothing: its two files compile to the same code as before, byte for byte, its translated code is the same, and its level takes the same time with the same memory left.

Left in the second: the shared scenery road (`runtime/world.c`, being redesigned separately), the levels with lamps as lists, the objects drawn in two other ways (the ones at the title and in the hub, among others), and the ones cut along the water as lists.

## Both nearer to full speed

26-12-2026. A second of game must take 1,000 ms or less. Two moments are timed: a beach of the first game (`first1.rec`, frames 3,060 to 3,660) and the river of the second (`second1.rec`, 8,460 to 8,880). Milliseconds for 60 frames, mean:

| | Beach | River |
|---|---|---|
| Before | 1,202 | 1,722 |
| Functions placed again in memory | 1,178 | 1,711 |
| The clock without interrupts, the scenery's short way, water with records of its own | 1,122 | 1,469 |
| The third game's routines lent to the other two, everything placed again | 1,115 | 1,387 |

- **Placed again.** The processor keeps the 16 KB of program it used last, and two functions that share a place in there throw each other out. A list per game (`n64/code_usa1.ld`, `code_usa2.ld`) says which go where. The program had changed since, so the list was old. That had cost the beach its last 2%, and the river half of it.
- **The clock.** The games count time with a timer that interrupts them hundreds of times a second. Each interrupt stops the game, saves its registers, asks who called and goes back, all to add one to a number. Now the number is raised directly (`t2_fire` in `runtime/hw.c`). Interrupts drop from 55,411 to 4,135 in the beach's recording. On the PC it is off unless `R64_HW=timer` asks for it, because it changes at which instruction things happen, and with that the reference states.
- **The scenery's short way.** A piece whose corners all look the same as in the last picture keeps its record, and only its depth is worked out again, from its middle. The third game had this; in the first two, places are numbers with a sign and in other units, so it was seldom taken.
- **Water.** A corner of the river moves in every picture, so its polygons never kept anything. They now have records of their own, where only the heights are written.
- **Lent routines.** The three games were made from the same code, so many of the third's functions are in the other two, somewhere else. Compared by content, not by address, some match to the last instruction but for the addresses. Those need a line in `natives.txt` with the place and the sum of the original; the routine is the same. The second game's script interpreter is the third's without its last three instructions: `runtime/n_second_script.c` gives the addresses and includes `n_script.c`. The first game's is another one, and stays translated.

**Checked.** Both recordings complete with `R64_NATIVE=check`, and ten levels of the second played by the automatic player: 0 different. (One alarm in level `02` was the check's own: it missed a step of the original while counting them. It now also looks at the place in the script.) Every scenery list of the last stretch of both recordings (731 and 300 pictures), and of levels `02`, `07` and `12` (tint, fog, dark), equal to the one from the code before: 0 different. The reference states, below, come out in both engines; with `R64_HW=timer` the two engines agree with each other too. Not checked: the scenery lists of the levels that tremble, the first game's other levels, and the pictures of the console.

**What takes the time now.** On the beach, the translated code a third (a good part of it waiting for program from the cartridge memory), the scenery 15% and the objects 12%. The windows over 1,200 ms are the ones that unpack pages of the disc: 300 to 530 ms each. On the river, the translated code a quarter, the scenery 20% and the objects cut along the water 8%.

**Next**, the most useful first:

1. A `quick` pack for the first game (`tools/pack.py ... quick`, 61.4 MB, which fits): its pages unpack faster. Some 50 ms of the beach's mean, by estimate. Not timed.
2. The river's water-cut objects on the second processor.
3. The first game's script interpreter (`800201DC`) by hand, 6% of the beach.
4. Jumps through a table inside a function: the translator goes back through the function's front door (`block_enter`), and could go straight to the piece. Shared with the third game.
5. `first_obj_draw`: keep what each model's faces ask for instead of asking again.

## The other regions

Looked at on 22-12-2026: Europe and Japan, for both games. Level files were taken apart and their entries compared one by one, wherever on the disc they are.

| | Language of the texts | Speech pages | Level files | Packed |
|---|---|---|---|---|
| First, USA | English | none | 44 | 56.7 million bytes |
| First, Europe | English only | none | 44 | 56.9 |
| First, Japan | Japanese, some English | none | 44 | 56.6 |
| Second, USA | English | 7 MB | 38 | 63.1 |
| Second, Europe | English, Spanish, French, German, Italian | 36 MB | 42 | 88.7 |
| Second, Japan | Japanese, some English | 26 MB | 38 | 74.0 |

- **All six are translated and run** 3,000 frames with the same made-up presses, up to the first level or the menu, with nothing changed in the runtime.
- **The first game fits in a cartridge in any region.** Europe shares 83% of its contents with USA and Japan two thirds, but only 2 of the 44 level files are the same to the byte: nearly every level was touched.
- **The second fits only as the USA has it.** Europe has the five languages the third game has, chosen in the title menu, and four level files more, with the numbers the third uses for the opening in the other languages. Keeping one language (`only=`, chapter 8) should bring it down as it did there, but the packer looks for the third game's title screen and does not find it: not done yet. Japan seemed to have 19 MB of speech that USA does not. **To be looked at again**: in the third game the same figure turned out to be the same few lines counted once a level (chapter 8, "The Japanese disc does fit"), and here it was counted with the same tool.
- **Two copies of the first European disc** go round, "EDC" and "No EDC". EDC is the error detection code at the end of a sector. The two differ in 4 sectors of 267,697, and there only in that code: worked out in one, zero in the other. For us they are the same disc.
- **Not known yet**: a folder on the second Japanese disc with a small program and a 48 MB file (`BANJ`), left out of the pack; and how the European games behave at 50 pictures a second.
- **Do not trust the date on the disc.** Three of them, two years apart, say 29 February 1996 at the same second.

The packer leaves out what is not the game's even when it lies among its files, as on the Japanese disc of the first: 320 MB of filler that had been taken for data.

## Checked

3,000 frames of each with the same made-up button presses, up to the first level of the first game and the title menu of the second: translated code and interpreter end in the same state (`D9627E25989E948C` and `810A872510FA068C`), from the disc and from the pack. The third game's reference (`level1s.rec`) ends where it always did.

The free test program with a real console's answers (chapter 5) agrees on the first of the new commands and stops before the rest, at a combination of the matrix command that makes no sense and that we do not imitate. Nobody has played either game yet.

**The order of the program** (23-12-2026). Both games have their functions placed from a list of what really ran, like the third (chapter 6, "Placed from what really happens"): 8 to 19% less time and 64 KB more left. `sh tools/cachetrace/again.sh <tool> <pack> usa2 <snapshot> <recording> <frame>...` makes the order again after changing the program; without that, 16 KB are lost for each function that has grown, three times at most, and then the gain.
