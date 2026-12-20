/* What a sound list says (see Stretch in r64.h), done in C. The reference for the N64's version of it,
 * n64/rsp_sound.S: the tests and the trace (R64_LIST=1) mix with this and must get the quick road's samples. */
#include "r64.h"

static int list_clamp(int64_t v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : (int)v; }

static void spu_list_mix(const SoundList *l, int n, int16_t *out)
{
    static int32_t sum[72][2];
    const Stretch *s;
    uint32_t i;
    for (s = l->stretch; n-- > 0; s++) {
        if (!s->n) {
            for (i = s->to; i < s->at; i++) {
                out[s->pcm / 2 + i * 2] = (int16_t)list_clamp(((int64_t)sum[i][0] * s->vol[0]) >> 15);
                out[s->pcm / 2 + i * 2 + 1] = (int16_t)list_clamp(((int64_t)sum[i][1] * s->vol[1]) >> 15);
            }
            memset(sum, 0, sizeof sum);
        } else for (i = 0; i < s->n; i++) {
            uint32_t at = s->at + i * s->stride;
            const int16_t *p = l->pcm[0] + s->pcm / 2 + (at >> 12);
            int x = p[0] + (((p[1] - p[0]) * (int)(at & 0xFFF)) >> 12);
            x = (x * (s->level - ((int)(s->gone + i * s->turn) >> s->slow << s->down))) >> 15;
            sum[s->to + i][0] += (x * s->vol[0]) >> 15;
            sum[s->to + i][1] += (x * s->vol[2]) >> 15;
        }
    }
}
