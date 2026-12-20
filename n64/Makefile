# N64 build. Needs libdragon and its toolchain; N64_INST says where (see docs/06).
# From the MSYS2 UCRT64 shell:  make -C n64 IMAGE="<disc image>.bin"   (cut with tools/trimdisc.py: see docs/06)
# The ROM contains the game: it is for your own use and must never be published.
REGION ?= usa
# How much of the disc goes in. Over about 60 MB of ROM the emulator's debug channel (IS-Viewer) stops working.
DISC_BYTES ?= 250000000
BUILD_DIR = ../build/n64
include $(N64_INST)/include/n64.mk
# Extra compiler options go in EXTRA (make -C n64 EXTRA="-DPROFILE=900"). Never N64_CFLAGS+=... on the
# command line: that replaces the SDK's own options (processor, optimisation, a section per function)
# instead of adding to them, and the program comes out slower with no warning.
N64_CFLAGS += $(EXTRA)

EXE := $(firstword $(wildcard ../extracted/$(REGION)/S[CL][UEP][SM]_*.* ../extracted/$(REGION)/PAPX_*.*))
RUNTIME = interp bios hw cdrom pack gte gpu pad cardfs spu world objects log
OBJS = $(BUILD_DIR)/main.o $(BUILD_DIR)/draw.o $(BUILD_DIR)/sound.o $(BUILD_DIR)/rsp_sound.o $(RUNTIME:%=$(BUILD_DIR)/rt_%.o) $(BUILD_DIR)/recomp.o $(BUILD_DIR)/recomp_module.o
PYTHON ?= $(firstword $(wildcard /c/Python3*/python.exe) python3)
# The runtime is small and hot: -O2. The translated code is big, and memory is what the console lacks: -Os
# (all of it at -O2 does not fit in 8 MB).
OPT ?= -O2
R64_CFLAGS = $(N64_CFLAGS) -Wno-error $(OPT) -I../runtime

.DEFAULT_GOAL := all
# Objects are rebuilt when the options change (make only looks at file dates otherwise).
$(BUILD_DIR)/options: FORCE
	@mkdir -p $(BUILD_DIR)
	@[ "$$(cat $@ 2>/dev/null)" = "$(EXTRA) $(OPT)" ] || echo "$(EXTRA) $(OPT)" > $@
FORCE:
$(OBJS): $(BUILD_DIR)/options

# The ROM lands next to this file (libdragon's rules want it so); *.z64 is ignored by git.
all: rewarped64.z64

$(BUILD_DIR)/main.o $(BUILD_DIR)/draw.o: CFLAGS += -I../runtime
$(BUILD_DIR)/rt_%.o: ../runtime/%.c ../runtime/r64.h
	@mkdir -p $(BUILD_DIR)
	$(CC) -c $(R64_CFLAGS) -o $@ $<
# The PC's Makefile makes this file too. Without this rule a ROM built right after changing the translator kept the old code
../build/$(REGION)/recomp.c: ../tools/recomp.py ../tools/analyze.py
	$(PYTHON) -I ../tools/recomp.py $(EXE) $@
$(BUILD_DIR)/recomp.o: ../build/$(REGION)/recomp.c ../runtime/r64.h
	@mkdir -p $(BUILD_DIR)
	$(CC) -c $(R64_CFLAGS) -Os -Wno-unused-label -o $@ $<

# ponytail: of the code in level files only the extra code file is translated here; all of it
# does not fit in 8 MB until it is loaded per level. The interpreter runs the rest, same result.
$(BUILD_DIR)/recomp_module.c: ../tools/recomp_levels.py ../tools/recomp.py
	@mkdir -p $(BUILD_DIR)
	$(PYTHON) -I ../tools/recomp_levels.py ../extracted/$(REGION) $@ module
$(BUILD_DIR)/recomp_module.o: $(BUILD_DIR)/recomp_module.c ../runtime/r64.h
	$(CC) -c $(R64_CFLAGS) -Os -Wno-unused-label -o $@ $<

# The files the program opens as rom:/game.exe and rom:/disc.bin
N64_MKDFS_ROOT = $(BUILD_DIR)/filesystem
# (the image is not listed as a prerequisite: its name usually has spaces, which make cannot handle)
$(BUILD_DIR)/rewarped64.dfs: $(EXE)
	@mkdir -p $(N64_MKDFS_ROOT)
	cp "$(EXE)" $(N64_MKDFS_ROOT)/game.exe
	# ponytail: a file in the ROM's file system cannot pass 256 MB, and the game's own files sit in
	# the first 250 MB of every disc (the rest is the other game's demo and padding). Pack by file later.
	head -c $(DISC_BYTES) "$(IMAGE)" > $(N64_MKDFS_ROOT)/disc.bin
	# REC=<recording>: a pad recording the ROM plays instead of reading the controller (for looking at a level without hands)
	if [ -n "$(REC)" ]; then cp "$(REC)" $(N64_MKDFS_ROOT)/pad.rec; else : > $(N64_MKDFS_ROOT)/pad.rec; fi
	$(N64_MKDFS) $@ $(N64_MKDFS_ROOT) >/dev/null

# Where code sits matters on this console (docs/06): the functions busiest at the same time are
# put side by side at the start of the program, so that they cannot push each other out of the
# 16 KB instruction cache. Each function is compiled into a section of its own (.text.<name>);
# renaming that section to plain .text is enough, because the linker places .text first.
# Which ones: from a profile (-DPROFILE, tools/n64prof.py). The game's own are per disc, by address.
# Only the small ones: with the big drawing loops in the list too, it was slower (docs/06).
HOT_RUNTIME ?= mem_w32 mem_r32 mem_r16 mem_w16 block_slow gpu_packet gte_project gte_fog3 op_mult ramp polygon load_block \
	interp_wait_turns.part.0 interp_wait_turns recomp_call interp_tick hw_tick
# (none of the game's own since the profiler counts finely: the one there was here never ran inside a level)
HOT_GAME_usa ?=
HOT = $(HOT_RUNTIME) $(HOT_GAME_$(REGION):%=f_%)
LINKED = $(OBJS:$(BUILD_DIR)/%.o=$(BUILD_DIR)/placed_%.o)
$(BUILD_DIR)/hot: FORCE
	@mkdir -p $(BUILD_DIR)
	@[ "$$(cat $@ 2>/dev/null)" = "$(HOT)" ] || echo "$(HOT)" > $@
$(BUILD_DIR)/placed_%.o: $(BUILD_DIR)/%.o Makefile $(BUILD_DIR)/hot
	$(N64_OBJCOPY) $(HOT:%=--rename-section .text.%=.text) $< $@
$(BUILD_DIR)/rewarped64.elf: $(LINKED)
rewarped64.z64: N64_ROM_TITLE = "Rewarped 64"
rewarped64.z64: N64_ROM_SAVETYPE = sram1m
rewarped64.z64: $(BUILD_DIR)/rewarped64.dfs

# The sound checks as a ROM without the game (see test_sound.c): make -C n64 test_sound.z64
$(BUILD_DIR)/test_sound.o: CFLAGS += -I../runtime -Wno-error
$(BUILD_DIR)/test_sound.o: ../runtime/test_spu.c
$(BUILD_DIR)/test_sound.elf: $(BUILD_DIR)/test_sound.o $(BUILD_DIR)/sound.o $(BUILD_DIR)/rsp_sound.o $(BUILD_DIR)/rt_spu.o
test_sound.z64: N64_ROM_TITLE = "Sound checks"

clean:
	rm -rf $(BUILD_DIR) rewarped64.z64 test_sound.z64

-include $(wildcard $(BUILD_DIR)/*.d)
