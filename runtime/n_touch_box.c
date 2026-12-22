/* The boxes that things are touched by (USA 8002D0E8 and 8002D85C). Every picture, each object that can be touched
 * puts its boxes in a list; the hero's collisions go through the list. A box is an object, a kind and two corners;
 * a model may have several, kept with the frame of its animation that is being shown.
 *
 *   kind 0, 0x20 bytes: the box stands square in the world, turned by quarters of a turn at most
 *   kind 1, 0x44 bytes: the box as the model has it, where the object is, and the square box round it once turned
 *
 * The list has room for 0x48 boxes in 0x900 bytes; when it is full the last one makes room. */
#include "parts.h"
#include "n_math.h"

void turned_place(int32_t v[3], uint32_t place, uint32_t angles, uint32_t scales);
void turned_box(uint32_t to, uint32_t box, uint32_t matrix, uint32_t place);

enum { GAME_AT = 0x80068E98, NEXT = GAME_AT + 0x58, COUNT = GAME_AT + 0x5C, LIST = GAME_AT + 0x390, ROOM = GAME_AT + 0x4B0, HERO = 0x80060A90 };

void drop_touch_box(void)
{
    uint32_t n = r32(COUNT), kind;
    if (!n) return;
    w32(COUNT, --n);
    kind = r32(r32(LIST + n * 4)) & 7;
    w32(NEXT, r32(NEXT) - (kind == 0 ? 0x20 : kind == 1 ? 0x44 : 0));
}

/* Box number `which` of the object's model (-2: its first; or, if it is no model, one made from its size). Answers where it is in the list, or 0. */
uint32_t touch_box(uint32_t o, int32_t which)
{
    uint32_t anim = r32(o + 0xE8), frame = 0, box = 0, kind = 0, rec, end, n, i, way, hero;
    int32_t mid[3], size[3];
    int model = anim && mem_r8(anim) == 1;

    if (which == -2 && model) which = 0;
    if (which >= 0 && model) {
        frame = r32(r32(o + 8) + 0x20);
        if ((uint32_t)which >= r32(frame + 0x14)) return 0;
        box = frame + 0x1C + (uint32_t)which * 0x28; /* its kind, a place to turn about, and its two corners */
        kind = r32(box) & 7;
    }
    if (i32(COUNT) >= 0x48 || ((int32_t)(r32(NEXT) - ROOM) >> 2) >= 0x240) drop_touch_box();
    rec = r32(NEXT);
    if (kind != 1) kind = 0;
    end = rec + (kind ? 0x44 : 0x20);
    if (end >= GAME_AT + 0xDB0) return 0;
    n = r32(COUNT);
    w32(NEXT, end);
    w32(LIST + n * 4, rec);
    w32(COUNT, n + 1);
    w32(rec + 4, o);
    w32(rec, kind);
    for (i = 0; i < 3; i++) size[i] = i32(o + 0x78 + i * 4);
    if (size[0] < 0 && !kind) size[0] = -size[0]; /* a negative width only mirrors the picture */

    if (!frame) { /* no box of its own: one from its size */
        for (i = 0; i < 3; i++) {
            uint32_t at = r32(o + 0x60 + i * 4), half = (uint32_t)((int32_t)((uint32_t)size[i] * 200) >> 4);
            w32(rec + 8 + i * 4, at - half);
            w32(rec + 0x14 + i * 4, at + half);
        }
        return rec;
    }
    if (kind) {
        for (i = 0; i < 6; i++) w32(rec + 8 + i * 4, r32(box + 0x10 + i * 4));
        for (i = 0; i < 3; i++) w32(rec + 0x20 + i * 4, r32(o + 0x60 + i * 4));
        turned_box(rec + 0x2C, rec + 8, r32(o + 8), rec + 0x20);
        return rec;
    }

    way = r32(o + 0x70) & 0xFFF;
    for (i = 0; i < 3; i++) mid[i] = i32(box + 4 + i * 4);
    if (!r32(o + 0x70) && !r32(o + 0x6C) && r32(o + 0x78) == 0x1000) for (i = 0; i < 3; i++) mid[i] += i32(o + 0x60 + i * 4);
    else turned_place(mid, o + 0x60, o + 0x6C, o + 0x78);
#define SIDE(end, i) ((int32_t)((uint32_t)(i32(box + 0x10 + (end) * 12 + (i) * 4) >> 8) * (uint32_t)size[i]) >> 4)
    {
        int32_t x0 = SIDE(0, 0), x1 = SIDE(1, 0), z0 = SIDE(0, 2), z1 = SIDE(1, 2), t;
        if (way - 0x200 < 0xC01) { /* not facing ahead: the quarter of a turn nearest to where it faces */
            if (way < 0x600) { t = x0; x0 = z0; z0 = -x1; x1 = z1; z1 = -t; }
            else if (way < 0xA00) { z0 = -z1; z1 = -SIDE(0, 2); }
            else { t = x0; x0 = -z1; z1 = x1; x1 = -z0; z0 = t; }
        }
        w32(rec + 8, mid[0] + x0); w32(rec + 0x14, mid[0] + x1);
        w32(rec + 0xC, mid[1] + SIDE(0, 1)); w32(rec + 0x18, mid[1] + SIDE(1, 1));
        w32(rec + 0x10, mid[2] + z0); w32(rec + 0x1C, mid[2] + z1);
    }
    hero = r32(r32(HERO) + 0x100) >> 28; /* what the hero rides makes everything easier to touch */
    n = hero == 0xB || hero == 9 ? 30000 : hero == 0xE ? 100000 : 0;
    if (n) for (i = 0; i < 3; i += 2) {
        w32(rec + 8 + i * 4, r32(rec + 8 + i * 4) - n);
        w32(rec + 0x14 + i * 4, r32(rec + 0x14 + i * 4) + n);
    }
    return rec;
}

int touch_box_added(void) { R[V0] = touch_box(R[A0], (int32_t)R[A2]); SPARE(COMPILED); return 1; }
int touch_box_dropped(void) { drop_touch_box(); SPARE(NO_V0 | NO_V1); return 1; }
