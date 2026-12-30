/* The code of the level files, translated, all of it in the cartridge (docs/06, "Code from level files"). Each piece has its
 * place in level_room (tools/levelcode.py) and is brought there when the game first runs it (level_ready, runtime/interp.c). */
#include <libdragon.h>
#include "r64.h"
#include "level_places.h"

uint8_t level_room[LEVEL_ROOM] __attribute__((aligned(0x4000))); /* a turn of the instruction cache: so that tools/cachetrace can count on where each piece falls in it */
#ifdef R64_FOUR /* of its own, for a ROM may have both programs (choose.c) */
#define LEVELS_FILE "levels4.bin"
#else
#define LEVELS_FILE "levels.bin"
#endif
#define TEXT(x) #x
#define TEXT_OF(x) TEXT(x)
__asm__(".globl level_room_bytes\nlevel_room_bytes = " TEXT_OF(LEVEL_ROOM)); /* for guest_vector (mem.S): translated code lives here too */

void level_bring(int n)
{
    const struct level_place *p = &level_places[n];
    uint8_t *to = level_room + p->place;
    uint32_t t = C0_COUNT();
    data_cache_hit_invalidate(to, p->size);
    dma_read(to, dfs_rom_addr(LEVELS_FILE) + p->at, p->size);
    inst_cache_hit_invalidate(to, p->size);
    debugf("level code: piece %d, %lu KB, in %lu ms, frame %lu\n", n, (unsigned long)p->size >> 10, (unsigned long)(C0_COUNT() - t) / 46875, hw_frames);
}
