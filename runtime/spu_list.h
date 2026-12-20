/* What a sound list says (see Stretch in r64.h), done in C. The reference for the N64's version of it,
 * n64/rsp_sound.S: the tests and the trace (R64_LIST=1) mix with this and must get the quick road's samples. */
#include <stddef.h>
#include "r64.h"

static int list_clamp(int64_t v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : (int)v; }

static void spu_list_mix(const SoundList *l, int n, int16_t *out)
{
    static const int f0[8] = { 0, 60, 115, 98, 122 }, f1[8] = { 0, 0, -52, -55, -60 };
    static int32_t sum[72][2];
    static int16_t pcm[24][32]; /* the block every voice is in: the last sample of the one before, then its 28 */
    const Stretch *s;
    uint32_t i;
    for (s = l->stretch; n-- > 0; s++) {
        if (!s->n) {
            for (i = s->to; i < s->at; i++) {
                out[s->pcm / 2 + i * 2] = (int16_t)list_clamp(((int64_t)sum[i][0] * s->vol[0]) >> 15);
                out[s->pcm / 2 + i * 2 + 1] = (int16_t)list_clamp(((int64_t)sum[i][1] * s->vol[1]) >> 15);
            }
            memset(sum, 0, sizeof sum);
        } else if (s->n == LIST_UNPACK) {
            const uint8_t *b = (const uint8_t *)s + offsetof(Stretch, vol);
            int16_t *p = pcm[s->pcm / 64];
            int shift = (b[0] & 15) > 12 ? 9 : b[0] & 15, filter = (b[0] >> 4) & 7, old = p[28], older = p[27];
            if (s->at) old = older = 0;
            p[0] = (int16_t)old;
            for (i = 0; i < 28; i++) {
                int v = (int16_t)((b[2 + i / 2] >> ((i & 1) * 4)) << 12) >> shift;
                v = list_clamp(v + ((old * f0[filter] + older * f1[filter] + 32) >> 6));
                older = old;
                p[i + 1] = (int16_t)(old = v);
            }
        } else for (i = 0; i < s->n; i++) {
            uint32_t at = s->at + i * s->stride;
            const int16_t *p = pcm[s->pcm / 64] + (at >> 12);
            int x = p[0] + (((p[1] - p[0]) * (int)(at & 0xFFF)) >> 12);
            x = (x * (s->level - ((int)(s->gone + i * s->turn) >> s->slow << s->down))) >> 15;
            sum[s->to + i][0] += (x * s->vol[0]) >> 15;
            sum[s->to + i][1] += (x * s->vol[2]) >> 15;
        }
    }
}
