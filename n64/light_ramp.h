/* The colours of a light that is drawn on a layer of its own: light_layer.h, which explains it. Part of draw.c too, but needed earlier. */
static int layer_on;                    /* the hardware is drawing there */
static uint32_t light_run_view;
static void layer_end(void);
static int light_command(const uint32_t *f, int off_x, int off_y);

/* On the layer a texel is not only an amount and how white it is. A fire's texture goes from red to orange, yellow and nearly white,
 * all along one line, so its colour is a place between two: the dimmest texels' (hue, given to the corners as ever) and one of these
 * three, whichever fits the texture best. The combiner has room for two constants besides white. */
static const uint8_t ramp_ends[3][3] = { { 255, 255, 255 }, { 255, 255, 104 }, { 104, 255, 255 } };
enum { RAMP = 6, RAMP_KEY = 1 << 27 };  /* pixel's dark; in Tile.page. Tile.pale: which end, from 1 */
static int ramp;                        /* the tile or the colour being made is for the layer */
enum { LAYER_PART = 230 };              /* of 256: how much of a light goes to the layer (layer_end) */

static float ramp_place(uint32_t p, const float *hue, int end, float *most, float *off) /* where a texel is on that line, 0 to 1; and how far from it, squared */
{
    float n[3], m = 0, up = 0, all = 0, t;
    int i;
    for (i = 0; i < 3; i++) { n[i] = (float)(p >> 5 * i & 31); if (n[i] > m) m = n[i]; }
    *most = m; *off = 0;
    if (m == 0) return 0;
    for (i = 0; i < 3; i++) { float d = (float)ramp_ends[end][i] / 255 - hue[i]; n[i] /= m; up += (n[i] - hue[i]) * d; all += d * d; }
    t = all > .05f ? up / all : 0; /* a line with no length (greys, rounded to five bits) has no places: the corner's colour */
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    for (i = 0; i < 3; i++) { float d = hue[i] + ((float)ramp_ends[end][i] / 255 - hue[i]) * t - n[i]; *off += d * d; }
    return t;
}

/* After light_of, with the texels it looked at: which end, and where the line begins. The average it found is somewhere along the
 * line, so the beginning is looked for from there away from the end, in twelve steps. That is long, and an animated light is a new tile in every
 * picture: so what was found is kept for the next one with the same colours (the palette's; without one, the texels'). And a fading one
 * has new colours each time, so it must not be long either: what does not change is worked out once (the sums are ramp_place's, to the
 * last bit), and a line is left as soon as it is further off than the best. */
static __attribute__((noinline, optimize("Os"))) void ramp_of(Tile *t, const uint16_t *texels, int n, const uint16_t *palette, int colours)
{
    static struct { uint32_t of; uint8_t hue[3], pale; } known[64];
    float best = 1e30f, hue[3], from[3];
    uint16_t one[81]; /* the colours seen, and how many times each */
    uint8_t times[81];
    uint32_t of = 2166136261u;
    struct { float n[3], most, times; } place[81];
    int end, step, i, k, c, ones = 0;
    if (t->pale > GREYS) { t->hue[0] = t->hue[1] = t->hue[2] = 255; t->pale = 1; return; } /* greys, each rounded to five bits its own way: all the colour is the corners', and no end is
    * theirs (rings on dark water were white, not blue, and a wake's pieces pink and green) */
    if (!palette) palette = texels, colours = n;
    for (i = 0; i < colours; i++) of = (of ^ palette[i]) * 16777619u;
    of |= 1;
    k = (int)(of >> 26);
    if (known[k].of == of) { memcpy(t->hue, known[k].hue, 3); t->pale = known[k].pale; return; }
    for (i = 0; i < n; i++) {
        for (k = 0; k < ones && one[k] != texels[i]; k++) { }
        if (k == ones) one[ones] = texels[i], times[ones++] = 0;
        times[k]++;
    }
    for (i = 0; i < 3; i++) from[i] = (float)t->hue[i] / 255;
    for (k = i = 0; k < ones; k++) { /* black is nowhere on the line */
        float *n = place[i].n, m = 0;
        for (c = 0; c < 3; c++) { n[c] = (float)(one[k] >> 5 * c & 31); if (n[c] > m) m = n[c]; }
        if (m == 0) continue;
        for (c = 0; c < 3; c++) n[c] /= m;
        place[i].most = m; place[i++].times = (float)times[k];
    }
    ones = i;
    for (step = 0; step < 12; step++) for (end = 0; end < 3; end++) {
        float sum = 0, d[3], all = 0;
        for (i = 0; i < 3; i++) {
            const float to = (float)ramp_ends[end][i] / 255;
            hue[i] = from[i] - (to - from[i]) * (float)step / 11;
            hue[i] = hue[i] < 0 ? 0 : hue[i] > 1 ? 1 : hue[i];
            d[i] = to - hue[i];
            all += d[i] * d[i];
        }
        for (k = 0; k < ones && sum < best; k++) {
            const float *n = place[k].n;
            float up = 0, off = 0, at = 0;
            if (all > .05f) {
                for (i = 0; i < 3; i++) up += (n[i] - hue[i]) * d[i];
                at = up <= 0 ? 0 : up >= all ? 1 : up / all;
            }
            for (i = 0; i < 3; i++) { float o = hue[i] + d[i] * at - n[i]; off += o * o; }
            sum += off * place[k].most * place[k].most * place[k].times;
        }
        if (sum < best) { best = sum; t->pale = (uint8_t)(end + 1); for (i = 0; i < 3; i++) t->hue[i] = (uint8_t)(hue[i] * 255); }
    }
    k = (int)(of >> 26);
    known[k].of = of; memcpy(known[k].hue, t->hue, 3); known[k].pale = t->pale;
}
static uint16_t ramp_pixel(uint32_t p, const Tile *t)
{
    float hue[3], most, off, at;
    uint32_t m;
    int i;
    if (!(p & 0x8000) || !(p & 0x7FFF)) return 0;
    for (i = 0; i < 3; i++) hue[i] = (float)t->hue[i] / 255;
    at = ramp_place(p, hue, t->pale - 1, &most, &off);
    m = (uint32_t)most; m = m << 3 | m >> 2;
    if (t->twice) m = m > 127 ? 255 : m * 2;
    return (uint16_t)((uint32_t)(at * 255) << 8 | m * LAYER_PART / 256);
}
static int light_code(const Tile *t) { return t->pale + (kinds[t->kind].depth == 2 ? 3 : 0); }
