/* Small functions of the game's own that nothing calls, as far as anybody has seen (USA 80011FD0 to 80038B2C; docs/11,
 * "Batch 27"). They are written so that the N64 has nothing translated, and have only been compared in made-up
 * situations. Most are the other half of something that is used: a name from its number, a place in a list by its
 * number. Names are guesses from what each does. */
#include "parts.h"
#include "n_object.h"
#include "n_math.h"

enum {
    LETTERS = 0x8005BC58,      /* the 64 letters that names are made of, by their number */
    NAME = 0x80060B70,         /* where a name is written */
    FRAME = 0x80061A84,        /* the frame being made: at +8 where its next command goes; +0x2090 and +0x2098 for the memory below */
    HALF_BACK = 0x80065D54,    /* how far back the scene is put, twice */
};

/* Division as the processor does it, without its complaint about 0, which no use of these can give. */
static uint32_t divided(uint32_t n, uint32_t d) { return d ? (uint32_t)((int64_t)(int32_t)n / (int32_t)d) : 0; }

/* The name of an entry from its number: five letters of six bits each, the last one lowest, over a bit that is always 1.
 * Another number is written with the library's print, as a number (USA 80011FD0). */
uint32_t entry_name_from_id(uint32_t pc)
{
    uint32_t id, i;
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        id = R[A0];
        if (id & 1) {
            mem_w8(NAME + 5, 0);
            for (i = 5, id >>= 1; i--; id >>= 6) mem_w8(NAME + i, mem_r8(LETTERS + (id & 0x3F)));
        } else {
            R[A2] = id;
            R[A0] = NAME; R[A1] = 0x80060894u;
            DEAD(NO_V0);
            CALL(80048120, 3, 80012040);
        }
        R[V0] = NAME;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* The number of a letter, the last one if there are two alike; '-' is 99, and what is not a letter -14 (USA 8001223C). */
int charset_place(void)
{
    uint32_t c = R[A0] & 0xFF, i = 64;
    while (i--) if (mem_r8(LETTERS + i) == c) { R[V0] = i; goto out; }
    R[V0] = c == '-' ? 99 : 0xFFFFFFF2u;
out:
    SPARE(COMPILED);
    return 1;
}

/* How long a page is, by its kind: for some, the word after the list of what it has, where the last thing ends, as an
 * address or as a distance; one kind is always 64 KB; -14 for the others (USA 8001235C). */
int page_bytes(void)
{
    uint32_t page = R[A0], kind = mem_r16(page + 2), end;
    if (kind == 1) R[V0] = 0x10000;
    else if (kind == 0x100 || (kind < 6 && kind != 2)) {
        end = r32(page + r32(page + (kind == 0x100 ? 12 : 8)) * 4 + 0x10);
        R[V0] = (int32_t)end < 0 ? end - page : end;
    } else R[V0] = 0xFFFFFFF2u;
    SPARE(COMPILED);
    return 1;
}

/* The page that a handle stands for, if it is in memory; else 0 (USA 80014268). */
uint32_t page_of_handle(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        CALL(8001418C, 1, 80014278);
        R[V0] = R[V0] && i16(R[V0] + 6) == 1 ? r32(R[V0]) : 0;
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

int commands_place(void) { R[V0] = r32(FRAME) + 8; SPARE(COMPILED); return 1; } /* 80017FF8: where the frame keeps where its next command goes */

/* a0 bytes of the frame's memory for commands: where they are (USA 80017F98). */
int commands_taken(void)
{
    uint32_t at = r32(FRAME) + 8;
    R[V0] = r32(at);
    w32(at, R[V0] + R[A0]);
    SPARE(COMPILED);
    return 1;
}

/* The same of its other memory, and what is taken goes to the front of a list (USA 80017FB8). */
int frame_memory_taken(void)
{
    uint32_t frame = r32(FRAME), at = r32(frame + 0x2098);
    w32(frame + 0x2098, at + R[A0]);
    w32(at, r32(frame + 0x2090));
    w32(r32(FRAME) + 0x2090, at);
    R[V0] = at;
    SPARE(COMPILED);
    return 1;
}

/* The sprite of an entry with one certain name (USA 800182DC). */
uint32_t sprite_of_that_name(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A1] = 0; R[A2] = 0x6396347Fu;
        CALL(80018008, 3, 800182F4);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* A flat, textured, four-cornered shape, upright and facing the axes, put in the ordering table on the stack: a3 has its
 * left, top, right and depth (at +0, +4, +0xC, +0x10; the bottom is never asked for: a depth's word serves), a0 its
 * colour and textures and a1 a depth to add. Close to primitive_quad_made (n_primitive_quad.c), which does more
 * (USA 80019180). */
int flat_quad_made(void)
{
    uint32_t look = R[A0], place = R[A3], table = r32(R[SP] + 0x10), command, at, frame;
    uint32_t left = mem_r16(place), right = mem_r16(place + 12), low = r32(place + 16) << 16;
    int32_t depth;

    SPARE(COMPILED | NO_V0);
    gte_write(0, left | low); gte_write(1, 0);
    gte_write(2, right | low); gte_write(3, 0);
    gte_write(4, left | r32(place + 4) << 16); gte_write(5, 0);
    gte_command(0x4A280030);
    if ((int32_t)gte_read(63) < 0) return 1;
    frame = r32(FRAME);
    command = r32(frame + 8);
    w32(frame + 8, command + 0x28);
    w32(command + 4, r32(look));
    w32(command + 0x18, gte_read(14));
    w32(command + 0x10, gte_read(13));
    depth = (int32_t)(R[A1] + 0x800 - (uint32_t)(i32(HALF_BACK) / 2) - ((gte_read(17) + gte_read(18) + gte_read(19)) >> 5));
    at = depth >= 0x7FF ? table + 0x1FFC : depth < 0 ? table : table + (uint32_t)depth * 4;
    w32(command, r32(at) | 9u << 24);
    w32(at, command & 0x00FFFFFF);
    w32(command + 8, gte_read(12));
    gte_write(0, right | r32(place + 4) << 16); gte_write(1, 0);
    gte_command(0x4A180001);
    w32(command + 0xC, r32(look + 4));
    w32(command + 0x14, r32(look + 8));
    mem_w16(command + 0x1C, r32(look + 12));
    mem_w16(command + 0x24, r32(look + 12) >> 16);
    w32(command + 0x20, gte_read(14));
    return 1;
}

/* An object's wall boxes listed, from the box it is touched by (USA 8002A950). */
uint32_t object_wall_boxes_listed(uint32_t pc)
{
    switch (pc) {
    case 0:
        frame_in(0x18, 0x10, 0);
        R[A2] = R[A1]; R[A1] = R[A0]; R[A0] += O_AT;
        CALL(8002A7A8, 3, 8002A96C);
        SPARE(COMPILED);
        return frame_out(0x18, 0x10, 0);
    default:
        return leave_it(pc);
    }
}

/* Something that changes along the way, kept every a2 steps of it: in a list of stretches (from, to, the values; the last
 * has no values), the stretch where a1 is. Answers where its value is, a word for 256 steps, and at a0 where in the way that
 * step begins; 0 if a1 is in none (USA 8002F42C). */
int stretch_value_found(void)
{
    uint32_t at, step;
    R[V0] = 0;
    for (at = R[A3]; r32(at + 8); at += 12)
        if (i32(at) <= (int32_t)R[A1] && (int32_t)R[A1] <= i32(at + 4)) {
            step = divided(R[A1] - r32(at), R[A2]);
            w32(R[A0], r32(at) + step * R[A2]);
            R[V0] = r32(at + 8) + ((uint32_t)((int32_t)step >> 8) << 2);
            break;
        }
    SPARE(COMPILED);
    return 1;
}

/* How far a place is from a wall, along the ground, and the wall's first corner moved that much off it: a0 the answer, a1 the
 * place, a2 and a stack word the first corner, a3 and the next stack word the second (USA 8002F4DC). */
int corner_moved_off_wall(void)
{
    uint32_t out = R[A0], place = R[A1], x = R[A2], z = r32(R[SP] + 0x10);
    uint32_t across = (uint32_t)((int32_t)(R[A3] - x) >> 8), ahead = (uint32_t)((int32_t)(r32(R[SP] + 0x14) - z) >> 8), length, off;
    length = root_of(across * across + ahead * ahead);
    ahead = divided(ahead << 12, length);
    across = divided(across << 12, length);
    off = (uint32_t)((int32_t)(r32(place + 8) - z) >> 8) * ahead - (uint32_t)((int32_t)(r32(place) - x) >> 8) * across;
    off = (uint32_t)((int32_t)off >> 12);
    w32(out, x - (uint32_t)((int32_t)(off * across) >> 16));
    x = r32(place + 4);
    w32(out + 8, (uint32_t)((int32_t)(off * ahead) >> 16) + z);
    w32(out + 4, x);
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* A place as far from a1 as a2 is, on the other side, but only in the first of the three numbers (USA 8002F648). */
int place_mirrored(void)
{
    w32(R[A0], 2 * r32(R[A1]) - r32(R[A2]));
    w32(R[A0] + 4, r32(R[A2] + 4));
    w32(R[A0] + 8, r32(R[A2] + 8));
    SPARE(COMPILED | NO_V0);
    return 1;
}

/* A number by chance below a0, from a seed of its own; and that seed back to the start (USA 80032064, 80032240). */
int second_random(void)
{
    uint32_t n = R[A0], seed;
    R[V0] = 0;
    if (n) {
        w32(R[GP] + 0x15C, seed = r32(R[GP] + 0x15C) * 0x41C64E6Du + 0x3039u);
        R[V0] = seed / 15 % 0x7FFFFFFu;
        R[V0] = (uint32_t)((int32_t)R[V0] % (int32_t)n);
    }
    SPARE(COMPILED);
    return 1;
}
int third_seed_reset(void)
{
    w32(R[GP] + 0x160, R[V0] = 0x3039);
    SPARE(COMPILED);
    return 1;
}

/* The lowest a1 bits of a0 as a number with its sign (USA 80038B2C). */
int low_bits_signed(void)
{
    uint32_t rest = (32 - R[A1]) & 31;
    R[V0] = (uint32_t)((int32_t)(R[A0] << rest) >> rest);
    SPARE(COMPILED);
    return 1;
}
