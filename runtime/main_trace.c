/* Boot trace: loads a PS-X EXE, runs it in the interpreter for a number of
 * instructions and reports how far it got and what it asked for.
 *
 * Usage: trace <PS-X EXE> <disc image .bin> [millions of instructions, default 50] [input recording]
 *
 * The input recording is what rewarped.exe writes to build/pc/input.rec: the 16 button
 * bits of every video frame. Nothing here depends on real time, so replaying a
 * recording repeats a played session exactly. */
#if defined __linux__ && defined __x86_64__ /* for R64_TOUCHED */
#define _GNU_SOURCE
#include <signal.h>
#include <ucontext.h>
#include <sys/mman.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "spu_list.h"
#include "scene_ref.h"
#include "trace_pool.h"
#include "trace_work.h"

static uint32_t fuzz_unit = ~0u, fuzz_home; /* the piece of level-file code under test, and where it was put */
static uint8_t original[RAM_SIZE]; /* memory as the executable was loaded, to see at the end whether it changed its own code */

/* Translated code is fixed: a program that rewrites its own instructions would go unnoticed by it.
 * Reported on the way out, also when the run ends in an error. */
static void overwritten(void)
{
    uint32_t i, changed = 0;
    for (i = 0; i < recomp_words; i++)
        changed += recomp_map[i] && memcmp(MEM_AT(recomp_base + 4 * i), original + ((recomp_base + 4 * i) & (RAM_SIZE - 1)), 4);
    if (fuzz_unit != ~0u) /* a piece of level code is checked when entered, not while it runs */
        changed += memcmp(MEM_AT(fuzz_home), level_units[fuzz_unit].words, level_units[fuzz_unit].count * 4) != 0;
    printf("translated instructions overwritten by the program: %u\n", changed);
    if (interp_cover) { /* which instructions ran: also worth having from a run that ended in an error */
        FILE *f = fopen(getenv("R64_COVER"), "wb");
        if (f) { fwrite(interp_cover, 1, RAM_SIZE / 4, f); fclose(f); }
    }
}

/* R64_FUZZ on level code: a value that its comparisons may be about: one of the piece's own numbers, or next to it. */
static uint32_t likely(uint32_t *seed, const uint32_t *w, uint32_t n)
{
    uint32_t x = *seed, k, v;
#define NEXT (x ^= x << 13, x ^= x >> 17, x ^= x << 5)
    k = NEXT;
    if (k % 8 == 0) v = 0u - 0x100u;
    else if (k % 8 < 3) v = k >> 8 & 0xFF;
    else if (k % 8 == 3) v = NEXT;
    else {
        k = NEXT % (n - 1); v = (uint32_t)(int16_t)w[k];
        if (w[k] >> 26 == 15) v = w[k] << 16 | (w[k + 1] >> 26 == 13 ? w[k + 1] & 0xFFFF : 0);
        k = NEXT % 8; v += (k == 0) - (k == 1);
    }
    *seed = x;
#undef NEXT
    return v;
}

/* The game's function `at` called with the arguments `a` where the USA disc's main loop has just dealt with a change of level and
 * has nothing half done: at 80012CBC, which it calls next every picture. That place is walked to in the interpreter. The call
 * begins here and goes on in the frames that follow; call_over puts the registers back when it returns. */
static Cpu call_was;
static int calling;
static uint32_t call_back; /* and where the main loop was */

static uint64_t call_between(uint32_t at, const uint32_t *a)
{
    const uint32_t NEXT = getenv("R64_BETWEEN") ? (uint32_t)strtoul(getenv("R64_BETWEEN"), 0, 16) : 0x80012CBCu; /* where that is on another disc */
    const int natives = native_on, compiled = interp_compiled;
    uint64_t n = 0;
    if (calling) { printf("frame %lu: another call is not over\n", hw_frames); return 0; }
    native_on = interp_compiled = 0;
    while (interp_pc != NEXT && n < 20000000) { interp_stop = 0; n += interp_run(interp_pc, 1); }
    native_on = natives; interp_compiled = compiled;
    if (interp_pc != NEXT) { printf("frame %lu: the main loop did not come\n", hw_frames); return n; }
    interp_flush_load();
    call_was = cpu;
    calling = 1;
    memcpy(&cpu.r[A0], a, 4 * sizeof *a);
    for (int k = 4; k < 8; k++) mem_w32(cpu.r[SP] + 4 * (uint32_t)k, a[k]); /* there the main loop puts its own at each call */
    cpu.r[RA] = RETURN_TO_HOST;
    call_back = NEXT;
    interp_pc = at;
    return n;
}

static void call_over(void)
{
    if (!calling || interp_pc != RETURN_TO_HOST) return;
    memcpy(cpu.r, call_was.r, sizeof cpu.r); cpu.hi = call_was.hi; cpu.lo = call_was.lo;
    interp_pc = call_back;
    calling = 0;
}

#if defined __linux__ && defined __x86_64__
/* R64_TOUCHED=<from>,<step>: from that frame on, which 4 KB of the game's 2 MB are read or written in each stretch of that
 * many frames. The host's own protection says so: all of it is closed, and the first access to each piece ends in a
 * signal that opens it. One character a piece: r read, w written, b read and then written, . neither. And the level
 * pages' places (n_page_slots.c): state, references and page of each. tools/touched.py adds it up (docs/14). */
enum { PIECES = RAM_SIZE >> 12 };
static char touched[PIECES + 1];
/* R64_READERS=<first>,<last> (hex, with the other): in that stretch every access is noted, not only the first to a piece, and
 * each pair of address and place in this program is printed once (addr2line -f -e build/pc/trace <place>). The piece is
 * opened for one instruction, which the processor's step by step says when it is over. */
static uint32_t readers_from, readers_to, opened;
extern char __executable_start[];
static void touch_again(int sig, siginfo_t *info, void *context)
{
    (void)sig; (void)info;
    ((ucontext_t *)context)->uc_mcontext.gregs[REG_EFL] &= ~0x100;
    mprotect(ram + opened, 4096, PROT_NONE);
}
static void reader(uint32_t a, uint32_t from)
{
    static uint32_t seen[0x40000][2];
    uint32_t k = (a * 2654435761u ^ from * 40503u) & 0x3FFFF;
    while (seen[k][1] && (seen[k][0] != a || seen[k][1] != from)) k = (k + 1) & 0x3FFFF;
    if (seen[k][1]) return;
    seen[k][0] = a; seen[k][1] = from;
    printf("reader %08X by %X\n", 0x80000000u + a, from);
}
static void touch(int sig, siginfo_t *info, void *context)
{
    size_t at = (size_t)((uint8_t *)info->si_addr - ram) >> 12;
    int write = ((ucontext_t *)context)->uc_mcontext.gregs[REG_ERR] >> 1 & 1;
    if ((uint8_t *)info->si_addr < ram || at >= PIECES) { signal(sig, SIG_DFL); return; } /* a real mistake: again, and this time it ends */
    touched[at] = !write ? 'r' : touched[at] == 'r' ? 'b' : 'w';
    if (at << 12 >= readers_from && at << 12 < readers_to) {
        reader((uint32_t)((uint8_t *)info->si_addr - ram), (uint32_t)((char *)((ucontext_t *)context)->uc_mcontext.gregs[REG_RIP] - __executable_start));
        opened = (uint32_t)at << 12;
        mprotect(ram + opened, 4096, PROT_READ | PROT_WRITE);
        ((ucontext_t *)context)->uc_mcontext.gregs[REG_EFL] |= 0x100;
        return;
    }
    mprotect(ram + (at << 12), 4096, write ? PROT_READ | PROT_WRITE : PROT_READ);
}
static void touch_step(void) /* before each frame */
{
    static unsigned long from, step;
    static int on;
    if (!step && sscanf(getenv("R64_TOUCHED"), "%lu,%lu", &from, &step) != 2) step = 60;
    if (hw_frames < from || (hw_frames - from) % step) return;
    if (on) {
        uint32_t i, m = 0x80061030u, words = 0, moved = 0;
        mprotect(ram, RAM_SIZE, PROT_READ | PROT_WRITE);
        printf("touched %lu level %X %s\nslots %08X", hw_frames, (unsigned)mem_r32(0x80060ABCu), touched, (unsigned)mem_r32(m + 0x2C));
        for (i = 0; i < mem_r32(m + 0x28) && i < 32; i++) {
            printf(" %X,%d,%d,%X", (unsigned)mem_r16(m + i * 0x2C + 0x30), (int8_t)mem_r8(m + i * 0x2C + 0x3B), (int8_t)mem_r8(m + i * 0x2C + 0x3A), (unsigned)mem_r32(m + i * 0x2C + 0x40));
            if (step >= 60 && mem_r16(m + i * 0x2C + 0x30) == 0x14) { /* and which of its sixteen pieces are not as on the disc any more: addresses made, or something written */
                uint32_t to = mem_r32(m + 0x2C) + i * 0x10000, lba = mem_r32(0x80061050u) + (mem_r32(m + i * 0x2C + 0x40) >> 1) * 32, k, other = 0;
                static uint8_t raw[2352];
                for (k = 0; k < 32; k++) {
                    const uint8_t *was = disc_data(lba + k, raw);
                    uint32_t j;
                    for (j = 0; j < 2048; j += 4) if (le_r32(was + j) != mem_r32(to + k * 2048 + j)) { other |= 1u << k / 2; words++; if (mem_r32(to + k * 2048 + j) - to < 0x10000) moved++; }
                }
                printf(",%X", (unsigned)other);
            }
        }
        if (step >= 60) printf("\nnot as on the disc: %u words, of which %u are addresses in their own page", (unsigned)words, (unsigned)moved);
        printf("\n");
    } else {
        struct sigaction a = { 0 };
        a.sa_sigaction = touch; a.sa_flags = SA_SIGINFO | SA_NODEFER;
        sigaction(SIGSEGV, &a, 0);
        a.sa_sigaction = touch_again;
        sigaction(SIGTRAP, &a, 0);
        if (getenv("R64_READERS")) { sscanf(getenv("R64_READERS"), "%x,%x", &readers_from, &readers_to); readers_from &= RAM_SIZE - 1; readers_to &= RAM_SIZE - 1; }
        on = 1;
    }
    memset(touched, '.', PIECES);
    mprotect(ram, RAM_SIZE, PROT_NONE);
}
#endif

/* R64_HELD=<file>: a line for each frame: its number, the level, and of the level pages' places how many hold a page, how many
 * of those are of textures or sound (which on the N64 have only their head in memory), and how many pieces of 4 KB
 * the places need if free ones need none, those only their first, and the others up to where their last entry ends (docs/14). */
static void held_step(void)
{
    static FILE *out;
    uint32_t i, m = 0x80061030u, n = mem_r32(m + 0x28), to = mem_r32(m + 0x2C), pages = 0, heads = 0, pieces = 0;
    if (!out && !(out = fopen(getenv("R64_HELD"), "w"))) fatal("cannot write R64_HELD");
    if (n > 32 || to % 4 || to >> 24 != 0x80) return;
    for (i = 0; i < n; i++) {
        uint32_t p = to + i * 0x10000, h, entries, end = 0x10000;
        if (mem_r16(m + i * 0x2C + 0x30) == 1) continue;
        pages++;
        h = mem_r32(p); entries = mem_r32(p + 8);
        if ((h & 0xFFFF) == 0x1234 && (h >> 16 == 1 || (h >> 16 >= 3 && h >> 16 <= 5))) { heads++; end = 2048; }
        else if ((h & 0xFFFF) == 0x1234 && entries < 1024) { end = mem_r32(p + 16 + entries * 4); if (end > 0x10000) end -= p; if (end > 0x10000) end = 0x10000; }
        pieces += ((p & 4095) + end + 4095) / 4096;
    }
    fprintf(out, "%lu %X %u %u %u\n", hw_frames, (unsigned)mem_r32(0x80060ABCu), (unsigned)pages, (unsigned)heads, (unsigned)pieces);
}

int main(int argc, char **argv)
{
    uint64_t budget, n = 0;
    unsigned long check_from = 0;
    SoundList *list = 0;
    int list_most = 0;
    FILE *rec = 0, *sticks = 0, *wav = getenv("R64_WAV") ? fopen(getenv("R64_WAV"), "wb") : 0; /* raw 44100 Hz stereo, 16 bits */
    uint32_t pc;

    if (argc < 3) {
        printf("usage: trace <PS-X EXE> <disc image .bin> [millions of instructions]\n");
        return 2;
    }
    cd_open(argv[2]);
    if (getenv("R64_UNITS")) sscanf(getenv("R64_UNITS"), "%lu,%lu", &units_from, &units_to); /* see interp.c */
    card_open(getenv("R64_CARD")); /* by default a fresh card that is never saved */
    kernel_init();
    spu_init();
    pc = load_exe(argv[1]);
    memcpy(original, ram, RAM_SIZE);
    atexit(overwritten);
    budget = (argc > 3 ? strtoull(argv[3], 0, 10) : 50) * 1000000;

    interp_compiled = !getenv("R64_INTERPRET");
    interp_check_delay = getenv("R64_LOADDELAY") != 0; /* needs R64_INTERPRET too */ /* set it to run the reference: everything interpreted */
    if (getenv("R64_POKE")) /* R64_POKE=address,register,value,visits to skip (hex): how the tests enter levels nobody played to */
        sscanf(getenv("R64_POKE"), "%x,%x,%x,%x", &interp_poke[0], &interp_poke[1], &interp_poke[2], &interp_poke[3]);
    if (getenv("R64_STORES")) interp_watch = (uint32_t)strtoul(getenv("R64_STORES"), 0, 16); /* with R64_INTERPRET: who writes this word */
    if (getenv("R64_COVER")) interp_cover = calloc(RAM_SIZE / 4, 1); /* with R64_INTERPRET: which instructions ever ran */
    if (getenv("R64_PROFILE")) interp_profile = calloc(2 * 0x80000, sizeof *interp_profile); /* what the interpreter ran: counts, then words */
    if (argc > 4 && !(rec = fopen(argv[4], "rb"))) fatal("cannot open %s", argv[4]);
    interp_pc = pc;
    pad_kind = getenv("R64_DUALPAD") != NULL; /* the controller with two motors and sticks (centred); without it the plain one, as in the recordings */
    if (getenv("R64_STICKS") && !(sticks = fopen(getenv("R64_STICKS"), "rb"))) fatal("cannot open %s", getenv("R64_STICKS")); /* what the window writes next to a recording: 5 bytes a frame, pad_kind and pad_sticks */
    pad_log = getenv("R64_PADLOG") != NULL;
    gpu_nodraw = getenv("R64_NODRAW") != NULL;
    spu_mute = getenv("R64_MUTE") != NULL;
    spu_half = getenv("R64_HALF") != NULL; /* every second sample, as the N64 asks for */
    if (getenv("R64_CDDELAY")) cd_sector_delay = atoi(getenv("R64_CDDELAY"));
    cd_direct = getenv("R64_CD") && !strcmp(getenv("R64_CD"), "direct"); /* the CD library's calls done without the drive, as on the N64 (n_cd.c) */
    hw_direct = getenv("R64_HW") && !strcmp(getenv("R64_HW"), "direct"); /* the pad library and timer-2 callback done directly (n_hw.c) */
    if (getenv("R64_LIST")) spu_list_start(list = malloc(sizeof *list)); /* mixed from lists, the way the N64's second processor does it */
    spu_slow = getenv("R64_SPUSLOW") != NULL; /* sound sample by sample always: to compare its output with the quick road's */
    if (getenv("R64_NATIVE") && *getenv("R64_NATIVE")) { native_on = 1; native_check = !strcmp(getenv("R64_NATIVE"), "check"); native_check_levels = !strcmp(getenv("R64_NATIVE"), "levels"); if (!strcmp(getenv("R64_NATIVE"), "scene") || !strcmp(getenv("R64_NATIVE"), "objects")) scene_reference(getenv("R64_NATIVE")[0] == 'o'); } /* our own drawing routines; "check" compares them with the game's at every call, "levels" only those of the level files (much quicker), "scene" takes the scenery as a list, the way the N64 does, "objects" the objects too */
    if (getenv("R64_WORK")) work_open(); /* R64_WORK=<frames>: how much work each stretch of that many is (trace_work.c, docs/06) */
    interp_skip_wait = !getenv("R64_NOSKIP"); /* R64_NOSKIP: run the wait-for-frame loop turn by turn */
    if (getenv("R64_FUZZ")) { /* R64_FUZZ=function,seed (hex): call one function of the executable in a made-up situation.
        * Nothing sensible happens, and that is the point: whatever happens must happen the same in both engines.
        * It reaches code that no played session gets to. tools/fuzz.py runs it for every function. */
        uint32_t seed = 1, size, a, x, i, unit = ~0u, home = 0, stop = 0;
        FILE *f = fopen(argv[1], "rb");
        sscanf(getenv("R64_FUZZ"), "%x,%x,%x,%x,%x", &interp_pc, &seed, &unit, &home, &stop);
        if (stop) hw_first_vblank(stop); /* fifth value: stop after about that many instructions, before nonsense has time to do damage */
        fseek(f, 0x1C, SEEK_SET);
        if (fread(&size, 4, 1, f) != 1) fatal("cannot read %s", argv[1]);
        fclose(f);
        x = seed * 2654435761u + 1;
#define NEXT (x ^= x << 13, x ^= x >> 17, x ^= x << 5)
        /* Values a program would plausibly hold: small numbers, pointers to memory, now and then anything. */
#define VALUE (NEXT % 8 < 4 ? NEXT % 256 : x % 8 < 7 ? 0x80080000u + (NEXT % 0x160000 & ~3u) : NEXT)
        /* Odd seeds also fill the program's own variables (which start as zeros); the code and its tables stay. */
        for (a = seed & 1 ? 0x80010000u + size : 0x80080000u; a < 0x801F0000u; a += 4) mem_w32(a, VALUE);
        for (i = 1; i < 32; i++) cpu.r[i] = VALUE;
        if (unit != ~0u) /* R64_FUZZ=address,seed,piece,where: first put that piece of level-file code in memory */
            memcpy(MEM_AT(fuzz_home = home), level_units[fuzz_unit = unit].words, level_units[unit].count * 4);
        if (seed & 4) { /* seeds 4-7: interrupts are let through, some wait behind a closed mask, and a few
                         * registers point at the mask: a store through one makes an interrupt due mid-block */
            cpu.cop0[12] = 0x401;
            for (i = 0; i < 11; i++) hw_raise((int)i);
            for (i = 0; i < 8; i++) { a = 1 + NEXT % 31; cpu.r[a] = 0x1F801074u - 4 * (NEXT % 16); }
        }
        struct { uint32_t reg, off, val[16], n; } fix[40] = {{0}}; /* R64_FIX=register,offset,value,value.../register,offset,...: words fixed in each situation */
        int fixes = 0;
        for (char *p = getenv("R64_FIX"); p && *p && fixes < 40; fixes++) {
            fix[fixes].reg = (uint32_t)strtoul(p, &p, 10) & 63;
            fix[fixes].off = *p == ',' ? (uint32_t)strtoul(p + 1, &p, 16) : 0;
            while (*p == ',' && fix[fixes].n < 16) fix[fixes].val[fix[fixes].n++] = (uint32_t)strtoul(p + 1, &p, 16);
            if (*p == '/') p++;
        }
        if (unit != ~0u && native_check && home != 0x8006EB2Cu) { /* a stretch of a script by hand (level_natives.txt): many situations at
            * once, with registers and an object such as it finds, and among the values the numbers written near it */
            const uint32_t from = (interp_pc - home) / 4, first = from > 60 ? from - 60 : 0, last = from + 60 < level_units[unit].count ? from + 60 : level_units[unit].count;
            const uint32_t pc = interp_pc;
            for (int again = 0; again < 200; again++) {
                for (i = 0; i < 1024; i += 4) mem_w32(0x1F800000u + i, likely(&x, level_units[unit].words + first, last - first));
                for (a = 0x80140000u; a < 0x80142000u; a += 4) mem_w32(a, likely(&x, level_units[unit].words + first, last - first));
                for (i = 0; i < 8; i++) { a = NEXT % 0x80 & ~3u; size = NEXT % 0x800 & ~3u; mem_w32(0x80140000u + a, 0x80141000u + size); } /* links to others */
                mem_w32(0x80140044u, 0x80141000u); mem_w32(0x80140054u, 0x80141400u); mem_w32(0x80140058u, NEXT % 4 ? 0x80141000u : 0);
                mem_w32(0x1F800054u, NEXT % 0x800); mem_w32(0x1F800058u, 0x80141800u);
                cpu.r[16] = 0x80140000u; cpu.r[23] = 0x80140200u; cpu.r[22] = 0x80140230u; cpu.r[30] = 0x1F800000u;
                cpu.r[SP] = 0x801FF000u; cpu.r[RA] = RETURN_TO_HOST;
                for (int k = 0; k < fixes; k++) if (fix[k].n) mem_w32(cpu.r[fix[k].reg & 31] + fix[k].off, fix[k].val[again % fix[k].n]);
                hw_irq = 0;
                level_call(pc);
            }
        }
        cpu.r[SP] = 0x801FF000u;
        cpu.r[RA] = RETURN_TO_HOST;
        if (unit == ~0u || home == 0x8006EB2Cu) /* here (and in the extra code file) one of the values by chance; register 0 is for a fixed address, 32 and on for the register itself */
            for (i = 0; (int)i < fixes; i++) if (fix[i].n) {
                a = fix[i].val[NEXT % fix[i].n];
                if (fix[i].reg & 32) cpu.r[fix[i].reg & 31] = a + fix[i].off; else mem_w32((fix[i].reg ? cpu.r[fix[i].reg] : 0) + fix[i].off, a);
            }
        budget = 1; /* one video frame at most */
    }
    /* R64_CHECK_FROM=<frame>: with R64_NATIVE=check, compare only from that frame on. The check runs the original as
     * well and its time counts, so a session played with our routines (the N64's way) goes another way from the first
     * check on: this keeps it in step up to the place to look at. */
    if (native_check && getenv("R64_CHECK_FROM")) check_from = strtoul(getenv("R64_CHECK_FROM"), 0, 10), native_check = 0;
    if (getenv("R64_SNAPSHOT_IN")) { /* start where a snapshot left off; a recording and its sticks are played from that frame on */
        FILE *f = fopen(getenv("R64_SNAPSHOT_IN"), "rb");
        if (!f) fatal("cannot open %s", getenv("R64_SNAPSHOT_IN"));
        snapshot_load(f);
        fclose(f);
        if (rec) fseek(rec, 2L * (long)hw_frames, SEEK_SET);
        if (sticks) fseek(sticks, 5L * (long)hw_frames, SEEK_SET);
        printf("started from %s at frame %lu\n", getenv("R64_SNAPSHOT_IN"), hw_frames);
    }
    pages_even = getenv("R64_EVEN") != NULL;
    level_code_stays = getenv("R64_STAYS") != NULL;
    if (getenv("R64_POOL")) pool_open(getenv("R64_POOL"), argv[2]); /* R64_POOL=<KB>: the level pages in a pool of pieces (trace_pool.c, docs/14) */
    while (n < budget && interp_pc != RETURN_TO_HOST) { /* same stepping as the window, frame by frame */
        unsigned long frame = hw_frames;
        if (check_from && hw_frames >= check_from) native_check = 1, check_from = 0;
        uint8_t b[2];
        if (getenv("R64_PUT")) { /* R64_PUT=frame:address=word,word/frame:address=word...: words (hex) written to memory before that
            * frame (decimal), to put the hero somewhere else; word*n is that word n times (hex). frame:!function=argument,...: that
            * function of the game called (call_between; eight arguments at most, *address for the word there). tools/visit_level.py goes round a level with it */
            const char *p = getenv("R64_PUT");
            while (*p) {
                char *q;
                unsigned long f = strtoul(p, &q, 10), at, many;
                int call;
                if (*q != ':') break;
                call = q[1] == '!';
                q += call;
                at = strtoul(q + 1, &q, 16);
                if (f == hw_frames) printf("frame %lu: %s %08lX\n", f, call ? "called" : "words written from", at);
                if (call) {
                    uint32_t a[8] = {0};
                    int k = 0, star;
                    while (*q == '=' || *q == ',') {
                        uint32_t v;
                        star = q[1] == '*'; /* what is there in memory */
                        v = (uint32_t)strtoul(q + 1 + star, &q, 16);
                        if (star && f == hw_frames) v = mem_r32(v);
                        if (k < 8) a[k++] = v;
                    }
                    if (f == hw_frames) n += call_between((uint32_t)at, a);
                }
                while (*q == '=' || *q == ',') {
                    uint32_t v = (uint32_t)strtoul(q + 1, &q, 16);
                    for (many = *q == '*' ? strtoul(q + 1, &q, 16) : 1; many; many--, at += 4) if (f == hw_frames) mem_w32((uint32_t)at, v);
                }
                if (*q != '/') break;
                p = q + 1;
            }
        }
        if (getenv("R64_SNAPSHOT_OUT") && hw_frames == strtoul(getenv("R64_SNAPSHOT_FRAME") ? getenv("R64_SNAPSHOT_FRAME") : "0", 0, 10)) {
            snapshot_save(getenv("R64_SNAPSHOT_OUT")); /* R64_SNAPSHOT_OUT=<file> R64_SNAPSHOT_FRAME=<n>: the machine before frame n, and the run ends */
            printf("snapshot of frame %lu written to %s\n", hw_frames, getenv("R64_SNAPSHOT_OUT"));
            break;
        }
#if defined __linux__ && defined __x86_64__
        if (getenv("R64_TOUCHED")) touch_step();
#endif
        if (getenv("R64_HELD")) held_step();
        if (getenv("R64_POOL")) pool_step();
        pad_buttons = 0xFFFF;
        if (rec) {
            if (fread(b, 1, 2, rec) != 2) break; /* the recorded session ends here */
            pad_buttons = (uint16_t)(b[0] | b[1] << 8);
        }
        if (sticks) { int kind = fgetc(sticks); if (kind != EOF && fread(pad_sticks, 1, 4, sticks) == 4) pad_kind = kind; }
        interp_stop = 0;
        static int poked;
        if (!poked && !interp_poke[0] && getenv("R64_POKE")) /* the poke has just happened: count from here */
        {
            poked = 1;
            interp_slow[0] = interp_slow[1] = interp_slow[2] = 0;
            if (interp_profile) memset(interp_profile, 0, 2 * 0x80000 * sizeof *interp_profile);
        }
        interp_compiled = !getenv("R64_INTERPRET") && !interp_poke[0]; /* a poke is waited for in the interpreter; both engines keep the same time */
        while (hw_frames == frame && interp_pc != RETURN_TO_HOST) { n += interp_run(interp_pc, ~0ull); call_over(); } /* always whole frames */
        if (units_to) { /* and how much level code was interpreted meanwhile */
            static uint64_t was;
            if (hw_frames == units_from) was = interp_slow[2];
            if (hw_frames == units_to) printf("frames %lu-%lu: %llu instructions of level code interpreted\n", units_from, units_to, (unsigned long long)(interp_slow[2] - was));
        }
        if (getenv("R64_WATCH")) { /* R64_WATCH=addr,addr: report when those words of memory change, frame by frame */
            static uint32_t was[8];
            const char *p = getenv("R64_WATCH");
            int k;
            for (k = 0; k < 8 && p && *p; k++) {
                uint32_t a = (uint32_t)strtoul(p, 0, 16), v = mem_r32(a);
                if (v != was[k]) printf("watch %lu %08X %08X\n", hw_frames, a, v);
                was[k] = v;
                p = strchr(p, ','); if (p) p++;
            }
        }
        if (list) {
            if (spu_list_n > list_most) list_most = spu_list_n;
            spu_list_mix(list, spu_list_n, spu_out);
            spu_list_start(list);
        }
        if (wav) fwrite(spu_out, 2, (size_t)spu_out_n, wav);
        spu_out_n = 0;
        if (getenv("R64_SUMS") && hw_frames % strtoul(getenv("R64_SUMS"), 0, 10) == 0) { if (getenv("R64_POOL")) pool_whole(); printf("sum %lu %016llX\n", hw_frames, (unsigned long long)state_hash()); if (getenv("R64_POOL")) pool_go_on(); } /* R64_SUMS=<n>: the state every n frames, pictures in video memory included */
        if (getenv("R64_PICTURES")) { /* R64_PICTURES=1: each picture shown: when, how much of it is not black, and a sum to tell it from the one before */
            static unsigned long shown;
            if (gpu_flips != shown) {
                int x, y, w, h, i, j, first = -1, last = -1;
                unsigned lit = 0;
                uint32_t sum = 0;
                gpu_display(&x, &y, &w, &h);
                for (j = y; j < y + h; j++) for (i = x; i < x + w; i++) { uint16_t c = gpu_row(j & 511)[i & 1023] & 0x7FFF; if (c) { lit++; if (first < 0) first = j - y; last = j - y; } sum = (sum ^ c) * 16777619u; }
                printf("picture %lu frame %lu: %u%% lit, rows %d to %d of %d, sum %08X\n", shown = gpu_flips, hw_frames, lit * 100 / (unsigned)(w * h | 1), first, last, h, (unsigned)sum);
            }
        }
        if (getenv("R64_SHOWN")) { /* R64_SHOWN=<file>,<from>,<to>: the pictures shown between those frames, one after another: a line "frame <n> <lines>", then 512 dots of 15 bits for each of them (240, and 256 on the European disc) */
            static unsigned long shown;
            static char name[512];
            static unsigned long from, to;
            if (!name[0] && sscanf(getenv("R64_SHOWN"), "%511[^,],%lu,%lu", name, &from, &to) != 3) { fprintf(stderr, "R64_SHOWN=<file>,<from>,<to>\n"); return 2; }
            if (gpu_flips != shown && hw_frames >= from && hw_frames <= to) {
                FILE *f = fopen(name, "ab");
                int x, y, w, h;
                gpu_display(&x, &y, &w, &h);
                if (f) { h = h > 240 ? 256 : 240; fprintf(f, "frame %lu %d\n", hw_frames, h); for (int j = 0; j < h; j++) fwrite(gpu_row(j) + (x & 512), 2, 512, f); fclose(f); }
            }
            shown = gpu_flips;
        }
        if (getenv("R64_WORK")) work_step();
        if (hw_frames % 600 == 0) printf("frame %lu: the game has swapped buffers %lu times\n", hw_frames, gpu_flips);
    }
    if (getenv("R64_POOL")) pool_report();
#if defined __linux__ && defined __x86_64__
    mprotect(ram, RAM_SIZE, PROT_READ | PROT_WRITE);
#endif
    interp_flush_load(); /* a value still on its way into a register belongs to the state */
    printf("\nran %llu instructions; stopped at %08X (ra %08X, sp %08X)\n",
           (unsigned long long)n, interp_pc, cpu.r[RA], cpu.r[SP]);
    kernel_report();
    hw_report();
    cd_report();
    gpu_report();
    gte_report();
    pad_report();
    hw_direct_report();
    spu_report();
    if (list) printf("sound lists: at most %d entries in a frame; %lu did not fit\n", list_most, spu_list_lost);
    native_report(); native_objects_report(); natives_report();
    for (int i = 0; i < 1024; i++)
        if (units_in[i]) printf("level code piece %016llX (%u words): entered %llu times, %llu instructions\n", (unsigned long long)level_units[i].sum,
                                (unsigned)level_units[i].count, (unsigned long long)units_in[i], (unsigned long long)units_ran[i]);
    printf("interpreted: %.2f%% of %llu instructions (kernel area %llu, executable %llu, level files %llu)\n",
           100.0 * (double)(interp_slow[0] + interp_slow[1] + interp_slow[2]) / (double)(interp_count ? interp_count : 1), (unsigned long long)interp_count,
           (unsigned long long)interp_slow[0], (unsigned long long)interp_slow[1], (unsigned long long)interp_slow[2]);
    if (interp_check_delay) interp_delay_report();
    if (interp_profile) {
        FILE *f = fopen(getenv("R64_PROFILE"), "wb");
        if (f) { fwrite(interp_profile, sizeof *interp_profile, 2 * 0x80000, f); fclose(f); }
    }
    if (getenv("R64_RAM")) { /* the whole memory, to look for a variable by comparing moments */
        FILE *f = fopen(getenv("R64_RAM"), "wb");
        if (f) { for (size_t i = 0; i < RAM_SIZE; i++) fputc(ram[i ^ BX], f); for (size_t i = 0; i < sizeof scratch; i++) fputc(scratch[i ^ BX], f); fwrite(&cpu, 1, sizeof cpu, f); fclose(f); } /* then scratchpad and processor */
    }
    if (!getenv("R64_FUZZ")) gpu_dump("build/pc/vram.bin");
    if (interp_idle_turns) printf("controller waits: %llu turns taken at once\n", (unsigned long long)interp_idle_turns);
    printf("state after %lu frames (%s): %016llX\n", hw_frames, interp_compiled ? "translated code" : "interpreter only", (unsigned long long)state_hash());
    if (interp_pc != RETURN_TO_HOST && !getenv("R64_FUZZ") && !getenv("R64_WORK")) {
        /* Where is it spinning, and what is it asking for? Sample a further stretch. */
        static uint32_t hits[RAM_SIZE / 64]; /* instructions per 64-byte stretch of code */
        uint32_t lo = 0xFFFFFFFF, hi = 0;
        int i, k;
        hw_profile_reset();
        interp_compiled = 0; /* one instruction at a time */
        for (i = 0; i < 20000000; i++) {
            interp_stop = 0;
            interp_run(interp_pc, 1);
            if (interp_pc < lo) lo = interp_pc;
            if (interp_pc > hi) hi = interp_pc;
            hits[(interp_pc & (RAM_SIZE - 1)) / 64]++;
        }
        hw_profile_report();
        printf("next 20 million instructions stay within %08X-%08X; busiest code:\n", lo, hi);
        for (k = 0; k < 8; k++) {
            uint32_t best = 0;
            for (i = 0; i < RAM_SIZE / 64; i++)
                if (hits[i] > hits[best]) best = (uint32_t)i;
            if (!hits[best]) break;
            printf("  %08X  %4.1f%%\n", 0x80000000u + best * 64, hits[best] / 200000.0);
            hits[best] = 0;
        }
    }
    return 0;
}
