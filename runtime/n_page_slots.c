/* Level page-slot pools, reference counting, pinning, and entry-record hash lookup
 * (USA 80013C54, 80013E64, 80013ECC, 80013EFC, 80013F74, 80013FA8, 80014024, 800140C0, 8001418C, 8001439C, 8001440C,
 *      80014B04, 80014B50, 80015414, 800145A0, 8001395C, 80013A30, 80013B8C), and the ones that make room, find a run of
 * records, move pages, unload them, count and mark what is held, lay the ten buffers out (80012B00, 80012CBC, 800137AC,
 * 80013D04, 80014468, 80014650, 80014788, 800148F8, 80015230).
 * Names and meanings are guesses from what the functions read and write.
 *
 * The page manager lives at 0x80061030:
 *   +0x008  hash bucket array pointer, indexed by (entry_id >> 13) & 0x3FC
 *   +0x00C  entry record array base (8-byte {data_ptr, entry_id} records)
 *   +0x018  level index header pointer (+0x404 = entry count)
 *   +0x028  number of 0x2C-byte records starting at +0x02C (a second, smaller pool, found by a handle)
 *   +0x3C8  number of 0x2C-byte page slots starting at +0x3CC
 *   +0xA28  number of occupied page slots
 *   +0xA3C  page_id >> 1 -> slot pointer map (-0x12 = absent, -0xFF = sentinel)
 *
 * Slot fields (stride 0x2C):
 *   +0x04  s16 state (1 = free, 2 = occupied, 0x14/0x15 = auxiliary/texture)
 *   +0x06  s16 kind (0 = normal, 3/5 = permanent/special)
 *   +0x0E  s8  temporary pin count (tracked when flags & 4)
 *   +0x0F  s8  total reference count
 *   +0x14  u32 page identifier
 *   +0x18  u32 buffer/data pointer
 *   +0x28  u32 timestamp copied from 0x8003AE8C */
#include "parts.h"
#include "n_object.h"

enum {
    PAGE_MGR = 0x80061030u,
    FRAME_CLOCK = 0x8003AE8Cu,
    SLOT_STRIDE = 0x2Cu,
    SLOT_ABSENT = 0xFFFFFFEEu,
    SLOT_SENTINEL = 0xFFFFFF01u,
};

static inline uint32_t page_map_addr(uint32_t page_id)
{
    return r32(PAGE_MGR + 0xA3Cu) + ((uint32_t)((int32_t)page_id >> 1) << 2);
}

static void free_slot(uint32_t slot)
{
    mem_w16(slot + 4u, 1u);
    mem_w8(slot + 0xFu, 0u);
    mem_w8(slot + 0xEu, 0u);
    w32(page_map_addr(r32(slot + 0x14u)), SLOT_ABSENT);
}

static void release_slot(uint32_t slot)
{
    uint32_t cur = mem_r8(slot + 0xFu);
    if ((int8_t)cur <= 0) return;
    cur = (cur - 1u) & 0xFFu;
    mem_w8(slot + 0xFu, cur);
    if ((int8_t)cur > 0) return;
    if ((int16_t)mem_r16(slot + 6u) != 0) return;
    free_slot(slot);
    w32(PAGE_MGR + 0xA28u, r32(PAGE_MGR + 0xA28u) - 1u);
}

static void release_pin(uint32_t slot)
{
    uint32_t pin = mem_r8(slot + 0xEu);
    if ((int8_t)pin == 0) return;
    mem_w8(slot + 0xEu, (pin - 1u) & 0xFFu);
    release_slot(slot);
}

static uint32_t alloc_slot(uint32_t page_id, uint32_t buf, uint32_t flags, uint32_t ref_delta)
{
    int32_t count = i32(PAGE_MGR + 0x3C8u), i;
    uint32_t slot = PAGE_MGR + 0x3CCu;

    for (i = 0; i < count; i++, slot += SLOT_STRIDE) {
        if ((int16_t)mem_r16(slot + 4u) != 1) continue;
        mem_w16(slot + 4u, 2u);
        w32(slot + 0x14u, page_id);
        mem_w8(slot + 0xFu, ref_delta);
        mem_w8(slot + 0xEu, (flags & 4u) ? ref_delta : 0u);
        w32(slot + 0x18u, buf);
        w32(slot + 0x28u, r32(FRAME_CLOCK));
        w32(page_map_addr(page_id), slot);
        w32(PAGE_MGR + 0xA28u, r32(PAGE_MGR + 0xA28u) + 1u);
        return slot;
    }
    return 0u;
}

/* Allocates a free page slot and registers page_id in the lookup map (USA 80013C54). */
int alloc_page_slot(void)
{
    R[V0] = alloc_slot(R[A0], R[A1], R[A2], R[A3]);
    SPARE(COMPILED);
    return 1;
}

/* Decrements a slot's reference count, freeing it if zero and normal kind (USA 80013E64). */
int release_page_slot(void)
{
    release_slot(R[A0]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Decrements a slot's pin count and releases one reference if non-zero (USA 80013ECC). */
int release_page_pin(void)
{
    release_pin(R[A0]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

static void release_all_pins(uint32_t slot)
{
    uint32_t pin = mem_r8(slot + 0xEu);
    if ((int8_t)pin != 0) {
        uint32_t next = (mem_r8(slot + 0xFu) - pin) & 0xFFu;
        mem_w8(slot + 0xFu, next);
        mem_w8(slot + 0xEu, 0u);
        if ((int8_t)next <= 0 && (int16_t)mem_r16(slot + 6u) == 0) {
            free_slot(slot);
            w32(PAGE_MGR + 0xA28u, r32(PAGE_MGR + 0xA28u) - 1u);
        }
    }
}

/* Removes all pinned references from a slot and frees it if unused (USA 80013EFC). */
int release_all_page_pins(void)
{
    release_all_pins(R[A0]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Marks a page slot as free and clears its map entry (USA 80013F74). */
int free_page_slot(void)
{
    free_slot(R[A0]);
    SPARE(COMPILED | NO_V0);
    return 1;
}

static uint32_t hold_slot(uint32_t page_id, uint32_t buf, uint32_t flags, uint32_t ref_delta)
{
    uint32_t slot = r32(page_map_addr(page_id));

    if (slot == SLOT_ABSENT) return alloc_slot(page_id, buf, flags, ref_delta);
    if (slot != SLOT_SENTINEL) {
        if (flags & 4u)
            mem_w8(slot + 0xEu, (mem_r8(slot + 0xEu) + ref_delta) & 0xFFu);
        w32(slot + 0x18u, buf);
        mem_w8(slot + 0xFu, (mem_r8(slot + 0xFu) + ref_delta) & 0xFFu);
    }
    return slot;
}

/* Releases count references (or one pin when count < 0) on page_id; 0 when the page is not held, 1 for the sentinel
 * and for the permanent kinds, otherwise the references left plus one. */
static uint32_t unhold(uint32_t page_id, int32_t count)
{
    uint32_t slot = r32(page_map_addr(page_id));
    int32_t kind, i;

    if ((int32_t)slot >= -0xFE) return 0u;
    if (slot == SLOT_SENTINEL) return 1u;
    kind = (int16_t)mem_r16(slot + 6u);
    if (kind == 3 || kind == 5) return 1u;
    if (count < 0) release_pin(slot);
    else for (i = 0; i < count; i++) release_slot(slot);
    return (uint32_t)((int32_t)(int8_t)mem_r8(slot + 0xFu) + 1);
}

/* Finds or allocates a slot for page_id and adds ref_delta references (USA 80013FA8). */
int hold_page_slot(void)
{
    R[V0] = hold_slot(R[A0], R[A1], R[A2], R[A3]);
    SPARE(COMPILED);
    return 1;
}

/* Releases count references (or one pin when count < 0) on page_id (USA 800140C0). */
int unhold_page(void)
{
    R[V0] = unhold(R[A0], (int32_t)R[A1]);
    SPARE(COMPILED);
    return 1;
}

static uint32_t record_of(uint32_t id)
{
    uint32_t rec = r32(r32(PAGE_MGR + 8u) + ((id >> 13) & 0x3FCu));
    while (r32(rec + 4u) != id) rec += 8u;
    return rec;
}

/* Looks up an entry record by id in its hash bucket without bounds checking (USA 80014B04). */
int find_entry_record(void)
{
    R[V0] = record_of(R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* Bounds-checked entry record lookup; returns -10 when not found (USA 80014B50). */
int find_entry_record_checked(void)
{
    uint32_t id = R[A0];
    uint32_t rec = r32(r32(PAGE_MGR + 8u) + ((id >> 13) & 0x3FCu));

    if (r32(rec + 4u) != id) {
        uint32_t base = r32(PAGE_MGR + 0xCu);
        int32_t count = i32(r32(PAGE_MGR + 0x18u) + 0x404u);
        rec += 8u;
        for (;;) {
            if (((int32_t)(rec - base) >> 3) >= count) {
                R[V0] = 0xFFFFFFF6u;
                SPARE(COMPILED);
                return 1;
            }
            if (r32(rec + 4u) == id) break;
            rec += 8u;
        }
    }
    R[V0] = rec;
    SPARE(COMPILED);
    return 1;
}

/* The small pool of 0x2C-byte records at 0x80060D70 (16 of them, the highest searched first) holds buffers in states
 * 0x14 and 0x15, and a handle is either a tagged word (bit 1 set, top bits 10) matched against a record's +0x1C, or a
 * distance from the first record of the pool at +0x2C, in steps of 64 KB (USA 8001418C). Answers the record, or 0. */
static uint32_t handle_record(uint32_t h)
{
    int32_t i, d;
    uint32_t rec;

    if (h & 2u) {
        if ((h & 0xC0000002u) != 0x80000002u) return 0u;
        rec = PAGE_MGR - SLOT_STRIDE;
        for (i = 15; i >= 0; i--, rec -= SLOT_STRIDE) {
            uint32_t state = mem_r16(rec + 4u);
            if (state - 0x14u < 2u && r32(rec + 0x1Cu) == h) return rec;
        }
        return 0u;
    }
    d = (int32_t)(h - r32(PAGE_MGR + 0x2Cu));
    if (d < 0) d += 0xFFFF;
    d >>= 16;
    if (d < 0 || d >= i32(PAGE_MGR + 0x28u)) return 0u;
    return PAGE_MGR + SLOT_STRIDE + (uint32_t)d * SLOT_STRIDE;
}

int page_record_of_handle(void)
{
    R[V0] = handle_record(R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* Lets go of n references of what a record points at (USA 8001439C): rec's first word is either a page number (odd) or
 * a handle. With n = 0 nothing is let go: answers 0 for a page number, rec itself for a handle. */
static uint32_t record_release(uint32_t rec, uint32_t n)
{
    uint32_t w = r32(rec), slot;

    if (w & 1u) return n ? unhold(w, (int32_t)n) : 0u;
    if (!n) return rec;
    slot = handle_record(w);
    if (!slot) return 1u;
    return unhold(r32(slot + 0x14u), (int32_t)n);
}

int record_release_refs(void)
{
    R[V0] = record_release(R[A0], R[A1]);
    SPARE(COMPILED);
    return 1;
}

/* The same for a reference word in memory: while it still holds an entry's name (odd) it is first turned into the
 * entry's record, and written back as that (USA 8001440C). */
uint32_t reference_release(uint32_t at, uint32_t n)
{
    uint32_t w = r32(at);

    if (w & 1u) {
        w = record_of(w);
        w32(at, w);
    }
    return record_release(w, n);
}

int reference_release_refs(void)
{
    R[V0] = reference_release(R[A0], R[A1]);
    SPARE(COMPILED);
    return 1;
}

/* The ten buffers of 0x2C bytes at 0x80060BB8 (buffers of kind 5, state 1 free, 0x14/0x15 loaded): the one whose buffer
 * address is a0, or 0 (USA 80015414). */
int buffer_record_of(void)
{
    uint32_t rec = 0x80060BB8u;
    int i;

    R[V0] = 0u;
    for (i = 0; i < 10; i++, rec += SLOT_STRIDE)
        if ((int16_t)mem_r16(rec + 6u) == 5 && r32(rec + 0x18u) == R[A0]) { R[V0] = rec; break; }
    SPARE(COMPILED);
    return 1;
}

/* How many of the records of both pools are not in use: the second pool's count less those that are loaded and have
 * references (USA 800145A0). */
int pages_not_in_use(void)
{
    int32_t left = i32(PAGE_MGR + 0x28u), n, i;
    uint32_t rec = PAGE_MGR + 0x3CCu;

    n = i32(PAGE_MGR + 0x3C8u);
    for (i = 0; i < n; i++, rec += SLOT_STRIDE)
        if ((int16_t)mem_r16(rec + 4u) != 1 && (int8_t)mem_r8(rec + 0xFu) != 0) left--;
    n = i32(PAGE_MGR + 0x28u);
    rec = PAGE_MGR + SLOT_STRIDE;
    for (i = 0; i < n; i++, rec += SLOT_STRIDE)
        if ((int16_t)mem_r16(rec + 4u) != 1 && (int8_t)mem_r8(rec + 0xFu) != 0) left--;
    R[V0] = (uint32_t)left;
    SPARE(COMPILED);
    return 1;
}

/* Which of the ten buffers of 0x2C bytes at 0x80060BB8 is free (state 1) and of kind a0, with the spare number a1 at
 * +0xC unless a1 is -1 (USA 80013B8C). Failing that, for kind 5 only, one that is loaded (0x14, 0x15) and has no
 * references. Answers its index, or -12. */
int buffer_free_index(void)
{
    int32_t kind = (int32_t)R[A0], spare = (int32_t)R[A1], i;
    uint32_t rec;

    for (i = 9, rec = 0x80060BB8u + 9 * SLOT_STRIDE; i >= 0; i--, rec -= SLOT_STRIDE) {
        if ((int16_t)mem_r16(rec + 4u) != 1 || (int16_t)mem_r16(rec + 6u) != kind) continue;
        if (spare == -1 || spare == (int16_t)mem_r16(rec + 0xCu)) { R[V0] = (uint32_t)i; goto done; }
    }
    R[V0] = 0xFFFFFFF4u;
    if (kind == 5) {
        for (i = 9, rec = 0x80060BB8u + 9 * SLOT_STRIDE; i >= 0; i--, rec -= SLOT_STRIDE)
            if (mem_r16(rec + 4u) - 0x14u < 2u && (int16_t)mem_r16(rec + 6u) == kind && (int8_t)mem_r8(rec + 0xFu) == 0) {
                R[V0] = (uint32_t)i;
                break;
            }
    }
done:
    SPARE(COMPILED);
    return 1;
}

/* Gives one of the sixteen buffers (0x80060D70, index a0) back (USA 80013A30): a loaded one (0x14) is first let go by the
 * game's code and the page it held cleared; both loaded states then become free (1). Answers -14 whatever it did. */
uint32_t buffer_give_back(uint32_t pc)
{
    uint32_t rec;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A0];
        rec = R[S0] = 0x80060D70u + R[S1] * SLOT_STRIDE;
        if ((int16_t)mem_r16(rec + 4u) == 0x14) {
            R[A0] = r32(rec + 0x18u);
            R[A1] = 0;
            DEAD(NO_V0);
            CALL(800181E0, 2, 80013A90);
            rec = R[S0];
            w32(r32(rec + 0x20u), r32(rec + 0x14u));
            w32(page_map_addr(r32(rec + 0x14u)), SLOT_ABSENT);
            mem_w16(rec + 4u, 1u);
        } else if ((int16_t)mem_r16(rec + 4u) == 0x15) {
            mem_w16(rec + 4u, 1u);
        }
        R[V0] = 0xFFFFFFF2u;
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* Chooses one of the sixteen buffers at 0x80060D70, highest first (USA 8001395C): a free one (state 1); else one in
 * state 0x15; else one loaded (0x14, 0x15) that nobody holds, which is first given back. Answers its index, or -12. */
uint32_t buffer_pick(uint32_t pc)
{
    int32_t i, pass;
    uint32_t rec;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        for (pass = 0; pass < 2; pass++)
            for (i = 15; i >= 0; i--)
                if ((int16_t)mem_r16(0x80060D70u + i * SLOT_STRIDE + 4u) == (pass ? 0x15 : 1)) {
                    R[V0] = (uint32_t)i;
                    goto done;
                }
        for (i = 15; i >= 0; i--) {
            rec = 0x80060D70u + i * SLOT_STRIDE;
            if (mem_r16(rec + 4u) - 0x14u < 2u && (int8_t)mem_r8(rec + 0xFu) == 0) {
                R[S0] = (uint32_t)i;
                R[A0] = (uint32_t)i;
                DEAD(NO_V0);
                CALL_OURS(buffer_give_back, 80013A30, 1, 80013A08);
                R[V0] = R[S0];
                goto done;
            }
        }
        R[V0] = 0xFFFFFFF4u;
    done:
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* Holds a page as hold_page_slot does, but when the pool has no room (a1 bit 0 asks for that) lets the game's code
 * (80012CBC, which makes room) run and tries again, with no references to add the second time, as the original does
 * (USA 80014024: a0 page, a1 flags, a2 references, a3 buffer). Answers the slot, 1 for the sentinel, or the references. */
uint32_t hold_page_waiting(uint32_t pc)
{
    uint32_t slot, count;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S0] = R[A0]; R[S1] = R[A1]; R[S2] = R[A3];
        count = R[A2];
        for (;;) {
            slot = hold_slot(R[S0], R[S2], R[S1], count);
            if (slot == SLOT_SENTINEL) { R[V0] = 1u; break; }
            if (!(R[S1] & 1u) || mem_r16(slot + 4u) - 0x14u < 2u) {
                R[V0] = (uint32_t)(int32_t)(int8_t)mem_r8(slot + 0xFu);
                break;
            }
            R[A0] = R[S0];
            DEAD(NO_V0);
            CALL(80012CBC, 1, 8001409C);
            count = 0;
        }
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* Gives up every pin on every record of the four pools (USA 80014468): the page slots and the second pool when they
 * are not free (state 1), the sixteen buffers and the ten others when they are loaded (0x14, 0x15). */
int release_all_pins_everywhere(void)
{
    int32_t i, n;
    uint32_t rec;

    n = i32(PAGE_MGR + 0x3C8u);
    for (i = 0, rec = PAGE_MGR + 0x3CCu; i < n; i++, rec += SLOT_STRIDE)
        if ((int16_t)mem_r16(rec + 4u) != 1) release_all_pins(rec);
    n = i32(PAGE_MGR + 0x28u);
    for (i = 0, rec = PAGE_MGR + SLOT_STRIDE; i < n; i++, rec += SLOT_STRIDE)
        if ((int16_t)mem_r16(rec + 4u) != 1) release_all_pins(rec);
    for (i = 0, rec = 0x80060D70u; i < 16; i++, rec += SLOT_STRIDE)
        if (mem_r16(rec + 4u) - 0x14u < 2u) release_all_pins(rec);
    for (i = 0, rec = 0x80060BB8u; i < 10; i++, rec += SLOT_STRIDE)
        if (mem_r16(rec + 4u) - 0x14u < 2u) release_all_pins(rec);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* The place of a page in a bitmap of 32 pages a word: the word, and the bit in it. Numbers kept doubled; the shifts are
 * the original's, which round towards zero (nothing negative is expected). */
static inline uint32_t page_bit_word(uint32_t page_id)
{
    int32_t n = (int32_t)page_id >> 1;
    return (uint32_t)((n + (n < 0 ? 31 : 0)) >> 5);
}

static inline uint32_t page_bit(uint32_t page_id)
{
    int32_t n = (int32_t)page_id >> 1;
    return 1u << ((uint32_t)(n - ((n + (n < 0 ? 31 : 0)) >> 5 << 5)) & 31u);
}

/* Whether a record of either pool holds something somebody still refers to: not free, and a reference count not 0. */
static inline int held(uint32_t rec)
{
    return (int16_t)mem_r16(rec + 4u) != 1 && (int8_t)mem_r8(rec + 0xFu) != 0;
}

/* Marks, in a bitmap of eight words at a0 (256 pages), every page that a record of the page slots or of the second pool
 * holds with references (USA 80014650). */
int held_pages_bitmap(void)
{
    uint32_t bitmap = R[A0], rec;
    int32_t i, n, pool;

    for (i = 0; i < HELD_WORDS; i++) w32(bitmap + (uint32_t)i * 4u, 0);
    for (pool = 0; pool < 2; pool++) {
        n = i32(pool ? PAGE_MGR + 0x28u : PAGE_MGR + 0x3C8u);
        rec = pool ? PAGE_MGR + SLOT_STRIDE : PAGE_MGR + 0x3CCu;
        for (i = 0; i < n; i++, rec += SLOT_STRIDE) {
            uint32_t id, at;
            if (!held(rec)) continue;
            id = r32(rec + 0x14u);
            at = bitmap + page_bit_word(id) * 4u;
            w32(at, r32(at) | page_bit(id));
        }
    }
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* Lets go of every pin of the records that hold references but whose page is not marked in the bitmap at a0 (USA
 * 80014788; the bitmap is the one above). */
int release_unmarked_pages(void)
{
    uint32_t bitmap = R[A0], rec;
    int32_t i, n, pool;

    for (pool = 0; pool < 2; pool++) {
        n = i32(pool ? PAGE_MGR + 0x28u : PAGE_MGR + 0x3C8u);
        rec = pool ? PAGE_MGR + SLOT_STRIDE : PAGE_MGR + 0x3CCu;
        for (i = 0; i < n; i++, rec += SLOT_STRIDE) {
            uint32_t id;
            if (!held(rec)) continue;
            id = r32(rec + 0x14u);
            if (!(r32(bitmap + page_bit_word(id) * 4u) & page_bit(id))) release_all_pins(rec);
        }
    }
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* How many different pages the references of a list would have to bring in (USA 800148F8): a0 points at an array of a1
 * pointers to reference words (an entry's name, turned into its record as it goes, or the record). A page counts once,
 * when it is not held yet: not in the map at all, or in a slot that is free or not locked in and without references.
 * The pages seen are kept in a short list on the stack. */
int pages_not_held_count(void)
{
    uint32_t list[64], count = 0, k, ref, rec, w, slot, page;
    int32_t at;

    for (at = (int32_t)R[A1] - 1; at >= 0; at--) {
        ref = r32(R[A0] + (uint32_t)at * 4u);
        rec = r32(ref);
        if (rec & 1u) {
            rec = record_of(rec);
            w32(ref, rec);
        }
        w = r32(rec);
        if (!(w & 1u)) { /* a handle */
            slot = handle_record(w);
            if (slot == 0 || (int16_t)mem_r16(slot + 6u) == 2) continue;
            if ((int16_t)mem_r16(slot + 4u) != 1 && (int8_t)mem_r8(slot + 0xFu) != 0) continue;
            page = r32(slot + 0x14u);
        } else {
            slot = r32(page_map_addr(w));
            if (slot == SLOT_ABSENT) {
                page = w;
            } else {
                if (slot == SLOT_SENTINEL || (int16_t)mem_r16(slot + 6u) >= 2 || (int8_t)mem_r8(slot + 0xFu) != 0) continue;
                page = r32(slot + 0x14u);
            }
        }
        for (k = 0; k < count; k++)
            if (list[k] == page) break;
        if (k == count && count < 64) list[count++] = page;
    }
    R[V0] = count;
    SPARE(COMPILED);
    return 1;
}

/* The same without looking at the page, from what page_finished wrote down of it; 0: it has to be looked at, for something in it has more to do
 * than its records: a kind marked as in use, or what the hero points at. */
static int unload_unseen(uint32_t rec)
{
    FinishedPage *f = &finished_pages[(rec - (PAGE_MGR + SLOT_STRIDE)) / SLOT_STRIDE];
    uint32_t page = r32(rec + 0x14u), at = r32(rec), r, i, found = 0;
    if (f >= finished_pages + FINISHED_PAGES || !f->items || f->look || f->page != page) return 0;
    if (f->n_flags && r32(r32(HERO) + 0x18u) - at < 0x10000u) return 0;
#ifdef R64_POOL
    for (i = 0; i < f->n_flags; i++) if (guest_changed(at + f->flag[i])) return 0; /* (they were 0 when it came) */
#else
    for (i = 0; i < f->n_flags; i++) if (r32(at + f->flag[i])) return 0;
#endif
    for (r = f->first; r <= f->last; r += 8u) found += r32(r) - at < 0x10000u;
    if (found != f->items) return 0;
    for (r = f->first; r <= f->last; r += 8u) if (r32(r) - at < 0x10000u) w32(r, page);
    f->items = 0;
    return 1;
}

/* Throws a loaded page out of its slot (USA 80012B00). A page of one of the kinds that need nothing done (1, 3, 4 of
 * its entry), or a slot that holds no page, is simply let go. For the other kinds the entry's items are found among the
 * records of its hash bucket, one after the other, each item's own function called (the game's table of kinds, 28 bytes
 * a kind, the function at +0x14, given the item), and the record's data word given the page number back. The slot is then
 * free again. The page counter (+0xA28) is not touched. Answers -255. */
uint32_t page_unload(uint32_t pc)
{
    uint32_t entry, v, child, fn;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 6);
        R[S3] = R[A0];
        if (r32(PAGE_MGR + 0xA2Cu) == R[S3]) w32(PAGE_MGR + 0xA2Cu, 0);
        if (mem_r16(R[S3] + 4u) - 0x14u >= 2u) goto plain;
        if (unload_unseen(R[S3])) goto given_back;
        entry = r32(R[S3]);
        v = mem_r16(entry + 2u);
        if (v == 1 || v == 3 || v == 4) {
            w32(page_map_addr(r32(R[S3] + 0x14u)), SLOT_ABSENT);
            goto plain;
        }
        R[S1] = r32(r32(PAGE_MGR + 8u) + ((r32(r32(entry + 0x10u) + 4u) >> 13) & 0x3FCu));
        R[S4] = r32(R[S3] + 0x14u);
        R[S2] = 0;
        if (r32(entry + 8u) != 0) {
            R[S5] = 0x8005BC98u;
            R[S0] = R[S1] + 4u;
            do {
                child = r32(r32(R[S3]) + (R[S2] << 2) + 0x10u);
                v = r32(child + 4u);
                if (r32(R[S0]) != v) {
                    do {
                        R[S0] += 8u;
                        R[S1] += 8u;
                    } while (r32(R[S0]) != v);
                }
                fn = r32(R[S5] + r32(child + 8u) * 28u + 0x14u);
                if (fn != 0) {
                    R[A0] = child;
                    DEAD(NO_V0);
                    CALL_AT(fn, 1, 80012C6C);
                }
                w32(R[S1], R[S4]);
                R[S2]++;
            } while (R[S2] < r32(r32(R[S3]) + 8u));
        }
    given_back:
        free_slot(R[S3]);
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 6);
    plain:
        mem_w16(R[S3] + 4u, 1u);
        mem_w8(R[S3] + 0xFu, 0u);
        mem_w8(R[S3] + 0xEu, 0u);
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 6);
    default:
        return leave_it(pc);
    }
}

/* Looks in the second pool for the best run of records to hold a0's count of pages (USA 800137AC; the word at a0 is how
 * many are wanted, and is replaced by how many were found). A run may be made of records that are free (state 1) or
 * loaded (0x14, 0x15) with no references, and as long as asked at most; the longest run wins, and of equal ones the one
 * whose records were used least recently (the sum of their stamps at +0x28, each plus one). The records of the chosen
 * run are thrown out (page_unload). Answers the first record's number; or -1, when no record can be used, and then, if a1
 * asks for it, with the game's complaint printed. */
uint32_t page_find_run(uint32_t pc)
{
    uint32_t rec, t0 = 0, t1, t2, t3 = 0, a3;
    int32_t n;
    switch (pc) {
    case 0:
        frame_in(0x30, 0x10, 6);
        R[S5] = R[A0];
        R[S2] = 0xFFFFFFFFu;
        n = i32(PAGE_MGR + 0x28u);
        if (n > 0) {
            t2 = (uint32_t)n;
            t1 = r32(R[S5]);
            for (a3 = 0; (int32_t)a3 < n; a3++) {
                t0 = 0;
                for (R[S1] = 0;; R[S1]++) {
                    int32_t limit = (int32_t)(t2 - a3);
                    if ((int32_t)t1 < limit) limit = (int32_t)t1;
                    if (!((int32_t)R[S1] < limit)) break;
                    rec = PAGE_MGR + SLOT_STRIDE + (a3 + R[S1]) * SLOT_STRIDE;
                    if ((int16_t)mem_r16(rec + 4u) != 1) {
                        if (!(mem_r16(rec + 4u) - 0x14u < 2u)) break;
                        if ((int8_t)mem_r8(rec + 0xFu) > 0) break;
                        t0 = t0 + 1u + r32(rec + 0x28u);
                    }
                    if (R[S2] == 0xFFFFFFFFu || (int32_t)R[S3] < (int32_t)(R[S1] + 1u) ||
                        (R[S3] == R[S1] + 1u && t0 < t3)) {
                        R[S2] = a3;
                        R[S3] = R[S1] + 1u;
                        t3 = t0;
                    }
                }
            }
        }
        if (R[S2] != 0xFFFFFFFFu) {
            if ((int32_t)R[S2] < (int32_t)(R[S2] + R[S3])) {
                R[S1] = R[S2];
                R[S4] = R[S2] + R[S3];
                R[S0] = PAGE_MGR + SLOT_STRIDE + R[S2] * SLOT_STRIDE;
                do {
                    R[A0] = R[S0];
                    DEAD(NO_V0);
                    CALL_OURS(page_unload, 80012B00, 1, 80013904);
                    R[S1]++;
                    R[S0] += SLOT_STRIDE;
                } while ((int32_t)R[S1] < (int32_t)R[S4]);
            }
            w32(R[S5], R[S3]);
            R[V0] = R[S2];
        } else {
            w32(R[S5], 0);
            if (R[A1] != 0) {
                R[A0] = 0x800608D0u;
                DEAD(NO_V0);
                CALL(80048110, 1, 80013934);
            }
            R[V0] = 0xFFFFFFFFu;
        }
        SPARE(COMPILED);
        return frame_out(0x30, 0x10, 6);
    default:
        return leave_it(pc);
    }
}

/* Moves the pages that a0's slot starts (and the ones after it, up to the count at a3's word) into a run of records of
 * the second pool (USA 80013D04): a0 the first slot or 0, a2 what goes in the records' +0x18 (or the magic number
 * 0x6396347F: the slot's own), a3 where the count is and the count found is put (page_find_run), the stack's word at +0x10
 * whether to complain when there is no room. With no slot, the run's last record is answered, and no more is done; with
 * no room, -12. Each record takes the slot's page, references, pins, stamp and buffer, gets the run's last record in +0x24
 * and the run's length in +0x1C, state 2 for the last record of the run and 12 for the others; the slot is made free, and
 * the page map points at the record. Answers the run's last record. */
uint32_t slots_move_to_run(uint32_t pc)
{
    uint32_t after, last, rec, slot, mapped;
    int32_t i;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S0] = R[A0];
        R[S2] = R[A2];
        R[S1] = R[A3];
        R[A1] = r32(R[SP] + 0x30u);
        R[A0] = R[S1];
        DEAD(NO_V0);
        CALL_OURS(page_find_run, 800137AC, 2, 80013D30);
        if (R[V0] == 0xFFFFFFFFu) { R[V0] = 0xFFFFFFF4u; goto out; }
        after = R[V0] + r32(R[S1]);
        last = PAGE_MGR + after * SLOT_STRIDE;
        if (R[S0] == 0) { R[V0] = last; goto out; }
        mapped = (int32_t)r32(R[S0] + 0x14u) >> 1;
        for (i = (int32_t)r32(R[S1]) - 1, rec = last; i >= 0; i--, rec -= SLOT_STRIDE) {
            slot = r32(r32(PAGE_MGR + 0xA3Cu) + ((mapped + (uint32_t)i) << 2));
            R[S0] = slot;
            w32(rec + 0x14u, r32(slot + 0x14u));
            w32(rec + 0x18u, R[S2] == 0x6396347Fu ? r32(slot + 0x18u) : R[S2]);
            mem_w16(slot + 4u, 1u);
            mem_w8(rec + 0xFu, mem_r8(slot + 0xFu));
            mem_w8(slot + 0xFu, 0u);
            mem_w8(rec + 0xEu, mem_r8(slot + 0xEu));
            w32(rec + 0x28u, r32(slot + 0x28u));
            w32(rec + 0x24u, last);
            w32(rec + 0x1Cu, r32(R[S1]));
            mem_w16(rec + 4u, (uint32_t)i == r32(R[S1]) - 1u ? 2u : 12u);
            w32(r32(PAGE_MGR + 0xA3Cu) + (((uint32_t)((int32_t)r32(rec + 0x14u) >> 1)) << 2), rec);
        }
        R[V0] = last;
    out:
        SPARE(COMPILED);
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* Makes room among the page slots (USA 80012CBC), when any is occupied. With nothing being loaded (+0xA2C is 0) it
 * chooses an occupied slot (state 2): the one holding page a0, or, when a0 is -1, the one with the lowest page number.
 * When the disc is in use (the flag at gp+0x2C), the pages that follow the chosen one in the map and sit in slots of kind
 * 0 are counted too (the count is kept at +0x18 of this function's frame, from 1), and 80013D04 moves the chosen
 * page and those that follow into records of the second pool. Whatever the case, the game's function for each record
 * of the second pool (800132F8) is then given a0. */
uint32_t page_make_room(uint32_t pc)
{
    uint32_t a1, best, slot, id, entry, limit, pn;
    int32_t n;
    switch (pc) {
    case 0:
        frame_in(0x38, 0x20, 4);
        R[S3] = R[A0];
        if (r32(PAGE_MGR + 0xA28u) == 0) { R[V0] = 0; goto out; }
        if (r32(PAGE_MGR + 0xA2Cu) == 0) {
            a1 = R[A1];
            best = 0xFFFFFFFFu;
            n = i32(PAGE_MGR + 0x3C8u);
            R[S0] = 0;
            slot = PAGE_MGR + 0x3CCu;
            if (n > 0) {
                do {
                    if ((int16_t)mem_r16(slot + 4u) == 2) {
                        id = r32(slot + 0x14u);
                        if (!((R[S3] == 0xFFFFFFFFu && (best == R[S3] || (int32_t)id < (int32_t)a1)) || id == R[S3]))
                            goto next;
                        a1 = id;
                        best = R[S0];
                        if (a1 == R[S3]) break;
                    }
                next:
                    R[S0]++;
                    slot += SLOT_STRIDE;
                } while ((int32_t)R[S0] < n);
            }
            if (best != 0xFFFFFFFFu) {
                w32(R[SP] + 0x18u, 1);
                if (r32(R[GP] + 0x2Cu) != 0) {
                    pn = (int32_t)a1 >> 1;
                    limit = r32(r32(PAGE_MGR + 0x18u) + 0x400u) - 1u;
                    while ((int32_t)pn < (int32_t)limit) {
                        pn = (uint32_t)((int32_t)((pn + 1u) << 1) >> 1);
                        entry = r32(r32(PAGE_MGR + 0xA3Cu) + (pn << 2));
                        if (!((int32_t)entry < -0xFE) || entry == SLOT_SENTINEL) break;
                        if ((int16_t)mem_r16(entry + 6u) != 0) break;
                        w32(R[SP] + 0x18u, r32(R[SP] + 0x18u) + 1u);
                    }
                }
                slot = PAGE_MGR + 0x3CCu + best * SLOT_STRIDE;
                R[A0] = slot;
                R[A1] = r32(slot + 0x14u);
                R[A2] = 0x6396347Fu;
                R[A3] = R[SP] + 0x18u;
                w32(R[SP] + 0x10u, R[S3] != 0xFFFFFFFFu);
                DEAD(NO_V0);
                CALL_OURS(slots_move_to_run, 80013D04, 4, 80012E50);
            }
        }
        n = i32(PAGE_MGR + 0x28u);
        if (n <= 0) { R[V0] = (uint32_t)n; goto out; }
        R[S0] = 0;
        R[S2] = PAGE_MGR;
        R[S1] = PAGE_MGR + SLOT_STRIDE;
        do {
            R[A0] = R[S1];
            R[A1] = R[S3];
            DEAD(NO_V0);
            CALL(800132F8, 2, 80012E7C);
            R[S0]++;
            R[S1] += SLOT_STRIDE;
        } while ((int32_t)R[S0] < i32(R[S2] + 0x28u));
        R[V0] = 0;
    out:
        SPARE(COMPILED);
        return frame_out(0x38, 0x20, 4);
    default:
        return leave_it(pc);
    }
}

/* Lays the ten buffer records at 0x80060BB8 out over a memory of 0x80000 bytes (USA 80015230; the sizes look like the
 * sound chip's memory, in blocks of 0xFF90 bytes, which is a guess). a1 is what is kept at the start of it, a2 the size
 * of what has to be held in kind-4 buffers, a3 a gap, and the word at the caller's sp+0x10 how many kind-5 buffers more
 * (the sign only says where the address goes on from afterwards). The buffers are numbered from the first; the last of
 * the kind-4 ones is as big as what is left of a2, rounded up to 16, the others 0xFF90; every record's +0x1C is the
 * address of its buffer, counted down from the top. The rest are kind 3, free while 64 KB less than the address left
 * still reaches 0x1010, and unusable (state 30) when not. The address left after the kind-4 buffers is kept at
 * 0x80061A60. */
int buffers_lay_out(void)
{
    enum { BUFFERS = 0x80060BB8u, BLOCK = 0xFF90, MAGIC = 0x6396347F };
    int32_t a2 = (int32_t)R[A2], extra = i32(R[SP] + 0x10u), t0 = 0x80000 - (int32_t)R[A1];
    int32_t count = (a2 + 0xFF8F) / BLOCK, i, limit, kept;
    uint32_t rec;

    if (count - 1 >= 0) {
        a2 -= BLOCK * (a2 / BLOCK);
        for (i = count - 1; i >= 0; i--) {
            rec = BUFFERS + (uint32_t)i * SLOT_STRIDE;
            mem_w16(rec + 0xCu, (uint32_t)i);
            mem_w16(rec + 4u, 1);
            mem_w16(rec + 6u, 4);
            if (i != count - 1) t0 -= BLOCK;
            else t0 -= (a2 + (a2 + 15 >= 0 ? 15 : 30)) >> 4 << 4;
            w32(rec + 0x1Cu, (uint32_t)t0);
        }
    }
    w32(0x80061A60u, (uint32_t)t0);
    kept = t0;
    i = count;
    limit = extra < 0 ? count - extra : count + extra;
    if (i < limit) {
        do {
            t0 -= (int32_t)R[A3];
            rec = BUFFERS + (uint32_t)i * SLOT_STRIDE;
            mem_w16(rec + 0xCu, (uint32_t)i);
            i++;
            mem_w16(rec + 4u, 1);
            mem_w16(rec + 6u, 5);
            w32(rec + 0x18u, MAGIC);
            w32(rec + 0x1Cu, (uint32_t)t0);
        } while (i < limit);
    }
    if (extra < 0) t0 = kept;
    for (; i < 10; i++) {
        int32_t next = t0 - 0x10000;
        rec = BUFFERS + (uint32_t)i * SLOT_STRIDE;
        mem_w16(rec + 0xCu, (uint32_t)i);
        mem_w16(rec + 6u, 3);
        if (next < 0x1010) {
            mem_w16(rec + 4u, 0x1E);
        } else {
            t0 = next;
            mem_w16(rec + 4u, 1);
            w32(rec + 0x1Cu, (uint32_t)t0);
        }
    }
    R[V0] = 0;
    SPARE(COMPILED);
    return 1;
}

#ifdef R64_JPN
/* The Japanese disc's own (there 8001405C). Looks among the ten slots of the pages of recordings and textures for one of kind 3 that is
 * on its way or in place, notes which page it has and how many hold it (small variables +0x1E8 and +0x1EC), and lets it go, so that its room
 * serves for something else: the spoken hints. A command of the scripts (n_script_kinds.c, 19) does both this and asking for it again. */
uint32_t page_lent(uint32_t pc)
{
    uint32_t i, slot = 0x80060BB8u;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = 0;
        for (i = 0; i < 10; i++, slot += 0x2Cu)
            if ((int16_t)mem_r16(slot + 6u) == 3 && mem_r16(slot + 4u) - 2u < 0x13u) { R[S0] = slot; break; }
        if (R[S0]) {
            w32(R[GP] + 0x1E8u, r32(R[S0] + 0x14u));
            w32(R[GP] + 0x1ECu, (uint32_t)(int32_t)(int8_t)mem_r8(R[S0] + 0xEu));
            R[A0] = R[S0];
            DEAD(NO_V0);
            CALL(80013ECC, 1, THERE(800140E4));
            R[A0] = R[S0];
            DEAD(NO_V0);
            CALL(80013F74, 1, THERE(800140EC));
        }
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}
#endif
