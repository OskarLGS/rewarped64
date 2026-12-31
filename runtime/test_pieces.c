/* The parts of a page made alone (pack.c, pack_part, for n64/pool.c) against the page made whole, for every page of a pack made with cut.
 *   gcc -O2 -DR64_POOL -Iruntime -o build/test/pieces runtime/test_pieces.c && build/test/pieces build/usa/pieces.pack */
#include "pack.c"
#include <stdarg.h>
void fatal(const char *s, ...) { va_list a; va_start(a, s); vprintf(s, a); printf("\n"); exit(1); }
void mem_put(uint32_t a, const void *s, uint32_t n) { (void)a; (void)s; (void)n; } /* not called here, nor the next */
uint32_t pack_old_squeeze(const uint8_t *i, uint32_t n, uint8_t *o) { (void)i; (void)o; return n; }

int main(int argc, char **argv)
{
    static uint8_t raw[PAGE], out[4096];
    uint32_t i, k, s, tries = 0, bad = 0;
    if (argc < 2) return 2;
    cd_open(argv[1]);
    for (i = 0; i < n_extents; i++) if (extents[i * 4 + 2] == 1) for (k = 0; k < extents[i * 4 + 1]; k += 32) {
        PackMap map;
        int p = pack_page_of(extents[i * 4] + k);
        for (s = 0; s < 32; s++) pack_sector(extents[i * 4] + k + s, raw + s * 2048);
        pack_page_map((uint32_t)p, &map);
        for (s = 0; s < 64; s++) { /* not in order, and not from multiples of 4 KB: as the console asks */
            uint32_t from = (s * 2654435761u >> 16) & 0xFFFC, to = from + 4096 - (s & 1 ? from % 4096 : s * 4 % 4096);
            if (to > PAGE) to = PAGE;
            if (from < 2048 && map.only_head) to = 16 > from ? 16 : from; /* of a page of textures, only its head */
            else if (map.only_head) continue;
            memset(out, 0xDB, sizeof out);
            pack_part(&map, from, to, out);
            tries++;
            if (memcmp(out, raw + from, to - from)) { if (bad++ < 10) printf("page %d, %u to %u differs\n", p, (unsigned)from, (unsigned)to); }
        }
    }
    printf("%u parts made alone, %u differ from the whole page's\n", (unsigned)tries, (unsigned)bad);
    return bad != 0;
}
