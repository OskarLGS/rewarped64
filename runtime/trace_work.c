/* How much work each stretch of a run is, for the console's own processor: R64_WORK=<frames>, a line for every so many frames.
 *
 * A PC cannot say how long the console will take, but it can count. Built with make WORK=1, the compiler puts a call at the
 * start of every stretch of our C code without a jump in it ("basic block"), and here each one adds one. The number is the
 * same in every run, whatever else the machine is doing, which its clock's is not. With it goes what is handed over to be drawn, for
 * that part of the console's program (n64/draw.c) is not in the PC's: polygons of scenery, objects, their triangles, commands.
 * tools/heavy.py turns all that into milliseconds, and says how sure it is (docs/06, "The heaviest moments"). */
#include <stdio.h>
#include <stdlib.h>
#include "trace_work.h"

static uint64_t steps;
static unsigned long polygons, objects, faces, commands, surfaces;

void __sanitizer_cov_trace_pc(void);
/* R64_WORK_WHERE=<from>,<to>: at the end, how many of the steps between those frames were in each 16 bytes of this program (tools/heavy.py where) */
static uint32_t *where;
#ifdef _WIN32
#define __executable_start __ImageBase /* what the Windows linker calls the start of the program */
#endif
extern char __executable_start[], etext[];
void __sanitizer_cov_trace_pc(void)
{
    steps++;
    if (where) where[((char *)__builtin_return_address(0) - __executable_start) >> 4]++;
}
static void where_step(void)
{
    static unsigned long from, to;
    size_t i, n = (size_t)(etext - __executable_start) >> 4;
    if (!to && sscanf(getenv("R64_WORK_WHERE"), "%lu,%lu", &from, &to) != 2) fatal("R64_WORK_WHERE=<from>,<to>");
    if (hw_frames == from) where = calloc(n + 1, sizeof *where);
    if (hw_frames != to || !where) return;
    for (i = 0; i <= n; i++) if (where[i]) printf("where %zX %u\n", i << 4, where[i]);
    free(where); where = 0;
}

static void scenery(Scene *s, int end, int slot, int off_x, int off_y)
{
    (void)slot; (void)off_x; (void)off_y;
    polygons += (unsigned long)(end - s->first);
}
static int object(Scene *s, const ObjectCall *o) { (void)s; objects++; faces += (unsigned long)o->n_faces; return 1; }
static int surface(Scene *s, const Surface *o) { (void)s; (void)o; surfaces++; return 1; }
static void shadow_out(uint32_t list, int off_x, int off_y, int x0, int y0, int x1, int y1)
{
    (void)list; (void)off_x; (void)off_y; (void)x0; (void)y0; (void)x1; (void)y1;
}
static void command(const uint32_t *words, int n, int off_x, int off_y, int clip_x, int clip_y)
{
    (void)words; (void)n; (void)off_x; (void)off_y; (void)clip_x; (void)clip_y;
    commands++;
}

void work_open(void) /* after scene_reference: what it would draw is only counted */
{
    if (!scene_hooks.draw || !object_hooks.draw) fatal("R64_WORK wants R64_NATIVE=objects");
    scene_hooks.draw = scenery;
    object_hooks.draw = object; object_hooks.surface = surface; object_hooks.shadow_out = shadow_out;
    gpu_draw = command;
}

void work_step(void) /* after each frame */
{
    static unsigned long every, pictures;
    static uint8_t loaded[32];
    unsigned pages = 0;
    int i;
    if (getenv("R64_WORK_WHERE")) where_step();
    if (!every) every = strtoul(getenv("R64_WORK"), 0, 10);
    if (!every || hw_frames % every) return;
    for (i = 0; i < 32; i++) { pages += loaded[i] != cd_loaded[i]; loaded[i] = cd_loaded[i]; }
    printf("work %lu level %X: steps %llu, polygons %lu, objects %lu, triangles %lu, commands %lu, surfaces %lu, pictures %lu, places loaded %u\n", hw_frames, (unsigned)mem_r32(0x80060ABCu),
           (unsigned long long)steps, polygons, objects, faces, commands, surfaces, gpu_flips - pictures, pages);
    steps = 0; polygons = objects = faces = commands = surfaces = 0; pictures = gpu_flips;
}
