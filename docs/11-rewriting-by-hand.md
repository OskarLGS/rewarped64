# 11. Rewriting the game's functions by hand

Chapter 4 turned every function of the game into C automatically, and chapter 9 replaced two big drawing routines with our own. This chapter is about the road between the two: taking the game's functions one by one, understanding what each does, and writing it again by hand, so that in the end nothing translated is left (the long-term goal in `docs/roadmap.md`).

## How much there is, inside level 1

The test program can count, for every instruction of the game, how many times it ran (`R64_PROFILE` with the interpreter). Taking two counts, at frames 4,800 and 5,400 of the recorded session, and subtracting, gives what ten seconds of level 1 run:

- 228 million instructions, of which 79 million are the wait for the next video frame (skipped already: chapter 6).
- 439 different functions of the executable, with 38,000 instructions between them: half of all the program.
- Only 1,131 instructions of code inside level files, run 225,000 times: 0.1%.

The time is very unequal. The first two functions of the list, the objects' loop and the scenery's routine, take 31% and are rewritten already (chapter 9). The next ten are the rest of the hand-written drawing code and take another 43%; the twelve together are 1,244 instructions. After them, function number 50 takes 0.1%, and number 100 nearly nothing.

So "rewrite level 1" means two very different jobs: a few dozen functions that matter for speed, and some four hundred that matter only for the goal of having nothing translated.

## One way in for all of them

Each rewritten function has a name that says what it does and lives in its own file, `runtime/n_<name>.c`. It is listed in `runtime/natives.txt` with that name, the address where the USA disc has it (the number the game's functions are known by until somebody understands them) and a sum of its words. The translator puts at the start of that function a call to `native_call` (`runtime/natives.c`), which calls ours; ours answers 1 when it has done the whole job, or 0, having touched nothing, to leave that call to the original. The sum is there because another disc may have something else at that address: if the words do not match, the translator says so and keeps the translated code. A third number, when there is one, is the register through which the function returns: the game's hand-written drawing code is reached through tables of pointers and goes back through `a2` or `t9` as often as through `ra`.

The address may also be a way into the middle of a translated function, as long as a block starts there: hand-written code jumps into other routines' tails, and the translator keeps such a tail inside the function that jumps into it. The sum is then taken from that address to the first return (chapter 9, "A matrix product that gained nothing").

Two rules make the comparison possible:

- **Ours leaves what the original leaves**: the same memory, the same scratchpad, the same 3D coprocessor, and the registers a function hands back to its caller. The registers any function may spoil are not compared, nor the 4 KB under the stack pointer, where the original keeps its own variables. A hand-written function that hands back results in unusual registers says so, and those are compared too.
- **It takes no time and is never interrupted.** That changes the final state of a session by design, as with chapter 9's routines; with the rewritten functions off, the state is the usual one.

`R64_NATIVE=check` in the test program runs both at every call, from the same state, and prints the first ten differences of each function. At first each call copied and compared all 2 MB of the game's memory, and the check took five times as long as the game; now every write to memory notes its 4 KB page first, and only the pages one of the two wrote are copied and compared (600 frames of level 1: 21 s instead of 73, 15 without checking). A rewritten function must therefore write the game's memory through `mem_w8`, `mem_w16` and `mem_w32`. Interrupts are held off while the original runs for the comparison: the first try counted the work of an interrupt handler as the function's (a counter of the game one higher in the original), and blamed ours.

## The first one

The pilot is the game's sine and cosine (`sine_cosine`, at `800422A0`): an angle of 4,096 to the turn goes in, both come out, from a table of a quarter of a turn read forwards, backwards, or with the sign changed. Small, but called 54,000 times in those ten seconds, and with a peculiarity worth copying: a negated value is cut to 16 bits and a positive one is not, and a caller may notice. 0 differences in 53,647 calls of the recorded session and in 4.2 million over the 42 level files played by the automatic player; breaking one value in 256 on purpose gives 11.

## The busiest game logic on the N64

A profile on the console inside level 1 (frame 5,160 of the recorded session) put five translated functions of the game's logic at the top: `8001D67C` (2.5% of the time), `8001B7A0` (1.4%), `8001E78C` (1.3%), `80040CD4` (1.1%) and `8001CA68` (0.8%). The plan was to take them in that order. Looking at what each calls changed it:

- **`8001D67C` is the object's turn**, the function that runs every object once a picture: it asks the game's script interpreter (the hand-written code at `80038E28`) to run the object's script, moves it, and calls seven other functions, among them the next three of the list. A rewritten function may not call the original code, so this one can only come after everything below it. Left as it is.
- **`8001E78C` is the object's movement and collisions**: 1,231 instructions that call some twenty other functions, which call more. Left too.
- The other three are done: what they call is either small enough to rewrite inside them, or, in one case, left to the original.

### Putting an object in the drawing lists (`queue_for_drawing`, `8001B7A0`)

Once an object has had its turn, this function adds it to the lists the drawing code reads later. Every picture starts with an empty pool of memory; each object takes a record from it, fills it in and links it at the head of a list. What the record holds depends on what the object is drawn as:

- **A model** (most objects): which frames of its animation to blend, its pose, its colour, how it is lit. For some kinds of lighting the direction of the light is turned into the object's own axes, with its 3x3 matrix, and made one unit long; for that the game has its own integer square root, a small piece of hand-written code that works out two bits of the answer at a time, and ours does the same.
- **A sprite, or a row of sprites** (flat pictures that always face the camera). Before using a sprite's texture the original asks another function to find it. That function, once it has found a texture, marks it and from then on does nothing at all. So ours looks at the marks first: if every sprite of the object is marked, it does the whole job; if one is not (the first picture an object is seen), it answers 0 and the original does it, lookup included. In ten seconds of level 1 that happens 103 times in 27,978 calls.
- Something else, linked in a second list.

When the pool is nearly full the object is not drawn, except the hero.

Two things are worth copying exactly even though nobody would notice them on screen. A compiled function leaves in `v0`, `v1`, `hi` and `lo` whatever its last instructions put there, and the check compares those registers, so ours sets them as the original leaves them: the last multiplication or division decides `hi` and `lo`. And the original has a slip: when it adds two directions it adds the third coordinate to the second one. Ours does the same, since the result is what the game has always drawn.

### Making an object's numbers fit (`scale_to_fit`, `80040CD4`)

This is part of the hand-written drawing code, not compiled C: it is reached from the middle of the objects' drawing with its inputs in odd registers (the object in `v1`) and in its caller's stack, and its last part is a jump into another routine. Before an object is drawn, the 3D coprocessor holds where it is relative to the camera. The coprocessor works with 16-bit numbers, so a far object would overflow. The function estimates the distance cheaply (the largest of the three coordinates plus a quarter of each other one), counts how many halvings bring it under 15 bits, and a few more if the object's scale needs them; then it halves the position, the scale and a depth by that count, and also the rotation matrix, which it does by asking the coprocessor itself to multiply the matrix by a diagonal one. Finally it sets three depth biases used to sort the object among the scenery.

Since it is hand-written, the code that runs after it might read any register it leaves behind, not only the ones compiled code hands back. So ours sets every register the original changes (eleven of them, besides `v0`) and all are compared.

This one found a hole in the check itself: the check did not put the 3D coprocessor back before running the original, so the original started from what ours had already halved, computed a different count, and the two disagreed (362,075 times over the 42 level files). Now the coprocessor is saved before ours runs and put back before the original does.

### The object's timers and drawn rotation (`pose_for_drawing`, `8001CA68`)

Called for every object before it is drawn. Objects can be in one of a few short timed states (flashing after a hit, for instance): each started at a known frame and ends by itself after 16, 61, 451 or 601 frames, some sooner when a flag is set; some of those states also set a fixed size and a turn that steps a quarter at a time. Then the rotation the object will be drawn with is copied from one of three sets the game keeps, the later ones winning when they are not zero. It has a call to another function on one path, but that path can only be reached if the state changes between two reads of it, and nothing in between writes it; ours leaves that path out.

### How they were checked

All three with `R64_NATIVE=check`: over ten seconds of level 1 (frames 4,800-5,400), over the whole recorded session, and over the 42 level files played by the automatic player (12,000 frames each, seed 1). Each was also broken on purpose once, to see the check bite: a wrong word in a row of sprites (714 differences in the ten seconds), a wrong `hi` after the square root's division (shown at once, in the lit models), a wrong angle copied (30,510), a wrong rotation matrix after halving (none in the ten seconds of level 1, where no object is far enough to need halving; 362,078 over the 42 level files).

| Function | Recorded session: calls | left to the original | different | 42 level files: calls | left | different |
|---|---|---|---|---|---|---|
| `queue_for_drawing` | 225,710 | 143 | 0 | 4,151,628 | 4,067 | 0 |
| `scale_to_fit` | 221,353 | 0 | 0 | 3,957,287 | 0 | 0 |
| `pose_for_drawing` | 288,111 | 0 | 0 | 5,915,331 | 0 | 0 |

With the rewritten functions off the recorded session ends in the usual state, `D7EDB7AB1F403068`.

### Speed on the N64

Built into the ROM with the recorded session inside (`make -C n64 IMAGE=build/run/packs/usa.pack REC=build/level1b.rec`) and run in ares, seconds per 60 frames:

| | Level 1, frames 4,800-5,400 (mean of 10) | Frames 0-5,400 (mean of 90) | Memory left |
|---|---|---|---|
| Without the three | 2.192 | 2.072 | 104 KB |
| With them | 2.197 | 2.055 | 40 KB |

No gain inside level 1 (0.2% slower, well inside the 11% that the placement of code alone can make), 0.8% faster over the whole run, and 64 KB of memory lost. The memory is the step described in chapter 6: the three add 7.5 KB of code, which pushes the small data past an 8 KB boundary and the game's memory, which must start at a multiple of 64 KB, up one step. Making the access functions out of line and the three files `-Os` brought them to 5.3 KB, not enough.

Why no gain: on the N64 the translated code reaches the game's memory with a single load or store, through the processor's address translation (chapter 6, "Memory without a call"). A rewritten function in C goes through `mem_r32` and friends, which check every address and swap bytes where needed: a dozen instructions where the translated code has one. What it saves (the block starts, the copies of registers) it spends there. To be faster it would have to look the object up once and then read its fields straight from a host pointer, with the stack in the scratchpad handled apart.

So the three are marked `pc` in `runtime/natives.txt`: the translator puts their call inside `#ifndef R64_SMALL`, and the N64 build keeps its translated code and its 104 KB, exactly as before. On the PC they are on with `R64_NATIVE=1`, as the others.

A last mark, `cd`, is for the seven calls of the game's CD library done without a drive (`runtime/n_cd.c`): they go by a switch of their own and are not compared call by call, because the original waits for a drive and ours does not ([chapter 8](08-fitting-the-cartridge.md), "No drive").

### The same road to memory as the translated code

That was put right the same day (21-12-2026), and with less than "a host pointer to the object". On the N64 the game's memory is already where the translated code finds it: at the game's own address moved by a fixed amount (`GUEST_HOME`), mapped by the processor's address translation. So the functions rewritten by hand are now built with `HAND` (`n64/Makefile`), and in them `mem_r32` and its brothers become a single load or store at that place, with no test (`r64.h`). Nothing else changes in the functions: on the PC they still go through the checking calls, so `R64_NATIVE=check` compares them as before.

The limit: only main memory and the scratchpad are behind that address. A hardware address would stop the instruction, which in translated code is caught and done the long way, but the compiler may have put it where it cannot be taken up again. None of the functions rewritten so far is ever handed one.

With that the three are on in the N64 build too (`pc` removed). Same recorded session, level 1, frames 4,800-5,400, seconds per 60 frames: 2.54 without them, 2.40 with them, 5.5% faster. The code is smaller as well (6 KB for the four, against 7.5 KB for three before), and the game's memory stays where it was: 104 KB left.

## Outside the drawing code

Another agent rewrites the hand-written drawing code (`80038E28` to `80042ED4`) for the second processor; this part of the chapter is about the rest. A profile on the console inside level 1 (frame 5,100 of the recorded session), and counts of what the interpreter runs there on the PC, gave the list to work down. At its top are the object's turn and its movement (`8001D67C`, `8001E78C`), which call the game's script interpreter (in the drawing code's range) and some twenty other functions, so they come last. Below them, the functions that call nothing come first.

### Reading a property (`read_property`, `80032710`)

The things in a level file (an object's path, its colours, a list of numbers) carry their data as *properties*: a set of 8-byte headers sorted by the property's number, each saying where its values are, what kind they are (bytes, halves or words, signed or not, alone or in threes), how many rows there are and whether each row has its own length. Sets can be chained. Some properties have one row per *key*, each key placed along a scale (time, or distance along a path).

This function finds a property by its number, by halves in each set in turn, and then answers one of four questions, chosen by its fifth argument: the row of the key a position falls in, the same only if the position is exactly on a key, the row with a given number, or the values *between* two keys, blended by where the position falls between them and written element by element into a buffer. The blend is the first value plus the difference times the fraction, rounded; a position exactly on a key, or the last key, or a next row of another length, copies the values as they are. It answers the row's (or the buffer's) address or 0, and hands back the row's length and the header through pointers.

It is compiled C and calls nothing, so ours copies what it leaves in `v1`, `hi` and `lo` too: the last thing it happened to put there, which depends on the path taken (the middle of the last search, the last multiplication). The division of the position between two keys is done as the processor does it, including the case of two keys at the same place (which would stop the game: never seen).

Checked as the others: 396,149 calls in the recorded session and 6,358,283 over the 42 level files, 0 different, none left to the original. Rounding the blend the other way on purpose gives 1,716 differences in the recorded session. `make check` still ends in `D7EDB7AB1F403068`.

On the console (profile at frame 5,100, the same ROM with and without it): the translated function took 0.80% of the time, ours 0.22%. The whole ROM was not faster: 2.256 s per 60 frames against 2.247, frames 4,920-5,400 from the snapshot. As chapter 6 explains, moving code by a few kilobytes changes which functions share places in the instruction cache, by more than this gains; the profile shows it (some unrelated functions, `gte_point`, the division helper, twice as slow in one build and not the other). Gains this small can only be seen function by function.

### Leaving the translated body out

A rewritten function that always does the whole job (never answers 0) does not need its translated code on the console. `whole` after its line in `runtime/natives.txt` makes the translator write, for the N64 (`R64_SMALL`), only its first block: charge it, call ours, return. Coming in anywhere else would be a jump into its middle, which nothing does; if it ever happened, the interpreter would take it (`interp_force`). The addresses that follow `whole` are functions only its own jumps reach (the jump table of `read_property` lands in five pieces the analysis took for functions of their own): on the N64 they become a call to the interpreter too. The PC keeps everything, so `R64_NATIVE=check` works as before. This holds also with `-DNATIVE=0`: a whole function's native is the only code there is.

`pose_for_drawing` and `read_property` are marked so. Together the ROM's code and data are 2.7 KB smaller (6,094,256 bytes against 6,091,552 by `size`), but the memory left does not move yet: the small data starts at a multiple of 8 KB, and the code and data before it must shrink by about 1 KB more before it, the large variables and the game's memory (at a multiple of 64 KB) all come down a step, giving 64 KB back. Speed is again the placement lottery: the same session ran at 2.391 s per 60 frames with the bodies left out, 6% slower than with them kept, while the profiles of the two builds show the time lost in functions that have nothing to do with these two.

### Five small ones, and what a call costs

Then five short functions called very often, all "whole":

- **`script_operand` (`80038C94`) and `script_operand_address` (`80038C24`)**: the script interpreter's helpers that fetch an operand of a script instruction, or work out where one is to be written. Twelve bits say what the operand is: a word of one of two tables of constants, a number written in the instruction, one of the game's variables, a flag, a field of the object or of one of the objects it is linked to, or the top of the object's own stack (popped, or pushed). They are hand-written and keep their state in saved registers of the interpreter (the object, the tables, the stack's top), so ours also leaves `a0` exactly as the original does, in case the code after it looks.
- **`push_frame` (`8001D588`)**: a call in an object's script, which pushes onto the object's stack a word, the place to go on from, and a word remembering where the old frame was and where the arguments begin.
- **`property_value` (`80032DF8`) and `property_length` (`80032EDC`)**: two doors into `read_property`, for one value read back by its kind (or a default when there is none) and for the length of a row. They lay out its arguments on the stack exactly as the original does and call ours as C.

0 differences over the recorded session (3.9 million calls of the first, 0.75 of the second, 224,000, 119,000 and 72,000) and over the 42 level files (73 million calls of `script_operand`); each broken on purpose once, each bit (from 18,275 differences to every call).

On the console they gain nothing yet. In the profile their own code takes a fifth of what the translated code took, but the translated function is still entered first, charges its first block and calls ours, and for a function of a dozen instructions that call is most of the cost: `80038C94` went from 0.73% of the time to 0.61% plus 0.17% in ours. Functions this small pay only when the caller calls ours directly, which the translator did not do yet (it does now: "Calling ours straight", below); meanwhile they count for the goal of having everything written by hand, and leave their translated bodies out of the ROM.

### Finding an entry, and an object's frame

The first that pays on the console is a group of three, around the way the game finds things in its level files:

- **`find_entry` (`800142B4`)**: things in the game refer to an entry of a level file through a word that holds either the entry's name, or, once it has been looked up, the address of the entry's record; the record's first word is where the entry is in memory while its page is loaded. Ours answers the common case: looked up, loaded, and nobody asking to keep the page. The rest (looking a name up, loading a page from the disc, counting a page as in use) stays with the original: ours says "not mine" without touching anything. In the recorded session that is one call in ten; over the 42 level files one in seven.
- **`animation_frames` (`8001B524`)**: from an object's animation and its place in it (in 256ths of a frame), the frame or the two frames to blend between. Some animations keep only every second frame, and then an odd place blends the two stored around it.
- **`object_frame` (`8001B0BC`)**: brings up to date, every picture and for every object, what its animation shows: the animation's entry, the frames, the frame's model and, for the hero only, its box scaled by the hero's size. It calls the other two; when `find_entry` would have to leave a case to the original, ours finds out before writing anything and leaves the whole call to the original.

None of them is "whole", so the translated bodies stay. 0 differences over the recorded session (219,000, 287,000 and 256 calls) and the 42 level files (3.7 million, 5.9 million and 3,097), each broken on purpose once. On the console, profile at frame 5,100 of level 1: the three took 1.9% of the time translated, 0.8% written by hand (most of it `object_frame`, 0.5%), so about 1% gained. The timing from the snapshot moved the other way (2.349 to 2.370 s per 60 frames), within the noise that placement alone makes.

## Calling ours straight

Until now a rewritten function was reached through the translated one: the caller called the translated function, which charged its first block, asked whether rewritten functions were on, and called `native_call`, which on the console did nothing more than call ours through a pointer. For a function of a dozen instructions that road cost as much as the function.

Now, where the translator knows the callee (a `jal`, or a `j` that leaves for another function, to an address in `runtime/natives.txt`), the caller calls ours itself:

- **On the console** (`R64_SMALL`) the call is plain C: `native_on && script_operand()`. A function marked `whole` is called with no question at all, since it never leaves a call to the original. One marked `pc` is not called.
- **On the PC** it goes through `native_call` as before, so `R64_NATIVE=check` still runs both and compares, and the counts in the report are the same kind of number.
- **When ours says "not mine"** the caller enters the translated function with 1 as the place to start: its first block, but without asking ours a second time (asking twice would do the same work twice, and count every such call twice on the PC). The translated function's own question at its start stays, for callers the translator cannot see (jumps through registers, the interpreter).
- **A function that returns through another register** (`a2`, `t9`: the link number in `natives.txt`) is handled as at the start: the caller takes the address to go on from that register.

Two things change on the way, both of the kind chapter 9 already accepted. The first block of the translated function is no longer charged when ours does the work, so a session with rewritten functions on keeps a little less time than before (they take no time anyway). And an interrupt due at that moment is taken at the caller's next block instead. One case keeps the old road: when the call's delay slot is a load whose register the callee's first instruction reads (a "late" load, chapter 4: that instruction must still see the old value), because block starts are where such a load is put in place. A way into the middle of another function (the matrix products) also keeps the old road; both are PC only.

Checked: `make check` ends in `D7EDB7AB1F403068` (the rewritten functions are off there, and then the caller takes exactly the old road); `R64_NATIVE=check` over the recorded session and over the 42 level files gives 0 differences for all sixteen (71 million calls of `script_operand` over the level files); the fast sweep gives the same states as the build before; `make test` passes. Breaking `script_operand` on purpose (one value in 256 one higher) gives 17,126 differences over the recorded session: the check still sees what the direct calls do.

On the console, snapshots of the recorded session, the same ROM built before and after, seconds per 60 frames:

| | Before | After | |
|---|---|---|---|
| Level 1, frames 4,860-5,400 (snapshot at 4,800, mean of 10) | 2.268 | 2.196 | 3.2% faster, every one of the 10 measures faster |
| Level hub, frames 3,180-3,360 (snapshot at 3,120, mean of 4) | 1.929 | 1.817 | 5.8% faster |

The profile at frame 5,100 says where: the first blocks of `sine_cosine`, `script_operand`, `script_operand_address` and `push_frame` (0.3-0.4% each before) are gone from the list of busiest translated functions. The code is 3.9 KB bigger (the question and the way back at each of the 314 places that call one), which did not move the game's memory: 68 KB left in the ROM for playing, as before.
