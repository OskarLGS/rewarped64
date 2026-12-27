/* What a sound list says (see Stretch in r64.h), done in C. The reference for the N64's version of it,
 * n64/rsp_sound.S: the tests and the trace (R64_LIST=1) mix with this and must get the quick road's samples. */
#include <string.h>
#include "r64.h"

static int list_clamp(int64_t v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : (int)v; }

/* The voice's next block, expanded where the one before was: its last sample first, then its 28. */
static void spu_list_unpack(int16_t *p, uint32_t *next, uint8_t *loop)
{
    static const int f0[8] = { 0, 60, 115, 98, 122 }, f1[8] = { 0, 0, -52, -55, -60 };
#ifdef SOUND_CART
#ifdef N64
    const uint8_t *b = UncachedAddr(spu_room + (*next - spu_ram_at)); /* what the cartridge's DMA wrote */
#else
    const uint8_t *b = spu_room + (*next - spu_ram_at);
#endif
#else
    const uint8_t *b = spu_ram + ((*next - spu_ram_at) & 0x7FFF0);
#endif
    int shift = (b[0] & 15) > 12 ? 9 : b[0] & 15, filter = (b[0] >> 4) & 7, old = p[28], older = p[27], i;
    p[0] = (int16_t)old;
    for (i = 0; i < 28; i++) {
        int v = (int16_t)((b[2 + i / 2] >> ((i & 1) * 4)) << 12) >> shift;
        v = list_clamp(v + ((old * f0[filter] + older * f1[filter] + 32) >> 6));
        older = old;
        p[i + 1] = (int16_t)(old = v);
    }
    *next += 16;
    if (loop[1] && !--loop[1]) { loop[1] = loop[0]; *next -= loop[0] * 16u; }
}

static void spu_list_mix(const SoundList *l, int n, int16_t *out)
{
    static int32_t sum[136][2]; /* a chunk: up to 128 sums, from number 0 or 1 */
    static int16_t pcm[24][32]; /* the block every voice is in: the last sample of the one before, then its 28 */
    static uint32_t next[24];   /* and where the one after it is */
    static uint8_t loop[24][2]; /* the blocks of its loop (0: none), and those left until it goes back */
    const Stretch *s;
    uint32_t i;
    for (s = l->stretch; n-- > 0; s++) {
        int v = (int)(s->pcm / 64);
        if (!s->n) {
            for (i = s->to; i < s->at; i++) {
                out[s->pcm / 2 + i * 2] = (int16_t)list_clamp(((int64_t)sum[i][0] * s->vol[0]) >> 15);
                out[s->pcm / 2 + i * 2 + 1] = (int16_t)list_clamp(((int64_t)sum[i][1] * s->vol[1]) >> 15);
            }
            memset(sum, 0, sizeof sum);
        } else if (s->n == LIST_UNPACK) {
            uint32_t a;
            memcpy(&a, s->vol, 4);
            if (s->at == MIX_ON) spu_list_unpack(pcm[v], &next[v], loop[v]);
            else next[v] = a, loop[v][0] = loop[v][1] = (uint8_t)s->vol[2];
            if (s->at == MIX_START) pcm[v][27] = pcm[v][28] = 0;
        } else {
            uint32_t at = s->at;
#ifdef R64_FIRST_GAMES
            int lvl = s->level, ph = s->gone, slow = s->slow & 0x7F, is_exp = s->slow >> 7;
            uint32_t mask = (1u << slow) - 1;
#endif
            for (i = 0; i < s->n; i++, at += s->stride) {
                const int16_t *p;
                int x;
                for (; at >= 28 << 12; at -= 28 << 12) spu_list_unpack(pcm[v], &next[v], loop[v]);
                p = pcm[v] + (at >> 12);
                x = p[0] + (((p[1] - p[0]) * (int)(at & 0xFFF)) >> 12);
#ifdef R64_FIRST_GAMES
                if (is_exp) {
                    int steps;
                    x = (x * lvl) >> 15;
                    ph += s->turn;
                    steps = ph >> slow;
                    ph &= (int)mask;
                    while (steps--) lvl += -lvl >> s->down;
                } else
#endif
                x = (x * (s->level - (((int)(s->gone + i * s->turn) >> s->slow) * (s->down >> 4) << (s->down & 15)))) >> 15;
                sum[s->to + i][0] += (x * s->vol[0]) >> 15;
                sum[s->to + i][1] += (x * s->vol[2]) >> 15;
            }
        }
    }
}
