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
OUT = build/pc$(if $(filter usa,$(REGION)),,-$(REGION))$(if $(FLIP),-flip)$(if $(FEW),-few)$(if $(SOUND_CART),-cart)$(if $(TEXTURE_CART),-tex)$(if $(WORK),-work)
# make FLIP=1: keep the game's memory the way the N64 build does (see r64.h), in its own folder.
# Slower; it exists so that the tests here check the layout the console runs.
ifdef FLIP
CFLAGS += -DR64_FLIP
endif
# make FEW=1: block starts that ask as little as the N64's (tools/recomp.py, few_checks), in its own folder.
ifdef FEW
CFLAGS += -DR64_FEW
endif
# make SOUND_CART=1: the sound chip without its 512 KB, as the N64's third game (runtime/spu_cart.c), in its own folder.
# It needs a pack made with tools/pack.py <image> <out> nodemo sounds. It exists to compare its sound with the usual build's.
ifdef SOUND_CART
CFLAGS += -DSOUND_CART
endif
# make TEXTURE_CART=1: the same for the textures (runtime/gpu_cart.c; the pack with textures as well).
ifdef TEXTURE_CART
CFLAGS += -DTEXTURE_CART
endif
# make WORK=1: every stretch of our own code counts itself (runtime/trace_work.c), in its own folder; not the sound, which the
# console's second processor mixes, nor the disc, nor the search for our functions (natives.c), which the console does not do.
COUNTED = $(if $(WORK),$(if $(filter spu spu_cart cdrom pack pack_old natives,$*),,-fsanitize-coverage=trace-pc))
# MSYS2 has no Python of its own unless you install one: point this at yours.
PYTHON = $(firstword $(wildcard /c/Python3*/python.exe) python3)

# The European and the Japanese disc: our functions by hand with their addresses, and the lists, written by tools/handfor.py in HAND.
HAND = $(if $(filter eur jpn,$(REGION)),build/$(REGION)/hand)
LISTS = $(or $(HAND),runtime)
CFLAGS += $(if $(filter eur,$(REGION)),-DR64_EUR) $(if $(filter jpn,$(REGION)),-DR64_JPN)
USA_EXE = $(wildcard extracted/usa/SCUS_942.44)

RUNTIME = runtime/interp.c runtime/bios.c runtime/hw.c runtime/cdrom.c runtime/pack.c runtime/pack_old.c runtime/gte.c runtime/gpu.c runtime/pad.c runtime/cardfs.c runtime/spu.c runtime/world.c runtime/objects.c runtime/log.c runtime/natives.c runtime/snapshot.c $(if $(SOUND_CART),runtime/spu_cart.c) $(if $(TEXTURE_CART),runtime/gpu_cart.c) $(wildcard runtime/n_*.c runtime/l_*.c)
# The translated functions come in eight parts (tools/recomp.py, PARTS), compiled side by side with make -j.
PARTS = 0 1 2 3 4 5 6 7
RECOMP_PARTS = $(PARTS:%=build/$(REGION)/recomp_p%.c)
GENERATED = $(OUT)/recomp.o $(PARTS:%=$(OUT)/recomp_p%.o) $(OUT)/recomp_levels.o $(OUT)/recomp_levels_hands.o
# The runtime as objects, built once for both programs and side by side.
RT_OBJS = $(RUNTIME:runtime/%.c=$(OUT)/rt_%.o)

# Platform differences: Windows (MSYS2 UCRT64) uses .exe names, a resource icon, -mconsole and SDL2.dll.
ifneq (,$(findstring _NT,$(shell uname -s))) # not $(OS): some ways into the MSYS2 shell lose it
EXE_EXT = .exe
ICON_OBJ = $(OUT)/icon.o
PC_LDFLAGS = -mconsole
# Copy SDL2.dll next to the program so it also starts outside the MSYS2 shell.
COPY_SDL = -cp /ucrt64/bin/SDL2.dll $(OUT)/ 2>/dev/null
else
EXE_EXT =
ICON_OBJ =
PC_LDFLAGS =
COPY_SDL =
endif

all: $(OUT)/trace$(EXE_EXT) $(OUT)/rewarped$(EXE_EXT)

# The game in a window.
$(OUT)/rewarped$(EXE_EXT): $(RT_OBJS) $(GENERATED) runtime/main_pc.c runtime/r64.h $(ICON_OBJ)
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(RT_OBJS) $(GENERATED) $(ICON_OBJ) runtime/main_pc.c $(shell pkg-config --cflags --libs sdl2) $(PC_LDFLAGS)
	$(COPY_SDL)

# The program's icon (Windows): the file's icon in Explorer, and SDL uses it for the window too.
$(OUT)/icon.o: runtime/rewarped.rc assets/rewarped.ico
	mkdir -p $(OUT)
	windres $< -o $@

# A player that finds its way through a level by itself (docs/05).
explore: $(OUT)/explore$(EXE_EXT)
$(OUT)/explore$(EXE_EXT): $(RT_OBJS) $(GENERATED) runtime/main_explore.c runtime/r64.h runtime/spu_list.h
	$(CC) $(CFLAGS) -o $@ $(RT_OBJS) $(GENERATED) runtime/main_explore.c -lm

# The boot trace: no window, runs a fixed number of instructions and reports.
$(OUT)/trace$(EXE_EXT): $(RT_OBJS) $(GENERATED) runtime/main_trace.c runtime/trace_pool.c runtime/trace_pool.h runtime/trace_work.c runtime/trace_work.h runtime/r64.h runtime/spu_list.h
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(RT_OBJS) $(GENERATED) runtime/main_trace.c runtime/trace_pool.c runtime/trace_work.c

$(OUT)/rt_%.o: runtime/%.c $(wildcard runtime/*.h)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(COUNTED) -c -o $@ $<

ifneq (,$(HAND))
$(HAND)/done: tools/handfor.py tools/otherdisc.py runtime/natives.txt runtime/level_natives.txt runtime/natives_discs.txt $(wildcard runtime/[nl]_*.c runtime/*.h) $(EXE)
	$(PYTHON) -I tools/handfor.py $(USA_EXE) $(EXE) $(HAND)
	@touch $@
$(HAND)/natives.txt $(HAND)/level_natives.txt $(patsubst runtime/%,$(HAND)/%,$(wildcard runtime/[nl]_*.c)): $(HAND)/done ;
$(OUT)/rt_n_%.o: $(HAND)/n_%.c $(wildcard runtime/*.h)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(COUNTED) -Iruntime -c -o $@ $<
$(OUT)/rt_l_%.o: $(HAND)/l_%.c $(wildcard runtime/*.h)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(COUNTED) -Iruntime -c -o $@ $<
endif

# MIPS to C, then C to the PC's own code. The big file is compiled once and kept.
$(RECOMP) $(RECOMP_PARTS) &: tools/recomp.py tools/analyze.py $(LISTS)/natives.txt $(EXE)
	mkdir -p build/$(REGION)
	HAND=$(HAND) $(PYTHON) -I tools/recomp.py $(EXE) $@

$(OUT)/recomp.o: $(RECOMP) runtime/r64.h
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Wno-unused-label -Iruntime -c -o $@ $(RECOMP)
$(OUT)/recomp_p%.o: build/$(REGION)/recomp_p%.c runtime/r64.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -Wno-unused-label -Iruntime -c -o $@ $<

# The same for the machine code inside the level files.
# (The big file is only written if it changes: a line more in the list is a small file compiled again, not minutes.)
$(LEVELS:.c=_hands.c): tools/recomp_levels.py tools/recomp.py tools/analyze.py $(LISTS)/level_natives.txt $(EXE)
	mkdir -p build/$(REGION)
	HAND=$(HAND) $(PYTHON) -I tools/recomp_levels.py extracted/$(REGION) $(LEVELS)
$(LEVELS): $(LEVELS:.c=_hands.c) ;
$(OUT)/recomp_levels_hands.o: $(LEVELS:.c=_hands.c) runtime/r64.h
	$(CC) $(CFLAGS) -Iruntime -c -o $@ $<

$(OUT)/recomp_levels.o: $(LEVELS) runtime/r64.h
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -O1 -Wno-unused-label -Wno-unused-function -Iruntime -c -o $@ $(LEVELS)   # -O1: huge functions, and almost no time is spent in them

test: runtime/gte.c runtime/test_gte.c runtime/spu.c runtime/test_spu.c runtime/spu_cart.c runtime/test_spu_cart.c runtime/gpu.c runtime/test_gpu.c runtime/pad.c runtime/test_pad.c n64/page.c n64/page.h runtime/test_options.c runtime/r64.h runtime/spu_list.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -o build/pc/test_gte$(EXE_EXT) runtime/gte.c runtime/test_gte.c
	build/pc/test_gte$(EXE_EXT)
	$(CC) $(CFLAGS) -o build/pc/test_spu$(EXE_EXT) runtime/spu.c runtime/test_spu.c
	build/pc/test_spu$(EXE_EXT)
	$(CC) $(CFLAGS) -DSOUND_CART -o build/pc/test_spu_cart$(EXE_EXT) runtime/spu_cart.c runtime/test_spu_cart.c
	build/pc/test_spu_cart$(EXE_EXT)
	$(CC) $(CFLAGS) -o build/pc/test_gpu$(EXE_EXT) runtime/gpu.c runtime/test_gpu.c
	build/pc/test_gpu$(EXE_EXT)
	$(CC) $(CFLAGS) -o build/pc/test_pad$(EXE_EXT) runtime/pad.c runtime/test_pad.c
	build/pc/test_pad$(EXE_EXT)
	mkdir -p build/pc/no_sdk && printf '#include <stdbool.h>\nbool is_memory_expanded(void);\n' > build/pc/no_sdk/libdragon.h # what page.c asks of it here
	$(CC) $(CFLAGS) -DTEXTURE_CART -Ibuild/pc/no_sdk -Iruntime -o build/pc/test_options$(EXE_EXT) runtime/test_options.c
	build/pc/test_options$(EXE_EXT)

# A packed disc (tools/pack.py) against the image it came from, sector by sector.
packcheck: runtime/pack.c runtime/pack_old.c runtime/test_pack.c runtime/r64.h
	mkdir -p build/pc
	$(CC) $(CFLAGS) -o build/pc/test_pack$(EXE_EXT) runtime/pack.c runtime/pack_old.c runtime/test_pack.c
	build/pc/test_pack$(EXE_EXT) "$(PACK)" "$(IMAGE)"

# The check that matters: replay a recorded session in the translated code and in the
# interpreter; both must end in the same machine state. A recording is what the window
# writes to build/pc/input.rec, or what tools/padscript.py makes.
check: $(OUT)/trace$(EXE_EXT)
	@test -n "$(IMAGE)" -a -n "$(REC)" || { echo 'usage: make check IMAGE=<disc image> REC=<recording> [REGION=...]'; exit 2; }
	@a=$$($(OUT)/trace$(EXE_EXT) $(EXE) "$(IMAGE)" 999999 "$(REC)" | grep -a '^state' | sed 's/.*: //'); \
	b=$$(R64_INTERPRET=1 $(OUT)/trace$(EXE_EXT) $(EXE) "$(IMAGE)" 999999 "$(REC)" | grep -a '^state' | sed 's/.*: //'); \
	echo "translated code: $$a   interpreter: $$b"; test -n "$$a" -a "$$a" = "$$b"

# A snapshot of the machine before frame FRAME of a recording (docs/06): the trace starts from one with
# R64_SNAPSHOT_IN=<file>, the N64 ROM with make -C n64 SNAPSHOT=<file>. N64=1 makes it the way the console
# runs the game (our routines handing scenery and objects over, nothing drawn into video memory, no CD drive).
SNAPSHOT = build/$(REGION)/frame$(FRAME)$(if $(N64),-n64).snap
snapshot: $(OUT)/trace$(EXE_EXT)
	@test -n "$(IMAGE)" -a -n "$(REC)" -a -n "$(FRAME)" || { echo 'usage: make snapshot IMAGE=<disc image> REC=<recording> FRAME=<n> [N64=1] [SNAPSHOT=<file>]'; exit 2; }
	$(if $(N64),R64_NATIVE=objects R64_NODRAW=1 R64_CD=direct R64_HW=direct) R64_SNAPSHOT_OUT="$(SNAPSHOT)" R64_SNAPSHOT_FRAME=$(FRAME) $(OUT)/trace$(EXE_EXT) $(EXE) "$(IMAGE)" 999999 "$(REC)" | grep -a -e '^snapshot' -e '^state'

# Everything compiled, of every disc and with every option, for the PC and for the N64, and the generated C.
# Packs, snapshots and recordings stay, the last session played too (build/pc/input.*). make -C n64 clean: one N64 build alone.
clean:
	[ ! -d build/pc ] || find build/pc/ -type f ! -name 'input.*' -delete
	rm -rf $(wildcard build/pc-*/ build/n64*/ build/test/ build/*/recomp*.c build/*/recomp*.ld n64/*.z64)

.PHONY: explore all check clean test packcheck snapshot
