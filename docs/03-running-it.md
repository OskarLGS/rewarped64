# 3. Running it

This chapter describes the runtime in `runtime/`: the part that stands in for the PSX so the original program can run somewhere else. At this stage the whole program runs in an interpreter; the screen is still black and there is no sound. The point is to learn what the game asks of the machine, and to answer it.

## The design: recompiled code plus an interpreter

The plan is a hybrid:

- **Recompiled C** for the bulk of the program: each original function becomes a C function. This is fast and portable. *(Not written yet.)*
- **An interpreter** for what cannot be translated ahead of time: the 25 functions with unpredictable jumps (chapter 2) and the machine code that arrives inside level files (chapter 1).

The interpreter is needed anyway, so it was written first. It has two more uses: it shows how far the game boots with each piece we add, and later it will be the reference the recompiled code is compared against, function by function.

## The interpreter (`interp.c`)

It keeps the 32 registers and the multiply/divide results in a `Cpu` structure and runs a loop: fetch a word, decode it, act. Two details are worth explaining.

**Delay slots** are handled with two program counters. `pc` is the instruction to run now and `npc` the one after it. A branch does not change `pc`; it changes `npc`. So the instruction after the branch still runs, and then execution moves to the target.

**Memory** goes through a handful of functions. The PSX maps the same 2 MB of RAM at three addresses (`0x00000000`, `0x80000000`, `0xA0000000`), so the top bits are masked off. The 1 KB scratchpad is a second small array. Everything else is a hardware register and is passed to `hw.c`.

Simplifications, on purpose: no load delay and no arithmetic overflow traps. Compiled code does not rely on either.

## Replacing the BIOS (`bios.c`)

The console's BIOS is not used and not needed. The game reaches it in two ways, and both are intercepted.

**Function calls.** The program jumps to address `0xA0`, `0xB0` or `0xC0` with a function number in register `t1`. When the interpreter sees one of those addresses it calls `bios_call` instead, which does the job in C (`memcpy`, `printf`, controller setup…) and returns to the caller. Calls that are not implemented are logged once, which is how the list of missing ones gets written.

**Interrupts.** This is the subtle part. On the console, an interrupt makes the BIOS save every register, look for a handler and resume the program afterwards. The game's libraries hook into that with two BIOS calls: `setjmp`, which records a place in the code, and `HookEntryInt`, which tells the BIOS to jump there whenever an interrupt arrives. The library's own dispatcher then looks at which device asked, calls the right callback and finishes with `ReturnFromException`.

The replacement does the same three steps:

1. An enabled interrupt is waiting, so save the whole `Cpu` structure and switch interrupts off.
2. Jump to the recorded place, as `longjmp` would.
3. On `ReturnFromException`, restore the saved registers and continue where the program was interrupted.

**Events** are the kernel's way of saying "this finished". A driver opens an event, the game polls it or attaches a function to it, and something delivers it. They are a small table in `bios.c`.

## Hardware registers (`hw.c`)

- **Interrupt controller.** A status word with one bit per device and a mask. `hw_raise(bit)` sets a status bit; if the mask allows it, the interpreter delivers an interrupt.
- **Time.** There is no real clock yet: a "frame" is a fixed number of instructions, after which the vertical-blank interrupt is raised.
- **DMA.** Block transfers between memory and a device. Two are implemented: reading from the CD, and building an empty *ordering table*, the linked list the graphics chip walks to draw a frame. A finished transfer raises its own interrupt.
- **Sound chip.** A placeholder that remembers what is written and answers "ready".

## The 3D coprocessor (`gte.c`)

The PSX has no floating point. 3D maths is done by a coprocessor that works in fixed point: a number such as `0x1000` means 1.0. It holds a rotation matrix, a translation vector, a few more matrices for lighting, and a set of commands that operate on them.

The command that matters most takes a vertex, rotates and translates it, and divides by its depth to get a position on screen. That division is done the way the chip does it, with a small table of reciprocals and one refinement step, so results match the hardware instead of merely being close. Other commands average depths (to decide the drawing order), compute which way a triangle faces, and fade colours towards a fog colour.

Every command also fills in a *flag* register that says what overflowed. Programs read it to discard geometry that went behind the camera, so the flags have to be right too.

Only the commands this game was seen to use are implemented. `runtime/test_gte.c` checks them against cases small enough to work out by hand (`make test`): for example, an object 1000 units away seen through a lens of 500 must appear at half size.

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

## What the boot trace shows

`main_trace.c` loads the executable, runs a given number of instructions and prints what happened:

```sh
make
build/pc/trace.exe extracted/usa/<executable> "<image>.bin" 600
```

The trace also prints, for a stretch of the run after the budget ends, which code is busiest and which hardware registers are read and written most. That shows what a waiting program is waiting *for*.

Where the USA version gets today: it initialises the libraries, talks to the CD drive, sets the display to 512 x 240, reads the index of its start-up level and 16 of that level's pages, uploads two blocks of textures (a font and a sheet of icons are recognisable in video memory) and then runs a steady loop at 30 frames per second, clearing the screen each time.

**The screen stays black.** After the first few frames the program sends no shapes at all, only the clear. It is waiting for something the runtime does not provide yet. The register counts rule out a simple polling loop on the hardware: the only registers touched are the sound chip's, by the music driver's regular tick. What is still missing and could be the cause: sound data upload, the memory card driver (two of its BIOS calls are not implemented), the controller port, and a BIOS call that adds a handler to the interrupt chain. Finding out which is the next step.

## Three bugs worth remembering

Each one stopped the boot completely and each one was a single line.

1. **The CD interrupt was never enabled.** The library does not switch on the drive's interrupt before its first command: it relies on the BIOS having done so at power-on. With the BIOS replaced, that default has to be set by hand.
2. **The sector rewound in the middle.** The library fetches a sector in two transfers (12 bytes of header, then the data) and asks the drive for the data before each one. Treating the second request as "start again" delivered the header twice, shifting everything by 12 bytes. The game then read nonsense from the disc's directory and looked for a file at sector 0 with size 0.
3. **"VSync: timeout" on every frame.** The library waits for the next frame in a loop with a fixed number of turns. On the console each turn takes many clock cycles; in an interpreter that counts instructions, the loop ran out before the frame arrived. The frame length had to be shortened to match.

The lesson in all three: the program depends on behaviour that is written down nowhere in the program itself. A trace that prints what was asked and what was answered is how you find it.
