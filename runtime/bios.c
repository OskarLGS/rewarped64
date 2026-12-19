/* High-level replacements for the PSX BIOS functions the game calls.
 * Anything not implemented is logged once and returns 0, so a run shows what is missing. */
#include <stdio.h>
#include <string.h>
#include "r64.h"

static char *str(uint32_t addr)
{
    char *p = (char *)mem_ptr(addr);
    return p ? p : "";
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
    /* 1 = EnterCriticalSection, 2 = ExitCriticalSection: interrupt enable bit of SR. */
    if (cpu.r[A0] == 1) { cpu.r[V0] = cpu.cop0[12] & 1; cpu.cop0[12] &= ~1u; }
    else if (cpu.r[A0] == 2) cpu.cop0[12] |= 1;
    else log_once(0x5C000000 | cpu.r[A0], "syscall %u not implemented", cpu.r[A0]);
}

void bios_call(uint32_t table)
{
    uint32_t fn = cpu.r[T1], a0 = cpu.r[A0], a1 = cpu.r[A1], a2 = cpu.r[A2];
    uint32_t key = (table << 8) | fn, *v0 = &cpu.r[V0];
    uint8_t *p0 = mem_ptr(a0), *p1 = mem_ptr(a1);

    *v0 = 0;
    switch (key) {
    case 0xA018: *v0 = (uint32_t)strncmp(str(a0), str(a1), a2); break;
    case 0xA019: strcpy(str(a0), str(a1)); *v0 = a0; break;
    case 0xA01B: *v0 = (uint32_t)strlen(str(a0)); break;
    case 0xA027: if (p0 && p1) memmove(p1, p0, a2); break;                 /* bcopy(src, dst, n) */
    case 0xA028: if (p0) memset(p0, 0, a1); break;                         /* bzero */
    case 0xA02A: if (p0 && p1) memmove(p0, p1, a2); *v0 = a0; break;       /* memcpy */
    case 0xA02B: if (p0) memset(p0, (int)a1, a2); *v0 = a0; break;         /* memset */
    case 0xA03F: guest_printf(); break;
    case 0xA044: break;                                                    /* FlushCache: nothing to flush */
    case 0xB03F: printf("%s", str(a0)); break;                             /* puts */
    default:
        log_once(0xB1000000 | key, "BIOS %X(%02X) not implemented (a0=%08X a1=%08X a2=%08X ra=%08X)",
                 table, fn, a0, a1, a2, cpu.r[RA]);
    }
}
