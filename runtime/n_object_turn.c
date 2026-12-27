/* The objects' turn: what happens to every object, once a picture (USA 8001D16C, 80019A38, 80019900, 8001970C and
 * 8001D674 with 8001D67C). The objects hang from eight lists, and from one another: an object's own list holds what
 * goes with it. The four functions before the last walk all that, and take what to do with each object, and something
 * to give it, as arguments; every picture they are asked for the last one, object_turn, which
 *
 *   - decides by the object's kind, and by what the game has switched on, whether it lives now (a pause stops some
 *     kinds and not others; when the camera is far the object is drawn but does nothing);
 *   - runs its script: the part for every picture, and the main one if what it waits for has passed;
 *   - has it move (n_movement.c), and puts it in the drawing lists (n_queue_for_drawing.c).
 *
 * They call the script interpreter and one another, so they are functions in parts (parts.h). */
#include "parts.h"
#include "n_object.h"

int pose_for_drawing(void), queue_now(void), push_frame(void);
uint32_t object_movement(uint32_t pc), object_turn(uint32_t pc);
void scripts_ready(void);

enum { DIED = -0x19, FINE = -0xFF, OBJECT_TURN = 0x8001D674 };

/* Something done to an object and to all that hang from it (8001970C): s0 the object, then the next of its list; s1 what
 * to do, s2 what to give it, s3 its answer. An object that answers that it is over is taken away with what hangs from it. */
uint32_t each_hanging(uint32_t pc)
{
    uint32_t v, one;
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 4);
        R[S0] = R[A0]; R[S1] = R[A1]; R[S2] = R[A2];
        R[A1] = R[S2];
#ifdef R64_SMALL
        if (R[S1] == OBJECT_TURN) {
            R[RA] = 0x80019738u;
            R[V0] = r32(HERO); /* all that the two instructions at 8001D674 do */
            v = object_turn(0);
            if (v != 0x80019738u) return v;
        } else
#endif
        {
            CALL_AT(R[S1], 2, 80019738);
        }
        v = R[V0];
        R[S3] = v;
        if (v == (uint32_t)DIED) {
            R[A0] = R[S0]; R[A1] = 0;
            CALL(8001A844, 2, 80019750);
            R[V0] = (uint32_t)DIED;
            return frame_out(0x28, 0x10, 4);
        }
        for (one = r32(R[S0] + 0x4C); one && r32(one); one = R[S0]) {
            R[S0] = r32(one + 0x48); /* it may go */
            R[A0] = one; R[A1] = R[S1]; R[A2] = R[S2];
            CALL_OURS(each_hanging, 8001970C, 3, 80019784);
        }
        R[V0] = R[S3];
        return frame_out(0x28, 0x10, 4);
    default:
        return leave_it(pc);
    }
}

/* The same for a whole list (80019900). */
uint32_t each_of_list(uint32_t pc)
{
    uint32_t one;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 3);
        R[S1] = R[A1]; R[S2] = R[A2];
        for (one = r32(R[A0] + (r32(R[A0]) == 2 ? 4 : 0x4C)); one; one = R[S0]) {
            R[S0] = r32(one + 0x48);
            R[A0] = one; R[A1] = R[S1]; R[A2] = R[S2];
            CALL_OURS(each_hanging, 8001970C, 3, 80019954);
        }
        R[V0] = (uint32_t)FINE;
        return frame_out(0x20, 0x10, 3);
    default:
        return leave_it(pc);
    }
}

/* And for the eight lists (80019A38), each given to a function. */
uint32_t each_list(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x28, 0x10, 5);
        R[S2] = R[A0]; R[S3] = R[A1]; R[S4] = R[A2];
        R[S1] = 0;
        R[S0] = GAME + 8;
        do {
            R[A0] = R[S0]; R[A1] = R[S3]; R[A2] = R[S4];
            CALL_AT(R[S2], 3, 80019A7C);
            R[S1]++;
            R[S0] += 8;
        } while (R[S1] < 8);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x28, 0x10, 5);
    default:
        return leave_it(pc);
    }
}

/* All of them, once a picture (8001D16C). */
uint32_t objects_turn(uint32_t pc)
{
    uint32_t ride, i;
    switch (pc) {
    case 0:
        frame_in(0x20, 0x10, 2);
        R[S1] = R[A0];
        R[S0] = GAME;
        w32(G_TIME, r32(r32(CLOCK + 4) + 0x10) / PICTURE_TIME);
        w32(GAME + 0x5C, 0); /* no boxes to touch yet (n_touch_box.c) */
        w32(GAME + 0x58, GAME + 0x4B0);
        i = r32(HERO); /* while there is none the original reads low memory, all the same to it */
        ride = r32((i ? i : 0x80000000u) + O_STATE) >> 28; /* how far from the hero things can be touched */
        for (i = 0; i < 3; i++) w32(GAME + 0x384 + i * 4, ride == 8 ? 0x9C4000 : ride == 13 ? 0x1F4000 : i == 1 ? 0xAF000 : 0x96000);
        scripts_ready();
        if (r32(HERO)) {
            w32(HERO + 8, 0);
            R[A0] = 0x80019900; R[A1] = OBJECT_TURN; R[A2] = R[S1];
            CALL_OURS(each_list, 80019A38, 3, 8001D25C);
            ride = r32(r32(HERO) + O_STATE) >> 28;
            if (ride == 10 || (ride == 14 && r32(G_FLAGS) & 0x40000000)) {
                R[A0] = r32(HERO); R[A1] = R[A0] + O_AT; R[A2] = 0x80067E40;
                CALL(8002B838, 3, 8001D2B0);
            }
        }
        w32(0x1F80005C, 0x8005D120);
        SPARE(COMPILED | NO_V0);
        return frame_out(0x20, 0x10, 2);
    default:
        return leave_it(pc);
    }
}

/* By an object's kind (1 to 9, in the second byte of a word of its code's entry), the bit of G_FLAGS that says whether
 * that kind lives now, and the one that says whether it is drawn. Kind 0 stands for all the rest. */
static const uint16_t switches[10][2] = { { 8, 0 }, { 0x20, 0 }, { 0x100, 0 }, { 0x80, 0x40 }, { 0x400, 0x800 }, { 0x80, 0x40 }, { 0x80, 0x40 }, { 8, 0 }, { 8, 0 }, { 0x400, 0x800 } };
static uint32_t kind_of(uint32_t o)
{
    uint32_t kind = r32(r32(r32(o + 0xC) + 0x10) + 4);
    return (kind & 0xFF) || kind > 0x900 ? 0 : kind >> 8;
}
static uint32_t special(uint32_t o) { return (r32(o + O_DOES) & 0x2000000) || (r32(o + O_STATE) & 0x8000); }

static int lives(uint32_t o)
{
    uint32_t flags = r32(G_FLAGS);
    return ((flags & 0x8000) && special(o)) || (flags & switches[kind_of(o)][0]);
}

static int drawn(uint32_t o, uint32_t near)
{
    uint32_t flags = r32(G_FLAGS), kind, yes = 0, always = r32(o + O_STATE) & 0x40000;
    if (!r32(o + O_ANIM) || mem_r8(o + O_KIND) == 1 || (r32(o + O_DOES) & 0x100) || !(flags & 4)) return 0;
    kind = kind_of(o);
    if ((flags & 0x4000) && special(o)) yes = 1;
    else if (kind == 1) yes = (flags & 0x10) && ((r32(GAME + 0x19C) & 1) || r32(0x8006087C) || r32(o + O_MODE) != 4);
    else if (kind == 2) yes = (flags & 0x200) && (near || always || !r32(GAME + 0x90));
    else yes = flags & switches[kind][1];
    return yes && (near || (flags & 0x8000000) || always);
}

/* One object: s0; s1 says that it is near enough to live. In the frame, 0x18 is where it was and how it was turned (for
 * what stands on it, n_movement.c) and 0x10 two words for the drawing. Answers -255, or what its script says if that ends. */
uint32_t object_turn(uint32_t pc)
{
#define o R[S0]
    uint32_t w, top, i;
    switch (pc) {
    case 0:
        frame_in(0x40, 0x30, 2);
        o = R[A0]; R[S1] = R[A1];
        if (o == R[V0]) {
            CALL(80015798, 0, 8001D6A0); /* the hero is first of all: the pad is read here */
        }
        w32(G_TURN_OF, o);
        i = r32(G_FLAGS) & 8;
        if (i && (r32(o + O_STATE) & 0x40000)) R[S1] = 1;
        if (R[S1] && i && lives(o)) {
            w32(o + O_SINCE, r32(G_TIME));
            if (r32(o + O_DOES) & 0x10) for (i = 0; i < 24; i += 4) w32(R[SP] + 0x18 + i, r32(o + O_AT + i));
            if (r32(o + O_EVERY)) {
                R[A0] = o; R[A1] = 0; R[A2] = 0xFFFF;
                push_frame();
                w32(o + O_PLACE, r32(o + O_EVERY));
                R[A0] = o; R[A1] = 3; R[A2] = 0;
                CALL(80038E28, 3, 8001D860);
                if ((int32_t)R[V0] >= -0xFE) return frame_out(0x40, 0x30, 2);
            }
            top = r32(o + O_TOP);
            w = r32(top - 4); /* since when it waits, and in the top eight bits for how many pictures */
            if (r32(G_TIME) - (w & 0xFFFFFF) >= w >> 24 || w >> 24 < 2) {
                w32(o + O_TOP, top - 4);
                R[A0] = o; R[A1] = 4; R[A2] = 0;
                CALL(80038E28, 3, 8001D8C0);
                if ((int32_t)R[V0] >= -0xFE) return frame_out(0x40, 0x30, 2);
            }
            R[A0] = o; R[A1] = R[S1];
            pose_for_drawing();
            R[A0] = o; R[A1] = R[SP] + 0x18; R[A2] = R[SP] + 0x10;
            CALL_OURS(object_movement, 8001E78C, 3, 8001D8F0);
            w32(o + O_IS, r32(o + O_IS) & ~0x20u);
        } else {
            R[A0] = o; R[A1] = R[SP] + 0x10;
            if (!object_box(o, R[A1])) {
                CALL(8001B630, 2, 8001D910);
            }
        }
        if (drawn(o, R[S1])) {
            R[A0] = o; R[A1] = R[SP] + 0x10;
            if (!queue_now()) {
                CALL(8001B7A0, 2, 8001DB18);
            }
        }
        w32(G_TURN_OF, 0);
        R[V0] = (uint32_t)FINE;
        return frame_out(0x40, 0x30, 2);
    default:
        return leave_it(pc);
    }
#undef o
}

/* The first instruction of the above, which the compiler moved up: which object is the hero (USA 8001D674). */
uint32_t object_turn_of_first(uint32_t pc)
{
    if (pc) return leave_it(pc);
    R[V0] = r32(HERO);
    return object_turn(0);
}
