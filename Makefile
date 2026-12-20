# PC build. On Windows run it from an MSYS2 UCRT64 shell.
# Needs gcc, make and SDL2 (pacman -S mingw-w64-ucrt-x86_64-gcc make mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-pkgconf).
CC = gcc
CFLAGS = -O2 -std=c99 -Wall -Wextra

# Which disc: the name of a folder under extracted/ (make REGION=eur). The disc's files are put
# there with tools/isols.py; the executable is the file with a product code for a name. Its
# translation to C is generated, and each disc gets its own programs.
REGION = usa
EXE = $(firstword $(wildcard extracted/$(REGION)/S[CL][A-Z][A-Z]_[0-9][0-9][0-9].[0-9][0-9] extracted/$(REGION)/PAPX_[0-9][0-9][0-9].[0-9][0-9]))
RECOMP = build/$(REGION)/recomp.c
LEVELS = build/$(REGION)/recomp_levels.c
OUT = build/pc$(if $(filter usa,$(REGION)),,-$(REGION))$(if $(FLIP),-flip)
# make FLIP=1: keep the game's memory the way the N64 build does (see r64.h), in its own folder.
# Slower; it exists so that the tests here check the layout the console runs.
ifdef FLIP
CFLAGS += -DR64_FLIP
endif
# MSYS2 has no Python of its own unless you install one: point this at yours.
PYTHON = $(firstword $(wildcard /c/Python3*/python.exe) python3)

RUNTIME = runtime/interp.c runtime/bios.c runtime/hw.c runtime/cdrom.c runtime/pack.c runtime/gte.c runtime/gpu.c runtime/pad.c runtime/cardfs.c runtime/spu.c runtime/world.c runtime/objects.c runtime/log.c
GENERATED = $(OUT)/recomp.o $(OUT)/recomp_levels.o

all: $(OUT)/trace.exe $(OUT)/rewarped.exe

# The game in a window.
$(OUT)/rewarped.exe: $(RUNTIME) $(GENERATED) runtime/main_pc.c runtime/r64.h $(OUT)/icon.o
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(RUNTIME) $(GENERATED) $(OUT)/icon.o runtime/main_pc.c $(shell pkg-config --cflags --libs sdl2) -mconsole
	-cp /ucrt64/bin/SDL2.dll $(OUT)/ 2>/dev/null   # so the program also starts outside the MSYS2 shell

# The program's icon (Windows): the file's icon in Explorer, and SDL uses it for the window too.
$(OUT)/icon.o: runtime/rewarped.rc assets/rewarped.ico
	mkdir -p $(OUT)
	windres $< -o $@

# The boot trace: no window, runs a fixed number of instructions and reports.
$(OUT)/trace.exe: $(RUNTIME) $(GENERATED) runtime/main_trace.c runtime/r64.h runtime/spu_list.h
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(RUNTIME) $(GENERATED) runtime/main_trace.c

# MIPS to C, then C to the PC's own code. The big file is compiled once and kept.
$(RECOMP): tools/recomp.py tools/analyze.py $(EXE)
	mkdir -p build/$(REGION)
	$(PYTHON) -I tools/recomp.py $(EXE) $@

$(OUT)/recomp.o: $(RECOMP) runtime/r64.h
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Wno-unused-label -Iruntime -c -o $@ $(RECOMP)

# The same for the machine code inside the level files.
$(LEVELS): tools/recomp_levels.py tools/recomp.py tools/analyze.py $(EXE)
	mkdir -p build/$(REGION)
	$(PYTHON) -I tools/recomp_levels.py extracted/$(REGION) $@

$(OUT)/recomp_levels.o: $(LEVELS) runtime/r64.h
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -O1 -Wno-unused-label -Wno-unused-function -Iruntime -c -o $@ $(LEVELS)   # -O1: huge functions, and almost no time is spent in them

test: runtime/gte.c runtime/test_gte.c runtime/spu.c runtime/test_spu.c runtime/gpu.c runtime/test_gpu.c runtime/pad.c runtime/test_pad.c runtime/r64.h runtime/spu_list.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -o build/pc/test_gte.exe runtime/gte.c runtime/test_gte.c
	build/pc/test_gte.exe
	$(CC) $(CFLAGS) -o build/pc/test_spu.exe runtime/spu.c runtime/test_spu.c
	build/pc/test_spu.exe
	$(CC) $(CFLAGS) -o build/pc/test_gpu.exe runtime/gpu.c runtime/test_gpu.c
	build/pc/test_gpu.exe
	$(CC) $(CFLAGS) -o build/pc/test_pad.exe runtime/pad.c runtime/test_pad.c
	build/pc/test_pad.exe

# A packed disc (tools/pack.py) against the image it came from, sector by sector.
packcheck: runtime/pack.c runtime/test_pack.c runtime/r64.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -o build/pc/test_pack.exe runtime/pack.c runtime/test_pack.c
	build/pc/test_pack.exe "$(PACK)" "$(IMAGE)"

# The check that matters: replay a recorded session in the translated code and in the
# interpreter; both must end in the same machine state. A recording is what the window
# writes to build/pc/input.rec, or what tools/padscript.py makes.
check: $(OUT)/trace.exe
	@test -n "$(IMAGE)" -a -n "$(REC)" || { echo 'usage: make check IMAGE=<disc image> REC=<recording> [REGION=...]'; exit 2; }
	@a=$$($(OUT)/trace.exe $(EXE) "$(IMAGE)" 999999 "$(REC)" | grep -a '^state' | sed 's/.*: //'); \
	b=$$(R64_INTERPRET=1 $(OUT)/trace.exe $(EXE) "$(IMAGE)" 999999 "$(REC)" | grep -a '^state' | sed 's/.*: //'); \
	echo "translated code: $$a   interpreter: $$b"; test -n "$$a" -a "$$a" = "$$b"

clean:
	rm -rf build/pc build/pc-eur

.PHONY: all check clean test packcheck
