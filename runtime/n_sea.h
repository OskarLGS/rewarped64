/* What the sea's moving surface is at a place, for those that ride, float or leave a wake on it (n_surface.c explains
 * its tables and its coast). Block +A0: how far, of 8, from the first table (+A4) to the second (+A8); +AC the coast. */
typedef struct { uint32_t first, second, coast; int32_t mix; } Sea;

static inline Sea sea_now(uint32_t block)
{
    Sea s = { r32(block + 0xA4), r32(block + 0xA8), r32(block + 0xAC), i32(block + 0xA0) };
    return s;
}

/* The place of a cell in a map of 256 by 256, whose last row is not used: the first is read instead. */
static inline uint32_t map_cell(uint32_t x, uint32_t z) { x &= 0xFF; z &= 0xFF; return z == 0xFF ? x : z * 256 + x; }

/* The sea at one of its corners, eight times what its tables say, by the height of the waves there. */
static inline __attribute__((always_inline)) int32_t sea_wave(const Sea *s, uint32_t x, uint32_t z, uint32_t *high)
{
    uint32_t k = ((z & 31) * 32 + (x & 31)) * 4;
    int32_t a = i32(s->first + k) >> 24, b = i32(s->second + k) >> 24;
    *high = mem_r8(s->coast + map_cell(x, z)) & 31;
    return a * 8 + (b - a) * s->mix;
}
