/* Every sector of a packed disc, as pack.c rebuilds it, against the disc image it was made
 * from: test_pack <pack> <image>. Needs the user's own disc, so it is not part of `make test`. */
#include "r64.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void fatal(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

void mem_put(uint32_t addr, const void *src, uint32_t n) { (void)addr; (void)src; (void)n; } /* pack_page_to, not called here */

int main(int argc, char **argv)
{
    FILE *p = argc == 3 ? fopen(argv[1], "rb") : NULL, *im = argc == 3 ? fopen(argv[2], "rb") : NULL;
    static uint8_t a[2048], b[2352];
    uint32_t lba, held = 0, sectors;
    if (!p || !im || !(sectors = (uint32_t)pack_open(p))) fatal("usage: test_pack <pack> <image>");
    for (lba = 0; lba < sectors; lba++) {
        pack_sector(lba, a);
        fseek(im, (long)lba * 2352, SEEK_SET);
        if (fread(b, 1, sizeof b, im) != sizeof b) fatal("image shorter than the pack says");
        if (!memcmp(a, b + 24, 2048)) { held += a[0] || memcmp(a, a + 1, 2047); continue; }
        for (sectors = 0; sectors < 2048 && !a[sectors]; sectors++) {}
        if (sectors < 2048) fatal("sector %u differs", (unsigned)lba); /* left out on purpose: reads as zeros */
    }
    printf("packed disc checks passed (%u sectors with data, all equal to the image)\n", (unsigned)held);
    return 0;
}
