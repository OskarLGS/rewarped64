# PC build. On Windows run it from an MSYS2 UCRT64 shell.
# Needs gcc, make and SDL2 (pacman -S mingw-w64-ucrt-x86_64-gcc make mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-pkgconf).
CC = gcc
CFLAGS = -O2 -std=c99 -Wall -Wextra

# The game's executable, taken from the disc with tools/isols.py. Its translation to C is generated.
EXE = extracted/usa/SCUS_942.44
RECOMP = build/usa/recomp.c
# MSYS2 has no Python of its own unless you install one: point this at yours.
PYTHON = $(firstword $(wildcard /c/Python3*/python.exe) python3)

RUNTIME = runtime/interp.c runtime/bios.c runtime/hw.c runtime/cdrom.c runtime/gte.c runtime/gpu.c runtime/pad.c runtime/cardfs.c runtime/spu.c runtime/log.c

all: build/pc/trace.exe build/pc/rewarped.exe

# The game in a window.
build/pc/rewarped.exe: $(RUNTIME) build/pc/recomp.o runtime/main_pc.c runtime/r64.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -o $@ $(RUNTIME) build/pc/recomp.o runtime/main_pc.c $(shell pkg-config --cflags --libs sdl2) -mconsole
	-cp /ucrt64/bin/SDL2.dll build/pc/ 2>/dev/null   # so the program also starts outside the MSYS2 shell

# The boot trace: no window, runs a fixed number of instructions and reports.
build/pc/trace.exe: $(RUNTIME) build/pc/recomp.o runtime/main_trace.c runtime/r64.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -o $@ $(RUNTIME) build/pc/recomp.o runtime/main_trace.c

# MIPS to C, then C to the PC's own code. The big file is compiled once and kept.
$(RECOMP): tools/recomp.py tools/analyze.py $(EXE)
	mkdir -p build/usa
	$(PYTHON) -I tools/recomp.py $(EXE) $@

build/pc/recomp.o: $(RECOMP) runtime/r64.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -Wno-unused-label -Iruntime -c -o $@ $(RECOMP)

test: runtime/gte.c runtime/test_gte.c runtime/r64.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -o build/pc/test_gte.exe runtime/gte.c runtime/test_gte.c
	build/pc/test_gte.exe

clean:
	rm -rf build/pc

.PHONY: all clean test
