/* The small sums that the objects' code asks for all the time, all compiled C or as good as: the sine and the cosine
 * of an angle of 4,096 to the turn (8003C2F0, 8003C364), out of the same table of a quarter of a turn as sine_cosine
 * (n_sine_cosine.c), 4,096 being one; the angle of a direction (8004F794), out of a table of arc tangents by 1,024ths;
 * and the square root (8003D9DC), two bits of the number at a time. The others written by hand call them as plain C. */
#include "parts.h"
#include "n_math.h"

enum { SINES = 0x8005C91C, TANGENTS = 0x8005F6B8 };

int32_t sine_of(uint32_t angle)
{
    uint32_t i = angle & 0x7FF;
    int32_t v = i16(SINES + (i > 0x400 ? 0x800 - i : i) * 2); /* half a turn, there and back; the other half is the same below 0 */
    return angle & 0x800 ? -v : v;
}

/* Of the vector (across, ahead): 0 is straight ahead, a quarter of a turn is 1,024. */
int32_t angle_of(int32_t across, int32_t ahead)
{
    uint32_t x = across < 0 ? 0 - (uint32_t)across : (uint32_t)across, y = ahead < 0 ? 0 - (uint32_t)ahead : (uint32_t)ahead, t;
    int32_t a, steep;
    if (!x && !y) return 0;
    steep = !((int32_t)x < (int32_t)y);
    if (steep) { t = x; x = y; y = t; } /* the table goes up to an eighth of a turn */
    /* thousandths-and-a-bit, without going over 32 bits: the larger is divided when the smaller cannot be multiplied */
    a = i16(TANGENTS + 2 * (uint32_t)(x & 0x7FE00000 ? (int32_t)x / ((int32_t)y >> 10) : (int32_t)(x << 10) / (int32_t)y));
    if (steep) a = 0x400 - a;
    if (ahead < 0) a = 0x800 - a;
    return across < 0 ? -a : a;
}

uint32_t root_of(uint32_t x)
{
    uint32_t r = 0, rest = 0, i;
    if (x) for (i = 0; i < 16; i++) {
        rest = rest << 2 | x >> 30;
        x <<= 2; r <<= 1;
        if ((int32_t)(rest - (r * 2 + 1)) >= 0) rest -= r++ * 2 + 1;
    }
    return r;
}

int sine(void) { SPARE(NO_V1); R[V0] = (uint32_t)sine_of(R[A0]); return 1; }
int cosine(void) { SPARE(NO_V1); R[V0] = (uint32_t)sine_of(R[A0] + 0x400); return 1; }
int direction(void) { SPARE(NO_V1 | NO_HI_LO); R[V0] = (uint32_t)angle_of((int32_t)R[A0], (int32_t)R[A1]); return 1; }
int square_root(void) { R[V0] = root_of(R[A0]); return 1; }
