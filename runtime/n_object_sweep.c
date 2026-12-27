/* An object moved through the level in small steps (USA 8002AA94, 8002AF70), the request for a new state (8002B1CC) and
 * the box the level's pieces are looked up with for an object's feet (8002B394). Names are guesses. */
#include "parts.h"
#include "n_object.h"
#include "n_math.h"

uint32_t object_swept(uint32_t pc);
uint32_t message_queue_add(uint32_t pc);
uint32_t walk_lists_for_object(uint32_t pc);
uint32_t script_event(uint32_t pc);

/* Is a within n of b (either way round)? */
static int within(uint32_t a, uint32_t b, int32_t n)
{
    uint32_t d = a - b;
    return (int32_t)d < 0 ? (int32_t)(b - a) < n : (int32_t)d < n;
}

/* The divisions by a constant, as the original's multiplier and shift do them: of the size of a number, so that a number of
 * either sign comes out as its size over the divisor (the multiplication is of the number made positive). */
static uint32_t size_over(uint32_t a, uint32_t multiplier, int shift)
{
    uint32_t t = (int32_t)a < 0 ? 0u - a : a;
    int32_t hi = (int32_t)(((int64_t)(int32_t)t * (int64_t)(int32_t)multiplier) >> 32);
    return (uint32_t)(hi >> shift) - (uint32_t)((int32_t)t >> 31);
}

/* Where the original keeps the way he went and how fast: the other way round on the European disc. */
#ifdef R64_EUR
#define HEADING R[S2]
#define SPEED R[S1]
#else
#define HEADING R[S1]
#define SPEED R[S2]
#endif

/* a0 the object, a1 where the move asked for (x, y, z), a2 a record of the level's pieces. The object (record +0x60) is moved
 * there through `object_swept`; what it was and what it asked for are remembered at 8006C2C8 (when it asked for the same twice
 * within ten, a flag at gp+0x250 says the first time already got it as near as it would, and the push is dropped). If it
 * is on the ground and moved, its speed is set along the way it went; if it is in the state of being carried (bit 0x400 of what
 * has happened to it) a message or an event for its state number goes out. */
uint32_t object_moved_in_level(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t o, sp, v, gp;
        frame_in(0x58, 0x40, 5);
        sp = R[SP];
        gp = R[GP];
        R[S4] = o = R[A0];
        R[S0] = R[A1];
        R[A1] = R[A2];
        if (o == 0) {
            w32(gp + 0x250u, 0);
            goto done;
        }
        w32(r32(o + 8u) + 0x48u, 0);
        v = r32(r32(0x80061044u) + 8u);
        w32(gp + 0x148u, (v == 10 || v == 0x11) && (r32(o + 0x100u) & 0x02000000u) ? 0x27AC4u : 0xF424u);
        R[S3] = o + 0x60u;
        w32(sp + 0x18u, r32(o + 0x60u));
        w32(sp + 0x1Cu, r32(o + 0x64u));
        w32(sp + 0x20u, r32(o + 0x68u));
        w32(sp + 0x28u, r32(R[S0]));
        w32(sp + 0x2Cu, r32(R[S0] + 4u));
        w32(sp + 0x30u, r32(R[S0] + 8u));
        if (r32(gp + 0x250u) != 0 && within(r32(0x8006C2C8u), r32(R[S0]), 10) && within(r32(0x8006C2CCu), r32(R[S0] + 4u), 10) &&
            within(r32(0x8006C2D0u), r32(R[S0] + 8u), 10)) {
            w32(sp + 0x30u, 0);
            w32(sp + 0x28u, 0);
        }
        R[A0] = o;
        R[A2] = sp + 0x18u;
        R[A3] = sp + 0x28u;
        DEAD(NO_V0);
        CALL_OURS(object_swept, 8002AF70, 4, 8002AC30);
        o = R[S4];
        sp = R[SP];
        gp = R[GP];
        if (r32(gp + 0x250u) == 0 && (r32(R[S0]) != 0 || r32(R[S0] + 8u) != 0) && within(r32(R[S3]), r32(sp + 0x18u), 2) &&
            within(r32(R[S3] + 4u), r32(sp + 0x1Cu), 2) && within(r32(R[S3] + 8u), r32(sp + 0x20u), 2)) {
            w32(0x8006C2C8u, r32(R[S0]));
            w32(0x8006C2CCu, r32(R[S0] + 4u));
            w32(0x8006C2D0u, r32(R[S0] + 8u));
            w32(gp + 0x250u, 1);
        } else
            w32(gp + 0x250u, 0);
        if ((r32(sp + 0x28u) != 0 || r32(sp + 0x30u) != 0) && (r32(o + 0xA8u) & 0x100u)) {
            uint32_t dist;
            R[S0] = (uint32_t)angle_of((int32_t)r32(R[S0]), (int32_t)r32(R[S0] + 8u)) & 0xFFF;
            HEADING = (uint32_t)angle_of((int32_t)(r32(sp + 0x18u) - r32(R[S3])), (int32_t)(r32(sp + 0x20u) - r32(R[S3] + 8u))) & 0xFFF;
            {
                int32_t dx = (int32_t)(r32(R[S3]) - r32(sp + 0x18u)) >> 8, dz = (int32_t)(r32(R[S3] + 8u) - r32(sp + 0x20u)) >> 8;
                dist = root_of((uint32_t)dx * (uint32_t)dx + (uint32_t)dz * (uint32_t)dz) << 8;
            }
            R[S0] = (uint32_t)((int32_t)((R[S0] - HEADING) << 20) >> 20);
            if ((int32_t)R[S0] < 0) R[S0] = 0u - R[S0];
            R[S0] = (int32_t)R[S0] < 0x3F5;
            SPEED = dist * A_SECOND;
            if (!R[S0]) SPEED = 0;
            w32(o + 0x84u, (uint32_t)((int32_t)((uint32_t)(sine_of(HEADING) >> 4) * SPEED) >> 8));
            w32(o + 0x8Cu, (uint32_t)((int32_t)((uint32_t)(cosine_of(HEADING) >> 4) * SPEED) >> 8));
        }
        w32(R[S3], r32(sp + 0x18u));
        w32(R[S3] + 4u, r32(sp + 0x1Cu));
        w32(R[S3] + 8u, r32(sp + 0x20u));
        if (!(r32(o + 0xA8u) & 0x400u)) goto done;
        v = r32(o + 0x11Cu);
        if (v > 0x3FFFFu) {
            if (v > 0x40024u) {
                w32(sp + 0x38u, (v - 0x40024u) << 8);
                R[A0] = 0x100;
            } else {
                w32(sp + 0x38u, 0x100u << ((v + 0xFFFBFFE3u) & 31));
                R[A0] = 0;
            }
            R[A1] = sp + 0x38u;
            DEAD(NO_V0);
            CALL_OURS(message_queue_add, 80027D6C, 2, 8002AEA4);
            goto done;
        }
        w32(sp + 0x3Cu, 0x6400);
        v = r32(o + 0x11Cu);
        if (v == 0x1F00) {
            R[A0] = 0;
            R[A1] = o;
            goto event;
        } else if (v > 0x1F00) {
            if (v == 0x3000 || v == 0x3100) goto walk;
            R[A0] = 0;
            R[A1] = o;
            goto event;
        } else if (v == 0x900) {
            R[A0] = 0;
            R[A1] = o;
            if (r32(o + 0xA8u) & 1) goto done;
            goto event;
        } else {
            R[A0] = 0;
            R[A1] = o;
            goto event;
        }
    walk:
        R[A0] = 0;
        R[A2] = 0;
        w32(sp + 0x10u, 0);
        R[A1] = r32(o + 0x11Cu);
        R[A3] = 0;
        DEAD(NO_V0);
        CALL_OURS(walk_lists_for_object, 8001E34C, 4, 8002AF2C);
        goto done;
    event:
        w32(sp + 0x10u, sp + 0x3Cu);
        R[A2] = r32(R[A1] + 0x11Cu);
        R[A3] = 1;
        DEAD(NO_V0);
        CALL_OURS(script_event, 8001DB38, 4, 8002AF50);
    done:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x58, 0x40, 5);
    }
    default:
        return leave_it(pc);
    }
}

#ifdef R64_EUR /* the same three in other registers */
#define WENT R[S3]
#define STEP R[S5]
#define GONE R[S4]
#else
#define WENT R[S5]
#define STEP R[S4]
#define GONE R[S3]
#endif

/* a0 the object, a1 a record of the level's pieces (+0x1050 counts something to zero), a2 where the object is (three numbers,
 * the result goes back there), a3 how far it asks to go (x, y, z). The way is cut into as many steps as it takes to keep each
 * under about 25,600 (x and z) or 15,000-odd (y), every step at most that much further along the same line (worked out as
 * a share of the whole in 256ths so that the sums of the steps are the whole); each step that is not nothing goes to 8002CEA8
 * (the object, the record, the place, the step, a place for the new one), and the place is what it answers. */
uint32_t object_swept(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t qx, qz, qy, n;
        frame_in(0x70, 0x48, 9);
        WENT = R[A3];
        R[S7] = R[A1];
        R[FP] = R[A0];
        R[S6] = R[A2];
        w32(R[S7] + 0x1050u, 0);
        qx = size_over(r32(WENT), 0x51EB851Fu, 13);
        qz = size_over(r32(WENT + 8u), 0x51EB851Fu, 13);
#ifdef R64_EUR /* in shorter steps: 25 dots of it, and 100 for what goes fast */
        qy = r32(WENT + 4u);
        qy = size_over(qy, 0x51EB851Fu, (int32_t)((int32_t)qy < 0 ? 0u - qy : qy) <= 0x6400 ? 11 : 13);
#else
        qy = size_over(r32(WENT + 4u), 0x1B4E81B5u, 14);
#endif
        n = qx;
        if ((int32_t)n < (int32_t)qy) n = qy;
        if ((int32_t)n < (int32_t)qz) n = qz;
        R[S0] = n + 1u;
        w32(R[SP] + 0x38u, 0);
        w32(R[SP] + 0x3Cu, 0);
        w32(R[SP] + 0x40u, 0);
        R[S1] = 1;
        if ((int32_t)R[S0] <= 0) goto done;
        STEP = R[SP] + 0x18u;
        GONE = R[SP] + 0x38u;
        R[S2] = R[SP] + 0x28u;
        for (;;) {
            uint32_t k, any = 0, share, sp = R[SP];
            share = (uint32_t)((int32_t)(R[S1] << 8) / (int32_t)R[S0]);
            for (k = 0; k < 3; k++) {
                uint32_t cum = (uint32_t)((int32_t)(r32(WENT + k * 4u) * share) >> 8), step = cum - r32(sp + 0x38u + k * 4u);
                any |= step;
                w32(sp + 0x18u + k * 4u, step);
                w32(sp + 0x38u + k * 4u, cum);
            }
            if (any != 0) {
                w32(sp + 0x10u, R[S2]);
                R[A0] = R[FP];
                R[A1] = R[S7];
                R[A2] = R[S6];
                R[A3] = sp + 0x18u;
                DEAD(NO_V0);
                CALL(8002CEA8, 4, 8002B164);
                for (k = 0; k < 3; k++) w32(R[S6] + k * 4u, r32(R[S2] + k * 4u));
            }
            R[S1] += 1u;
            if ((int32_t)R[S0] < (int32_t)R[S1]) break;
        }
    done:
        SPARE(COMPILED | NO_V0);
        return frame_out(0x70, 0x48, 9);
    }
    default:
        return leave_it(pc);
    }
}

/* A new state asked for an object (a0 the object, a1 the request). The number in bits 4 to 9 of the request says which of 38
 * ways: most set the state to enter (record +0x11C) and bit 0x400 of what has happened to it ("a new state is waiting");
 * four numbers (7 to 10) set state 0x1200 and bit 0x2000 instead; 11 sets state 0x900 and the bit and is done with 1;
 * 14 sets state 0x3500 and the bit, with 0x02000000 too unless the top four bits of its own state are 14; 15 sets only
 * bit 0x04000000; numbers over 28 are state 0x40000 plus the number; a few do nothing. Then the mode (bits 1 to 3 plus one,
 * or 0 for no request): 4 is as 11, 6 sets state 0x4000 and the bit and answers 0, 3 and 5 answer 1, the rest 0. */
int state_asked_for(void)
{
    uint32_t o = R[A0], req = R[A1], mode = req ? ((req & 0xE) >> 1) + 1 : 0, which = ((req & 0x3F0) >> 4) - 1, state = 0, bits = 0;
    static const uint16_t states[28] = { 0x700, 0xC00, 0x2100, 0x1F00, 0x1E00, 0xD00, 0, 0, 0, 0, 0x900, 0x2300, 0x3300, 0, 0, 0, 0, 0x2100, 0, 0, 0, 0, 0, 0, 0, 0, 0x3000, 0x3100 };
    SPARE(COMPILED);
    if (which < 0x26) {
        if (which >= 28) { state = 0x40000u + ((req & 0x3F0) >> 4); bits = 0x400; }
        else if (which >= 6 && which <= 9) { state = 0x1200; bits = 0x2000; }
        else if (which == 13) { state = 0x3500; bits = (r32(o + 0x100u) >> 28) == 0xE ? 0x400u : 0x02000400u; }
        else if (which == 14) bits = 0x04000000u;
        else if (which == 10) { state = 0x900; bits = 0x400; mode = 4; } /* done: answers 1 */
        else if (states[which]) { state = states[which]; bits = 0x400; }
        if (state) w32(o + 0x11Cu, state);
        if (bits) w32(o + 0xA8u, r32(o + 0xA8u) | bits);
        if (which == 10) { R[V0] = 1; return 1; }
    }
    if (mode == 4) { w32(o + 0x11Cu, 0x900); w32(o + 0xA8u, r32(o + 0xA8u) | 0x400u); R[V0] = 1; return 1; }
    if (mode == 6) { w32(o + 0x11Cu, 0x4000); w32(o + 0xA8u, r32(o + 0xA8u) | 0x400u); R[V0] = 0; return 1; }
    R[V0] = mode == 5 || mode == 3;
    return 1;
}

/* A box for the pieces of the level near an object's feet (a0 the object, a1 where its head is asked to go, a2 where it is,
 * a3 the record that is given the box: its +0x1020 is the six numbers of the box, for 8003BD18 to look up with; the fifth
 * and sixth arguments are an answer's place and a number the lookup is given). The first argument on the stack is how
 * many pictures the box is made for: the box reaches its square of 38,400 units (0x9600 over it, in each direction) from the
 * object, a little wider than 0xC80 where the number is larger. For 0 pictures the original divides by 0 and
 * stops the machine, and so does ours; the only one who asks (n_floor_probe.c) always says 8. */
uint32_t object_box_looked_up(uint32_t pc)
{
    switch (pc) {
    case 0: {
        uint32_t o, p, at, buf, lo, hi, n, sp, top, box;
        n = r32(R[SP] + 0x10u);
        if (n == 0) fatal("a box for 0 pictures (8002B394)");
        frame_in(0x28, 0x20, 0);
        sp = R[SP];
        o = R[A0]; p = R[A1]; at = R[A2]; buf = R[A3];
        top = r32(at + 4u) + r32(R[GP] + 0x148u);
        if ((int32_t)(r32(p + 4u) - r32(at + 4u)) > 0) top += r32(p + 4u) - r32(at + 4u);
        n = r32(sp + 0x38u);
        lo = (uint32_t)(-38400 / (int32_t)n);
        hi = (uint32_t)(38400 / (int32_t)n);
        box = buf + 0x1020u;
        w32(box, r32(at) + lo + 0xC80u);
        w32(box + 4u, r32(at + 4u) - 0x4B00u);
        w32(box + 8u, r32(at + 8u) + lo + 0xC80u);
        w32(box + 0xCu, r32(at) + hi - 0xC80u);
        w32(box + 0x10u, r32(at + 4u) + r32(r32(o + 8u) + 0x40u));
        w32(box + 0x14u, r32(at + 8u) + hi - 0xC80u);
        w32(sp + 0x18u, 0xC4653601u);
        w32(sp + 0x10u, top);
        w32(sp + 0x14u, r32(sp + 0x3Cu));
        w32(sp + 0x1Cu, 0x8002B1CCu);
        R[A0] = o;
        R[A1] = buf;
        R[A2] = buf + 0x1008u;
        R[A3] = box;
        DEAD(NO_V0);
        CALL(8003BD18, 4, 8002B4D8);
        SPARE(COMPILED);
        (void)lo; (void)hi;
        return frame_out(0x28, 0x20, 0);
    }
    default:
        return leave_it(pc);
    }
}
