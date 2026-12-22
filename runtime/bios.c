/* High-level replacements for the PSX BIOS: the functions the game calls and the
 * part of the kernel that delivers interrupts.
 * Anything not implemented is logged once and returns 0, so a run shows what is missing. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "r64.h"

enum { DUMMY_TABLE = 0x674, DUMMY_CODE = 0x2000, KERNEL_STACK = 0x80008000, /* low memory, below the executable */
       PAD_DEST = 0x7F8 }; /* ours: where the oldest pad calls want the buttons (in the game's memory, so that a snapshot has it) */

static uint32_t exit_hook;        /* jmp_buf the kernel jumps to after an exception (HookEntryInt) */
static Cpu saved;                 /* interrupted state, restored by ReturnFromException */
static uint32_t saved_pc;
static uint32_t pad_buf[2];
static int pads_started;
static unsigned long exceptions, unhandled, calls[3][256];
static uint32_t chain[4];         /* interrupt handlers queued by the program, by priority (SysEnqIntRP) */
static void events_report(void);

void kernel_report(void)
{
    printf("kernel: %lu interrupts delivered, %lu with no handler installed; status register %08X, exit hook %08X\n",
           exceptions, unhandled, cpu.cop0[12], exit_hook);
    {
        int t, f;
        printf("BIOS calls:");
        for (t = 0; t < 3; t++)
            for (f = 0; f < 256; f++)
                if (calls[t][f]) printf(" %X(%02X)x%lu", 0xA0 + t * 16, f, calls[t][f]);
        printf("\n");
    }
    events_report();
}

/* Kernel events: how drivers tell the game that something finished. An event is opened
 * for a (class, spec) pair; when it is delivered it either gets marked as fired, for the
 * game to poll, or calls a function straight away. */
enum { EVENT_HANDLE = 0xF1000000, EV_CALLBACK = 0x1000 };
static struct { uint32_t cls, spec, mode, func; int open, enabled, fired; unsigned long delivered, tested; } events[32];

/* Runs a function of the program from inside the kernel and comes back when it returns.
 * A handler may instead finish with ReturnFromException: that ends the call too, and
 * returned_from_exception tells the caller to resume the interrupted program. */
static int call_depth, returned_from_exception;
static int file_nowait; /* the last file was opened "do not wait": reads and writes report through an event */

static void guest_call(uint32_t func)
{
    uint32_t ra = cpu.r[RA];
    cpu.r[RA] = RETURN_TO_HOST;
    call_depth++;
    interp_run(func, 50000000);
    call_depth--;
    if (interp_pc != RETURN_TO_HOST) fatal("function %08X called by the kernel did not return (stuck near %08X)", func, interp_pc);
    cpu.r[RA] = ra;
}

static uint32_t event_open(uint32_t cls, uint32_t spec, uint32_t mode, uint32_t func)
{
    int i;
    for (i = 0; i < 32; i++)
        if (!events[i].open) {
            events[i].cls = cls; events[i].spec = spec; events[i].mode = mode; events[i].func = func;
            events[i].open = 1; events[i].enabled = 0; events[i].fired = 0;
            events[i].delivered = events[i].tested = 0;
            return EVENT_HANDLE | (uint32_t)i;
        }
    fatal("out of kernel events");
    return 0;
}

static void event_deliver(uint32_t cls, uint32_t spec)
{
    int i;
    for (i = 0; i < 32; i++)
        if (events[i].open && events[i].enabled && events[i].cls == cls && events[i].spec == spec) {
            events[i].delivered++;
            if (events[i].mode == EV_CALLBACK) guest_call(events[i].func);
            else events[i].fired = 1;
        }
}

static int event_wanted(uint32_t cls, uint32_t spec)
{
    int i;
    for (i = 0; i < 32; i++)
        if (events[i].open && events[i].enabled && events[i].cls == cls && events[i].spec == spec) return 1;
    return 0;
}

static void events_report(void)
{
    int i;
    for (i = 0; i < 32; i++)
        if (events[i].open)
            printf("event %2d: class %08X spec %04X mode %04X function %08X %s, delivered %lu, tested %lu\n", i, events[i].cls,
                   events[i].spec, events[i].mode, events[i].func, events[i].enabled ? "enabled" : "disabled", events[i].delivered, events[i].tested);
}

static int t2_ev = -1;
static uint32_t t2_ev_func, t2_ev_addr;

/* Recognise a timer-2 callback that only increments one word in main memory (8003AE70 on USA):
 *   lui v1, hi; addiu v1, v1, lo; lw v0, 0(v1); nop; addiu v0, v0, 1; jr ra; sw v0, 0(v1) */
static int is_inc_callback(uint32_t func, uint32_t *counter_out)
{
    uint8_t *p = ((func & 3) || !MEM_FAST(func)) ? 0 : mem_ptr(func);
    uint32_t w0, w1, addr;
    if (!p || ((func & (RAM_SIZE - 1)) + 28 > RAM_SIZE)) return 0;
    w0 = ram_r32(p); w1 = ram_r32(p + 4);
    if ((w0 & 0xFFFF0000u) != 0x3C030000u || (w1 & 0xFFFF0000u) != 0x24630000u) return 0;
    if (ram_r32(p + 8) != 0x8C620000u || ram_r32(p + 12) != 0x00000000u ||
        ram_r32(p + 16) != 0x24420001u || ram_r32(p + 20) != 0x03E00008u ||
        ram_r32(p + 24) != 0xAC620000u) return 0;
    addr = ((w0 & 0xFFFFu) << 16) + (uint32_t)(int16_t)(w1 & 0xFFFFu);
    if (!MEM_OK(addr, 4)) return 0;
    *counter_out = addr;
    return 1;
}

uint32_t hw_t2_direct_addr(void)
{
    int i;
    uint32_t addr = 0;
    if (t2_ev >= 0 && t2_ev < 32 && events[t2_ev].open && events[t2_ev].enabled &&
        events[t2_ev].cls == 0xF2000002u && events[t2_ev].spec == 2 && events[t2_ev].mode == EV_CALLBACK) {
        if (events[t2_ev].func == t2_ev_func) return t2_ev_addr;
        t2_ev_func = events[t2_ev].func;
        t2_ev_addr = is_inc_callback(t2_ev_func, &addr) ? addr : 0;
        return t2_ev_addr;
    }
    t2_ev = -1; t2_ev_func = 0; t2_ev_addr = 0;
    for (i = 0; i < 32; i++)
        if (events[i].open && events[i].enabled && events[i].cls == 0xF2000002u &&
            events[i].spec == 2 && events[i].mode == EV_CALLBACK) {
            if (is_inc_callback(events[i].func, &addr)) {
                t2_ev = i; t2_ev_func = events[i].func; t2_ev_addr = addr;
                return addr;
            }
        }
    return 0;
}

void hw_t2_direct_ticked(void)
{
    if (t2_ev >= 0 && t2_ev < 32) events[t2_ev].delivered++;
}

void kernel_snap(void)
{
    int i;
    snap_tag("KERN");
    if (!snap_loading && (call_depth || returned_from_exception)) fatal("a snapshot can only be made between frames");
    SNAP(exit_hook); SNAP_ALL(saved.r); SNAP(saved.hi); SNAP(saved.lo); SNAP_ALL(saved.cop0); SNAP(saved_pc);
    SNAP_ALL(pad_buf); SNAP(pads_started); SNAP_ALL(chain); SNAP(file_nowait);
    for (i = 0; i < 32; i++) {
        SNAP(events[i].cls); SNAP(events[i].spec); SNAP(events[i].mode); SNAP(events[i].func);
        SNAP(events[i].open); SNAP(events[i].enabled); SNAP(events[i].fired);
    }
    if (snap_loading) { t2_ev = -1; t2_ev_func = 0; t2_ev_addr = 0; }
}

void kernel_init(void)
{
    /* Libraries fetch the kernel's function tables and patch the code they point to.
     * Give them a table whose entries all point at scratch memory. */
    int i;
    for (i = 0; i < 0x60; i++) mem_w32(DUMMY_TABLE + i * 4, DUMMY_CODE);
}

#ifdef R64_FIRST_GAMES
/* The first games' way: one word, both pads, their two bytes the other way round, 0 for a pressed button. */
static void old_pads(void) { mem_w32(mem_r32(PAD_DEST), 0xFFFF0000u | (pad_buttons >> 8 & 0xFF) | (pad_buttons & 0xFF) << 8); }
#endif

void kernel_vblank(void)
{
    /* The BIOS pad driver fills the buffers given to InitPAD once per frame. */
    static const uint8_t no_buttons[4] = { 0x00, 0x41, 0xFF, 0xFF }; /* ok, digital pad, nothing pressed */
    uint8_t *p;
    if (hw_direct) pad_lib_vblank(); /* the game's pad library done directly (n_hw.c) */
#ifdef R64_FIRST_GAMES
    if (mem_r32(PAD_DEST)) old_pads();
#endif
    if (!pads_started) return;
    if (mem_byte(pad_buf[0])) mem_put(pad_buf[0], no_buttons, 4);
    if ((p = mem_byte(pad_buf[1])) != 0) p[0] = 0xFF; /* second pad not connected */
}

/* jmp_buf layout: ra, sp, fp, s0-s7, gp */
static void save_jmp(uint32_t buf)
{
    int i;
    mem_w32(buf, cpu.r[RA]); mem_w32(buf + 4, cpu.r[SP]); mem_w32(buf + 8, cpu.r[FP]);
    for (i = 0; i < 8; i++) mem_w32(buf + 12 + i * 4, cpu.r[16 + i]);
    mem_w32(buf + 44, cpu.r[GP]);
}

static uint32_t load_jmp(uint32_t buf, uint32_t value)
{
    int i;
    cpu.r[RA] = mem_r32(buf); cpu.r[SP] = mem_r32(buf + 4); cpu.r[FP] = mem_r32(buf + 8);
    for (i = 0; i < 8; i++) cpu.r[16 + i] = mem_r32(buf + 12 + i * 4);
    cpu.r[GP] = mem_r32(buf + 44);
    cpu.r[V0] = value;
    return cpu.r[RA];
}

static uint32_t exception_leave(void)
{
    memcpy(cpu.r, saved.r, sizeof cpu.r);
    cpu.hi = saved.hi; cpu.lo = saved.lo;
    cop0_restore();
    return saved_pc;
}

uint32_t exception_enter(uint32_t pc)
{
    interp_flush_load();
    int prio, guard;

    if (!exit_hook && !chain[0] && !chain[1] && !chain[2] && !chain[3]) { unhandled++; return pc; } /* nobody to handle it yet */
    exceptions++;
    saved = cpu;
    saved_pc = pc;
    cpu.cop0[12] = (cpu.cop0[12] & ~0x3Fu) | ((cpu.cop0[12] << 2) & 0x3F); /* interrupts off */
    interp_attend();
    cpu.cop0[13] = 0x400;
    cpu.cop0[14] = pc;
    /* The kernel runs on its own stack. The interrupted program's stack pointer cannot be
     * trusted: this game's hand-written routines use that register as ordinary storage. */
    cpu.r[SP] = KERNEL_STACK;
    /* Timer interrupts belong to the kernel when the program opened an event for them:
     * it acknowledges the interrupt and delivers the event (often a function to call). */
    for (prio = 0; prio < 3; prio++)
        if (event_wanted(0xF2000000u + (uint32_t)prio, 2) && hw_take_irq(4 + prio)) {
            event_deliver(0xF2000000u + (uint32_t)prio, 2);
            if (returned_from_exception) { returned_from_exception = 0; return exception_leave(); }
        }
    /* The kernel first offers the interrupt to every queued handler: each element has a
     * "is it mine?" function and a "handle it" function that gets the first one's answer.
     * Only then does it jump to the place registered with HookEntryInt. */
    for (prio = 0; prio < 4; prio++) {
        uint32_t e = chain[prio];
        for (guard = 0; e && guard < 16; guard++, e = mem_r32(e)) {
            uint32_t handle = mem_r32(e + 4), check = mem_r32(e + 8);
            if (!check) continue;
            guest_call(check);
            if (!returned_from_exception && cpu.r[V0] && handle) { cpu.r[A0] = cpu.r[V0]; guest_call(handle); }
            if (returned_from_exception) { returned_from_exception = 0; return exception_leave(); }
        }
    }
    return exit_hook ? load_jmp(exit_hook, 1) : exception_leave();
}

/* The program's memory is not kept in byte order on every host (see r64.h), so the kernel's
 * string and memory routines go through it a byte at a time.
 * ponytail: byte loops. The game calls these a handful of times; word loops if a profile ever says so. */
static uint32_t g8(uint32_t a) { uint8_t *p = mem_byte(a); return p ? *p : 0; }
static void p8(uint32_t a, uint32_t v) { uint8_t *p = mem_byte(a); if (p) *p = (uint8_t)v; }
static uint32_t g_len(uint32_t a) { uint32_t n = 0; while (n < RAM_SIZE && g8(a + n)) n++; return n; }
static void g_move(uint32_t d, uint32_t s, uint32_t n) /* overlapping or not */
{
    uint32_t i;
    if (n > RAM_SIZE) n = RAM_SIZE;
    if (d - s < n) while (n--) p8(d + n, g8(s + n));
    else for (i = 0; i < n; i++) p8(d + i, g8(s + i));
}
static void g_set(uint32_t d, uint32_t v, uint32_t n) { if (n > RAM_SIZE) n = RAM_SIZE; while (n--) p8(d + n, v); }
static uint32_t g_cmp(uint32_t a, uint32_t b, uint32_t n) /* -1, 0 or 1 */
{
    uint32_t i, x, y;
    if (n > RAM_SIZE) n = RAM_SIZE;
    for (i = 0; i < n; i++) {
        x = g8(a + i); y = g8(b + i);
        if (x != y) return x < y ? ~0u : 1;
        if (!x) break;
    }
    return 0;
}

/* A string of the program's, copied out for the host's own routines. Four can be held at once. */
static const char *str(uint32_t addr)
{
    static char held[4][256];
    static int turn;
    char *s = held[turn = (turn + 1) & 3];
    int i;
    for (i = 0; i < 255 && (s[i] = (char)g8(addr + (uint32_t)i)) != 0; i++) {}
    s[i] = 0;
    return s;
}

static void guest_printf(void)
{
    /* ponytail: only the three register arguments, enough for boot messages. */
    const char *f = str(cpu.r[A0]);
    int arg = A1;
    for (; *f; f++) {
        if (*f != '%' || arg > A3) { putchar(*f); continue; }
        while (f[1] && !strchr("dixXsc%", f[1])) f++;
        f++;
        if (*f == 's') printf("%s", str(cpu.r[arg++]));
        else if (*f == 'c') putchar((int)cpu.r[arg++]);
        else if (*f == 'x' || *f == 'X') printf("%x", cpu.r[arg++]);
        else if (*f == '%') putchar('%');
        else if (*f) printf("%d", (int)cpu.r[arg++]);
        else break;
    }
}

void sys_call(void)
{
    interp_flush_load();
    /* 1 = EnterCriticalSection, 2 = ExitCriticalSection: interrupt enable bits of SR. */
    if (cpu.r[A0] == 1) { cpu.r[V0] = (cpu.cop0[12] & 0x401) == 0x401; cpu.cop0[12] &= ~0x401u; }
    else if (cpu.r[A0] == 2) cpu.cop0[12] |= 0x401;
    else log_once(0x5C000000 | cpu.r[A0], "syscall %u not implemented", cpu.r[A0]);
    interp_attend();
}

uint32_t bios_call(uint32_t table)
{
    uint32_t dummy = (interp_flush_load(), 0); /* the kernel reads the registers as they will be */
    uint32_t fn = cpu.r[T1], a0 = cpu.r[A0], a1 = cpu.r[A1], a2 = cpu.r[A2];
    uint32_t key = (table << 8) | fn, *v0 = &cpu.r[V0];
    switch (key) { /* the calls that write memory in bulk: level code may have been copied (interp.c, level_find). Not
                    * at every call: the game makes some twenty a frame, and each made level code be checked again */
    case 0xA002: case 0xB034: case 0xA015: case 0xA019: case 0xA027: case 0xB04F: mem_epoch++; break;
    case 0xA028: level_written(cpu.r[A0], cpu.r[A1]); break;                /* bzero */
    case 0xA02A: case 0xA02B: level_written(cpu.r[A0], cpu.r[A2]);          /* memcpy, memset */
    }
    uint8_t *p0 = mem_byte(a0), *p1 = mem_byte(a1); /* only to ask whether there is memory there */
    int ev = (int)(a0 & 31); /* for the calls that take an event handle */

    (void)dummy;
    calls[(table - 0xA0) >> 4][fn & 255]++;
    *v0 = 0;
    switch (key) {
    case 0xA013: save_jmp(a0); break;                                      /* setjmp */
    case 0xA014: return load_jmp(a0, a1);                                  /* longjmp */
    case 0xA015: g_move(a0 + g_len(a0), a1, g_len(a1) + 1); *v0 = a0; break; /* strcat */
    case 0xA017: *v0 = g_cmp(a0, a1, ~0u); break;                           /* strcmp */
    case 0xA018: *v0 = g_cmp(a0, a1, a2); break;                            /* strncmp */
    case 0xA019: g_move(a0, a1, g_len(a1) + 1); *v0 = a0; break;           /* strcpy */
    case 0xA01B: *v0 = g_len(a0); break;                                   /* strlen */
    case 0xA027: if (p0 && p1) g_move(a1, a0, a2); break;                 /* bcopy(src, dst, n) */
    case 0xA028: if (p0) g_set(a0, 0, a1); break;                               /* bzero */
    case 0xA02A: if (p0 && p1) g_move(a0, a1, a2); *v0 = a0; break;       /* memcpy */
    case 0xA02B: if (p0) g_set(a0, a1, a2); *v0 = a0; break;               /* memset */
    case 0xA03F: guest_printf(); break;
    case 0xA049: gpu_gp0(a0); break;                                       /* GPU_cw: one word to the graphics chip */
    case 0xA044: break;                                                    /* FlushCache: nothing to flush */
    case 0xA010: *v0 = (uint32_t)atoi(str(a0)); break;
    case 0xA02E: { uint32_t i; for (i = 0; p0 && i < a2 && i < RAM_SIZE; i++) if (g8(a0 + i) == (a1 & 255)) { *v0 = a0 + i; break; } break; } /* memchr */
    case 0xA070: case 0xA072: break;                                       /* _bu_init, CdRemove */
    case 0xB007: event_deliver(a0, a1); break;                             /* DeliverEvent */
    case 0xB008: *v0 = event_open(a0, a1, a2, cpu.r[A3]); break;           /* OpenEvent */
    case 0xB009: events[ev].open = 0; *v0 = 1; break;                      /* CloseEvent */
    case 0xB00A: case 0xB00B:                                              /* WaitEvent, TestEvent */
        /* ponytail: WaitEvent should block; it reports like TestEvent and the caller's loop does the waiting. */
        events[ev].tested++;
        *v0 = (uint32_t)events[ev].fired; events[ev].fired = 0; break;
    case 0xB00C: events[ev].enabled = 1; *v0 = 1; break;                   /* EnableEvent */
    case 0xB00D: events[ev].enabled = 0; *v0 = 1; break;                   /* DisableEvent */
    case 0xB020: events[ev].fired = 0; break;                              /* UnDeliverEvent(class, spec): close enough */
    case 0xB012: pad_buf[0] = a0; pad_buf[1] = a2;                         /* InitPAD(buf1, len1, buf2, len2) */
#ifdef R64_FIRST_GAMES
        /* The second game's pad library then calls three places inside the kernel (its driver on, off, and
         * its interrupt's), at these distances from the code the tables point to. Nothing to do: return. */
        mem_w32(DUMMY_CODE + 0x7A0, 0x03E00008); mem_w32(DUMMY_CODE + 0x884, 0x03E00008); mem_w32(DUMMY_CODE + 0x894, 0x03E00008); /* jr ra */
#endif
        break;
    case 0xB013: pads_started = 1; *v0 = 1; break;                         /* StartPAD */
    case 0xB014: pads_started = 0; break;                                  /* StopPAD */
    case 0xB017:                                                           /* ReturnFromException */
        if (call_depth) { returned_from_exception = 1; return RETURN_TO_HOST; }
        return exception_leave();
    case 0xB018: exit_hook = 0; break;                                     /* ResetEntryInt */
    case 0xB019: exit_hook = a0; break;                                    /* HookEntryInt */
    case 0xB03F: printf("%s", str(a0)); break;                             /* puts */
    case 0xB056: case 0xB057: *v0 = DUMMY_TABLE; break;                    /* GetC0Table, GetB0Table */
    case 0xC002:                                                           /* SysEnqIntRP(priority, element) */
        log_once(0xC0020000 | (a1 & 0xFFFF), "interrupt handler queued at priority %u: check %08X, handle %08X",
                 a0, mem_r32(a1 + 8), mem_r32(a1 + 4));
        mem_w32(a1, chain[a0 & 3]); chain[a0 & 3] = a1;
        break;
    case 0xC003: {                                                         /* SysDeqIntRP(priority, element) */
        uint32_t prev = 0, e = chain[a0 & 3];
        int guard;
        for (guard = 0; e && e != a1 && guard < 16; guard++) { prev = e; e = mem_r32(e); }
        if (e && e == a1) { if (prev) mem_w32(prev, mem_r32(e)); else chain[a0 & 3] = mem_r32(e); }
        break;
    }
    /* Files. Only the memory card has any: the game reads the disc through its own library. */
    case 0xA000: case 0xB032:                                              /* open(name, mode) */
        *v0 = (uint32_t)cardfs_open(str(a0), a1); file_nowait = (a1 >> 15) & 1;
        if ((int32_t)*v0 < 0) printf("open %s (mode %X) failed\n", str(a0), a1);
        break;
    case 0xA001: case 0xB033: *v0 = (uint32_t)cardfs_seek((int)a0, (int32_t)a1, (int)a2); break;
    case 0xA002: case 0xB034: case 0xA003: case 0xB035:                    /* read, write(file, buffer, bytes) */
        *v0 = (uint32_t)cardfs_rw((int)a0, a1, a2, (fn & 0xF) == 3 || (fn & 0xF) == 5);
        if (file_nowait) { event_deliver(0xF4000001, (int32_t)*v0 < 0 ? 0x8000 : 0x0004); if ((int32_t)*v0 >= 0) *v0 = 0; }
        break;
    case 0xA004: case 0xB036: *v0 = (uint32_t)cardfs_close((int)a0); break;
    case 0xB045: *v0 = (uint32_t)cardfs_erase(str(a0)); break;
    case 0xB042: case 0xB043: {                                            /* firstfile(pattern, entry), nextfile(entry) */
        char name[21]; uint32_t size = 0, entry = key == 0xB042 ? a1 : a0;
        int block = key == 0xB042 ? cardfs_first(str(a0), name, &size) : cardfs_next(name, &size);
        *v0 = 0;
        if (block && mem_byte(entry)) {
            char e[0x28] = { 0 };
            strcpy(e, name);
            mem_put(entry, e, sizeof e);
            mem_w32(entry + 0x14, 0); /* attributes: none. They sit right behind the name, and a name of all 20 letters has no other end */
            mem_w32(entry + 0x18, size); mem_w32(entry + 0x20, (uint32_t)block);
            *v0 = entry;
        }
        break;
    }
    case 0xA0AB: case 0xA0AC:                                              /* _card_info, _card_load(port): is a card there? */
        event_deliver(0xF4000001, a0 < 0x10 ? 0x0004 : 0x0100);            /* slot 1: ready; slot 2: nobody answers */
        *v0 = 1;
        break;
    /* Memory card. The kernel's card driver works in the background and reports through events;
     * here a sector is read or written on the spot and the "done" event delivered at once. */
    case 0xB04A: case 0xB04B: case 0xB04C: case 0xB050: *v0 = 1; break;    /* InitCARD, StartCARD, StopCARD, _new_card */
    case 0xB04E: case 0xB04F:                                              /* _card_write, _card_read(port, sector, buffer) */
        if (a0 >= 0x10 || a1 >= 0x400 || !mem_byte(a2)) { event_deliver(0xF0000011, 0x8000); break; } /* slot 2 or nonsense: error */
        if (key == 0xB04E) { uint8_t sector[128]; mem_get(sector, a2, 128); card_write_sector(a1, sector); }
        else mem_put(a2, card_sector_ptr(a1), 128);
        event_deliver(0xF0000011, 0x0004);
        *v0 = 1;
        break;
#ifdef R64_FIRST_GAMES
    case 0xB015: mem_w32(PAD_DEST, a1); old_pads(); *v0 = 2; break;         /* PAD_init(kind, where) */
    case 0xB016: if (mem_r32(PAD_DEST)) old_pads(); break;                 /* PAD_dr: read them now */
#endif
    case 0xB05B: case 0xC00A: break;                                       /* ChangeClearPAD, ChangeClearRCnt */
    default:
        log_once(0xB1000000 | key, "BIOS %X(%02X) not implemented (a0=%08X a1=%08X a2=%08X ra=%08X)",
                 table, fn, a0, a1, a2, cpu.r[RA]);
    }
    return cpu.r[RA];
}
