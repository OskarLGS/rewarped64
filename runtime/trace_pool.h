/* The game's level pages in a pool of 4 KB pieces, for the trace (runtime/trace_pool.c, docs/14). */
#ifndef TRACE_POOL_H
#define TRACE_POOL_H
void pool_open(const char *asked, const char *image); /* R64_POOL's value, and the disc's image */
void pool_step(void);                                 /* before each frame */
void pool_whole(void);                                /* every piece back in its place: to look at the memory */
void pool_go_on(void);                                /* and taken away again */
void pool_report(void);
#endif
