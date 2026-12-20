/* The scenery as a list of records (Scene in r64.h), drawn in the plainest way: what n64/rsp_scene.S does,
 * for the PC, with the software graphics chip at the end. Only for tests: R64_NATIVE=scene in the trace. */
#include <stdlib.h>
#include "r64.h"

static uint32_t ref_make(SceneRecord *r, const uint32_t *words, int corners, uint8_t *mode)
{
    int step = words[0] >> 24 & 4 ? 3 : 2, k; /* colour, place and perhaps texture coordinate of each corner */
    r->how = (uint16_t)step;
    for (k = 0; k < corners; k++) { r->rgba[k] = words[k * step]; if (step == 3) r->st[k] = words[k * step + 2]; }
    *mode = 0;
    return 0;
}

static int ref_still(uint32_t what) { (void)what; return 1; }

static void ref_draw(Scene *s, int end, int off_x, int off_y)
{
    static const int from[8] = { 32, 33, 34, 35, 36, 58, 56, 57 }; /* the coprocessor's registers, as view has them */
    uint32_t kept[11];
    int i, k;
    (void)off_x; (void)off_y; /* the software chip adds them itself */
    for (i = 0; i < 8; i++) { kept[i] = gte_read(from[i]); gte_write(from[i], (uint32_t)s->view[i]); }
    for (i = 0; i < 3; i++) { kept[8 + i] = gte_read(37 + i); gte_write(37 + i, 0); }
    for (i = s->first; i < end; i++) {
        const SceneRecord *r = &scene_hooks.records[(s->items[i] & ~7u) / sizeof(SceneRecord)];
        const int16_t *place = s->place[s->items[i] & 7];
        uint32_t words[12], xy[4], z, all = ~0u, some = 0;
        int n = r->quad ? 4 : 3;
        for (k = 0; k < n; k++) {
            gte_point(((uint32_t)(r->x[k] + place[0]) & 0xFFFF) | (uint32_t)(r->y[k] + place[1]) << 16, (uint32_t)(r->z[k] + place[2]), &xy[k], &z);
            all &= xy[k]; some |= xy[k] - s->screen;
        }
        if ((all | ~some) & 0x80008000u) continue;
        for (k = 0; k < n; k++) {
            words[k * r->how] = r->rgba[k];
            words[k * r->how + 1] = xy[k];
            if (r->how == 3) words[k * 3 + 2] = r->st[k];
        }
        gpu_packet(words, n * r->how);
    }
    for (i = 0; i < 8; i++) gte_write(from[i], kept[i]);
    for (i = 0; i < 3; i++) gte_write(37 + i, kept[8 + i]);
}

static void scene_reference(void)
{
    scene_hooks.records = calloc(SCENE_RECORDS, sizeof(SceneRecord));
    if (!scene_hooks.records) fatal("no memory for the scenery's records");
    scene_hooks.records_at = 0;
    scene_hooks.make = ref_make;
    scene_hooks.still = ref_still;
    scene_hooks.draw = ref_draw;
}
