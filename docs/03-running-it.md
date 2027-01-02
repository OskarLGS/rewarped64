# 3. Running it

This chapter describes the runtime in `runtime/`: the part that stands in for the PSX so the original program can run somewhere else. At this stage the whole program runs in an interpreter, draws into our own video memory and shows it in a window on PC. Sound comes out of our own sound chip. The point is to learn what the game asks of the machine, and to answer it.

## The design: recompiled code plus an interpreter

The plan is a hybrid:

- **Recompiled C** for the bulk of the program: each original function becomes a C function. This is fast and portable ([chapter 4](04-translating-to-c.md)).
- **An interpreter**: the exact reference everything else is checked against, and the fallback for any code the translator did not find. Chapter 4 ends with it having nothing left to run in the recorded sessions.

The interpreter is needed anyway, so it was written first. It has two more uses: it shows how far the game boots with each piece we add, and later it will be the reference the recompiled code is compared against, function by function.

## The interpreter (`interp.c`)

It keeps the 32 registers and the multiply/divide results in a `Cpu` structure and runs a loop: fetch a word, decode it, act. Two details are worth explaining.

**Delay slots** are handled with two program counters. `pc` is the instruction to run now and `npc` the one after it. A branch does not change `pc`; it changes `npc`. So the instruction after the branch still runs, and then execution moves to the target.

**Memory** goes through a handful of functions. The PSX maps the same 2 MB of RAM at three addresses (`0x00000000`, `0x80000000`, `0xA0000000`), so the top bits are masked off. The 1 KB scratchpad is a second small array. Everything else is a hardware register and is passed to `hw.c`.

One simplification, on purpose: no arithmetic overflow traps. Compiled code does not rely on them, and a check (see "Known gaps") finds no overflow in the recorded sessions. The load delay is imitated.

## Replacing the BIOS (`bios.c`)

The console's BIOS is not used and not needed. The game reaches it in two ways, and both are intercepted.

**Function calls.** The program jumps to address `0xA0`, `0xB0` or `0xC0` with a function number in register `t1`. When the interpreter sees one of those addresses it calls `bios_call` instead, which does the job in C (`memcpy`, `printf`, controller setup…) and returns to the caller. Calls that are not implemented are logged once, which is how the list of missing ones gets written.

**Interrupts.** This is the subtle part. On the console, an interrupt makes the BIOS save every register, look for a handler and resume the program afterwards. The game's libraries hook into that with two BIOS calls: `setjmp`, which records a place in the code, and `HookEntryInt`, which tells the BIOS to jump there whenever an interrupt arrives. The library's own dispatcher then looks at which device asked, calls the right callback and finishes with `ReturnFromException`.

The replacement does the same three steps:

1. An enabled interrupt is waiting, so save the whole `Cpu` structure and switch interrupts off.
2. Jump to the recorded place, as `longjmp` would.
3. On `ReturnFromException`, restore the saved registers and continue where the program was interrupted.

**Events** are the kernel's way of saying "this finished" or "this happened". A driver opens an event, the game polls it or attaches a function to it, and something delivers it. They are a small table in `bios.c`. Timer interrupts are delivered this way: the kernel acknowledges the interrupt itself and calls the function the program attached.

**Handler chains.** A program can also queue its own handlers with the kernel (`SysEnqIntRP`). Each has a "is this interrupt mine?" function and a "handle it" function. The kernel offers every interrupt to them before it jumps to the hooked place. This game queues one for the controller port.

**The kernel has its own stack.** Everything the kernel calls runs on a stack that belongs to the kernel, never on the interrupted program's. This matters more than it seems; see the bugs below.

## Hardware registers (`hw.c`)

- **Interrupt controller.** A status word with one bit per device and a mask. `hw_raise(bit)` sets a status bit; if the mask allows it, the interpreter delivers an interrupt.
- **Time.** Inside the emulated machine, time is not a real clock: a "frame" is a fixed number of instructions, after which the vertical-blank interrupt is raised. Timer 2, which the game uses as its own clock, is scaled the same way. (The window front end paces those frames against real time.)
- **DMA.** Block transfers between memory and a device. Two are implemented: reading from the CD, and building an empty *ordering table*, the linked list the graphics chip walks to draw a frame. A finished transfer raises its own interrupt.
- **Sound chip.** Early on this was a placeholder that remembered writes and answered "ready"; it is now replaced by `spu.c` (see *The sound chip* below).

## The controller port (`pad.c`)

Controllers and memory cards share a serial line. The program selects a slot and exchanges bytes one at a time; after each byte the device pulses an "acknowledge" line that the program sees as an interrupt. The first byte says who is addressed: the controller or the card. `pad.c` answers as a standard digital controller and as a memory card, both in slot 1. With no buttons ever pressed, the game falls back to its self-playing demo.

### The controller that vibrates

The console later got a controller with two sticks and two motors, a small one that is on or off and a big one with 255 strengths. It speaks over the same line and starts up pretending to be the old one, so that old games work. A game that knows better has to find it out, and this one does. Nothing about it had to be guessed: `R64_PADLOG=1` makes the trace print what the program sends, and once something on the other side answers, the whole conversation shows.

1. After the first normal reading the game sends command `0x43` with a 1: *enter configuration mode*. The old controller does not know that word and stays silent, and that is the end of it (which is why, until now, the game never vibrated). The new one answers, and from then on says `0xF3` as its kind.
2. The game asks what there is, one question per command: how many kinds of reading it can give and how many motors it has (`0x45`), which kinds those are (`0x4C`: buttons only, or buttons and sticks), what each motor is and how much current it draws (`0x46`), and which motors may run together (`0x47`). The answers are fixed bytes.
3. It switches the sticks on (`0x44`), by itself: the player does not have to press the controller's own button. From then on a reading brings six bytes instead of two: the buttons and two axes per stick, from 0 to 255 with 128 in the centre.
4. It says which byte it will use for each motor (`0x4D`): the first for the small one, the second for the big one. From then on every reading (`0x42`) carries the two strengths along with the question.

Steps 2 to 4 take about half a second after power-on. Then comes something odd: the game repeats step 4 for as long as it runs, so out of every four video frames one is a normal reading and the other three enter configuration mode, say the same thing again and leave. That is how the game was written, not a misunderstanding of ours: the routine that reads the controller gives the order every time it finds the controller ready, and the library obeys without looking whether anything changed. It costs little: a button pressed for three frames or more is always seen, on average half a frame later than with the old controller. A tap of two frames is missed one time in four; with the old one, never.

Between the game and the player there are three variables in `pad.c`. The platform sets `pad_kind` (0 the old controller, 1 the new one) and `pad_sticks`, and looks at `pad_motors` every frame. Changing `pad_kind` while the game runs is like swapping controllers, with one detail that mattered: both start up saying the same thing, so if one takes the other's place between two readings the game never notices and never asks. The slot has to be empty for a moment, ten conversations.

What can be seen of it, playing level 1 without looking (chapter 5): the big motor runs at full strength for 8 video frames now and then; the two moments looked at in a picture were the hero losing a life. Other levels do much more. In the races and the flying levels the big motor follows something continuously, with many different strengths, and the opening scene uses the small motor too. Nobody has *felt* any of this yet: it was checked as numbers. The game's own option to switch vibration off has not been tried either: it starts switched on.

The left stick is more than a direction pad with another shape. Pushed all the way the hero runs; halfway he walks, at his own pace; barely touched he stays still. The game does that by itself once the axes arrive.

The old controller is still what the trace plugs in, because every recording was made with it and the two do not give the same game. `R64_DUALPAD=1` plugs in the new one with its sticks centred; `R64_STICKS=<file>` takes the kind of controller and the sticks from a file (see *Replaying a session*). `make test` holds the conversation above, written out byte by byte.

## Memory cards (`pad.c`, `cardfs.c`)

A memory card is 128 KB of flash memory: 1024 sectors of 128 bytes, read and written one sector at a time, each transfer protected by a checksum. On top of that the console's kernel keeps a tiny file system: 16 blocks of 8 KB, the first of which is a directory with one sector per block (in use or free, file name, size, which block comes next). A saved game is a file of one or more whole blocks.

There are three ways a program can reach a card, and all three had to exist:

- **The serial line itself**, byte by byte. `pad.c` implements the card's read, write and identify conversations.
- **The kernel's sector calls**, "read or write sector N", which report completion through events.
- **The kernel's file calls**: is there a card, list the files, open, read, write, close, delete. This is what the game actually uses, through a small module it loads from the disc when the save screen opens. `cardfs.c` implements them on the real directory layout.

The real kernel does card work in the background, a little on each interrupt, and signals the end with an event. Ours does the work at once and delivers the event immediately. The program cannot tell, because it always clears and then polls the events.

The card is kept in a file, `card1.mcd`, in the plain 128 KB format other emulators use, so saves can be moved in and out. It starts as an empty formatted card.

**One byte too many.** The first time a script walked the hero to the save screen and saved, everything was written and the game answered that an error had occurred while writing. The log of card calls showed why: it wrote a file and then, to check it, opened one with the same name plus a letter P. When the kernel lists a file it hands over 20 bytes of name and, right behind them, a number with the file's attributes. This game's names use all 20, so the only thing that ends the name is a zero in that number. We had put 0x50 there, which is the letter P. With a zero, the same script saves, and a fresh start with that card loads the game back: the pause menu shows the name it was saved under.

How the missing piece was found is the usual method: a scripted run pressed its way to the "load game" screen, which said no card was inserted, and the trace listed the kernel call nobody had answered.

## The sound chip (`spu.c`)

The chip has its own 512 KB of memory, where the program uploads compressed samples, and 24 voices. A voice is given the address of a sample, a playback speed and a volume for each ear, and switched on. 44,100 times a second the chip takes the next sample of every voice, scales it, and adds everything into one left and one right value.

- **The samples** are stored in 16-byte blocks of 28 samples, 4 bits each. Four bits are enough because a sample is stored as a small correction to a prediction made from the two samples before it. The first byte of the block says how much to scale the corrections and which of five prediction formulas to use; the second carries flags: "last block", "loop instead of stopping", "the loop starts here".
- **The envelope** shapes loudness over time, like a key on a piano: a quick rise (attack), a fall to a held level (decay, sustain), and a fade once the voice is switched off (release). Rates are stored as a shift and a step, and the slow ones only move every so many samples.
- **Speed** is a fixed-point step: 0x1000 plays the sample as recorded, 0x2000 an octave higher.

The chip cannot be ignored even by a build with no audio, because the program watches it: this game reads every voice's envelope once per frame and, in story scenes, waits for the speech to end. A first version of this file had no sound at all and only walked each voice through its blocks to keep time. That was enough to unfreeze the opening scene.

The window hands each frame's samples to the sound card through SDL. The sound card's clock and our instruction-counting clock are not the same clock, so a small cushion of queued sound absorbs the difference.

Reverb is the chip's echo effect. It keeps the recent past of the sound in a ring buffer at the top of its own memory and builds the echo of a room out of it in three steps: reflections off the walls (the sound fed back into the buffer, a little duller on every pass), a comb filter (four copies of the past at different delays, added together), and two all-pass filters that smear the result. Every delay and every strength is a register, 32 of them, so each program describes its own room. It is implemented, with one honest caveat: the trace reports whether the program ever switches it on, and in everything played so far this game does not (the reverb volume stays at zero). So it has never been heard, only tested on its own: `make test` sends a click through a room with a real setting and checks that an echo comes back about 40 ms later, quieter, and dies away; breaking the feedback, a filter or the buffer's speed on purpose makes the test fail. Three more extras, each switched on per voice, are implemented and tested the same way (by `make test`, each test failing when its feature is broken on purpose):

- **Noise.** The voice plays a hiss in place of its sample. The hiss comes from a 16-bit shift register whose new bit is computed from four of its old ones, stepped at a programmable rate. One quirk is kept: after the rate is changed, the old countdown still has to run out, so a switch from very slow to fast takes a while to show. Our own test fell for that.
- **Pitch modulation.** The voice before this one bends its speed: what the neighbour is playing at this instant, loud and positive or loud and negative, makes this voice run faster or slower. It is how vibrato and sirens are made out of two voices.
- **Volume sweeps.** A volume is normally a fixed number. With its top bit set it becomes a rate, and the volume glides up or down by itself, using the same rate machinery as the envelopes.

The trace reports which of the three the program ever used. Still left out: the chip's smoother way of joining samples (we draw straight lines between them) and its interrupt. The music is sequenced, played by the game's own driver through these voices, so nothing else is needed for it.

## The 3D coprocessor (`gte.c`)

The PSX has no floating point. 3D maths is done by a coprocessor that works in fixed point: a number such as `0x1000` means 1.0. It holds a rotation matrix, a translation vector, a few more matrices for lighting, and a set of commands that operate on them.

The command that matters most takes a vertex, rotates and translates it, and divides by its depth to get a position on screen. That division is done the way the chip does it, with a small table of reciprocals and one refinement step, so results match the hardware instead of merely being close. Other commands average depths (to decide the drawing order), compute which way a triangle faces, and fade colours towards a fog colour.

Every command also fills in a *flag* register that says what overflowed. Programs read it to discard geometry that went behind the camera, so the flags have to be right too.

Only the commands this game was seen to use are implemented. `runtime/test_gte.c` checks them against cases small enough to work out by hand (`make test`): for example, an object 1000 units away seen through a lens of 500 must appear at half size.

**Two roads for each command.** Doing every step with its own overflow test, as the manuals describe it, is slow on a small console, and the game's numbers almost never overflow. So each command first takes a quick road with one test that stands for six: if a sum, already divided by 4096, fits in 16 bits, then it cannot have overflowed the 44 bits it was added up in either, and no flag is set. If the test fails, the slow road does it all again, step by step. Register numbers are known when the translated code is compiled, so reading or writing one is now a plain load or store instead of a call.

A faster version that is subtly different would be worse than a slow one. `make test` therefore keeps the plain version next to the quick one and compares all 64 registers over three million random steps; 21 mistakes planted on purpose were all caught. (The hash of the machine's state does not include these registers, so the recorded sessions alone would not be enough.)

On the N64, inside level 1, this took 60 video frames from 12.9 to 11.1 seconds.

## The graphics chip (`gpu.c`)

The chip owns 1 MB of *video memory*: a grid of 1024 x 512 pixels, 15 bits each. The picture being shown is one rectangle of it. The rest holds the hidden buffer the next frame is drawn into, and every texture and palette.

The chip knows nothing about 3D. It receives flat shapes that are already projected: triangles and four-sided polygons (plain, shaded or textured), rectangles, lines, and block copies to and from video memory. Two consequences shape the look of the console:

- **No depth buffer.** Shapes are drawn in the order they arrive, so the program sorts them back to front. It does that with an *ordering table*: a linked list with one slot per depth, which the chip walks from far to near.
- **No perspective correction.** Textures are stretched linearly across each triangle, which is why they seem to swim on large surfaces.

`gpu.c` draws all of this in software, one pixel at a time, with the simplest method that is correct: for each pixel in a triangle's bounding box, three *edge functions* say whether it is inside, and the same three numbers weight the colours and texture coordinates of the corners. A fill rule (pixels on the top and left edges belong to the triangle, the others do not) keeps neighbouring triangles from drawing a shared edge twice.

Textures come in three depths: 4 and 8 bits per pixel look colours up in a palette, itself stored in video memory; 15 bits are direct colours. A texel of zero is transparent.

`gpu_dump` writes video memory to a file and `tools/vram2png.py` turns it into a picture. Looking at the whole of video memory, not just the screen, is the best debugging view there is: you can see at a glance whether textures arrived.

## The CD drive (`cdrom.c`)

The drive is replaced at register level, so the original CD library runs untouched and reads from the disc image file.

A command goes like this: the program writes parameters and a command number; some time later the drive raises an interrupt with a response. Some commands answer twice ("got it", then "done"). Reading answers once per sector until told to pause, and each time the program asks for the data and copies it out, usually by DMA.

## A window (`main_pc.c`)

`rewarped.exe` is the same runtime with a window around it, using the SDL2 library. Its loop is short:

1. Read the keyboard and turn it into the controller's 16 button bits.
2. Run the interpreter until the next vertical blank, once for every console frame that is due by the clock.
3. Copy the part of video memory that is on screen to the window, stretched to 4:3.
4. Wait until the next console frame is due.

Step 2 says "every frame that is due" for a reason found the hard way. At first the loop ran exactly one console frame per picture shown, and the game dropped to half speed whenever its window was not in front. Timing each step showed why: the interpreter needed 3 ms, but showing the picture took 30 ms, because the system holds background windows to 30 pictures per second. The game's pace must come from the clock, never from how fast pictures can be shown: measured again after the change, with the window in the background, 60.1 frames a second. (The first guess, imprecise sleeps, was wrong, and only measuring said so.)

Video memory already has a pixel layout SDL understands (15 bits, red lowest), so step 3 needs no conversion.

Keys: arrows for the d-pad, `Z` cross, `X` circle, `A` square, `S` triangle, `Q`/`W` for L1/R1, `1`/`2` for L2/R2, `Enter` start, `Backspace` select, `Esc` to quit. A gamepad, if one is plugged in, plays as well, as the controller with sticks and motors: everything sits where the original has it, and the gamepad vibrates when the game says so. The keyboard alone is the plain controller. The window title shows how many frames per second the game itself produces, counted by how often it swaps its two display buffers.

Measured on the development PC with the frame limiter off: about 240 video frames per second, four times what the console needs, with everything interpreted and every pixel drawn in software. Speed is not a problem on PC. It will be the whole problem on the N64.

## Two video standards

American and Japanese consoles show 60 frames per second, European ones 50, with more lines in each. The program tells the graphics chip which standard to use, and the European disc picks the 50 Hz one. A frame then lasts longer, so everything counted "per frame" changes with it: clock cycles (the game's timer, and with it the tempo of the music), sound samples (882 instead of 735), scanlines (314 instead of 263), and the pace of the window. The picture's height comes from the range of scanlines the program asks for: 240 lines on the American disc, 256 on the European one.

## Replaying a session

Nothing in the runtime depends on real time: the clock is the instruction count. So a played session can be repeated exactly. The window writes the controller state of every frame to `build/pc/input.rec`, and the trace takes such a file as its fourth argument. Next to it goes `build/pc/input.sticks`, with what a gamepad adds: five bytes per frame, the kind of controller and the four axes. A session played with a gamepad needs both, the second one through `R64_STICKS=build/pc/input.sticks`. A bug seen while playing can then be reproduced, as many times as needed, with all the counters of the trace. This is how the frozen opening scene was found.

### Playing without hands

A recording is two bytes for each video frame, a bit for each button, clear when it is pressed. So it can also be written by a program: `python -I tools/padscript.py <out>.rec <frames> frame:button[:frames held] ...` (buttons `start x o sq tri up down left right l1 r1 l2 r2 select`). Some that work on the USA disc, from power-on:

| Buttons | Where it goes |
|---|---|
| `700:start 1000:start 1300:start 1600:x` | a new game |
| `700:start 1000:start 1300:start 1900:down 1960:x` | the screen that loads a saved game |
| `10:down:190 205:left:15 225:up:120` | from the level hub (a recorded session cut at frame 3,200) to the load and save screen |
| and there `400:x 500:x 600:x 640:down 670:down 700:down 730:down 760:x` | saves |

The trace starts with an empty card that nobody keeps; `R64_CARD=<file>` gives it one.

To see the motors run without a pad in the hands: `R64_DUALPAD=1 R64_PADLOG=1 R64_POKE=80014BC8,5,0B,1` in front of the trace, with the 12,000 frames that `tools/autoplay.py` writes for seed 1. That is level 1 played blindly (chapter 5), and the big motor first runs at frame 2,564. Without the `R64_POKE` the opening scene plays, and the small motor runs at frame 3,575. The sweep of chapter 5 with that controller plugged in: no differences on the USA, European and Japanese discs.

### The trace's switches

They are environment variables, put in front of the command. The ones that change what runs are told where they belong (`R64_INTERPRET`, chapter 4; `R64_NATIVE`, chapters 9 and 11; `R64_CD` and `R64_HW`, chapters 8 and 6; `R64_NODRAW`, chapter 5; `R64_LIST`, `R64_HALF`, `R64_MUTE`, `R64_SNAPSHOT_IN`, chapter 6). These are for looking:

| Switch | What it does |
|---|---|
| `R64_SHOWN=<file>,<from>,<to>` | every picture shown between those two frames, one after another: a line `frame <n> <lines>`, then so many lines of 512 dots of 15 bits (240; 256 on the European disc) |
| `R64_RAM=<file>` | writes the game's memory at the end |
| `R64_WATCH=<address>,<address>` | says in which frame those words of memory change |
| `R64_STORES=<address>` | who writes a word; needs `R64_INTERPRET=1` |
| `R64_POKE=<address>,<register>,<value>,<times to let pass>` | changes a register when execution gets to a place |
| `R64_PUT=<frame>:<address>=<word>,.../<frame>:!<function>=<argument>,...` | writes words to memory before a frame, or calls a function of the game there (USA); numbers in hex, the frame in decimal; chapter 11, "Visiting a level" |
| `R64_PROFILE=<file>`, `R64_COVER=<file>` | how many times each instruction ran; which ones ever ran; both need `R64_INTERPRET=1` |
| `R64_CDLOG=1` | the sectors read, frame by frame |
| `R64_PADLOG=1` | what the program tells the controller |
| `R64_WAV=<file>` | the sound, 44,100 samples a second, stereo, 16 bits. It is the game's music: not to be published |
| `R64_TOUCHED=<from>,<step>` | which 4 KB pieces of the game's memory are read and written, every so many frames (Linux only; `tools/touched.py` adds it up, chapter 14) |
| `R64_STAYS=1` | level code already recognised is not looked at again every 64 frames, only when something is written there: how much that costs or hides (chapter 14) |
| `R64_HELD=<file>` | a line for each frame: how many of the level pages' places are taken, how many of them by textures or sound, and how many pieces of 4 KB they need (chapter 14) |
| `R64_POOL=<KB>[,<ahead>[,<spoil>]]`, `R64_POOL_LOG=<file>`, `R64_POOL_TOUCHES=<file>`, `R64_POOL_OPENS=<file>`, `R64_POOL_SLOTS=<address>` | the level pages in a pool of 4 KB pieces, brought when touched; what each frame brought (Linux, a raw disc image, `R64_CD=direct`; `tools/pool.py` runs it over the level files, and `tools/poolsim.py` tries other rules over what `R64_POOL_OPENS` writes: chapter 14). `R64_EVEN=1`: the pages start at a multiple of 4 KB |
| `R64_READERS=<first>,<last>` | with the one before: which place of our program touches that stretch of memory |
| `R64_WORK=<n>`, `R64_WORK_WHERE=<from>,<to>` | how much work each n frames are, and in which places of our program those between two frames were; need `make WORK=1` (chapter 6, "The heaviest moments") |
| `R64_CHECK_ONLY=<address>,<address>,...` | with `R64_NATIVE=objects`: compares only those functions or return places with the original, and ours run everywhere else |
| `R64_SUMS=<n>` | a sum of the whole machine and its picture every n frames |

## What the boot trace shows

`main_trace.c` loads the executable, runs a given number of instructions and prints what happened:

```sh
make
build/pc/trace.exe extracted/usa/<executable> "<image>.bin" 600
```

The trace also prints, for a stretch of the run after the budget ends, which code is busiest and which hardware registers are read and written most, plus counters for everything the runtime knows about: BIOS calls, events, DMA transfers, coprocessor commands, shapes drawn. That shows what a waiting program is waiting *for*.

Where the USA version gets today, in 600 million instructions: it initialises the libraries, reads its start-up level from the disc image, uploads textures and sound data, and then **draws**. With nobody pressing a button it starts its demo, and the dump of video memory shows a complete, correctly textured 3D scene in both display buffers: about 1.6 million polygons and 390,000 rectangles in the run.

What this is not, yet: game time is still counted in instructions and only paced to real time once per frame; and everything runs in the interpreter. Pictures of the game are the game's own artwork, so none are included in this repository.

## The black screen, and how it was found

For a long while the program booted, ran at a steady 30 frames per second, cleared the screen and drew nothing. Finding out why took four measurements, each one ruling something out:

1. **Which registers does it poll?** None, except the music driver's regular tick. So it was not stuck waiting on the hardware.
2. **What did it last read from the disc?** Sound pages. So perhaps it waited for a sound upload: but the counters showed 8 uploads started, 8 completions signalled, 8 collected.
3. **Is it trying to draw and failing?** The coprocessor counters showed a few matrix products per frame and not a single vertex projected. So nothing was being culled by mistake: the game was not even trying.
4. **What is it expecting that never comes?** The event table showed one event enabled and never delivered: timer 2, with a function attached. The game keeps its own clock with that timer, and without the clock nothing in the game advances.

The fix was a timer and four lines in the kernel. The method is the point: when a program waits, do not guess. Count everything it asks for and look for the request that is never answered.

## Bugs worth remembering

Each one stopped everything and each one was a line or two.

1. **The CD interrupt was never enabled.** The library does not switch on the drive's interrupt before its first command: it relies on the BIOS having done so at power-on. With the BIOS replaced, that default has to be set by hand.
2. **The sector rewound in the middle.** The library fetches a sector in two transfers (12 bytes of header, then the data) and asks the drive for the data before each one. Treating the second request as "start again" delivered the header twice, shifting everything by 12 bytes. The game then read nonsense from the disc's directory and looked for a file at sector 0 with size 0.
3. **"VSync: timeout" on every frame.** The library waits for the next frame in a loop with a fixed number of turns. On the console each turn takes many clock cycles; in an interpreter that counts instructions, the loop ran out before the frame arrived. The frame length had to be shortened to match.

4. **A handler that never came back.** A handler queued with the kernel may finish by calling `ReturnFromException` instead of returning. Run as a plain nested call, it resumed the *whole program* inside that call and the trace never ended. The kernel replacement now treats that call as the end of the handler.
5. **The stack pointer that was not a stack pointer.** After 1,710 good timer interrupts the program jumped to address 0. The interrupt had arrived in the middle of the game's hand-written drawing code, which uses the stack pointer register as ordinary storage for speed, and the kernel replacement was calling the timer function on "the program's stack". The real kernel never does that: it has its own stack. Now so does ours.

6. **The acknowledge that came too early.** The controller answered every byte and the game still ignored the keyboard. Its driver sends a byte, *then* clears the acknowledge flag, then waits for the acknowledge. On the console the acknowledge takes a moment, so that order is fine; ours was instant and got wiped before anyone looked. The driver gave up after two bytes on every frame. The acknowledge now arrives 300 instructions late, and in a trace of 1,000 million instructions the controller is read whole in 2,725 of 2,756 frames.
7. **Too little time per frame.** A "frame" was 150,000 instructions, far less work than the console's CPU does in a frame, so busy scenes did not finish in time and the game dropped frames. The figure cannot simply be huge either: the library's wait-for-frame loop counts turns and gives up after a fixed number. It is now 380,000, just under that limit (the message comes back from some 426,000 on).

8. **The speech that never ended.** The opening scene froze on its first shot, still drawing 30 frames per second. The game was waiting for a voice of the sound chip to finish the character's line, and our placeholder chip never started it. A chip with no sound still has to keep time.
9. **A measuring tool that lied.** The trace's sampler ran the interpreter one instruction at a time, and the interpreter advanced the hardware clock by 256 instructions at the start of every call. Sampled time flew 256 times too fast and the profile showed an interrupt storm that did not exist. The countdown to the next clock step now survives between calls.
10. **Notes that never faded away.** (27-12-2026, eight days after the sound was written.) An envelope that falls "exponentially" loses at each step a part of what is left: the step times the level, divided by 0x8000. The descriptions of the chip write it as a division, and in C a division drops the fraction *towards zero*. The chip shifts the bits, and with a negative number that rounds the other way, away from zero. The difference is less than one unit in 32,768 at each step. But these steps take off between one and eight units: a note faded more slowly than it should, and at an eighth of its loudness the step came out as zero, so it stayed there, humming, until somebody stopped it. No test of ours could see it, for all our roads did the same sum: the slow one, the quick one, the lists for the N64 and the second processor. It came up while looking for speed, when a list had to say how far such an envelope falls, and was settled by reading how two emulators do it. *What is compared only with itself is not checked.*

The lesson in nearly all of them: the program depends on behaviour that is written down nowhere in the program itself. A trace that prints what was asked and what was answered is how you find it.

## Known gaps

- **Load delay.** On this CPU a value read from memory reaches its register one instruction late: the instruction right after a load still sees the register's old value. Both engines imitate it (chapter 4 explains how the translated code does). It turned out not to matter in anything played so far: with `R64_LOADDELAY` set, the interpreter notes every executed instruction that reads a register loaded by the one before it, and over two complete recorded sessions, American and European, there is not one. It is implemented anyway, because two sessions are not the whole game. (A first check on the program text had flagged 8 places, all false alarms: the load sat in the delay slot of a jump, so the "next" instruction in the file was not the next one executed.)
- **Overflow traps.** Three instructions trap on the console when a signed addition or subtraction overflows. Neither engine does that. With `R64_LOADDELAY` set the interpreter also counts those overflows: none in two complete recorded sessions.
- **Code in level files.** Chapter 1 found native code inside the object files. It is loaded at run time, at no fixed address; chapter 4 explains how it is translated all the same.
- **Coprocessor commands.** Only the ones seen so far are implemented; others are logged when they appear.
- **Memory cards.** Slot 1 only. Saving, and loading in a fresh start, work in a scripted run (an empty game, 0%, on the USA disc); deleting and a game with progress have not been tried, and it is not part of the automatic checks.
