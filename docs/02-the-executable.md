# 2. The executable

The game's program is a single file of 334 KB. This chapter explains its format, how `tools/analyze.py` finds the functions in it, and what makes this particular program awkward to translate.

## The PS-X EXE format

The file starts with a 2048-byte header, followed by the program exactly as it will sit in memory:

| Offset | Meaning | Value here (USA) |
|---|---|---|
| 0x00 | Magic `PS-X EXE` | |
| 0x10 | Entry point | `0x800489F8` |
| 0x18 | Load address | `0x80010000` |
| 0x1C | Size | `0x51000` |
| 0x30 | Initial stack pointer | `0x801FFFF0` |

There are no sections and no symbols. Code, constants and initialised data are one blob, and nothing says where one ends and the other begins. Finding the code is the first job.

## The processor in one paragraph

The PSX CPU is a MIPS R3000: 32 registers, fixed 4-byte instructions. Two details shape everything that follows:

- **Delay slots.** The instruction after a jump or branch runs *before* the jump takes effect. Compilers put useful work there.
- **Calls and returns are conventions.** `jal` stores the return address in register `ra`; returning is `jr ra`, a jump to whatever `ra` holds. Nothing stops hand-written code from using another register.

The N64 CPU is a later member of the same family and understands all of these instructions. That is a large part of why this port is feasible.

## Finding functions

Reading the file from top to bottom as if it were all code does not work: data decodes as nonsense instructions. `analyze.py` instead **follows the program**:

1. Start at the entry point. Decode instructions one after another.
2. At a conditional branch, follow both paths. At a `jal`, note the target as a new function and carry on. At `jr ra`, stop.
3. Repeat for every function found.

This reaches 448 functions. The rest are never called directly, so more passes are needed, each one less certain than the last:

| Pass | Idea | Functions |
|---|---|---|
| Follow calls from the entry point | Certain | 448 |
| Pointers in data | A word that holds the address of a function prologue (`addiu sp,sp,-N`) is probably a callback | 96 |
| Unreferenced prologues | A prologue nobody points to is still almost surely a function | 278 |
| Addresses built in code | A `lui`/`addiu` pair that produces an address inside the code | 79 |
| Sweep | Whatever starts right after a function ends, or after the zeros that pad the space behind it | 395 |

The last two find routines with no prologue, which is how hand-written assembly looks. They are guesses, so every guess is tested: the tool explores it on a copy of its state and **throws it away if it hits an invalid instruction or runs off the end of the code**. That check removed about 160 false functions that were really data.

Result: **1,296 functions, 77,207 instructions**. 752 of the functions are guesses (a beginning that nothing names, an address built in code, or whatever starts right after another function ends); the ones that run into an instruction that does not exist are dropped, but nobody has checked them one by one. About 7 KB before the end of the code is still unreached: half of it is data (text, tables of pointers), and at least one block of valid code is not reached yet.

### Jump tables

A `switch` statement compiles to a table of addresses and a `jr` through a register. The tool recognises the pattern (bounds check, table address built with `lui` + `addiu`, load, jump), reads the table and follows every case. 30 tables are resolved this way.

## What cannot be known ahead of time

44 jumps through a register are left, in 25 functions (10.5 KB), nearly all in one region of hand-written assembly. Looking at a sample of them:

- **Returns through other registers.** The routine keeps its return address somewhere other than `ra`.
- **Jumps into unrolled loops.** The code computes how many copies of a repeated instruction it still needs and jumps into the middle of the run.
- **Tables found at run time.** The table address comes from memory, not from the code.
- **Thunks.** Two tiny routines jump through pointers that the game fills in while it starts.

A translator that works function by function needs to know every place a jump can land. Here it cannot. Chapter 4 shows how the project handles that: those functions are still translated, and any jump whose target is unknown before running returns to the interpreter loop.

## How the program uses the machine

The same pass counts what the code touches:

- **BIOS:** 39 different calls, made by jumping to address `0xA0`, `0xB0` or `0xC0` with a function number in a register.
- **Hardware registers:** almost none directly. Graphics, CD and controller go through the manufacturer's libraries, which are linked into the executable.
- **Scratchpad:** 1 KB of fast memory at `0x1F800000`, used heavily.
- **3D coprocessor:** only 9 different commands.

A narrow interface like this is good news: every one of those things has to be replaced on the new machine.

## Try it

```sh
python -I tools/analyze.py extracted/usa/<executable> build/usa/functions.txt
python -I tools/dis.py extracted/usa/<executable> 800489F8 40
```

`functions.txt` lists every function with its size; the ones that need the interpreter are marked `dispatch`. It is generated from the game and is not part of this repository.
