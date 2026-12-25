/* Things that count along a cycle of steps and, at each, change what they show or where they are, in two level files
 * (docs/11, "The code of the level files"). Written by hand from piece D34D77A53FF43DBB. */
#include "stretch.h"
#include "stretch_divide.h"

enum { K_NOW = 0x150, K_WHERE = 0x154, K_ROUND = 0x158, K_RUN = 0x15C, K_STEPS = 0x148, K_START = 0x14C, K_FIRST = 0x144,
       K_LENGTH = 0x140, K_FLAGS = 0xAC, K_BIG = 0xF4, K_SHOWN = 0xEC, K_LIMIT = 0xF8, K_FROM = 0x9C, K_TO_Y = 0xA0, K_TO_Z = 0xA4,
       K_Y = 0x64, K_Z = 0x68, K_WANTED = 0xE8, K_HEADING = 0x94, K_BORN = 0x60 };

/* Where it is in its cycle: the picture count and a start, taken round the number of steps. Before the first limit it is
 * "the first part" (the cycle's low seven bits and the rest, with the bit set in its flags); else it is the second part, the
 * step less the limit. Either way the script goes on from a place of its own */
void stepper_starts(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t now = remainder_of(r32(S_PICTURE) + get(K_START), get(K_STEPS));
    const uint32_t flags = get(K_FLAGS) & 0xFFFFFFFEu, first = get(K_FIRST);
    (void)at;
    put(K_NOW, now); put(K_FLAGS, flags);
    if ((int32_t)now < (int32_t)first) {
        const uint32_t low = now & 0x7F, round = sar(now, 7);
        put(K_WHERE, low); put(K_FLAGS, flags | 1); put(K_ROUND, round); put(K_RUN, 0);
        if ((int32_t)low >= 0x20) {
            put(K_BIG, (round << 8) + 0x100);
            GO(0x8C);
        }
        put(K_BIG, (round << 8) + sar(low << 8, 5));
        GO(0xCC);
    }
    {
        const uint32_t part = now - first;
        put(K_WHERE, part); put(K_FLAGS, flags | 1);
        if ((int32_t)part < (int32_t)get(K_LENGTH)) GO(0x154);
        GO(0x270);
    }
}

/* What it shows is set to a number made of the place in its cycle; or its run is added to where it is */
void stepper_shows(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x94: put(K_SHOWN, (get(K_WHERE) - 0x20) << 8); GO(0xF4);
    case 0xD4: {
        const uint32_t w = get(K_WHERE);
        put(K_SHOWN, w << 8); put(K_WHERE, w - 0x10);
        GO(0xF4);
    }
    case 0xFC: put(K_Y, get(K_Y) + get(K_RUN)); GO(0x118);
    }
    DONE;
}

/* These just go on with the script */
void stepper_goes_on(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    (void)at;
    GO(0x2BC);
}

/* A number is put on the stack for the script to use */
void stepper_pushes(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x15C: push(get(K_LIMIT) - 0x100); GO(0x17C);
    case 0x22C: push(0x3000 + ((get(K_WHERE) & 0xF) << 8)); GO(0x258);
    case 0x278: push(0x4000 + ((get(K_WHERE) - get(K_LENGTH)) << 8)); GO(0x2A8);
    case 0x44C: push(0x6400); GO(0x464);
    }
    DONE;
}

/* Where it is goes a fraction of the way (its place in the cycle out of the cycle's length) from where it was to the place it
 * is going to, on each of the three axes */
void stepper_slides(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    const uint32_t part = get(K_WHERE), length = get(K_LENGTH);
    const uint32_t x = get(K_BORN), y = get(K_Y), z = get(K_Z);
    (void)at;
    put(K_BORN, x + divide((get(K_FROM) - x) * part, length));
    put(K_Y, y + divide((get(K_TO_Y) - y) * part, length));
    put(K_Z, z + divide((get(K_TO_Z) - z) * part, length));
    GO(0x224);
}

/* A stack word is made 1 when it is what the object wanted, else 0. The next one does that to the top word, joins it with
 * whether the shown number is outside a band (up to 0x2000 or from 0x4000), takes the word below with it and, when all are
 * false, makes the heading 0. The last stores the top word as the heading */
void stepper_asks(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x2C4: w32(TOP, get(K_WANTED) == r32(TOP)); GO(0x2E4);
    case 0x2EC: {
        const uint32_t same = get(K_WANTED) == r32(TOP), shown = get(K_SHOWN);
        const uint32_t in_band = ((int32_t)shown < 0x2001) | !((int32_t)shown < 0x4000);
        const uint32_t both = same && in_band, low = r32(TOP - 4) | both;
        stack_moves(-2);
        if (!low) { put(K_HEADING, 0); GO(0x37C); }
        GO(0x348);
    }
    case 0x350: {
        const uint32_t v = r32(TOP);
        put(K_HEADING, v); stack_moves(-1);
        GO(0x37C);
    }
    }
    DONE;
}

/* From the first of these, when the shown number is inside a band (0x1200 up to 0x5300) and is what the object wanted, the
 * script is told so in one way if it is exactly 0x1200; else, as from the second, in another way if it is exactly 0x4900.
 * When nothing fits 0x6400 is put on the stack for the script */
void stepper_matches(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    if (at == 0x384) {
        const uint32_t same = get(K_WANTED) == r32(TOP), shown = get(K_SHOWN);
        const uint32_t in_band = !((int32_t)shown < 0x1200) && ((int32_t)shown < 0x5301);
        stack_moves(-1);
        if (!(same && in_band)) { push(0x6400); GO(0x48C); }
        if (shown == 0x1200) GO(0x3EC);
    }
    if (get(K_SHOWN) == 0x4900) GO(0x438);
    push(0x6400);
    GO(0x464);
}
