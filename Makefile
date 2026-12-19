# PC build. On Windows run it from an MSYS2 UCRT64 shell.
# Needs gcc, make and SDL2 (pacman -S mingw-w64-ucrt-x86_64-gcc make mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-pkgconf).
CC = gcc
CFLAGS = -O2 -std=c99 -Wall -Wextra

RUNTIME = runtime/interp.c runtime/bios.c runtime/hw.c runtime/cdrom.c runtime/gte.c runtime/gpu.c runtime/pad.c runtime/spu.c runtime/log.c

all: build/pc/trace.exe build/pc/rewarped.exe

# The game in a window.
build/pc/rewarped.exe: $(RUNTIME) runtime/main_pc.c runtime/r64.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -o $@ $(RUNTIME) runtime/main_pc.c $(shell pkg-config --cflags --libs sdl2) -mconsole
	-cp /ucrt64/bin/SDL2.dll build/pc/ 2>/dev/null   # so the program also starts outside the MSYS2 shell

# The boot trace: no window, runs a fixed number of instructions and reports.
build/pc/trace.exe: $(RUNTIME) runtime/main_trace.c runtime/r64.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -o $@ $(RUNTIME) runtime/main_trace.c

test: runtime/gte.c runtime/test_gte.c runtime/r64.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -o build/pc/test_gte.exe runtime/gte.c runtime/test_gte.c
	build/pc/test_gte.exe

clean:
	rm -rf build/pc

.PHONY: all clean test
