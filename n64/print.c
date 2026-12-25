/* What the C library and the SDK carry for their messages, made again small (docs/06, "Messages, small").
 *
 * The linker takes a library's file only if nobody before gave it what it asks for: with these functions here, the C library's
 * printf (three copies of it, and the sums that turn a real number into the fewest digits that say it) and the SDK's inspector
 * stay out of the ROM. make INSPECTOR=1 leaves the second half out, and with it the SDK's comes back. */
#include <libdragon.h>
#include <stdarg.h>
#include <string.h>

typedef struct { FILE *f; char *to; size_t room; int n; char held[128]; int holds; } Out; /* to a file, or to memory: there room counts the 0 at the end */

static void let_go(Out *o) { if (o->holds) fwrite(o->held, 1, (size_t)o->holds, o->f); o->holds = 0; }

static void put(Out *o, char c)
{
    if (o->f) {
        o->held[o->holds++] = c;
        if (o->holds == (int)sizeof o->held) let_go(o);
    } else if ((size_t)o->n + 1 < o->room) o->to[o->n] = c;
    o->n++;
}

/* Flags - 0 +, width and precision (also *), sizes h l ll z, and d i u x X p c s f e g %. The real numbers always with a point
 * and no exponent, up to 4,294,967,295. */
static void format(Out *o, const char *f, va_list args)
{
    for (; *f; f++) {
        char digits[48], sign = 0;
        const char *s = digits + sizeof digits;
        char *d = digits + sizeof digits;
        int left = 0, zeros = 0, plus = 0, width = 0, precise = -1, big = 0, n, base = 10;
        unsigned long long v = 0;
        if (*f != '%') { put(o, *f); continue; }
        for (f++; ; f++) if (*f == '-') left = 1; else if (*f == '0') zeros = 1; else if (*f == '+') plus = 1; else if (*f != ' ' && *f != '#') break;
        if (*f == '*') { width = va_arg(args, int); f++; if (width < 0) left = 1, width = -width; }
        else while (*f >= '0' && *f <= '9') width = width * 10 + *f++ - '0';
        if (*f == '.') {
            precise = 0;
            if (*++f == '*') precise = va_arg(args, int), f++;
            else while (*f >= '0' && *f <= '9') precise = precise * 10 + *f++ - '0';
        }
        while (*f == 'l' || *f == 'h' || *f == 'z') big += *f++ == 'l'; /* a long is as an int here */
        switch (*f) {
        case 0: return;
        case 'c': *--d = (char)va_arg(args, int); s = d; n = 1; zeros = 0; break;
        case 's':
            s = va_arg(args, const char *);
            if (!s) s = "(null)";
            for (n = 0; (precise < 0 || n < precise) && s[n]; n++) {}
            zeros = 0;
            break;
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': {
            double r = va_arg(args, double);
            uint32_t whole;
            int k;
            if (precise < 0 || precise > 9) precise = 6;
            if (r < 0) sign = '-', r = -r;
            if (!(r < 4294967295.0)) { s = "(big)"; n = 5; zeros = 0; break; }
            { double half = 0.5; for (k = 0; k < precise; k++) half /= 10; r += half; }
            whole = (uint32_t)r; r -= whole;
            d = digits + 16; /* room for the ten digits before the point */
            for (n = 0; n < precise; n++) { if (!n) d[0] = '.'; r *= 10; k = (int)r; r -= k; d[n + 1] = (char)('0' + k); }
            n = precise ? precise + 1 : 0;
            do { *--d = (char)('0' + whole % 10); n++; } while (whole /= 10);
            s = d;
            break;
        }
        case 'd': case 'i': {
            long long i = big > 1 ? va_arg(args, long long) : va_arg(args, int);
            if (i < 0) sign = '-', v = 0 - (unsigned long long)i; else v = (unsigned long long)i;
            goto number;
        }
        case 'p': case 'x': case 'X': base = 16; /* fall through */
        case 'u':
            v = big > 1 ? va_arg(args, unsigned long long) : va_arg(args, unsigned);
        number:
            while (v >> 32) { *--d = (*f == 'X' ? "0123456789ABCDEF" : "0123456789abcdef")[v % (unsigned)base]; v /= (unsigned)base; }
            { uint32_t w = (uint32_t)v; do { *--d = (*f == 'X' ? "0123456789ABCDEF" : "0123456789abcdef")[w % (unsigned)base]; w /= (unsigned)base; } while (w); }
            while (digits + sizeof digits - d < precise && d > digits + 1) *--d = '0';
            if (precise >= 0) zeros = 0;
            s = d; n = (int)(digits + sizeof digits - d);
            break;
        default: *--d = *f; s = d; n = 1; break; /* and %% */
        }
        if (plus && !sign && strchr("difeg", *f)) sign = '+';
        width -= n + (sign != 0);
        if (!left && !zeros) while (width-- > 0) put(o, ' ');
        if (sign) put(o, sign);
        if (!left && zeros) while (width-- > 0) put(o, '0');
        while (n--) put(o, *s++);
        if (left) while (width-- > 0) put(o, ' ');
    }
}

int vfprintf(FILE *f, const char *text, va_list args) { Out o; o.f = f; o.n = o.holds = 0; format(&o, text, args); let_go(&o); return o.n; }
int vsnprintf(char *to, size_t room, const char *text, va_list args)
{
    Out o;
    o.f = 0; o.to = to; o.room = room; o.n = 0;
    format(&o, text, args);
    if (room) to[(size_t)o.n < room ? (size_t)o.n : room - 1] = 0;
    return o.n;
}
int vprintf(const char *text, va_list args) { return vfprintf(stdout, text, args); }
int vsprintf(char *to, const char *text, va_list args) { return vsnprintf(to, 0x7FFFFFFF, text, args); }
#define WITH_ARGS(call) va_list args; int n; va_start(args, text); n = call; va_end(args); return n
int fprintf(FILE *f, const char *text, ...) { WITH_ARGS(vfprintf(f, text, args)); }
int fiprintf(FILE *f, const char *text, ...) { WITH_ARGS(vfprintf(f, text, args)); }
int printf(const char *text, ...) { WITH_ARGS(vfprintf(stdout, text, args)); }
int snprintf(char *to, size_t room, const char *text, ...) { WITH_ARGS(vsnprintf(to, room, text, args)); }
int sprintf(char *to, const char *text, ...) { WITH_ARGS(vsprintf(to, text, args)); }

/* The library's is made for speed, and only the way to a mistake is looked through with it. */
char *strstr(const char *in, const char *what)
{
    size_t n = strlen(what);
    for (; strncmp(in, what, n); in++) if (!*in) return 0;
    return (char *)in;
}

char *strerror(int n) { static char text[16]; sprintf(text, "error %d", n); return text; } /* <errno.h> has the list */

#ifndef INSPECTOR
/* When the program stops by mistake the SDK writes everything (the registers, the way there with its names) to the debug channel,
 * and then its inspector shows it on the screen in five pages. Ours is one, for whoever has only the screen: what happened
 * and the addresses of the way there (mips64-elf-addr2line -e build/n64/rewarped64.elf says the names). Written over the
 * picture that is on the screen: it asks for no memory. */
void __debug_backtrace(FILE *out, bool skip_exception); /* debug.c */

static __attribute__((noreturn)) void stopped(const char *text)
{
    uint32_t width = *(volatile uint32_t *)0xA4400008, picture = *(volatile uint32_t *)0xA4400004 & 0xFFFFFF;
    surface_t s = surface_make(UncachedAddr(0x80000000 | picture), FMT_RGBA16, (uint16_t)width, 200, (uint16_t)(width * 2));
    disable_interrupts();
    if (width && picture) {
        int x = 24, y = 24;
        graphics_set_color(graphics_make_color(255, 255, 255, 255), graphics_make_color(0, 0, 96, 255));
        for (; *text && y < 192; text++) {
            if (*text == '\n' || x + 40 > (int)width) x = 24, y += 9;
            if (*text >= ' ') graphics_draw_character(&s, x, y, *text), x += 8;
        }
    }
    for (;;) {}
}

void __inspector_exception(exception_t *ex)
{
    char text[400];
    void *way[12];
    int n, i, k = backtrace(way, 12);
    n = snprintf(text, sizeof text, "The program stopped. Please note this down:\n\n%s\nat %08lX, address %08lX, from %08lX\n\n", ex->info, (unsigned long)ex->regs->epc, (unsigned long)C0_BADVADDR(), (unsigned long)ex->regs->gpr[31]);
    for (i = 0; i < k; i++) n += snprintf(text + n, sizeof text - (size_t)n, "%08lX ", (unsigned long)(uintptr_t)way[i]);
    stopped(text);
}

void __inspector_assertion(const char *failed, const char *msg, va_list args)
{
    char text[400];
    int n = snprintf(text, sizeof text, "The program stopped. Please note this down:\n\n%.100s\n", failed);
    if (msg) vsnprintf(text + n, sizeof text - (size_t)n, msg, args);
    __debug_backtrace(stderr, false);
    stopped(text);
}

void __inspector_cppexception(const char *kind, const char *what) { (void)what; stopped(kind); }
void __inspector_init(void) {} /* the SDK's start may ask for it */
const char *const __mips_gpr[34] = { "zr", "at", "v0", "v1", "a0", "a1", "a2", "a3", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7",
    "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "t8", "t9", "k0", "k1", "gp", "sp", "s8", "ra", "hi", "lo" }; /* as the SDK's lists of registers name them */
const char *const __mips_fpreg[32] = { "f0", "f1", "f2", "f3", "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11", "f12", "f13", "f14", "f15",
    "f16", "f17", "f18", "f19", "f20", "f21", "f22", "f23", "f24", "f25", "f26", "f27", "f28", "f29", "f30", "f31" };
#endif
