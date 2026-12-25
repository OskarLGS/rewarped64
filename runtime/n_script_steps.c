/* The functions of the game that objects' scripts call most often. An object's script (n_script.c) is a list of 32-bit
 * instructions, and a third of the kinds of instruction are done by functions like these: they take the object and the
 * instruction, and a third argument with flags of the run, and answer -255 to go on or something else to stop for this
 * picture. All of them find an operand from twelve bits of the instruction, with a function of their own (80035410):
 *
 *   operand_place       where such an operand is
 *   script_show_frame   (80037DAC) show this frame of the animation and wait so many pictures, maybe mirrored
 *   script_move         (80036B88) the instruction for movement: along the path, a speed along the heading, and
 *                       other ways of making a place out of another: one of the screen, one of another object
 *   script_jump_to      (80037EDC) go to another state if a condition holds
 *   script_question     (80035D08) how far or in what direction something is, or a field of a linked object, on the stack
 *                       (the busiest four of its fifteen kinds)
 *   box_touched         (80031868 and 800317C0) is this place inside a box of the level? */
#include "parts.h"
#include "n_object.h"
#include "n_math.h"

int32_t follow_path(uint32_t o, int32_t along, uint32_t out);
void turned_place(int32_t v[3], uint32_t place, uint32_t angles, uint32_t scales); /* n_matrix.c */
int point_by_object_matrix(void), place_for_camera(void); /* n_script_entries.c, n_sound_voices.c */

enum { GO_ON = -0xFF, POP = 0xE1F, PLACES = 0x1F800040, HERO_AT = 0x8005C1A4 };

/* 80035410: a word of one of the object's two tables of constants; one of the frame of its script; a field of one it is
 * linked to; nothing, or one; or a number written in the operand, put in one of two places of the scratchpad by turns. */
static uint32_t operand_at(uint32_t o, uint32_t x)
{
    uint32_t v;
    if (!(x & 0x800)) return r32(r32(o + (x & 0x400 ? 0x14 : 0x10)) + 0x18) + (x & 0x3FF) * 4;
    if (x & 0x400) {
        v = r32(o + 0x40 + (x >> 4 & 0x1C));
        return v ? v + 0x40 + (x & 0x3F) * 4 : 0;
    }
    if ((x & 0x300) == 0x300) return x & 0x80 ? x == 0xBE0 ? 0 : x == 0xBF0 ? 1 : 0xBF0 : r32(o + 0xC4) + (uint32_t)((int32_t)(x << 25) >> 23);
    v = !r32(R[GP] + 0x1A8);
    w32(R[GP] + 0x1A8, v);
    w32(PLACES + v * 4, (uint32_t)(x & 0x200 ? (int32_t)(x << 24) >> 20 : (int32_t)(x << 23) >> 15));
    return PLACES + v * 4;
}

/* The same with the object's own fields and the top of its stack, taken off, in front: what each of the functions does first. */
static uint32_t operand(uint32_t o, uint32_t x)
{
    uint32_t top;
    x &= 0xFFF;
    if ((x & 0xE00) != 0xE00) return operand_at(o, x);
    if (x != POP) return o + 0x40 + (x & 0x1FF) * 4;
    top = r32(o + O_TOP) - 4;
    w32(o + O_TOP, top);
    return top;
}

/* The word there. Where there is nothing the address is 0 or 1, and the original reads the first bytes of the memory. */
static uint32_t word_at(uint32_t at) { return r32(PLAIN(at) ? at : 0x80000000u | (at & 0x1FFFFC)); }

int operand_place(void) { R[V0] = operand_at(R[A0], R[A1]); SPARE(COMPILED); return 1; }

static uint32_t apart(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0 ? b - a : a - b; }
static uint32_t quarter(uint32_t v) { return (uint32_t)((int32_t)(v + ((int32_t)v < 0 ? 3 : 0)) >> 2); }

int script_question(void)
{
    uint32_t o = R[A0], w = R[A1], kind = w >> 20 & 15, how = w >> 15 & 7, at, top, from, to, v;

    if (kind == 1 || kind == 6) { if (how & 1) return 0; } /* the other lengths */
    else if (kind != 2 && kind != 3) return 0;
    at = operand(o, w);
    from = r32(o + 0x40 + (w >> 10 & 0x1C)); /* the linked object */
    if (kind == 3) { /* a field of it, by number */
        v = word_at(from + (word_at(at) >> 8) * 4 + 0x40);
    } else {
        to = w >> 15 & (kind == 2 ? 1 : 8) ? HERO_AT : from + O_AT;
        if (kind == 2) { /* the direction of a place from that object, across or, for what is seen from the side, up */
            uint32_t up = mem_r8(o + O_KIND) - 6 < 2;
            if (up) to = from + O_AT; /* never the hero */
            up = up ? 4 : 8;
            v = (uint32_t)angle_of((int32_t)(word_at(at) - word_at(to)), (int32_t)(word_at(at + up) - word_at(to + up))) & 0xFFF;
        } else { /* a cheap length: the longest side and a quarter of the others */
            uint32_t x, y, z;
            if (kind != 6) at = o + O_AT;
            x = apart(word_at(at), word_at(to)); z = apart(word_at(at + 8), word_at(to + 8));
            if (how & 2) v = (int32_t)x < (int32_t)z ? z + quarter(x) : x + quarter(z);
            else {
                y = apart(word_at(at + 4), word_at(to + 4));
                if (!((int32_t)x < (int32_t)y) && !((int32_t)x < (int32_t)z)) v = x + quarter(y + z);
                else if (!((int32_t)y < (int32_t)x) && !((int32_t)y < (int32_t)z)) v = y + quarter(x + z);
                else v = z + quarter(y + x);
            }
        }
    }
    top = r32(o + O_TOP);
    w32(top, v);
    w32(o + O_TOP, top + 4);
    SPARE(COMPILED | NO_V0);
    return 1;
}

int script_show_frame(void)
{
    uint32_t o = R[A0], w = R[A1], at = operand(o, w), top = r32(o + O_TOP), how = w >> 22 & 3;
    int32_t wide = i32(o + O_SIZE);

    w32(o + 0xEC, word_at(at));
    w32(top, (w >> 16 & 0x3F) << 24 | r32(G_TIME)); /* for the object's turn (n_object_turn.c): how long, and since when */
    w32(o + O_TOP, top + 4);
    if (how == 2 || (how == 0 && wide < 0) || (how == 1 && wide > 0)) w32(o + O_SIZE, -wide);
    R[V0] = R[A2] & 4 ? (uint32_t)GO_ON : 0;
    SPARE(COMPILED);
    return 1;
}

/* The corner number n of a model as this frame of it has it, before any turning: they are kept in bytes, by 32, from the corner
 * of the frame's box, after its table of pieces. */
static void corner_of_frame(int32_t v[3], uint32_t frame, uint32_t n)
{
    uint32_t at = frame + 0x1C + r32(frame + 0x14) * 40 + n * 3;
    v[0] = (int32_t)((uint32_t)i16(frame) + mem_r8(at) * 32) << 8;
    v[1] = (int32_t)((uint32_t)i16(frame + 2) + mem_r8(at + 2) * 32) << 8;
    v[2] = (int32_t)(r32(frame + 4) + mem_r8(at + 1) * 32) << 8;
}

/* A corner of the model of another object, l, as a place of the world: halfway between the two frames it shows. With its own turn
 * and scales (the object's matrix), or, `plain`, only the model's scales. */
static void corner_of_model(uint32_t l, uint32_t n, uint32_t to, int plain)
{
    enum { ROOM = 0x90 }; /* two vectors under the stack, where the original has them */
    uint32_t record = r32(l + O_RECORD), one = r32(record + 0x20), two = r32(record + 0x24), scales = r32(r32(record + 0x28) + 0x10), v = R[SP] - ROOM + 0x28, i;
    int32_t a[3], b[3];

    corner_of_frame(a, one, n);
    if (one != two) { corner_of_frame(b, two, n); for (i = 0; i < 3; i++) a[i] = (int32_t)((uint32_t)a[i] + (uint32_t)b[i]) >> 1; }
    if (plain) {
        uint32_t none = R[SP] - ROOM + 0x48;
        for (i = 0; i < 12; i += 4) w32(none + i, 0);
        turned_place(a, l + O_AT, none, scales);
        for (i = 0; i < 3; i++) w32(to + i * 4, (uint32_t)a[i]);
        return;
    }
    for (i = 0; i < 3; i++) w32(v + i * 4, (uint32_t)a[i]);
    R[A0] = l; R[A1] = 0; R[A2] = v; R[A3] = to;
    point_by_object_matrix();
    for (i = 0; i < 3; i++) { /* and the frame's own shift, scaled twice */
        int32_t scale = (int32_t)(r32(scales + i * 4) * r32(l + O_SIZE + i * 4)) >> 12;
        uint32_t shift = i < 2 ? (uint32_t)i16(one + 8 + i * 2) : r32(one + 12);
        if (one != two) shift += i < 2 ? (uint32_t)i16(two + 8 + i * 2) : r32(two + 12);
        w32(to + i * 4, r32(to + i * 4) + (uint32_t)((int32_t)(shift * (uint32_t)scale) >> (one != two ? 5 : 4)));
    }
}

/* A place at some distance straight ahead of another object, l, by the way it is turned, up or down too. */
static void ahead_of(uint32_t l, int32_t distance, uint32_t to)
{
    int32_t level = (int32_t)((uint32_t)(distance >> 2) * (uint32_t)cosine_of(0 - r32(l + O_TURN))) >> 12;
    w32(to + 4, (uint32_t)((int32_t)((uint32_t)(distance >> 2) * (uint32_t)sine_of(0 - r32(l + O_TURN))) >> 10) + r32(l + O_AT + 4));
    w32(to, (uint32_t)((int32_t)((uint32_t)level * (uint32_t)sine_of(r32(l + O_TURN + 4))) >> 10) + r32(l + O_AT));
    w32(to + 8, (uint32_t)((int32_t)((uint32_t)level * (uint32_t)cosine_of(r32(l + O_TURN + 4))) >> 10) + r32(l + O_AT + 8));
}

static uint32_t popped(uint32_t o) { uint32_t top = r32(o + O_TOP) - 4; w32(o + O_TOP, top); return r32(top); }

uint32_t script_move(uint32_t pc)
{
    uint32_t o, w, what, to, other, at, i;
    switch (pc) {
    case 0:
        o = R[A0]; w = R[A1]; what = w >> 18 & 7;
        to = o + O_AT + (w >> 12 & 7) * 12; other = o + O_AT + (w >> 15 & 7) * 12; /* two of the object's places */
        at = operand(o, w);
        if (what == 0) { /* a place of the path, and what the ground is there */
            uint32_t out = R[SP] - 0x90 + 0x18; /* where the original has it: as it was, when there is nothing to write */
            if (at && r32(o + O_PATH)) {
                for (i = 0; i < 12; i += 4) w32(out + i, r32(to + i));
                follow_path(o, (int32_t)word_at(at), out);
                for (i = 0; i < 12; i += 4) w32(to + i, r32(out + i));
                w32(o + O_FLOOR, r32(to + 4));
            }
        } else if (what == 2) { /* a pace along the heading, over the ground or, for what is seen from the side, up and down */
            int32_t pace = (int32_t)word_at(at);
            uint32_t heading = r32(o + O_HEADING), kind = mem_r8(o + O_KIND);
            w32(to, (int32_t)((uint32_t)(sine_of(heading) >> 4) * (uint32_t)pace) >> 8);
            w32(to + (kind == 6 || kind == 7 ? 4 : 8), (int32_t)((uint32_t)(cosine_of(heading) >> 4) * (uint32_t)pace) >> 8);
            w32(o + O_PACE, pace);
        } else if (what == 1) { /* where a place is on the screen, and how long there what measures this much in the world */
            frame_in(0x90, 0x68, 8);
            R[S0] = at; R[S1] = other; R[S2] = to; R[S6] = w;
            R[A0] = to; R[A1] = other;
            CALL(800203A4, 2, 800371AC);
            at = PLAIN(R[S0]) ? R[S0] : 0x80000000u | (R[S0] & 0x1FFFFC);
            if (r32(at)) {
                int32_t far = i32(R[S1] + 8) >> 8, v[3];
                if (far) {
                    for (i = 0; i < 3; i++) { v[i] = (int32_t)(r32(at + i * 4) * 280); v[i] = far == -1 ? (int32_t)(0 - (uint32_t)v[i]) : v[i] / far; }
                    for (i = 0; i < 3; i++) w32(at + i * 4, (uint32_t)v[i]);
                }
            }
            SPARE(COMPILED | NO_V0);
            return frame_out(0x90, 0x68, 8);
        } else if (what == 4 || what == 5) { /* a vector, its last number the operand, the others on the stack: from another object, only the last; or from the first place */
            int32_t v[3];
            v[2] = (int32_t)word_at(at); v[1] = (int32_t)popped(o); v[0] = (int32_t)popped(o);
            if (what == 4) ahead_of(r32(o + 0x40 + (w >> 19 & 0x1C)), v[2], other);
            else {
                turned_place(v, to, o + O_TURNING, 0);
                for (i = 0; i < 3; i++) w32(other + i * 4, (uint32_t)v[i]);
            }
        } else if (what == 7) { /* the place as the camera sees it */
            R[A0] = to; R[A1] = other; R[A2] = 0;
            place_for_camera();
        } else {
            uint32_t l = r32(o + 0x40 + (w >> 19 & 0x1C)), shown = r32(l + O_ANIM);
            if (shown && mem_r8(shown) == 1) corner_of_model(l, word_at(at) >> 8, to, what == 3);
        }
        SPARE(COMPILED | NO_V0);
        return R[RA];
    default:
        return leave_it(pc);
    }
}

/* It goes by telling another object, one it is linked to (usually itself), of an event (8001DB38): the operand says where the
 * event's number is, and up to seven things go with it, from the top of the stack. */
uint32_t script_jump_to(uint32_t pc)
{
    uint32_t o, w, which, what, count, i;

    switch (pc) {
    case 0:
        o = R[A0]; w = R[A1];
        frame_in(0x70, 0x58, 4);
        R[S0] = o; R[S1] = w; R[S3] = R[A2];
        R[S2] = r32(o + 0x40 + (w >> 19 & 0x1C));
        what = operand(o, w);
        w32(o + O_IS, r32(o + O_IS) & 0xFFFDFFFF);
        which = w >> 12 & 0x3F;
        if (which == 0x1F) { which = r32(o + O_TOP) - 4; w32(o + O_TOP, which); }
        else which = o + 0x40 + which * 4;
        if (r32(which) && R[S2] && what) {
            count = w >> 18 & 7;
            for (i = 0; i < count; i++) w32(R[SP] + 0x18 + i * 4, r32(r32(o + O_TOP) + (i - count) * 4));
            w32(R[SP] + 0x10, R[SP] + 0x18);
            R[A0] = o; R[A1] = R[S2]; R[A2] = word_at(what); R[A3] = count;
            DEAD(NO_V0);
            CALL(8001DB38, 5, 8003801C);
        } else w32(o + O_WAIT, 0);
        o = R[S0];
        R[V0] = 0;
        if (!(r32(o + O_IS) & 0x20000)) w32(o + O_TOP, r32(o + O_TOP) - (R[S1] >> 16 & 0x1C)); /* what was for it on the stack goes */
        else if (R[S3] & 2) R[V0] = (uint32_t)GO_ON;
        else w32(o + O_TOP, r32(o + O_TOP) - 4);
        SPARE(COMPILED);
        return frame_out(0x70, 0x58, 4);
    default:
        return leave_it(pc);
    }
}

/* A box of a level: a corner and three sides, in 256ths of what places are counted in. */
static uint32_t inside(uint32_t box, uint32_t place)
{
    uint32_t i;
    for (i = 0; i < 12; i += 4) {
        int32_t from = i32(box + i), at = i32(place + i);
        if (at < (int32_t)((uint32_t)from << 8) || at >= (int32_t)((uint32_t)(from + i32(box + 12 + i)) << 8)) return 0;
    }
    return 1;
}
int box_touched(void) { R[V0] = inside(r32(R[A0] + 0x14), R[A1]); SPARE(NO_V1); return 1; }
int inside_box(void) { R[V0] = inside(R[A0], R[A1]); SPARE(NO_V1); return 1; }
