/* A player that finds its way through a level by itself (docs/05, "A player that remembers").
 *
 *   explore <PS-X EXE> <disc pack> <snapshot> <folder> [seconds] [seed] [recording]
 *
 * It keeps the whole machine (a snapshot) at every place of the level that the hero has reached for the first time, goes back
 * to one of them, plays at random for a second or so, and keeps what is new. Nothing about the level is told to it: only
 * where the hero is, and which level this is (two places in the USA disc's memory). It ends when the level's number changes, or its
 * time. In the folder: best.rec, the buttons from the snapshot on to the farthest place from the start (or to the exit), to be played by
 * the trace, or by the console, from that same snapshot; and one line on the output for every hundred places. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "r64.h"
#include "scene_ref.h"

enum { HERO = 0x80068E60u, THE_LEVEL = 0x80065E08u, PLACES = 8000, LONGEST = 96, EXIT_TAKES = 1200 /* frames from the way out to the next level's number */, HASH = 1 << 15 };
#define SIDE 240000 /* of a place, in the game's units: some thirty frames' walk */
typedef struct { int32_t x, y, z; int parent, tries, depth; unsigned long frame; uint16_t n, pad[LONGEST]; uint8_t way; } Place;
static Place *place;
static int n_places, table[HASH];
static const char *folder;
static uint32_t rng;
static int force;

static uint32_t draw(uint32_t n) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng % n; }
static int32_t cut(int32_t v) { return v < 0 ? -((-v + SIDE - 1) / SIDE) : v / SIDE; }
static int *slot(int32_t x, int32_t y, int32_t z)
{
    uint32_t h = ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) >> 7;
    for (;; h++) { int *s = &table[h & (HASH - 1)]; if (!*s || (place[*s - 1].x == x && place[*s - 1].y == y && place[*s - 1].z == z)) return s; }
}
static void name(char *b, int i) { sprintf(b, "%s/%d.snap", folder, i); }
static void frame(uint16_t pad) { unsigned long f = hw_frames; pad_buttons = pad; interp_stop = 0; while (hw_frames == f) interp_run(interp_pc, ~0ull); spu_out_n = 0; }
static void where(int32_t *p) { int i; for (i = 0; i < 3; i++) p[i] = (int32_t)mem_r32(HERO + 4 * (uint32_t)i); }
static void keep(int parent, const uint16_t *pad, int n, int way, const int32_t *p)
{
    int *s = slot(cut(p[0]), cut(p[1]), cut(p[2]));
    Place *q;
    char b[512];
    if ((*s && !force) || n_places == (int)PLACES) return;
    q = &place[n_places];
    q->x = cut(p[0]); q->y = cut(p[1]); q->z = cut(p[2]); q->parent = parent; q->tries = 0; q->way = (uint8_t)way;
    q->depth = parent < 0 ? 0 : place[parent].depth + 1; q->frame = hw_frames; q->n = (uint16_t)n; memcpy(q->pad, pad, (size_t)n * 2);
    name(b, n_places); snapshot_save(b); n_places++; if (!*s) *s = n_places;
}
static int away(int i) { double x = place[i].x - place[0].x, y = place[i].y - place[0].y, z = place[i].z - place[0].z; return (int)sqrt(x * x + y * y + z * z); }
static void write_way(int i, const uint16_t *more, int n, int idle)
{
    static int chain[PLACES];
    int k = 0; char b[512]; FILE *f; long at = 0;
    sprintf(b, "%s/best.rec", folder); if (!(f = fopen(b, "wb"))) return;
    for (; i >= 0; i = place[i].parent) chain[k++] = i;
    for (at = 0; at < (long)place[0].frame; at++) fputc(255, f), fputc(255, f);
    while (k--) fwrite(place[chain[k]].pad, 2, place[chain[k]].n, f);
    if (n) fwrite(more, 2, (size_t)n, f);
    while (idle--) fputc(255, f), fputc(255, f);
    fclose(f);
}
static int choose(void) /* a place gone from few times, the newer the likelier: that is where the unknown is */
{
    int best = 0, k; double most = -1;
    for (k = 0; k < 24; k++) {
        int i = (int)(k < 14 && n_places > 40 ? (uint32_t)n_places - 1 - draw(40) : draw((uint32_t)n_places));
        double v = (1 + (double)i / n_places) / sqrt(1.0 + place[i].tries);
        if (v > most) most = v, best = i;
    }
    place[best].tries++;
    return best;
}

int main(int argc, char **argv)
{
    static const uint16_t WAYS[9] = { 0, 1 << 4, 1 << 4 | 1 << 5, 1 << 5, 1 << 5 | 1 << 6, 1 << 6, 1 << 6 | 1 << 7, 1 << 7, 1 << 7 | 1 << 4 };
    enum { JUMP = 1 << 14, SPIN = 1 << 15, SLIDE = 1 << 13 };
    int32_t p[3], q[3];
    uint32_t level;
    long tries = 0, played = 0, said = 0;
    double seconds = argc > 5 ? atof(argv[5]) : 60;
    time_t start = time(0);
    FILE *f;
    if (argc < 5) { printf("usage: explore <PS-X EXE> <disc pack> <snapshot> <folder> [seconds] [seed]\n"); return 2; }
    folder = argv[4]; rng = argc > 6 ? (uint32_t)atoi(argv[6]) * 2654435761u + 1 : 12345;
    place = calloc(PLACES, sizeof *place);
    cd_open(argv[2]); card_open(0); kernel_init(); spu_init(); interp_pc = load_exe(argv[1]);
    interp_compiled = 1; interp_skip_wait = 1; gpu_nodraw = 1; spu_mute = 1; cd_direct = hw_direct = 1; native_on = 1; scene_reference(1);
    if (!(f = fopen(argv[3], "rb"))) fatal("cannot open %s", argv[3]);
    snapshot_load(f); fclose(f);
    level = mem_r32(THE_LEVEL); where(p); keep(-1, 0, 0, 1, p);
    if (argc > 7 && (f = fopen(argv[7], "rb"))) { /* begin with what another run found */
        uint16_t v[LONGEST]; uint8_t c[2]; int n = 0, at = 0;
        fseek(f, 2L * (long)hw_frames, SEEK_SET);
        while (fread(c, 1, 2, f) == 2) {
            v[n++] = (uint16_t)(c[0] | c[1] << 8); frame(v[n - 1]); where(q);
            if (n == LONGEST - 1 || (n > 40 && !*slot(cut(q[0]), cut(q[1]), cut(q[2])))) { int was = n_places; force = n == LONGEST - 1; keep(at, v, n, 1, q); force = 0; if (n_places > was) at = n_places - 1, n = 0; else break; }
        }
        fclose(f);
    }
    printf("level %X, from %d %d %d\n", level, p[0], p[1], p[2]);
    while (difftime(time(0), start) < seconds && n_places < PLACES) {
        int out = 0, still = 0, waited = 0, from = choose(), n = 0, len = 16 + (int)draw(LONGEST - 16), way, k = 0, press = 0, wait = (int)draw(12);
        uint16_t pad[LONGEST], button = 0;
        char b[512];
        tries++; name(b, from);
        if (!(f = fopen(b, "rb"))) fatal("cannot open %s", b);
        snapshot_load(f); fclose(f); where(p);
        way = draw(100) < 55 ? place[from].way : (int)draw(9);
        for (n = 0; n < len;) {
            if (!k--) { k = 20 + (int)draw(50); if (n) way = (way + 8 + (int)draw(3)) % 9; }
            if (press) press--; else if (wait-- <= 0) { uint32_t r = draw(10); button = r < 6 ? JUMP : r < 8 ? SPIN : r < 9 ? SLIDE : SLIDE | JUMP; press = 3 + (int)draw(18); wait = 4 + (int)draw(24); } else button = 0;
            pad[n] = (uint16_t)~(WAYS[way] | (press ? button : 0));
            frame(pad[n++]); played++; where(q);
            if (mem_r32(THE_LEVEL) != level) break;
            if (labs((long)q[0] - p[0]) + labs((long)q[1] - p[1]) + labs((long)q[2] - p[2]) > 400000 || (q[0] == p[0] && q[1] == p[1] && q[2] == p[2] && ++still > 40)) {
                /* Carried away, back at the start after dying, or taken by something: the way out does that too. Now and then, wait and see. */
                if (still > 40 ? !draw(4) : !draw(60)) for (k = 0; k < EXIT_TAKES && mem_r32(THE_LEVEL) == level; k++) { frame(0xFFFF); played++; waited++; }
                if (mem_r32(THE_LEVEL) != level) out = 1;
                break;
            }
            if (q[0] != p[0] || q[1] != p[1] || q[2] != p[2]) still = 0;
            memcpy(p, q, sizeof p);
            if (!*slot(cut(q[0]), cut(q[1]), cut(q[2]))) { keep(from, pad, n, way, q); from = n_places - 1; len -= n; n = 0; if (len < 8) break; }
        }
        if (mem_r32(THE_LEVEL) != level) out = 1;
        if (out) { printf("OUT of the level: now %X, after %ld tries, %lu frames of play from the snapshot\n", mem_r32(THE_LEVEL), tries, hw_frames - place[0].frame); write_way(from, pad, n < 0 ? 0 : n, waited); return 0; }
        if (n_places >= said + 100) { int i, far = 0; said = n_places - n_places % 100; for (i = 0; i < n_places; i++) if (away(i) > away(far)) far = i;
            printf("%d places, %ld tries, %ld frames played in %.0f s; farthest %d places away in %d moves, at %d %d %d, frame %lu\n", n_places, tries, played, difftime(time(0), start), away(far), place[far].depth, place[far].x, place[far].y, place[far].z, place[far].frame - place[0].frame); fflush(stdout); write_way(far, 0, 0, 0); }
    }
    printf("time's up: %d places, %ld tries, %ld frames played\n", n_places, tries, played);
    return 0;
}
