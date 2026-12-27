/* Small functions the game reaches through its tables of entry points (those of an object's kind, a level's setup and
 * tear-down), most of which answer a status for the caller: 0xFFFFFF01 ("go on") or a smaller number that means a
 * problem (USA 8001CD28, 8001D5E8, 8001E34C, 8001E3BC, 800200C8, 800203A4, 8002049C, 800205F4, 80020638, 80020F04,
 * 80020F68). Names are guesses. */
#include "parts.h"
#include "n_object.h"

int block_new(void);
int block_give_back(void);
int matrix_mul_three(void);

/* Makes the game's 8001832C ask for something (1, the object's word at +0xE8, 0, and a place in a table of eight-byte records
 * from 8006AEC8, number a2), and sets that bit of the game's word at +0xA8 of its global area. */
uint32_t script_ask_for_slot(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 1);
        R[S0] = R[A2];
        R[A1] = r32(R[A0] + 0xE8u);
        R[A0] = 1;
        R[A2] = 0;
        R[A3] = 0x8006AEC8u + (R[S0] << 3);
        DEAD(NO_V0);
        CALL(8001832C, 4, 8001CD5C);
        R[V0] = 1u << (R[S0] & 31);
        w32(R[GP] + 0xA8u, r32(R[GP] + 0xA8u) | R[V0]);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 1);
    default:
        return leave_it(pc);
    }
}

/* One instruction of an object's script that carries its target in the word after it (the object in a0, where to put the
 * low half of the word before in a1): the script's top and place are moved on by what the word says. A word whose top half is
 * 0 answers -0x19 ("nothing here"); otherwise -0xFF. */
int script_jump_entry(void)
{
    uint32_t o = R[A0], out = R[A1], v1 = r32(o + 0xC4u), a3, t0, a2, top;

    SPARE(COMPILED);
    w32(o + 0xBCu, v1 + 8u);
    a3 = r32(v1 + 8u);
    t0 = a3 >> 16;
    if (t0 == 0) {
        R[V0] = 0xFFFFFFE7u;
        return 1;
    }
    w32(o + 0xBCu, v1 + 4u);
    w32(o + 0xC0u, r32(v1 + 4u));
    top = r32(o + 0xBCu);
    w32(o + 0xBCu, top - 4u);
    a2 = r32(top - 4u);
    if (out) w32(out, (r32(out) & 0xFFFF0000u) | (a2 & 0xFFFFu));
    w32(o + 0xBCu, (a3 & 0xFFFFu) + 0x40u + o);
    w32(o + 0xC4u, t0 + 0x40u + o);
    R[V0] = 0xFFFFFF01u;
    return 1;
}

/* Runs the game's list walker (80019A38) over the lists of 8001DDF4's kind, handing it a block of the object a0 and
 * a1, a3, a2 and the fifth argument; when the object is not 0 the walker's answer (the block's word at +0x14) is put in
 * the object's +0xD4. */
uint32_t walk_lists_for_object(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, a1 = R[A1], a2 = R[A2], a3 = R[A3], extra;
        frame_in(0x38, 0x30, 1);
        sp = R[SP];
        R[S0] = R[A0];
        extra = r32(sp + 0x48u);
        w32(sp + 0x14u, a1);
        w32(sp + 0x1Cu, a2);
        w32(sp + 0x10u, R[S0]);
        w32(sp + 0x18u, a3);
        w32(sp + 0x20u, 0);
        w32(sp + 0x24u, 0);
        w32(sp + 0x28u, extra);
        R[A0] = 0x8001997Cu;
        R[A1] = 0x8001DDF4u;
        R[A2] = sp + 0x10u;
        DEAD(NO_V0);
        CALL(80019A38, 3, 8001E394);
        if (R[S0]) w32(R[S0] + 0xD4u, r32(R[SP] + 0x24u));
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x38, 0x30, 1);
    }
    default:
        return leave_it(pc);
    }
}

/* The same with 8001997C called directly, with a1 in the place of its first argument (so not the walker). */
uint32_t walk_one_list_for_object(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, a1 = R[A1], a2 = R[A2], a3 = R[A3], extra, extra2;
        frame_in(0x38, 0x30, 1);
        sp = R[SP];
        R[S0] = R[A0];
        extra = r32(sp + 0x48u);
        extra2 = r32(sp + 0x4Cu);
        w32(sp + 0x14u, a2);
        w32(sp + 0x10u, R[S0]);
        w32(sp + 0x1Cu, a3);
        w32(sp + 0x20u, 0);
        w32(sp + 0x24u, 0);
        w32(sp + 0x18u, extra);
        R[A0] = a1;
        R[A1] = 0x8001DDF4u;
        R[A2] = sp + 0x10u;
        w32(sp + 0x28u, extra2);
        DEAD(NO_V0);
        CALL(8001997C, 3, 8001E404);
        if (R[S0]) w32(R[S0] + 0xD4u, r32(R[SP] + 0x24u));
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x38, 0x30, 1);
    }
    default:
        return leave_it(pc);
    }
}

/* A point a2 (three numbers, in 16ths) turned by the matrix at the object's +8 (80018DD4), scaled back up, and placed
 * from the object's own place (+0x60): written at a3. */
int point_by_object_matrix(void)
{
    uint32_t o = R[A0], v = R[A2], out = R[A3], base = R[SP] - 0x40u, i, last = 0;

    SPARE(COMPILED);
    for (i = 0; i < 3; i++) w32(base + 0x20u + i * 4u, (uint32_t)((int32_t)r32(v + i * 4u) >> 4));
    R[A0] = base + 0x20u;
    R[A1] = r32(o + 8u);
    R[A2] = base + 0x10u;
    matrix_mul_three();
    for (i = 0; i < 3; i++) {
        uint32_t scaled = r32(base + 0x10u + i * 4u) << 4;
        w32(base + 0x10u + i * 4u, scaled);
        last = scaled + r32(o + 0x60u + i * 4u);
        w32(out + i * 4u, last);
    }
    R[V0] = last;
    return 1;
}

/* A point a0 (three numbers) taken to the screen's own room: shifted by the camera, turned and put through the 3D library's
 * calls (8004F674, 8004F6A4, 8004F734, 8004F6C4), the result written at a1 as x, y, z (each in 256ths). */
uint32_t point_to_screen_room(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t sp, v;
        frame_in(0x50, 0x40, 2);
        sp = R[SP];
        R[S1] = R[A1];
        w32(sp + 0x18u, r32(R[A0]));
        w32(sp + 0x1Cu, r32(R[A0] + 4u));
        w32(sp + 0x20u, r32(R[A0] + 8u));
        R[S0] = 0x80065CB0u;
        R[A0] = R[S0];
        DEAD(NO_V0);
        CALL(8004F674, 1, 800203E0);
        R[A0] = 0x80065C70u;
        DEAD(NO_V0);
        CALL(8004F6A4, 1, 800203EC);
        sp = R[SP];
        R[A0] = sp + 0x10u;
        R[A1] = sp + 0x28u;
        R[A2] = sp + 0x2Cu;
        v = r32(R[S0] + 0x40u);
        R[S0] += 0x40u;
        mem_w16(sp + 0x10u, (uint32_t)((int32_t)(r32(sp + 0x18u) - v) >> 8));
        mem_w16(sp + 0x12u, (uint32_t)((int32_t)(r32(sp + 0x1Cu) - r32(R[S0] + 4u)) >> 8));
        mem_w16(sp + 0x14u, (uint32_t)((int32_t)(r32(sp + 0x20u) - r32(R[S0] + 8u)) >> 8));
        R[A3] = sp + 0x30u;
        DEAD(NO_V0);
        CALL(8004F734, 4, 80020440);
        sp = R[SP];
        R[A0] = sp + 0x34u;
        R[A1] = sp + 0x38u;
        R[A2] = sp + 0x3Cu;
        w32(R[S1], ((uint32_t)(int32_t)(int16_t)mem_r16(sp + 0x28u) - 0x100u) << 8);
        w32(R[S1] + 4u, (MIDDLE_LINE - (uint32_t)(int32_t)(int16_t)mem_r16(sp + 0x2Au)) << 8);
        DEAD(NO_V0);
        CALL(8004F6C4, 3, 80020474);
        w32(R[S1] + 8u, r32(R[SP] + 0x3Cu) << 8);
        R[V0] = 0xFFFFFF01u;
        SPARE(COMPILED);
        return frame_out(0x50, 0x40, 2);
    }
    default:
        return leave_it(pc);
    }
}

/* The level's two big buffers: 0xD680 bytes and 0x33C, whose records are linked (96 of 0x23C bytes each, the first pointing
 * at the second's start, the last at nothing) and the first eight of the game's small table (at +8, 8 bytes each) set to 2.
 * -0xF when either buffer is not to be had. */
int level_buffers_new(void)
{
    uint32_t first, second, i, t0 = 0x23Cu, a3, a2 = 0;

    SPARE(COMPILED);
    w32(HERO, 0);
    R[A0] = 0xD680u;
    block_new();
    first = R[V0];
    R[A0] = 0x33Cu;
    block_new();
    second = R[V0];
    w32(GAME + 4u, first);
    w32(GAME, second);
    if (first == 0 || second == 0) {
        R[V0] = 0xFFFFFFF1u;
        return 1;
    }
    a3 = GAME + 0xE1Cu;
    w32(GAME + 0x50u, 0);
    w32(GAME + 0x54u, 0);
    w32(second + 8u, GAME + 0xDB0u);
    w32(GAME + 0x48u, 2u);
    w32(GAME + 0x4Cu, r32(GAME + 4u));
    for (i = 0; i < 0x60; i++) {
        uint32_t rec = r32(GAME + 4u) + a2;
        w32(rec + 8u, a3);
        w32(rec, 0);
        w32(rec + 0x44u, GAME + 0x48u);
        w32(rec + 0x4Cu, 0);
        w32(rec + 0x48u, i < 0x5F ? r32(GAME + 4u) + t0 : 0);
        t0 += 0x23Cu;
        a3 += 0x30u;
        a2 += 0x23Cu;
    }
    for (i = 0; i < 8; i++) {
        w32(GAME + 8u + i * 8u, 2u);
        w32(GAME + 0xCu + i * 8u, 0);
    }
    w32(r32(GAME), 0);
    w32(r32(GAME) + 0x44u, 0);
    w32(r32(GAME) + 0x4Cu, 0);
    w32(r32(GAME) + 0x48u, 0);
    R[V0] = 0xFFFFFF01u;
    return 1;
}

/* The two buffers given back, and the hero forgotten. */
int level_buffers_given_back(void)
{
    SPARE(COMPILED);
    R[A0] = r32(GAME + 4u);
    block_give_back();
    w32(HERO, 0);
    R[A0] = r32(GAME);
    block_give_back();
    return 1;
}

/* The game's timer word (+0x60 of its variables) from the record at 80061044 (its +8, in 256ths); "go on" for a record whose
 * +4 is not 0, 0xFFFFFFF2 ("stop") for one that is. */
int timer_from_record(void)
{
    uint32_t rec = r32(0x80061044u);

    SPARE(COMPILED);
    w32(GAME + 0x60u, r32(rec + 8u) << 8);
    R[V0] = r32(rec + 4u) ? 0xFFFFFF01u : 0xFFFFFFF2u;
    return 1;
}

/* The entries in the list at 8006AEE8 (halfwords, 0 at the end: the high seven bits say whose, the low nine which) that are a0's
 * get bit 3 in the word of the table at 8006B688. v0 is the 8007's top half when there is no list. */
int entries_marked(void)
{
    uint32_t p = 0x8006AEE8u, e;

    SPARE(COMPILED);
    if (mem_r16(p) == 0) {
        R[V0] = 0x80070000u;
        return 1;
    }
    while ((e = mem_r16(p)) != 0) {
        if ((e >> 9) == R[A0]) w32(0x8006B688u + (e & 0x1FFu) * 4u, r32(0x8006B688u + (e & 0x1FFu) * 4u) | 8u);
        p += 2;
    }
    R[V0] = 0;
    return 1;
}

/* Puts a0 (in 256ths; the high half is the record's own number) in the same list, once: nothing if the kind asks not to
 * (bit 0x2000 of its +0x2DC), or it is there already; a slot that holds 1 is used first, else the end of the list. */
int entry_listed(void)
{
    uint32_t key = (uint32_t)((int32_t)R[A0] >> 8) | ((uint32_t)mem_r16(r32(0x80061044u) + 8u) << 9), p = 0x8006AEE8u, slot = 0, e;

    SPARE(COMPILED);
    if (r32(r32(r32(0x80065D5Cu) + 0x10u) + 0x2DCu) & 0x2000u) {
        R[V0] = 0x2000u;
        return 1;
    }
    R[V0] = 0;
    if (mem_r16(p) != 0) {
        while ((e = mem_r16(p)) != 0) {
            if (e == (key & 0xFFFFu)) {
                R[V0] = e;
                return 1;
            }
            if (e == 1) slot = p;
            p += 2;
        }
    }
    if (slot == 0) slot = p;
    mem_w16(slot, key);
    return 1;
}
