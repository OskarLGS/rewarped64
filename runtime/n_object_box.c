/* The matrix an object is drawn and touched with (USA 8001B630), worked out each time it has moved: by what the object
 * is (a model, or one of the kinds of flat picture) and by the order its turns go in, a table says which function
 * draws it, noted for later in the first word of `out`, and which one makes the matrix. The four that the table of
 * the second has are turn_matrix (n_turn_matrix.c). Of the sixteen orders the tables have, all but the first two, which mean
 * "the usual one", lead to one of the four: an object with any other would send the original off to an address that is no function. */
#include "parts.h"
#include "n_object.h"

void turn_matrix(int order, uint32_t to, uint32_t angles, uint32_t scales, uint32_t more);

enum { MAKERS = 0x8005C1B0, DRAWERS = 0x8005C1F0, USUAL_PICTURE = 0x80067A30, USUAL_MODEL = 0x80067A34 };

int object_box(uint32_t o, uint32_t out)
{
    uint32_t anim = r32(o + O_ANIM), what, order, drawer, usual, maker, record = r32(o + O_RECORD), more = 0;
    int turns;

    if (!anim) return 1;
    what = mem_r8(anim);
    if (what != 1 && what != 2 && what != 5) return 1;
    order = mem_r8(o + O_KIND);
    drawer = r32(DRAWERS + order * 4);
    usual = r32(what == 1 ? USUAL_MODEL : USUAL_PICTURE);
    if (!drawer) {
        order = usual;
        drawer = r32(DRAWERS + order * 4);
    }
    maker = r32(MAKERS + order * 4);
    turns = maker == 0x8003D470u ? 0 : maker == 0x8003F044u ? 1 : maker == 0x8003E754u ? 2 : maker == 0x80040C20u ? 3 : -1;
    if (turns < 0) return NOT_OURS("an object turns in an order that n_object_box.c does not have");
    if (what == 1) {
        more = r32(record + 0x28);
        more = or_low(more + 0x10); /* 0: its entry was not found, and the original reads the first bytes of the memory */
        if (!PLAIN(more)) return NOT_OURS("an object's model is nowhere in memory");
        more = r32(more);
    } else {
        int32_t wide = i32(o + O_SIZE);
        w32(out + 4, (wide < 0 ? -wide : wide) / 27279);
    }
    w32(out, drawer);
    turn_matrix(turns, record, o + O_TURN, o + O_SIZE, more);
    return 1;
}

int object_matrix(void)
{
    if (!object_box(R[A0], R[A1])) return 0;
    SPARE(COMPILED | NO_V0);
    return 1;
}
