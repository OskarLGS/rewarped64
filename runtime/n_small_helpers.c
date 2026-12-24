/* Three very small functions (USA 80015468, 8001549C, 8001CA60) and two wrappers for a lookup (USA 80018008,
 * 80018048). */
#include "parts.h"
#include "n_object.h"

/* Clears the halfword at +0x30 of record number a1, 0x2C bytes each from a0, when it is not 0 (USA 80015468). */
int record_mark_cleared(void)
{
    uint32_t rec = R[A0] + R[A1] * 0x2Cu;
    if (mem_r16(rec + 0x30u) != 0) mem_w16(rec + 0x30u, 0);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* A byte of the game's variables, answered as it is (USA 8001549C). */
int byte_at_fixed_place(void)
{
    R[V0] = mem_r8(0x8005F408u);
    SPARE(COMPILED);
    return 1;
}

/* Clears the halfword at +0x24 of the object in a0 (USA 8001CA60; its only caller is 8001CC6C). */
int clear_object_halfword(void)
{
    mem_w16(R[A0] + 0x24u, 0);
    SPARE(COMPILED);
    return 1;
}

/* Two wrappers that hand the game's 80018088 (which looks something up: a0, a1 and a2 are passed on as they come, a3 and
 * three stack words are filled in) a record's own numbers: the object a0 holds a pointer at +0x10 to the record and a
 * number of its own, at +0x20 or +0x1C. The first takes the record's +0x1C and +0x28, and the address of its +0x2C;
 * the second its +0x34 and +0x40, and the address of its +0xC (USA 80018008, 80018048). */
uint32_t lookup_with_first_record(uint32_t pc)
{
    uint32_t rec;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x20, 0);
        rec = r32(R[A0] + 0x10u);
        w32(R[SP] + 0x10u, r32(R[A0] + 0x20u));
        w32(R[SP] + 0x18u, rec + 0x2Cu);
        w32(R[SP] + 0x14u, r32(rec + 0x28u));
        R[A3] = r32(rec + 0x1Cu);
        DEAD(NO_V0);
        CALL(80018088, 4, 80018038);
        SPARE(COMPILED);
        return frame_out(0x28, 0x20, 0);
    default:
        return leave_it(pc);
    }
}

uint32_t lookup_with_second_record(uint32_t pc)
{
    uint32_t rec;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x20, 0);
        rec = r32(R[A0] + 0x10u);
        w32(R[SP] + 0x10u, r32(R[A0] + 0x1Cu));
        w32(R[SP] + 0x18u, rec + 0xCu);
        w32(R[SP] + 0x14u, r32(rec + 0x40u));
        R[A3] = r32(rec + 0x34u);
        DEAD(NO_V0);
        CALL(80018088, 4, 80018078);
        SPARE(COMPILED);
        return frame_out(0x28, 0x20, 0);
    default:
        return leave_it(pc);
    }
}
