/* Things that go through a cycle, swell in three steps as it goes, and shove aside the one that follows them when it is near
 * (docs/11, "The code of the level files"). The cycle is the count of pictures (kept in the game's frame) taken by a period;
 * what part of it a thing is in decides what it does. Written by hand from piece A35F61ECB2B721B5, in one level file. */
#include "disc.h"
#include "stretch.h"

enum {
    O_CYCLE_AT = 0x148, O_PERIOD = 0x14C, O_OPEN_FROM = 0x140, O_OPEN_LEN = 0x144,
    O_RATE = 0x154, O_STARTED = 0x150, O_GOT = 0xD8, O_YES = 0xD4, O_TURNED_BY = 0x158, O_ROUND = 0x70,
    O_FOLLOWED = 0x54, O_MADE_BY = 0x44, O_STRENGTH = 0x180, O_ASKED = 0x184, O_WITH_LIFT = 0x17C,
    O_SIZE_SET = 0x15C,                       /* three sizes, one for each step: 0x15C, 0x160, 0x164 */
    O_STEP_NOW = 0x168,                       /* where each is in what it grows to: 0x168, 0x16C, 0x174 */
    O_LAST_SIZE = 0x170, O_LAST_KEPT = 0x178, O_KEPT_PICTURE = 0xEC,
    O_FLAGS_OF_FOLLOWED = 0x100, O_MODE_OF_FOLLOWED = 0x108,
};

/* The signed remainder as the processor leaves it in the high register, nonsense included */
static inline uint32_t remainder_of(uint32_t a, uint32_t b)
{
    if (!b || (a == 0x80000000u && b == 0xFFFFFFFFu)) return b ? 0u : a;
    return (uint32_t)((int32_t)a % (int32_t)b);
}
static inline uint32_t over(uint32_t a, int32_t b) { return (uint32_t)((int32_t)a / b); }
static inline void set_the_picture_size(uint32_t o, uint32_t v) { mem_w16(o + 0x20, 0x1000 - v); }

/* Where in its cycle it is: the pictures so far, moved on by its phase, round the period */
static inline uint32_t in_the_cycle(uint32_t o) { return remainder_of(r32(S_PICTURE) + get(O_CYCLE_AT), get(O_PERIOD)); }
/* A thing that just began: its rate, and whether it is counted from the start */
static inline void takes_rate(uint32_t o, uint32_t rate, uint32_t started)
{
    if (get(O_IS) & 0x20) { put(O_RATE, rate); put(O_STARTED, started); }
}
/* What the script is told to do about the rate: it asks and then gets back an amount to turn by, in thirtieths */
static inline void asks_about_rate(uint32_t o, uint32_t what) { push2(get(O_RATE), what); }
static inline void turns_by_what_it_was_told(uint32_t o)
{
    const uint32_t v = r32(TOP);
    put(O_TURNED_BY, v); put(O_ROUND, get(O_ROUND) + over(v, PAL(0x1E, 0x19)));
    stack_moves(-1);
}

/* How far in its cycle it is, put to the script as a yes or a no, and the script's talk with what it does about the rate */
void pulse_cycle(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t phase;
    switch (at) {
    case 0x000: takes_rate(o, 0x800, 0); phase = in_the_cycle(o); push((int32_t)phase >= (int32_t)get(O_OPEN_FROM)); put(O_GOT, phase); GO(0x064);
    case 0x100:
        takes_rate(o, 0x4000, 0); phase = in_the_cycle(o) - get(O_OPEN_FROM);
        push((int32_t)phase >= PAL(6, 5)); put(O_GOT, phase);
        GO(0x168);
    case 0x1E8:
        takes_rate(o, 0x4000, 1); phase = in_the_cycle(o) - (get(O_OPEN_FROM) + PAL(6, 5));
        push((int32_t)phase >= (int32_t)get(O_OPEN_LEN)); put(O_GOT, phase);
        GO(0x25C);
    case 0x2DC:
        takes_rate(o, 0x800, 0); phase = in_the_cycle(o) - (get(O_OPEN_FROM) + (PAL(6, 5) + get(O_OPEN_LEN)));
        push((int32_t)phase < 0); put(O_GOT, phase);
        GO(0x350);
    case 0x3C4:
        if (get(O_IS) & 0x20) { put(O_RATE, 0x4000); put(O_STARTED, 0); GO(0x3F0); }
        asks_about_rate(o, PAL(0x3BB, 0x47A));
        GO(0x418);
    case 0x06C: asks_about_rate(o, PAL(0x1DD, 0x23D)); GO(0x08C);
    case 0x170: asks_about_rate(o, PAL(0x3BB, 0x47A)); GO(0x190);
    case 0x264: asks_about_rate(o, PAL(0x1DD, 0x23D)); GO(0x284);
    case 0x358: asks_about_rate(o, PAL(0x1DD, 0x23D)); GO(0x378);
    case 0x3F8: asks_about_rate(o, PAL(0x3BB, 0x47A)); GO(0x418);
    case 0x094: case 0x198: case 0x28C: case 0x380: case 0x420: turns_by_what_it_was_told(o); DONE;
    }
    DONE;
}

/* Whether the one it follows is at about its own height, and neither standing on something nor carried; and the shove on it,
 * greater the nearer it is. */
static inline uint32_t is_free(uint32_t who) { return !(r32(who + O_FLAGS_OF_FOLLOWED) & 0x20) && r32(who + O_MODE_OF_FOLLOWED) == 0; }

static inline void looks_at_the_one_it_follows(uint32_t o, uint32_t answer)
{
    const uint32_t who = get(O_FOLLOWED);
    uint32_t flag = is_free(who), made, low, high, at;
    put(O_STRENGTH, answer); put(O_GOT, 0);
    stack_moves(-1);
    if (flag && answer) {
        made = r32(get(O_MADE_BY) + 0x64); at = r32(who + 0x64);
        low = made + 0xFFFE7000u; high = made + 0xFA000;
        flag = (int32_t)at >= (int32_t)low && (int32_t)at <= (int32_t)high;
    } else flag = 0;
    put(O_YES, flag);
    if (flag) {
        const uint32_t dx = get(0x60) - r32(who + 0x60), near = size_of(dx);
        uint32_t push_by, shove;
        w32(OWN(0), 0); w32(OWN(1), 0); w32(OWN(2), 0); w32(OWN(3), 0);
        stack_moves(4);
        w32(OWN(0), dx); w32(OWN(1), near);
        if ((int32_t)near <= 0x96000) {
            push_by = over(sar(0x96000 - near, 8) * 0x3200, 0x960);
            w32(OWN(2), push_by);
            if ((int32_t)near <= 0xC800) put(O_GOT, 1);
            shove = sar(push_by * get(O_STRENGTH), 8);
            w32(who + 0x88, r32(who + 0x88) - shove);
            w32(OWN(3), shove); w32(OWN(2), shove);
            if ((int32_t)dx < 0) w32(OWN(2), 0u - shove);
            w32(who + 0x84, r32(who + 0x84) + r32(OWN(2)));
        }
        stack_moves(-4);
    }
}

/* What there is to do for the one it follows once it was shoved: the script is asked, and after the answer too */
static inline uint32_t shoved_and_free(uint32_t o)
{
    const uint32_t f = get(O_GOT) ? is_free(get(O_FOLLOWED)) : 0;
    put(O_YES, f);
    return f;
}

/* Questions the script asks about the follower, and what it does to it */
void pulse_shoves(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    switch (at) {
    case 0x594: case 0x10DC:
        if (!get(O_WITH_LIFT)) DONE;
        push2(0x100, PAL(0x2A, 0x33));
        GO(at == 0x594 ? 0x5C4 : 0x110C);
    case 0xA28: case 0xD08:
        d08: if (!get(O_WITH_LIFT)) DONE;
        push2(0, PAL(0x2A, 0x33));
        GO(at == 0xA28 ? 0xA58 : 0xD38);
    case 0x5CC: case 0x1114:
        looks_at_the_one_it_follows(o, r32(TOP));
        if (!shoved_and_free(o)) DONE;
        push(get(O_ASKED));
        GO(at == 0x5CC ? 0x830 : 0x1378);
    case 0xA60: case 0xD40:
        looks_at_the_one_it_follows(o, r32(TOP));
        DONE;
    case 0x838: case 0x1380:
        put(O_YES, get(O_YES) ? r32(get(O_FOLLOWED) + O_FLAGS_OF_FOLLOWED) & 0x20 : 0);
        GO(at == 0x838 ? 0x878 : 0x13C0);
    case 0xCC0:
        put(O_STARTED, r32(TOP));
        stack_moves(-1);
        if (!get(O_STARTED)) goto d08;
        GO(0xCE4);
    }
    DONE;
}

/* The pushed object's sizes, one after another */
void pulse_sizes(uint32_t at, uint32_t base)
{
    IN_A_SCRIPT;
    uint32_t v, a, b;
    switch (at) {
    case 0x528:
        if (get(O_IS) & 0x20) {
            v = get(0x160); a = get(O_SIZE_SET); b = get(0x164);
            set_the_picture_size(o, b);
            put(0x80, v); put(0x78, v); put(0x7C, a); put(O_LAST_SIZE, b);
        }
        GO(0x56C);
    case 0x574: put(O_STARTED, r32(TOP)); GO(0x58C);
    case 0x8E8: case 0x1424: case 0xF88:
        if (get(O_IS) & 0x20) {
            v = get(0x160); a = get(O_SIZE_SET); b = get(0x164);
            put(0x16C, at == 0x8E8 ? 0 : v); put(O_STEP_NOW, at == 0x8E8 ? 0 : a); put(0x174, at == 0x8E8 ? 0 : b);
            if (at == 0xF88) { put(0x80, sar(v, 1)); put(0x78, sar(v, 1)); put(0x7C, sar(a, 1)); }
        }
        push2(get(0x16C), over(get(0x160), PAL(9, 8)));
        GO(at == 0xF88 ? 0xFF8 : at == 0x8E8 ? 0x944 : 0x1480);
    case 0x94C: case 0x1000: case 0x1488:
        v = r32(TOP);
        w32(R[S6], over(get(O_SIZE_SET), at == 0x94C ? PAL(0x13, 0x10) : PAL(9, 8))); w32(R[S6] - 4, get(O_STEP_NOW));
        put(0x80, v); put(0x78, v);
        stack_moves(1);
        GO(at == 0x94C ? 0x988 : at == 0x1000 ? 0x103C : 0x14C4);
    case 0x990: case 0x1044: case 0x14CC:
        v = r32(TOP);
        w32(R[S6], over(get(0x164), at == 0x990 ? PAL(7, 6) : PAL(0xC, 0xA))); w32(R[S6] - 4, get(0x174));
        put(0x7C, v);
        stack_moves(1);
        GO(at == 0x990 ? 0x9C8 : at == 0x1044 ? 0x107C : 0x1504);
    case 0x9D0: case 0x1084:
        v = r32(TOP);
        set_the_picture_size(o, v);
        w32(R[S6] - 4, get(0x78) == get(0x16C) && v == get(0x174));
        put(O_LAST_SIZE, v);
        GO(at == 0x9D0 ? 0xA20 : 0x10D4);
    case 0x150C:
        v = r32(TOP);
        set_the_picture_size(o, v);
        put(O_LAST_SIZE, v);
        stack_moves(-1);
        DONE;
    case 0xC6C:
        if (get(O_IS) & 0x20) {
            set_the_picture_size(o, 0);
            put(0x80, 0); put(0x78, 0); put(0x7C, 0); put(O_LAST_SIZE, 0); put(O_LAST_KEPT, get(O_KEPT_PICTURE));
        }
        GO(0xCB8);
    case 0xCEC: put(O_KEPT_PICTURE, get(O_LAST_KEPT)); GO(0xD00);
    }
    DONE;
}
