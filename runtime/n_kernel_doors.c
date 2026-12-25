/* The doors to the console's kernel. The kernel is a program in the console's own memory chip, and a game does not know
 * where each of its functions is. It enters by one of three addresses, 0xA0, 0xB0 or 0xC0, with the number of the function
 * in register t1; whoever answers there looks the number up in that address's table. So the maker's library has, for each
 * of the kernel's functions, a piece of three instructions with the function's name: address in t2, number in t1, jump.
 * What the caller put in a0 to a3 and where to come back (ra) are not touched, so the kernel comes back to the caller by itself.
 *
 * The program has 55 such doors. Here they are a table, and one function that opens any of them. Behind, in place of the
 * kernel, is runtime/bios.c. (In natives.txt, a line with the word "doors"; tools/recomp.py says to each where it is.) */
#include "parts.h"

static const struct { uint32_t at; uint16_t kernel; } door[] = { /* by address; 0xB03F is number 3F behind 0xB0 */
    { 0x80048040, 0xB038 }, /* the end of the program, with an answer for whoever started it */
    { 0x80048058, 0xB03F }, /* a line of text for the debugger */
    { 0x80048070, 0xA010 }, /* the C library: a number written in letters; */
    { 0x80048080, 0xA015 }, /* one string after another, */
    { 0x80048090, 0xA017 }, /* two compared, */
    { 0x800480A0, 0xA018 }, /* only their first letters, */
    { 0x800480B0, 0xA019 }, /* one copied, */
    { 0x800480C0, 0xA01B }, /* its length; */
    { 0x800480D0, 0xA027 }, /* memory copied (from, to), */
    { 0x800480E0, 0xA028 }, /* cleared, */
    { 0x800480F0, 0xA02A }, /* copied (to, from), */
    { 0x80048100, 0xA02B }, /* filled; */
    { 0x80048110, 0xA03F }, /* printf */
    { 0x8004897C, 0xA02E }, /* a byte looked for */
    { 0x80048B78, 0xA044 }, /* the instruction cache emptied */
    { 0x80048B88, 0xA051 }, /* another program loaded and run in place of this one */
    { 0x80048B98, 0xA070 }, /* the memory card's files set up */
    { 0x80048BA8, 0xA071 }, /* the disc's files set up, */
    { 0x80048BC0, 0xA072 }, /* and let go */
    { 0x80048BD8, 0xB007 }, /* events: made to happen, */
    { 0x80048BE8, 0xB008 }, /* opened, */
    { 0x80048BF8, 0xB009 }, /* closed, */
    { 0x80048C08, 0xB00B }, /* has it happened?, */
    { 0x80048C18, 0xB00C }, /* listened to, */
    { 0x80048C28, 0xB00D }, /* no longer listened to */
    { 0x80048C58, 0xB032 }, /* files: open, */
    { 0x80048C68, 0xB034 }, /* read, */
    { 0x80048C78, 0xB035 }, /* write, */
    { 0x80048C88, 0xB036 }, /* close, */
    { 0x80048C98, 0xB041 }, /* format, */
    { 0x80048CA8, 0xB042 }, /* the first that has such a name, */
    { 0x80048CB8, 0xB043 }, /* the next, */
    { 0x80048CC8, 0xB045 }, /* erase */
    { 0x80049C18, 0xC002 }, /* interrupts: a handler put in the queue, */
    { 0x80049C28, 0xC003 }, /* taken out, */
    { 0x80049C38, 0xC00A }, /* whether the kernel answers the timers' */
    { 0x8004B48C, 0xB05B }, /* and the controllers' */
    { 0x8004BBAC, 0xA013 }, /* a place in the program kept, to come back to it from anywhere */
    { 0x8004BBBC, 0xB017 }, /* back from an interrupt; */
    { 0x8004BBCC, 0xB018 }, /* where to go when one comes: the kernel's own way, */
    { 0x8004BBDC, 0xB019 }, /* or this place */
    { 0x8004F1D4, 0xA049 }, /* a word for the graphics chip */
    { 0x80051704, 0xB00A }, /* an event waited for */
    { 0x8005B618, 0xA0AB }, /* the memory card: is there one?, */
    { 0x8005B628, 0xA0AC }, /* its list read, */
    { 0x8005B638, 0xB04E }, /* a block written, */
    { 0x8005B648, 0xB04F }, /* read, */
    { 0x8005B658, 0xB050 }, /* a new card taken for good */
    { 0x8005BA58, 0xB012 }, /* the controllers read by the kernel: where to leave it, */
    { 0x8005BA68, 0xB013 }, /* begin, */
    { 0x8005BA78, 0xB014 }, /* end, */
    { 0x8005BA88, 0xB015 }, /* the older way */
    { 0x8005BBA8, 0xB04A }, /* the memory card's driver: set up, */
    { 0x8005BBB8, 0xB04B }, /* begin, */
    { 0x8005BBC8, 0xB04C }, /* end */
};

/* at: the door's address. Answers where to go on: the caller, nearly always (the ways back into a place kept, and from an
 * interrupt, go elsewhere). t1 and t2 are left as the original leaves them, since the kernel looks at t1. */
uint32_t kernel_door(uint32_t at)
{
    unsigned low = 0, high = sizeof door / sizeof *door - 1;
    uint32_t t;

    while (low < high) {
        unsigned mid = (low + high) / 2;
        if (door[mid].at < at) low = mid + 1; else high = mid;
    }
    R[T2] = door[low].kernel >> 8;
    R[T1] = door[low].kernel & 0xFF;
#ifndef R64_SMALL
    native_also = 1u << T1 | 1u << T2;
#endif
    STOP(R[T2], 4);
#ifdef N64
    interp_until_tick = kept_countdown;
#endif
    t = bios_call(R[T2]);
#ifdef N64
    kept_countdown = interp_until_tick;
#endif
    return t;
}

/* The two that are not in the tables: the instruction "syscall", with its number in a0. No interrupt from here on (the
 * answer: could there be one?), and interrupts again (USA 80048C38, 80048C48). */
static uint32_t system_call(uint32_t number)
{
    R[A0] = number;
#ifndef R64_SMALL
    if (native_check) cpu.cop0[12] &= ~1u; /* as the original finds it when it is run to be compared (natives.c) */
#endif
#ifdef N64
    interp_until_tick = kept_countdown;
#endif
    sys_call();
#ifdef N64
    kept_countdown = interp_until_tick;
#endif
    SPARE(0);
    return R[RA];
}
uint32_t interrupts_held(uint32_t pc) { return pc ? leave_it(pc) : system_call(1); }
uint32_t interrupts_let_in(uint32_t pc) { return pc ? leave_it(pc) : system_call(2); }
