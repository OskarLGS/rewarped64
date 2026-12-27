/* Three small functions that bring a number or an angle one step nearer to another (USA 8001FAC8, 8001FC40,
 * 8001FD08). All are compiled leaves: only v0 is handed back, and what they write is a bit of the object's word at +0xA8.
 * Angles are in 4,096ths of a turn. A speed is for a step of the clock: the clock's last step, never more than 0x66
 * (Europe: 0x7B), times the speed, over 1,020 (1,025). */
#include "parts.h"

static int32_t clock_part(int32_t speed)
{
    uint32_t t = r32(r32(0x80061A7Cu) + 0x18u);
    return (int32_t)((uint32_t)speed * (t <= LONGEST_STEP ? t : LONGEST_STEP)) / SPEED_PARTS;
}

/* An angle a0 moved towards a1 by the shorter way at speed a2; a3, when it is not 0, is the object whose flags (+0xA8) say
 * that it arrived (0x800) and which way it turns (8: the way down). An object that asks for it (bit 0x20000000 of its +0xAC)
 * slows down within four steps of the target. Answers the new angle. */
int angle_step_towards(void)
{
    uint32_t from = R[A0], to = R[A1], o = R[A3], is;
    int32_t step = clock_part((int32_t)R[A2]), way = (int32_t)((to - from) << 20) >> 20, left = way < 0 ? -way : way;

    SPARE(COMPILED);
    if (o && (r32(o + 0xACu) & 0x20000000u) && left < (int32_t)((uint32_t)step << 2)) {
        if (left < (int32_t)((uint32_t)step << 1)) {
            if (left < step) step /= 8;
            else step /= 4;
        } else if (left < (int32_t)((uint32_t)step * 3u)) step /= 2;
        else step = (int32_t)((uint32_t)step * 3u) / 4;
    }
    if (left < step) {
        if (o) w32(o + 0xA8u, r32(o + 0xA8u) | 0x800u);
        R[V0] = to;
        return 1;
    }
    if (left == 0x800 && (int32_t)to >= 0x800) way = -way;
    if (o) {
        is = r32(o + 0xA8u);
        w32(o + 0xA8u, way < 0 ? is | 8u : is & ~8u);
    }
    R[V0] = (way < 0 ? from - (uint32_t)step : from + (uint32_t)step) & 0xFFFu;
    return 1;
}

/* The same, always by the step's own sign, and past the target only if the step is shorter than what is left. */
int angle_step_fixed(void)
{
    uint32_t from = R[A0], to = R[A1], o = R[A3];
    int32_t step = clock_part((int32_t)R[A2]), way = (int32_t)((to - from) << 20) >> 20, left = way < 0 ? -way : way;

    SPARE(COMPILED);
    if (way != 0) {
        int more = step >= 0 ? !(left < step) : !(left < -step);
        if (more || (step ^ way) < 0) {
            R[V0] = (from + (uint32_t)step) & 0xFFFu;
            return 1;
        }
    }
    if (o) w32(o + 0xA8u, r32(o + 0xA8u) | 0x800u);
    R[V0] = to;
    return 1;
}

/* A number a0 moved towards a1 by at most a2 (never past it). */
int value_step_towards(void)
{
    int32_t from = (int32_t)R[A0], to = (int32_t)R[A1], step = (int32_t)R[A2], d = (int32_t)((uint32_t)to - (uint32_t)from);

    SPARE(COMPILED);
    if (step > 0 && (d >= 0 ? d < step : (int32_t)(0u - (uint32_t)d) < step)) R[V0] = (uint32_t)to;
    else R[V0] = d > 0 ? (uint32_t)from + (uint32_t)step : (uint32_t)from - (uint32_t)step;
    return 1;
}
