# 11. Rewriting the game's functions by hand

Chapter 4 turned every function of the game into C automatically, and chapter 9 replaced two big drawing routines with our own. This chapter is about the road between the two: taking the game's functions one by one, understanding what each does, and writing it again by hand, so that in the end nothing translated is left (the long-term goal in `docs/roadmap.md`).

The chapter goes in this order:

1. **What it is about**: how much code there is, and the one way in that every rewritten function has.
2. **How to write one**: from the smallest function to the ones that call the game, each kind with a new trick. These sections were written as the work went on, and each builds on the one before; read them in order.
3. **How it is checked, and the traps**: what the comparison sees, what it cannot see, and the mistakes made.
4. **Reference**: which function is in which file, by area. Nobody needs to read it from top to bottom.
5. **The code of the level files**, **what is never left to the original**, and **what was left at the end**, the last work done.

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

### The words of the list

Each line of `runtime/natives.txt` is an address, a sum, a name and perhaps some marks. The top of that file explains them; in short:

| Mark | Meaning |
|---|---|
| a number | the register the function returns through, when it is not `ra` |
| `whole` | ours never leaves a call to the original, so the N64 carries no translated body; the addresses after it are functions that only the original's own jumps reach, which go too |
| `parts` | ours calls the game's code ("Functions that call the game", below); the addresses after it are the places where those calls come back |
| `falls` | after `parts`: the function is a few instructions that fall into the next one, and ours does both |
| `drops` | the functions after it (the cases of a jump table, for instance) are reached by nothing else, so the N64 goes without them |
| `spare` | by hand, with lines of their own, and nothing in the game gets to them, or only through what the N64 has closed: it goes without them, and stops with a message if it is wrong ("Batch 28", "Batch 30") |
| `pc` | not in the N64 build: it is no faster there |
| `cd`, `hw` | the disc's and the controllers' libraries, answered without a drive or a serial port (chapters 8 and 6); they have switches of their own |
| `scenery` | the routine of chapter 9, which has its own way in and its own check |

The level files' code has a list of its own, `runtime/level_natives.txt` ("The code of the level files", near the end).

## How to write one

### The first one

The pilot is the game's sine and cosine (`sine_cosine`, at `800422A0`): an angle of 4,096 to the turn goes in, both come out, from a table of a quarter of a turn read forwards, backwards, or with the sign changed. Small, but called 54,000 times in those ten seconds, and with a peculiarity worth copying: a negated value is cut to 16 bits and a positive one is not, and a caller may notice. 0 differences in 53,647 calls of the recorded session and in 4.2 million over the 42 level files played by the automatic player; breaking one value in 256 on purpose gives 11.

### The busiest game logic on the N64

A profile on the console inside level 1 (frame 5,160 of the recorded session) put five translated functions of the game's logic at the top: `8001D67C` (2.5% of the time), `8001B7A0` (1.4%), `8001E78C` (1.3%), `80040CD4` (1.1%) and `8001CA68` (0.8%). The plan was to take them in that order. Looking at what each calls changed it:

- **`8001D67C` is the object's turn**, the function that runs every object once a picture: it asks the game's script interpreter (the hand-written code at `80038E28`) to run the object's script, moves it, and calls seven other functions, among them the next three of the list. A rewritten function may not call the original code, so this one can only come after everything below it. Left as it is.
- **`8001E78C` is the object's movement and collisions**: 1,231 instructions that call some twenty other functions, which call more. Left too.
- The other three are done: what they call is either small enough to rewrite inside them, or, in one case, left to the original.

#### Putting an object in the drawing lists (`queue_for_drawing`, `8001B7A0`)

Once an object has had its turn, this function adds it to the lists the drawing code reads later. Every picture starts with an empty pool of memory; each object takes a record from it, fills it in and links it at the head of a list. What the record holds depends on what the object is drawn as:

- **A model** (most objects): which frames of its animation to blend, its pose, its colour, how it is lit. For some kinds of lighting the direction of the light is turned into the object's own axes, with its 3x3 matrix, and made one unit long; for that the game has its own integer square root, a small piece of hand-written code that works out two bits of the answer at a time, and ours does the same.
- **A sprite, or a row of sprites** (flat pictures that always face the camera). Before using a sprite's texture the original asks another function to find it. That function, once it has found a texture, marks it and from then on does nothing at all. So ours looks at the marks first: if every sprite of the object is marked, it does the whole job; if one is not (the first picture an object is seen), it answers 0 and the original does it, lookup included. In ten seconds of level 1 that happens 103 times in 27,978 calls.
- Something else, linked in a second list.

When the pool is nearly full the object is not drawn, except the hero.

Two things are worth copying exactly even though nobody would notice them on screen. A compiled function leaves in `v0`, `v1`, `hi` and `lo` whatever its last instructions put there, and the check compares those registers, so ours sets them as the original leaves them: the last multiplication or division decides `hi` and `lo`. And the original has a slip: when it adds two directions it adds the third coordinate to the second one. Ours does the same, since the result is what the game has always drawn.

#### Making an object's numbers fit (`scale_to_fit`, `80040CD4`)

This is part of the hand-written drawing code, not compiled C: it is reached from the middle of the objects' drawing with its inputs in odd registers (the object in `v1`) and in its caller's stack, and its last part is a jump into another routine. Before an object is drawn, the 3D coprocessor holds where it is relative to the camera. The coprocessor works with 16-bit numbers, so a far object would overflow. The function estimates the distance cheaply (the largest of the three coordinates plus a quarter of each other one), counts how many halvings bring it under 15 bits, and a few more if the object's scale needs them; then it halves the position, the scale and a depth by that count, and also the rotation matrix, which it does by asking the coprocessor itself to multiply the matrix by a diagonal one. Finally it sets three depth biases used to sort the object among the scenery.

Since it is hand-written, the code that runs after it might read any register it leaves behind, not only the ones compiled code hands back. So ours sets every register the original changes (eleven of them, besides `v0`) and all are compared.

This one found a hole in the check itself: the check did not put the 3D coprocessor back before running the original, so the original started from what ours had already halved, computed a different count, and the two disagreed (362,075 times over the 42 level files). Now the coprocessor is saved before ours runs and put back before the original does.

#### The object's timers and drawn rotation (`pose_for_drawing`, `8001CA68`)

Called for every object before it is drawn. Objects can be in one of a few short timed states (flashing after a hit, for instance): each started at a known frame and ends by itself after 16, 61, 451 or 601 frames, some sooner when a flag is set; some of those states also set a fixed size and a turn that steps a quarter at a time. Then the rotation the object will be drawn with is copied from one of three sets the game keeps, the later ones winning when they are not zero. It has a call to another function on one path, but that path can only be reached if the state changes between two reads of it, and nothing in between writes it; ours leaves that path out.

#### How they were checked

All three with `R64_NATIVE=check`: over ten seconds of level 1 (frames 4,800-5,400), over the whole recorded session, and over the 42 level files played by the automatic player (12,000 frames each, seed 1). Each was also broken on purpose once, to see the check bite: a wrong word in a row of sprites (714 differences in the ten seconds), a wrong `hi` after the square root's division (shown at once, in the lit models), a wrong angle copied (30,510), a wrong rotation matrix after halving (none in the ten seconds of level 1, where no object is far enough to need halving; 362,078 over the 42 level files).

| Function | Recorded session: calls | left to the original | different | 42 level files: calls | left | different |
|---|---|---|---|---|---|---|
| `queue_for_drawing` | 225,710 | 143 | 0 | 4,151,628 | 4,067 | 0 |
| `scale_to_fit` | 221,353 | 0 | 0 | 3,957,287 | 0 | 0 |
| `pose_for_drawing` | 288,111 | 0 | 0 | 5,915,331 | 0 | 0 |

With the rewritten functions off the recorded session ends in the usual state, `D7EDB7AB1F403068`.

#### Speed on the N64

Built into the ROM with the recorded session inside (`make -C n64 IMAGE=build/run/packs/usa.pack REC=build/level1b.rec`) and run in ares, seconds per 60 frames:

| | Level 1, frames 4,800-5,400 (mean of 10) | Frames 0-5,400 (mean of 90) | Memory left |
|---|---|---|---|
| Without the three | 2.192 | 2.072 | 104 KB |
| With them | 2.197 | 2.055 | 40 KB |

No gain inside level 1 (0.2% slower, well inside the 11% that the placement of code alone can make), 0.8% faster over the whole run, and 64 KB of memory lost. The memory is the step described in chapter 6: the three add 7.5 KB of code, which pushes the small data past an 8 KB boundary and the game's memory, which must start at a multiple of 64 KB, up one step. Making the access functions out of line and the three files `-Os` brought them to 5.3 KB, not enough.

Why no gain: on the N64 the translated code reaches the game's memory with a single load or store, through the processor's address translation (chapter 6, "Memory without a call"). A rewritten function in C goes through `mem_r32` and friends, which check every address and swap bytes where needed: a dozen instructions where the translated code has one. What it saves (the block starts, the copies of registers) it spends there. To be faster it would have to look the object up once and then read its fields straight from a host pointer, with the stack in the scratchpad handled apart.

So the three are marked `pc` in `runtime/natives.txt`: the translator puts their call inside `#ifndef R64_SMALL`, and the N64 build keeps its translated code and its 104 KB, exactly as before. On the PC they are on with `R64_NATIVE=1`, as the others.

A last mark, `cd`, is for the seven calls of the game's CD library done without a drive (`runtime/n_cd.c`): they go by a switch of their own and are not compared call by call, because the original waits for a drive and ours does not ([chapter 8](08-fitting-the-cartridge.md), "No drive").

#### The same road to memory as the translated code

That was put right the same day (21-12-2026), and with less than "a host pointer to the object". On the N64 the game's memory is already where the translated code finds it: at the game's own address moved by a fixed amount (`GUEST_HOME`), mapped by the processor's address translation. So the functions rewritten by hand are now built with `HAND` (`n64/Makefile`), and in them `mem_r32` and its brothers become a single load or store at that place, with no test (`r64.h`). Nothing else changes in the functions: on the PC they still go through the checking calls, so `R64_NATIVE=check` compares them as before.

The limit: only main memory and the scratchpad are behind that address. A hardware address would stop the instruction, which in translated code is caught and done the long way, but the compiler may have put it where it cannot be taken up again. None of the functions rewritten so far is ever handed one.

With that the three are on in the N64 build too (`pc` removed). Same recorded session, level 1, frames 4,800-5,400, seconds per 60 frames: 2.54 without them, 2.40 with them, 5.5% faster. The code is smaller as well (6 KB for the four, against 7.5 KB for three before), and the game's memory stays where it was: 104 KB left.

### Outside the drawing code

Another agent rewrites the hand-written drawing code (`80038E28` to `80042ED4`) for the second processor; this part of the chapter is about the rest. A profile on the console inside level 1 (frame 5,100 of the recorded session), and counts of what the interpreter runs there on the PC, gave the list to work down. At its top are the object's turn and its movement (`8001D67C`, `8001E78C`), which call the game's script interpreter (in the drawing code's range) and some twenty other functions, so they come last. Below them, the functions that call nothing come first.

#### Reading a property (`read_property`, `80032710`)

The things in a level file (an object's path, its colours, a list of numbers) carry their data as *properties*: a set of 8-byte headers sorted by the property's number, each saying where its values are, what kind they are (bytes, halves or words, signed or not, alone or in threes), how many rows there are and whether each row has its own length. Sets can be chained. Some properties have one row per *key*, each key placed along a scale (time, or distance along a path).

This function finds a property by its number, by halves in each set in turn, and then answers one of four questions, chosen by its fifth argument: the row of the key a position falls in, the same only if the position is exactly on a key, the row with a given number, or the values *between* two keys, blended by where the position falls between them and written element by element into a buffer. The blend is the first value plus the difference times the fraction, rounded; a position exactly on a key, or the last key, or a next row of another length, copies the values as they are. It answers the row's (or the buffer's) address or 0, and hands back the row's length and the header through pointers.

It is compiled C and calls nothing, so ours copies what it leaves in `v1`, `hi` and `lo` too: the last thing it happened to put there, which depends on the path taken (the middle of the last search, the last multiplication). The division of the position between two keys is done as the processor does it, including the case of two keys at the same place (which would stop the game: never seen).

Checked as the others: 396,149 calls in the recorded session and 6,358,283 over the 42 level files, 0 different, none left to the original. Rounding the blend the other way on purpose gives 1,716 differences in the recorded session. `make check` still ends in `D7EDB7AB1F403068`.

On the console (profile at frame 5,100, the same ROM with and without it): the translated function took 0.80% of the time, ours 0.22%. The whole ROM was not faster: 2.256 s per 60 frames against 2.247, frames 4,920-5,400 from the snapshot. As chapter 6 explains, moving code by a few kilobytes changes which functions share places in the instruction cache, by more than this gains; the profile shows it (some unrelated functions, `gte_point`, the division helper, twice as slow in one build and not the other). Gains this small can only be seen function by function.

#### Leaving the translated body out

A rewritten function that always does the whole job (never answers 0) does not need its translated code on the console. `whole` after its line in `runtime/natives.txt` makes the translator write, for the N64 (`R64_SMALL`), only its first block: charge it, call ours, return. Coming in anywhere else would be a jump into its middle, which nothing does; if it ever happened, the interpreter would take it (`interp_force`). The addresses that follow `whole` are functions only its own jumps reach (the jump table of `read_property` lands in five pieces the analysis took for functions of their own): on the N64 they become a call to the interpreter too. The PC keeps everything, so `R64_NATIVE=check` works as before. This holds also with `-DNATIVE=0`: a whole function's native is the only code there is.

`pose_for_drawing` and `read_property` are marked so. Together the ROM's code and data are 2.7 KB smaller (6,094,256 bytes against 6,091,552 by `size`), but the memory left does not move yet: the small data starts at a multiple of 8 KB, and the code and data before it must shrink by about 1 KB more before it, the large variables and the game's memory (at a multiple of 64 KB) all come down a step, giving 64 KB back. Speed is again the placement lottery: the same session ran at 2.391 s per 60 frames with the bodies left out, 6% slower than with them kept, while the profiles of the two builds show the time lost in functions that have nothing to do with these two.

#### Five small ones, and what a call costs

Then five short functions called very often, all "whole":

- **`script_operand` (`80038C94`) and `script_operand_address` (`80038C24`)**: the script interpreter's helpers that fetch an operand of a script instruction, or work out where one is to be written. Twelve bits say what the operand is: a word of one of two tables of constants, a number written in the instruction, one of the game's variables, a flag, a field of the object or of one of the objects it is linked to, or the top of the object's own stack (popped, or pushed). They are hand-written and keep their state in saved registers of the interpreter (the object, the tables, the stack's top), so ours also leaves `a0` exactly as the original does, in case the code after it looks.
- **`push_frame` (`8001D588`)**: a call in an object's script, which pushes onto the object's stack a word, the place to go on from, and a word remembering where the old frame was and where the arguments begin.
- **`property_value` (`80032DF8`) and `property_length` (`80032EDC`)**: two doors into `read_property`, for one value read back by its kind (or a default when there is none) and for the length of a row. They lay out its arguments on the stack exactly as the original does and call ours as C.

0 differences over the recorded session (3.9 million calls of the first, 0.75 of the second, 224,000, 119,000 and 72,000) and over the 42 level files (73 million calls of `script_operand`); each broken on purpose once, each bit (from 18,275 differences to every call).

On the console they gain nothing yet. In the profile their own code takes a fifth of what the translated code took, but the translated function is still entered first, charges its first block and calls ours, and for a function of a dozen instructions that call is most of the cost: `80038C94` went from 0.73% of the time to 0.61% plus 0.17% in ours. Functions this small pay only when the caller calls ours directly, which the translator did not do yet (it does now: "Calling ours straight", below); meanwhile they count for the goal of having everything written by hand, and leave their translated bodies out of the ROM.

#### Finding an entry, and an object's frame

The first that pays on the console is a group of three, around the way the game finds things in its level files:

- **`find_entry` (`800142B4`)**: things in the game refer to an entry of a level file through a word that holds either the entry's name, or, once it has been looked up, the address of the entry's record; the record's first word is where the entry is in memory while its page is loaded. Ours answers the common case: looked up, loaded, and nobody asking to keep the page. The rest (looking a name up, loading a page from the disc, counting a page as in use) stays with the original: ours says "not mine" without touching anything. In the recorded session that is one call in ten; over the 42 level files one in seven.
- **`animation_frames` (`8001B524`)**: from an object's animation and its place in it (in 256ths of a frame), the frame or the two frames to blend between. Some animations keep only every second frame, and then an odd place blends the two stored around it.
- **`object_frame` (`8001B0BC`)**: brings up to date, every picture and for every object, what its animation shows: the animation's entry, the frames, the frame's model and, for the hero only, its box scaled by the hero's size. It calls the other two; when `find_entry` would have to leave a case to the original, ours finds out before writing anything and leaves the whole call to the original.

None of them was "whole" then, so the translated bodies stayed (batch 27 does the rest of the cases). 0 differences over the recorded session (219,000, 287,000 and 256 calls) and the 42 level files (3.7 million, 5.9 million and 3,097), each broken on purpose once. On the console, profile at frame 5,100 of level 1: the three took 1.9% of the time translated, 0.8% written by hand (most of it `object_frame`, 0.5%), so about 1% gained. The timing from the snapshot moved the other way (2.349 to 2.370 s per 60 frames), within the noise that placement alone makes.

### Calling ours straight

Until now a rewritten function was reached through the translated one: the caller called the translated function, which charged its first block, asked whether rewritten functions were on, and called `native_call`, which on the console did nothing more than call ours through a pointer. For a function of a dozen instructions that road cost as much as the function.

Now, where the translator knows the callee (a `jal`, or a `j` that leaves for another function, to an address in `runtime/natives.txt`), the caller calls ours itself:

- **On the console** (`R64_SMALL`) the call is plain C: `native_on && script_operand()`. A function marked `whole` is called with no question at all, since it never leaves a call to the original. One marked `pc` is not called.
- **On the PC** it goes through `native_call` as before, so `R64_NATIVE=check` still runs both and compares, and the counts in the report are the same kind of number.
- **When ours says "not mine"** the caller enters the translated function with 1 as the place to start: its first block, but without asking ours a second time (asking twice would do the same work twice, and count every such call twice on the PC). The translated function's own question at its start stays, for callers the translator cannot see (jumps through registers, the interpreter).
- **A function that returns through another register** (`a2`, `t9`: the link number in `natives.txt`) is handled as at the start: the caller takes the address to go on from that register.

Two things change on the way, both of the kind chapter 9 already accepted. The first block of the translated function is no longer charged when ours does the work, so a session with rewritten functions on keeps a little less time than before (they take no time anyway). And an interrupt due at that moment is taken at the caller's next block instead. One case keeps the old road: when the call's delay slot is a load whose register the callee's first instruction reads (a "late" load, chapter 4: that instruction must still see the old value), because block starts are where such a load is put in place. A way into the middle of another function (the matrix products) kept the old road too, until 22-12-2026: now it is called straight like the others (chapter 9, "A matrix product that gained nothing").

Checked: `make check` ends in `D7EDB7AB1F403068` (the rewritten functions are off there, and then the caller takes exactly the old road); `R64_NATIVE=check` over the recorded session and over the 42 level files gives 0 differences for all sixteen (71 million calls of `script_operand` over the level files); the fast sweep gives the same states as the build before; `make test` passes. Breaking `script_operand` on purpose (one value in 256 one higher) gives 17,126 differences over the recorded session: the check still sees what the direct calls do.

On the console, snapshots of the recorded session, the same ROM built before and after, seconds per 60 frames:

| | Before | After | |
|---|---|---|---|
| Level 1, frames 4,860-5,400 (snapshot at 4,800, mean of 10) | 2.268 | 2.196 | 3.2% faster, every one of the 10 measures faster |
| Level hub, frames 3,180-3,360 (snapshot at 3,120, mean of 4) | 1.929 | 1.817 | 5.8% faster |

The profile at frame 5,100 says where: the first blocks of `sine_cosine`, `script_operand`, `script_operand_address` and `push_frame` (0.3-0.4% each before) are gone from the list of busiest translated functions. The code is 3.9 KB bigger (the question and the way back at each of the 314 places that call one), which did not move the game's memory: 68 KB left in the ROM for playing, as before.

### The objects' scripts

Most of what makes an object behave (a crate that breaks, an enemy that walks up and down, a fruit that spins) is not in the executable at all. Each kind of object carries, in the level files, a small program of the game's own, and every picture the object's turn (`8001D67C`) asks the game's *script interpreter* to run a stretch of it. The interpreter is hand-written assembly at `80038E28` (USA), with its helpers just before it and some eighty handlers after it.

#### How the interpreter works

A script is a list of 32-bit words, one instruction each. The top 8 bits pick a handler; 82 numbers are in use. Most instructions carry two operands of 12 bits each; jumps carry a distance instead, and some a count of words to drop from the stack.

While it runs, the interpreter keeps everything in the processor's saved registers, so that the game's functions it calls leave them alone: the object, the flags of this run, where some answers are to be written, the two tables of constants of the object's code (its own and the one shared by its kind), the place of the next instruction, the top of the object's stack and the current frame, and the scratchpad. Each object has its own stack inside its record: words of the script's arithmetic, and frames for calls inside the script.

Its loop is a handful of instructions: fetch the word at the current place and move the place on; write the new place into the object (so that anyone who looks at the object knows where its script is); read the address of the handler table, which the game keeps in the scratchpad; take the handler for the top 8 bits; jump to it. Every handler ends by going back to that loop.

An operand's 12 bits say what it is, by their top bits: a word of one of the two tables of constants; a number written in the operand itself (times 256, or times 16); a word of the current frame (the call's arguments and local values); a flag, 0 or 1; a field of one of the objects this one is linked to (its parent, a child...); a field of the object itself; or the top of the stack, taken off it. Two helpers turn an operand into a value, or into the place to write a result; a third into the address of a value, writing numbers written in the operand to the scratchpad so that they have one. The first two were rewritten earlier in this chapter (`script_operand`, `script_operand_address`).

The handlers, by what they do:

- **Arithmetic and comparisons** on two operands, the result pushed on the stack: add, subtract, multiply, divide, remainder, and, or, exclusive or, "all these bits set", equal, less, less or equal, greater, greater or equal, "the second if the first is not 0", a shift that goes left or right by the sign of its count, the difference of two angles (12 bits to the turn, so it wraps), and a random number between the two, from the game's own generator (two words of state, a few shifts and additions, then the remainder of a division).
- **Moves**: an operand (or its negation, its absolute value, "is it 0", its address) written where the other says; a value read from or written to a table the game keeps; a half-word of a linked object read or written; the sine or cosine of an angle (from a table of a quarter turn, another than the one of `sine_cosine`).
- **Bringing a value towards another** by a step (256, or a step and a target taken from the stack), never past it; the same for an angle, the step scaled by a factor the game keeps; and a value that bounces between 0 and a limit, turned back at the ends.
- **Jumps**: always, or if a field of the object (or the top of the stack, taken off) is 0, or is not 0; each also drops a number of words from the stack.
- **Calls inside the script**: the flags, the place to come back to and the old frame (as distances from the start of the object's stack) are pushed, the new frame starts there, and the place moves to another part of this object's code, of its kind's, or to an address held in an operand. The end of a script undoes that: back into the frame below, its place, its stack and its flags. With no frame below, the run is over: the interpreter writes the object's place, stack and frame back into it, puts its saved registers back and returns, with an answer that says why it stopped.
- **Calls out of the script**, about a third of the handlers: to some twenty of the game's functions, through two small doors that first write the stack and the frame into the object and read them back after, since the function may change them; to the 3D coprocessor, for one instruction that puts a flat picture in the drawing lists; and to *machine code written inside the script itself*: the instruction is a jump to the very next word, which is MIPS code, and that code comes back by setting the script's place to after itself (or to 0, which ends the script). That is the code of the level files that chapter 4's translator had to find (`recomp_levels.py`).

Ten seconds of level 1 (frames 4,800 to 5,400 of the recorded session) run about 126,000 script instructions, some 210 a picture. The most frequent: moving a value (14%), machine code inside the script (12%), adding (10%), ending a script or a call (8%), jumping if 0 (5%), "and" (4%), a call to one of the game's functions (3%). The interpreter's own code is 2.6% of the instructions really run there (not counting the functions it calls).

#### Rewritten without calling the game

A function rewritten by hand may not call the game's code: it takes no time and is never interrupted, which cannot hold for code that runs translated. A third of the handlers do call it, and about one instruction in five that runs is one of those; a run of a script that meets none is the exception. Doing the whole run or nothing, as the functions before, would mean doing almost nothing.

The way out is that the interpreter's loop already ends by jumping through a register (`a3`, the handler's address). So ours (`runtime/n_script.c`) runs every instruction it knows itself, one after the other, and at the first one it does not know it does exactly what the loop would: the word in `a1`, the place moved on and written into the object, the table's address in `a0`, the handler's in `a3`, and it answers "done" with `a3` as the register to go on through. The translated code then jumps into the original handler, as the loop would have.

The handler calls the game's function, and the function comes back to the handler, just after the call. Those places start a block of translated code, so ours comes in there too: nine ways in, listed in `runtime/natives.txt`, each with `a3` as its register to leave through: the interpreter's start, and the eight places where calls out of the script come back. From each, ours does the rest of that handler (reading back the place, stack and frame the function may have changed; pushing its answer; or, after a function that may have changed the object's code, its tables of constants), and goes on with the instructions that follow. A function that answers "stop" (some do) is left to the original: ours answers "not mine" without touching anything.

The end of a run is the same trick with another address: when the script is over, ours points `a3` at the interpreter's own way out (`80038EAC`), which writes the object's state back and returns. `a3` is then the one register ours leaves otherwise than the original would; the code that called the interpreter is compiled C and never reads it.

After 1,000 instructions without a pause ours stops to ask the clock, as a block of translated code does: a script that waits in a loop for something an interrupt changes would otherwise never see it, since no interrupt happens inside a native. (At first it handed the next instruction to the original; see "Batch 26" below.)

Ours leaves every register as the original does, not only those a compiled function hands back: the code that runs after it is a hand-written handler, which may read anything. So ours sets `v0`, `v1`, `a0`, `a2`, `at`, `ra`, `hi` and `lo` as each handler leaves them, down to the return address of the last helper it called; the helpers rewritten before do the same for theirs.

The interpreter's code is summed (the 1,215 words from its helpers to its last handler) the first time ours is asked; another disc, or anything else at those addresses, and ours stays out.

#### Checking something that does not return

`R64_NATIVE=check` runs the original after ours from the same state and compares, but it waits for the original to return, and from the middle of the interpreter's loop it never does: it goes on to the next handler. So ours checks itself. In check mode it runs, keeps what it left, puts everything back, and then runs the original in the interpreter one block at a time, with no time passing and no interrupt, counting the handlers it jumps to, until it has reached the same handler (or the way out) after the same number of instructions. Then the two are compared: every register, `hi` and `lo`, the scratchpad, and all of the game's memory (one copy before; the words ours writes are listed as it writes them; what the original changed must be among them, with the same values). Then everything is put back again and ours answers "not mine", so that the translated code does it for real: in check mode the game runs exactly the original.

The first version of the check copied the 2 MB of memory four times per call; with forty-two level files in parallel that was slower than the memory could feed, and it was replaced by the one above (one copy, one comparison).

Results: over the whole recorded session `level1b.rec`, 895,712 runs compared, 0 different (ours did 2.47 million script instructions, 0.70 million went to the original); over the 42 USA level files (12,000 frames each of the seeded random pad), 26.05 million compared, 0 different (62.5 million done by ours, 22.2 million handed over). `make check` over `level1b.rec` gives the usual state (the native is off by default on the PC).

On the console, from snapshots, the same ROM with and without it (seconds per 60 frames): level 1 (frames 4,920-5,400) 2.251 to 2.181, 3.1% faster; the hub (3,240-3,420) 2.001 to 1.894, 5.3%. Memory left: 40 KB in both.

What stays: the object's turn (`8001D67C`) calls the interpreter twice and five of the game's functions, and movement and collisions (`8001E78C`) some twenty; a native may not call them. The same trick (answer "done" with a register that holds the callee's address, `ra` set to the place after the call, and another native waiting there) would work, but the time of both is in what they call, not in their own instructions.

Broken on purpose to see it bite: an addition one too high when one operand is 256 (142 differences in ten seconds of level 1, the first one in register `v1`); a register no later instruction reads, `a2` at the end of a call inside the script (2 differences: only when it is the last thing done before handing over).

#### On the N64

The first ROM stopped at once with a read from an address the console's memory does not have. Scripts point at objects through links, and a link that is not there gives an address of 0 or a little above: the original reads and writes there too (the PSX's memory repeats itself at address 0), and translated code is stopped by the processor and does it the long way (chapter 6). A function rewritten by hand reaches memory in one instruction with no way back (`HAND`), so ours looks at every address it did not make itself: main memory and the scratchpad go straight, anything else through the slow calls. In the first 6,000 frames of the recorded session that happens 52 times.

#### Cheaper dispatch on the N64

On 22-12-2026 a profile of level 1 (`level1s.rec` after the sound work) showed `runtime/n_script.c` taking 5.33% of the main processor (`run` 4.47%, `finish` 0.27%, `script_operand` 0.27%, `script_operand_address` 0.17%, `place` 0.10%, `towards_start` 0.02%, `script_run` 0.02%). Over half of `run`'s samples were not script instructions at all, but four overheads around them:

- Checking the full main-memory-and-scratchpad test (`PLAIN`) on every instruction fetch, handler-table read, and write to `s0 + 0xC0`.
- Entering through `switch (at)` across the nine entry points and saving ten registers one `PLAIN`-checked store at a time.
- Searching the 49 handler addresses in a binary search (`switch (h)`) on every instruction.
- Writing `r[A1]`, `r[S5]`, `r[A0]`, and `r[A3]` before every instruction even though only handovers and a handful of handlers read them.

In `runtime/n_script.c`, `loop()` now dispatches through a dense jump table on the opcode byte (`0x00..0x51`, `.rodata.loop.isra.0` = 316 bytes) whenever the active table matches `op_off[]` (checked whenever the table pointer changes: the game switches between its RAM copy at `8005D120` and a scratchpad copy at `1F800060`), keeps `s0` and `s5` in local variables, checks `RAM_OK(s0 + 0xC0)` once on entry so the per-instruction update is a single store, reads the table pointer directly from `1F80005C` when `fp == 1F800000`, uses `get_ram`/`put_ram` for `s5` and the stack, defers `h` and `r[A1..A3]` until handover (keeping `r[A1] = w` before `finish()` so leaving matches `80038EAC`), and on `R64_SMALL` enters directly from each of the nine entry points instead of through `switch (at)`. Keeping the full 16-register script state in locals and inlining the operand helpers was tried first and made the loop grow to 13.5 KB (spilling to a 248-byte stack frame): 22–35 ms slower on the console. The leaner version shrank `loop.isra.0` to 8,816 bytes.

Level 1 from the snapshot (`level1s.rec`, frames 14,940 to 15,300), four placements of the translated code:

| Placement | Before | After | Change |
|---|---:|---:|---:|
| `+0x0000` | 1,332.0 ms | 1,318.1 ms | -13.9 ms (-1.04%) |
| `+0x0C00` | 1,309.0 ms | 1,298.4 ms | -10.6 ms (-0.81%) |
| `+0x1800` | 1,288.7 ms | 1,276.6 ms | -12.1 ms (-0.94%) |
| `+0x2800` | 1,337.9 ms | 1,325.9 ms | -12.0 ms (-0.90%) |
| **Mean of four** | **1,316.9 ms** | **1,304.8 ms** | **-12.1 ms (-0.92%)** |

Memory left stays 384 KB in level 1, all 36 picture sums across the four placements match the baseline, and the profile (`+0x0000`, 4,067 samples) matches the measured gain almost exactly: `n_script.c` fell from 5.33% to 4.40% (`loop.isra.0` 2.19%, `script_run` 0.98%, `ready` 0.32%, `finish` 0.30%, `script_operand` 0.30%). Compiling `rt_n_script.o` with `-Os` was also tried (4,784 bytes for `loop.isra.0`, 1,330.3 ms vs 1,322.4 ms at `-O2` on `+0x0000` with the previous revision) and not used. Notice how `R64_NATIVE=check` caught one missing `r[A1] = w` before `finish()` when leaving a script via `op 0x31` (13,171 differences before the fix, 0 after).

### Emitting a shaded triangle (`8003CB24` and `80040B10`)

A second profile on the console, inside the scripted recording of level 1 (`build/level1s.rec`, frame 15,000, 6,473 samples; the second processor running in 25.3% of them, the drawing chip in 75.7%, and the main processor waiting for the queue in 2.2%), gave this order for the translated code (24.6% in all):

| Translated function | Share | What it turned out to be |
|---|---|---|
| `f_8003D2C0` | 4.2% (270) | Setup stub merged with a third object-drawing loop (`8003EC88`) |
| `f_8001D67C` | 2.2% (144) | The object's turn (calls the script interpreter and several functions) |
| `f_8001E78C` | 1.3% (87) | Movement and collisions (calls some twenty functions) |
| `f_8003CB24` | 0.9% (59) | Emitting one shaded triangle, fogged or plain (includes `80040B10`) |
| `f_8003D0FC` | 0.8% (52) | Left for another branch |
| `f_8003D470` | 0.8% (50) | Building a rotation and scale matrix (calls `sine_cosine` and the matrix routines) |

The first candidate, `8003D2C0`, cannot be rewritten under this chapter's rules. No pointer, jump or immediate in the executable names `8003D2C0` directly: the analysis started a function there after the return of the routine before it, and the generated C merged it with several water-clipping setup stubs and a whole drawing loop. The stub at `8003D2C0` itself calls several other routines, including an indirect call through a register (`t8`), and branches into the middle of another routine before entering the water-reflection loop (`8003FC88`). More importantly, almost none of its 4.2% in the profile is spent at `8003D2C0`: 64 of the 270 samples land in the projection helper it calls (`gte_project`), and most of the rest land in the loop at `8003EC88`, a third variant of the object-drawing loop that mirrors vertically and is not yet intercepted by `runtime/objects.c` (which handles only `8003FC88` and `8003DC88`).

The next candidate that calls nothing is `8003CB24` (0.9% of the profile, 59 samples). It is a leaf routine from the hand-written drawing code, reached through a table of emitters and returning through `ra`:

- **`emit_fog_triangle` (`8003CB24`)** picks an ordering-table slot from the depth and bias stored in the scratchpad work area (clamped to the table's 2,048 entries), puts the three corner colours into the 3D coprocessor's colour queue, and reads the fog factor. When the fog factor is non-zero it runs the coprocessor's depth-cueing command, emits a semi-transparent overlay triangle before the shaded triangle (with the textured variant's blending bits set to the additive mode), links the pair into the ordering table and advances the command cursor. When the fog factor is zero it falls through to the plain tail below.
- **`emit_triangle` (`80040B10`)** is that plain tail, which is also entered directly by another emitter (`80040A9C`) and accounted for 40 of `f_8003CB24`'s 59 samples. Depending on whether a texture record is present, it writes either a flat-colour-command or a textured Gouraud-shaded triangle packet (keeping the two texture-page flag bits to choose between the two textured opcodes), links it into the ordering table and advances the cursor.

Both live in `runtime/n_emit_triangle.c`, leave the exact same registers (`v0`, `a0`, `a1`, `a3`, `s7`, `t8`, `t9`) and 3D coprocessor state as the original, and kept their translated bodies on the N64 for as long as other emitters, which jump into the shared tail at `80040B98`, were there too.

Checked with `R64_NATIVE=check`:

- Over `build/level1s.rec`: `80040B10` ran 4,963,062 times, 0 left to the original, 0 different (`8003CB24` was not called there; all other natives also had 0 differences). `make check` with the rewritten functions off ends in `8B5E649D93B2ECAC` in both engines.
- Over all 42 USA level files played by the automatic player (12,000 frames each, seed 1, checking only `8003CB24` and `80040B10` to avoid repeating the slow script-interpreter self-check): `80040B10` ran 100,041,630 times (0 left, 0 different) and `8003CB24` ran 16,971 times in levels `04` and `27` (0 left, 0 different).
- Broken on purpose on level `04` (the textured semi-transparency opcode in `emit_triangle` changed to the opaque one, and the fog-overlay opcode in `emit_fog_triangle` changed by one bit): 905,402 differences in 3,108,649 calls of `80040B10`, and 12,907 differences in all 12,907 calls of `8003CB24`.
- `make test` passes.

A separate quirk turned up while checking from the console snapshot with `R64_HW=direct`: `native_call` clears the interrupt-enable bit while the original runs, but `kernel_vblank` calls the direct controller routine regardless, so a button change during that call was blamed on the native (3 spurious differences in the pad buffer). Without `R64_HW=direct` (as in the checks above) there are none. Fixed since: `pad_lib_vblank` defers its write while `mem_dirty_on` is set and `native_call` flushes it once the comparison is done.

On the console (ares, built from `frame14820-n64.snap` and `build/level1s.rec`, identical options before and after, `n64layout.py` clean in both), milliseconds per 60 frames:

| Frame | Before | After | Difference |
|---|---|---|---|
| 14,880 (caches filling) | 1,966 | 1,966 | 0 |
| 14,940 | 2,616 | 2,595 | -21 |
| 15,000 | 3,095 | 3,057 | -38 |
| 15,060 | 2,450 | 2,430 | -20 |
| 15,120 | 2,238 | 2,223 | -15 |
| 15,180 | 2,955 | 2,924 | -31 |
| 15,240 | 2,150 | 2,134 | -16 |
| 15,300 | 1,563 | 1,556 | -7 |
| **Mean (14,940–15,300)** | **2,438.1** | **2,417.0** | **-21.1 (-0.87%)** |
| **Mean (14,940–15,240)** | **2,584.0** | **2,560.5** | **-23.5 (-0.91%)** |

Every window from 14,940 to 15,480 was faster (by 5 to 38 ms; frames 15,360–15,480 dropped from 1,374, 1,537 and 2,515 to 1,368, 1,532 and 2,493), matching the 0.9% share of the profile closely. All eleven picture sums printed before frame 15,480 matched bit for bit, with 0 long-way memory accesses. The program grew by 1,160 bytes (`text` +1,152, `data` +8; `emit_triangle` is 356 bytes, `emit_fog_triangle` 696), and free memory stayed at 616 KB. Not tested: Europe and Japan discs, Project64, real hardware, or a profile taken after the change.

### Functions that call the game

Up to here a function written by hand had to do everything itself. That left out the two busiest pieces of the game's logic, the object's turn and its movement, because they call the script interpreter, the collisions and some twenty others. The script interpreter had already shown a way out (answer with the address to go on at, and come in again at the place where the call returns), but written each time by hand, with a native for every way in, and going out through a jump that undid all the C calls under way.

Now there is a way of writing such a function as one ordinary piece of C (`runtime/parts.h`, "in parts"). It looks like this, for a function that calls another with two arguments:

```c
uint32_t some_function(uint32_t pc)   /* 0 at the start, or a place where a call came back */
{
    switch (pc) {
    case 0:
        frame_in(...);                /* the stack frame, as the original has it */
        ...
        CALL(80012345, 2, 80054321);  /* the function, how many arguments, where it returns to */
        ...
        return frame_out(...);
    default:
        return leave_it(pc);
    }
}
```

`CALL` sets the return address and calls the translated function straight. Nearly always that one comes straight back and the C goes on at the next line. When it does not, because the video frame ended in the middle and the whole pile of C calls is undone (chapter 6), the address the game was at is passed up as in any translated function, and later the game comes in again at the place the call returns to: `CALL` leaves a `case` there. So nothing may be kept in a C variable across a `CALL`. What has to last lives where the original keeps it, in the game's saved registers and in its stack frame, and is read again.

In `runtime/natives.txt` such a function is marked `parts`, with the places it comes in again. On the N64 its translated body is left out. If the game ever comes in anywhere else (a snapshot made by the original in the middle of the function), that is `leave_it`: the interpreter does it, one block at a time, until it returns or gets to one of the places that are ours.

**Checking them.** With `R64_NATIVE=check` every stretch is compared on its own (`native_part` in `natives.c`). At the start, and at every place where a call comes back, ours runs as far as its next call, which is not made; everything is put back; the original runs in the interpreter, with no time passing, until it is about to make the same call with the same stack and arguments; and the saved registers, the memory, the scratchpad and the coprocessor's matrices are compared. Then everything is put back again and the translated original does it for real. The game that runs is exactly the original's, and each stretch of ours starts from what the original left.

**What is no longer copied.** The rule used to be to leave what the original leaves in `v1`, `hi` and `lo` too. In compiled C that is chance: the last thing the compiler happened to put there, which no caller can read, since the caller is compiled too. The same for the vectors and answers of the 3D coprocessor, which everybody fills before using. A function now says which of these it does not copy (`SPARE`), and only those are left out of the comparison. The functions called from hand-written code still copy everything.

#### What was written this way (22-12-2026)

The objects, once a picture for each:

- **Their turn** (`n_object_turn.c`): eight lists of objects, and objects that hang from other objects. Whether each lives now, by its kind and by what the game has switched on; its script, the part for every picture and the main one if what it waits for has passed; then its movement, and into the drawing lists.
- **Their movement** (`n_movement.c`): the hero walks where the pad says, with six numbers for each thing he can be doing or wearing; everybody turns towards his heading, slower at the end if asked to, moves, collides, follows his path, falls, lands, and carries what stands on him. What an object does of all this is a bit each in one word. The original has a line that makes the hero slower in the air which can never be reached; ours leaves it out.
- **Following a path** (`n_follow_path.c`), **the boxes things are touched by** (`n_touch_box.c`) and the small sums and matrices they need (`n_math.c`, `n_matrix.c`).
- **Their matrix** (`n_object_box.c`, `n_turn_matrix.c`): the original has the 3D coprocessor multiply three or four whole matrices for each object, one for each turn about an axis and one for the scales. A turn about an axis only mixes two columns, so ours does that: the same numbers with a third of the work.

The drawing list (`n_draw_list.c`). Every object that is drawn went through some ten small hand-written pieces that jump to one another through pointers kept in its record. Nearly all take one of three ways (a model of one frame, of two frames, a flat picture), done here from end to end; the loop that draws a model's triangles was ours already and is now called straight. The original copies the model's colours to the scratchpad first; ours reads them where they are, and copies them only if the original has to draw.

And the rest by their share of the profile: the functions the scripts call most (`n_script_steps.c`), the sounds of the level and what the music library tells the sound chip (`n_sound_voices.c`), the boxes a level is made of for the collisions, a tree of boxes cut in halves that the original walks with its way back kept in registers and jumps through tables and ours by calling itself (`n_tree_search.c`), and the changes between the lists of what can be seen from one place and from the next (`n_list_changes.c`).

#### Small is fast

ares can be made to write down what every instruction of the console costs. Of the 1,268 ms that 60 frames of level 1 took, the translated functions were 340, and of those only 54 were instructions being run. 210 were waits for the instructions themselves to come from memory: an object's turn walks through more code than the 16 KB the cache holds, so every object finds the cache full of the last one's leftovers. What these functions cost is their size, not their work. Three things follow:

- They are compiled for size (`-Os`, by now all but the ones named in `FAST`, in `n64/Makefile`), and that is also the fastest: 1,192 ms against 1,197 for the turn and the movement.
- The number that moves a game address to where the memory is (`GUEST_HOME`) is taken from the register where translated code keeps it anyway, not written in the instructions. A record's fields are then reached in one instruction each from one place: 1,217 to 1,197 ms with that and the stack frames written in line.
- Several functions that run one after another belong in one: that saves the frames, the way in and out, and the address of the object over and over.

Per 60 frames, in milliseconds, the translated functions replaced and what replaced them (exact count of one ROM, frames 14,880 to 15,300 of `level1s.rec`, with the processor's instructions followed one by one, which comes out 2% above the usual times):

| | Before | After |
|---|---|---|
| The objects' turn | 50 | 25 |
| Movement, turning, places | 35 | 19 |
| The objects' matrix | 59 | 29 |
| Paths, boxes to touch, small sums | 11 | 8 |
| The drawing list, without the triangles | 54 | 33 |
| Functions called from scripts | 12 | 10 |
| The level's sounds | 14 | 6 |
| The music and the sound chip | 18 | 10 |
| The tree of boxes, the piece a point is in, the lists of what is seen | 12 | 8 |
| Written before (`queue_for_drawing`, `object_frame`...), now with parts.h's memory | 37 | 33 |
| Going from one function to another (interpreter's entry, block starts) | 87 | 58 |
| **All translated functions** | **340** | **116** |

`level1s.rec` from frame 14,820, mean of the seven lines 14,940 to 15,300, with the translated code pushed by four amounts (chapter 6, "How much a measurement is worth"):

| Pushed by | 0 | 0xC00 | 0x1800 | 0x2800 | mean |
|---|---|---|---|---|---|
| Before | 1,239 | 1,243 | 1,235 | 1,255 | 1,243 |
| Turn, movement, matrix, drawing list | 1,113 | 1,145 | 1,120 | 1,125 | 1,126 |
| And the scripts' functions | 1,120 | 1,090 | 1,089 | 1,081 | 1,095 |
| And the sounds | 1,078 | 1,082 | 1,098 | 1,082 | 1,085 |
| And the tree and the lists: as it is now | 1,062 | 1,071 | 1,076 | 1,059 | 1,067 |

14.2% less, the same pictures, and 448 KB of memory left where there were 384. The last two of the seven lines (984 and 990 ms) cannot get any shorter: that is the speed of the real console. The other five went from 1,299 to about 1,102.

It is not only level 1. Six other levels played by the automatic player, 60 frames, mean of six lines each: file `03` 1,525 to 1,351, `0A` 1,442 to 1,303, `11` 1,192 to 1,061, `1C` 2,225 to 2,043, `20` 1,205 to 1,061; `16` was at full speed already.

#### What the check could not see

The first version of `drawn_list` drew garbage on the PC with `R64_NATIVE=1`, and every check was green. The routines that prepare a model copy its colours to the scratchpad, where the loop that draws its triangles takes some of them from. An object handed over to the second processor does not need the copy, so ours left it out, and made it when `native_objects` answered that it had not drawn the object. But that routine has two ways of drawing: when it cannot hand an object over it writes the commands itself, with whatever colours were in the scratchpad, and the top byte of the first colour is where the command's number goes. `R64_NATIVE=check` stops ours at the call and lets the original go on, copy included; the pictures of `R64_NATIVE=objects` hand nearly everything over. Now ours says how many colours are still to be copied (`object_colours`) and the loop copies them if it needs them.

So there is a check of the whole road: `python -I tools/samepicture.py <trace> <exe> <image> <load function> way=1 against=0` enters every level file with the game's own routines, takes a snapshot, and from there draws the next pictures with the game's routines and with ours, which must come out the same. They have to start from the same moment because ours take no time, and after a few thousand frames the two games are a step apart. The graphics chip also counts the commands it does not know, and that tool fails if there is one. With the mistake put back: 85% of the pixels in file `0B`, unknown commands in `13`. Without it, 41 of the 42 files give exactly the same pictures; in `1B` the game's own was late with one, and fruit that turns by a finer clock than the pictures leaves 1.5%.

#### What was not worth it

- **The plan of the walls round the hero** (`n_walls.c`): right, but the four placements gave 1,070 with it and 1,064 without. It stays `pc` (which now also works with `parts`: the N64 keeps the translated function).
- The functions written before that only read properties (`read_property` and its two doors) and `scale_to_fit`, built like the new ones: 0.9 ms, nothing that can be told from chance. Left as they were.
- What is left is very flat: 116 ms in some 198 functions of 0.1 ms or more. The most are the script's handlers that call the game (21), the hero's collisions with the level (some 35 functions that run once a picture each, 33 ms between them), code from level files (18) and the library (22).

#### How they were checked

- `R64_NATIVE=check` over the whole of `level1s.rec` and over the 42 level files with the automatic player (12,000 frames each): 0 different, and no address that would stop the console (on the PC the functions built with `parts.h` count those too). On the level files the script interpreter's own comparison was left out, because it is slow and that function has not changed.
- The first round over the level files, with level 1 already clean, found four mistakes that level 1 never shows: which box an object without a model is touched by; a sound sliding with no object behind it; objects with two of their three scales at 0, whose matrix the original leaves unscaled (a test of its own that is true too often); and one of the check itself: a word that happens to look like its fake return address. It also showed that the sound chip went on while the original was run to be compared, so now the clock is held (`clock_held`).
- Each broken on purpose: differences in all of them except in one part of `follow_path`, what is written down for an object that moves by itself with the path beside it (0x8000 of what it does). None of the 27 level files tried got there: that part has only been read against the original, and never seen running.
- With the native functions off both engines still end in `8B5E649D93B2ECAC` over `level1s.rec`, and with `FEW=1` in `C4E25436DB54F812`; the fast sweep of the 42 level files: 0 of 42 different, and all the states different from one another. `make test` passes. The first two games build, for the PC with their usual states over 3,000 frames (`D9627E25989E948C`, `810A872510FA068C`) and as ROMs that start; none of these functions is in them.

Not checked: Europe and Japan (the functions stay out where the words do not match), a real console, Project64, and nobody has listened to the sounds.

### Functions with a jump table, and functions that begin in the one before (24-12-2026)

The analysis makes each case of a jump table a function of its own, and a function that begins with one or two instructions hoisted out of the next (a load that the next one needs) is two functions, the first falling into the second. In both, the places where a call of the game returns are blocks of *another* function than the one `natives.txt` names, and the translator used to drop the line without a message. Two changes, none of which touches how functions are found (the translated code is the same, byte for byte, without the new lines):

- A `parts` line may now list places in other functions. The translator finds the function that owns each one (it must be the start of a block there) and makes that block ask ours, exactly as it does for the places in the function itself. The sum of such a line is of the function and of the owners of those places, so that another disc, where the same addresses hold something else, does not hook it. `falls` after the name says the function falls into the next and the sum is of the whole run (the two instructions in front and the function they fall into).
- A line whose sum is right and which is still not hooked (a place that is not the start of a block, or the function left to the interpreter) now stops the translation with a message. Lines for other discs, where the sum is another or there is no function at that address, say what they said before.

Six functions were written this way: the sound command with its fifteen properties (`80033C54`, `n_sound_commands.c`), the music tracks' command (`800352FC`) and the one that puts the two tracks into a mix (`80034C1C`, which begins in the instruction before it), a setting the level's script asks for (`800281F8`, `n_setting_applied.c`), what a point stands on (`80029C1C`, with its hoisted load, in `n_object_helpers.c`) and the freeing of a module's two buffers (`8002A9DC`, in `n_game_setup.c`). Each was checked call by call against the original on the recorded session of level 1 (every one is called there, none left to the original, 0 different) and on the two snapshots. In the sound command a division by the number of pictures a change takes is done as the processor does it except for a divisor of 0, where the original stops the program and ours does not; the game never has one.

When such a function is `parts`, its cases were still carried by the console as translated code that nothing reached any more: some 2,300 instructions in all. The word `drops` at the end of its line names them. On the N64 each becomes a few instructions: if a call of ours comes back into it, back to ours; anything else, the interpreter. The sum of the line then covers those pieces too.

## How it is checked, and the traps

The comparison itself is described above ("One way in for all of them", and for functions that call the game, "Functions that call the game"). In short, from the quickest to the one that sees most:

| Check | What it compares | What it misses |
|---|---|---|
| `R64_NATIVE=check` over a recording | every call of every function, ours against the original from the same state | branches that the recording never takes |
| the same over the 42 level files with the automatic player, or from snapshots of other levels | the same, in many more situations | what random buttons do not reach |
| `tools/fuzz_natives.py` | each function from registers and memory full of plausible nonsense | long functions give up at their first question; differences must be read one by one |
| `tools/callargs.py` | the arguments our calls declare against those the called function reads | everything else |
| `tools/comesback.py` | the places where our calls come back against the lists of places where ours can be entered | everything else |
| `tools/samepicture.py` | the pictures, with ours and without | what is not drawn |
| breaking ours on purpose | whether the check bites at all | |
| the console | what only happens there | |

### The traps

Each of these was fallen into at least once; the section named tells the story.

- **Time that no longer goes by.** Code by hand takes less of the console's clock than the original took, on the N64 nearly none. Whatever the original left to time (start something and look at it a moment later) has to be looked for by hand: it cost nearly all the sound effects ([chapter 6](06-n64-first-steps.md#sounds-that-died-at-birth)).
- **A branch's delay slot that sets a register** is easy to lose, also on the way out of a loop ("Functions that jump through tables, and the nodes"; "Floors, lines of a plan, voices and distances").
- **Division by a constant** is a multiplication and a shift in the original, and undoing it by hand can give a neighbour of the right number (next section).
- **An argument not declared in a `CALL`** is missing for the check too (next section).
- **`CALL` is only for functions of the program**; code that a file of the disc brings to memory needs `CALL_AT` (next section).
- **A hardware register read with the plain accessors** works on the PC and stops the N64: use `chip_r16`, `chip_w16` or the `_slow` ways ("Batch 13: the music player").
- **An address that is 0 or nearly** is harmless on the PSX and stops the N64 ("The objects' scripts", "On the N64").
- **Data that travels outside the arguments**, as colours left in the scratchpad for the next routine, is right for the check and wrong on the screen ("What the check could not see").
- **Signed or unsigned**: a comparison read the wrong way only shows with values that play does not give ("Batch 14").
- **What the check itself does wrong** looks like a mistake of ours, or hides one: interrupt lines not put back ("Batch 15"), returns that nobody asked about ("The code of the level files").

### Right in every game played, and wrong (24-12-2026)

`R64_NATIVE=check` only compares the branches that a recorded game goes through. Some of the new functions had never run at all, so `tools/fuzz_natives.py` calls every function rewritten by hand from registers and memory full of plausible nonsense, and compares it with the original. Over all of them, 206 with 16 situations each, it takes some six minutes and found two mistakes in functions that had passed every other check:

- **A divisor.** Compilers divide by a constant by multiplying by another one and shifting. Undoing that by hand, `buffers_lay_out` got 65,028 where the original divides by 65,424 (0xFF90). In the game played both give the same number of buffers. To undo it well: 2 to the power of 32 plus the shift, divided by the multiplier.
- **A filler.** `entry_id_from_name` packs five letters into a number and fills up names that are shorter. Ours put one filler less. All the names the game looks up while playing have five letters.

Most of what else it reports is not a mistake: nonsense makes a function write over the program, or walk memory for ever, and the script interpreter cannot start from it. It has to be read, function by function; what tells is a short one that differs in a plain value, always in the same way.

A third mistake that day could only be seen on the console. `systems_stop`, which runs when a level is left, calls code that is not in the program: a file of the disc brings it to memory above. On the PC a call goes by address and finds it; on the N64 `CALL` is a plain C call to the translated function, declared weak because the other games lack some, and a weak function that does not exist is address 0: no word from the linker, and the console stopped at the first portal taken. Such calls are for `CALL_AT`, and now `CALL` does not compile with an address outside the program.

A fourth one stopped the console in one level: `object_placing` calls a function that takes three arguments, and declared two. `R64_NATIVE=check` stops ours at each call and compares the arguments that the `CALL` declares, so the one that was missing was missing for the check too, and what the called function got was whatever was in the register. `tools/callargs.py` walks the original of every function called, notes which of `a0` to `a3` it may read before writing them, and lists the calls that declare fewer: 8 of 629. Five are the original's own doing (nobody puts anything there, and what is read goes nowhere), one was only badly declared, and two were wrong; the second passed 0x13B where the original passes a word of its own, and only one bit of it is looked at, the same in both. `verify.sh` runs it now.

## Reference: the game's logic

From here on, the lists: what was written in each batch of work, in which file, what was found on the way and what was left out **at that moment**. Much of what one batch left was done by a later one; what is left today is at the end of the chapter. The names are guesses from what each function reads and writes. Within each area the batches are in the order they were done.

### Wall plans, camera placement, events and pitch (24-12-2026)

A pass over the remaining busiest translated functions in level 1, level file `10` and level file `03` rewrote seven functions (eight entries in `runtime/natives.txt`, four new files in `runtime/`):

- **Wall collision plan (`runtime/n_plan.c`, level `10`)**:
  - `plan_stamp` (`8003BBF0`, and its middle entry `plan_stamp_regs` at `8003BBFC` used by `8003B874`): stamps the 32x32 hero-thickness disc from the scratchpad (`0x1F800380`) into the 32x32 occupancy plan (`0x1F800100`), skipping positions already marked in the 64x32 bitmap (`0x1F800180`).
  - `plan_stamp_checked` (`8002D944`, `whole`): bounds-checks `|x| < 32` and `|y| < 32`, then stamps in line.
  - `grid_walls_on_plan` (`8002F678`, `parts 8002F710`): builds the level's wall-grid entry name and packs its 5-character 6-bit identifier in C, calls `find_entry` (`800142B4`) for the grid table, walks the three rows spanning the position, and stamps both slanted corridor edges directly without calling `8002D944` or `8003BBF0`.
- **Camera placement and lighting (`runtime/n_camera_place.c`, level `03`)**:
  - `camera_place_tail` (`80042058`, `whole` since the N64 goes without `8003CFFC`, which enters at `80042060`): applies the optional frame offset (or midpoint blend between two frames), stores world Y at scratchpad `+0xFC`, subtracts the camera origin, multiplies by the 3x3 matrix at `a0`, and writes the result to the coprocessor translation registers (`37..39`). Leaves `s0..s2` exactly as the original hand-written routine does on the offset path.
  - `place_lit_object` (`8003CE70`, `whole`): builds the light rotation from the object's angles, transforms the two light vectors on the stack into the coprocessor light matrix (`40, 41, 43, 44`), loads the object matrix, multiplies by the camera matrix, and calls `camera_place_tail` in line using the existing native matrix helpers.
- **Script event dispatch (`runtime/n_script_event.c`, level `03`)**:
  - `script_event` (`8001DB38`, `parts 8001DC08 8001DCE4 8001DDB0`): checks that the target object exists and supports the event index, optionally runs its pre-event hook through `script_run` (`80038E28`), looks up the event entry in the object type's table, and either invokes a script handler (bit 15 set, calling `push_frame` in line) or requests a state change through `8001D2D4` if allowed by the object's mask.
- **Sound library pitch conversion (`runtime/n_spu_pitch.c`, bonus from level `10`)**:
  - `spu_pitch` (`80052718`, `whole`): converts a 16-bit hardware sample rate relative to a base note and fine offset back into `(note << 8) | fine` by stepping through 48 octave subdivisions and 32 linear substeps, skipping the inner 32-step loop whenever the target lies above the subdivision ceiling.

**Skipped from the list:**

- `80038DD8` is the script interpreter's door that saves `s6`/`s7`, jumps through an arbitrary function pointer in `a3`, and returns to `80038DE8` (already `script_back_call` in `runtime/n_script.c`). Rewriting it without changing `n_script.c` cannot avoid the handover cost.
- `80039828` and `80038EE8` are the entry points of the two large blocks containing the remaining script handlers delegated by `n_script.c` (plus their return labels `80039338`, `80039388`, `800398F0`, `80039BD0`, `80039C28`).
- `8003F5D8` was left out because another branch is working on object drawing. `8001166C` did not appear in the top 60 of any of the three profiles, and `80035D08` is a 928-instruction command dispatcher with over 30 callees.

**Checked with `R64_NATIVE=check`** (snapshots run with `R64_HW=direct R64_CD=direct` and `build/bench/auto.rec`):

- `10-6000.snap`: `8003BBF0` 3,370 calls, `8002F678` 269 calls (`8002F710`: 269), `8002D944` 122,638 calls, `80042058` 10,517 calls, `8001DB38` 92 calls (`8001DC08`: 41, `8001DCE4`: 12, `8001DDB0`: 3), `80052718` 42 calls — all `0 left, 0 different`.
- `03-9000.snap`: `80042058` 4,245 calls, `8003CE70` 2,235 calls, `8001DB38` 1,053 calls (`8001DC08`: 972, `8001DCE4`: 1, `8001DDB0`: 36) — all `0 left, 0 different`.
- `build/level1s.rec` (17,000 frames): `80042058` 82,942 calls, `8002D944` 2,726 calls, `8001DB38` 1,376 calls (`8001DC08`: 978, `8001DCE4`: 14, `8001DDB0`: 128), `80052718` 3 calls — all `0 left, 0 different` (script interpreter self-check: 306,959 compared, 0 different).
- Sabotage check: skipping the stamp in `plan_stamp` when `x == 1` reported 50 differences in the scratchpad on `10-6000.snap`.
- `8003BBFC` is called only by `8003B874` (which is marked `pc` on the PC build and therefore runs `n_walls.c` instead of calling `8003BBFC`). It shares `stamp_disc` with `8003BBF0`.

**Console timings and profiles** (`PROF=1 sh tools/bench.sh play 10 03:9000`, milliseconds per 60 frames):

| Moment | Baseline mean | After `n_plan.c` | After all seven | Profile `everything` | Profile `running` | Memory left |
|---|---:|---:|---:|---:|---:|---:|
| `play-14820` | 992 | 998 | 995 | 961.9 -> 945.7 | 387.7 -> 366.5 | 925 -> 861 KB |
| `10-6000` | 1,099 | 1,080 | 1,091 | 1,055.5 -> 1,042.4 | 413.7 -> 394.2 | 925 -> 861 KB |
| `03-9000` | 1,101 | 1,101 | 1,107 | 1,016.2 -> 987.9 | 467.2 -> 431.2 | 897 -> 833 KB |

In `10-6000.prof`, translated game code fell from 163.8 ms to 122.9 ms (-40.9 ms): `8003BBF0` (10.3), `8002F678` (10.2) and `8002D944` (9.8) collapsed into `grid_walls_on_plan` (7.3 ms, -23.0 ms), and `80052718` (5.9 ms) left the top 60. In `03-9000.prof`, `camera_place_at` (0.6 ms running vs 0.9), `script_event` (0.5 vs 0.7) and `place_lit_object` (0.4 running) all ran fewer CPU instructions, while their instruction-cache miss time (`code`) rose to 2.4–3.7 ms because new `runtime/n_*.c` files are not yet listed for `-Os` in `n64/Makefile` and have not been placed by `tools/cachetrace/again.sh`. Free memory dropped one 64 KB alignment step (`.sdata` boundary).

### A batch of small ones around the sound, the plan and the objects (24-12-2026)

Forty small functions, each written by hand in the same way as the earlier ones and checked call by call against the original. The names are guesses from what each reads and writes; the files group neighbours that share data.

- `n_sound_volume.c`: the sound library's three volumes (whole chip, effects, music), starting and stopping the library's two modules, a sound that is let go, and the stopping of every sound of one object. All of them call the game's own library, so they are written in parts.
- `n_plan_cells.c`: the cells of the collision plan in the scratchpad (opening it, asking whether a cell is free, filling or emptying a rectangle) and the small grid in which the hero's path is counted, four bits a cell.
- `n_box_and_angle_tests.c`: whether two boxes touch or one lies inside another, cheap and exact lengths, the angle from one place to another, two ways of easing an angle, a point from a length and two angles, and which reverb a level wants. All of them call only functions that are ours already.
- `n_game_setup.c`: the options as a new game has them, the game's variables for a new game, a module's two buffers, the seed of the random numbers, and a read of sectors from the disc.
- `n_object_helpers.c`: moving a position along a track, a queue of items run one by one, the scale an object's name asks for, a few of the object code's smaller helpers, and the unpacking of a list record of a level.

### Functions that jump through tables, and the nodes (24-12-2026)

Functions whose `switch` is a jump table into code that calls the game are written as `parts` too: every place a case can return to is listed in `natives.txt`, and an inner C `switch` must not hold a call (its labels would bind to the inner one), so those became `if` blocks.

- `n_page_finish.c`: what happens when a page of a level has been brought in (a state machine per kind of page) and the slot's follow-up steps. `n_level_slots.c`: the memory a level's records are given, by level.
- `n_script_services.c`: the numbered services the object scripts can ask for. `n_sprite_groups.c`, `n_text_and_blocks.c`: groups of records of sprites, text lines and moves of video-memory blocks.
- `n_view_setup.c`: the view's matrices and the lists of entries placed in it. `n_node_tree.c`: the tree of nodes (moving under another, visiting, finding). `n_collision_candidates.c`: one test of a candidate pair.
- `n_node_make.c`: making a node (`node_made`, `node_set_up`), removing one (`node_removed`, `node_removed_if`, and the walker's two callers) and two small lists. `n_object_made.c`: the long function that makes an object under another, which asks the entry's properties a good dozen times; each of those asks is one macro so the many return places stay readable. `n_primitive_quad.c`: hand-written drawing code that makes one four-cornered primitive with the 3D coprocessor, leaving every register and hi/lo as the original does.
- A branch delay slot that sets a register is easy to lose: three of the first mistakes of the day were that (a `v0` set in the slot of a branch not taken, an `s0` the original holds at a call, a `v0` that the original leaves at 0).

### Floors, lines of a plan, voices and distances (24-12-2026)

- `n_floor_probe.c`: finding the floor under a thing (the step of a probe, the ground under a place, whether it has settled or just landed) and the per-picture level step that calls them. `n_plan_lines.c`: cutting a plan's walls into segments and finding the cell nearest to a place.
- `n_level_vars_reset.c`: setting and clearing the variables a level keeps (start place, pictures, checkpoint taken and restored). `n_random_pick.c`: the small random generator and picking which variant of the music plays.
- `n_distance_angle.c`, `n_more_distances.c`: cheap and exact distances between two places and the angle from one to another; plain functions that touch no game code. They use unsigned arithmetic, as the original wraps around.
- `n_voice_calls_misc.c`, `n_sound_bank_step.c`: raising, stopping, setting up and clearing a voice, and the step that brings a sound bank in page by page. A branch delay slot that adds to a register ran on the way out of a loop too: one of this batch's mistakes, found by the call-by-call check.

### Batch 6: the lists, the camera and the text (24-12-2026)

- `n_angle_steps.c`: three ways of turning a value a little towards a target, each by a share of a speed that depends on how much of a tick has passed (a division by 1,020, worked out from the multiplier and shift of the original).
- `n_type_records.c`: the records of object kinds: marking them in use or not, linking them, and the release that follows.
- `n_property_rows.c`: the lookups that hand rows of properties to a caller, and the ones that follow a row to the entry it refers to.
- `n_script_entries.c`: small helpers around the script interpreter (asking for a slot, jumping to an entry, walking the lists for an object), the point-to-screen conversions and the buffers made and given back with a level.
- `n_object_state.c`: entering a new state of an object, and carrying one object by another.
- `n_pending_records.c`: settling the records that wait to be handed over.
- `n_camera_rows.c`: the camera's squares: neighbours, updates, choosing one near a point, the clear-way test and following an object. A division by zero that would trap in the original is guarded.
- `n_text_layout.c`: laying out a text block line by line, with a stack buffer for a piece up to the next separator; a trailing space is trimmed only where the original does.
- Also fixed: `block_give_back` in `n_heap.c` read the header back after writing it, which differs from the original where an address has no memory. The fuzz test found it.

Second round of the same batch (24-12-2026):
- `n_object_placing.c`: puts one object's record together for the library that draws it: three pieces taken from the frame's scratch heap, two turn matrices from fixed and from the object's angles, then the library calls that make the draw record.
- `n_level_begin.c`: what runs when a level starts: clears counters, picks the start square from a small table of pairs, clears the work areas and gives the square's entry to the camera. One state ends in an endless loop in the original, and since batch 29 in ours too.
- `n_camera_enter.c`: the camera changing square or entry: works out in a bit set what changed (object, entry, place, row, key), moves the pair of row lists a step at a time, hands over and drops the records of the types in the old and new rows, writes the new state and asks for the angles again. The largest function done by hand up to then; its saved registers (including some set in branch delay slots) had to be matched, because the check compares them at every call.
- `n_camera_settle.c`, `n_camera_nudge.c`: the camera settling at the followed object's square, being nudged towards a point, walking from square to square over several pictures, and the small steps around those. Three of the nudge functions are the same code at three addresses; one macro holds the body and each gives its own return places.
- `n_camera_angles.c`: the camera's three angles from where it is and what it looks at, smoothed and limited by the square's rows; the ease of a value between two ends; the two tilts from the pad.
- `n_camera_step.c`: the camera's step towards the point it looks at, 430 instructions: the vector to the point becomes an angle and a distance, a "near" mode is switched by how far it is, the roll and distance blend with the state kept, and the camera's place is moved by a share of the distance beyond what is allowed. The quotient by 0x64000 was a multiplier and a shift in the original.
- Not done, with reasons: `80021E94` (898 instructions) and the three dispatch fragments `8001DDF4`, `8001DE58`, `8001DF80` (their jumps go through tables set by other code; `parts` with `falls` would fit only after the function that fills the tables is ours).

### Batch 6, third round: the camera's squares, its orders and its walls (25-12-2026)

Names are guesses, as always; the numbers are the address range `800259A0` to `8002A7A8`.

- `n_squares_corner.c`: what the camera's squares are made of. A square has rows (three shorts each) in its level entry, a place along them in 256ths, and a way (forwards or backwards). The file has the corner a square's rows give for a place along it, the distance along a chain of squares, which side of a stretch a place is on, a square's place and angles at a position, the squares a square leads to, and a search along the rows for where a turned coordinate comes to a limit (the same search twice, the second with "beyond" the other way round and one comparison of its loop written the other way, which is kept; and two functions that try both ways round). The ones that call only lookups that are ours are `whole`; the others are in parts.
- `n_squares_messages.c`: the little queue of orders the rest of the game posts for the camera (eight at most), the function that runs one order, the settings an order asks for, the camera's turn each picture (which camera movement runs, by two words of the game's state), the check of a followed object against the square's ranges, the walls' boxes put in a list, and which piece of an entry touches a place.
- Checked as before. Two mistakes found by the check or the fuzz test: a result left in `v0` by a comparison instead of the value one would guess, and a search that subtracted before comparing, which overflows on nonsense where the original compares. The first leg after a call that is never taken in a recorded game was caught on a snapshot (a register that the original had loaded for the next call).
- Not done: `80021E94`, the 898-instruction function that sets up a level's settings (some twenty reads of rows, thirty small tables of function addresses and a dozen calls to the game, with registers carried from block to block): it needs a session of its own.

### Batch 6, fourth round: moving, sweeping and putting down (25-12-2026)

Names are guesses, as always; the range is `80028ED8` to `8002BFF8`, plus the camera's reset.

- `n_object_sweep.c`: an object moved through the level: the move is cut into steps along the way, each step asked of the wall test, the target remembered, the speeds worked out from angle and distance, and a message or event sent by the object's state. Also the small switch that sets an object's state and its flag bits.
- `n_object_floor.c`: the height an object stands at (the best answer of the pieces under it, kept only if it passes the object's tests) and the check of which pieces it meets.
- `n_piece_top.c`: the top of one piece of the level at a point: a slab, a box with six faces (each face tried, the nearest kept) or nothing for other kinds. A register that the original reads back from the stack after a call must be read back by ours as well.
- `n_point_sweep.c`: a point moved through the level's box tree. A leaf is passed to its far face, a solid reflects the speed component of the face it entered by, and a node splits into its eight children and recurses. The axis variable starts as whatever the caller left in a register; the made-up situations found that.
- `n_floor_for_point.c`: what an object stands on at a point, and the function that puts an object down on a piece.
- `n_camera_reset.c`: the camera's state put back to its start and the small function that asks for it.
- `n_level_settings.c`: the 898-instruction set-up of a level's settings record: function-pointer sets chosen by flag bits, many property reads copied into the record, entries found by name and their records looked up. Written block by block with the saved registers carried as in the original.
- Checked: the recording gives 0 differences for the functions it calls; the others by snapshots of other levels or only by made-up situations (see the report of the batch). The made-up situations still show differences in two functions that were already ours (`walls_around`, `property_value`) when reached through these.

### Batch 6, fifth round: what everything hangs from (25-12-2026)

Names are guesses, as always.

- `n_main_loop.c`: the game itself, the function that is called once and goes round once a picture for as long as the console is on. It does not return, and that is no trouble for a function in parts: each of its forty-one calls is a place to come in again, nothing is kept in C, and a turn of the loop is a `goto`. The check only ever compares one stretch at a time.
- `n_level_entered.c`: going into a level: its index read, the memory shared out between the big slots, the small ones and the textures. The tests go into any level by changing a register as this begins (`R64_POKE`, chapter 5). That still works because the change is waited for in the interpreter, which knows nothing of ours: the level is entered by the original as far as the end of that video frame, and ours comes in at the next place where a call returns.
- `n_picture_finished.c`: the end of a picture: fade, shake, colour of the sky, whirl, sounds; then the wait until the one before is drawn and has been long enough on the screen, and the change of places between the two.
- `n_pads_read.c`: the controllers' bytes made the game's own record: sticks, the cross as one of eight ways, buttons just pressed, motors, and the buttons of a recorded game put in their place.
- `n_screen_turned.c`: the picture shown put again into the next one, turned about its middle in four quarters, or pushed aside with black bars over what is left uncovered.
- `n_objects_meet.c`: whether something that happens to one object is told to another: six ways of choosing, from "its box touches mine" to "I am going to run into it within sixteen steps". It was left out before because its cases are a jump table.
- Of the pieces that the analysis lists as functions, `8001CB24` and its neighbours are cases of `pose_for_drawing`, `8001C068` and `8001C1CC` of `queue_for_drawing`, `800282C0` and `8002828C` of `setting_applied`, `80015098` and its neighbours of `level_entered`; `8001FE98` is only called by `place_turned`, which does its work.
- Checked over the recorded session, on snapshots of other levels, and with **situations made to measure**: nonsense in all of memory never gets past the first question of a function like the pads' one, so a small program apart fills the records that each function reads with values out of a short list (the few that its own comparisons ask for, chosen at random), starts at each of its places in turn, and compares one stretch.

### The things round the hero, and the instruction that stands for fifteen (25-12-2026)

- `n_plan_things.c` (`8002E4F0`): after the walls are on the plan (`n_walls.c`), the level's other touchable things are looked at, each by its box against the box the hero would fill. Those he can stand on or be pushed by empty his cell of the plan; those that are walls are stamped as outlines (it calls the same stamping function as the walls, four sides, every 8 cells) and the game is told what he touches. The box it builds clamps its x and z extents against the hero's place, and the upper x edge is compared with the far depth edge, as the original does (kept, since the game's own result depends on it). In parts: nine places where a call comes back.
- `n_script_kinds.c` (`80035D08`): one script instruction whose bits 20 to 23 choose among fifteen kinds: sums of two vectors, fetching from and storing into a table the object points to, making a vector a given length, looking up and flagging the game's entries (four bits kept for each), and a table of twenty-four small commands (sound, the clock, an angle from two places, the level's own routines). Every call out keeps the original's saved registers and frame words, so the call-by-call check compares them. The original's way for a vector that is being made longer than 0x1000 while its size is under 0x11 cannot be reached and is left out. Divisions by 0 and by -1 do not stop the program here as they would in the original.

### Batch 17: the ride on the sea, its wake, and functions done only in part (25-12-2026)

- `n_wake.c`: what rides on the sea. Its height at a place and the way it faces (`800450D4`, moved here from `n_floats.c`), the ride's step kept off the coast (`80044CA0`: a map with a bit for each of eight walls of a cell), a new piece of the wake at every step (`8005D968`) and its drawing (`8005D370`). They pass one another values in `t` and `s` registers and count with `sp`, but only among themselves: with all of them in one file that is a C function with arguments (`level`), and what a caller sees is an ordinary function. So the piece the two of the wake share (`8005D898`) needs no line of its own; the heights at a cell's corners (`80044F74`) have one, because batch 15 wrote them as a function in `n_land_cells.c`.
- Three slips of the original's are kept, since what it leaves is compared: the first projection of a point spoils the number that says how far the waves are between their two tables, so all but three points of the wake have another height; one side of the wake counts a corner twice for its depth; and the wake's step ends by writing its caller's `s7` where its caller's `s8` points, as if it had drawn something.
- The pieces of the land and the sea (`800437A4`, `80043BE4`, `80043D6C`; `8004420C`, `80044674`, `80044878`) were done already by `n_surface.c`, which leaves nothing to the original: now they are on the lines of `draw_land` and `draw_sea`, and the N64 build leaves them out. `800454D4` is `one` of `n_floats.c`, which stays off the N64 until it is measured there again: it now looks at how far a picture is before anything else.
- `n_script_steps.c`: `script_move` does its eight kinds, not two (a place on the screen, a corner of another object's model, a place ahead of another object, a vector from the stack). `n_queue_for_drawing.c`: a sprite whose picture was never looked up. Both left those cases to the original, which therefore had to stay in the N64 build with all the cases of its table.
- A function that falls into the next one (`falls`) can also have that one after `drops`.

## Reference: pages, memory and start-up

### Page pools, entry kinds, the memory pool and start-up (24-12-2026)

Another batch of small functions, each compared call by call with the original over `level1s.rec` (`R64_NATIVE=check`, 0 different). Names are guesses from what each one reads and writes.

- `n_entry_names.c`, `n_vector_mul.c`: the packing of an entry's five-letter name into one word, the alphabet lookup, chunk sizes, the turning of offsets into pointers, a checksum over words, and a product of three matrices.
- `n_page_slots.c`: the pools of page records: taking, holding and letting go of a page with its reference count and pin count, the lookup of a record by handle, the pool of sixteen buffers (choosing one, giving one back), the ten of another kind, and a count of what is not in use. The functions that may have to wait for the game's pager are in parts; the others are whole and call each other in C.
- `n_sprite_entry.c`: the one-time lookup of a sprite's picture, spreading the finder's answer over the sprite's record. In parts, because the finder may leave a case to the original.
- `n_entry_kinds.c`: the kind of an entry from the last letter of its name, and the count of entries of a kind. The letter table is a jump table in the original, so its targets are listed after `whole`.
- `n_heap.c`: setting the memory pool up, giving a block back, resizing and clearing blocks (the game's own allocator is still called), and four tiny table and no-op functions.
- `n_page_wait.c`: the loop that runs the loader until nothing is left to load, a message to the sound library, a question to the disc library, and a window test.
- `n_start_and_stop.c`, `n_small_helpers.c`: starting the controllers, setting the video areas, shutting systems down, a small ring of words, and three one-line functions.

What stayed out: `80011628` runs once at start and calls a function that never returns, so the check cannot follow it; `80012764`, `800133A4`, `80013438`, `8001507C`, `80015084`, `80015090` and `800164D0` are pieces from the middle of larger functions that end by jumping into them, and `8001D674` is two instructions that belong to the object turn (already handled there). `800115D0` is the multiply that falls into `800115D4`; ours reads its result from `lo`.
Some neighbours could not be done this way: a function with a jump table whose cases the analysis took for functions of their own (the music command, the order that sets a level up, the sound order with its fifteen cases, and the function that frees a module's buffers) has places where a call returns that are not blocks of the function itself, and `natives.txt` refused such a `parts` line without a word ("Functions with a jump table, and functions that begin in the one before" says how that was mended).

### The pool, the pager's settling, and screen commands (24-12-2026)

A further batch, compared call by call with the original (`R64_NATIVE=check`, 0 different) over `level1s.rec` and, for a few, over saved snapshots. Names are guesses.

- `n_heap.c`: growing the pool's chain, growing a block in place and taking a new block (first fit, splitting the free block). Whole natives.
- `n_page_wait.c`: reading a file from the disc by sector, requesting sectors, and the settling of a finished run of pages (the original's branches on a loop counter that stays zero are dead and are not copied). In parts.
- `n_page_slots.c`: letting go of every pin, a bitmap of held pages, letting go of the unmarked ones, a count of pages not held, unloading a page, finding a run of free slots, moving slots into a run, making room, and laying out the buffers. The ones that call the pager's callback or the game are in parts.
- `n_start_and_stop.c`: stopping the page manager, starting systems and the video lists, loading the first files and setting up the pool, opening kernel events, and the per-frame counter tick.
- `n_small_helpers.c`: two lookups that pass the first or second record of a table to the same finder.
- `n_screen_commands.c` (new): the rectangle command, the cover of the screen with a diamond or full pattern, clearing and covering, and a fading band, all writing words into the draw list.

Left out: the functions whose switch is a jump table that calls the game (`800126D0` with its pieces `80012848` and `8001295C`, `800132F8`, `800163F8`, `80017CA8`), because `parts` cannot handle them yet. `80017CF0`, `80017D10`, `80017D30`, `80017D50`, `80017D98`, `80017DA8`, `80017DB8`, `80017DC8`, `80017EBC` are cases of that last switch, `800164C4` is a case of `800163F8`, `80015098` is the middle of a function and `80012F7C` is one instruction that falls into a function already done.

## Reference: scripts, sounds and the disc's directory

### Script instructions, starting a sound and the disc's directory (25-12-2026)

- `n_script_take.h`, `n_script_operands.c`: the shared way an object's script instruction reads an operand (the top of the object's own stack, a slot in its frame, or a lookup through the property code) and the small instructions that only push, drop or show one. `n_script_calls.c`: the script instructions that call out to other game code, to the sound code or to routines of the level file (`CALL_AT`): making a thing, starting and setting a sound, running a routine, waiting for a condition, asking the level, and the placing rule. All of them follow the handler convention (object, instruction word, flags; "go on" is a fixed negative value).
- `n_sound_play.c`: resetting the usual record, choosing a free voice and starting a sound with its volume and pitch. `n_disc_directory.c`: reading the disc's directory (the volume mark, then each record) into the file table. The first check of the sound functions found a `v0` left by the original that the rewrite had dropped, which is why the whole check is run again after the last fix.

## Reference: the drawing code

### The hand-written drawing code, a map (25-12-2026)

Between `80038B40` and `80042ED4` lies what the authors of the game wrote directly in assembly: the script interpreter, the collisions' small helpers and all the drawing of models. The analysis cuts it into a great many "functions", most of them pieces that jump to one another through pointers. This is what the pieces add up to, and who does each now.

| Whole routine | By hand |
|---|---|
| `80038B40`-`80039E3C` script interpreter | all its instructions (`n_script.c`); an instruction code that no script has goes to the original |
| `80039E3C`, `8003A234` changes in the lists of polygons | all |
| `8003A928` copy of half-words | all (`n_small_loops.c`); the nine-instruction loop after it (`8003AC1C`) is not written: nobody was seen calling it |
| `8003AC44` order table emptied, `8003AE70` clock step, `8003AE90` and `8003AEEC` sums of squares | all (`n_small_loops.c`) |
| `8003AF78`, `8003B874`, `8003BBF0`, `8003C2F0`, `8003C364`, `8003C990` walls, plan and boxes | all |
| `8003BD18`, `8003C04C` walks over the solid boxes | all (`n_solid_boxes.c`) |
| `8003C3D0` a flat picture's matrix, `8003F520` points moved | all (`n_picture_matrix.c`) |
| `8003CC88` the loop over an object's triangles | all that can happen ("Never left to the original", below) |
| `8003DC88` cut by the water, `8003EC88` mirrored, `8003FC88` reflected | the same |
| `8003CB24`, `8003DA9C`, `8003E8C8`, `8003EA9C`, `8003FA9C`, `8003FC18`, `80040A9C`, `80040AB8`, `80040B10` one triangle sent | all |
| `8003CE70`-`8003D0C0`, `8003D3AC`, `8003E67C`, `8003EBE0`, `8003EC34`, `80041EF0`-`80042058` placing an object | all |
| `8003D0E4`, `8003E040`, `8003E078`, `8003FC40` its light; `8003DEF4`, `8003E000` whether it is seen; `8003E370`, `8003E520`, `8003F518`, `8003FA00`, `8003FA80` what is done besides | all |
| `8003D2C0`-`8003D954`, `8003DA2C`, `8003E3AC`, `8003E6D0`, `8003F2FC`, `8003F36C`, `8003FC50`, `80040BBC` the ways to draw, and `8003F3AC`, the list that joins them | all (`n_draw_list.c`) |
| `8003D470`, `8003D9DC`, `8003E754`, `8003F044`, `80040C20`, `80040CD4`, `800422A0` matrices, sizes and angles | all |
| `80040ED8`-`80042B44` scenery and its effects | all that the game asks for (`world.c`) |

What was written this time:

- `n_small_loops.c`: loops that the original unrolls (the half-words' copy is entered in the middle of its unrolled loop) and three formulas.
- `n_solid_boxes.c`: two walks over a list of boxes with the hero's: one tells a function of the game about each height it finds, the other keeps the floor to stand on.
- `n_picture_matrix.c`: the matrix of a flat picture, turned and made larger, and a loop of points that no recording has run.
- `n_draw_list.c`: the ways to place, light and draw that a level uses now and then. The fog has to be asked about after the object is placed, because some of the rare placings change it.
- `n_script.c`: the instructions that were still the original's, in a function apart (`rare`) so that the usual ones stay together in the cache, and the way out. While checking, three instructions and the way out are still handed over: that is where the comparison ends.
- `world.c`: a list with no polygons; `objects.c`: faded and veiled triangles.

How it was checked: the recorded session with every call compared; situations made to measure for each function, since what a recording never does is just what was missing; and, for the drawing list, a trace that changes each object's record on its way in, so that every way in the tables is taken in a real level.

## Reference: the libraries

### Batch 12: the graphics and sound libraries (25-12-2026)

Forty-two small functions of the console maker's libraries, linked into the program, written from the disassembly alone.

- `n_gpu_commands.c`: the library's small pieces that fill in and link the commands for the graphics chip in main memory: a byte fill, the words for a texture page and a palette, linking one command after another, ending a list, switching blending, the two quad kinds, and the rectangle copy.
- `n_gte_library.c`: the 3D coprocessor's calls: start-up (in parts: it calls another library function first and keeps its return address in a word of memory), loading rotation and translation, reading depths and offsets, scaling a matrix by a vector, and two single projections. One catch the fuzz test found: the matrix's last number is written as a whole word, not a half.
- `n_spu_library.c`: the sound chip's register by number, the chip addresses, the list of used areas, the reverb (switching, the registers, and the long set-up in parts), the paired flag registers with their copy in memory, the main volumes and switches, what a voice is doing, and the block-sending wrappers. Everything the chip sees goes through `chip_w16`; the two 32-bit control words go through the `_slow` accessors.
- Skipped: the three-instruction stubs that only jump to the kernel; the library's start-up and kernel-event functions (they enter the kernel through its tables); and every function that waits for the chip or for a transfer (the polls with a timeout in 8004FA14, 8004FC94, 8004FE5C, 8004FFB8, 80051564 and 800519C4).

### Batch 13: the music player (25-12-2026)

Forty-three functions of the console maker's music player, written from the disassembly alone.

- `n_music_player.c`: set-up and tear-down of the player's timer and of the chip's voice registers, taking in a song, the time to the next event as the files write it, and the handlers a track calls for each kind of event (note, program, controller with its own loop markers and volume).
- `n_music_tracks.c`: whole-track calls: start, pause, rewind, advance by a number of ticks, reset, a track's range, and the library's small flags and the voice level read from the chip.
- `n_music_banks.c`: choosing an instrument of a bank, the tones a note falls in, giving voices and banks back, the sound memory's list entry freed, and the small kernel wrappers.
- Skipped: the timer set-up (80055218) and the two timer callbacks (800554C0, 800554C8: an interrupt callback entered with a value in v0); the kernel stubs (8005B618 and the like: they only jump to the kernel); the big event reader and note code (800562A4, 80056060, 80057E60, 80059C54, 8005A3D4 and neighbours), not reached in this batch.
- Also: `voice_read` read the chip's registers with `h16`, which stops the N64; now `chip_r16`.

### Batch 13: the libraries linked into the game (25-12-2026)

Functions of the console maker's libraries between `80044000` and `8004F1A4`, written from the disassembly alone.

- `n_cd_library.c`: the disc library's calls that do not touch the drive's registers: wrappers of the kernel's events, the words that keep the last status and the three callbacks, the command call that retries up to four times, and the two conversions between a count of frames and the minutes, seconds and frames of a position.
- `n_irq_library.c`: the C library's block copy that may overlap, the timers' mode and target, the interrupt mask bits of a timer, the library's table of callbacks and the calls through its table. The registers are reached by pointers kept in words of memory and go through the slow ways (reads) and `chip_w16`/`chip_w32` of `parts.h`. `chip_w32` is new: the same as `chip_w16` for the 32-bit registers (while checking it notes the write and the original writes it, once); natives.c keeps the size of each noted write.
- `n_pad_records.c`, `n_pad_steps.c`: the controller library's records for the two ports (state of the exchange, which bytes of the answer are wanted, how an answer is taken in) and the steps that run in its handler. What they call (the serial port's polling) is left to the original.
- `n_gpu_library.c`, `n_graphics_calls.c`: the records of a drawing environment, the commands for the drawing area, offset and mode, the packet that puts an environment in force, and the library's calls that go through its table of the chip's functions with a line of debug output first.
- Skipped, and why: what waits for the drive, the serial port or a timer (the interrupt-time register reader `80045FEC`, `80046574`, `800467F4`, `80046AC0`, `80046F64`, `80047044`, `80047188`, `80047374`, `800474E0`, `800476E8`, `800477C4`, `80047B90`, `80049978`, `80049B08`, `80049B5C`, `80049BEC`, `8004B1E4`, `8004B2A8`, `8004B3F0`); what writes the graphics chip's ports, whose readback is not the value written, so that the check could not see a wrong write (`8004E29C`, `8004E2D4`, `8004E314`, `8004E8C0`, `8004ECC4`, `8004DDE0`, `8004E01C`, `8004E3B0`, `8004EA10`); the sea's cell routines (`8004420C`, `80044674`, `80044878`, cases of `draw_sea` in `n_surface.c`) and the land's middle (`800454D4`); `80044CA0` and `80044F74`, hand-written code that jumps into a tail shared with others at `8004511C`; the interrupt dispatcher and the handlers' setting-up of the graphics library (`8004B634`, `8004B710`, `8004B8F8`, `8004BBEC`, `8004BD14`, `8004BD6C`, `8004BEE8`), the formatted print (`80048120`) and the rest of the graphics library from `8004CE30` on, not reached; and the three-instruction stubs that jump to the kernel's tables.

### Batch 14: the music player's big functions (25-12-2026)

Twenty more functions of the player and the sound library, the long ones that batch 13 left, written from the disassembly alone.

- `n_music_voices.c`: starting a note (find the tones the note falls in, give each a voice, set the work area and the voice record, volumes by instrument, note, tone, pan and the track's two halves), picking the voice to take, the pitch tables, a note's end, a bent pitch, and the set-up of all the voices.
- `n_music_setup.c`: a track made ready from its data (header, beat length, tempo as 60 million over it, the first wait).
- `n_music_events.c`: reading the next event of a track and calling its handler through the table, a track's end or turn, the players laid out in memory, the clock speed by video mode, and the player's turn each tick. `n_music_player.c` also has the controller that takes tone numbers; `n_music_banks.c` the taking in of a bank and the tidying of the sound memory's list.
- One catch found by the made-up situations: a voice number is a signed half and `slti` is a signed compare.
- Skipped: the timer set-up (80055218, with a busy wait and kernel calls) and the three hand-written GTE drawing routines (8005D370, 8005D898, 8005D968): they pass values between each other in the t, s and scratchpad registers and use `sp` as an index, so their register state at every exit would have to be copied by hand.

### Batch 15: interrupt handlers, formatted print, the graphics chip's ports (25-12-2026)

Functions of the libraries between `80044000` and `8004F1A4` that an earlier pass had not reached, written from the disassembly alone.

- `n_irq_handlers.c`: the library's start-up check, the pass that runs the interrupt callbacks, and the calls that set the interrupt, timer and DMA callbacks. The status and mask registers are reached through pointers kept in memory, so they use the slow ways; a local mask of acknowledged bits stands in for the acknowledge that the check only notes.
- `n_formatted_print.c`: the library's `printf` engine (flags, width, precision with `*`, size modifiers, the integer, character and string conversions). State lives in the frame, as in the original, because the engine calls the kernel's string and memory calls between pieces.
- `n_graphics_ports.c`: the calls that write the graphics chip's data and control ports, the command queue, the reset and the waits for drawing; `display_env_put` is in `n_graphics_calls.c`. The word-reading function at `8004E01C` came later (batch 26): it reads the data port, which pops the chip's read-back queue, so ours would eat the words the original needs.
- `n_land_cells.c`: the hand-written three-corner height sampling for a land cell (the clipping piece before it, 80044CA0, was left out: it ends by jumping into a tail shared with other callers and the made-up-situations test never agreed on where it goes).
- The check (`natives.c`, `hw.c`, `r64.h`): writes to ports that cannot be read back (interrupt status, DMA registers, the graphics chip's two ports, the sound chip) are no longer written and read back. Ours notes each write in order, the original's real writes are noted too (`hw_write_seen`), and the two sequences are compared by address, size and value. This also covers the sound chip's registers, whose envelope levels the chip answers for itself.
- Skipped then, done in batch 26: the timer set-up (80055218, with a busy wait and kernel calls).

The pass over the pending interrupts (`8004B710`, `interrupt_pass`) seemed impossible to compare: the interrupt was never over and it was called for ever. And with this batch in, the recorded game compared from the start stopped at a black screen, waiting for the end of a sound transfer, though without comparing it played well and 0 differences were printed. Both were one mistake of the check. For a function that calls the game's code the original runs twice, once to be compared and once for good, and in between memory is put back; but the interrupt lines were not. The trial run answered the interrupt, and the real one found nothing to answer. Now they are kept and put back too (`hw_lines`, `hw.c`). It was found because fewer functions were compared than the time before, not because anything failed: `verify.sh` now asks how many were compared.

## Reference: functions no recording reaches

### Batch 16: functions no recording ever reaches

Only made-up situations (the fuzz, 60 each) can compare these, so the disassembly was read branch by branch.

- `n_odd_jobs_1.c`: number printing, slot and library closing, node removal, script routine start, the hero's push from the pad, start values and play set-up, the halfway angle, and twenty stubs that only save the fourth argument.
- `n_quad_tests.c`: height on a crossing line, point in a quad, and a box cut by a plane. Divisions by zero (where the original breaks) answer 0 here; that case is nonsense and is not compared.
- `n_odd_jobs_2.c`: sound blocks sent, the volume ramps up and down and their cuts, and a voice's ramp set-up.
- `n_odd_jobs_3.c`: the music event handlers for tones, switches, marks and defaults.
- `n_odd_jobs_4.c`: track levels, switches, tempo, tone copies, the chip level, voice freeing and the library's set-up.
- `n_odd_jobs_5.c`: slot waits, an eased step, the pitch gap rate, the volume ramp stepping both ways, and a block of the sound memory asked for.

Nobody can reach these (no call, no word of the executable holding their address, no address built by a lui/addiu pair; all references sit in other dead functions), so they are not written:

80011FC8 80011FD0 8001223C 80012294 8001235C 80014268 80017AC8 80017F98 80017FB8 80017FF8 800182DC 80019180 
8002A950 8002F42C 8002F4DC 8002F648 800307EC 8003205C 80032064 80032240 8003314C 80038B2C 80051DF4 80052554 
8005255C 80052DB0 800531B4 80054F48 80054F9C 800550A8 80056928 80056CC0 80056D4C 80056E38 80058530 8005861C 
80058650 80059B38 80059B8C 80059C00 8005A1F4 8005A23C 8005AEDC 8005AF0C 8005B758 8005B774 8005B804 8005B894 
8005B8C4 8005B8FC 8005B974 8005B9AC 8005B9B4 8005BA14 8005BA58 8005BA68 8005BA78 8005BA88 8005BA98 8005BAAC 
8005BAC0 8005BB38

Also left: 80010DD0 is text decoded as code; the cases 8002B228 to 8002B318 belong to the state function already ours; 800372AC is a case of the script move function (not a parts function, so it cannot take `drops`) and stays translated; the three BIOS stubs (80051704, 8005BBC8, 8005BBD8) stay translated.

## The code of the level files (25-12-2026)

The objects' scripts were compiled by a program of the authors that wrote part of them as MIPS code, between the script's own instructions. That code comes in the level files: 58 different pieces, some 35,000 instructions. It never calls the game. It comes in **stretches**: the script's interpreter jumps to one, which does a few sums on the object and leaves in a register where the script goes on, or 0 if it is over for this picture. The exception is the last piece, the extra code file, which has a fixed address and real functions.

**The way in.**

- `runtime/level_natives.txt` is the list: the sum that a piece is known by, a function's name, and the places where its stretches begin, in bytes from the piece's start. In the extra code file a line is a function "in parts" with its return places, as in `natives.txt`. The same function may be listed for two pieces with the same code.
- `runtime/stretch.h` has the few words such a function is written with: `get` and `put` a field of the object, `push` and `pop` on the script's stack, `GO(place)` and `DONE` to end a stretch.
- On the PC `level_enter` (`interp.c`), which already knows the piece and the place, looks in the list only when natives are on; with none on it costs one test for each entry. `R64_NATIVE=check` compares each stretch with the original as for any other function.
- On the N64 the translator (`tools/recomp_levels.py`) leaves out the original instructions that only the listed places reach and puts a jump to ours, and `tools/levelcode.py` links each piece with its own copy of the functions it calls. So they come from the cartridge with their piece and take nothing while their level is not there. Three pieces share the same code and each has its copy: 700 bytes twice, cheaper than keeping it always in memory. With their code gone, the tables of entry points of these pieces fit in two bytes an entry. Piece 0 went from 31 KB to 15, piece 9 from 20 to 10, pieces 4, 12 and 17 from 18 to 9 each. Five level files timed on the N64 (`03`, `0E`, `10`, `1D`, `21`, seven seconds each) keep 30 pictures a second.

**What runs.** 42 level files, 33 seconds of each with made-up buttons (`tools/autoplay.py`). All the level code together is 0.16% of the instructions, or 0.3% leaving out the loops that wait: writing it by hand is for the sake of the source and of memory, not of speed. The pieces with 1% of that or more:

| Piece | Instructions | Stretches | Levels it runs in | Entries | Share of the level code |
|---|---|---|---|---|---|
| 57 (extra code file) | 3,503 | functions | 14 | 223,857 | 29.6% |
| 0 | 1,485 | 118 | 34 | 389,776 | 9.1% |
| 9 | 1,383 | 62 | 25 | 176,489 | 6.4% |
| 1 | 145 | 3 | 28 | 72,034 | 5.8% |
| 40 | 2,156 | 109 | 3 | 88,818 | 5.1% |
| 37 | 882 | 53 | 3 | 126,431 | 4.7% |
| 36 | 3,307 | 142 | 2 | 83,201 | 4.4% |
| 12 | 223 | 15 | 27 | 183,634 | 4.2% |
| 14 | 362 | 25 | 4 | 96,853 | 3.6% |
| 7 | 123 | 6 | 18 | 110,832 | 3.4% |
| 51 | 2,239 | 128 | 1 | 80,116 | 3.3% |
| 26 | 1,208 | 80 | 4 | 74,531 | 3.0% |
| 4 | 223 | 15 | 21 | 102,024 | 2.3% |
| 53 | 1,426 | 59 | 1 | 39,652 | 2.0% |
| 5 | 726 | 50 | 14 | 53,398 | 2.0% |
| 38 | 463 | 8 | 2 | 43,812 | 1.7% |
| 43 | 2,201 | 107 | 1 | 33,964 | 1.4% |
| 6 | 282 | 22 | 13 | 69,646 | 1.3% |
| 29 | 252 | 10 | 3 | 29,127 | 1.2% |
| 55 | 33 | 2 | 2 | 29,989 | 1.0% |

The other 38 pieces have less than 1% each. (Piece 57's share counts the functions of the game it calls, about an eighth of it.)

**What is written**, all 58 pieces, 38,457 instructions (copies of the same code counted each):

- `l_effects.c`: piece 0 whole. Short-lived things: puffs, rings, bits thrown about, what grows, fades or falls.
- `l_crate.c`: piece 9 whole. How one is made and begins, which picture it shows, the ones that change.
- `l_shadow.c`: piece 1 whole. The shadow's place and size under its owner.
- `l_fruit.c`: pieces 12, 4 and 17 whole, the same code three times.
- Piece 57, the extra code file, whole (3,503), in five files. `l_moving_picture.c` unpacks a small film, which is nearly all that the piece spends (one loop, that copies bytes seen before, was 99% where it was measured), and `l_film_player.c` has the players: four at most, sharing one stretch of memory. The rest is the memory card. `l_card_errands.c` does what has been asked for a step each picture, so that the game never stops: is there a card, is it formatted, what files does it have. `l_card_files.c` reads and writes them, everything tried three times. `l_saves.c` has the four games kept and their sum, and answers the scripts. `saves.h` says how the record of all this is laid out.
- `l_flyers.c`: piece 40 whole (2,156). What flies about, turns to the hero and shoots, and what rides on it.
- `l_track_dodger.c`: piece 20 (1,022 of its 1,217 words are code). A creature that walks along a winding track of four points and, for the piece of track it is on, aims at the spot of two on a diagonal that is farther from the one it follows; it walks to it in a straight line at a given pace and settles in height.
- `l_cycling_gates.c`: piece 47 (917 instructions). Things that open and close in windows of a picture count, drag whatever stands on them (a follower is moved by the same step), copy a mirrored image of their maker and lift something into a lane. 25 of its 27 places compared in 183,937 real calls, the other 2 (`0660`, `0780`) only with made-up situations.
- `l_pulsing_pushers.c`: piece 50 (1,160 instructions). Things that go through a cycle taken from the picture count, swell in three steps as it goes and shove aside the one that follows them when it is near; the same stretch of script is there four times, so its helpers are shared.
- `l_lane_swayers.c`: piece 52 (2,038 instructions, 92 places). All 92 places (0x000 to 0x230C): the things that sway about their place in a lane, one of the level's two slots at a time, the sums on the numbers they keep in the frame, how they are pulled to the one they follow and the settings they start with.
- `l_height_from_owner.c`: piece 55 whole (33). Something that keeps its height from the one that made it, less an offset of its own.
- `l_cycles.c`: piece 29 whole (252), with `stretch_divide.h` (the processor's division, for the pieces that divide by what an object holds). Things that go round on a cycle of the clock: a turn once round in it, a wave of the same length, a tilt that follows the hero.
- `l_animation_kinds.c`: piece 6 whole (282). What takes one of a few kinds of animation, counted round in fives, and steps through its pictures; two copies of that for two animations.
- `l_pulls.c`: piece 38 whole (463). Things drawn in towards a point of the game's: how strong the pull is, how fast, of what kind and size, and the copy that follows its maker.
- `l_attendants.c`: piece 53 whole (1,426). Things that wait on the object that made them: they claim a place, keep near it in height, spring, take their kind, step, turn and animation from it, and answer what the script asks, in two phases.
- `l_followers.c`: piece 43 whole (2,201). Things that keep to a band of distance from the one that made them, in four copies of one script: they pick the band, count down their waits, turn to face the owner, and walk through a list of moves.
- `l_trailers.c`: piece 41 whole (294). Things that trail behind the object that made them: they take its pace, drift to the side while it is near, and ease their speed and turn back to nothing.
- `l_drifters.c`: piece 3 whole. Things that go on at a pace and slow down when near something; in nearly every level file.
- `l_stepper.c`: piece 48 whole (264). Things that count along a cycle of steps; all 19 places compared in 58,150 real calls
- `l_in_reach.c`: things that ask whether the one they watch is within reach in height and distance (piece 24, 7 places, 124 instructions)
- `l_thrown.c`: things sent off by another object, given a speed and a start, moving by it (piece 15, 11 places, 181 instructions)
- `l_sinkers.c`: things set up from the script's arguments that go down by a fixed amount until below a height (piece 35, 12 places, 151 instructions); 7 of its 12 places compared in 1,991 real calls, the other 5 only with made-up situations
- `l_carriers.c`: things that carry another object: a picture counter running backwards round a cycle, a wait for the load to be gone, a limit on the carried one's pace (piece 23, 9 places, 120 instructions)
- `l_growers.c`: things that grow up to a size they hold, at the place of the one they watch (piece 18, 5 places, 95 instructions)
- `l_flat_shadow.c`: the shadow that only follows its owner over the ground, the same walk as `l_shadow.c` with its fields elsewhere (piece 42, 3 places, 119 instructions); compared in real play: all 3 places, 30 calls
- `l_keepers.c`: things that keep to a stretch of depth beside the one they watch, taking a new mark when they leave it (piece 39, 12 places, 90 instructions); all 12 places compared in 1,492 real calls
- `l_copies.c`: things that copy the look of the one that made them and are put where it is, moved aside by how far a counter has gone (piece 11, 5 places, 92 instructions); compared in real play (level 03, 5 places)
- `l_cycle_runs.c`: things that follow a cycle of the clock of their own length and start, taking a share of a limit (piece 28, 3 places, 86 instructions); all 3 places compared in 4,938 real calls
- `l_mirrored.c`: things that may be drawn the wrong way round, a size taken as it comes on one axis and without its sign on the next (piece 10, 6 places, 63 instructions); compared in real play (level 03, 5 places)
- `l_lifters.c`: something that lifts the one it watches when that one is within reach and in a band of height (piece 19, 2 places, 51 instructions); both places compared in 502 real calls
- `l_swellers.c`: something that swells a little each picture while it tilts (piece 56, 1 place, 45 instructions); compared in real play: 12,982 calls
- `l_colour_blends.c`: a colour brought towards a number by the script's own step (piece 33, 2 places, 18 instructions); both places compared in 1,260 real calls
- `l_tallies.c`: things that count the game's flags at one phase of the clock and answer whether there are enough, with the same growers as `l_growers.c` (piece 2, 14 places, 314 instructions); the beginning, with a nonsense counter, makes the original loop for millions of instructions, cut by the test: with the counter set (`fix=23+C:0,1,5,1F,FFFFFFF0`) every run ends and none differs; 13 of its 14 places compared in 65,288 real calls (the counter is not nonsense there)
- `l_flappers.c`: things that go through two cycles of pictures by the game's clock and tilt towards the one they watch (piece 31, 18 places, 298 instructions); all 18 places compared in 9,709 real calls
- `l_sweepers.c`: things that sweep round a cycle of four parts, turning back, running up to a speed, turning forward and easing off, and steering by what they find at the place of the one they watch; one script in two copies (pieces 44 and 45, 8 and 10 places, 366 and 398 instructions); compared in real play: 4 of 8 places in 16,215 calls and all 10 in 9,148; the other four only with made-up situations
- Piece 54 (8 instructions) is the game's turn of `l_in_reach.c` again, listed for its sum; compared in real play, 4,130 calls
- `l_bearers.c`: piece 8 whole (872). Things that bear up to four companions, set them out beside themselves when they begin (which ones, by flags of the game's record) and carry them along whenever they move; 13 of its 19 places compared in 5,757 real calls, the other 6 only with made-up situations
- `l_lane_wanderers.c`: piece 30 whole (804). Things that wander along a lane inside a box, turn about at its edges, wait out timed phases and keep their height near what they follow; 41 of its 43 places compared in 29,617 real calls, the other 2 (`0598`, `0E54`) only with made-up situations
- `l_scattered_bits.c`: piece 16 whole (930). Small things flung out from the one they follow, eased in three directions in three copies of the script, counted in the game's tally while they live; 10 of its 26 places compared in 39,044 real calls, the other 16 only with made-up situations
- `l_gliders.c`: piece 32 whole. Things that glide towards a place while keeping to what they follow, pulled along it and kept inside a box; 24 of its 25 places compared in 34,075 real calls, the other one (`0D28`) only with made-up situations
- `l_phased_easers.c`: piece 46 whole. Things that live on a cycle of pictures: from where they are in it they ease a half-word between nothing and 0x1000 in bands, keep a flag for whether what they follow is near and free, move by their pace to a floor, fling puffs and measure how far the followed one has gone; 26 of its 27 places compared in 8,400 real calls, the other one (`09C8`) only with made-up situations
- `l_height_seekers.c`: piece 22 whole. Things that follow another object and are cued by what happens to it: a tally of whether the followed one is level with them, settling and climbing when it is plain and free, an eased turn from a bearing on the stack, and a drift by a pace; 17 of its 20 places compared in 22,301 real calls, the other 3 (`0084`, `00E4`, `0320`) only with made-up situations
- `l_pursuers.c`: piece 49 whole. Things that follow another object round a cycle of pictures, in two copies of the script (one with four bands, one with a single band); 17 of its 21 places compared in 62,750 real calls, the other 4 only with made-up situations
- `l_wobblers.c`: piece 21 whole. Things that move by a place in a cycle of two halves and a series of bands: they go about their way, blend towards the places they hold, shake, and keep their pace to a limit with the sign changed at every other turn; all 26 places compared in 12,778 real calls
- `l_bouncers.c`: piece 34 whole. Things that are thrown and fall: set-up from the game's record and what they carry, being put in step with what they ride on, the fall pulled by a gravity each picture with a half-speed bounce, and the small ones' rest; 17 of its 25 places compared in 152,287 real calls, the other 8 only with made-up situations
- `l_path_walkers.c`: piece 25 whole. Things that walk along a path of waypoints kept in a table, stepping on as their height crosses the next one, easing their heading a quarter of the way, and chasing something at a pace kept to its own; 13 of its 15 places compared in 2,060 real calls, the other 2 (`0168`, `05B8`) only with made-up situations
- `l_flag_sets.c`: piece 13 whole. Sets of forty flags kept as two words that a script goes through bit by bit, asking the game for each set one; by groups of five, a thing placed from the flag's number, and a fading glow; 10 of its 14 places compared in 3,625 real calls, the other 4 only with made-up situations. Its loops too need their counters set to end (`fix=`, the words at `s7` + 0xC, 0x10, 0x1C and 0x20): so, 0 different
- `l_slow_risers.c`: piece 27 whole. Things that rise by a height the script feeds them: three bands of height (stop, set a pace, keep the flags), waits that count down each time the script comes back, a pace kept between nothing and a limit, and the lift at the end; 28 of its 30 places compared in 14,129 real calls, the other 2 (`0198`, `01C8`) only with made-up situations

One thing the original does wrong and ours repeats: where a crate changes, the authors' compiler kept a value in one word of the stack and reads it back from the next.

**How it was checked.** Every call compared in `level1s.rec` and in the 42 moments of the table: 990,091 calls, none different, and 145 of the 243 places seen. The other 98 have only been run with made-up situations, 1,600 for each stretch, without differences (that found the one mistake there was, a question read the wrong way round). The check bites: forty copies with one number changed, all forty noticed. On the N64 only that five moments run at full speed; its states were not compared with the PC's.

**How the coverage is taken.** Under `R64_NATIVE=check` (or `=1`) the trace ends with a line for each place of hand-written level code that was entered: the calls, how many were left to the original, how many differed, and now the piece's sum and the place in it. `python3 -I tools/level_coverage.py [pieces=extracted/usa] <log> ...` adds any number of such logs up (calls, differences, places of `runtime/level_natives.txt` never entered, and with `pieces=` a line per piece), and `python3 -I tools/level_coverage.py files extracted/usa` says which level files carry each piece. On 25-12-2026 the logs were of the 42 level files, 3,000 frames each of `tools/autoplay.py` (seed 1), started from the snapshots of `tools/bench.sh` at frame 6,000: 851 of the list's 1,753 places entered, 3,084,256 calls compared, none different. Then 26 level files with a pad that holds forward (up for 2,000 frames, right for 1,000, jumping and spinning at fixed beats), with natives on and not compared, to see what is entered at all; and the files where something new came up were run again under the check (`0E`, `14`, `15`, `0C`, `10`, `20`): 890 places and 3,687,248 calls compared, none different. Fourteen pieces (13, 17, 19, 25, 27, 28, 33, 35, 41, 47, 48, 49, 50, 52) were not entered by any of this: the level files that carry them have the things only far from where the pad leads, or in a boss fight (`04`, `06`). The next part goes to look for them.

**Visiting a level.** Nobody plays 42 levels to the last corner to test a program, and buttons pressed at random do not get far. But a level file says where its things are, so the hero can be sent to them: `python3 -I tools/visit_level.py`.

- *Moving the hero is not enough.* We tried: his place in memory was changed, and nothing was there. A thing comes to life when the *camera* passes the point of its path whose row of numbers names it. The hero, the camera, the square of the level and the pages in memory have to agree.
- *The game knows how to do that itself.* After losing a life it goes back to the last checkpoint, and all it needs for that is in one record: where the hero stood, the square, the camera's path and how far along. So the tool reads the level file, finds for each thing the nearest point of a camera path where it is alive, writes a record that says "the last checkpoint was there", and calls the game's own function (`80030388`) that goes back to it. From then on nothing is forced. If the hero dies there, he comes back to the same place.
- *How it is asked.* `R64_PUT=frame:address=word,word*n/...` writes words to memory before a frame, and `R64_PUT=frame:!function=argument,...` calls a function of the game, at the one place of its main loop where nothing is half done. The program walks there in the interpreter, makes the call, and puts the registers back when it returns.
- *Levels laid out in squares* (`0D`, `19`, `1F`, `21`, `27`) have no path of points: the camera hangs over the hero, and its places are worked out from the grid.
- *Which level it is.* Some of the snapshots named after a level turned out to be somewhere else: the automatic player had already left. With `enter=200` the level is asked for by its number, as the game does it, and given 200 frames to come.
- *One run for each visit*, from a snapshot. What goes wrong in one does not reach the next.

Two things went wrong first. We sent the camera to where the thing was alive for longest, which could be far from the thing, and the game wandered into memory that does not exist; the original did exactly the same, so it was the visit that was wrong, and not our code. And one such run wrote 35 GB of complaints, so now the tool stops a run after 50,000.

Some things are in no list, because another thing makes them, perhaps at the end of a long fight. For those, `made=1` asks the game's own function (`8001A42C`) for one of each kind next to the hero. That is less real than a visit: the thing lacks what its true maker would have told it. In five of these runs of 358 the game went astray, and the same five go astray in the original. One more (not counted) never ended: a thing that draws places by chance until one falls inside its box had been given no box. The original goes round there too, only its clock runs meanwhile, so its run of 500 frames comes to an end; a function by hand takes no time of the game's, and ours seems to hang.

Comparing every function by hand makes all this very slow, and here only the level code was in question. `R64_NATIVE=levels` runs everything by hand and compares only the code of the level files. It is about as quick as not comparing. It ends in the same state as `=1` (tried in one level), and it bites: with one number changed in each of two pieces, two short visits to each showed 52, 5 and 5 calls that differ.

What came out, on 25-12-2026, out of the list's 1,753 places:

| Compared in | Places | Calls | Different |
|---|---|---|---|
| the automatic player, 42 level files | 854 | 3,084,921 | 0 |
| 242 visits to listed things | 1,341 | 12,437,805 | 0 |
| both | 1,369 | 15,522,726 | 0 |
| those and 358 things made by calling the game's function | 1,432 | 20,532,788 | 0 |

Visits went to 36 of the level files. Every one of the 58 pieces has now been entered, the fourteen too. The figures in the list above are those of the third row. The held-forward pad of the paragraph before is not counted, since its logs were gone.

321 places are still only known from made-up situations. The most are in piece 43 (60 places: most of its band of distance, its waits and its list of moves), 36 (28 places, nearly all in how two of its things drift), 57 (writing a saved game: next part), 0, 53 (28 places), 40 (flyers that go along a path) and 51 (the end of the chase). Some may be unreachable, because no script of the disc asks for them; that has not been looked at.

**Checking what play does not reach.** The extra code file and the flyers came later, and random buttons hardly get to them.

- The *flyers*: 487,070 calls compared in their four level files with three different sets of buttons, none different, but only 41 of the 109 places (82 with the visits above). The rest have only been run with made-up situations, 12 for each. That found one mistake (a comparison that left out the equal case).
- The *memory card*: nobody saves in the recordings. A copy of the trace called the functions itself, every picture, over made-up cards: empty, full, not formatted, with other games' files, with one of ours spoiled in several ways, with files that end too soon. So 241 of the extra code file's 258 places were compared, none different (between those cards and play, 245). Ten copies broken on purpose, all noticed.
- A trap: the check was not asking about the places where a call *comes back*. After comparing, the translated original does the work, and it goes on by itself after each call. Now, while checking, the original is interpreted in pieces that have functions (`in_parts`, `interp.c`), and all those places are asked about.
- The other 13 places have only been run with made-up situations. There, 30 of the 258 places differ, and it says little: a function in parts trusts that a saved register still holds the constant it put there, and nonsense puts something else. With the true registers, from a real call, 29 of the 30 gave no difference; the last is one of the 13, and it differs only with a count that never gets there.

## Never left to the original: the scenery and the objects (25-12-2026)

`world.c` and `objects.c` were the first things written by hand, and for months the console carried the original of both all the same. Each could answer "not mine", and over all the levels of the disc neither did, not once in more than 700,000 calls. That it never happened in the test does not say that it cannot, so before leaving the originals out each condition had to be looked at: who sets that value, and to what? There are three ways out of such a question: write the case, show from the program that it does not exist, or show it from the disc's data.

**The scenery.** Its routine is told how to draw by six addresses in a record.

| Gives up when | What became of it |
|---|---|
| the five addresses of the effect are not one of our five sets | cannot be: only two functions of the program write them (`80011F68` and `80021E94`, both by hand already), and always the five together |
| the address that links a section to the table is not one of our three | cannot be: only `80021E94` writes it, with those three |
| the list has fewer than one entry | cannot be: the first entry is always there; the original itself would never finish such a list |

**The objects.** Each object's record carries the addresses of the functions that place it, light it and draw it, taken from tables in the program.

| Gives up when | What became of it |
|---|---|
| an address in the record is not one we know | cannot be: every entry of the six tables is known |
| the level gives no function for the fog of its own, and an object asks for it | only matters when the object brings no fog; then the original would jump to address 0. Before, ours gave up also when it did not matter |
| an object in the water, or on a mirror, glows, fades, is veiled or is a flat shape | **written**: an object's script may ask for both, although no level does |
| the same with a polished one | cannot be: asking for the shine takes the water away (`8001B7A0`) |
| the two poses to blend begin at different bytes of a word | cannot be, by the data: two frames are always of the same entry, and in each of the disc's 1,421 entries of frames all the frames begin their corners at the same byte |
| a load still on its way as the loop begins | cannot be: ours is what comes before the loop, and neither call to it has a load beside it |

The fading triangles in the water have a surprise that shows why no level has them: that routine keeps its three colours in the same three words of the scratchpad where the height of the water and the way to darken are. After the first triangle the water is as high as a colour. Ours does it too.

**On the N64.** A line of `natives.txt` with the word `scenery` names the routine, and the thirteen functions only it reaches; the objects' 58 pieces go after `drops` on the line of the list that joins them. None of them is translated there any more, `8003D2C0` included, which with 1,255 instructions was the largest function left. As the argument could still be wrong, the impossible case does not go by in silence: the program stops and says what it was asked for (`fatal`), and does not leave a hole in the picture. All this hangs from the sum of the functions' words, so the other discs and the first two games keep what they had.

**How it was checked.** The usual comparison says nothing about what play never does. So, for a while, the trace changed the records on their way in: whole objects were put in the water and on mirrors, and four of every five told to glow, fade, be veiled or be a shape. Over a stretch of five levels that made 2,296 reflections, 7,599 objects cut by the water and 1,139 on mirrors, none different from the original's. Spoiled on purpose (the distance of a corner where the water cuts, by 8), 114 of 880 came out different. Then the trace as it is, over nine moments of play: 20,459 calls of the scenery, 34,215 lists and 394,518 objects, nothing left to the original and nothing different. On the console, an address of the scenery's table changed on purpose stopped the program with its message.

**What it is worth.** 67 KB of translated code less. The program itself shrinks by only 9 KB until its functions are placed again (chapter 6, "Placed from what really happens"): each has its place in the instruction cache, and where one went a hole stays. The speed is the same, as it should be: those bodies never ran.

## Batch 26: what was left of the program in the console's build (25-12-2026)

Of the program's functions that play reaches, these were the last ones translated. What is left on the N64 is at the end.

- `n_spu_transfers.c`: the sound library's start, and what waits for the chip or for its transfers. While checking, the registers are only noted, so a wait for the chip's status works it out from what was just written.
- `n_program_start.c`: where the program begins, and its main function.
- `n_frame_wait.c`: the wait for the next picture. It is the one function by hand in which time has to pass: each turn of the loop is charged as the original's blocks are, the clock is asked at its head, and `interp_wait_turns` takes at once the turns in which nothing can happen, as before. While checking no time passes, so each turn is compared as if it were a call.
- `n_music_timer.c`: which timer drives the music player, how fast, and what the timer calls.
- `n_graphics_ports.c`: reading a picture back (`8004E01C`). While checking, ours really asks the chip: the original asks again after it, and starts the queue anew.
- `n_heap.c`, `n_page_wait.c`, `n_object_turn.c`: three beginnings that fall into a function done already.
- `n_script.c`: no instruction of a script goes to translated code any more. The last case was a script with 1,000 instructions and no pause: ours handed one over so that the clock was asked. Now it asks the clock itself, by the block that the "do nothing" instruction is, and the time of that block is charged. No recording gets to 1,000, so it was tried with the limit at 5: the clock was asked 237,021 times in the recorded game, which drew the same number of polygons and ran the same number of script instructions.

**Left out of the N64.** The script interpreter's 11 functions have only their ways in ("drops" on its line of `natives.txt`). The disc's and the controllers' libraries are answered a level higher (`n_cd.c`, `n_hw.c`), and 104 of their functions are reached only from inside them: on the `cd` and `hw` lines, "drops" leaves them out, unless the build has the drive (`DRIVE=1`) or the controllers' port (`HW=1`). Fifty functions whose C always answers "done" had never been marked `whole`; now they are. If something did get to one of these, the interpreter would run it: slower, but right.

**Compared.** The recorded game from the start, 0 different; the places it does not reach (time-outs, other speeds of the music, the picture read back) with made-up registers, 0 different where the constants the function keeps in registers were given. On the N64 it has only been built, not run.

**What is left translated**, 192 functions and 80 KB of the 183 KB before:

| What | Functions | Bytes |
|---|---|---|
| Doors to the kernel and other pieces of six instructions or fewer that play uses | 43 | 4,828 |
| The same, never seen running | 41 | 4,536 |
| Longer ones never seen running, that nothing calls | 67 | 27,612 |
| Longer ones never seen running, that something calls | 26 | 21,472 |
| By hand, but ours may still leave a call to the original | 11 | 15,324 |
| By hand, but not on the N64 (`pc`), with `800454D4` | 4 | 6,152 |

## Batch 27: nothing translated left in the console's build (25-12-2026)

Of the 192 functions that batch 26 left, every one but the four that `pc` keeps: 193 functions, 5,469 instructions (counted again one by one there were 202, with 81 KB; five of them were not code). The console's build now carries 4 translated functions of the program, 6 KB.

**What a door is.** A game does not know where the functions of the console's own program, the kernel, are. It jumps to one of three fixed addresses (`0xA0`, `0xB0`, `0xC0`) with a number in register `t1`, and what is there looks the number up in a table. So the maker's library has a piece of three instructions for each function of the kernel that it uses: the address in `t2`, the number in `t1`, the jump. The return address is still the caller's, so the kernel goes back to it directly. There are 55 in this program, nearly all in the place of a C function: copy a string, clear memory, open a file.

They are one line of `natives.txt`, with the word `doors`, and one table in `n_kernel_doors.c`. On the console every door is the same C function told a different address: it charges the time of the three instructions, puts the two registers as the original does and calls `bios.c`, which has always been our kernel. A neighbour that calls a door with `CALL` notices nothing. To compare one, the check stops the original at the kernel's address and not after it: what is behind has to be done only once (`interp_before_kernel`).

**The other files.**

- `n_kernel_pads.c`: the controllers read by the kernel itself, an older way that this game does not use, and the three patches to the kernel's code that go with it.
- `n_graphics_waits.c`: the graphics library's calls that wait for the chip, and the queue it keeps when the chip is busy. In our runtime it never is, so no session has run them.
- `n_graphics_spare.c`, `n_sound_spare.c`: the rest of those two libraries: the maker's linker brought them, and the game does not call them.
- `n_odd_jobs_6.c`: small functions of the game's own that nothing calls: a name from its number, a place in a list.
- `n_plan_boxes.c`: a box that is turned, on the plan of what is solid (`8002DA74`, 671 instructions). The box is cut at up to three heights, each cut is filled as a polygon and its outline stamped with the hero's thickness. No session has met one.
- A few more went to the file of their neighbours: `n_irq_library.c`, `n_irq_handlers.c`, `n_spu_transfers.c`, `n_spu_pitch.c`, `n_music_voices.c`, `n_cd_library.c`, `n_program_start.c`, `n_small_loops.c`.

**The eleven that could still leave a call.** Four are now in parts, and make the game's own calls when the short way is not enough: `find_entry`, `animation_frames` and `object_frame` (an entry not looked up yet, or not in memory) and `script_jump_to` (the jump that does happen). `voices_told` has the thing it lacked, a pitch told as a note. The other cases cannot happen, and the console stops with a message there, `NOT_OURS` in `r64.h` (on the PC the original does them): an object with an order of turns that the game's own table does not have, a camera that makes things larger, a sound library that was not started, no memory left for the stars.

**Data, not code.** Five pieces that the analysis had taken for functions are a text, a version number, two tables, and twelve instructions that are never run where they are but copied over the kernel's. A line with the word `data` says so.

**Mistakes found on the way.** `chip_level_set` (`80059190`) reached the sound chip's register the short way, which is right on the PC and stops the console. `track_resumed` answered 0x100 and not -3 for a track stopped for good. Both were there before; nobody had been seen calling the first, nor reading the answer of the second.

**Compared.** The recorded game from the start: 41 of the 182 entries in `natives.txt` were called, 0 different. The other 141 have only been compared in made-up situations. For those, one with plain nonsense says little: `fix=` of `tools/fuzz_natives.py` now also works for the program's functions (up to forty words or registers, each with a few values), and with sensible values it found a real mistake that nonsense had let through, a table written from its start and not from the first voice asked for. The turned box got 200 situations with sensible boxes and matrices, and all its eight ways back were reached. What still differs is nonsense that writes over itself, the bit of the graphics chip's status that changes every time it is read, and transfers that the check only notes and the original really makes. On the console, two moments of play (`tools/bench.sh play 03`) run at the same speed as before; the spare functions have never run there.

**The last four.** `800452A0` with `800454D4`, `8002EC2C` and `8003B874` had long been written, but were kept out of the console's build (`pc`) because once they had measured the same or up to 2% slower than the translation. That was a comparison of where things fell in the caches as much as of the code, and since then everything around them has changed: they are in, and the console's build has no translated function left. What `f_` functions its map still shows are the ways in to ours: they charge the time of the first block and call the C.

## Batch 28: one way in for all of ours, on the N64 (25-12-2026)

With batch 27 nothing translated was left in the console's build, but the translator went on writing a C function for each of the game's, 1,228 of them, that only charged the time of its first block and called ours. This is what they were, and what stood beside them:

| What | How many | Bytes before | Bytes now |
|---|---|---|---|
| In parts: calls ours, or sends a return to the place it comes back to | 402 | 61,460 | 0 |
| Whole: charges the first block, calls ours | 359 | 45,952 | 3,024 (189 of them) |
| Left out: says "that is for the interpreter" | 389 | 21,848 | 144 |
| The kernel's doors, the disc's and controllers' libraries, the script interpreter, the scenery | 78 | 4,272 | 828 (with a few whole ones) |
| The map of the program: for each instruction, how long its block is and in which function | | 239,187 | 0 |
| The list of those functions | | 4,912 | 0 |
| The new table, in four lists, and the code that reads it | | | 17,000, about |

The surprise is the map. It was twice the functions, and nobody had looked at it, because it is not code: three bytes for every instruction of the game, 80,000 of them, although only some 2,300 are places where ours can be entered.

**The table.** The game keeps addresses of its functions in its own memory (what to call when something happens, tables, records), so there has to be a way from an address to ours. `tools/recomp_ways.py` writes one word for each place where ours can be entered: the starts, and the places where the calls of a function in parts come back. The word says how many instructions the block there has, through which register ours returns, whether it is a start, and which of ours it is. The words are in order, and a second list says where in the table each stretch of 64 instructions begins, so finding one is reading two or three words. `way_take` does what each generated function did, once for all.

**What ours call by name.** `CALL(800142B4, ...)` is a plain C call to `f_800142B4`. For a function in parts that way in did nothing at all, so now the name is another name of ours, given by the linker (`recomp_ways.ld`): the call goes straight to the C. For a whole one it is four instructions that go to `whole_called` with the function and the length of its first block. The linker leaves out those that nobody calls. The name of ours had to win over `f_...` in the profilers (`misses.py`, `n64prof.py`), which had begun to show the second one.

**The time is the same.** What is charged at each place has not changed, nor when the clock is asked, except in what the interpreter runs: it now charges the program's own code one instruction at a time, as it does with any code without a map. The sum of the whole machine every 60 frames (`-DSHOW_STATE`) is the same in the ROM before and after, 21 sums in 21, over three moments of play: `play`, `0D` and `18:3960`.

**Left out: what nothing reaches.** `tools/reach.py` finds 174 functions that nothing in the game gets to; 84 of them had been written by hand. A line of `natives.txt` with the word `spare` names them: their C is no longer in the ROM (16 KB). If the game did enter one, the console stops and says which and from where. The other places without a way in are the middles and the pieces that only the originals jumped to. There the interpreter goes on being the answer, as it was, but no longer in silence: "the program's own code is interpreted from...".

That line told something at once. When a sound comes to its end, `n_sound_voices.c` leaves the rest of the turn to the original (`leave_it`, at `800347F8`), and a ROM that starts from a snapshot does so in its first second, every time. From power-on it did not happen once in the 17,000 frames of `level1s.rec`, nor did anything else of the program get interpreted. It was right, and small, and the next one to finish: batch 29, below.

**The pieces of level code** had the same trouble: each began with a table as long as the piece, two bytes for each instruction, and a jump for each way in. But the same function of ours does many places that follow each other, so a few comparisons are enough. The 58 pieces went from 382 to 253 KB. The room where they take turns had 208 KB; it is 104 now, and still no two pieces of the same level share a place. (It could have been 144 KB before this: nobody had asked again since the pieces were by hand.) The places remembered by `level_find` went from 2,048 to 512, 30 KB.

| | Before | After |
|---|---|---|
| Program and its constants, bytes | 1,335,276 | 992,500 |
| Memory left, in four of the six moments below | 1,287 KB | 1,799 KB |
| The same in `1B` and `18` | 391 and 802 KB | 903 and 1,314 KB |

Mean and worst second, ms per 60 frames, and of them the game's own work (`ms: game`):

| Moment | Before | After | Game, before | Game, after |
|---|---|---|---|---|
| `play` | 1,003, 1,037 | 1,003, 1,038 | 639 | 659 |
| `03` | 1,002, 1,014 | 1,002, 1,013 | 675 | 687 |
| `10` | 1,003, 1,014 | 1,003, 1,014 | 759 | 775 |
| `0D` | 1,004, 1,021 | 1,003, 1,021 | 544 | 558 |
| `1B:3600` | 1,032, 1,218 | 1,030, 1,196 | 641 | 655 |
| `18:3960` | 1,050, 1,376 | 1,049, 1,365 | 684 | 691 |

The game's part is 1 to 3% slower, and the profile of `play` says that it is the instruction cache: 149 ms waiting for code before, 177 after, while what is spent running went from 461 to 449. The functions keep the places worked out for the program as it was (chapter 6, "Placed from what really happens"), with holes where 156 of the old ways in had theirs, and the new code has none of its own but four places borrowed by hand. It has to be measured again after `tools/cachetrace/again.sh`.

**What was not done.**

- **Calling a whole one with no way in at all**, without charging its block. `whole_called` is 2.4 ms of a second in level 1, most of it a cache miss that a better place may cure. For that, the clock would be asked less often and the console would go another way than the PC's `FEW` build, the one its states are compared with.
- **The first try at the table was slower**: it charged every start by `block_enter`, which looks the address up a second time. Starts are nearly all there is, so they are charged from the word already in hand.
- **The interpreter stays**, 5.6 KB: a snapshot taken in the middle of the original needs it (batch 29), and so does a piece of level code whose place is taken by another one still running. The exceptions that finish a load or store at an odd address (`guest_fault`) stay too, for ours that run in the pieces' room.

**Only there.** All this hangs from `R64_ALL_OURS`, which `n64/Makefile` sets for the USA disc without the drive nor the controllers' port. With `DRIVE=1` or `HW=1`, and for the other discs and games, the generated functions and their map are as they were. The PC's generated code is the same, byte for byte.

## Batch 29: the last ways out (25-12-2026)

A function in parts could still say "from here on, the original" (`leave_it`), and on the N64 that means the interpreter. Five places did it on purpose. Looking for more of the same found two others.

| Where | What was left | What became of it |
|---|---|---|
| `n_sound_voices.c`, `8003455C` | a sound on its way in | **written** |
| `n_sound_voices.c`, `800347F8` | a sound that has ended | **written** |
| `n_level_begin.c`, `800210FC` | a level made for another version of the program: the original jumps to itself for ever | **written**: the place is on the list, and ours answers it with the same address. Time passes and interrupts come in, as in the original |
| `n_object_sweep.c`, `8002B394` | a box for 0 pictures: a division by 0, where the original stops the machine | cannot be: only `n_floor_probe.c` asks, and always for 8. If it were, the program stops and says so |
| `n_plan.c`, `8002F710` | a grid of walls whose cells measure 0: the same division | only a broken level could have one: it stops and says so |
| `l_card_errands.c`, `80071450` | a wait of the extra code file | **written**, although nobody calls it |
| `l_phased_easers.c`, `0B80` and `0D2C` of piece 46 | seven instructions that were still translated: two ways back to the script | **written** |

**How a sound comes in.** A sound that starts goes through three states. First its page is asked for, picture after picture, until it is in memory. Then the page has to go from there to the memory of the sound chip, by the game's own queue: the voice puts its page in it and looks again at the next picture. When it is there, the chip is told where it begins, and the sound starts after as many pictures as it was asked to wait. A sound that ends is let go, or, if another was to follow it, that one takes its place; it may have to go through the three states itself, so that road goes back to the beginning of the same voice's turn.

**A wait written the wrong way round.** The one in the extra code file was to let some ticks of a clock go by. It takes the start minus the present, when the clock counts up: at the first tick the difference is an enormous number, and any wait is over. Ours had been described as a wait of so many pictures, by reading it quickly; the first version by hand had the subtraction the way one would expect, and the comparison with the original said no. A loop in which time has to pass is now written with `TURN`, in `parts.h`; before, only `n_frame_wait.c` had it.

**What else could be a way out, and is not.**

- *A call that comes back to a place that is not on the list.* The `default` of every switch leaves the rest to the original, so a place forgotten in `natives.txt` would be a way out that nobody sees. `tools/comesback.py` puts each file through the compiler's preprocessor and compares: 497 functions, 1,713 places, none missing. It also names whoever uses `leave_it` on purpose: nobody.
- *The script interpreter handing over an instruction.* On the N64 only an instruction that does not exist, or a table of instructions that is not the program's, would get there. Now it stops with a message.
- *`NOT_OURS`*: it already stopped with a message on the N64.
- *The disc's and the controllers' libraries.* Twelve functions of them are called by name from ours and are not in the ROM. Those that call them are only reached from inside the same libraries, which are answered a level higher (batch 26).

**Compared.** With `R64_NATIVE=check` over `level1s.rec`, every call and every place of return, 0 different: the turn of the sounds 8,335 times, coming back from the page looked up 45 and 124, from the following sound 31, from letting one go 511; the box 1,718. From the snapshots of levels `0C`, `10` and `1B`, 1,200 frames each, 0 different; the plan of the walls ran there, 1,263 times. The compiler's own count of lines (`gcov`) said which branches no game had entered: a sound that is in the chip's memory already when its page is asked for, a record in another state, a wait of several pictures, and a following sound that is ready at once. Those were entered with made-up registers and memory, 420 situations from the start of the function and from its places of return, 0 different in the 418 that ended (two went on for too long). The endless loop: 40 situations, and 189,937 turns in one picture, as many as the original's two instructions make of its 380,000. The divisions by 0: both stop, ours with its message. The wait: 60 situations, 0 different. The two ways back to the script: 4 situations each, 0 different.

**In the ROM.** From power-on, `level1s.rec` whole (17,000 frames, in ares): the line "the program's own code is interpreted from..." does not appear, and neither does it from the snapshot of `10`. From the one of `play` it still does, once, before the first picture: that snapshot is of 21-12-2026, taken with the original's wait for the picture running, and it begins in the middle of it (`8004B464`), a place where ours never is. From a snapshot of the same frame made again now, nothing. (It is another moment of the game, because ours take no time: its figures are not to be compared with the old one's.) The speed is the same: `play` 1,003 ms of mean and 1,037 the worst second, `10` 1,003 and 1,013, with 1,799 KB left in both.
## Batch 30: which functions nobody uses (25-12-2026)

With every function by hand there is one question left before tidying up: which of them does the game really use? The recordings answer only half of it. A function that ran is used; one that never ran may be useless, or may be waiting for something no recording has done. So the answer has to come from the code.

**The idea.** Start where the program starts and mark that function. Mark every function it names, and every one that those name, until nothing new comes up. What is left without a mark cannot be reached. (It is what a linker does when it throws away unused code, and a memory cleaner in other languages.) The work is all in the word "names", because a program can name a function in many ways. `tools/reach.py` follows these:

| Way | How it is followed |
|---|---|
| A call, a jump, or running on into the next function | It is written in the instruction |
| An address built in two halves and kept for later | The constants are followed from register to register through the function, also when two ways meet or an index is added |
| A table of addresses in the program's data | It counts if something reached names the table |
| A table whose address is itself in a variable (the graphics library keeps one with the chip's functions) | If all that is done with it is reading fixed places, only those places count |
| The machine code inside the scripts of all 42 level files, and any word there that is a function's address | Every object of every file is read |
| The extra code file, which has the memory card and the small films | Its functions are followed one by one, like the program's |
| An instruction of the scripts, or an event in a tune, for which the program has a function | All scripts and all 90 tunes are read, to see which are there at all |

The last one is worth an example. The maker's music player has a function for each controller of a MIDI file: the pan, the pedal, the reverb, a change of tempo... The program names them all, so by the code alone all are used. But the tunes on this disc have only notes, instruments, pitch bends, the volume and the marks of a loop. Nobody will ever call the pedal's.

**Does the tool make mistakes?** It has a test of its own: 892 functions have been seen running (a recorded game, a sweep of the 42 level files, and logs of visits to the objects in them), and none may come out as unreachable. The first version called six of them that. The extra code file had been read 0xB4 bytes away from its place, and a jump table was missed because its address is made whole before adding the index. Now it is 0 of 892. (While this was being written a log showed one more running, the change of tempo. In that run a test had made an object appear where the game never makes it; the run also read 12 times from where there is no memory, and most likely the player of tunes was reading what is no tune. Such runs do not count: the tool passes over them.) That does not prove the rest: a mistake about a function that has never run would not show there. What could still escape is a jump to an address that is worked out. There are 377 jumps and calls through a register in what is reached. In 15 of them the address is a place in the code plus an index: they are unrolled loops of the tree, the lists and the drawing, which land on pieces of their own. The others take the address from memory, and what is in memory comes from the tables and constants above.

**The answer**, for the 1,223 functions that are code:

| Group | Functions | With C of their own |
|---|---|---|
| Seen running | 818 | 619 |
| 1. Nothing gets to them. For 40 of these, because no tune or script asks | 156 | 144 |
| 2. Only through what is closed on the N64: the disc's and controllers' libraries (119), and the demo of another game | 136 | 67 |
| 3. Reached, and never seen running | 99 | 29 |
| 4. Not known | 14 | 12 |

(Those "with no C of their own" are the cases of a jump table, or pieces, that belong to the C of another. Some functions of the libraries in group 2 do run on the PC, which has a drive.)

**What a player would have to do for group 3.** This is what is worth playing before saying that all is tried:

- With sticks, not the plain controller: walk on the squares of a level where the game helps with the way (`eased_step`).
- Leave the ground without a jump, by an edge or because something throws the hero, and steer in the air (`hero_push_from_pad`, `way_from_camera`; ours is inside `n_movement.c`).
- Memory card: format one, and erase a file.
- A small film shown on the whole screen (levels 02 and 3C have the player of films).
- So many objects at once that there is no free place for a new one, and an old one has to go (`node_removed_for_good`).
- The options: the sound that `switch_put_to_one` chooses, which we take to be stereo or mono.
- Music taken back to where it was after another track has taken its turn, with a wait still to go (`track_levels_restored`, `track_wait_stopped`), a sound that slides in pitch (`pitch_gap_rate`), a voice let go while it is held, and a reverb that clears its memory (`sound_block_sent`).
- Levels 0C and 10: a script there has an instruction whose function does nothing. Two more, 40 and 48, are in the scripts of every level, in branches not taken so far (`script_property_push`, `script_nothing`), and one asks the objects nearby (`script_routine_started`).
- Nothing a player can do: a read that fails (`number_text`, `slot_made_loading`), a graphics chip that is busy or does not answer (`queue_taken_up`, `wait_given_up`), the program ending with an error.

**Group 4** is named by code that runs, but we have not found what makes that way be taken: a starting place of its own (`play_set_up` and three more), a tempo that changes little by little (its two flags are set nowhere), one tune after another, the player's clock at half speed, an instrument that is noise, a bank of instruments without its size. They stay.

The list by function, with who names each, is made from your own files:

```sh
python3 -I tools/reach.py extracted/usa/SCUS_942.44 extracted/usa played=<file.cov> logs=<folder> out=build/reach.txt
python3 -I tools/reach.py extracted/usa/SCUS_942.44 extracted/usa who=80020184      # who names one
```

`played=` is the `.cov` that `tools/sweep.py` keeps and `logs=` the output of runs with `R64_NATIVE=check`; without them groups 3 and "seen running" are one.

**Left out of the N64.** Of groups 1 and 2, the 72 with C of their own that were still in the ROM went to the line `spare` of `natives.txt`, which had 84 and now has 156. (The libraries of the disc and the controllers were already out, on their own lines. Five that ran on the PC, all called by those libraries, stay: they are one instruction or a door to the kernel.) What this means is as in "Batch 28": the C is not in the ROM, and should the game enter one, the console stops and says which and from where. The PC keeps them all, and no source is gone.

| | Before | After |
|---|---|---|
| Program (`.text` and `.rodata`), bytes | 980,112 | 967,272 |
| Memory left, in `play` and `10` | 1,799 KB | 1,799 KB |

So it is 12.5 KB less in the ROM, and no memory yet: the console's copy of the PSX's memory begins at a multiple of 64 KB, and what is saved before it only counts when it adds up to the next step. The two moments run as before (1,003 ms of mean in both, 1,037 and 1,014 the worst). The gain is small because the unused code is: what is unused is mostly short.

Something else is worth more, and is not done. Many functions are named only by others that ours do in one go (`hero_push_from_pad` above is one), so on the console nobody calls them although they are in use in the original. They cannot go while any function of ours may leave the rest of its work to the original (`leave_it`), because the original does call them.

## The other two discs (27-12-2026)

Everything above was written for the USA disc, with its addresses in the C. The European and Japanese discs hold very nearly the same program, moved a little: a few instructions more in one function push all that follow. Writing it three times would be absurd, and so would an `if` at each address. So:

1. **`tools/otherdisc.py` lines the two programs up**, function by function, by what their instructions are when the addresses are left out. The answer is a table: this place of the USA program is that one of the other.
2. **`tools/handfor.py` makes a copy of our C** with each address changed for its twin, under `build/<disc>/hand/`, and lists like `natives.txt` with that disc's sums. The copies are made again when the source changes and are never committed.
3. **What really differs is in the source**, once, with names from `runtime/disc.h`: `A_SECOND` is 30 pictures or 25, `TALL` 216 lines or 256. `runtime/natives_discs.txt` has the functions that were read on the other disc and settled that way, with the sum of the original they were read against.

For Europe that was 56 functions, nearly all because of 25 pictures a second and 256 lines: speeds, waits, where the middle of the screen is. A few do more: both later discs keep longer lists of which pages are in memory, and add up each page that comes from the disc, to ask for it again if it came wrong. The console does not add them up. A cartridge does not misread, and pages whose recordings stay in the cartridge would never give the sum that is written in them: the first European ROM asked for the same page for ever.

**An address must look like one.** The tool changes what is written whole, `0x80019AAC`. Our C also had addresses made in two parts, as the original makes them (`0x80020000 - 0x6554`), and names with an address inside (`f_80035D08`). Those stayed as in the USA, and none of the comparisons saw the first: twelve levels with 0 different, and then level `10` jumped into the middle of a table. A comparison starts each function from the original's memory and registers and throws ours away after; an address that ours hands over to be called later is never called. So a second kind of test was needed, and is cheap: **ours alone, every level file, to the end**. The files of a disc that stop are the ones to look at.

**Two games, one address.** `natives.txt` also has the first two games' functions, and one of them begins where one of the third's does. The translator kept one line for each address, the last. So one function of the USA disc was quietly translated again, and the table of the ways in to ours ("Batch 28") was not written, because it is only written when nothing is left; the build went on with the one of two days before. Now an address may have several lines, the sum says which, and the tool says what is missing.

What came out, with Spanish alone in the pack and all 256 lines drawn (chapter 15), milliseconds for 60 frames, which at 50 a second should be 1,200:

| Level file, from frame 6,000 | Mean | Work alone |
|---|---|---|
| `03` | 1,199 | 777 |
| `10` | 1,203 | 806 |
| `1D` | 1,203 | 795 |
| `17` | 1,203 | 748 |
| `26` | 1,197 | 658 |
| `12` | 1,200 | 636 |
| `1F` | 1,198 | 594 |
| `19` | 1,202 | 570 |
| `0C` | 1,203 | 546 |
| `25` | 1,203 | 458 |

`02` and `0A` were leaving the level in those seconds, and loading (1,296 and 1,300; work 538 and 566). The author had guessed it: with 50 pictures to make where the others have 60, there is more room in each, and here a third of the time is free. 1,801 KB of memory are left.

The code of the level files was not all by hand yet: 217 stretches served as they were and 157 did not ("The level files' code on the other two discs", below). Not checked: a person playing it, a PAL console, and the other four languages on the N64.

To time the other discs: `REGION=eur PACK=$PWD/build/eur/es.pack sh tools/bench.sh 03 10`.

### Japan

The same road, and shorter: 60 pictures a second and 216 lines, as in the USA, so only some 20 functions needed reading. Twelve level files compared with the original have 0 different, and with ours alone every level file goes to the end. (The numbers `08`, `09`, `2B` to `39`, `3E` and `3F` are not levels on this disc: of the four tried, the original stops at the same place.) Then the ROM showed a black screen, and there were four lessons in getting past it.

**What nobody uses is a fact about one disc.** "Batch 30" found the functions that the USA game never gets to, and the N64 goes without them. Two of the music player's, one that changes how a track's instrument sounds and one that sets the tempo, are in that list because no tune on the USA disc asks for it. On the Japanese disc one does, and as soon as the game starts. So `runtime/natives_discs.txt` has a new word, `used`: these, spare over there, are wanted here. `tools/reach.py` now reads the other discs, their tunes included, and its last line says whether something spare is reached; it must say "none".

**The letters that were not there.** The menus came out with no text. The Japanese alphabet is 16 rows of picture at the very bottom of video memory, rows 240 to 255. The console does not keep what is brought there on the USA disc, because nothing is ever drawn from it. For this disc it does, 32 KB (`GPU_KEPT` in `runtime/r64.h`).

**A square of rubbish on the sign that says "saving"** came of that, and of an older mistake which the USA ROM had too. Chapter 6, "A counter that came round".

**The third line of the title.** On this disc it says "extras" and leaves the game for one of two other programs: a player with four trailers, 64 MB of film, and a menu that copies little programs to the PSX's pocket memory card, the one with a screen and buttons. Neither is the game, neither would fit, and the second has nothing to do on an N64. They are left out, as the bundled demo of another game is on the other discs, and the line opens our page of options, in Japanese (chapter 15).

And a trap of our own making: **one build folder, two discs.** A tool called with `REGION=jpn` compiled into the folder of the USA one, and the next USA ROM, half of each, did not start. The figures had not noticed, because they are taken from snapshots, well past the start. Now each folder remembers its disc and refuses another, and `tools/verify.sh` starts the ROM of each disc from power-on and runs 900 frames.

Milliseconds for 60 frames; full speed is 1,000. The last column is what the drawing chip would take on a console (chapter 6, "And the chip that paints"):

| Level file, from frame 6,000 | Mean | Work alone | Drawing chip |
|---|---|---|---|
| `03` | 1,001 | 686 | 441 |
| `10` | 1,002 | 841 | 510 |
| `1D` | 1,007 | 759 | 545 |
| `17` | 1,006 | 813 | 432 |
| `26` | 998 | 554 | 358 |
| `12` | 998 | 652 | 427 |
| `1F` | 998 | 718 | 399 |
| `19` | 1,005 | 578 | 360 |

1,817 KB of memory are left. Not checked: a person playing it, and the sound by ear.

### The level files' code on the other two discs (31-12-2026)

A level file brings code of its own, and ours for the USA disc is 370 functions made of 1,854 stretches. On the other discs 157 (Europe) and 37 (Japan) of those functions did not match the original, so the compiler's translation went in their place. Now none is left in Europe. In Japan two are, only because that disc has nothing like them.

**Moved, but the same.** The first surprise was how many had not changed at all. The code of one creature is a piece, and a stretch is known by its distance from the piece's start. Put two instructions in the first function, and all that follow are 8 bytes farther on. That matters because ours ends by saying where the creature's script goes on, as one of those distances. So `tools/handfor.py` now writes, after a function's places in that disc's `level_natives.txt`, where the piece moves and by how much (`moved 214:8 5A0:-4`), and `tools/recomp_levels.py` makes a small wrapper around ours: the place is turned into the USA one on the way in, and the way out is turned back. Our C goes on speaking only of the USA disc.

**What a slower television changes.** Europe shows 25 pictures a second where the USA has 30, and whoever adapted the game went through every creature by hand:

- A speed is multiplied by 6/5, a wait by 5/6. 30 pictures of waiting become 25. In our C, `PAL(30, 25)`.
- What gets nearer to something by a part of the way in each picture gets a larger part.
- **The animations are shorter.** One of 16 pictures has 13 on the European disc. Counters that went round with a mask, `& 0xFFF`, cannot any more, because 13 is not a power of two. So the original divides, `% 0xD00`, and there the code is truly another.

`tools/handfor.py` says from which instruction a function differs. Someone reads that, writes the number in our C, and adds a line to `runtime/natives_discs.txt`: the disc, the piece, the sum of what was read there, `level`, and the name. If the original is not the one that was read, the sum does not match and ours is not used. When the same instructions are twice in a piece, the tool can line up the wrong copies; `8C=A0` at the end of the line says that what is at `8C` here is at `A0` there.

**Saving and loading** is the part both later discs changed. They keep a longer list of the pages in memory, so each saved game is 4 bytes longer, its mark is a 7 and not a 6, and all that comes after moves. The European file has one icon where the others have three. On the Japanese disc the two functions that turn plain letters into the card's wide ones and back are not needed, and do not exist: titles stay as they are in the files, and the game's own is written ready made. There the way out to another program takes a number, because it has two to choose from.

**How it is checked.** `tools/fuzz_natives.py` with `levels=` makes up a creature, its surroundings and its registers at random, runs the original and ours from the same start, and compares all the memory. It goes through every place of every piece, also those that play never reaches, in half a minute for each round. Out of the 1,854 stretches in Europe and the 1,824 in Japan none differs but one, and that one only when a creature is of a kind that does not exist.

Nonsense is no good for the memory card: its functions wait, call one another and trust what they put in a register before. So `tools/visit_card.py` makes eleven cards (a new one, one of ours, ours spoiled in five ways, one with other games' files, a full one, one that is not formatted) and has the game look for its games, write them, format the card and write again, comparing at each call. 0 different on both discs. The first time, two registers of the Japanese card reader were not as the original leaves them.

**An address in two parts, again.** Running those cards showed something else, in the part that was done days ago: on the Japanese disc our memory allocator wrote in a place where the original writes nothing. It kept two of its words at "the record, and 0x128 more". On that disc those two are 8 bytes farther from the rest, so ours used what lies before. It worked, since it always used the same wrong place, and nobody had looked at the first twenty pictures with the comparison on. Now both are written whole. A search for all the other sums of that kind, with the table of what is where on each disc, found no more.

**And in play:** the 42 level files of each disc, 7,000 frames of the automatic player in each, with the level code compared (`R64_NATIVE=levels`). Europe: 954 places, 4.6 million calls. Japan: 1,050 and 5.0 million. All get to the end, 0 different.

**What it is worth on the console:** memory more than time, because the compiler's translation was already quick enough. The pieces are shorter, so the room they take turns in goes from 192 KB to the USA disc's 104. With the Expansion Pak, eight seconds from frame 6,000 (ms; full speed is 1,000 in Japan and 1,200 in Europe; the changes of level that fall there left out):

| Level file | Japan, mean | work alone | Europe, mean | work alone |
|---|---|---|---|---|
| `03` | 1,001 | 622 | 1,201 | 718 |
| `04` | 1,003 | 528 | 1,200 | 517 |
| `10` | 1,003 | 776 | 1,206 | 752 |
| `1D` | 1,003 | 698 | 1,203 | 749 |
| `2A` | 1,003 | 458 | 1,206 | 560 |

1,844 KB of memory are left in Europe.
