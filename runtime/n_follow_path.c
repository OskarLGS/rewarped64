/* Following a path (USA 80020670). An object can be tied to a path of its level: a list of points (property 0x4B, three
 * 16-bit numbers each, shifted and counted from the path's own corner), and how far along it is, in 256ths of the way
 * from a point to the next. Asked for one place along the path, this answers the point there, and, by what the object
 * asks for (O_DOES), keeps it on the path or turned along it:
 *
 *   0x8000  the object moves by itself and the path goes with it: the place given is only where to start looking.
 *           What is written down is which place of the path is beside the object, how far aside it is (below 0 on the
 *           left), and whether it went off: farther than it may, or past an end.
 *   0x0004  heading along the path (0x0002: and backwards, if it is going back); 0x0800: also up and down.
 *
 * Bit 4 of O_IS says that it is going back or at the end, and bit 0x10 that this has just changed. Compiled C that
 * asks for the properties as the game does, through functions written by hand already. */
#include "parts.h"
#include "n_object.h"
#include "n_math.h"

int read_property(void), property_value(void), property_length(void);

enum { POINTS = 0x4B, SHIFT = 0x30E, OFF = 0x200, BACK = 4, CHANGED = 0x10 };

/* One question about property `id` of the path; they take what does not fit in four registers from the stack. */
static uint32_t ask(int (*question)(void), uint32_t path, uint32_t id, uint32_t fourth, uint32_t kind, uint32_t otherwise)
{
    uint32_t sp = R[SP], i;
    R[SP] = sp -= 0xB8;
    for (i = 0; i < 5; i++) w32(sp + 0x10 + i * 4, 0);
    w32(sp + 0x14, kind); w32(sp + 0x18, otherwise);
    R[A0] = path; R[A1] = id; R[A2] = 0; R[A3] = fourth;
    question();
    R[SP] = sp + 0xB8;
    return R[V0];
}

static int32_t size_of(int32_t v) { return v < 0 ? -v : v; }
/* the longer of two sides plus half the other: near enough the way across */
static int32_t across(int32_t a, int32_t b) { a = size_of(a); b = size_of(b); return a < b ? b + a / 2 : a + b / 2; }
static int32_t times(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }

/* Answers how many points the path has, or -14 without a path. */
int32_t follow_path(uint32_t o, int32_t along, uint32_t out)
{
    uint32_t path = o ? r32(o + O_PATH) : 0, corner = R[S8], shift = R[S6], points, count, does, is, next, i;
    int32_t from[3], to[3], step[3], seg, part, went, last;

    if (!path) return -14;
    if (r32(r32(path + 4) + 8) == 7) { /* always, as far as seen; the original goes on with whatever was there */
        corner = r32(r32(path + 4) + 0x14);
        shift = ask(property_value, path, SHIFT, 0, 2, 2);
    }
    count = ask(property_length, path, POINTS, 2, 0, 0);
    points = ask(read_property, path, POINTS, 0, 2, 0);
    last = (int32_t)count - 1;
    does = r32(o + O_DOES);
    for (;;) {
        uint32_t p;
        seg = size_of(along) >> 8;
        part = along & 0xFF;
        if (seg == last && seg) { part += 0x100; seg--; } /* at the last point: the end of the stretch before */
        p = points + (uint32_t)((int32_t)((uint32_t)seg << 8) >> 8) * 6;
        for (i = 0; i < 3; i++, p += 2) {
            uint32_t base = r32(corner + i * 4);
            from[i] = (int32_t)((((uint32_t)i16(p) << (shift & 31)) + base) << 8);
            w32(out + i * 4, from[i]);
            if (last) { to[i] = (int32_t)((((uint32_t)i16(p + 6) << (shift & 31)) + base) << 8); step[i] = to[i] - from[i]; }
        }
        if (!last) return 1;
        if (does & 0x8000) {
            int32_t x = i32(o + O_AT), z = i32(o + O_AT + 8), dx = x - from[0], dz = z - from[2], reach = i32(o + O_REACH), length, aside = 0;
            int more = along >> 8 < last;

            if (more && (reach * 2 < size_of(dx) || reach * 2 < size_of(dz))) { along = (seg + 1) << 8; continue; }
            length = (int32_t)root_of((uint32_t)(times(step[0] >> 8, step[0] >> 8) + times(step[2] >> 8, step[2] >> 8)));
            if (length) {
                int32_t beside = (times(dx >> 4, step[0] >> 4) + times(dz >> 4, step[2] >> 4)) / length;
                part = beside / length;
                if (part >= 0x100 && more) { along = (seg + 1) << 8; continue; }
                beside >>= 4;
                aside = across(times(beside, step[0] >> 4) / length + from[0] - x, times(beside, step[2] >> 4) / length + from[2] - z);
                if (reach < aside || (part < 0 ? !seg : part >= 0x100)) w32(o + O_IS, r32(o + O_IS) | OFF);
                if (times(step[2], x >> 8) - times(step[0], z >> 8) - times(to[2], from[0] >> 8) + times(to[0], from[2] >> 8) < 0) aside = -aside;
            } else w32(o + O_IS, r32(o + O_IS) | OFF);
            w32(o + O_ASIDE, aside);
            w32(o + O_WAIT, (along & ~0xFF) + (part < 0 ? 0 : part < 0xFF ? part : 0xFF));
        }
        break;
    }

    is = r32(o + O_IS);
    next = i32(o + O_ALONG) < 0 || along >> 8 >= last ? is | BACK : is & ~(uint32_t)BACK;
    next = ((next ^ is) & BACK) && !(next & CHANGED) ? next | CHANGED : next & ~(uint32_t)CHANGED;
    w32(o + O_IS, next);
    went = across(step[0], step[2]);
    if (does & 4) {
        int32_t way = (does & 2) && (next & BACK) ? -1 : 1;
        w32(o + O_HEADING, angle_of(way * step[0], way * step[2]));
        if (does & 0x800) {
            w32(o + O_TURN + 8, angle_of(step[0], step[2]));
            w32(o + O_PITCH, -angle_of(step[1], went));
        }
    } else if (does & 0x800) {
        w32(o + O_PITCH, angle_of(step[1], went));
        w32(o + O_TURN + 8, angle_of(-step[0], -step[2]));
    }
    for (i = 0; i < 3; i++) w32(out + i * 4, from[i] + (times(step[i], part) >> 8));
    return (int32_t)count;
}

int path_followed(void)
{
    R[V0] = (uint32_t)follow_path(R[A0], (int32_t)R[A1], R[A2]);
    SPARE(NO_V1 | NO_HI_LO);
    return 1;
}
