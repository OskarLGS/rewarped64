/* find_entry (800142B4): where an entry of a level file is in memory. Things in the game point at entries
 * through a reference word: either still the entry's name (odd), or, once looked up, the address of the
 * entry's record, whose first word is where the entry is when its page is loaded (odd while it is not).
 * The second argument says whether the first is the reference or already the record; a third, when not
 * zero, asks for the page to be kept (counted as in use).
 *
 * Ours does the common case: the name already looked up, the page loaded, nothing to count. Anything else
 * (the lookup by name, loading a page, counting) is left to the original, which calls the code that pages
 * from the disc; ours then answers 0 having touched nothing. A reference with the special value that means
 * "no entry" answers -10, as the original does. Only v0 changes. */
#include "parts.h"

int entry_address(uint32_t ref, uint32_t flags, uint32_t keep, uint32_t *at) /* 1 with *at, or 0: the original's case */
{
    uint32_t record = ref, w;

    if (!(flags & 2)) {
        w = mem_r32(record);
        if (w == 0x6396347Fu) { *at = (uint32_t)-10; return 1; }
        if (w & 1) return 0;
        record = w;
    }
    w = mem_r32(record);
    if ((w & 1) || keep) return 0;
    *at = w;
    return 1;
}

int find_entry(void)
{
    return entry_address(cpu.r[A0], cpu.r[A1], cpu.r[A2], &cpu.r[V0]);
}
