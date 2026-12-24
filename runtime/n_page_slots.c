/* Level page-slot pools, reference counting, pinning, and entry-record hash lookup
 * (USA 80013C54, 80013E64, 80013ECC, 80013EFC, 80013F74, 80013FA8, 80014024, 800140C0, 8001418C, 8001439C, 8001440C,
 *      80014B04, 80014B50, 80015414, 800145A0, 8001395C, 80013A30, 80013B8C).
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

/* Removes all pinned references from a slot and frees it if unused (USA 80013EFC). */
int release_all_page_pins(void)
{
    uint32_t slot = R[A0];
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
