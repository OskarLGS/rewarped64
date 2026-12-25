/* Things that take one of a few kinds of animation: a number in the object says which (counted round in fives), the
 * animation is begun, and its pictures are then stepped through one by one up to a last. Two copies of the same code, for two
 * animations of different lengths, and three small jobs that go with them (docs/11, "The code of the level files"). The
 * piece is in one level file. Written by hand from piece F4A9CF8A80B7D282. */
#include "stretch.h"
#include "stretch_divide.h"

enum {
    O_KIND_GIVEN = 0x140, O_PICKED = 0xD8, O_FIRST_ANIM = 0x150, O_SECOND_ANIM = 0x158,
    O_REMEMBERED = 0x9C, O_WHERE_TO = 0x168, O_HEIGHT = O_AT + 4, O_OWNER = 0x54
};

/* The kind: from the number the object holds, those from 31 up are the first and the rest are counted round five from the
 * second. It is kept in the object, and in the frame's first variable where the script looks at it */
static inline uint32_t kind_picked(uint32_t o)
{
    const uint32_t given = get(O_KIND_GIVEN);
    put(O_PICKED, (int32_t)given < 0x1F ? remainder_of(given - 1, 5) : 0);
    w32(OWN(0), get(O_PICKED));
    stack_moves(1);
    return r32(OWN(0));
}

/* An animation is begun at its picture before the first, and the number of the first goes to the script */
static inline void begun(uint32_t o, uint32_t which)
{
    put(O_ANIM, get(which));
    put(O_STEP_OF, 0u - 0x100);
    stack_moves(-1);
    push(get(O_STEP_OF) + 0x100);
}

/* The next picture is the number plus a picture: below a limit it goes to the script (and answers whether it did) */
static inline int stepped(uint32_t o, uint32_t limit)
{
    const uint32_t next = get(O_STEP_OF) + 0x100;
    if ((int32_t)next >= (int32_t)limit) return 0;
    push(next);
    return 1;
}

/* The first animation: of the six kinds, each goes on at a place of its own in the script with the animation put back
 * at its start; any other begins the animation */
void first_animation_picked(uint32_t at, uint32_t base)
{
    static const uint16_t where[6] = { 0x074, 0x0A4, 0x0D4, 0x104, 0x134, 0x164 };
    IN_A_SCRIPT;
    uint32_t kind;
    (void)at;
    kind = kind_picked(o);
    if (kind < 6) { put(O_ANIM, 0); GO(where[kind]); }
    begun(o, O_FIRST_ANIM);
    GO(0x1B8);
}

/* What the script did for each kind has been done: the animation begins */
void first_animation_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    begun(o, O_FIRST_ANIM);
    GO(0x1B8);
}

/* A picture further in the first animation, up to 15 */
void first_animation_steps(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (stepped(o, 0xF01)) GO(0x1B8);
    GO(0x1E0);
}

/* The second animation, as the first but without putting the animation back at its start */
void second_animation_picked(uint32_t at, uint32_t base)
{
    static const uint16_t where[6] = { 0x258, 0x280, 0x2A8, 0x2D0, 0x2F8, 0x320 };
    IN_A_SCRIPT;
    uint32_t kind;
    (void)at;
    kind = kind_picked(o);
    if (kind < 6) GO(where[kind]);
    begun(o, O_SECOND_ANIM);
    GO(0x374);
}

void second_animation_begins(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    begun(o, O_SECOND_ANIM);
    GO(0x374);
}

/* A picture further in the second animation, up to 8 */
void second_animation_steps(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    if (stepped(o, 0x801)) GO(0x374);
    GO(0x39C);
}

/* The animation is put back at its start, and nothing else is done; the second of its places only jumps to the first */
void animation_put_back(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    put(O_ANIM, 0);
    GO(0x3BC);
}

/* A place with nothing to do: the script goes on */
void animation_goes_on(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    GO(0x410);
}

/* A height is asked about: it is kept, and nearer than a limit the answer is whether it lies within 0xC800 of the owner's
 * height (above it as much as below it), else where it is to go is taken from three words of its own */
void height_is_asked_about(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, mine, theirs;
    if (at == 0x418) {
        v = pop();
        put(O_PICKED, v);
        if ((int32_t)v <= 0x16800) {
            mine = get(O_HEIGHT);
            theirs = r32(get(O_OWNER) + O_AT + 4);
            push((int32_t)(mine - 0xC800) < (int32_t)theirs && (int32_t)theirs < (int32_t)(mine + 0xC800));
            GO(0x494);
        }
    }
    put(O_REMEMBERED, get(O_WHERE_TO)); put(O_REMEMBERED + 4, get(O_WHERE_TO + 4)); put(O_REMEMBERED + 8, get(O_WHERE_TO + 8));
    GO(0x4BC);
}

/* A height was given: it is kept, and what is left in its place is whether it is far enough (from 0x106800 up) */
void height_is_far(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t v = r32(TOP);
    (void)at;
    w32(TOP, (int32_t)v >= 0x106800);
    put(O_PICKED, v);
    GO(0x4E8);
}
