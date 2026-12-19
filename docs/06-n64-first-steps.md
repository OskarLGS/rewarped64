# 6. N64: first steps

Everything so far ran on a PC. This chapter starts the second half of the project: the same translated game on a N64. It begins small on purpose. Before any of the game goes in, one tiny program has to travel the whole road: compiled for the console's processor, packed as a cartridge image (a ROM), and started in an emulator.

## The tools

| What | Why this one |
|---|---|
| **libdragon** | A free software development kit for the console, written from scratch by hobbyists, with no code from the manufacturer. It gives a C library, drivers for the hardware, and a build system based on Make. |
| **Its GCC toolchain** (`mips64-elf-gcc`) | The same compiler family already used for the PC build, here producing code for the console's MIPS processor. A game translated to C needs nothing more exotic than a C compiler. |
| **ares** | The emulator used as reference: it aims at accuracy rather than speed, so what works there has a good chance of working on a real console. |
| **Project64** | A second, more forgiving emulator. A ROM should run in both. |

There is some irony in the processor: the first console's chip and this one belong to the same MIPS family, so the game's original instructions are *almost* native here. Almost is the problem: different memory layout, a different operating environment, and the opposite byte order. Going through C makes all three somebody else's job (the compiler's).

## Installing on Windows

The PC build already lives in MSYS2 (UCRT64), and libdragon supports exactly that shell, so the console build joins it instead of bringing a second environment.

1. Download the prebuilt toolchain for Windows from libdragon's releases (`gcc-toolchain-mips64-win64.zip`, about 100 MB) and unpack it; here, to `C:\n64\toolchain`. That folder is what the variable `N64_INST` must point at.
2. Get libdragon's source (`git clone`), and from the UCRT64 shell run its `build.sh` with `N64_INST` set. It builds the library with the new compiler and a set of helper programs with the PC's own compiler, then installs both into the toolchain folder.
3. Unpack ares anywhere.

Two things went wrong in step 2, both for the same reason: the PC compiler here (GCC 16) is newer than the one libdragon's helper programs are usually built with.

- The helpers are compiled with "treat every warning as an error", and a newer compiler knows more warnings. One of them fired inside a compression library the helpers bundle. Removing `-Werror` from `tools/Makefile` gets past it. (Warnings-as-errors is a fine rule for your own code under your own compiler; it ages badly in code other people must build later.)
- One helper is C++, and newer C++ is stricter about a library function that returns a pointer into read-only memory. One cast in `tools/common/polyfill.h` fixes it.

Neither touches what runs on the console.

## The smallest ROM

`n64/main.c` is the whole program: start the text console, print the project's name and how much memory the machine has, and stop. `n64/Makefile` is six lines, because libdragon's `n64.mk` knows the rest: compile, link against the library, and wrap the result with a boot header into a `.z64` file.

```sh
export N64_INST=/c/n64/toolchain
make -C n64          # writes n64/rewarped64.z64 (131 KB)
```

The memory line is there for a reason. The console shipped with 4 MB; an accessory, the Expansion Pak, doubles it. The game's own memory is 2 MB, its video memory another megabyte, and the translated code a few more, so this port needs the 8 MB. The program asks the console and says so.

## Checking it without looking

The PC side of this project is tested by programs, not by eye, and the console side should start the same way. Emulators offer a debug channel for exactly this: a program can write text to a made-up device (libdragon's `debugf`, through what is known as the IS-Viewer interface), and the emulator prints it in the terminal it was started from. So a script can start ares, wait a few seconds, and read:

```
Rewarped 64

memory: 8 MB (Expansion Pak)
rewarped64: alive, 8 MB
```

That is the state of the N64 port today: one program that says hello, in one emulator. Not yet tried in Project64 or on a console.

## What comes next

The plan is to bring the game over in the order that keeps it testable:

1. **The core, blind and mute.** Interpreter, kernel replacement and translated code, compiled for the console, with the disc's contents inside the ROM. No picture, no sound. It should reach the same machine state as the PC build after the same number of frames, and print it over the debug channel. Three known obstacles: byte order (the console stores numbers the other way round from both the original machine and a PC), memory (everything must fit in 8 MB), and size (the levels must fit in a cartridge).
2. **Picture**, drawn by the console's own graphics chip instead of by our software one.
3. **Sound and controller.**
