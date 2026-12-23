/* Drawing a list of objects (USA 8003F3AC). What each object is to be drawn as was written down when it had its turn
 * (n_queue_for_drawing.c); here, once the whole picture is known, every record of the list goes through three functions
 * whose addresses it carries: one that works out where the object is for the camera, one for what some need besides
 * (hardly ever anything), and the one that draws it. In front of the last, scale_to_fit makes the numbers small enough.
 *
 * All of it is hand-written code of the game's, some thirty small pieces that jump to one another and keep what they
 * share in the scratchpad (from 0x1F800000, v1) and in whatever register is at hand: sp itself is the record, gp the
 * object. Nearly all the objects take one of three ways through them, and those are done here from end to end:
 *
 *   - a model, one frame or two to blend: is any corner of its box on the screen? Then its colours, its lists and the
 *     rest are put where the loop that draws triangles wants them, and that loop is ours already (objects.c);
 *   - a flat picture that faces the camera: four corners and one command.
 *
 * A record with any other function in it goes by the original's three, one after the other. That, and the loop when ours
 * leaves an object to it, make this a function in parts (parts.h). */
#include "parts.h"
#include "n_object.h"

int scale_to_fit(void);

enum { PAD_AT = 0x1F800000, OURS = 0x8003F4C0 };
enum { /* the scratchpad */
    P_STACK = 0, P_LIST = 0xC, P_OUT = 0x14, P_TIME = 0x1C, P_CAMERA = 0x20, P_FROM = 0x34, P_GIVEN = 0x60, P_BACK = 0x64, P_RETURN = 0x68,
    P_FOG = 0xE8, P_BASE = 0xF0, P_BASE_2 = 0xF4, P_HIGH = 0xFC, P_LAST = 0x110, P_BOX = 0x118, P_COLORS = 0x140,
};
enum { /* a record */
    D_NEXT = 0, D_PLACE = 4, D_BESIDES = 8, D_DRAW = 0xC, D_OBJECT = 0x10, D_MATRIX = 0x14, D_TIME = 0x18, D_FOG = 0x1C, D_FAR = 0x20,
    D_SEEN = 0x24, D_LIGHT = 0x28, D_EMIT = 0x2C, D_FRAME = 0x30, D_FRAME_2 = 0x34, D_FACES = 0x38, D_PALETTE = 0x3C, D_TEXTURES = 0x40, D_SERIES = 0x44, D_PACKING = 0x60, D_STRETCH = 0x6C,
    /* a flat picture's */
    D_PICTURE = 0x24, D_WIDE = 0x28,
};
#define pad(o) r32(PAD_AT + (o))
#define to_pad(o, v) w32(PAD_AT + (o), v)

/* Where the object is and how it is turned, for the camera (8003D054 for models, 8003D078 for flat pictures, which are
 * not turned by the camera; and 80042058). Left in the coprocessor. Answers how far ahead it is. */
static int32_t placed(uint32_t rec, uint32_t o, int flat)
{
    int32_t v[3], out[3];
    uint32_t matrix = r32(rec + D_MATRIX), fog = r32(rec + D_FOG), i, j;

    for (i = 0; i < 3; i++) v[i] = i32(o + O_AT + i * 4);
    if (fog & 0x40000000) { /* a model: its frames may have been made around another place */
        uint32_t a = r32(rec + D_FRAME) + 8, b = r32(rec + D_FRAME_2) + 8, stretch = r32(rec + D_STRETCH);
        for (i = 0; i < 3; i++) {
            int32_t off = i == 2 ? i32(a + 4) : i16(a + i * 2);
            if (fog & 0x20000000) {
                off += i == 2 ? i32(b + 4) : i16(b + i * 2);
                off = (i ? off : (int16_t)off) >> 1;
            }
            if (off) v[i] += (int32_t)((uint32_t)off * (uint32_t)((int32_t)(r32(o + O_SIZE + i * 4) * r32(stretch + i * 4)) >> 12)) >> 4;
        }
    }
    to_pad(P_HIGH, v[1]);
    for (i = 0; i < 3; i++) v[i] = (v[i] >> 8) - i32(PAD_AT + P_FROM + i * 4);
    for (i = 0; i < 3; i++) {
        uint32_t at = PAD_AT + P_CAMERA + i * 6;
        out[i] = 0;
        for (j = 0; j < 3; j++) out[i] += (int32_t)((int64_t)v[j] * i16(at + j * 2) >> 12);
        gte_reg[32 + 5 + i] = (uint32_t)out[i];
    }
    {
        int32_t m[9], cam[3], t;
        for (i = 0; i < 9; i++) {
            if (flat) {
                t = i16(matrix + i * 2);
                m[i] = i < 3 ? t : i < 6 ? -(t * 160 >> 8) : -t;
                continue;
            }
            if (i % 3 == 0) for (j = 0; j < 3; j++) cam[j] = i16(PAD_AT + P_CAMERA + i * 2 + j * 2);
            t = (int32_t)(((int64_t)(cam[0] * i16(matrix + i % 3 * 2)) + cam[1] * i16(matrix + 6 + i % 3 * 2) + cam[2] * i16(matrix + 12 + i % 3 * 2)) >> 12);
            m[i] = t < -0x8000 ? -0x8000 : t > 0x7FFF ? 0x7FFF : t;
        }
        for (i = 0; i < 4; i++) gte_reg[32 + i] = (uint32_t)(uint16_t)m[i * 2] | (uint32_t)m[i * 2 + 1] << 16;
        gte_reg[36] = (uint32_t)m[8];
    }
    return out[2];
}

static void far_colour(uint32_t c)
{
    gte_write(32 + 21, c >> 16 & 0xFF0); gte_write(32 + 22, c >> 8 & 0xFF0); gte_write(32 + 23, c & 0xFF0);
}

/* A flat picture (8003D524). */
static void picture(uint32_t rec, uint32_t table)
{
    static const uint8_t corners[4] = { 1, 3, 0, 2 }; /* bit 0, up or down; bit 1, left or right */
    uint32_t out = pad(P_OUT), pic = r32(rec + D_PICTURE), half = 200u << (r32(rec + D_WIDE) & 31), i, sum = 0, slot, colour = r32(pic), fog = r32(rec + D_FOG) & 0xFFFF;

    for (i = 0; i < 4; i++) {
        uint32_t x = corners[i] & 2 ? half : 0 - half, y = corners[i] & 1 ? half : 0 - half, at, z;
        gte_point((x & 0xFFFF) | y << 16, 0, &at, &z);
        w32(out + 8 + i * 8, at);
        sum += z;
    }
    w32(out + 0xC, r32(pic + 4)); w32(out + 0x14, r32(pic + 8)); w32(out + 0x1C, r32(pic + 0xC)); w32(out + 0x24, r32(pic + 0xC) >> 16);
    slot = pad(P_BASE) - (gte_read(62) * sum >> 17);
    slot = (int32_t)slot < 0 ? 0 : slot > 0x7FF ? 0x7FF : slot;
    slot = table + 0x20 + slot * 4;
    w32(out, r32(slot) | 0x09000000);
    w32(slot, out & 0xFFFFFF);
    if (fog) {
        gte_write(6, colour); gte_write(8, fog);
        far_colour(r32(rec + D_FAR));
        gte_command(0x4A780010);
        colour = gte_read(22);
    }
    w32(out + 4, colour);
    to_pad(P_OUT, out + 0x28);
}

/* Is any corner of the box, 0x1FE0 a side, on the screen and not too near (8003DEF4)? */
static int seen(void)
{
    static const uint8_t corners[8] = { 0, 1, 3, 2, 6, 4, 5, 7 }; /* bits: x, y, z; in the order that finds one soonest */
    uint32_t xy = pad(P_BOX), z = pad(P_BOX + 4), i;
    for (i = 0; i < 8; i++) {
        uint32_t c = corners[i], at, far;
        gte_point((c & 1 ? (xy + 0x1FE0) & 0xFFFEFFFF : xy) + (c & 2 ? 0x1FE00000 : 0), c & 4 ? z + 0x1FE0 : z, &at, &far);
        if (at >> 16 < 0xD8 && (at & 0xFFFF) < 0x200 && far >= 0xC8) return 1;
    }
    return 0;
}

/* The colours of the model where the original's loop wants them, and ours when it writes commands. An object handed over does not need the copy. */
static void colours_copied(uint32_t from, uint32_t n) { uint32_t i; for (i = 0; i < n; i++) to_pad(P_COLORS + i * 4, r32(from + i * 4)); }

uint32_t drawn_list(uint32_t pc)
{
    uint32_t rec, o, i, a, b, place, draw, light, look, two;

    switch (pc) {
    case 0:
        R[SP] -= 0x44;
        a = R[SP];
        for (i = 0; i < 8; i++) w32(a + 0x10 + i * 4, R[S0 + i]);
        w32(a + 0x30, R[24]); w32(a + 0x34, R[25]); w32(a + 0x38, R[GP]); w32(a + 0x3C, R[FP]); w32(a + 0x40, R[RA]);
        R[V1] = PAD_AT;
        to_pad(P_STACK, a);
        to_pad(P_LIST, R[A0]);
        R[FP] = R[A1];
        b = R[A2];
        to_pad(P_GIVEN, b);
        to_pad(P_OUT, r32(R[FP] + 8));
        to_pad(4, r32(b + 0x358)); to_pad(8, r32(b + 0x358)); to_pad(0x10, r32(b + 0x35C));
        b = r32(b + 0xC);
        for (i = 0; i < 32; i += 4) to_pad(P_CAMERA + i, r32(b + i));

        while ((rec = pad(P_LIST))) {
            place = r32(rec + D_PLACE); draw = r32(rec + D_DRAW);
            R[SP] = rec;
            R[S6] = place; R[S7] = draw;
            R[GP] = o = r32(rec + D_OBJECT);
            to_pad(P_TIME, r32(rec + D_TIME));
            to_pad(P_LIST, r32(rec + D_NEXT));
            light = r32(rec + D_LIGHT); look = r32(rec + D_SEEN);
            two = draw == 0x8003F2FCu;
            if (r32(rec + D_BESIDES) != 0x8003F518u || (place != 0x8003D054u && place != 0x8003D078u)
                || (draw != 0x8003D524u && ((draw != 0x8003FC50u && !two) || (light != 0x8003E078u && light != 0x8003FC40u) || (look != 0x8003DEF4u && look != 0x8003E034u)))) {
                b = r32(rec + D_MATRIX);
                for (i = 0; i < 5; i++) { R[i < 3 ? T0 + i : 8 + i] = r32(b + i * 4); gte_write(32 + (int)i, r32(b + i * 4)); }
#ifndef R64_SMALL
                native_also = 1u << T0 | 1u << T1 | 1u << T2 | 1u << 11 | 1u << 12;
#endif
                SPARE(COMPILED | 0x3F0000u); /* s0 to s5: what drew the last one left things there */
                CALL_AT(R[S6], 0, 8003F4A0);
                scale_to_fit();
                R[A2] = pad(P_GIVEN);
                R[24] = r32(R[SP] + D_BESIDES);
                CALL_AT(R[24], 0, 8003F4B8);
                CALL_AT(R[S7], 0, 8003F4C0);
                continue;
            }
            to_pad(P_BACK, 0x8003F4A0u); /* (where the originals keep their return addresses) */
            i = (uint32_t)placed(rec, o, place == 0x8003D078u);
            scale_to_fit();
            if (draw == 0x8003D524u) {
                if ((int32_t)i > 0) picture(rec, R[FP]);
                continue;
            }
            to_pad(P_RETURN, OURS);
            if (look == 0x8003DEF4u) to_pad(P_BACK, two ? 0x8003F318u : 0x8003FC6Cu);
            a = r32(rec + D_FRAME); b = r32(rec + D_FRAME_2);
            if (two) {
                mem_w16(PAD_AT + P_BOX, (uint32_t)((i16(a) + i16(b)) >> 1));
                mem_w16(PAD_AT + P_BOX + 2, (uint32_t)((i16(a + 2) + i16(b + 2)) >> 1));
                to_pad(P_BOX + 4, (int32_t)(r32(a + 4) + r32(b + 4)) >> 1);
            } else { to_pad(P_BOX, r32(a)); to_pad(P_BOX + 4, r32(a + 4)); }
            i = r32(rec + D_FOG);
            to_pad(P_FOG, i);
            if (light == 0x8003E078u) { /* (the other only notes the fog: the colours are there already) */
                gte_write(6, 0);
                if (i & 0xFFFF) far_colour(r32(rec + D_FAR));
            }
            w32(o + O_IS, r32(o + O_IS) & 0xFF7FFFFF);
            to_pad(P_BASE, pad(P_BASE_2));
            if (look == 0x8003DEF4u && !seen()) continue; /* some are drawn without asking */

            R[S4] = a + r32(a + 0x18);
            if (two) R[S5] = b + r32(b + 0x18);
            R[S3] = r32(rec + D_EMIT);
            i = r32(rec + D_FACES);
            R[S2] = i + 8;
            R[T0] = r32(i + 4); R[25] = R[T0] + 1;
            R[S6] = r32(rec + D_PALETTE); R[S1] = r32(rec + D_TEXTURES); R[S0] = r32(rec + D_SERIES);
            R[GP] = r32(rec + D_PACKING);
            R[S7] = two ? 0x8003E0FC : 0x8003D0FC;
            R[T1] = two ? 0x00FF00FF : 0x1FE01FE0; R[T2] = 0xFFFEFFFF;
            R[11] = R[12] = 0;
            to_pad(P_LAST, 0);
            if (two) R[SP] = 0;
#ifndef R64_SMALL
            if (native_check) {
                colours_copied(R[S6], r32(R[S2] - 8));
                native_also = 1u << T0 | 1u << T1 | 1u << T2 | 1u << 11 | 1u << 12 | 1u << 25;
                if (!two) SPARE(COMPILED | 1u << S5);
                R[RA] = two ? 0x8003F328u : 0x8003FC7Cu;
                native_stopped = 0;
                return 0x8003CC88u;
            }
#endif
#ifdef N64
            interp_until_tick = kept_countdown;
#endif
            object_colours = r32(R[S2] - 8);
            i = (uint32_t)native_objects(0x8003CC88u);
            object_colours = 0;
#ifdef N64
            kept_countdown = interp_until_tick;
#endif
            if (!i) {
                colours_copied(R[S6], r32(R[S2] - 8));
                i = GAME(8003CC88);
                if (i != OURS) return i;
            }
        }
        a = pad(P_STACK);
        w32(R[FP] + 8, pad(P_OUT));
        for (i = 0; i < 8; i++) R[S0 + i] = r32(a + 0x10 + i * 4);
        R[24] = r32(a + 0x30); R[25] = r32(a + 0x34); R[GP] = r32(a + 0x38); R[FP] = r32(a + 0x3C);
        R[SP] = a + 0x44;
#ifndef R64_SMALL
        native_also = 0;
#endif
        SPARE(COMPILED | NO_V0);
        return R[RA] = r32(a + 0x40);
    default:
        return leave_it(pc);
    }
}
