# N64 build. Needs libdragon and its toolchain; N64_INST says where (see docs/06).
# From the MSYS2 UCRT64 shell:  make -C n64 IMAGE=<pack>   (made with tools/pack.py: see docs/08)
# The ROM contains the game: it is for your own use and must never be published.
REGION ?= usa
BUILD_DIR = ../build/n64
include $(N64_INST)/include/n64.mk
# Extra compiler options go in EXTRA (make -C n64 EXTRA="-DPROFILE=900"). Never N64_CFLAGS+=... on the
# command line: that replaces the SDK's own options (processor, optimisation, a section per function)
# instead of adding to them, and the program comes out slower with no warning.
# The first two games (docs/12), extracted to extracted/usa1 and extracted/usa2: their own switches, and the PSX's
# drive and controller port imitated, because the libraries done by hand are the third game's.
ifneq (,$(filter usa1 usa2,$(REGION)))
DRIVE = 1
HW = 1
N64_CFLAGS += -DR64_FIRST_GAMES$(if $(filter usa1,$(REGION)), -DR64_OLD_PAGES, -DR64_SECOND_GAME)
N64_RSPASFLAGS += $(if $(filter usa2,$(REGION)),-DR64_SECOND_GAME) -DR64_FIRST_GAMES # rsp_object.S, rsp_sound.S
endif
# The European and the Japanese disc (docs/11, "The other two discs"): our functions by hand with their addresses, and the lists of
# them, written by tools/handfor.py in HAND. DISCS: the ones of which everything is by hand and in the cartridge, as the USA one.
DISCS = usa eur jpn
HAND = $(if $(filter eur jpn,$(REGION)),../build/$(REGION)/hand)
LISTS = $(or $(HAND),../runtime)
N64_CFLAGS += $(if $(filter eur,$(REGION)),-DR64_EUR) $(if $(filter jpn,$(REGION)),-DR64_JPN)
# The sound chip without its 512 KB: the recordings are read from the cartridge as they sound (runtime/spu_cart.c, docs/06).
# IMAGE has to be a pack made with tools/pack.py <image> <out> nodemo sounds. SOUND_CART= puts the chip's memory back.
SOUND_CART ?= $(if $(filter test_sound.z64,$(MAKECMDGOALS)),,$(if $(filter $(DISCS),$(REGION)),1))
N64_CFLAGS += $(if $(SOUND_CART),-DSOUND_CART)
# The same for the 512 KB of textures (runtime/gpu_cart.c): the pack with textures too (nodemo sounds textures). TEXTURE_CART= puts them back.
TEXTURE_CART ?= $(if $(filter $(DISCS),$(REGION)),1)
N64_CFLAGS += $(if $(TEXTURE_CART),-DTEXTURE_CART)
# The SDK fills every variable that the C leaves unset with a pattern, to show mistakes: here it is code and time
# in the busiest places (docs/06, "What the compiler was told").
N64_CFLAGS += -ftrivial-auto-var-init=uninitialized
N64_CFLAGS += -DR64_NEVER_ISOLATED -DR64_SMALL $(EXTRA) $(if $(SNAPSHOT),-DR64_SNAPSHOTS) $(if $(DRIVE),,-DR64_NO_DRIVE) $(if $(HW),,-DR64_NO_HW) $(if $(CHECKS),,-DR64_FEW)

EXE := $(firstword $(wildcard ../extracted/$(REGION)/S[CL][UEP][SM]_*.* ../extracted/$(REGION)/PAPX_*.*))
# No CD drive: the CD library's calls are done by hand (runtime/n_cd.c, docs/08). DRIVE=1 puts the drive back, to compare.
RUNTIME = interp bios hw $(if $(DRIVE),cdrom) pack $(if $(filter usa1,$(REGION)),pack_old) gte gpu pad cardfs spu $(if $(SOUND_CART),spu_cart) $(if $(TEXTURE_CART),gpu_cart) world objects log natives snapshot $(patsubst ../runtime/%.c,%,$(wildcard ../runtime/n_*.c))
# Every function of the USA disc's program is written by hand: nothing translated is linked, only the table of the ways in to
# ours (tools/recomp_ways.py, docs/11, "Batch 28"). With the drive or the controllers' port back, their libraries are the original's.
ALL_OURS = $(if $(DRIVE)$(HW),,$(filter $(DISCS),$(REGION)))
N64_CFLAGS += $(if $(ALL_OURS),-DR64_ALL_OURS)
# The bottom of the game's memory only in the pieces somebody looks at (guest.c; docs/14, "The holes given back"). PIECES= has all of it.
PIECES ?= $(ALL_OURS)
N64_CFLAGS += $(if $(PIECES),-DR64_PIECES)
N64_ASFLAGS += $(if $(PIECES),-DR64_PIECES) # (mem.S)
# FOUR=1: what a console without the Expansion Pak needs (docs/14, "The build for 4 MB"): the memory by pieces and every room smaller.
ifneq (,$(FOUR))
# (the European pictures have 256 lines and no black ones: 80 KB more for the two)
POOL ?= $(if $(filter eur,$(REGION)),816,880)
N64_RSPASFLAGS += -DR64_FOUR # rsp_scene.S: where a palette is
# (what each disc's program leaves goes to scenery kept and to places for textures: docs/14, "What was left over")
ROOMS ?= -DSCREEN_PICTURES=2 -DRUN_ROOM=528 -DSCENE_MOST=1536 -DOBJECT_ROOM=0x40000 $(if $(filter eur,$(REGION)),-DSCENE_ROOM=2048 -DTILE_UNITS=616,$(if $(filter jpn,$(REGION)),-DSCENE_ROOM=2048 -DTILE_UNITS=600,-DSCENE_ROOM=2432 -DTILE_UNITS=596))
N64_CFLAGS += -DR64_FOUR $(ROOMS)
endif
# POOL=<KB>: all of it by pieces, the level pages too, in so much memory (pool.c; docs/14). It wants a pack made with cut.
N64_CFLAGS += $(if $(POOL),-DR64_POOL=$(POOL))
N64_ASFLAGS += $(if $(POOL),-DR64_POOL) $(filter -DCOUNT_REFILLS,$(EXTRA))
# Big lights on a layer of their own (docs/09), when the player wants them (page.c). LIGHT_LAYER= leaves it out; the build for 4 MB has no room for it.
LIGHT_LAYER ?= $(if $(FOUR),,$(TEXTURE_CART))
N64_CFLAGS += $(if $(LIGHT_LAYER),-DLIGHT_LAYER)
PARTS = $(if $(ALL_OURS),,0 1 2 3 4 5 6 7) # the translated functions, in parts compiled side by side (tools/recomp.py)
OBJS = $(BUILD_DIR)/main.o $(BUILD_DIR)/page.o $(BUILD_DIR)/print.o $(BUILD_DIR)/splash.o $(BUILD_DIR)/draw.o $(BUILD_DIR)/sound.o $(BUILD_DIR)/rsp_sound.o $(BUILD_DIR)/rsp_scene.o $(BUILD_DIR)/rsp_object.o $(if $(filter usa1 usa2,$(REGION)),,$(BUILD_DIR)/rsp_land.o $(BUILD_DIR)/rsp_sea.o) $(if $(LIGHT_LAYER),$(BUILD_DIR)/rsp_light.o) $(if $(filter usa1,$(REGION)),$(BUILD_DIR)/first_obj.o $(BUILD_DIR)/rsp_first_obj.o) $(BUILD_DIR)/mem.o $(BUILD_DIR)/guest.o $(if $(POOL),$(BUILD_DIR)/pool.o) $(RUNTIME:%=$(BUILD_DIR)/rt_%.o) $(BUILD_DIR)/recomp.o $(PARTS:%=$(BUILD_DIR)/recomp_p%.o) $(BUILD_DIR)/recomp_module.o $(if $(CARTRIDGE_LEVELS),$(BUILD_DIR)/levels.o)
PYTHON ?= $(firstword $(wildcard /c/Python3*/python.exe) python3)
# All the level files' code translated and in the cartridge, a level's at a time in memory (below; docs/06, "Code from level
# files"). The other discs have only the pieces of LEVEL_CODE, always in memory.
CARTRIDGE_LEVELS = $(filter $(DISCS),$(REGION))
N64_CFLAGS += $(if $(CARTRIDGE_LEVELS),-DR64_CARTRIDGE_LEVELS)
# The runtime is small and hot: -O2. The translated code is big, and memory is what the console lacks: -Os
# (all of it at -O2 takes 128 KB more and is not faster: 0 to 1%, measured on 22-12-2026).
OPT ?= -O2
R64_CFLAGS = $(N64_CFLAGS) -Wno-error $(OPT) -I../runtime

.DEFAULT_GOAL := all
# INSPECTOR=1: the SDK's own pages when the program stops by mistake, in place of our one (print.c). 9 KB.
$(BUILD_DIR)/print.o: CFLAGS += -Os $(if $(INSPECTOR),-DINSPECTOR)
# Objects are rebuilt when the options change (make only looks at file dates otherwise).
# A folder is of one disc: an object of another (its addresses are not these) would go in the ROM without a word (docs/11, "The other two discs")
ifeq (,$(filter clean,$(MAKECMDGOALS)))
ifneq (,$(filter-out $(REGION),$(shell cat $(BUILD_DIR)/disc 2>/dev/null)))
$(error $(BUILD_DIR) has the disc "$(shell cat $(BUILD_DIR)/disc)", not "$(REGION)": give BUILD_DIR another folder, or delete that one)
endif
$(shell mkdir -p $(BUILD_DIR) && echo $(REGION) > $(BUILD_DIR)/disc)
endif
$(BUILD_DIR)/options: FORCE
	@mkdir -p $(BUILD_DIR)
	@[ "$$(cat $@ 2>/dev/null)" = "$(EXTRA) $(OPT) $(if $(SNAPSHOT),snapshots) $(if $(DRIVE),drive) $(if $(HW),hw) $(if $(CHECKS),checks) $(LEVEL_CODE) $(CARTRIDGE_LEVELS) $(if $(SOUND_CART),cart) $(if $(TEXTURE_CART),textures) $(if $(PIECES),pieces) $(if $(POOL),pool$(POOL)) $(if $(FOUR),four $(ROOMS)) $(if $(INSPECTOR),inspector)" ] || echo "$(EXTRA) $(OPT) $(if $(SNAPSHOT),snapshots) $(if $(DRIVE),drive) $(if $(HW),hw) $(if $(CHECKS),checks) $(LEVEL_CODE) $(CARTRIDGE_LEVELS) $(if $(SOUND_CART),cart) $(if $(TEXTURE_CART),textures) $(if $(PIECES),pieces) $(if $(POOL),pool$(POOL)) $(if $(FOUR),four $(ROOMS)) $(if $(INSPECTOR),inspector)" > $@
FORCE:
$(OBJS): $(BUILD_DIR)/options Makefile
$(BUILD_DIR)/rsp_land.o $(BUILD_DIR)/rsp_sea.o: rsp_surface.inc

# What the start-up screen says about this build (splash.c). Written again only when it changes.
# (MSYS2's shell does not see Git for Windows)
VERSION := $(shell PATH="$$PATH:/c/Program Files/Git/cmd"; git describe --always --dirty=+ 2>/dev/null || echo unknown; git log -1 --format=%cs 2>/dev/null)
$(BUILD_DIR)/build.h: FORCE
	@mkdir -p $(BUILD_DIR)
	@printf '#define BUILD_VERSION "%s"\n#define BUILD_DISC "%s"\n#define BUILD_OPTIONS "%s"\n' "$(strip $(VERSION))" "$(REGION) $(notdir $(EXE))" "$(subst -D,,$(strip $(EXTRA) $(OPT)))" > $@.new
	@cmp -s $@.new $@ && rm $@.new || mv $@.new $@
$(BUILD_DIR)/splash.o: $(BUILD_DIR)/build.h
$(BUILD_DIR)/splash.o: CFLAGS += -I../runtime -I$(BUILD_DIR)

# The ROM lands next to this file (libdragon's rules want it so); *.z64 is ignored by git.
all: rewarped64.z64

# SHOT=<frame>: EXTRA=-DDUMP_PICTURE=<frame> without compiling anything but main.c again (tools/look.py)
$(BUILD_DIR)/shot: FORCE
	@mkdir -p $(BUILD_DIR)
	@[ "$$(cat $@ 2>/dev/null)" = "$(SHOT)" ] || echo "$(SHOT)" > $@
$(BUILD_DIR)/main.o: $(BUILD_DIR)/shot
$(BUILD_DIR)/main.o: CFLAGS += $(if $(SHOT),-DDUMP_PICTURE=$(SHOT))
$(BUILD_DIR)/first_obj.o: CFLAGS += -DHAND
$(BUILD_DIR)/main.o $(BUILD_DIR)/draw.o $(BUILD_DIR)/first_obj.o $(BUILD_DIR)/guest.o $(BUILD_DIR)/pool.o: CFLAGS += -I../runtime
$(BUILD_DIR)/page.o: CFLAGS += -I../runtime -Os
# Our page of options over the game's pause (page.c): only where it is known how this disc's game says that it is paused.
$(BUILD_DIR)/main.o $(BUILD_DIR)/page.o: CFLAGS += $(if $(filter usa jpn,$(REGION)),-DOUR_PAGE) $(if $(filter eur,$(REGION)),-DOUR_PAGE -DLANGUAGES)
$(BUILD_DIR)/rt_n_%.o: R64_CFLAGS += -DHAND # functions rewritten by hand: straight to the game's memory (r64.h)
# Called once a picture for each object, and by then gone from the instruction cache: what they cost is being brought in, so small
# is fast (docs/11). These stay as the rest of the runtime:
FAST = cd draw_stars draw_streaks emit_triangle first_object first_object_fade first_scenery hw multiply_matrix open_page property_length property_value read_property scale_to_fit script second_script script_operand script_operand_address sine_cosine wake
$(patsubst ../runtime/n_%.c,$(BUILD_DIR)/rt_n_%.o,$(filter-out $(FAST:%=../runtime/n_%.c),$(wildcard ../runtime/n_*.c))): R64_CFLAGS += -Os
# The code of the level files by hand (runtime/level_natives.txt): as those, but it goes with its piece, not in the program
LEVEL_HANDS = $(patsubst ../runtime/%.c,$(BUILD_DIR)/rt_%.o,$(wildcard ../runtime/l_*.c))
$(BUILD_DIR)/rt_l_%.o: R64_CFLAGS += -DHAND -Os -mno-local-sdata # what is theirs goes with the piece, too far from the program's small data
ifneq (,$(HAND))
$(HAND)/done: ../tools/handfor.py ../tools/otherdisc.py level_use.txt $(wildcard ../runtime/*.txt ../runtime/[nl]_*.c ../runtime/*.h) $(EXE)
	$(PYTHON) -I ../tools/handfor.py $(firstword $(wildcard ../extracted/usa/SCUS_*.*)) $(EXE) $(HAND)
	@touch $@
$(HAND)/natives.txt $(HAND)/level_natives.txt $(HAND)/level_use.txt $(patsubst ../runtime/%,$(HAND)/%,$(wildcard ../runtime/[nl]_*.c)): $(HAND)/done ;
$(BUILD_DIR)/rt_n_%.o: $(HAND)/n_%.c $(wildcard ../runtime/*.h)
	@mkdir -p $(BUILD_DIR)
	$(CC) -c $(R64_CFLAGS) -o $@ $<
$(BUILD_DIR)/rt_l_%.o: $(HAND)/l_%.c $(wildcard ../runtime/*.h)
	@mkdir -p $(BUILD_DIR)
	$(CC) -c $(R64_CFLAGS) -o $@ $<
endif
$(BUILD_DIR)/rt_%.o: ../runtime/%.c $(wildcard ../runtime/*.h)
	@mkdir -p $(BUILD_DIR)
	$(CC) -c $(R64_CFLAGS) -o $@ $<
# The PC's Makefile makes this file too. Without this rule a ROM built right after changing the translator kept the old code
RECOMP = ../build/$(REGION)/recomp
$(RECOMP).c $(PARTS:%=$(RECOMP)_p%.c) $(if $(ALL_OURS),$(RECOMP)_ways.c $(RECOMP)_ways.ld) &: ../tools/recomp.py ../tools/recomp_ways.py ../tools/analyze.py $(LISTS)/natives.txt
	@mkdir -p ../build/$(REGION)
	HAND=$(HAND) $(PYTHON) -I ../tools/recomp.py $(EXE) $(RECOMP).c
$(BUILD_DIR)/recomp.o: $(RECOMP)$(if $(ALL_OURS),_ways).c ../runtime/r64.h
	@mkdir -p $(BUILD_DIR)
	$(CC) -c $(R64_CFLAGS) -Os -Wno-unused-label -o $@ $<
ifneq (,$(ALL_OURS))
$(BUILD_DIR)/rewarped64.elf $(BUILD_DIR)/test_memory.elf: N64_LDFLAGS += $(RECOMP)_ways.ld
$(BUILD_DIR)/rewarped64.elf $(BUILD_DIR)/test_memory.elf: $(RECOMP)_ways.ld
endif
$(BUILD_DIR)/recomp_p%.o: ../build/$(REGION)/recomp_p%.c ../runtime/r64.h $(BUILD_DIR)/options
	@mkdir -p $(BUILD_DIR)
	$(CC) -c $(R64_CFLAGS) -Os -Wno-unused-label -o $@ $<

# Of the code in level files, the extra code file and the pieces listed here (by sum, as
# tools/recomp_levels.py prints them) are translated; the interpreter runs the rest, same result.
# All of it is 1.6 MB compiled for this console: no room. Chosen by what runs most for the
# memory it takes (R64_UNITS in the trace; docs/06, "Code from level files").
LEVEL_CODE ?= $(LEVEL_CODE_$(REGION))
# Second game (USA): the pieces that run most in the river demo (second1.rec frames 8,520-8,880)
LEVEL_CODE_usa2 = BD03D2000AEB1F23,6AA42A2AE2D8587B,09500265BF23D465,EE40ADAA5F75527A,57D55E77A1EC89CB
ifeq (,$(CARTRIDGE_LEVELS))
$(BUILD_DIR)/rewarped64.elf: $(LEVEL_HANDS)
$(BUILD_DIR)/recomp_module.c: ../tools/recomp_levels.py ../tools/recomp.py $(LISTS)/level_natives.txt $(BUILD_DIR)/options
	@mkdir -p $(BUILD_DIR)
	HAND=$(HAND) $(PYTHON) -I ../tools/recomp_levels.py ../extracted/$(REGION) $@ module=$(LEVEL_CODE)
$(BUILD_DIR)/recomp_module.o: $(BUILD_DIR)/recomp_module.c ../runtime/r64.h
	$(CC) -c $(R64_CFLAGS) -Os -Wno-unused-label -o $@ $<
else
# Four files with the pieces and one with the tables that find them; the pieces are not linked with the program but, once it
# is, each on its own for its place in level_room, and go in one file of the ROM.
# (enough for all that run together in a level, on the three discs: levelcode.py says how much cannot be there at once, and has to say 0)
LEVEL_ROOM_KB ?= 104
LEVEL_USE = $(if $(HAND),$(HAND)/)level_use.txt
LEVEL_PARTS = $(BUILD_DIR)/recomp_module_0 $(BUILD_DIR)/recomp_module_1 $(BUILD_DIR)/recomp_module_2 $(BUILD_DIR)/recomp_module_3
$(BUILD_DIR)/recomp_module.c $(LEVEL_PARTS:%=%.c) $(BUILD_DIR)/recomp_module.txt &: ../tools/recomp_levels.py ../tools/recomp.py $(LISTS)/level_natives.txt $(BUILD_DIR)/options
	@mkdir -p $(BUILD_DIR)
	HAND=$(HAND) $(PYTHON) -I ../tools/recomp_levels.py ../extracted/$(REGION) $(BUILD_DIR)/recomp_module.c cartridge
$(LEVEL_PARTS:%=%.o): %.o: %.c ../runtime/r64.h $(BUILD_DIR)/options Makefile
	$(CC) -c $(R64_CFLAGS) -Os -Wno-unused-label -o $@ $<
$(BUILD_DIR)/level_places.h: ../tools/levelcode.py $(LEVEL_USE) $(LEVEL_PARTS:%=%.o) $(LEVEL_HANDS) $(BUILD_DIR)/recomp_module.txt
	$(PYTHON) -I ../tools/levelcode.py place $(BUILD_DIR)/recomp_module.txt $(LEVEL_USE) $(LEVEL_ROOM_KB) $@ $(LEVEL_PARTS:%=%.o) $(LEVEL_HANDS)
$(BUILD_DIR)/recomp_module.o: $(BUILD_DIR)/recomp_module.c $(BUILD_DIR)/level_places.h ../runtime/r64.h
	$(CC) -c $(R64_CFLAGS) -I$(BUILD_DIR) -Os -Wno-unused-label -o $@ $<
$(BUILD_DIR)/levels.o: $(BUILD_DIR)/level_places.h
$(BUILD_DIR)/levels.o: CFLAGS += -I../runtime -I$(BUILD_DIR)
$(BUILD_DIR)/levels.bin: $(BUILD_DIR)/rewarped64.elf $(LEVEL_PARTS:%=%.o) $(LEVEL_HANDS)
	$(PYTHON) -I ../tools/levelcode.py bind $(BUILD_DIR)/recomp_module.txt $(BUILD_DIR)/level_places.h $< $@ $(LEVEL_PARTS:%=%.o) $(LEVEL_HANDS)
$(BUILD_DIR)/rewarped64.dfs: $(BUILD_DIR)/levels.bin
# what only the pieces call has to be in the program all the same
$(BUILD_DIR)/rewarped64.elf: N64_LDFLAGS += -u run_slow -u interp_touched -u op_mult -u recomp_bad -u interp_attend -u interp_tick
endif

# The files the program opens as rom:/game.exe and rom:/disc.bin
N64_MKDFS_ROOT = $(BUILD_DIR)/filesystem
# (the image is not listed as a prerequisite: its name usually has spaces, which make cannot handle)
# (made again when REC, SNAPSHOT or IMAGE change: files, below, remembers them as options does the compiler's)
$(BUILD_DIR)/files: FORCE
	@mkdir -p $(BUILD_DIR)
	@[ "$$(cat $@ 2>/dev/null)" = "$(IMAGE) $(REC) $(SNAPSHOT)" ] || echo "$(IMAGE) $(REC) $(SNAPSHOT)" > $@
$(BUILD_DIR)/rewarped64.dfs: $(EXE) ../assets/logo.png ../tools/splash.py ../tools/page.py $(BUILD_DIR)/files
	@mkdir -p $(N64_MKDFS_ROOT)
	$(if $(SOUND_CART),@tail -c 16 "$(IMAGE)" | grep -aq R64O || { echo 'IMAGE has no recordings apart: make it with tools/pack.py <image> <out> nodemo sounds (or build with SOUND_CART=)'; exit 1; })
	$(if $(TEXTURE_CART),@tail -c 32 "$(IMAGE)" | grep -aq R64T || { echo 'IMAGE has no textures apart: make it with tools/pack.py <image> <out> nodemo sounds textures'; exit 1; })
	# SNAPSHOT=<file>: the ROM starts where the PC's trace left the game (make snapshot, docs/06), with REC played from that frame.
	# Compressed (3.8 MB become 2.2): over about 64 MB of ROM ares turns its debug channel off.
	rm -f $(N64_MKDFS_ROOT)/snap.bin
	if [ -n "$(SNAPSHOT)" ]; then cp "$(SNAPSHOT)" $(BUILD_DIR)/snap.bin && $(N64_BINDIR)/mkasset -c 1 -o $(N64_MKDFS_ROOT) $(BUILD_DIR)/snap.bin; fi
	$(PYTHON) -I ../tools/splash.py ../assets/logo.png $(N64_MKDFS_ROOT)/logo.bin 208 144
	# what our page of options is painted with (page.c): the letters are the disc's own
	rm -f $(N64_MKDFS_ROOT)/page.bin
	$(if $(filter usa eur jpn,$(REGION)),$(PYTHON) -I ../tools/page.py ../assets/logo.png $(dir $(EXE))S0/S0000002.NSF $(N64_MKDFS_ROOT)/page.bin $(if $(TEXTURE_CART),192 136,160 90))
	cp "$(EXE)" $(N64_MKDFS_ROOT)/game.exe
	cp "$(IMAGE)" $(N64_MKDFS_ROOT)/disc.bin
	# REC=<recording>: a pad recording the ROM plays instead of reading the controller (for looking at a level without hands)
	if [ -n "$(REC)" ]; then cp "$(REC)" $(N64_MKDFS_ROOT)/pad.rec; else : > $(N64_MKDFS_ROOT)/pad.rec; fi
	# STICKS=<file>: the controller with sticks for that recording, 5 bytes a frame (tools/padlog.py, or the PC's input.sticks)
	if [ -n "$(STICKS)" ]; then cp "$(STICKS)" $(N64_MKDFS_ROOT)/pad.sticks; else rm -f $(N64_MKDFS_ROOT)/pad.sticks; fi
	rm -f $(N64_MKDFS_ROOT)/levels.bin $(N64_MKDFS_ROOT)/levels4.bin
	$(if $(CARTRIDGE_LEVELS),cp $(BUILD_DIR)/levels.bin $(N64_MKDFS_ROOT)/levels$(if $(FOUR),4).bin)
	$(N64_MKDFS) $@ $(N64_MKDFS_ROOT) >/dev/null

# Where code sits matters on this console (docs/06): code.ld says what goes where, and is put inside the SDK's linker script.
N64_LDFLAGS := $(subst -Tn64.ld,-T$(BUILD_DIR)/n64.ld,$(N64_LDFLAGS))
# The American discs go by the order in code_usa*.ld instead, unless LAYOUT=hand: worked out from what really runs (docs/06,
# "Placed from what really happens"); sh tools/cachetrace/again.sh makes it again after a change. AT(n) there: go on at n bytes
# from the start. If the program has grown past it, a whole turn of the instruction cache farther (16 KB), where everything
# has its place again; three turns at most, or it stays where it falls. Those turns are holes: `layout.py refill` closes them.
# code_usa4.ld: the same places, filled for FOUR=1, which has not the same functions and where 16 KB are a great deal.
# code_eur4.ld and code_jpn4.ld: for the same reason each of the other two discs has its own there.
LAYOUT ?= $(if $(filter usa eur jpn usa1 usa2,$(REGION)),traced,hand)
ORDER = $(if $(filter traced,$(LAYOUT)),code_$(REGION)$(if $(FOUR),4).ld,code.ld)
TURNS = sed -e 's/^AT(\(0x[0-9A-F]*\))/. = ALIGN(32); . = . <= \1 ? \1 : . <= \1 + 0x4000 ? \1 + 0x4000 : . <= \1 + 0x8000 ? \1 + 0x8000 : . <= \1 + 0xC000 ? \1 + 0xC000 : .;/'
IN_SCRIPT = sed -e '/\*(\.boot)/r $(1)' -e '/^ *\.bss : {/r data.ld' -e 's/^ *\.sdata : {/    before_small = .;\n    . = ALIGN(0x2000);\n&/' -e 's/^ *_gp = .*/&\n        *(.sdata.first)/' \
	  -e '/^ *__bss_end = \.;/d' -e 's/^ *end = \.;/    before_levels = .;\n    .level_room (NOLOAD) : { *(.level_room) } :main\n    gap_before_ram = .;\n    .guest_ram (NOLOAD) : { *(.guest_ram) } :main\n    __bss_end = .;\n&/' $(N64_LIBDIR)/n64.ld
CODE_LD = $(ORDER)
# With 4 MB there is no memory for such holes, and a function that grows by a line can open three. So there it is linked twice: the
# first time only to know how long everything is, and the holes are filled with that.
ifneq (,$(and $(FOUR),$(filter traced,$(LAYOUT))))
CODE_LD = $(BUILD_DIR)/filled.ld
$(BUILD_DIR)/code.ld: $(BUILD_DIR)/filled.ld
$(BUILD_DIR)/filled.ld: $(OBJS) $(if $(CARTRIDGE_LEVELS),,$(LEVEL_HANDS)) $(if $(ALL_OURS),$(RECOMP)_ways.ld) $(ORDER) data.ld ../tools/cachetrace/layout.py Makefile
	$(TURNS) $(ORDER) > $(BUILD_DIR)/first_code.ld
	$(call IN_SCRIPT,$(BUILD_DIR)/first_code.ld) > $(BUILD_DIR)/first.ld
	$(CXX) -o $(BUILD_DIR)/first.elf $(filter %.o,$^) -lc -mabi=o64 $(patsubst %,-Wl$(COMMA)%,$(subst $(BUILD_DIR)/n64.ld,$(BUILD_DIR)/first.ld,$(LDFLAGS))) -Wl,-Map=$(BUILD_DIR)/first.map
	$(PYTHON) -I ../tools/cachetrace/layout.py refill $(BUILD_DIR)/first.map $(ORDER) > $@.new
	rm $(BUILD_DIR)/first.elf; mv $@.new $@
endif
$(BUILD_DIR)/code.ld: FORCE
	@mkdir -p $(BUILD_DIR)
	@$(TURNS) $(CODE_LD) > $@.new
	@cmp -s $@.new $@ && rm $@.new || mv $@.new $@
$(BUILD_DIR)/n64.ld: $(N64_LIBDIR)/n64.ld $(BUILD_DIR)/code.ld data.ld Makefile
	@mkdir -p $(BUILD_DIR)
	$(call IN_SCRIPT,$(BUILD_DIR)/code.ld) > $@
$(BUILD_DIR)/rewarped64.elf: $(OBJS) $(BUILD_DIR)/n64.ld
$(BUILD_DIR)/rewarped64.elf: N64_LDFLAGS += --wrap sbrk  # memory for the start-up screen on a console with 4 MB (splash.c)
rewarped64.z64: N64_ROM_TITLE = "Rewarped 64"
rewarped64.z64: N64_ROM_SAVETYPE = sram1m
# an emulator chooses the console by it (a remark on the same line would leave a space in the value)
rewarped64.z64: N64_ROM_REGION = $(if $(filter eur,$(REGION)),P)
rewarped64.z64: N64_ROM_CONTROLLER1 = n64,pak=rumble  # saved games are in the cartridge: the controller's slot is for vibration (emulators and flashcarts read this)
rewarped64.z64: $(BUILD_DIR)/rewarped64.dfs

# make -C n64 both IMAGE=<pack made with cut>: one ROM for consoles with 4 MB and with 8. Both programs, one after the other, the files
# they share, and first of all choose.c, which loads the one that suits (docs/14, "One ROM for both").
BOTH_DIR = $(BUILD_DIR)both
both:
	$(MAKE) FOUR=1 BUILD_DIR=$(BUILD_DIR)four rewarped64.z64
	rm -f rewarped64.z64
	$(MAKE) FOUR= POOL= BUILD_DIR=$(BUILD_DIR) rewarped64.z64
	$(MAKE) BUILD_DIR=$(BUILD_DIR) joined
joined: N64_ROM_TITLE = "Rewarped 64"
joined: N64_ROM_SAVETYPE = sram1m
joined: N64_ROM_REGION = $(if $(filter eur,$(REGION)),P)
joined: N64_ROM_CONTROLLER1 = n64,pak=rumble
joined:
	rm -rf $(BOTH_DIR); mkdir -p $(BOTH_DIR)
	ln $(BUILD_DIR)/filesystem/* $(BUILD_DIR)four/filesystem/levels4.bin $(BOTH_DIR) 2>/dev/null || cp $(BUILD_DIR)/filesystem/* $(BUILD_DIR)four/filesystem/levels4.bin $(BOTH_DIR)
	$(N64_MKDFS) $(BOTH_DIR).dfs $(BOTH_DIR) >/dev/null
	$(N64_CC) -march=vr4300 -mtune=vr4300 -mabi=o64 -mno-abicalls -G0 -ffreestanding -fno-builtin -Os -Wall -nostdlib -Wl,-T,choose.ld -Wl,--build-id=none -o $(BOTH_DIR).elf choose.c
	$(N64_STRIP) -s $(BOTH_DIR).elf
	rm -f rewarped64.z64
	$(N64_TOOL) $(N64_TOOLFLAGS) --toc --output rewarped64.z64 --align 256 $(BOTH_DIR).elf --align 256 $(BUILD_DIR)/rewarped64.elf.stripped --align 256 $(BUILD_DIR)four/rewarped64.elf.stripped --align 16 $(BOTH_DIR).dfs
	$(if $(strip $(N64_ED64ROMCONFIGFLAGS)),$(N64_ED64ROMCONFIG) $(N64_ED64ROMCONFIGFLAGS) rewarped64.z64)
.PHONY: both joined

# The sound checks as a ROM without the game (see test_sound.c): make -C n64 test_sound.z64
$(BUILD_DIR)/test_sound.o: CFLAGS += -I../runtime -Wno-error
$(BUILD_DIR)/test_sound.o: ../runtime/test_spu.c
$(BUILD_DIR)/test_sound.elf: $(BUILD_DIR)/test_sound.o $(BUILD_DIR)/sound.o $(BUILD_DIR)/rsp_sound.o $(BUILD_DIR)/rt_spu.o $(BUILD_DIR)/n64.ld
test_sound.z64: N64_ROM_TITLE = "Sound checks"

# Translated code's way to memory against the C functions, also without the game (see test_memory.c): make -C n64 test_memory.z64
$(BUILD_DIR)/test_memory.o: CFLAGS += -I../runtime -Os
$(BUILD_DIR)/test_memory.o: ../runtime/r64.h
$(BUILD_DIR)/test_memory.elf: $(BUILD_DIR)/test_memory.o $(filter-out $(BUILD_DIR)/main.o,$(OBJS)) $(BUILD_DIR)/n64.ld
test_memory.z64: N64_ROM_TITLE = "Memory checks"

# Controller Pak checks as a ROM without the game (see test_cpak.c): make -C n64 test_cpak.z64
$(BUILD_DIR)/test_cpak.o: CFLAGS += -Wno-error
$(BUILD_DIR)/test_cpak.elf: $(BUILD_DIR)/test_cpak.o $(BUILD_DIR)/n64.ld
test_cpak.z64: N64_ROM_TITLE = "CPak checks"
test_cpak.z64: N64_ROM_SAVETYPE = none
test_cpak.z64: N64_ROM_CONTROLLER1 = n64,pak=controller

clean:
	rm -rf $(BUILD_DIR) rewarped64.z64 test_sound.z64 test_memory.z64 test_cpak.z64

-include $(wildcard $(BUILD_DIR)/*.d)
