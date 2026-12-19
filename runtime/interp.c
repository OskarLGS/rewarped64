/* MIPS I interpreter and guest memory.
 *
 * Runs whatever is not recompiled: code that jumps through registers in ways
 * that cannot be resolved ahead of time, and code loaded from level files.
 * It is also the reference the recompiled code is checked against.
 *
 * ponytail: no load delay slots and no overflow traps; compiled code does not
 * depend on them. Add them if hand-written routines turn out to.
 * ponytail: memory access assumes a little-endian host. The N64 is big-endian:
 * swap here (or store RAM byte-swapped) when that port starts. */
#include <string.h>
#include "r64.h"

Cpu cpu;
uint8_t ram[RAM_SIZE], scratch[0x400];
uint32_t interp_pc;

uint8_t *mem_ptr(uint32_t addr)
{
    uint32_t p = addr & 0x1FFFFFFF;
    if (p < 0x800000) /* 2 MB mirrored four times */
        return ram + (p & (RAM_SIZE - 1));
    if (p >= 0x1F800000 && p < 0x1F800400)
        return scratch + (p & 0x3FF);
    return 0;
}

uint32_t mem_r8(uint32_t a) { uint8_t *p = mem_ptr(a); return p ? *p : hw_read(a, 1); }
uint32_t mem_r16(uint32_t a) { uint8_t *p = mem_ptr(a); uint16_t v; if (!p) return hw_read(a, 2); memcpy(&v, p, 2); return v; }
uint32_t mem_r32(uint32_t a) { uint8_t *p = mem_ptr(a); uint32_t v; if (!p) return hw_read(a, 4); memcpy(&v, p, 4); return v; }

#define CACHE_ISOLATED (cpu.cop0[12] & 0x10000) /* writes go to the cache, not to memory */

void mem_w8(uint32_t a, uint32_t v) { uint8_t *p = mem_ptr(a); if (!p) hw_write(a, v, 1); else if (!CACHE_ISOLATED) *p = (uint8_t)v; }
void mem_w16(uint32_t a, uint32_t v) { uint8_t *p = mem_ptr(a); uint16_t x = (uint16_t)v; if (!p) hw_write(a, v, 2); else if (!CACHE_ISOLATED) memcpy(p, &x, 2); }
void mem_w32(uint32_t a, uint32_t v) { uint8_t *p = mem_ptr(a); if (!p) hw_write(a, v, 4); else if (!CACHE_ISOLATED) memcpy(p, &v, 4); }

uint64_t interp_run(uint32_t pc, uint64_t budget)
{
    static int until_tick;
    uint32_t *r = cpu.r, npc = pc + 4;
    uint64_t n;

    /* Never stops between a branch and its delay slot, so a run can be resumed at interp_pc. */
    for (n = 0; n < budget || npc != pc + 4; n++) {
        uint32_t w, cur, rs, rt, rd, s, t, imm, simm, ea, sh, m;

        if (pc == RETURN_TO_HOST)
            break;
        if (pc == 0xA0 || pc == 0xB0 || pc == 0xC0) { /* BIOS entry points */
            pc = bios_call(pc);
            npc = pc + 4;
            continue;
        }
        if (--until_tick <= 0) { /* counted across calls, or short runs would make time fly */
            until_tick = 256;
            hw_tick(256);
        }
        if (hw_irq && npc == pc + 4 && (cpu.cop0[12] & 0x401) == 0x401) {
            pc = exception_enter(pc);
            npc = pc + 4;
        }
        if ((pc & 3) || !mem_ptr(pc))
            fatal("jump to %08X (ra %08X)", pc, r[RA]);

        w = mem_r32(pc);
        cur = pc;
        pc = npc;
        npc += 4;
        rs = (w >> 21) & 31; rt = (w >> 16) & 31; rd = (w >> 11) & 31;
        s = r[rs]; t = r[rt];
        imm = w & 0xFFFF;
        simm = (uint32_t)(int16_t)imm;
        ea = s + simm;

        switch (w >> 26) {
        case 0x00:
            switch (w & 63) {
            case 0x00: r[rd] = t << ((w >> 6) & 31); break;
            case 0x02: r[rd] = t >> ((w >> 6) & 31); break;
            case 0x03: r[rd] = (uint32_t)((int32_t)t >> ((w >> 6) & 31)); break;
            case 0x04: r[rd] = t << (s & 31); break;
            case 0x06: r[rd] = t >> (s & 31); break;
            case 0x07: r[rd] = (uint32_t)((int32_t)t >> (s & 31)); break;
            case 0x08: npc = s; break;
            case 0x09: r[rd] = cur + 8; npc = s; break;
            case 0x0C: sys_call(); break;
            case 0x0D: fatal("break at %08X", cur); break;
            case 0x10: r[rd] = cpu.hi; break;
            case 0x11: cpu.hi = s; break;
            case 0x12: r[rd] = cpu.lo; break;
            case 0x13: cpu.lo = s; break;
            case 0x18: { int64_t x = (int64_t)(int32_t)s * (int32_t)t; cpu.lo = (uint32_t)x; cpu.hi = (uint32_t)(x >> 32); break; }
            case 0x19: { uint64_t x = (uint64_t)s * t; cpu.lo = (uint32_t)x; cpu.hi = (uint32_t)(x >> 32); break; }
            case 0x1A:
                if (t == 0) { cpu.lo = (int32_t)s < 0 ? 1 : 0xFFFFFFFF; cpu.hi = s; }
                else if (s == 0x80000000 && t == 0xFFFFFFFF) { cpu.lo = s; cpu.hi = 0; }
                else { cpu.lo = (uint32_t)((int32_t)s / (int32_t)t); cpu.hi = (uint32_t)((int32_t)s % (int32_t)t); }
                break;
            case 0x1B:
                if (t == 0) { cpu.lo = 0xFFFFFFFF; cpu.hi = s; }
                else { cpu.lo = s / t; cpu.hi = s % t; }
                break;
            case 0x20: case 0x21: r[rd] = s + t; break;
            case 0x22: case 0x23: r[rd] = s - t; break;
            case 0x24: r[rd] = s & t; break;
            case 0x25: r[rd] = s | t; break;
            case 0x26: r[rd] = s ^ t; break;
            case 0x27: r[rd] = ~(s | t); break;
            case 0x2A: r[rd] = (int32_t)s < (int32_t)t; break;
            case 0x2B: r[rd] = s < t; break;
            default: fatal("unknown instruction %08X at %08X", w, cur);
            }
            break;
        case 0x01: /* bltz, bgez, bltzal, bgezal */
            if ((rt & 0x1E) == 0x10) r[RA] = cur + 8;
            if (((int32_t)s < 0) != (rt & 1)) npc = cur + 4 + (simm << 2);
            break;
        case 0x03: r[RA] = cur + 8; /* fall through */
        case 0x02: npc = (cur & 0xF0000000) | ((w & 0x3FFFFFF) << 2); break;
        case 0x04: if (s == t) npc = cur + 4 + (simm << 2); break;
        case 0x05: if (s != t) npc = cur + 4 + (simm << 2); break;
        case 0x06: if ((int32_t)s <= 0) npc = cur + 4 + (simm << 2); break;
        case 0x07: if ((int32_t)s > 0) npc = cur + 4 + (simm << 2); break;
        case 0x08: case 0x09: r[rt] = s + simm; break;
        case 0x0A: r[rt] = (int32_t)s < (int32_t)simm; break;
        case 0x0B: r[rt] = s < simm; break;
        case 0x0C: r[rt] = s & imm; break;
        case 0x0D: r[rt] = s | imm; break;
        case 0x0E: r[rt] = s ^ imm; break;
        case 0x0F: r[rt] = imm << 16; break;
        case 0x10:
            if (rs == 0) r[rt] = cpu.cop0[rd];
            else if (rs == 4) cpu.cop0[rd] = t;
            else if (rs == 0x10) cpu.cop0[12] = (cpu.cop0[12] & ~0xFu) | ((cpu.cop0[12] >> 2) & 0xF); /* rfe */
            else fatal("unknown COP0 instruction %08X at %08X", w, cur);
            break;
        case 0x12:
            if (w & (1 << 25)) gte_command(w);
            else if (rs == 0) r[rt] = gte_read(rd);
            else if (rs == 2) r[rt] = gte_read(rd + 32);
            else if (rs == 4) gte_write(rd, t);
            else if (rs == 6) gte_write(rd + 32, t);
            else fatal("unknown GTE instruction %08X at %08X", w, cur);
            break;
        case 0x20: r[rt] = (uint32_t)(int8_t)mem_r8(ea); break;
        case 0x21: r[rt] = (uint32_t)(int16_t)mem_r16(ea); break;
        case 0x22: sh = (ea & 3) * 8; m = mem_r32(ea & ~3u); r[rt] = (t & (0x00FFFFFFu >> sh)) | (m << (24 - sh)); break;
        case 0x23: r[rt] = mem_r32(ea); break;
        case 0x24: r[rt] = mem_r8(ea); break;
        case 0x25: r[rt] = mem_r16(ea); break;
        case 0x26: sh = (ea & 3) * 8; m = mem_r32(ea & ~3u); r[rt] = sh ? (t & (0xFFFFFF00u << (24 - sh))) | (m >> sh) : m; break;
        case 0x28: mem_w8(ea, t); break;
        case 0x29: mem_w16(ea, t); break;
        case 0x2A: sh = (ea & 3) * 8; m = mem_r32(ea & ~3u); mem_w32(ea & ~3u, sh == 24 ? t : (m & (0xFFFFFF00u << sh)) | (t >> (24 - sh))); break;
        case 0x2B: mem_w32(ea, t); break;
        case 0x2E: sh = (ea & 3) * 8; m = mem_r32(ea & ~3u); mem_w32(ea & ~3u, sh ? (m & (0x00FFFFFFu >> (24 - sh))) | (t << sh) : t); break;
        case 0x32: gte_write(rt, mem_r32(ea)); break;
        case 0x3A: mem_w32(ea, gte_read(rt)); break;
        default: fatal("unknown instruction %08X at %08X", w, cur);
        }
        r[0] = 0;
    }
    interp_pc = pc;
    return n;
}
