/* The first game's page opener (SCUS-94900, 80013970): a page of a level file as it came from the disc, in a0, made whole at a1.
 * Its header is 12 bytes: a mark, how many bytes are packed and how many to skip after them. Mark 0x1234: the page is
 * as it is. 0x1235: packed, by copies of what went before (11 or 3 bits: how far back and how long) and stretches of bytes as they are; the
 * page's end follows, never packed.
 *
 * On the N64 the page may be in our own pack already, open, and packing it again the way of 1996 only for this routine to open it
 * took a third of a second. There pack.c leaves a note in its place (PACK_NOTE and the page's number), and this copies it. */
#include "r64.h"
#ifdef R64_OLD_PAGES
#define at(k) mem_r8(from + (k))

int open_page(void)
{
    uint32_t from = cpu.r[A0], to = cpu.r[A1], mark = at(0) | at(1) << 8, packed, i;
    if (mark == 0x1234) {
        cpu.r[V0] = cpu.r[V1] = 0x1234;
        if (from + 12 != to) { for (i = 0; i < 0x10000; i++) mem_w8(to + i, at(i)); cpu.r[V0] = 1; cpu.r[V1] = 0xFFFF; }
        return 1;
    }
    packed = at(4) | at(5) << 8 | at(6) << 16 | at(7) << 24;
#ifdef N64
    if (mem_r32(from + 12) == PACK_NOTE) { pack_page_to(mem_r32(from + 16), to); cpu.r[V0] = mem_r8(to + 0xFFFF); cpu.r[V1] = ~0u; return 1; }
#endif
    {
        uint32_t skip = at(8) | at(9) << 8 | at(10) << 16 | at(11) << 24, left = packed;
        from += 12;
        while (left) {
            uint32_t a = at(0), n, back;
            from++;
            if (a & 0x80) {
                a = a << 8 | at(0); from++;
                back = a >> 3 & 0xFFF; n = (a & 7) == 7 ? 64 : (a & 7) + 3; left -= n;
                for (; n; n--, to++) mem_w8(to, mem_r8(to - back));
            } else {
                left -= a;
                for (n = a; n; n--, to++, from++) mem_w8(to, at(0));
            }
        }
        from += skip;
        for (i = 0x10000 - packed; i; i--, to++, from++) mem_w8(to, at(0));
    }
    cpu.r[V0] = packed < 0x10000 ? mem_r8(to - 1) : ~0u; /* what the last loop leaves */
    cpu.r[V1] = ~0u;
    return 1;
}
#endif
