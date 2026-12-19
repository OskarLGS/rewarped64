# N64 build. Needs libdragon and its toolchain; N64_INST says where (see docs/06).
# From the MSYS2 UCRT64 shell:  make -C n64
BUILD_DIR = ../build/n64
include $(N64_INST)/include/n64.mk

# The ROM lands next to this file (libdragon's rules want it so); *.z64 is ignored by git.
all: rewarped64.z64

$(BUILD_DIR)/rewarped64.elf: $(BUILD_DIR)/main.o
rewarped64.z64: N64_ROM_TITLE = "Rewarped 64"

clean:
	rm -rf $(BUILD_DIR) rewarped64.z64

-include $(wildcard $(BUILD_DIR)/*.d)
