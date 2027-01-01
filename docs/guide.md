# Player guide: from your disc to PC or N64

This short guide walks you through building and running the game from **your own copy of the disc**, without the technical chapters. For how it works inside, start with [1. The disc](01-the-disc.md).

## What you need

- A raw dump of one of the supported PSX discs (single-track `.bin`, 2,352 bytes per sector, or `.bin.ecm`). Put it in the repository root; git ignores it.
  - **USA (`SCUS-94244`):** recommended; the one tried the most, on PC and N64.
  - **Europe (`SCES-01420`):** playable on PC (`REGION=eur`, 50 Hz); on N64 a ROM has one language, which you choose when you make the pack (`only=`).
  - **Japan (`SCPS-10073`):** PC (`REGION=jpn`) and N64, where the whole game fits; not yet played by a person.
  - **Japan, shop demo (`PAPX-90070`):** builds and passes automatic tests on PC; no ROM.
  - Check your SHA-1 against the table in the [README](../README.md#which-discs).
- **For the N64 ROM:** an **Expansion Pak** (8 MB RAM). With only 4 MB the ROM stops on the start-up screen and tells you so. There is a trial build for consoles without it, USA disc only and tried only in emulators: "A ROM for 4 MB", below.

## 1. Install the tools

### Windows (MSYS2 UCRT64)
1. Install [MSYS2](https://www.msys2.org/) and open the **MSYS2 UCRT64** shell (not plain Git Bash or Command Prompt).
2. Install the PC build tools:
   ```sh
   pacman -S mingw-w64-ucrt-x86_64-gcc make mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-pkgconf
   ```
   You also need Python 3 (either installed on Windows under `C:\Python3*` or via `pacman -S mingw-w64-ucrt-x86_64-python`).
3. **Only for N64:** unpack `gcc-toolchain-mips64-win64.zip` from libdragon's `toolchain-continuous-prerelease` release (for example to `C:\n64\toolchain`), clone and build [libdragon](https://github.com/DragonMinded/libdragon) with `N64_INST=/c/n64/toolchain` (if your host compiler is GCC 16, see the two fixes in [chapter 6](06-n64-first-steps.md#installing-on-windows)), and unpack [ares](https://ares-emu.net).

### Linux
1. Install `gcc`, `make`, `python3`, `pkg-config` and SDL2 development headers (for example on Ubuntu/Debian: `gcc make python3 pkg-config libsdl2-dev`).
2. **Only for N64** (keeps everything inside `~/n64`, no system packages needed):
   - Download `gcc-toolchain-mips64-amd64.deb` from libdragon's `toolchain-continuous-prerelease` release, unpack it with `dpkg-deb -x`, and move `opt/libdragon` to `~/n64/toolchain`.
   - Clone libdragon and install it into `N64_INST`:
     ```sh
     git clone --depth 1 https://github.com/DragonMinded/libdragon.git ~/n64/libdragon
     export N64_INST="$HOME/n64/toolchain"
     make -C ~/n64/libdragon -j"$(nproc)" libdragon tools
     make -C ~/n64/libdragon install tools-install
     ```
     On Ubuntu with GCC 15 no patches are needed.
   - For `ares`, download a Linux AppImage (for example from `pkgforge-dev/ares-emu-appimage`), unpack it with `./ares.AppImage --appimage-extract`, and run `squashfs-root/AppRun`.

## 2. Extract your disc

Run from the repository root (on Windows the command is usually `python`, not `python3`):

```sh
# Only if your image ends in .ecm (takes a few minutes, rebuilds bit for bit and checks the checksum):
python3 -I tools/unecm.py "<image>.bin.ecm" "<image>.bin"

# List and extract the disc files (use extracted/eur for Europe, extracted/jpn for Japan):
python3 -I tools/isols.py "<image>.bin" extracted/usa
```

- **Expected result:** `extracted/usa/` contains the executable named after the product code (e.g. `SCUS_942.44`), `SYSTEM.CNF`, and the level folders (`.NSF`/`.NSD` files).

## 3. Build and play on PC

```sh
make              # USA (use make REGION=eur for Europe)
```

*(Note: translating `recomp_levels.c` and compiling it takes a couple of minutes the first time.)*

- **Expected result:**
  - Windows: `build/pc/rewarped.exe` and `build/pc/trace.exe` (with `SDL2.dll` copied next to them).
  - Linux: `build/pc/rewarped` and `build/pc/trace` (no `.exe`).
  - For Europe (`REGION=eur`), the folder is `build/pc-eur/`.

Start the game:

```sh
# Linux (use .exe on Windows):
build/pc/rewarped extracted/usa/SCUS_942.44 "<image>.bin"
```

- **Expected result:** a resizable 960 × 720 window titled `Rewarped 64` opens with sound and runs at 60 FPS (50 FPS for Europe). Saves are kept in `card1.mcd` in your current working directory.

Optional sanity check (no disc needed):
```sh
make test
```
Expected: `GTE checks passed`, `reverb/extras/quick road/chance checks passed`, `graphics checks passed`, `controller port: every answer as written`.

## 4. Build and run on N64 (64 MB ROM)

1. **Pack the disc image** so it fits a 64 MB cartridge (a few minutes, pure Python):
   ```sh
   # USA (closes the hidden entry to the bundled demo of another game, and leaves the recordings and the textures where the console can read them from):
   python3 -I tools/pack.py "<image>.bin" build/usa/quick.pack nodemo quick=64800000 sounds textures

   # Europe, keeping one language (en, es, fr, de or it; also closes the hidden demo entry):
   python3 -I tools/pack.py "<image>.bin" build/eur/es.pack only=es quick=64800000 sounds textures

   # Japan (without the disc's extras, two programs that are not the game):
   python3 -I tools/pack.py "<image>.bin" build/jpn/quick.pack quick=64800000 sounds textures
   ```
   - **Expected result:** `tools/pack.py` finishes only after rebuilding every sector and verifying it matches the source image (64.8 MB each). `quick=` is how long the pack may be: what is left of the cartridge is spent on making loads shorter. Without it: USA 59.0 MB, Europe about 61.8 with one language, Japan 61.5.
   - *(The three ROMs need `sounds` and `textures`: they read them from the cartridge when they are wanted, and `make` stops with a message if the pack was made without.)*

2. **Build the ROM:**
   ```sh
   export N64_INST="$HOME/n64/toolchain"   # Windows MSYS2: /c/n64/toolchain
   make -C n64 IMAGE=../build/usa/quick.pack
   # Europe (with a folder of its own):
   make -C n64 REGION=eur BUILD_DIR=../build/n64eur IMAGE=../build/eur/es.pack
   # Japan (the same):
   make -C n64 REGION=jpn BUILD_DIR=../build/n64jpn IMAGE=../build/jpn/quick.pack
   ```
   - **Expected result:** `n64/rewarped64.z64` (between 66.6 and 66.8 million bytes: under the 67,108,864 of the cartridge).
   - For SummerCart64 / flashcarts with 128 KB SRAM saving enabled, the ROM must not exceed **66,977,792 bytes** (the last 128 KB of the 64 MB SDRAM hold the save memory).

3. **Run in ares:**
   ```sh
   # Linux:
   ~/n64/ares/squashfs-root/AppRun --setting Input/Defocus=Block n64/rewarped64.z64
   # Windows:
   /c/n64/ares/ares-v148/ares.exe --setting Input/Defocus=Block n64/rewarped64.z64
   ```
   - **Expected result:** a 3-second start-up screen shows the logo, build version, disc, options, `Expansion Pak: found (8 MB)`, and detected controller accessory. Press **A** to skip or **B** to pause reading it; left and right choose the picture's size.
   - To check the ROM saves, close `ares`'s window normally (killing it forcefully discards the `.ram` save file).

### One ROM for 4 MB and for 8
It has two programs and picks one when it starts, by whether there is an Expansion Pak. With it, it is the ROM above; without it, the one made for 4 MB. Tried only in emulators; [chapter 14](14-in-four-megabytes.md) tells how it was done. It wants a pack of its own, a little smaller:
```sh
python3 -I tools/pack.py "<image>.bin" build/usa/both.pack nodemo quick=64500000 sounds textures cut seen=tools/seen.txt
make -C n64 both IMAGE=../build/usa/both.pack
# Europe, with one language:
python3 -I tools/pack.py "<image>.bin" build/eur/es-both.pack only=es quick=64500000 sounds textures cut seen=tools/seen.txt
make -C n64 both REGION=eur BUILD_DIR=../build/n64eur IMAGE=../build/eur/es-both.pack
# Japan:
python3 -I tools/pack.py "<image>.bin" build/jpn/both.pack quick=64500000 sounds textures cut seen=tools/seen.txt
make -C n64 both REGION=jpn BUILD_DIR=../build/n64jpn IMAGE=../build/jpn/both.pack
```
- The ROM is between 66.3 and 66.9 million bytes, under the limit for flashcarts that save.

### The one for 4 MB alone
The same, without the other program:
```sh
python3 -I tools/pack.py "<image>.bin" build/usa/pieces.pack nodemo quick=65000000 sounds textures cut
make -C n64 FOUR=1 BUILD_DIR=../build/n64four IMAGE=../build/usa/pieces.pack
~/n64/ares/squashfs-root/AppRun --setting Input/Defocus=Block --setting Nintendo64/ExpansionPak=false n64/rewarped64.z64
```
- **Expected result:** the start-up screen says `Expansion Pak: NOT FOUND (4 MB)` and the game starts all the same. Picture, speed of play and contents are those of the normal ROM; some heavy moments are slower. On the options page the two larger pictures say that they need the Expansion Pak.
- The ROM is 66.7 million bytes, under the limit for flashcarts that save.

## Controls

### PC keyboard
| Action | Key |
|---|---|
| D-pad | Arrow keys |
| Cross / Square / Circle / Triangle | `Z` / `A` / `X` / `S` |
| L1 / R1 | `Q` / `W` |
| L2 / R2 | `1` / `2` |
| Start / Select | `Enter` / `Backspace` |
| Quit | `Esc` |

A plugged-in SDL game controller works too, with its sticks and vibration mapped automatically.

### N64 controller
| PSX controller | N64 controller |
|---|---|
| Left stick | Analog stick |
| D-pad | D-pad |
| Cross / Square | `A` / `B` |
| Circle | `Z` or `C-Down` |
| Triangle | `C-Up` |
| L1 / R1 | `L` / `R` |
| L2 / R2 | `C-Left` / `C-Right` |
| Start | `Start` |
| Select | *(unmapped)* |
| Vibration | Rumble Pak (approximated) |

### Options on the N64

A page of our own, painted like the title screen. Two ways in:

- **From the title:** the third line of the menu, `OPTIONS`.
- **From the pause (USA):** press `L`. (The pause's own `OPTIONS` is the game's: sound and vibration.)

Up and down choose a line; left and right change it; `B` goes back. The choice is kept in the cartridge's save memory.

| Line | Choices |
|---|---|
| `LOOK` | All the lines about the picture at once: `AS ON THE PSX`, or `BEST OF N64` (with the Expansion Pak, at 640 by 480), which is how it starts. `YOUR OWN` is what it says when they are a mixture |
| `PICTURE` | `512X240`, as the original; `512X480`, sharper; `640X480`, sharpest (in the busiest scenes a console paints half the lines, so as not to slow down). Press `A` to use it. The last two need the Expansion Pak, and with it the game starts at `640X480` |
| `TEXTURES` | `SMOOTH` (at the start): their dots blended together, as N64 games do; or `SHARP`, as the original |
| `WARPING` | `OFF` (at the start), or `ON`, as the original: textures bend on big surfaces near the camera |
| `EDGES` | `SMOOTH` (at the start), or `SHARP`, as the original |
| `SHAPES` | `STEADY`, or `WOBBLY`: they tremble as they move, as on the PSX |
| `LIGHTS` | `RICH` (at the start): big explosions and glows, brighter and nearer to the original's; or `SIMPLE`, less work for the console. Only with the Expansion Pak |

How it works, and what each thing costs: [chapter 15](15-options.md).

## Common errors and fixes

| Symptom | Cause and fix |
|---|---|
| Program refuses to start / checksum mismatch | The executable does not match the one `recomp.c` was translated from. Check `extracted/<region>/` and rebuild with `make` (matching `REGION=`). |
| `make -C n64` prints no warnings but ROM is 10–15% slower | You passed `N64_CFLAGS+=...` on the command line, which overrides libdragon's flags. Always use `EXTRA="-D..."`. |
| `display_init` assertion / stops right at boot on N64 | Out of RAM (8 MB limit exceeded). Make sure you did not compile all translated code at `-O2` or enable extra big buffers. |
| Start-up screen says `Expansion Pak: NOT FOUND (4 MB)` | Enable the Expansion Pak in your emulator (`ares` enables it by default; `--setting Nintendo64/ExpansionPak=false` disables it) or plug one into your console. |
| `ares` freezes silently during a long run | It pauses, saying nothing, when its window loses the focus. Start it with `--setting Input/Defocus=Block`. |
| `ares` does not write the save (`.ram`) file | `ares` flushes saves when its window closes cleanly, not when killed forcefully. |
| The ROM still plays the old recording, or has the old pack | `n64/Makefile` notices another name in `IMAGE=`, `REC=` or `SNAPSHOT=`, but not a file with new contents, nor `STICKS=`: delete `build/n64/rewarped64.dfs` and rebuild. |
| `libdragon/tools` fails to build on GCC 16 | Remove `-Werror` from `libdragon/tools/Makefile` and cast `memchr` in `tools/common/polyfill.h` (line 236). |

## Known limitations

- **N64 speed (in `ares`, USA disc, 25-12-2026):** practically the original's: 60 video frames, a second of the game, take 1.00 to 1.05 seconds in 41 of the 42 level files, and up to 1.4 in the second in which a level is left. `ares` does not count the time the graphics chip takes to paint, so a console may be slower in some scenes.
- **Project64 does not start it** (tried 1-1-2027 under Wine; nor any other ROM made with this SDK: chapter 6). Use `ares`.
- **Not yet tested on real hardware:** the N64 port (including its TLB memory mapping and RSP microcode) has only been run in `ares`.
- **Hardly tried by a person:** the author has played several levels of an older version in `ares`. Nobody has judged the sound since it is read from the cartridge, nor felt the vibration of a gamepad or a Rumble Pak.
- **Graphics gaps on N64:** texture windows are missing, and light that adds to the picture (glows, explosions) is paler than the original's, if `LIGHTS` is `SIMPLE` or there is no Expansion Pak; with `RICH` only the biggest flashes still are.
- **Disc size:** the five European languages do not fit together inside a 64 MB cartridge: a ROM has the one you choose (`only=`).
- **Save memory:** PC supports slot 1 (`card1.mcd`); N64 stores that same 128 KB card in cartridge SRAM (`sram1m`). Controller Pak saving is not implemented yet.
