/* The game's script interpreter (80038E28 and the handlers after it, USA), rewritten by hand.
 *
 * Objects run small programs of the game's own, one 32-bit instruction a word: the top 8 bits pick one of 82
 * handlers through a table whose address the game keeps in the scratchpad, the rest are operands (two of 12
 * bits for most, or a jump distance, or a count). The interpreter keeps its state in saved registers: s0 the
 * object, s1 flags of this run, s2 where some answers go, s3 and s4 the two tables of the script's
 * constants, s5 the next instruction, s6 the top of the object's stack, s7 the current frame, fp the
 * scratchpad. Its loop head (80038E80) fetches a word into a1, moves s5 on and writes it into the object,
 * reads the table into a0 and jumps through a3 to the handler, which comes back to the loop head.
 *
 * About a third of the handlers call other code: the game's functions (through two small doors, 80038DD8 and
 * 80038DF8, which save the stack and frame in the object first and load them again after), or machine code
 * written right inside the script (0x49). They are called from here (call_out the busiest, rare the others, below), and if one does not
 * come back, everything is left as the original has it and where it went is handed up (native_next). While checking,
 * the comparison ends at the call. At an instruction that is not done (three that call, while checking; one that no
 * script has; while checking, a long run cut short), ours does
 * exactly what the loop head does (a1, s5, a0, a3) and answers 1: the translated code then goes on through a3,
 * into the original handler, as the loop head would have. On the N64 there are no translated handlers any more, and none is
 * ever asked for: a long run stops to look at the clock where it is (clock_asked), and something that no script has would go to runtime/interp.c. Ours comes in at nine places, each with
 * a3 as its "return register": the interpreter's start, and the eight places where those handlers' calls come
 * back, from which the original goes back to the loop head. Ours does the rest of that handler (reloading
 * what the call may have changed), and goes on with the following instructions.
 *
 * Leaving the run (the handler 0x31 at the end of a script with nothing to go back to) is the same, with a3
 * pointing at the interpreter's own way out (80038EAC), which restores the saved registers. a3 is then the
 * one register ours leaves otherwise than the original; nothing reads it after.
 *
 * Every register is left as the original leaves it, including the ones the handlers spoil (v0, v1, a0, a2,
 * at, ra, hi, lo), since the handler that comes next is hand-written and could read any of them.
 *
 * Checked with R64_NATIVE=check, but not the way natives.c checks the others: those run until they return,
 * and these never do; they hand over in the middle of a loop. So check() runs ours, puts everything back, runs
 * the original in the interpreter block by block until it reaches the same handler (or the way out) after the
 * same number of instructions, compares, puts everything back again and answers 0: the translated code then
 * does it for real. Time does not pass during those two runs. */
#include <stdint.h>
#ifdef N64 /* translated code keeps these two in registers of their own (r64.h), and is called from here */
register int32_t kept_countdown __asm__("$30");
register uint32_t kept_home __asm__("$23");
#endif
#include <stdlib.h>
#include "r64.h"

/* The second game has the same interpreter, further on and with its routines elsewhere (docs/12). n_second_script.c says where and is this file again. */
#ifndef SECOND_SCRIPT
#define P(place) (place)
enum { CODE_END = 0x80039E3Cu, CODE_SUM = 0x231306E9u, TABLE_ADDR = 0x8005D120u, TABLE_LEN = 82, TABLE_SUM = 0x1E4338E8u, LATE = 0, SINES = 0x8005C91Cu, CHANCE = 0x80060A2Cu,
       BUTTONS = 0x800356B8u, DIRECTION = 0x8004F794u, TURNED = 0x80020184u, SPAWNED = 0x800383DCu };
#define QUESTION 80035D08
#define SHOW_FRAME 80037DAC
#define DOORS_LIST \
    { 0x3A, 0, LOW(80036B88) }, { 0x42, 0, LOW(800378F8) }, { 0x3C, 1, LOW(80037EDC) }, { 0x38, 1, LOW(80037CD8) }, { 0x43, 0, LOW(80037300) }, { 0x3F, 0, LOW(800376F8) }, { 0x41, 0, LOW(8003780C) }, \
    { 0x35, 1, LOW(80037BEC) }, { 0x36, 1, LOW(80037BEC) }, { 0x37, 1, LOW(80037BEC) }, { 0x45, 1, LOW(8003808C) }, { 0x44, 1, LOW(80038248) }, { 0x46, 0, LOW(800376F8) }, { 0x48, 0, LOW(80037A00) }, { 0x40, 0, LOW(80037AE4) }, \
    { 0x28, 0, LOW(80035AC4) }, { 0x29, 0, LOW(80035BE0) }, { 0x30, 0, LOW(80035ABC) }, { 0x4A, 0, LOW(800385C0) }, { 0x4B, 0, LOW(8003864C) }, { 0x4C, 0, LOW(800386BC) }, \
    { 0x4D, 0, LOW(800387A8) }, { 0x4F, 0, LOW(800388C8) }, { 0x50, 0, LOW(800389C8) },
#endif

int script_operand(void), script_operand_address(void), script_show_frame(void), script_question(void);

/* Scripts can point anywhere: a link that is not there makes an address of 0 or a little above, which the
 * console's memory repeats (the original reads and writes there too). The N64 build reaches only main memory
 * and the scratchpad in one instruction (HAND, r64.h); anything else goes the long way. */
#if defined N64 && defined HAND
#define RAM_OK(a) (((a) ^ 0x80000000u) < RAM_SIZE)
#define PLAIN(a) (RAM_OK(a) || ((a) ^ 0x1F800000u) < 0x400u)
static inline uint32_t get(uint32_t a) { return __builtin_expect(PLAIN(a), 1) ? mem_r32(a) : mem_r32_slow(a); }
static inline uint32_t get16(uint32_t a) { return __builtin_expect(PLAIN(a), 1) ? mem_r16(a) : mem_r16_slow(a); }
static inline void put(uint32_t a, uint32_t v) { if (__builtin_expect(PLAIN(a), 1)) mem_w32(a, v); else mem_w32_slow(a, v); }
static inline void put16(uint32_t a, uint32_t v) { if (__builtin_expect(PLAIN(a), 1)) mem_w16(a, v); else mem_w16_slow(a, v); }
static inline uint32_t get_ram(uint32_t a) { return __builtin_expect(RAM_OK(a), 1) ? mem_r32(a) : mem_r32_slow(a); }
static inline void put_ram(uint32_t a, uint32_t v) { if (__builtin_expect(RAM_OK(a), 1)) mem_w32(a, v); else mem_w32_slow(a, v); }
#else
#define RAM_OK(a) 0
#define get_ram get
#define put_ram put
#define get mem_r32
#define get16 mem_r16
#ifndef R64_SMALL /* while checking, the words of main memory ours writes are listed (check() below) */
static int logging, logged;
static uint32_t log_at[4096];
static void note(uint32_t a) { if (logging && (a ^ 0x1F800000u) >= 0x400u && logged < 4096) log_at[logged++] = a & (RAM_SIZE - 4); }
static void put(uint32_t a, uint32_t v) { note(a); mem_w32(a, v); }
static void put16(uint32_t a, uint32_t v) { note(a); mem_w16(a, v); }
#else
#define put mem_w32
#define put16 mem_w16
#endif
#endif
#define get_s16(a) ((uint32_t)(int16_t)get16(a))

#define R cpu.r
enum { AT = 1, S0 = 16, S1, S2, S3, S4, S5, S6, S7 };
enum { HEAD = P(0x80038E80u), LEAVE = P(0x80038EACu), CAP = 1000 };

static const uint16_t op_off[TABLE_LEN] = {
    0x0068, 0x008C, 0x00B0, 0x00D8, 0x0194, 0x0148, 0x0170, 0x0274,
    0x0170, 0x01BC, 0x01E0, 0x0208, 0x022C, 0x0100, 0x0298, 0x02BC,
    0x02E8, 0x0354, 0x0128, 0x074C, 0x0370, 0x0390, 0x03C0, 0x0254,
    0x0438, 0x047C, 0x04A4, 0x04C4, 0x04F8, 0x0520, 0x057C, 0x05AC,
    0x05D4, 0x09D8, 0x0600, 0x0804, 0x0830, 0x0698, 0x0400, 0x085C,
    0x088C, 0x0898, 0x08A4, 0x0904, 0x0928, 0x09A8, 0x0D6C, 0x0000,
    0x0A08, 0x0B7C, 0x0C2C, 0x0C48, 0x0C78, 0x0C9C, 0x0CA8, 0x0CD0,
    0x0CFC, 0x0D08, 0x0A14, 0x0A80, 0x0D14, 0x0D38, 0x0D38, 0x0A2C,
    0x0A5C, 0x0A38, 0x0A44, 0x0A20, 0x0D2C, 0x0D20, 0x0A2C, 0x0AF8,
    0x0A50, 0x0A68, LATE + 0x0DB0, LATE + 0x0DBC, LATE + 0x0DC8, LATE + 0x0DD4, 0x08D4,
#ifndef SECOND_SCRIPT
    0x0DE0, 0x0DEC, 0x0DF8,
#endif
};
static int table_ok;

/* The interpreter's code, summed once: another disc, or something else at these addresses, and ours stays out. */
static int ready(void)
{
    static int known;
    uint32_t a, h = 0;
    if (!known) {
        for (a = P(0x80038B40u); a < CODE_END; a += 4) h = h * 31 + get(a);
        { uint32_t t = 0; for (a = TABLE_ADDR; a < TABLE_ADDR + TABLE_LEN * 4; a += 4) t = t * 31 + get(a); table_ok = t == TABLE_SUM; }
        known = h == CODE_SUM ? 1 : -1;
    }
    return known > 0 || NOT_OURS("the program in memory has not the script interpreter of n_script.c");
}

/* The helpers the handlers call, with their effects on registers. ra is set as the call leaves it. */
static uint32_t operand(uint32_t a0, uint32_t ra) { R[A0] = a0; R[RA] = ra; script_operand(); return R[V0]; }
static uint32_t destination(uint32_t a0, uint32_t ra) { R[A0] = a0; R[RA] = ra; script_operand_address(); return R[V0]; }
static inline void push(uint32_t v) { uint32_t p = R[S6]; R[S6] = p + 4; put_ram(p, v); }

/* 80038B40: where an operand's value is, for handlers that want its address. A number written in the operand
 * is put in the scratchpad (fp + a2) and that place answered; a flag answers 1 or 0 itself, not an address. */
static uint32_t place(uint32_t a0, uint32_t a2, uint32_t ra)
{
    uint32_t x = a0 << 20, t = x << 1, u = t << 1, w = u << 1, y = w << 1, z = y << 1, m = u >> 20, v;

    R[A2] = a2; R[RA] = ra;
    if (!(x >> 31)) { R[A0] = (t >> 19) & 0xFFC; return R[V0] = R[t >> 31 ? S3 : S4] + R[A0]; }
    if (!(t >> 31)) {
        if (!(u >> 31) || !(w >> 31)) {
            R[A0] = !(u >> 31) ? (uint32_t)((int32_t)w >> 15) : (uint32_t)((int32_t)y >> 20);
            R[V0] = R[FP] + a2;
            put(R[V0], R[A0]);
            return R[V0];
        }
        if (!(y >> 31)) { R[A0] = (uint32_t)((int32_t)z >> 23); return R[V0] = R[S7] + R[A0]; }
        R[A0] = z << 2;
        return R[V0] = z >> 29 & 1;
    }
    R[A0] = m;
    if (!(u >> 31)) {
        v = get(R[S0] + ((m >> 6) & 0x1C) + 0x40);
        R[A0] = m & 0xFC;
        return R[V0] = v ? v + R[A0] + 0x40 : 0;
    }
    if (m == 0x87C) { R[S6] -= 4; return R[V0] = R[S6]; }
    R[A0] = m - 0x7C0;
    return R[V0] = R[S0] + R[A0];
}

/* 80038D88 and 80038DB0: a field of the object, or the top of its stack (popped, or pushed). */
static uint32_t field(uint32_t f, uint32_t ra, int grow)
{
    R[A0] = f; R[RA] = ra;
    if (f == 0x1F) {
        if (grow) { R[V0] = R[S6]; R[S6] += 4; } else { R[S6] -= 4; R[V0] = R[S6]; }
        return R[V0];
    }
    R[A0] = f * 4 + 0x40;
    return R[V0] = R[S0] + R[A0];
}
static uint32_t peek(uint32_t f) { return get(f == 0x1F ? R[S6] - 4 : R[S0] + f * 4 + 0x40); } /* the same, read without popping */

/* 800397CC: sine of an angle of 4,096 to the turn, from a table of a quarter turn (another than sine_cosine's). */
static uint32_t sine(uint32_t a0, uint32_t ra)
{
    uint32_t a3 = a0 << 20, neg = a3 >> 31, v;

    R[A2] = SINES; R[RA] = ra;
    a3 <<= 1;
    if (!(a3 >> 31)) { a3 = (a3 >> 20) + R[A2]; v = get_s16(a3); }
    else { a3 = R[A2] - (a3 >> 20); v = get_s16(a3 + 0x1000); }
    R[A3] = a3;
    return R[A0] = neg ? 0 - v : v;
}

static void mul(uint32_t s, uint32_t t) { int64_t x = (int64_t)(int32_t)s * (int32_t)t; cpu.lo = (uint32_t)x; cpu.hi = (uint32_t)((uint64_t)x >> 32); }
static void sdiv(uint32_t s, uint32_t t) /* as the processor does it, also by 0 */
{
    if (t == 0) { cpu.lo = (int32_t)s < 0 ? 1 : 0xFFFFFFFFu; cpu.hi = s; }
    else if (s == 0x80000000u && t == 0xFFFFFFFFu) { cpu.lo = s; cpu.hi = 0; }
    else { cpu.lo = (uint32_t)((int32_t)s / (int32_t)t); cpu.hi = (uint32_t)((int32_t)s % (int32_t)t); }
}

/* The first part of the three "bring a value towards another" handlers (80039494, 8003952C, 800395E0): the
 * target and the step, from the instruction (step 256) or, with the operand code 0xBF0, both from the stack. */
static uint32_t towards_start(uint32_t back, uint32_t ra, int whole_step)
{
    uint32_t a1 = R[A1], v1 = ((a1 >> 12) & 0xFFF) - 0xBF0, a3 = 0x100;

    R[AT] = back; R[A0] = a1 >> 12; R[V1] = v1;
    if (!v1) {
        R[S6] -= 4; a3 = get(R[S6]);
        R[S6] -= 4; v1 = get(R[S6]);
        if (whole_step && (int32_t)a3 < 0) a3 = 0 - a3;
    } else v1 = operand(a1 >> 12, ra);
    R[A3] = a3; R[V1] = v1;
    return v1;
}

/* 0x31: the end of a script, or of a call inside one. Answers 1 if the run leaves (the way out sets v0). */
static int finish(void)
{
    uint32_t a2 = get(R[S7] + 8), a3 = (a2 >> 16) + 0x40, v0 = (uint32_t)-0x19, v1 = R[V1], a0;

    if (a2 >> 16) { /* back into the frame below: its stack, place, flags */
        R[S6] = (a2 & 0xFFFF) + 0x40 + R[S0];
        R[S5] = get(R[S7] + 4);
        a2 = get16(R[S7]);
        R[S7] = a3 + R[S0];
        a3 = 0xFFFF0000u;
        v1 = (R[S1] & a3) | a2;
        v0 = (uint32_t)-0xFF;
    }
    R[V1] = v1;
    if (R[S1] & 8) {
        a0 = 0xFF;
        if (R[S1] & 0x20) { put(R[S2], a0); v0 = (uint32_t)-0xFF; } else v0 = (uint32_t)-0x1A;
        R[A0] = a0; R[A2] = a2; R[A3] = a3; R[V0] = v0;
        return 1;
    }
    a3 = (int32_t)-0xFF < (int32_t)v0;
    if ((R[S1] & 1) | a3) {
        a0 = (int32_t)v0 < -0xFE;
        if ((R[S1] & 0x10) && a0) push(0);
        R[A0] = a0; R[A2] = a2; R[A3] = a3; R[V0] = v0;
        return 1;
    }
    R[A2] = 0xFFFF; R[A0] = v1 & 0xFFFF; R[A3] = a3; R[V0] = v0;
    if ((v1 & 0xFFFF) != 0xFFFF) R[S1] = v1;
    return 0;
}

/* The way out (80038EAC): the object keeps where its script is, and the caller gets its registers back. The answer is in v0
 * already. While checking, the comparison ends here and the original goes out. */
static __attribute__((noinline)) int leave(void)
{
    uint32_t *r = cpu.r, sp = r[SP], s0 = r[S0], i;
#ifndef R64_SMALL
    if (native_check) { r[A3] = LEAVE; return 1; }
#endif
    put(s0 + 0xC0, r[S5]); put(s0 + 0xBC, r[S6]); put(s0 + 0xC4, r[S7]);
    for (i = 0; i < 8; i++) r[S0 + i] = get(sp + 0x10 + i * 4);
    r[FP] = get(sp + 0x30);
    native_next = r[RA] = get(sp + 0x34);
    r[SP] = sp + 0x3C;
    return 1;
}

/* A new frame for a call inside the script (0x3B, 0x47): the flags, where to come back and the old frame,
 * as distances from the stack's start, and `count` words of arguments already pushed. */
static void enter_frame(uint32_t count)
{
    uint32_t a2 = R[S6] - (count << 2) - R[S0] - 0x40, a3 = (R[S7] - R[S0] - 0x40) << 16;

    put(R[S6], R[S1]);
    put(R[S6] + 4, R[S5]);
    R[S7] = R[S6];
    put(R[S6] + 8, a2 | a3);
    R[S6] += 12;
    R[A3] = a3;
}

#ifndef R64_SMALL
static unsigned long done_by[256], left_at[256], runs, asked;
static unsigned seen; /* instructions done here whose handler is a block of its own: for the check */
#define COUNT(x) (x)
#else
#define COUNT(x) ((void)0)
#endif

#ifdef N64
#define CALL_GAME_(f) ({ extern uint32_t f_##f(uint32_t) __attribute__((weak)); f_##f(0); })
#else
#define CALL_GAME_(f) recomp_call(0x##f##u)
#endif
#define CALL_GAME(f) CALL_GAME_(f)
#define ADDRESS_(f) 0x##f##u
#define ADDRESS(f) ADDRESS_(f)
uint32_t recomp_call(uint32_t t);
/* The handler of a busy instruction that calls the game's code, with that call made in C. 0: done, on with the loop. 1: leave
 * the run, by a3. 2: the call did not come back (an interrupt, a new video frame); native_next is where to go on, and what
 * is left of the handler is done when the game comes in again by one of the ways below. */
static __attribute__((noinline)) int call_out(uint32_t op)
{
    uint32_t *r = cpu.r, s0 = r[S0], p;
    if (op == 0x49) { /* machine code inside the script */
        r[RA] = P(0x800398F0u);
#ifdef N64
        interp_until_tick = kept_countdown;
#endif
        p = level_call_script(r[S5]);
#ifdef N64
        kept_countdown = interp_until_tick;
#endif
        if (p != P(0x800398F0u)) { native_next = p; return 2; }
        if (!r[S5] && finish()) return leave();
        return 0;
    }
    put(s0 + 0xBC, r[S6]); put(s0 + 0xC4, r[S7]);
    r[A0] = s0;
    if (op == 0x1C) {
        r[RA] = P(0x80039388u);
#if defined R64_SMALL && !defined SECOND_SCRIPT
        p = script_question() ? P(0x80039388u) : ({ extern uint32_t f_80035D08(uint32_t) __attribute__((weak)); f_80035D08(0); });
#else
        p = CALL_GAME(QUESTION);
#endif
        if (p != P(0x80039388u)) { native_next = p; return 2; }
        r[S3] = get(get(s0 + 0x14) + 0x18); r[S4] = get(get(s0 + 0x10) + 0x18);
        r[S6] = get(s0 + 0xBC);
        return 0;
    }
    r[A2] = r[S1]; r[A3] = r[S2]; /* 0x39 */
    r[V0] = ADDRESS(SHOW_FRAME); r[RA] = P(0x80038E10u);
#if defined R64_SMALL && !defined SECOND_SCRIPT
    script_show_frame(); /* one of ours that always does the whole job */
    p = P(0x80038E10u);
#else
    p = CALL_GAME(SHOW_FRAME);
#endif
    if (p != P(0x80038E10u)) { native_next = p; return 2; }
    r[S5] = get(s0 + 0xC0); r[S6] = get(s0 + 0xBC); r[S7] = get(s0 + 0xC4);
    if (r[V0]) return leave();
    return 0;
}

#ifndef SECOND_SCRIPT
/* 0x51: a line between two places, with a colour of the object's at each end, half seen through: projected with the camera's
 * matrix and hooked into the ordering table at the depth of its first end, behind the command that says how to mix. */
static void line_drawn(uint32_t w)
{
    enum { VIEW = 0x80065CB0, CLOCK = 0x80061A78, FARTHEST = 0x1FFC };
    uint32_t *r = cpu.r, s0 = r[S0], ends[2], cam[3], block, out, slot, i, j;

    ends[1] = r[V1] = place(w >> 12, 0x1C, P(0x80039C84u));
    ends[0] = place(w, 0x18, P(0x80039C94u));
    for (i = 0; i < 5; i++) gte_write(32 + (int)i, get(VIEW + i * 4));
    for (i = 0; i < 3; i++) { gte_write(37 + (int)i, 0); cam[i] = get(VIEW + 0x14 + i * 4); }
    for (i = 0; i < 2; i++) {
        uint32_t v[3];
        for (j = 0; j < 3; j++) v[j] = (uint32_t)((int32_t)get(ends[i] + j * 4) >> 8) - cam[j];
        gte_write((int)i * 2, (v[0] & 0xFFFF) | v[1] << 16);
        gte_write((int)i * 2 + 1, v[2]);
    }
    gte_command(0x4A280030);
#define COLOUR(at) (mem_r8(at) | mem_r8((at) + 2) << 8 | mem_r8((at) + 4) << 16)
    r[T0] = COLOUR(s0 + 0x28) | 0x52000000;
    r[T1] = COLOUR(s0 + 0x34);
    block = get(CLOCK + 12); out = get(block + 8);
    r[15] = gte_read(18);
    slot = get(s0 + 0x118) + 0x770 - (gte_read(17) >> 6);
    slot = (int32_t)slot < 0 ? 0 : slot << 2;
    if ((int32_t)(slot - FARTHEST) > 0) slot = FARTHEST;
    slot += block;
    put(out + 4, r[T0]); put(out + 8, gte_read(12)); put(out + 12, r[T1]); put(out + 16, gte_read(13));
    r[T1] = get(slot + 0x20) | 0x04000000;
    put(out, r[T1]);
    r[T2] = 0x02000000 | (out & 0xFFFFFF);
    out += 20;
    put(out + 4, 0xE1000A20); put(out + 8, 0); put(out, r[T2]);
    r[12] = out & 0xFFFFFF;
    put(slot + 0x20, r[12]);
    out += 12;
    put(block + 8, out);
    r[AT] = CLOCK; r[11] = block; r[13] = out; r[14] = slot; /* t3, t5, t6 */
}

#endif

/* The instructions that hardly run (one in six of those that call the game, one in thirty of all): kept out of the loop. Most only hand the
 * object over to a routine of the game's, by one of the two doors: the second (YES_LEAVES) gives it the run's flags and
 * place for the answer besides, and leaves the run if it answers other than 0. Answers as call_out. While checking, the
 * check goes as far as the call (stop_at). */
#ifndef R64_SMALL
static uint32_t stop_at;
#endif
enum { YES_LEAVES = 1 };
static const struct { uint8_t op, door; uint16_t routine; } doors[] = { /* the most used first */
    DOORS_LIST
};
static __attribute__((noinline)) int rare(uint32_t op, uint32_t w)
{
    uint32_t *r = cpu.r, s0 = r[S0], to, back, p, i;

    switch (op) {
    case 0x1A: /* what buttons are held or just pressed, pushed */
        r[A0] = w & 0x1FFFFF; r[A1] = 0;
        to = BUTTONS; back = P(0x80039338u);
        break;
    case 0x1D: /* a wave between 0 and the second operand, by the time given in the first: 0x1000 plus a sine, times it */
        r[V1] = operand(w >> 12, P(0x800393A8u)); r[V0] = operand(w, P(0x800393B4u)) << 11;
        sdiv(r[V0], r[V1]);
        i = (0xFFFF < (int32_t)r[V1]) * 2;
        p = sine(cpu.lo - 0x400, P(0x800393D0u)) + 0x1000;
        mul((uint32_t)((int32_t)p >> i), r[V1]); /* a large one loses its last bits before */
        r[AT] = 13 - i;
        push(r[A0] = (uint32_t)((int32_t)cpu.lo >> r[AT]));
        return 0;
    case 0x2D: /* the way from here to there, as an angle, pushed: across at the second operand's place, ahead the first's value */
        r[V1] = operand(w >> 12, P(0x80039830u));
        r[A0] = get(place(w, 0x18, P(0x80039840u))); r[A1] = r[V1];
        to = DIRECTION; back = P(0x8003984Cu);
        break;
    case 0x2E: /* a place, turned as the camera is, written to another */
        r[V1] = place(w >> 12, 0x1C, P(0x80039BF8u));
        r[A1] = destination(w << 21, P(0x80039C04u));
        { /* read first: a number written in the instruction is kept just before */
            const uint32_t v[3] = { get(r[V1]), get(r[V1] + 4), r[A2] = get(r[V1] + 8) };
            for (i = 0; i < 3; i++) put(r[FP] + 0x20 + i * 4, v[i]);
        }
        r[A0] = r[V1];
        to = TURNED; back = P(0x80039C28u);
        break;
#ifndef SECOND_SCRIPT
    case 0x51:
        line_drawn(w);
        return 0;
#endif
    default:
        put(s0 + 0xBC, r[S6]); put(s0 + 0xC4, r[S7]);
        r[A0] = s0;
        if (op == 0x3D || op == 0x3E) { to = SPAWNED; back = P(0x80039BD0u); }
        else {
            for (i = 0; doors[i].op != op; i++) ;
            to = 0x80030000u | doors[i].routine;
            back = doors[i].door == YES_LEAVES ? P(0x80038E10u) : P(0x80038DE8u);
            r[doors[i].door == YES_LEAVES ? V0 : A3] = to;
        }
        if (back != P(0x80038DE8u)) { r[A2] = r[S1]; r[A3] = r[S2]; }
    }
    r[RA] = back;
#ifndef R64_SMALL
    if (native_check) { stop_at = to; return 1; }
#endif
    p = recomp_call(to);
    if (p != back) { native_next = p; return 2; }
    if (back == P(0x80039338u) || back == P(0x8003984Cu)) push(r[V0]);
    if (op == 0x1A || op == 0x2D || op == 0x2E) return 0;
    if (back == P(0x80039BD0u)) r[S1] = get(r[FP] + 0x48);
    r[S5] = get(s0 + 0xC0); r[S6] = get(s0 + 0xBC); r[S7] = get(s0 + 0xC4);
    if (back != P(0x80038DE8u) && r[V0]) return leave();
    return 0;
}

/* A script may wait in a loop for something that only an interrupt changes: now and then the clock is asked, as at the start of
 * a block, and an interrupt let in. 1: the game goes on at native_next, and comes back by script_back_plain. The time
 * charged is that of the block there and of one instruction, more or less. */
static __attribute__((noinline)) int clock_asked(void)
{
    enum { NOTHING_LEFT_TO_DO = P(0x80039C28), ONE_MORE = 24 };
    int leaves;
#ifdef N64
    interp_until_tick = kept_countdown;
#endif
    interp_until_tick -= ONE_MORE + (int)recomp_code(NOTHING_LEFT_TO_DO);
    leaves = interp_until_tick <= 0 && block_slow(NOTHING_LEFT_TO_DO);
#ifdef N64
    kept_countdown = interp_until_tick;
#endif
    if (leaves) native_next = interp_leave;
#ifndef R64_SMALL
    asked++;
#endif
    return leaves;
}

/* From the loop head on: instructions one after the other until one is not done here. Answers 1 with a3 at
 * the original handler for that one, or at the way out. */
static int loop(void)
{
    uint32_t *r = cpu.r, s5, s0, fp, table;
    static uint32_t last_table;
    static int last_ok;
    int n = 0, fast_table, s0_ok, out;

again: /* and after a call: nothing kept in C is good any more */
    s5 = r[S5]; s0 = r[S0]; fp = r[FP];
    table = __builtin_expect(fp == 0x1F800000u, 1) ? mem_r32(0x1F80005Cu) : get(fp + 0x5C);
    if (__builtin_expect(table != last_table, 0)) {
        uint32_t k, ok = table_ok;
        for (k = 0; ok && k < TABLE_LEN; k++)
            if (get(table + k * 4) != HEAD + op_off[k]) ok = 0;
        last_table = table;
        last_ok = (int)ok;
    }
    fast_table = last_ok;
#if defined N64 && defined HAND
    s0_ok = RAM_OK(s0 + 0xC0);
#else
    s0_ok = 0; (void)s0_ok;
#endif
    for (;;) {
        uint32_t w = get_ram(s5), op = w >> 24, h, v0, v1, a0, a2, a3;

        s5 += 4;
        if (__builtin_expect(!fast_table || op >= TABLE_LEN, 0)) {
            h = get(table + ((w >> 22) & 0x3FC));
            COUNT(left_at[op]++);
            h = HEAD + op_off[op];
            goto hand_over;
        }
        if (__builtin_expect(n++ >= (int)CAP && op != 0x2F, 0)) {
            if (native_check) { h = HEAD + op_off[op]; goto hand_over; }
            r[S5] = s5 - 4; /* not begun yet */
            if (clock_asked()) return 1;
            n = 0;
            goto again;
        }
        /* Keep s0 + 0xC0 up to date before calling helpers that may read field 0x20 / self-links. */
#if defined N64 && defined HAND
        if (__builtin_expect(s0_ok, 1)) mem_w32(s0 + 0xC0, s5); else put(s0 + 0xC0, s5);
#else
        put(s0 + 0xC0, s5);
#endif
        switch (op) {
        /* two operands, the result pushed: the second operand (low bits) in v0, the first in v1 */
#define TWO(op_n, h) case op_n: v1 = operand(w >> 12, (h) + 8); r[V1] = v1; v0 = operand(w, (h) + 0x14);
        TWO(0x00, P(0x80038EE8u)) r[S6] += 4; v1 = v0 + v1; break;
        TWO(0x01, P(0x80038F0Cu)) r[S6] += 4; v1 = v0 - v1; break;
        TWO(0x02, P(0x80038F30u)) r[S6] += 4; mul(v1, v0); v1 = cpu.lo; break;
        TWO(0x03, P(0x80038F58u)) r[S6] += 4; sdiv(v0, v1); v1 = cpu.lo; break;
        TWO(0x0D, P(0x80038F80u)) r[S6] += 4; sdiv(v0, v1); v1 = cpu.hi; break;
        TWO(0x05, P(0x80038FC8u)) r[S6] += 4; if (v1) v1 = v0; break;
        case 0x06: case 0x08: v1 = operand(w >> 12, P(0x80038FF0u) + 8); r[V1] = v1; v0 = operand(w, P(0x80038FF0u) + 0x14); r[S6] += 4; v1 |= v0; break;
        TWO(0x04, P(0x80039014u)) r[S6] += 4; v1 = v0 == v1; break;
        TWO(0x09, P(0x8003903Cu)) r[S6] += 4; v1 = (int32_t)v0 < (int32_t)v1; break;
        TWO(0x0A, P(0x80039060u)) r[S6] += 4; v1 = !((int32_t)v1 < (int32_t)v0); break;
        TWO(0x0B, P(0x80039088u)) r[S6] += 4; v1 = (int32_t)v1 < (int32_t)v0; break;
        TWO(0x0C, P(0x800390ACu)) r[S6] += 4; v1 = !((int32_t)v0 < (int32_t)v1); break;
        TWO(0x07, P(0x800390F4u)) r[S6] += 4; v1 &= v0; break;
        TWO(0x0E, P(0x80039118u)) r[S6] += 4; v1 ^= v0; break;
        TWO(0x0F, P(0x8003913Cu)) r[S6] += 4; r[V0] = v1 & v0; v1 = (r[V0] ^ v1) == 0; break;
        TWO(0x10, P(0x80039168u)) { /* a random number between the two: the game's generator, two words at 80060A2C */
            uint32_t at = CHANCE, s1 = get(at + 4), s0 = get(at);
            a2 = s1 << 24; s1 >>= 8; a3 = s0 + s1; s0 = (s0 >> 8) | a2; a2 = s0 >> 8; a3 = (a3 + a2) << 24; s1 |= a3;
            a2 = v1 - v0;
            if (a2) { cpu.lo = s1 / a2; cpu.hi = s1 % a2; } else { cpu.lo = 0xFFFFFFFFu; cpu.hi = s1; }
            put(at + 4, s1); put(at, s0);
            r[AT] = at; r[A1] = s1; r[A0] = s0; r[A2] = a2; r[A3] = a3;
            r[S6] += 4; v1 = cpu.hi + v0; break;
        }
        TWO(0x15, P(0x80039210u)) /* shift left, or right by minus that */
            a0 = v0 << (v1 & 31);
            if ((int32_t)v1 < 0) { v1 = 0 - v1; a0 = (uint32_t)((int32_t)v0 >> (v1 & 31)); }
            r[V1] = v1; push(a0); goto next;
        TWO(0x20, P(0x80039454u)) v0 = (uint32_t)(((int32_t)v0 >> 8) << 2) + get(r[FP] + 0x58); r[A0] = get(r[FP] + 0x58); put(v0, v1); r[V0] = v0; goto next;
        TWO(0x2A, P(0x80039724u)) v0 += (v1 >> 8) << 2; v1 = get(v0); r[V0] = v0; r[S6] += 4; break;
        TWO(0x4E, P(0x80039754u)) v0 += (v1 >> 8) << 2; r[S6] -= 4; v1 = get(r[S6]); put(v0, v1); r[V0] = v0; r[V1] = v1; goto next;
        TWO(0x21, P(0x80039858u)) v1 <<= 20; r[V1] = v1; v0 = (uint32_t)((int32_t)(v1 - (v0 << 20)) >> 20); r[V0] = v0; push(v0); goto next;
#undef TWO
        /* one operand, written somewhere */
#define ONE(op_n, h) case op_n: v1 = operand(w >> 12, (h) + 8); v0 = destination(w << 21, (h) + 0x14);
        ONE(0x11, P(0x800391D4u)) goto there;
        ONE(0x12, P(0x80038FA8u)) v1 = v1 == 0; goto there;
        ONE(0x17, P(0x800390D4u)) v1 = ~v1; goto there;
        ONE(0x19, P(0x800392FCu)) if ((int32_t)v1 < 0) { put(v0, v1); v1 = 0 - v1; } goto there;
        ONE(0x27, P(0x800396DCu)) a2 = get(get(r[S0] + 0xC) + 0x24); r[A2] = a2; v1 = ((v1 >> 8) << 2) + a2; goto there;
        ONE(0x2B, P(0x80039784u)) r[V1] = v1; put(v0, sine(v1, P(0x80039784u) + 0x1C)); goto next;
        ONE(0x2C, P(0x800397A8u)) r[V1] = v1; put(v0, sine(v1 + 0x400, P(0x800397A8u) + 0x1C)); goto next;
#undef ONE
        case 0x2F: goto next; /* does nothing */
        case 0x14: /* the address of an operand, written somewhere */
            v1 = place(w >> 12, 0x1C, P(0x800391F0u) + 0xC); v0 = destination(w << 21, P(0x800391F0u) + 0x18); goto there;
        case 0x16: /* push an operand, and the value at another operand's address if it has one */
            v1 = place(w >> 12, 0x1C, P(0x80039240u) + 0xC); r[V1] = v1;
            v0 = operand(w, P(0x80039240u) + 0x18);
            if (v1) r[A0] = get(v1);
            push(v0);
            if (v1) push(r[A0]);
            goto next;
        case 0x26: /* push the addresses of two operands, the second only if it has one */
            v1 = place(w >> 12, 0x1C, P(0x80039280u) + 0xC); r[V1] = v1;
            v0 = place(w, 0x18, P(0x80039280u) + 0x1C);
            push(v0);
            if (v1) push(v1);
            goto next;
        case 0x18: /* the address of a place in the object's code (or 0), pushed */
            v0 = field((w >> 18) & 0x3F, P(0x800392B8u) + 0xC, 1);
            v1 = w & 0x3FFF; a0 = 0;
            if (v1 != 0x3FFF) { a0 = get(r[S0] + (w & 0x4000 ? 0x14 : 0xC)); v1 <<= 2; a0 = get(a0 + 0x14) + v1; }
            r[V1] = v1; r[A0] = a0; put(v0, a0); goto next;
        case 0x1B: /* the first plus the second times a factor the game keeps, in 1,024ths */
            a3 = get(r[FP] + 0x54); r[A3] = a3;
            v1 = operand(w >> 12, P(0x80039344u) + 0xC); r[V1] = v1; v0 = operand(w, P(0x80039344u) + 0x18);
            mul(v1, a3); a0 = (uint32_t)((int32_t)cpu.lo >> 10) + v0; r[A0] = a0; push(a0); goto next;
        case 0x1E: /* the remainder of (first + a number the game keeps) over the second */
            a3 = get(r[FP] + 0x50); r[A3] = a3;
            v1 = operand(w >> 12, P(0x800393FCu) + 0xC); r[V1] = v1; v0 = operand(w, P(0x800393FCu) + 0x18);
            v1 += a3; sdiv(v1, v0); v1 = cpu.hi; r[S6] += 4; break;
        case 0x1F: /* a word of a table the game keeps, by the operand's whole part */
            v0 = operand(w, P(0x8003942Cu) + 8); a0 = get(r[FP] + 0x58); r[A0] = a0;
            v0 = get((uint32_t)(((int32_t)v0 >> 8) << 2) + a0); r[V0] = v0; push(v0); goto next;
        case 0x22: /* bring a value towards another by a step, never past it */
            r[A1] = w; v1 = towards_start(P(0x80039488u), P(0x800394B4u), 1); a3 = r[A3];
            v0 = operand(w, P(0x800394E0u));
            a2 = v1 - v0; r[A2] = a2;
            if ((int32_t)a2 >= 0) a0 = (int32_t)(a2 - a3) <= 0 ? v1 : v0 + a3;
            else a0 = (int32_t)(a2 + a3) >= 0 ? v1 : v0 - a3;
            r[V1] = v1; r[A0] = a0; push(a0); goto next;
        case 0x25: /* the same for an angle, the step scaled by a factor the game keeps */
            r[A1] = w; v1 = towards_start(P(0x80039520u), P(0x8003954Cu), 0); a3 = r[A3];
            v0 = operand(w, P(0x8003956Cu));
            a2 = get(r[FP] + 0x54);
            mul(a2, a3);
            a2 = (uint32_t)((int32_t)((v1 << 20) - (v0 << 20)) >> 20);
            a3 = (uint32_t)((int32_t)cpu.lo >> 10);
            a0 = ((int32_t)a2 < 0 ? 0 - a2 : a2) - a3;
            if ((int32_t)a0 <= 0) a0 = v1;
            else a0 = ((int32_t)a2 >= 0 ? v0 + a3 : v0 - a3) & 0xFFF;
            r[V1] = v1; r[A0] = a0; r[A2] = a2; r[A3] = a3; push(a0); goto next;
        case 0x13: { /* a value that bounces between 0 and a limit: moved by a step, turned back at the ends */
            uint32_t at;
            r[A1] = w; v1 = towards_start(P(0x800395D4u), P(0x80039600u), 0); a3 = r[A3];
            v0 = place(w, 0x18, P(0x80039624u));
            at = get(v0);
            if ((int32_t)v1 >= 0) {
                a0 = at - v1 + a3;
                a2 = (int32_t)a0 < 0 ? at + a3 : (a3 << 1) - v1;
                a0 = (int32_t)a2 >= 0 ? a2 : 0 - a2;
            } else {
                a0 = at - v1 - a3;
                a2 = (int32_t)a0 > 0 ? at - a3 : 0 - v1 - a3 - a3;
                a0 = (int32_t)a2 > 0 ? 0 - a2 : a2;
            }
            put(v0, a2);
            r[V1] = v1; r[A0] = a0; r[A2] = a2; push(a0); goto next;
        }
        case 0x23: /* a half-word of a linked object, pushed */
            a0 = get(r[S0] + ((w >> 10) & 0x1C) + 0x40); r[A0] = a0;
            v1 = (uint32_t)get_s16(((w >> 14) & 0x7E) + a0 + 0x20); r[S6] += 4; break;
        case 0x24: /* and written */
            v0 = operand(w, P(0x800396B0u) + 8);
            a0 = get(r[S0] + ((w >> 10) & 0x1C) + 0x40); r[A0] = a0;
            v1 = ((w >> 14) & 0x7E) + a0; r[V1] = v1;
            put16(v1 + 0x20, v0); goto next;
        case 0x31: /* end of a script or of a call inside one */
            COUNT(done_by[op]++); COUNT(seen++);
            r[A1] = w; r[S5] = s5; if (finish()) return leave(); s5 = r[S5];
            continue;
        case 0x32: /* jump, and drop words from the stack */
            s5 += (uint32_t)((int32_t)(w << 22) >> 20); r[A3] = (w >> 8) & 0x3C; r[S6] -= r[A3]; goto next;
        case 0x33: case 0x34: /* the same if a field (or the stack's top, popped) is not 0, or is 0 */
            h = op == 0x33 ? P(0x80039AC8u) : P(0x80039AF8u);
            v0 = field((w >> 14) & 0x3F, h + 0xC, 0); a0 = get(v0); r[A0] = a0;
            r[A3] = (uint32_t)((int32_t)(w << 22) >> 20);
            if (!a0 == (op == 0x34)) { s5 += r[A3]; r[A3] = (w >> 8) & 0x3C; r[S6] -= r[A3]; }
            goto next;
        case 0x36: case 0x37: /* calls a routine of the game if a field is not 0 (or is 0): that is the original's */
            h = op == 0x36 ? P(0x80039B28u) : P(0x80039B50u);
            if (!peek((w >> 14) & 0x3F) == (op == 0x36)) {
                v0 = field((w >> 14) & 0x3F, h + 0xC, 0); r[A0] = get(v0);
                r[A3] = (w >> 8) & 0x3C; r[S6] -= r[A3]; goto next;
            }
            field((w >> 14) & 0x3F, h + 0xC, 0);
            goto seldom;
        case 0x3B: /* a call inside the script, to a place in this object's code or another's */
            a0 = w & 0x3FFF;
            r[S5] = s5; enter_frame((w >> 20) & 0xF);
            s5 = a0 - 0x3FFF; v0 = w & 0x4000;
            if (s5) { v0 = get(get(r[S0] + (v0 ? 0x14 : 0xC)) + 0x14); a0 <<= 2; s5 = v0 + a0; }
            r[A0] = a0; r[V0] = v0; r[A2] = ~9u; r[S1] &= ~9u; goto next;
        case 0x47: /* the same to an address held in an operand, or drop the arguments if it is 0 */
            v1 = operand(w >> 12, P(0x80039978u) + 8); r[V1] = v1;
            v0 = place(w, 0x18, P(0x80039978u) + 0x18);
            a2 = (uint32_t)((int32_t)v1 >> 8); r[A2] = a2;
            if (v0 && (a0 = get(v0)) != 0) {
                r[S5] = s5; enter_frame(a2);
                s5 = a0; r[A0] = a0; r[A2] = ~9u; r[S1] &= ~9u;
            } else {
                r[A0] = v1 << 2; r[S6] -= r[A0];
            }
            goto next;
        case 0x49:
            /* fall through */
        case 0x1C: case 0x39:
#ifndef R64_SMALL
            if (native_check) goto others; /* check() compares up to here */
#endif
            r[A1] = w; r[S5] = s5; r[A0] = table; r[A3] = HEAD + op_off[op];
            COUNT(done_by[op]++);
            out = call_out(op);
            if (!out) goto again;
            return 1;
        case 0x1A: case 0x1D: case 0x28: case 0x29: case 0x2D: case 0x2E: case 0x30: case 0x35: case 0x38: case 0x3A: case 0x3C: case 0x3D: case 0x3E: case 0x3F:
        case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x48: case 0x4A: case 0x4B: case 0x4C: case 0x4D: case 0x4F: case 0x50: case 0x51: seldom:
            r[A1] = w; r[S5] = s5; r[A0] = table; r[A3] = HEAD + op_off[op];
            COUNT(done_by[op]++);
            out = rare(op, w);
            if (out) return 1;
            COUNT(seen++);
            goto again;
        default: others: __attribute__((unused)); /* the N64 never goes there */
            COUNT(left_at[op]++);
            h = HEAD + op_off[op];
            goto hand_over;
        }
        r[V1] = v1; put(r[S6] - 4, v1); /* the result, on the stack (s6 has grown already) */
        goto next;
there:
        r[V1] = v1; put(r[V0], v1); /* the result, where the destination operand says */
next:
        COUNT(done_by[op]++); COUNT(seen++);
        continue;
hand_over:
#ifdef R64_SMALL
        fatal("instruction %02X of a script, at %08X: there is no such one", (unsigned)op, (unsigned)s5 - 4);
#endif
        r[A1] = w; r[S5] = s5; r[A0] = table; r[A3] = h;
        put(s0 + 0xC0, s5);
        return 1;
    }
}

/* The ways in. Each does what the original does from its address up to the loop head, then the loop. */
#ifndef R64_SMALL
static int run(uint32_t at)
{
    uint32_t *r = cpu.r;

    if (!ready()) return 0;
    switch (at) {
    case P(0x80038E28u): /* the start: save the registers it uses, take the object's state */
        r[SP] -= 0x3C;
        put(r[SP] + 0x10, r[S0]); put(r[SP] + 0x14, r[S1]); put(r[SP] + 0x18, r[S2]); put(r[SP] + 0x1C, r[S3]);
        put(r[SP] + 0x20, r[S4]); put(r[SP] + 0x24, r[S5]); put(r[SP] + 0x28, r[S6]); put(r[SP] + 0x2C, r[S7]);
        put(r[SP] + 0x30, r[FP]); put(r[SP] + 0x34, r[RA]);
        r[S0] = r[A0]; r[S1] = r[A1]; r[S2] = r[A2]; r[FP] = 0x1F800000u;
        r[S5] = get(r[S0] + 0xC0); r[S6] = get(r[S0] + 0xBC); r[S7] = get(r[S0] + 0xC4);
        r[S3] = get(get(r[S0] + 0x14) + 0x18); r[S4] = get(get(r[S0] + 0x10) + 0x18);
        break;
    case P(0x80038E10u): /* back from a routine of the game: a non-zero answer leaves the run */
    case P(0x80039BD0u):
        if (r[V0] && native_check) return 0;
        if (at == P(0x80039BD0u)) r[S1] = get(r[FP] + 0x48);
        if (r[V0]) { r[S5] = get(r[S0] + 0xC0); r[S6] = get(r[S0] + 0xBC); r[S7] = get(r[S0] + 0xC4); return leave(); }
        /* fall through */
    case P(0x80038DE8u): /* back from a routine: the stack, place and frame as the routine left them in the object */
        r[S5] = get(r[S0] + 0xC0); r[S6] = get(r[S0] + 0xBC); r[S7] = get(r[S0] + 0xC4);
        break;
    case P(0x800398F0u): /* back from machine code inside the script: it leaves s5 at 0 to end the script */
        if (!r[S5]) {
            if (finish()) return leave();
        }
        break;
    case P(0x80039338u): case P(0x8003984Cu): /* back from a routine whose answer is pushed */
        push(r[V0]);
        break;
    case P(0x80039388u): /* back from a routine that may have changed the object's code: its tables again */
        r[S3] = get(get(r[S0] + 0x14) + 0x18); r[S4] = get(get(r[S0] + 0x10) + 0x18);
        r[S6] = get(r[S0] + 0xBC);
        break;
    case P(0x80039C28u):
        break;
    default:
        return 0;
    }
    COUNT(runs++);
    return loop();
}

#endif
#ifndef R64_SMALL
#include <stdlib.h>
static unsigned long tried, compared, wrong;

static void report(void)
{
    unsigned long done = 0, left = 0;
    int k;
    for (k = 0; k < 256; k++) done += done_by[k], left += left_at[k];
    printf("script interpreter by hand: %lu ways in, %lu instructions done, %lu handed to the original, the clock asked %lu times", runs, done, left, asked);
    if (native_check) printf("; %lu compared, %lu different", compared, wrong);
    printf("\n  handed over, by instruction:");
    for (k = 0; k < 256; k++) if (left_at[k]) printf(" %02X:%lu", k, left_at[k]);
    printf("\n");
}

/* See the top of the file. Answers 0 with everything as it was. Memory: one copy before, the words ours wrote
 * listed as it writes them, and one comparison of the whole of it after the original's run. */
static int check(uint32_t at)
{
    static uint8_t *before, *ours_wrote;
    static uint8_t s_before[sizeof scratch], s_mine[sizeof scratch];
    static uint32_t mine_val[4096];
    Cpu was = cpu, mine;
    uint8_t noting = mem_dirty_on;
    int until = interp_until_tick, held = interp_held, compiled = interp_compiled, i, leaving, n;
    uint64_t base = interp_count_base;
    union interp_event event = interp_event;
    uint32_t target, pc = at, a, p, bad = 0, ours_v = 0, orig_v = 0;
    unsigned want, landed = 0;
    long step;
    const char *what = "";

    if (!before && (!(before = malloc(RAM_SIZE)) || !(ours_wrote = calloc(RAM_SIZE / 4, 1)))) fatal("no memory for the check");
    mem_dirty_on = 0; /* natives.c would note these pages: they are all put back below */
    memcpy(before, ram, RAM_SIZE); memcpy(s_before, scratch, sizeof scratch);
    seen = 0; logged = 0; logging = 1; stop_at = 0;
    i = run(at);
    logging = 0;
    if (logged >= 4096) fatal("script native: more than 4,096 words written in one call");
    if (!i) {
        mem_dirty_on = noting;
        if (memcmp(&was, &cpu, sizeof cpu) || logged || memcmp(s_before, scratch, sizeof scratch)) fatal("script native at %08X answered 0 after changing something", (unsigned)at);
        return 0;
    }
    tried++;
    mine = cpu; memcpy(s_mine, scratch, sizeof scratch);
    n = logged;
    for (i = 0; i < n; i++) { mine_val[i] = ram_r32(ram + log_at[i]); ours_wrote[log_at[i] >> 2] = 1; }
    for (i = 0; i < n; i++) memcpy(ram + log_at[i], before + log_at[i], 4);
    leaving = mine.r[A3] == LEAVE;
    target = stop_at ? stop_at : mine.r[A3];
    want = seen + !leaving;

    /* the original, from the same place, interpreted a block at a time, no time passing, no interrupt */
    memcpy(scratch, s_before, sizeof scratch);
    cpu = was;
    cpu.cop0[12] &= ~1u;
    interp_compiled = 0;
    interp_until_tick += 1 << 28;
    for (step = 0; step < 1000000; step++) {
        interp_run(pc, 1);
        pc = interp_pc;
        if (pc == cpu.r[A3] && cpu.r[A0] == get(cpu.r[FP] + 0x5C) && cpu.r[A1] == get(cpu.r[S5] - 4)) landed++;
        if (pc == target && (landed == want || (stop_at && cpu.r[S5] == mine.r[S5]))) break; /* at a routine's door the place in the script says it too: some handlers go by in one block with the jump to them */
    }
    interp_flush_load();
    interp_compiled = compiled; interp_until_tick = until; interp_held = held; interp_count_base = base; interp_event = event;
    cpu.cop0[12] = was.cop0[12];

    if (step == 1000000) { what = "where it stops: the original never got there"; bad = 1; }
    for (i = 1; !bad && i < 32; i++) if (mine.r[i] != cpu.r[i] && !(i == A3 && leaving)) { what = "register"; bad = (uint32_t)i; ours_v = mine.r[i]; orig_v = cpu.r[i]; }
    if (!bad && (mine.hi != cpu.hi || mine.lo != cpu.lo)) { what = "hi or lo"; bad = 1; }
    if (!bad && memcmp(s_mine, scratch, sizeof scratch)) { what = "the scratchpad"; bad = 1; }
    for (i = n - 1; !bad && i >= 0; i--) /* the last value ours wrote to each word is the one that stays */
        if (ours_wrote[log_at[i] >> 2] == 1) {
            ours_wrote[log_at[i] >> 2] = 2;
            if (mine_val[i] != ram_r32(ram + log_at[i])) { what = "memory at"; bad = 0x80000000u + log_at[i]; ours_v = mine_val[i]; orig_v = ram_r32(ram + log_at[i]); }
        }
    for (p = 0; p < RAM_SIZE; p += 4096) { /* what the original changed: ours must have written it too; then put back */
        if (!memcmp(ram + p, before + p, 4096)) continue;
        for (a = p; !bad && a < p + 4096; a += 4)
            if (ram_r32(ram + a) != ram_r32(before + a) && !ours_wrote[a >> 2]) { what = "memory at"; bad = 0x80000000u + a; ours_v = ram_r32(before + a); orig_v = ram_r32(ram + a); }
        memcpy(ram + p, before + p, 4096);
    }
    for (i = 0; i < n; i++) ours_wrote[log_at[i] >> 2] = 0;
    compared++;
    if (bad && wrong++ < 10)
        printf("script native at %08X differs in %s %X (frame %lu, object %08X, ours %u instructions to %08X; ours %08X, the original %08X)\n", (unsigned)at, what, (unsigned)bad, hw_frames,
               (unsigned)was.r[at == P(0x80038E28u) ? A0 : S0], seen, (unsigned)target, (unsigned)ours_v, (unsigned)orig_v);

    /* and everything else back: the translated code does it for real */
    memcpy(scratch, s_before, sizeof scratch);
    cpu = was;
    mem_dirty_on = noting;
    return 0;
}
#endif

#ifndef R64_SMALL
static int way_in(uint32_t at)
{
    static int told;
    if (!told) { told = 1; atexit(report); }
    if (native_check) return check(at);
    return run(at);
}

int script_run(void) { return way_in(P(0x80038E28u)); }
int script_back_call(void) { return way_in(P(0x80038DE8u)); }
int script_back_routine(void) { return way_in(P(0x80038E10u)); }
int script_back_code(void) { return way_in(P(0x800398F0u)); }
int script_back_push(void) { return way_in(P(0x80039338u)); }
int script_back_reload(void) { return way_in(P(0x80039388u)); }
int script_back_answer(void) { return way_in(P(0x8003984Cu)); }
int script_back_flags(void) { return way_in(P(0x80039BD0u)); }
int script_back_plain(void) { return way_in(P(0x80039C28u)); }
#else
int script_run(void)
{
    uint32_t *r = cpu.r, sp, s0;
    if (!ready()) return 0;
    sp = r[SP] - 0x3C;
    r[SP] = sp;
#if defined N64 && defined HAND
    if (__builtin_expect(RAM_OK(sp) && RAM_OK(sp + 0x34), 1)) {
        mem_w32(sp + 0x10, r[S0]); mem_w32(sp + 0x14, r[S1]); mem_w32(sp + 0x18, r[S2]); mem_w32(sp + 0x1C, r[S3]);
        mem_w32(sp + 0x20, r[S4]); mem_w32(sp + 0x24, r[S5]); mem_w32(sp + 0x28, r[S6]); mem_w32(sp + 0x2C, r[S7]);
        mem_w32(sp + 0x30, r[FP]); mem_w32(sp + 0x34, r[RA]);
    } else
#endif
    {
        put(sp + 0x10, r[S0]); put(sp + 0x14, r[S1]); put(sp + 0x18, r[S2]); put(sp + 0x1C, r[S3]);
        put(sp + 0x20, r[S4]); put(sp + 0x24, r[S5]); put(sp + 0x28, r[S6]); put(sp + 0x2C, r[S7]);
        put(sp + 0x30, r[FP]); put(sp + 0x34, r[RA]);
    }
    s0 = r[A0]; r[S0] = s0; r[S1] = r[A1]; r[S2] = r[A2]; r[FP] = 0x1F800000u;
#if defined N64 && defined HAND
    if (__builtin_expect(RAM_OK(s0) && RAM_OK(s0 + 0xC4), 1)) {
        r[S5] = mem_r32(s0 + 0xC0); r[S6] = mem_r32(s0 + 0xBC); r[S7] = mem_r32(s0 + 0xC4);
        r[S3] = get_ram(mem_r32(s0 + 0x14) + 0x18); r[S4] = get_ram(mem_r32(s0 + 0x10) + 0x18);
    } else
#endif
    {
        r[S5] = get(s0 + 0xC0); r[S6] = get(s0 + 0xBC); r[S7] = get(s0 + 0xC4);
        r[S3] = get(get(s0 + 0x14) + 0x18); r[S4] = get(get(s0 + 0x10) + 0x18);
    }
    return loop();
}
int script_back_call(void)
{
    uint32_t *r = cpu.r, s0 = r[S0];
    if (!ready()) return 0;
#if defined N64 && defined HAND
    if (__builtin_expect(RAM_OK(s0 + 0xBC) && RAM_OK(s0 + 0xC4), 1)) {
        r[S5] = mem_r32(s0 + 0xC0); r[S6] = mem_r32(s0 + 0xBC); r[S7] = mem_r32(s0 + 0xC4);
    } else
#endif
    {
        r[S5] = get(s0 + 0xC0); r[S6] = get(s0 + 0xBC); r[S7] = get(s0 + 0xC4);
    }
    return loop();
}
static int told_to_leave(void)
{
    uint32_t *r = cpu.r, s0 = r[S0];
    r[S5] = get(s0 + 0xC0); r[S6] = get(s0 + 0xBC); r[S7] = get(s0 + 0xC4);
    return leave();
}
int script_back_routine(void)
{
    if (!ready()) return 0;
    return cpu.r[V0] ? told_to_leave() : script_back_call();
}
int script_back_flags(void)
{
    uint32_t *r = cpu.r;
    if (!ready()) return 0;
    r[S1] = __builtin_expect(r[FP] == 0x1F800000u, 1) ? mem_r32(0x1F800048u) : get(r[FP] + 0x48);
    return r[V0] ? told_to_leave() : script_back_call();
}
int script_back_code(void)
{
    if (!ready()) return 0;
    if (!cpu.r[S5] && finish()) return leave();
    return loop();
}
int script_back_push(void)
{
    if (!ready()) return 0;
    push(cpu.r[V0]);
    return loop();
}
int script_back_answer(void) { return script_back_push(); }
int script_back_reload(void)
{
    uint32_t *r = cpu.r, s0 = r[S0];
    if (!ready()) return 0;
    r[S3] = get_ram(get_ram(s0 + 0x14) + 0x18); r[S4] = get_ram(get_ram(s0 + 0x10) + 0x18);
    r[S6] = get_ram(s0 + 0xBC);
    return loop();
}
int script_back_plain(void)
{
    if (!ready()) return 0;
    return loop();
}
#endif
