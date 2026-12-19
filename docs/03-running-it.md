# 3. Running it

This chapter describes the runtime in `runtime/`: the part that stands in for the PSX so the original program can run somewhere else. At this stage the whole program runs in an interpreter and there is no picture or sound yet. The point is to learn what the game asks of the machine, and to answer it.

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
- **Graphics and sound chips.** Placeholders that answer "ready".

## The CD drive (`cdrom.c`)

The drive is replaced at register level, so the original CD library runs untouched and reads from the disc image file.

A command goes like this: the program writes parameters and a command number; some time later the drive raises an interrupt with a response. Some commands answer twice ("got it", then "done"). Reading answers once per sector until told to pause, and each time the program asks for the data and copies it out, usually by DMA.

## What the boot trace shows

`main_trace.c` loads the executable, runs a given number of instructions and prints what happened:

```sh
make
build/pc/trace.exe extracted/usa/<executable> "<image>.bin" 600
```

Where the USA version gets today: it initialises the libraries, talks to the CD drive, resets the graphics chip, loads 527 sectors (about 1 MB) from the disc and settles into a loop that runs once per frame and uses the 3D coprocessor. Nothing is drawn because the graphics chip, the 3D coprocessor and the sound chip are still placeholders.

## Three bugs worth remembering

Each one stopped the boot completely and each one was a single line.

1. **The CD interrupt was never enabled.** The library does not switch on the drive's interrupt before its first command: it relies on the BIOS having done so at power-on. With the BIOS replaced, that default has to be set by hand.
2. **The sector rewound in the middle.** The library fetches a sector in two transfers (12 bytes of header, then the data) and asks the drive for the data before each one. Treating the second request as "start again" delivered the header twice, shifting everything by 12 bytes. The game then read nonsense from the disc's directory and looked for a file at sector 0 with size 0.
3. **"VSync: timeout" on every frame.** The library waits for the next frame in a loop with a fixed number of turns. On the console each turn takes many clock cycles; in an interpreter that counts instructions, the loop ran out before the frame arrived. The frame length had to be shortened to match.

The lesson in all three: the program depends on behaviour that is written down nowhere in the program itself. A trace that prints what was asked and what was answered is how you find it.
