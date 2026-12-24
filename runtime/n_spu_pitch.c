/* Sound library pitch-to-note conversion (USA 80052718).
 *
 * Converts a 16-bit hardware sample-rate value (a2) relative to a base note (a0) and fine offset (a1)
 * back into (note << 8) | fine. It finds the highest set bit of the rate to pick the octave, then
 * steps through 48 subdivisions of an octave (each scaled by 4155/4096) with 32 linear substeps each. */
#include "parts.h"

int spu_pitch(void)
{
    uint32_t base_note = R[A0] & 0xFFFFu;
    uint32_t base_fine = R[A1] & 0xFFFFu;
    uint32_t target = R[A2] & 0xFFFFu;
    uint32_t inv = (~target) & 0xFFFFu;
    int32_t bit = 0, i;
    uint32_t scale, cur = 0x1000u, found = 0x600u, sub;

    for (i = 15; i >= 0; i--) {
        if (!((inv >> i) & 1u)) { bit = i; break; }
    }
    scale = 1u << (uint32_t)bit;

    for (sub = 0; sub < 48u; sub++) {
        uint32_t lo = scale * cur;
        uint32_t next = (((((cur << 6) + cur) << 4) - cur) << 2) - cur;
        uint32_t hi, step, acc, k;
        cur = next >> 12;
        hi = scale * cur;
        if (target >= (hi >> 12)) continue;
        step = (hi - lo) >> 5;
        acc = 0;
        for (k = 0; k < 32u; k++) {
            uint32_t acc_next = acc + step;
            if (target >= ((lo + acc) >> 12) && target < ((lo + acc_next) >> 12)) {
                found = (sub << 5) + k;
                goto done;
            }
            acc = acc_next;
        }
    }

done:
    {
        uint32_t q = found >> 7;
        uint32_t rem = found - (q << 7);
        uint32_t note = base_note + q + (uint32_t)((bit - 12) * 12);
        R[V0] = (note << 8) | (base_fine + rem);
    }
    SPARE(COMPILED);
    return 1;
}
