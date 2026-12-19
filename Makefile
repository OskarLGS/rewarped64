# PC build. On Windows run it from an MSYS2 UCRT64 shell (or with its bin folders in PATH).
CC = gcc
CFLAGS = -O2 -std=c99 -Wall -Wextra

RUNTIME = runtime/interp.c runtime/bios.c runtime/hw.c runtime/cdrom.c

build/pc/trace.exe: $(RUNTIME) runtime/main_trace.c runtime/r64.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -o $@ $(RUNTIME) runtime/main_trace.c

clean:
	rm -rf build/pc

.PHONY: clean
