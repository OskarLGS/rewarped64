/* n_math.c, for the other functions rewritten by hand */
int32_t sine_of(uint32_t angle);
#define cosine_of(angle) sine_of((angle) + 0x400)
int32_t angle_of(int32_t across, int32_t ahead);
uint32_t root_of(uint32_t x);
