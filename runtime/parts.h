/* For the functions rewritten by hand that call the game's own code (docs/11, "Functions that call the game").
 * Included in place of r64.h.
 *
 * Such a function cannot be done in one go: what it calls takes time, may be interrupted, and at every vertical
 * blank the whole pile of C calls is undone and built again from where the game was. So nothing may be kept in C
 * across a call. Ours keeps the game's own stack frame and saved registers, as the original has them at that moment,
 * and is one C function around a switch, with a case at each place where a call comes back:
 *
 *     uint32_t some_function(uint32_t pc)          pc: 0 at the start, or one of those places
 *     {
 *         switch (pc) {
 *         case 0:  ...  CALL(80012345, 2, 80054321);  ...  return done;
 *         }
 *     }
 *
 * CALL(function, how many arguments, where it returns to). Usually the callee comes straight back and the C goes on
 * after CALL; when it does not, the address it left for is handed up, and the game comes in again by the case. After
 * a CALL, then, only what is in the game's registers and memory counts: every C variable must be read again.
 *
 * With R64_NATIVE=check, CALL stops instead of calling, and native_part (natives.c) sees whether the original gets to
 * the same call with the same arguments, saved registers and memory. The places go in natives.txt after "parts". */
#ifndef PARTS_H
#define PARTS_H
#include <stdint.h>
#ifdef N64 /* translated code keeps these two in registers of their own (r64.h) and gets them back as they were */
register int32_t kept_countdown __asm__("$30");
register uint32_t kept_home __asm__("$23");
#endif
#include "r64.h"

#ifdef N64 /* the register that moves an address to where the memory is (GUEST_HOME) is there already: with it, instead of
            * the number, a record's fields are reached in one instruction each from one place */
#undef HAND_AT
#define HAND_AT(t, a, x) (*(t *)((((uint32_t)(a)) ^ (x)) + (__builtin_constant_p(a) ? GUEST_HOME : kept_home)))
#endif

#define R cpu.r
enum { S0 = 16, S1, S2, S3, S4, S5, S6, S7, S8 = 30 };

/* What the original leaves in v1, hi, lo (and sometimes v0) as it returns is chance when it is compiled C: nothing
 * that is compiled can read it. A function says here which of them it does not copy. */
enum { NO_V0 = 1u << 2, NO_V1 = 1u << 3, NO_HI_LO = 1u << 0, NO_VECTORS = 1u << 1 /* the 3D coprocessor's vectors and answers: its registers 0 to 31, and the flags */,
       COMPILED = NO_V1 | NO_HI_LO | NO_VECTORS };

#ifndef R64_SMALL
extern uint32_t native_spare;  /* the above, for the function under check */
extern int native_stopped;     /* how many arguments, when it stopped at a call; or one of these */
enum { AT_THE_END = -1, LEFT = -2 };
#define SPARE(x) (native_spare = (x))
#else
#define SPARE(x) ((void)0)
#endif

#define DEAD(regs) SPARE(COMPILED | (regs)) /* before a call: registers the original has just used and nobody reads again, not copied */

/* Only for the program's own functions: what a file of the disc brings to memory above it has no name here, and on the
 * N64 a call to it would go to address 0 without a word from the linker. That is for CALL_AT. */
enum { PROGRAM_END = 0x8005DDC4u };
#define IN_THE_PROGRAM(f) _Static_assert(0x##f##u < PROGRAM_END, "not in the program: use CALL_AT")
#ifdef N64 /* weak: the other games' ROMs do not have it, nor this function in use */
#define GAME(f) ({ IN_THE_PROGRAM(f); extern uint32_t f_##f(uint32_t) __attribute__((weak)); f_##f(0); })
#else
uint32_t recomp_call(uint32_t t);
#define GAME(f) ({ IN_THE_PROGRAM(f); recomp_call(0x##f##u); })
#endif
#ifndef R64_SMALL
#define STOP(target, args) if (native_check) return native_stopped = (args), (target)
#else
#define STOP(target, args) ((void)0)
#endif
#define COME_BACK(call, ret) { uint32_t p_ = (call); if (p_ != 0x##ret##u) return p_; } __attribute__((fallthrough)); case 0x##ret##u: ((void)0)
#define CALL(f, args, ret) R[RA] = 0x##ret##u; STOP(0x##f##u, args); COME_BACK(GAME(f), ret)
/* the same, to one of ours that is in parts too, and to an address in a variable */
#ifdef R64_SMALL
#define CALL_OURS(name, f, args, ret) R[RA] = 0x##ret##u; COME_BACK(name(0), ret)
#else
#define CALL_OURS(name, f, args, ret) CALL(f, args, ret)
#endif
#define CALL_AT(address, args, ret) R[RA] = 0x##ret##u; STOP(address, args); COME_BACK(recomp_call(address), ret)
uint32_t recomp_call(uint32_t t);

/* Leaves the rest to the original from pc on: the start, or a place where a block of it begins, with all that is still
 * to be read as the original has it. On the N64 there is no translated original: the interpreter does it, until
 * something it calls comes back to one of the places where ours comes in. No function does it on purpose any more: only one entered
 * at a place that is not on its list (tools/comesback.py), as a snapshot taken in the middle of the original may ask. */
static inline uint32_t leave_it(uint32_t pc)
{
#ifndef R64_SMALL
    native_stopped = LEFT;
#endif
    interp_force = 1;
    return pc;
}

/* Can ours read there in one instruction (HAND, r64.h)? On the PC every access of these files is asked. */
#define PLAIN(a) (((a) ^ 0x80000000u) < RAM_SIZE || ((a) ^ 0x1F800000u) < 0x400u)
#ifndef N64
uint32_t native_odd(uint32_t a);
static inline uint32_t reachable(uint32_t a, uint32_t n) { return PLAIN(a) && !(a & (n - 1)) ? a : native_odd(a); }
#undef mem_s8
#undef mem_s16
#define mem_r8(a) mem_r8(reachable(a, 1))
#define mem_r16(a) mem_r16(reachable(a, 2))
#define mem_r32(a) mem_r32(reachable(a, 4))
#define mem_w8(a, v) mem_w8(reachable(a, 1), v)
#define mem_w16(a, v) mem_w16(reachable(a, 2), v)
#define mem_w32(a, v) mem_w32(reachable(a, 4), v)
#endif
#define r32(a) mem_r32(a)
#define w32(a, v) mem_w32(a, v)
#define i32(a) ((int32_t)mem_r32(a))
#define i16(a) ((int32_t)(int16_t)mem_r16(a))

/* A place that may be a field of nothing: address 0 and a little. The original reads the first bytes of the memory there; this is
 * their other address, which the N64 reaches in one instruction. */
static inline uint32_t or_low(uint32_t a) { return a < 0x10000u ? a | 0x80000000u : a; }

/* The sound chip's registers, the long way (a number of two bytes). The clock is where whoever answers looks for it.
 * While checking, what ours writes is not written but noted: the original writes it, and natives.c reads it back. */
static inline uint32_t chip_r16(uint32_t a)
{
    uint32_t v;
#ifdef N64
    interp_until_tick = kept_countdown;
#endif
    v = mem_r16_slow(a);
#ifdef N64
    kept_countdown = interp_until_tick;
#endif
    return v;
}
#ifndef R64_SMALL
void native_chip_w16(uint32_t a, uint32_t v), native_chip_w32(uint32_t a, uint32_t v);
#endif
static inline void chip_w16(uint32_t a, uint32_t v)
{
#ifndef R64_SMALL
    if (native_check) { native_chip_w16(a, v); return; }
#endif
#ifdef N64
    interp_until_tick = kept_countdown;
#endif
    mem_w16_slow(a, v);
#ifdef N64
    kept_countdown = interp_until_tick;
#endif
}
/* The same for a register of 32 bits (the interrupt registers and the timers'): what ours writes while checking is noted,
 * not written, so that it is written once, by the original. */
static inline void chip_w32(uint32_t a, uint32_t v)
{
#ifndef R64_SMALL
    if (native_check) { native_chip_w32(a, v); return; }
#endif
#ifdef N64
    interp_until_tick = kept_countdown;
#endif
    mem_w32_slow(a, v);
#ifdef N64
    kept_countdown = interp_until_tick;
#endif
}
/* For a loop in which time has to pass (n_frame_wait.c). A turn of it begins at "at", a block of n instructions: charged, and the clock asked. 1: the game goes on at
 * interp_leave (an interrupt, or the picture's end). "skips": it is the loop that interp_wait_turns knows. */
static inline int turn_begins(uint32_t at, int n, int skips)
{
    int leaves;
#ifdef N64
    interp_until_tick = kept_countdown;
#endif
    if (skips) interp_wait_turns(~0ull);
    interp_until_tick -= n;
    leaves = interp_until_tick <= 0 && block_slow(at);
#ifdef N64
    kept_countdown = interp_until_tick;
#endif
    return leaves;
}
#ifndef R64_SMALL /* while checking no time passes: each turn is compared by itself, as if it were a call */
#define TURN(at, n, skips) do { if (native_check) return native_stopped = 0, (at); if (turn_begins(at, n, skips)) return interp_leave; } while (0)
#else
#define TURN(at, n, skips) do { if (turn_begins(at, n, skips)) return interp_leave; } while (0)
#endif
#endif
