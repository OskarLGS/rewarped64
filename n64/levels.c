/* The code of the level files, translated, all of it in the cartridge (docs/06, "Code from level files"). Each piece has its
 * place in level_room (tools/levelcode.py) and is brought there when the game first runs it (level_ready, runtime/interp.c). */
#include <malloc.h>
#include <stdlib.h>
#include <libdragon.h>
#include "r64.h"
#include "level_places.h"

uint8_t level_room[LEVEL_ROOM] __attribute__((section(".level_room"), aligned(0x4000))); /* a turn of the instruction cache: so that tools/cachetrace can count on where each piece falls in it. A section of its own (Makefile): among the other variables it made all of them start on such a multiple */
#ifdef R64_FOUR /* of its own, for a ROM may have both programs (choose.c) */
#define LEVELS_FILE "levels4.bin"
#else
#define LEVELS_FILE "levels.bin"
#endif
#define TEXT(x) #x
#define TEXT_OF(x) TEXT(x)
__asm__(".globl level_room_bytes\nlevel_room_bytes = " TEXT_OF(LEVEL_ROOM)); /* for guest_vector (mem.S): translated code lives here too */

/* Two holes that the alignment leaves, other ones with every build: before level_room, 0 to 16 KB, and before the small variables, 0 to 8 KB. They are
 * for what is made once and never given back. The one with more room is taken, so that the long lists find theirs; what does not fit comes from the heap. */
void *lasting(uint32_t n)
{
    extern uint8_t before_levels[], before_small[], scratch[]; /* (n64/Makefile; scratch is the first of the small variables) */
    static struct { uint8_t *at, *end; } hole[2];
    uint8_t *p;
    int k;
    if (!hole[0].at) {
        hole[0].at = (uint8_t *)(((uintptr_t)before_levels + 15) & ~(uintptr_t)15); hole[0].end = level_room;
        hole[1].at = (uint8_t *)(((uintptr_t)before_small + 15) & ~(uintptr_t)15); hole[1].end = scratch;
    }
    n = (n + 15) & ~15u; /* whole lines of the data cache */
    k = hole[1].end - hole[1].at > hole[0].end - hole[0].at;
    p = hole[k].at;
    if ((int)n > hole[k].end - p) return memalign(16, n);
    hole[k].at = p + n;
    return p;
}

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
