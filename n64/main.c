/* The game's core on the N64: the translated executable and the machine around it, with
 * picture drawn by the console's graphics hardware (see draw.c), with sound and controller.
 * Text goes to the emulator's debug channel.
 *
 * The disc image and the executable are files inside the ROM (see the Makefile). */
#include <libdragon.h>
#include <rspq_constants.h>
#include <system.h>
#include "r64.h"
#include "sound.h"

void draw_begin(surface_t *fb);
#include "page.h"
extern int draw_wide, draw_tall, draw_most, draw_next; /* draw.c */
int draw_height(const void *px);
void draw_size(int wide, int tall);
void draw_look(int wobble, int smooth);
#ifndef SCREEN_PICTURES
#define SCREEN_PICTURES 3 /* of 240 KB each; 2: see picture_close */
#endif
#ifndef BEGIN_EARLY /* (-DBEGIN_EARLY=0: not, to compare) see picture_place */
#ifdef R64_FIRST_GAMES
#define BEGIN_EARLY 0
#else
#define BEGIN_EARLY (SCREEN_PICTURES == 2)
#endif
#endif
void draw_counter(unsigned n);
void draw_command(const uint32_t *words, int n, int off_x, int off_y, int clip_x, int clip_y);
int draw_shadow(const uint32_t *words, int n, int off_x, int off_y, int clip_x0, int clip_y0, int clip_x1, int clip_y1);
int draw_silhouette(const uint32_t *corners, int n, int off_x, int off_y, int clip_x0, int clip_y0, int clip_x1, int clip_y1);
void draw_written(int x, int y, int w, int h);
void draw_prepare(uint32_t *words, int corners);
void draw_prepared(const uint32_t *words, int corners, int off_x, int off_y);
void draw_wait(void);
#if defined LIGHT_LAYER || !defined R64_FIRST_GAMES
#define draw_flush draw_done /* the light still on its layer first, and the rim after */
#endif
void draw_flush(void);
void draw_scenes(void);
void splash(void);

#ifndef SUMS
#define SUMS 0
#endif
static int to_debug(char *buf, unsigned int len) { fwrite(buf, 1, len, stderr); return (int)len; } /* what the runtime prints */

/* The first controller as the original machine's pad: 16 bits, a clear bit is a pressed button.
 * The stick is the original's left stick (pad_sticks): pushed halfway, the hero walks. The layout follows the hands, not the letters:
 * A jumps (the original's cross) and B, left of it, is the other main button (square).
 * ponytail: nothing is mapped to "select"; the original's two lower shoulder buttons are C left and C right. */
static uint8_t stick(int v) { v = 128 + v * 127 / 80; return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); } /* this stick's axes reach about 80 */
static uint16_t read_pad(void)
{
    joypad_inputs_t in;
    unsigned b = 0;
    joypad_poll();
    in = joypad_get_inputs(JOYPAD_PORT_1);
    pad_sticks[2] = stick(in.stick_x);
    pad_sticks[3] = stick(-in.stick_y); /* here up is positive */
    if (in.btn.start) b |= 1u << 3;
    if (in.btn.d_up) b |= 1u << 4;
    if (in.btn.d_right) b |= 1u << 5;
    if (in.btn.d_down) b |= 1u << 6;
    if (in.btn.d_left) b |= 1u << 7;
    if (in.btn.c_left) b |= 1u << 8;            /* lower left shoulder */
    if (in.btn.c_right) b |= 1u << 9;           /* lower right shoulder */
    if (in.btn.l) b |= 1u << 10;                /* upper left shoulder */
    if (in.btn.r) b |= 1u << 11;                /* upper right shoulder */
    if (in.btn.c_up) b |= 1u << 12;             /* triangle */
    if (in.btn.z || in.btn.c_down) b |= 1u << 13; /* circle */
    if (in.btn.a) b |= 1u << 14;                /* cross */
    if (in.btn.b) b |= 1u << 15;                /* square */
    return (uint16_t)~b;
}

/* The Rumble Pak has one motor that only knows on and off. The small motor of the original is also
 * on or off; the big one has a strength, which becomes a share of the frames switched on: half the
 * strength, every other frame. Called once per turn of the main loop, so nothing asked is nothing moving. */
static void vibrate(void)
{
    static unsigned owed; /* of the big motor's strength, what the frames switched on so far have not given */
    static uint8_t before[2];
    int on = 0;
    if (memcmp(before, pad_motors, 2)) {
        memcpy(before, pad_motors, 2);
        debugf("vibration, frame %lu: small %u, big %u; Rumble Pak %s\n", hw_frames, before[0], before[1], !joypad_get_rumble_supported(JOYPAD_PORT_1) ? "missing" : joypad_get_rumble_active(JOYPAD_PORT_1) ? "on" : "off"); /* for a script, which feels nothing */
    }
    if (!pad_motors[1]) owed = 0;
    else if ((owed += pad_motors[1]) >= 255) { owed -= 255; on = 1; }
    on |= pad_motors[0];
    if (joypad_get_rumble_supported(JOYPAD_PORT_1) && joypad_get_rumble_active(JOYPAD_PORT_1) != on) joypad_set_rumble_active(JOYPAD_PORT_1, on);
}

/* Saved games. The cartridge has 128 KB of memory that keeps its contents without power (declared
 * in the Makefile, N64_ROM_SAVETYPE), exactly the size of one of the original's memory cards: so
 * it holds the card as it is, sector by sector. */
enum { SAVE_MEMORY = 0x08000000, CARD_SECTOR = 128, CARD_SECTORS = 1024 };
static uint8_t sector_buf[CARD_SECTOR] __attribute__((aligned(16))); /* the cartridge's port copies whole cache lines */
void save_sector(unsigned sector, const uint8_t *data)
{
    memcpy(sector_buf, data, CARD_SECTOR);
    data_cache_hit_writeback(sector_buf, CARD_SECTOR);
    dma_write_raw_async(sector_buf, SAVE_MEMORY + sector * CARD_SECTOR, CARD_SECTOR);
    dma_wait();
}
const uint8_t *load_sector(unsigned sector) /* nothing of the card stays in memory: those 128 KB are needed */
{
    data_cache_hit_writeback_invalidate(sector_buf, CARD_SECTOR);
    dma_read_raw_async(sector_buf, SAVE_MEMORY + sector * CARD_SECTOR, CARD_SECTOR);
    dma_wait();
    return sector_buf;
}
static void reach_saves(void)
{
    volatile uint32_t *pi = (volatile uint32_t *)0xA4600000;
    pi[9] = 5; pi[10] = 12; pi[11] = 13; pi[12] = 2; /* how slow that memory is, against the rest of the cartridge */
}
static void open_saves(void)
{
    unsigned i, used = 0;
    card_fetch = load_sector;
    card_written = save_sector;
    card_open(0); /* formats it the first time */
    for (i = 1; i <= 15; i++) used += load_sector(i)[0] == 0x51;
    debugf("save memory: a card with %u files%s\n", used, load_sector(0)[0] == 'M' ? "" : ": NOT KEPT: this cartridge has no such memory");
}

#ifdef PROFILE
/* Where the console's time goes: a timer looks, 2,500 times a second, at which instruction was
 * running, and counts per 32 bytes of program (the compiler starts functions at multiples of 32:
 * with coarser steps the start of one function was charged to the one before it, docs/06).
 * Printed once; tools/n64prof.py names the functions.
 * Build with EXTRA="-DPROFILE=1200" to watch the 60 frames from frame 1200 (a multiple of 60: it is looked at with the speed report). */
#ifdef R64_FOUR /* there, 28 KB: take them from the textures (ROOMS=... -DTILE_UNITS=), and nothing of the second processor */
enum { PROF_N = 0x7000 };
#else
enum { PROF_N = 0x10000 }; /* 2 MB of program; the last one counts everything above */
#endif
static const unsigned prof_at[] = { PROFILE }; /* or several frames, with commas */
static uint8_t *prof;               /* a byte each, and taken from the heap (a variable this size would push the game's memory up a 64 KB step): memory is short. One that fills up goes on counting in prof_more */
static struct { uint16_t at, n; } prof_more[512];
static volatile int prof_on;
/* And the other two: whether the drawing hardware has work, whether the RSP is running, and where in which of its
 * programs (they take turns at the same addresses: told apart by their first instruction, at 0x288). Only an
 * emulator's word for it: a real RSP does not let its place be read while it runs, and ares does not take
 * the time a real one takes to fill pixels. */
static uint16_t (*prof_rsp)[1024];
static uint32_t prof_first[6], prof_n, prof_rdp_n, prof_rsp_n, prof_wait_n, prof_wait_idle;
static void prof_tick(int ovfl)
{
    volatile uint32_t *imem = (volatile uint32_t *)0xA4001000;
    uint32_t i = ((uint32_t)C0_EPC() - 0x80000400u) >> 5, first;
    (void)ovfl;
    if (!prof_on) return;
    if (i >= PROF_N) i = PROF_N - 1;
    if (prof[i] < 255) prof[i]++;
    else { int k; for (k = 0; k < 511 && prof_more[k].n && prof_more[k].at != i; k++) ; prof_more[k].at = (uint16_t)i; prof_more[k].n++; }
    prof_n++;
    { /* waiting for room in the queue of commands? (with -DPROFILE_WAITS the RSP is looked at only then) */
        extern void rspq_next_buffer(void), __rsp_check_assert(const char *, int, const char *);
        uint32_t pc = (uint32_t)C0_EPC();
        int waits = pc - (uint32_t)rspq_next_buffer < 0x2C8 || pc - (uint32_t)__rsp_check_assert < 0x68;
        if (waits) { prof_wait_n++; if (*(volatile uint32_t *)0xA4040010 & 1) prof_wait_idle++; }
#ifdef PROFILE_WAITS
        else return;
#endif
    }
    if (!prof_rsp) return;
    if (*(volatile uint32_t *)0xA410000C & 0x160) prof_rdp_n++; /* its pipe, its commands or their way in */
    if (*(volatile uint32_t *)0xA4040010 & 1) return; /* the RSP is stopped */
    prof_rsp_n++;
    first = imem[0x288 / 4];
    for (i = 0; i < 5 && prof_first[i] && prof_first[i] != first; i++) {}
    prof_first[i] = first;
    prof_rsp[i][*(volatile uint32_t *)0xA4080000 >> 2 & 1023]++;
}
#endif

/* The queue of commands to the second processor: two pieces of QUEUE words each, where the SDK gives 512. A list of
 * scenery is one command that takes it long, and what the game sends meanwhile did not fit: this processor stood and
 * waited. The SDK has no option for it, but it looks up where the pieces are and how long they are each time it goes
 * from one to the other. (The start of its rspq_ctx_t, rspq.c.) */
enum { QUEUE = 0x1000 };
static void longer_queue(void)
{
    extern struct { uint32_t *pieces[2]; int words, now; } *rspq_ctx;
    uint32_t *more = malloc_uncached(QUEUE * 2 * 4);
    if (!more || rspq_ctx->words != RSPQ_DRAM_LOWPRI_BUFFER_SIZE) { debugf("the SDK's queue stays as it is\n"); return; } /* another version of the SDK, perhaps */
    rspq_ctx->pieces[0] = more;
    rspq_ctx->pieces[1] = more + QUEUE;
    rspq_ctx->words = QUEUE;
}

#ifdef R64_FOUR
/* The drawing commands go to the drawing chip through two buffers of 64 KB, which the second processor fills in turns. Here they are the
 * two halves of one. The SDK has no option for it: the length is a number in the second processor's programs, in two instructions
 * one behind the other wherever a buffer is begun, and the first two places are in that processor's memory. */
enum { SDK_BUFFER = 0x10000, BUFFER = SDK_BUFFER / 2, LOAD_64K = 0x3C010001 /* lui at, 1 */, LOAD_32K = 0x34018000 /* ori at, zero, 8000 */ };
static int shorter(uint32_t *from, uint32_t *to) /* in a program: how many times it says it */
{
    uint32_t *w;
    int n = 0;
    for (w = from; w + 1 < to; w++) if (w[0] == LOAD_64K && (w[1] & 0xFC1F07FF) == 0x00010020 /* add ?, ?, at */) w[0] = LOAD_32K, n++;
    data_cache_hit_writeback(from, (unsigned long)((char *)to - (char *)from));
    return n;
}
static void shorter_programs(void) /* before the SDK starts them */
{
    extern rsp_ucode_t rsp_rdpq, rsp_scene, rsp_object, rsp_land, rsp_sea;
    rsp_ucode_t *const all[] = { &rsp_rdpq, &rsp_scene, &rsp_object, &rsp_land, &rsp_sea };
    unsigned i;
    int n = 0;
    for (i = 0; i < sizeof all / sizeof all[0]; i++) n += shorter((uint32_t *)all[i]->code, (uint32_t *)all[i]->code_end);
    debugf("drawing buffers: %d places changed\n", n);
}
static void shorter_buffers(void) /* and once they are started, before anything is drawn */
{
    extern void *rspq_rdp_dynamic_buffers[2];
    volatile uint32_t *const its = (volatile uint32_t *)0xA4000000, *const status = (volatile uint32_t *)0xA4040010;
    uint32_t a = PhysicalAddr(rspq_rdp_dynamic_buffers[0]), b = PhysicalAddr(rspq_rdp_dynamic_buffers[1]);
    int i, n = 0;
    rspq_flush();
    while (!(*status & 1)) {} /* it has read all there was, and sleeps */
    for (i = 0; i < 1024; i++) if (its[i] == b || its[i] == a + SDK_BUFFER) its[i] = a + BUFFER, n++;
    if (n != 2) fatal("the SDK's drawing buffers are not where they were: %d", n);
    free_uncached(rspq_rdp_dynamic_buffers[1]);
    rspq_rdp_dynamic_buffers[1] = (char *)rspq_rdp_dynamic_buffers[0] + BUFFER;
}
#endif

/* Two pictures: the game sends each of them whole, in two lists, and asks for it to be shown some 30 ms later. Handed to the screen then, it
 * waited for the screen's next turn, and until that turn there was nowhere to draw the next one, unless there was a third. Handed to the screen
 * as soon as its second list is sent, it has been on it for a while when the game asks, and the one before is free. */
static surface_t *fb;
static int pictures; /* how many there are */
static int lists, reopened; /* sent since the last picture was asked for; pictures the game drew on after they were closed */
extern int draw_closed;
#ifdef LOG_FRAMES
uint32_t picture_waited;
#endif
#if BEGIN_EARLY
/* And when the one before is ready but not on the screen yet, the next is begun all the same: its commands are written, and the second
 * processor stops at the first of them until the screen has let go of the place they paint in (docs/14, "A picture begun before there is
 * where to paint it"). The signal it looks at is one that the SDK keeps for a queue that nobody uses here; it starts raised, the screen's
 * interrupt lowers it, and whoever was waiting raises it again as it passes: one picture for each time. */
static surface_t *places[2]; /* the last one and the one before */
static volatile int shut;    /* this picture's commands are waiting for its place */
static void picture_place(void)
{
    surface_t *const other = places[1];
    int wait = 0;
    while (shut) rspq_flush(); /* no more than one ahead: what it reads must not be written over (r64.h, SCENE_MOST) */
    disable_interrupts();
    fb = display_try_get();
    if (!fb && other) fb = other, shut = wait = 1;
    enable_interrupts();
    if (wait) rspq_write(0, 8 /* RSPQ_CMD_TEST_WRITE_STATUS */, SP_WSTATUS_SET_SIG5, SP_STATUS_SIG5), rspq_flush();
    while (!fb) { rspq_flush(); fb = display_try_get(); } /* the first two */
    places[1] = places[0]; places[0] = fb;
}
static void picture_placed(void) /* in the screen's interrupt */
{
    surface_t *s;
    if (!shut || !(s = display_try_get())) return;
    if (s != fb) fatal("another picture's place");
    shut = 0;
    *SP_STATUS = SP_WSTATUS_CLEAR_SIG5;
}
#else
#define picture_place() do { while (!(fb = display_try_get())) rspq_flush(); } while (0) /* not display_get: it wakes the second processor once, and that can be missed (see draw_wait) */
#endif
static void picture_next(void)
{
#ifdef LOG_FRAMES
    const uint32_t t = C0_COUNT();
#endif
    picture_place();
#ifdef LOG_FRAMES
    picture_waited += C0_COUNT() - t;
#endif
    draw_closed = 0;
    draw_begin(fb);
}
void picture_open(void) { reopened++; picture_next(); }
#if defined OUR_PAGE || defined SHOW_COUNTER
static unsigned per_second; /* pictures shown in the last second */
#endif
#ifdef OUR_PAGE
static int page_on; /* not over a recording's pictures: they are compared */
#ifdef SHOW_COUNTER
#define COUNTED 1
#else
#define COUNTED (counter && page_on)
#endif
#define picture_topped() do { if (page_on) options_draw(); if (COUNTED) counter_draw(per_second); draw_flush(); } while (0)
#elif defined SHOW_COUNTER
#define picture_topped() do { draw_counter(per_second); draw_flush(); } while (0) /* these games' letters are elsewhere */
#else
#define picture_topped() draw_flush()
#endif
#ifdef R64_FIRST_GAMES
#define picture_show() rdpq_detach_show()
#define picture_look() rdpq_detach()
#define picture_ready(picture) display_show(picture)
#else
/* The big sizes give the drawing chip up to twice as much to do, and in the busiest places it cannot paint 30 a second. The chip itself counts
 * how long it has been painting; after each picture we look, and if they are taking more than the two turns of the screen that each one
 * has, the next ones are painted with half the lines, until the whole would fit again (docs/15). In ares it paints in no time: always whole. */
#ifndef HALVES
#define HALVES 1 /* 0: never; 2: every 20 pictures, to try it in ares */
#endif
static int chip_ratio = 28; /* the work of a whole picture, in sixteenths of that of one with half the lines: measured at each change */
static unsigned long chip_halves;
static void picture_painted(void *picture) /* in an interrupt */
{
    static uint32_t before;
    static int late, easy, last, held, patience = 16; /* last: what the last whole one took; held: whole ones in a row */
    volatile uint32_t *const counter_now = (volatile uint32_t *)0xA4100018; /* DPC_PIPE_BUSY: 62.5 million a second, 24 bits */
    const uint32_t count = *counter_now;
    const int took = (int)((count - before) & 0xFFFFFF) >> 4, each = (hw_pal ? 62500000 / 25 : 62500000 / 30) >> 4;
    surface_t *const s = picture;
    before = count;
    if (draw_most > 1) {
        const int tall = draw_height(s->buffer);
        if (tall != draw_most) chip_halves++;
#if HALVES == 2
        if (++easy == 20) easy = 0, draw_next = 3 - draw_next;
#elif HALVES
        if (took > each * 4) { } /* more than a picture: something else was painted since the last */
        else if (tall == draw_most) {
            if (last == 0) held = 0;
            held++;
            late += took - each;
            if (late < 0) late = 0;
            last = took; easy = 0;
            if (late > each / 2 && draw_next == draw_most) {
                draw_next = 1;
                patience = held > 150 ? 16 : patience < 256 ? patience * 2 : patience; /* it did not last: wait longer before trying again */
            }
        } else {
            if (last) { chip_ratio = took ? last * 16 / took : 28; last = 0; if (chip_ratio < 20) chip_ratio = 20; if (chip_ratio > 36) chip_ratio = 36; }
            late = 0;
            if (took * chip_ratio / 16 < each - each / 16) easy++; else if (easy > 0) easy--;
            if (easy > patience) draw_next = draw_most;
        }
#endif
    }
}
/* Each picture stays two turns of the screen. They are not finished at even times: one is more work than another, and a halt is made up for with a few
 * quick ones. The screen shows the last one it has been given, so some stayed one turn and others three or four: 30 a second, but not smooth.
 * So a finished one waits here until the one before has had its two (docs/06, "Two turns each"). After a halt the game
 * has to make up for it, and cannot if the screen holds it back: then they go as they come. */
static surface_t *waiting[4];
static uint32_t waits_since[4];
static unsigned held_ms, held_n; /* how long they waited, all together: for the speed report */
static volatile int waiters, turns = 2; /* turns of the screen since one was let through */
static int calm; /* pictures that had their two turns since one had not */
static int hurry(void) /* may this one go before its time? With two pictures (picture_place) only one in three, unless it is urgent: the game gains a sixth and not half */
{
    return sound_behind() && (!BEGIN_EARLY || calm >= 2 || sound_has() < 8);
}
static void picture_through(void) /* with interrupts off */
{
    int i;
    if (!waiters || (turns < 2 && waiters < 2 && !hurry())) return;
    calm = turns < 2 ? 0 : calm + 1;
    { /* If for two seconds none has waited less than 10 ms, all of them could be made later, and what the player does would be seen sooner. When a
       * picture is begun depends on how much sound is kept: a piece less of it, and everything is 8 ms later. */
        static uint32_t least = ~0u, seen;
        const uint32_t waited = C0_COUNT() - waits_since[0];
        held_ms += waited / 46875; held_n++;
        if (waited < least) least = waited;
        if (++seen == 60) { if (pictures > 2 && least > 10 * 46875) sound_less(); least = ~0u; seen = 0; }
    }
    display_show(waiting[0]);
    for (i = 1; i < waiters; i++) { waiting[i - 1] = waiting[i]; waits_since[i - 1] = waits_since[i]; }
    waiters--;
    turns = 0;
}
static void picture_ready(surface_t *picture)
{
    if (pictures < 3 && !BEGIN_EARLY) { display_show(picture); return; } /* no room for one to wait */
    disable_interrupts();
    waits_since[waiters] = C0_COUNT();
    waiting[waiters++] = picture;
    picture_through();
    enable_interrupts();
}
#ifdef LOG_BLACK /* -DLOG_BLACK: how much of each 32 by 32 dots of every picture is quite black, for a script that looks for polygons gone */
static uint8_t black[8][128];
static unsigned long black_at[8];
static volatile unsigned blacks;
static uint16_t slits[8]; /* black one dot high, with something light over it and under it: a crack between two polygons */
static void picture_black(const surface_t *s)
{
    uint8_t *const c = black[blacks % 8];
    unsigned x, y, n = 0;
    if (s->width != 512) return;
    memset(c, 0, 128);
    for (y = 0; y < s->height && y < 256; y += 4) { const uint16_t *px = (const uint16_t *)((const uint8_t *)s->buffer + y * s->stride); for (x = 0; x < 512; x += 4) c[(y >> 5) * 16 + (x >> 5)] += (px[x] & 0xFFFE) == 0; }
#define LIGHT(p) (((p) >> 11) + ((p) >> 6 & 31) + ((p) >> 1 & 31) > 24)
    {
        static uint16_t rows3[3][128];
        for (y = 0; y < s->height && y < 256; y++) {
            const uint16_t *px = (const uint16_t *)((const uint8_t *)s->buffer + y * s->stride), *a = rows3[(y + 1) % 3], *b = rows3[(y + 2) % 3];
            uint16_t *c3 = rows3[y % 3];
            unsigned r = 0;
            for (x = 0; x < 128; x++) c3[x] = px[x * 4];
            for (x = 0; y > 1 && x < 128; x++) { r = !(b[x] & 0xFFFE) && LIGHT(a[x]) && LIGHT(c3[x]) ? r + 1 : 0; n += r == 2; }
        }
    }
    slits[blacks % 8] = (uint16_t)n;
    black_at[blacks++ % 8] = hw_frames;
}
static void black_out(void)
{
    static unsigned said;
    char line[129];
    int i;
    for (; said != blacks; said++) { for (i = 0; i < 128; i++) line[i] = (char)('0' + black[said % 8][i] * 9 / 64); line[128] = 0; debugf("black %lu %s %u\n", black_at[said % 8], line, slits[said % 8]); }
}
#else
#define picture_black(s) (void)0
#endif
static void picture_over(void *picture) { picture_painted(picture); picture_black(picture); picture_ready(picture); }
#define picture_look() rdpq_detach_cb(picture_painted, fb)
#define picture_show() rdpq_detach_cb(picture_over, fb)
/* The screen's chip, told how many lines the picture it is going to show has. The SDK has just said which (its own function is called first:
 * the last one registered is). A whole one is interlaced: that turn of the screen which has the lower lines begins one line on. One with half the
 * lines is shown entire in both turns, and in that one half a line on, mixed from the two beside it, or the picture would tremble. */
#ifdef SCREEN_TURNS
static unsigned screen_turns[8];
#endif
static uint32_t whole_lines, whole_control; /* what display_init wrote */
static void picture_lines(void)
{
    volatile uint32_t *const vi = (volatile uint32_t *)0xA4400000;
    const uint32_t px = vi[1] & 0xFFFFFF, line = vi[2] * 2;
    int k;
    turns++;
    picture_through();
#if BEGIN_EARLY
    picture_placed();
#endif
#ifdef SCREEN_TURNS /* -DSCREEN_TURNS: how many turns of the screen each picture stays; two is what the game means */
    { static uint32_t was, stays; uint32_t now = px & ~0x7FFu; if (now == was || now - was < 0x800) stays++; else { screen_turns[stays < 7 ? stays : 7]++; stays = 1; was = now; } }
#endif
    if (draw_most < 2) return;
    for (k = 0; k < 2; k++) if (draw_height(UncachedAddr((void *)(uintptr_t)(0x80000000u | (px - (uint32_t)k * line)))) != draw_most) {
        vi[1] = px - (uint32_t)k * line;
        vi[13] = whole_lines / 2 | (uint32_t)k << 25;
        if ((whole_control >> 8 & 3) == 3) vi[0] = whole_control & ~(1u << 8); /* no longer dot for dot, but mixed */
        return;
    }
    vi[13] = whole_lines; vi[0] = whole_control;
}
#endif
static void picture_close(void) { picture_topped(); picture_show(); draw_closed = 1; }
static void list_sent(void) { if (++lists == 2 && !draw_closed) picture_close(); }

/* The size the player chose (page.c names them). The big ones have twice the lines, one half in each turn of the screen, and
 * give the drawing chip 1.6 and 1.8 times as much work (docs/15): see picture_painted. */
static const resolution_t sizes[SIZES] = { { 512, SCREEN_LINES, false }, { 512, 2 * SCREEN_LINES, true }, { 640, 2 * SCREEN_LINES, true } };
/* The game's own option to move the picture sideways on the television (its options screen; every step 10 of the PSX's ticks). All the width is 2,560 of
 * them there and 640 dots here. Not over the colour burst on the left (its end: VI_BURST) nor past the end of the line, whose length is in quarters of a dot. */
static int moved_to; /* 0x260: nowhere */
static void picture_moved(void)
{
    static int first, last;
    volatile uint32_t *const h_video = (volatile uint32_t *)0xA4400024, *const burst = (volatile uint32_t *)0xA4400014, *const h_sync = (volatile uint32_t *)0xA440001C;
    int x, least = (int)((*burst >> 20 & 0x3F) + (*burst >> 8 & 0xFF)) + 2, most = (int)(*h_sync & 0xFFF) / 4 - 2;
    if (gpu_left == moved_to) return;
    if (moved_to == 0x260) first = (int)(*h_video >> 16 & 0x3FF), last = (int)(*h_video & 0x3FF);
    moved_to = gpu_left;
    x = first + (moved_to - 0x260) / 4;
    if (x < least) x = least;
    *h_video = (uint32_t)x << 16 | (uint32_t)(x + last - first < most ? x + last - first : most);
}
#ifdef R64_EUR /* its 256 lines go into the 240 of an NTSC screen: mixed, or one in sixteen would be missing */
#define UNSMOOTHED (get_tv_type() == TV_PAL ? FILTERS_DISABLED : FILTERS_RESAMPLE)
#else
#define UNSMOOTHED FILTERS_DISABLED
#endif
static int smooth_now; /* whether the screen's chip smooths them */
static void pictures_made(void)
{
    pictures = SCREEN_PICTURES;
#if BEGIN_EARLY
    places[0] = places[1] = 0;
#endif
    display_init(sizes[picture_size], DEPTH_16_BPP, (uint32_t)pictures, GAMMA_NONE, smooth ? FILTERS_RESAMPLE_ANTIALIAS : UNSMOOTHED);
#ifdef R64_EUR
    if (get_tv_type() == TV_PAL) { /* a line for each line, as on a PSX; the SDK would fit them in the 240 of the others' */
        *(volatile uint32_t *)0xA4400028 = (332 - SCREEN_LINES) << 16 | (332 + SCREEN_LINES); /* from which half line to which: PAL's middle is 332 */
        *(volatile uint32_t *)0xA4400034 = picture_size ? 0x800 : 0x400;
    }
#endif
#ifdef R64_FOUR /* the same: 216 lines where the 240 have their middle, and black around them */
    *(volatile uint32_t *)0xA4400028 = ((get_tv_type() == TV_PAL ? 332 : 274) - SCREEN_LINES) << 16 | ((get_tv_type() == TV_PAL ? 332 : 274) + SCREEN_LINES);
    *(volatile uint32_t *)0xA4400034 = picture_size ? 0x800 : 0x400;
#endif
#ifndef R64_FIRST_GAMES
    sound_rate();
    whole_lines = *(volatile uint32_t *)0xA4400034; whole_control = *(volatile uint32_t *)0xA4400000 & ~(1u << 4); /* not the "divot" that the SDK asks for with the smoothing: near an edge it takes each dot for the
    * middle one of it and its neighbours, and whatever is one dot wide (a signpost far away, snow, a spark) is an edge and disappears (docs/15) */
    *(volatile uint32_t *)0xA4400000 = whole_control;
#endif
    moved_to = 0x260; /* the screen's chip has just been set up again */
    smooth_now = smooth;
    gpu_list_sent = pictures < 3 ? list_sent : 0;
}
#ifdef OUR_PAGE
/* The place of three big pictures has to do for three as big later on, and asking for memory at a multiple of 64 takes some bytes more than it
 * then keeps: what has just been left is too small for the same again. So a little more is asked for before the first ones, next to them. */
enum { SPARE = 8192 };
static void *spare;
/* As display_init will ask for them, as many, and with something over for what else it asks for. (It was tried with two when there were already
 * three: the third stopped the program.) */
static int room_for(int size)
{
    surface_t s[SCREEN_PICTURES];
    void *const over = malloc(SPARE / 2);
    int i, all = over != 0;
    for (i = 0; i < SCREEN_PICTURES; i++) { s[i] = surface_alloc(FMT_RGBA16, sizes[size].width, sizes[size].height); all &= s[i].buffer != 0; }
    for (i = 0; i < SCREEN_PICTURES; i++) if (s[i].buffer) surface_free(&s[i]);
    free(over);
    return all;
}
/* Smoothing is only a few bits of the screen's chip, the same that display_init would write. Making the pictures again for it wanted some bytes
 * more than they had just left, and with 4 MB there are none. Written while the chip shows nothing. */
static void smoothing(void)
{
    volatile uint32_t *const control = (volatile uint32_t *)0xA4400000, *const line = (volatile uint32_t *)0xA4400010;
    uint32_t bits = smooth ? 1u << 8 /* smoothed edges */ : UNSMOOTHED == FILTERS_DISABLED ? 3u << 8 : 2u << 8;
    while ((*line & 0x3FE) > 2) { }
    whole_control = (whole_control & ~(3u << 8 | 1u << 4 | 1u << 16)) | bits;
    *control = whole_control;
    smooth_now = smooth;
}
/* What the player chose, between one picture and the next. For another size the screen goes black for a moment. */
static void pictures_change(void)
{
    int i, was = picture_size;
    draw_wait();
    draw_look(wobble, smooth);
    if (picture_wanted == was) { if (smooth != smooth_now) smoothing(); picture_wanted = -1; options_save(); return; }
    for (i = 1; i < pictures; i++) while (!display_try_get()) rspq_flush(); /* all but the one on the screen are ours: none is on its way there */
    display_close();
    free(spare);
    if (!room_for(picture_wanted)) draw_let_go(); /* the clean picture of the pause may be in the way: the corner will be black */
    picture_size = room_for(picture_wanted) ? picture_wanted : was; /* what was there before fits */
    picture_wanted = -1;
    pictures_made();
    spare = malloc(SPARE / 2); /* in what was over, so that nothing else settles there */
    draw_size(picture_size == 2 ? 5 : 4, picture_size ? 2 : 1);
    options_save();
    debugf("picture %s, frame %lu\n", size_names[picture_size], hw_frames);
}
#endif

static __attribute__((noinline, noreturn)) void run_all(void)
{
    static stdio_t out = { 0, to_debug, 0 };
    unsigned long flips = 0, frames_then = 0;
    uint32_t then;
    uint32_t t_run = 0, t_show = 0, t_sound = 0, t;
    uint16_t pad_before = 0xFFFF;
    FILE *rec, *sticks;
    int replaying;
#if defined OUR_PAGE || defined SHOW_COUNTER
    uint32_t counted = 0, count_since = 0;
#endif
#ifdef DUMP_PICTURE
    int dumped = 0;
#endif
    extern uint32_t draw_stat[6];

    debug_init_isviewer();
    hook_stdio_calls(&out);
    debugf("rewarped64: %d MB\n", get_memory_size() >> 20);
    if (dfs_init(DFS_DEFAULT_LOCATION) != DFS_ESUCCESS) { debugf("no files in the ROM\n"); for (;;) {} }
    joypad_init();
    reach_saves();
    options_load();
    splash(); /* stays there when the console lacks the memory: nothing below would work */
    /* three pictures: one on screen, one waiting for the screen's next turn, one to draw in; with two, every picture waited for that turn */
#ifndef R64_FIRST_GAMES
    draw_wide = picture_size == 2 ? 5 : 4; draw_tall = picture_size ? 2 : 1;
    register_VI_handler(picture_lines); /* before the SDK's, which is then called first */
#endif
#if defined OUR_PAGE && !defined R64_FOUR /* (there they have one size) */
    spare = malloc(SPARE);
#endif
    pictures_made();
#ifdef R64_FOUR
    shorter_programs();
#endif
    rdpq_init();
#ifdef R64_FOUR
    shorter_buffers();
#endif
    longer_queue();
#ifdef COUNT_ROOM
    { uint32_t *w; for (w = (uint32_t *)(0x80000000u + (uint32_t)get_memory_size() - 0x4000); w < (uint32_t *)__builtin_frame_address(0) - 256; w++) *w = 0x57AC57AC; }
#endif

    native_on = 1; /* our own drawing routines instead of the game's, where there are any */
    gpu_draw = draw_command;
    gpu_shadow = draw_shadow;
    gpu_silhouette = draw_silhouette;
    gpu_written = draw_written;
    draw_scenes();
    draw_look(wobble, smooth);
#ifndef NO_PREPARE
    gpu_prepare = draw_prepare;
    gpu_prepared = draw_prepared;
#endif
    sound_out();
    spu_half = 1; /* every second sample: half the mixing, and the console's output is no finer than that anyway */
    cd_open("rom:/disc.bin");
    rec = fopen("rom:/pad.rec", "rb"); /* empty unless the ROM was built with REC= */
    replaying = rec && getc(rec) != EOF; /* the counter of pictures depends on the real time: not in replays, whose pictures are compared */
    if (rec) rewind(rec);
    sticks = fopen("rom:/pad.sticks", "rb"); /* STICKS=: with it, 5 bytes a frame as the PC writes them (pad_kind, pad_sticks) */
    open_saves();
    options_save();
    guest_map();
    kernel_init();
    spu_init();
    sound_open(); /* mixed by the second processor (docs/06) */
    interp_pc = load_exe("rom:/game.exe");
#ifdef LEVEL /* go into that level file from a new game (-DLEVEL=0x23, USA; REC= one of tools/autoplay.py's), as R64_POKE in the trace */
#ifndef LEVEL_LOADER
#define LEVEL_LOADER 0x80014BC8 /* USA; Europe 0x80014C70, Japan 0x80014D20 (tools/sweep.py) */
#endif
    interp_poke[0] = LEVEL_LOADER; interp_poke[1] = 5; interp_poke[2] = LEVEL; interp_poke[3] = 1;
#endif
#ifdef R64_SNAPSHOTS /* only in a ROM built with SNAPSHOT=: the code that reads one cost the game's memory a 64 KB step */
    { /* SNAPSHOT=<file> (Makefile): start where the PC's trace left the game, and play the recording from that frame on (docs/06) */
        FILE *s = fopen("rom:/snap.bin", "rb"); /* there only with SNAPSHOT=, and compressed: asset_fopen undoes that as it reads */
        if (s) {
            fclose(s);
            s = asset_fopen("rom:/snap.bin", 0);
            snapshot_load(s);
            fclose(s);
            if (rec) fseek(rec, 2L * (long)hw_frames, SEEK_SET);
            flips = gpu_flips; frames_then = hw_frames;
            debugf("started from the snapshot at frame %lu\n", hw_frames);
        }
    }
#endif
    picture_next();
    then = get_ticks_ms();
    while (interp_pc != RETURN_TO_HOST) {
        unsigned long frame = hw_frames;
        { /* a recording plays the plain pad it was made with (-DREC_DUALPAD: the one with motors, as R64_DUALPAD in the trace) */
            int lo = rec ? getc(rec) : EOF, hi = rec ? getc(rec) : EOF;
            pad_buttons = hi == EOF ? read_pad() : (uint16_t)(lo | hi << 8);
#ifndef REC_DUALPAD
            pad_kind = hi == EOF;
#else
            pad_kind = 1;
#endif
            if (hi != EOF && sticks) { int kind = fgetc(sticks); if (kind != EOF && fread(pad_sticks, 1, 4, sticks) == 4) pad_kind = kind; }
        }
#ifdef OUR_PAGE
#ifdef PAGE_TEST /* a person's hands, for a script. 1: from a snapshot, with a recording: pause, L, down, right twice, A, down, right, down, right, B, pause.
                  * 2: from the start: to the title's menu, its third line, down, right, A, B, up, X */
        {
            static const struct { uint16_t at, button; } hands[] = {
#if defined LANGUAGES /* and there: the third line, right (the other language), B */
                { 700, 3 }, { 1000, 3 }, { 2250, 6 }, { 2280, 6 }, { 2340, 14 }, { 2430, 5 }, { 2580, 15 },
#elif defined R64_JPN /* and there, where the opening is not passed over: down through the rows, B */
                { 2200, 6 }, { 2230, 6 }, { 2330, 14 }, { 2500, 6 }, { 2620, 6 }, { 2740, 6 }, { 2860, 15 },
#elif PAGE_TEST == 2
                { 700, 3 }, { 1000, 3 }, { 2400, 6 }, { 2430, 6 }, { 2520, 14 }, { 2570, 6 }, { 2600, 5 }, { 2640, 14 }, { 2760, 15 }, { 2820, 4 }, { 2880, 14 },
#else
                { 60, 3 }, { 150, 10 }, { 165, 6 }, { 180, 5 }, { 200, 5 }, { 220, 14 }, { 320, 6 }, { 340, 5 }, { 400, 6 }, { 420, 5 }, { 480, 15 }, { 560, 3 },
#endif
            };
            static unsigned long began;
            unsigned i;
#ifndef PAGE_FROM /* with a recording from the start: the frame at which the hands take over */
#define PAGE_FROM 0
#endif
            page_on = PAGE_TEST == 2 || hw_frames >= PAGE_FROM;
            if (!began && PAGE_TEST != 2 && page_on) began = hw_frames;
            if (page_on) pad_buttons = 0xFFFF;
            if (page_on) for (i = 0; i < sizeof hands / sizeof *hands; i++) if (hw_frames - began - hands[i].at < 5) pad_buttons &= (uint16_t)~(1u << hands[i].button);
        }
#else
#ifdef SHOW_PAGE /* over a recording too, to look at it: one that pauses and presses L */
        page_on = 1;
#else
        page_on = !replaying;
#endif
#endif
        if (page_on) pad_buttons = options_pad(pad_buttons);
#endif
        { /* for a script: what the game is being told, and from which frame on. tools/padlog.py turns these
           * lines into a recording that the PC and this ROM play again exactly (a person's game, to look at again) */
            static uint8_t was[7];
            uint8_t now[7] = { (uint8_t)pad_buttons, (uint8_t)(pad_buttons >> 8), (uint8_t)pad_kind, pad_sticks[0], pad_sticks[1], pad_sticks[2], pad_sticks[3] };
            if (memcmp(was, now, sizeof now) || !frame) {
                memcpy(was, now, sizeof now);
                debugf("pad %04X from frame %lu, kind %u, sticks %u %u %u %u\n", pad_before = pad_buttons, frame, now[2], now[3], now[4], now[5], now[6]);
            }
        }
#if defined LEVEL && defined R64_FIRST_GAMES /* (in the third game n_level_entered.c looks) */
        interp_compiled = !interp_poke[0]; /* the place is waited for in the interpreter */
#endif
#ifdef LOG_BLACK
        black_out();
#endif
        interp_stop = 0;
        t = C0_COUNT();
#ifdef R64_POOL
        guest_picture();
#endif
        while (hw_frames == frame && interp_pc != RETURN_TO_HOST) interp_run(interp_pc, ~0ull);
        t_run += C0_COUNT() - t;
        vibrate();
        t = C0_COUNT();
        /* The frame's sound. While the game runs slower than the real thing there is not enough of it,
         * and it comes out in bursts with silence between: nothing to do about that but run faster. */
        sound_frame();
        t_sound += C0_COUNT() - t;
        t = C0_COUNT();
        picture_moved();
        if (gpu_flips != flips) { /* the game shows the buffer it has just drawn: so do we */
            flips = gpu_flips;
#if defined OUR_PAGE || defined SHOW_COUNTER /* the original has none. The pictures then depend on real time, so a replay's cannot be compared */
            { /* pictures shown in the last second, in the corner */
                uint32_t ms = get_ticks_ms();
                counted++;
                if (ms - count_since >= 1000) { per_second = counted * 1000 / (ms - count_since); counted = 0; count_since = ms; }
            }
#endif
#ifdef DUMP_PICTURE /* -DDUMP_COUNT=<n>: that many pictures in a row from that frame on, to see something that moves; -DDUMP_STEP=<frames>: one every so many, to go through a whole level */
#ifndef DUMP_COUNT
#define DUMP_COUNT 1
#endif
#ifndef DUMP_STEP
#define DUMP_STEP 0
#endif
#ifndef DUMP_TOGETHER /* -DDUMP_TOGETHER=2: with a step, so many in a row each time: for what comes and goes */
#define DUMP_TOGETHER 1
#endif
#ifdef DUMP_LIST /* -DDUMP_LIST=100,110,500,504: those from 100 to 110 and from 500 to 504 (with -DDUMP_PICTURE=0) */
            static const unsigned short asked[] = { DUMP_LIST };
            int dump = 0;
            (void)dumped;
            for (unsigned k = 0; k < sizeof asked / sizeof *asked; k += 2) dump |= hw_frames >= asked[k] && hw_frames <= asked[k + 1];
#else
            int dump = hw_frames >= DUMP_PICTURE + dumped / DUMP_TOGETHER * DUMP_STEP && dumped < DUMP_COUNT;
#endif
#else
            int dump = 0;
#endif
            lists = 0;
            if (!draw_closed) picture_topped();
            if ((SUMS && replaying && flips % 30 == 0) || dump) { /* (-DSUMS=1, and never in a person's game: it takes 20 ms, and with two pictures the game does not make up for them: docs/14) now and then, look at what was drawn: lit pixels, for a script that cannot see the screen */
                const uint16_t *px = fb->buffer;
                unsigned lit = 0, i;
                uint32_t sum = 0; /* and a sum of all of it, to tell two builds' pictures apart */
                if (!draw_closed) picture_look();
                draw_wait();
                for (i = fb->height == 240 ? 12u * (unsigned)(fb->stride / 2) : 0; i < (unsigned)(fb->stride / 2 * (fb->height == 240 ? 228 : fb->height)); i++) { /* the game's 216 lines */ lit += (px[i] & 0xFFFE) != 0; sum = (sum ^ (px[i] & 0xFFFE)) * 16777619u; }
                debugf("picture %lu: %u of %u pixels lit, sum %08lX, frame %lu\n", flips, lit, (unsigned)(fb->width * fb->height), (unsigned long)sum, hw_frames);
#ifdef DUMP_PICTURE /* that picture as text on the debug channel, for a script to turn into an image: -DDUMP_PICTURE=420 */
                if (dump) { /* the first pictures from that frame on, each after a line that says which */
                    unsigned x, y;
                    dumped++;
                    debugf("dump picture %lu, frame %lu\n", flips, hw_frames);
#ifndef DUMP_HOLD /* -DDUMP_HOLD=<ms>: no text, the picture stays that long on the screen for whoever photographs the window: what the video chip does to the edges is only there */
                    for (y = 0; y < fb->height; y++) {
                        static char line[640 * 4 + 1];
                        for (x = 0; x < fb->width; x++) sprintf(line + x * 4, "%04X", px[y * (fb->stride / 2) + x]);
                        debugf("px %s\n", line);
                    }
#else
                    (void)x; (void)y;
#endif
                }
#endif
                if (!draw_closed) picture_ready(fb);
#if defined DUMP_PICTURE && defined DUMP_HOLD
                if (dump) { uint32_t from; wait_ms(200); debugf("held\n"); from = get_ticks_ms(); while (get_ticks_ms() - from < DUMP_HOLD) {} debugf("let go\n"); }
#endif
            } else if (!draw_closed) picture_show();
#ifdef R64_POOL
            { static uint32_t run_then; uint32_t ran = t_run - run_then; for (; ran < 22 * 46875 && guest_idle(); ran += 4 * 46875) {} run_then = t_run; }
#endif
#if defined PACK_AHEAD || defined R64_POOL
            { /* what is left of this picture's two frames, with something kept back for showing it and for the next one's start */
                static uint32_t then;
                const uint32_t work = t_run + t_sound, much = work - then, all = 28 * 46875;
                const uint32_t left = much >= all ? 0 : all - much > 12 * 46875 ? 12 * 46875 : all - much;
#ifdef PACK_AHEAD
                pack_ahead(left);
#else
                pack_lists_ahead(left);
#endif
                then = work;
            }
#endif
#ifdef OUR_PAGE
            if (picture_wanted >= 0) pictures_change();
#endif
            picture_next();
        }
        t_show += C0_COUNT() - t;
#ifdef FRAME_TIMES /* -DFRAME_TIMES=<n>: how long each of the first n frames took, in tenths of a millisecond, printed when they are over: one line of a second hides a halt among its good frames */
        {
            static uint16_t took[FRAME_TIMES][4]; /* the game, sound, showing, all of it; the top bit of the last: with a new picture */
            static uint32_t since, shown, first, i;
            uint32_t now = C0_COUNT();
            static uint32_t run_0, sound_0, show_0;
            if (hw_frames % 60 == 1) run_0 = sound_0 = show_0 = 0;
            if (!i) first = hw_frames;
            if (i < FRAME_TIMES) {
                took[i][0] = (uint16_t)((t_run - run_0) / 4688); took[i][1] = (uint16_t)((t_sound - sound_0) / 4688); took[i][2] = (uint16_t)((t_show - show_0) / 4688);
                took[i][3] = (uint16_t)((now - since) / 4688 | (flips != shown ? 0x8000 : 0));
            }
            run_0 = t_run; sound_0 = t_sound; show_0 = t_show; shown = flips;
            debugf("frame %lu: over\n", hw_frames); /* cachetrace starts and ends its reports at such lines: any stretch, then, not only whole seconds */
            since = C0_COUNT();
            if (i++ == FRAME_TIMES) { for (i = 0; i < FRAME_TIMES; i++) debugf("took %lu: %u, game %u, sound %u, showing %u%s\n", (unsigned long)(first + i), took[i][3] & 0x7FFF, took[i][0], took[i][1], took[i][2], took[i][3] & 0x8000 ? ", picture" : ""); i++; }
        }
#endif
#ifdef LOG_FRAMES /* -DLOG_FRAMES: what each frame took, in tenths of a millisecond, and how many pieces of sound are left; and a line for each silence */
        {
            static uint32_t run, sound, show, from, silent;
            const uint32_t now = C0_COUNT();
#define SINCE(now, then) (unsigned)(((now) < (then) ? (now) : (now) - (then)) / 4688)
            debugf("took %lu: %u, game %u, sound %u, showing %u (waiting %u); sound kept %d of %d, picture %lu\n", hw_frames, (unsigned)((now - from) / 4688), SINCE(t_run, run), SINCE(t_sound, sound), SINCE(t_show, show), (unsigned)(picture_waited / 4688), sound_has(), sound_keeps, gpu_flips);
            if (sound_silent != silent) debugf("silence %u until frame %lu: %u\n", sound_dry, hw_frames, (unsigned)((sound_silent - silent) / 4688));
            run = t_run; sound = t_sound; show = t_show; from = now; silent = sound_silent; picture_waited = 0;
        }
#endif
        if (hw_frames % 60 == 0) { /* how fast, and a state number to compare with the PC (trace with R64_NODRAW=1) */
            uint32_t now = get_ticks_ms();
            debugf("frame %lu: %lu ms for 60 frames (%lu per second, %d needed); pictures %lu\n", hw_frames, (unsigned long)(now - then),
                   (hw_frames - frames_then) * 1000ul / (unsigned long)(now - then ? now - then : 1), hw_pal ? 50 : 60, flips);
            /* where the time went (ms): everything the game ran, of which drawing commands; waiting to show the picture */
            debugf("  ms: game %lu (drawing %lu), sound %lu, showing %lu; primitives %lu, tiles converted %lu, loaded %lu, mode changes %lu\n",
                   (unsigned long)(t_run / 46875), (unsigned long)(draw_stat[0] / 46875), (unsigned long)(t_sound / 46875), (unsigned long)(t_show / 46875),
                   (unsigned long)draw_stat[1], (unsigned long)draw_stat[2], (unsigned long)draw_stat[3], (unsigned long)draw_stat[4]);
#ifdef LOG_TILES
            { extern unsigned tiles_waited[2], tiles_again; debugf("  tiles: %u waits, %u times none even so, %lu polygons without theirs, %u made again for one\n", tiles_waited[0], tiles_waited[1], (unsigned long)draw_stat[5], tiles_again); tiles_again = 0; tiles_waited[0] = tiles_waited[1] = 0; }
#endif
#ifdef PROFILE
            for (unsigned at = 0; at < sizeof prof_at / sizeof *prof_at; at++) {
                int i, k;
                if (hw_frames == prof_at[at]) { /* only now: the timer costs speed */
                    if (!prof) {
#ifdef R64_FOUR
                        static uint8_t room[PROF_N]; /* the heap is in pieces by then */
                        prof = room;
#else
                        prof = calloc(PROF_N, 1);
                        prof_rsp = calloc(6, sizeof *prof_rsp);
                        if (!prof_rsp) fatal("no memory for the profile");
#endif
                        if (!prof) fatal("no memory for the profile");
                        timer_init(); new_timer(TIMER_TICKS(397), TF_CONTINUOUS, prof_tick);
                    }
                    memset(prof, 0, PROF_N); memset(prof_more, 0, sizeof prof_more); prof_n = prof_rsp_n = prof_rdp_n = prof_wait_n = prof_wait_idle = 0;
                    prof_on = 1;
                }
                if (hw_frames != prof_at[at] + 60) continue;
                prof_on = 0;
                debugf("profile from frame %u\n", prof_at[at]);
                for (i = 0; i < 512; i++) if (prof_more[i].n) debugf("prof %08lX %u\n", 0x80000400ul + (unsigned long)prof_more[i].at * 32, prof_more[i].n + 255);
                for (i = 0; i < PROF_N; i++) if (prof[i] && prof[i] < 255) debugf("prof %08lX %u\n", 0x80000400ul + (unsigned long)i * 32, prof[i]);
                debugf("prof: %lu looks, the RSP running in %lu, the RDP in %lu\n", (unsigned long)prof_n, (unsigned long)prof_rsp_n, (unsigned long)prof_rdp_n);
                debugf("prof: waiting for the queue in %lu, the RSP stopped in %lu of those\n", (unsigned long)prof_wait_n, (unsigned long)prof_wait_idle);
                for (k = 0; prof_rsp && k < 6; k++) for (i = 0; i < 1024; i++) if (prof_rsp[k][i]) debugf("rsp %08lX %03X %u\n", (unsigned long)prof_first[k], i * 4, prof_rsp[k][i]);
            }
#endif
            /* sound, for a script that cannot hear: samples made, how many the output took, the loudest (of 32767), stretches there was no room for */
            debugf("  sound: %u samples made, %u taken, loudest %d; list entries lost so far %lu, voices let go unheard %lu; silences so far %u, %lu ms\n", sound_made, sound_taken, sound_peak, spu_list_lost, spu_unborn, sound_dry, (unsigned long)(sound_silent / 46875));
#ifdef SOUND_CART /* all but the first should be 0 or nearly, and the last two always */
            { static uint32_t before; debugf("  recordings: %lu lines from the cartridge, %u lists a frame late, %u waited for; bytes not known so far %lu, lines with no room %lu\n", (unsigned long)(sound_fetched() - before), sound_late, sound_stood, spu_unheard, spu_crowded); before = sound_fetched(); sound_late = sound_stood = 0; }
#endif
            { extern uint32_t pack_built, pack_ticks; debugf("  pages unpacked: %lu in %lu ms\n", (unsigned long)pack_built, (unsigned long)(pack_ticks / 46875)); pack_built = pack_ticks = 0; }
#ifdef SCREEN_TURNS
            debugf("  turns of the screen a picture stays: 1: %u, 2: %u, 3: %u, 4: %u, 5: %u, 6: %u, more: %u\n", screen_turns[1], screen_turns[2], screen_turns[3], screen_turns[4], screen_turns[5], screen_turns[6], screen_turns[7]);
            debugf("  each waited %u ms to be shown; sound kept: %d pieces of %d\n", held_n ? held_ms / held_n : 0, sound_has(), sound_keeps); held_ms = held_n = 0;
            memset(screen_turns, 0, sizeof screen_turns);
#endif
#ifdef PACK_AHEAD
            debugf("  pages asked for so far: %lu were here already, %lu not\n", (unsigned long)pack_found, (unsigned long)pack_missed);
#endif
#ifdef TEXTURE_CART
#ifdef R64_POOL
            { extern unsigned lists_made, lists_used; debugf("  lists of polygons ahead of time: %u made, %u parts taken from them\n", lists_made, lists_used); lists_made = lists_used = 0; }
#endif
            debugf("  textures: %u blocks and %u pieces of palettes from the cartridge in %lu ms; pages not known so far %u, blocks in memory %u\n", tex_blocks, tex_pieces, (unsigned long)(tex_ticks / 46875), tex_unknown, tex_own); tex_blocks = tex_pieces = tex_ticks = 0;
#endif
            debugf("  memory accesses done the long way: %lu\n", guest_faults); /* (guest.c) many: some function talks to the hardware and the translator did not see it */
#ifdef COUNT_ROOM
            { const uint32_t *w = (const uint32_t *)(0x80000000u + (uint32_t)get_memory_size() - 0x4000); int n = 0; for (; *w == 0x57AC57AC; w++) n += 4; debugf("  stack never used: %d of its last 16,384 bytes\n", n); }
            { extern unsigned room_used[3]; debugf("  room used: %u small tiles, %u big, %u triangles of the commands\n", room_used[0], room_used[1], room_used[2]); memset(room_used, 0, sizeof room_used); }
            { void objects_count(void); objects_count(); }
            { extern unsigned kinds_used[7]; debugf("  kinds: %u units; %u %u %u %u %u %u\n", kinds_used[6], kinds_used[0], kinds_used[1], kinds_used[2], kinds_used[3], kinds_used[4], kinds_used[5]); memset(kinds_used, 0, 7 * sizeof *kinds_used); }
#endif
#ifndef R64_FIRST_GAMES
            if (draw_most > 1) { debugf("  pictures with half the lines: %lu; a whole one is %d sixteenths of the work\n", chip_halves, chip_ratio); chip_halves = 0; }
#endif
            { heap_stats_t h; sys_get_heap_stats(&h); debugf("  memory left: %d KB\n", (h.total - h.used) >> 10); }
#ifdef R64_POOL
            {
                static uint32_t b, w, o, t, own;
                debugf("  the game's memory: %lu pieces there (at most %lu), %lu to stay; %lu brought (%lu of the program), %lu sent away, %lu opened, %lu ms; words apart: %lu KB (at most %lu), %lu pieces ahead of time\n", guest_pieces, guest_most, guest_stays,
                       guest_brought - b, guest_own - own, guest_away - w, guest_opened - o, (guest_ticks - t) / 46875, guest_apart / 16, guest_apart_most / 16, guest_tidied);
                b = guest_brought; own = guest_own; w = guest_away; o = guest_opened; t = guest_ticks;
#ifdef COUNT_REFILLS
                { void guest_refills_say(void); guest_refills_say(); }
#endif
            }
#elif defined R64_PIECES
            debugf("  the program's memory: %lu pieces of 4 KB there, at most %lu written, %lu brought so far\n", guest_pieces, guest_most, guest_brought);
#endif
            guest_faults = 0;
            if (reopened) debugf("  pictures drawn on after they were shown: %d\n", reopened);
            reopened = 0;
            sound_made = sound_taken = 0; sound_peak = 0;
#ifdef SHOW_STATE /* to compare two builds: -DSHOW_STATE */
            { uint64_t h = state_hash(); debugf("  state %08lX%08lX\n", (unsigned long)(h >> 32), (unsigned long)h); }
#endif
            t_run = t_show = t_sound = 0;
            memset(draw_stat, 0, sizeof draw_stat);
            then = now; frames_then = hw_frames;
        }
    }
    for (;;) {}
}

/* Our stack starts at the top of memory and the game's at the top of its own, which begins at a multiple of 8 KB: in
 * the data cache, of that size, the busy ends of both were in the same places, and each pushed the other out. Ours
 * goes down a little, to places of the cache that have less to do (docs/06, "Two stacks in one place"). */
int main(void)
{
    volatile uint8_t room[0x480 + 16];
    room[0] = 0;
    run_all();
}
