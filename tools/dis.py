"""Disassemble a range of a PS-X EXE (MIPS I + GTE).

Usage: python -I tools/dis.py <PS-X EXE> <start hex> [instruction count]
"""
import struct
import sys

REG = ("zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 "
       "s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra").split()
SPECIAL = {0x00: "sll", 0x02: "srl", 0x03: "sra", 0x04: "sllv", 0x06: "srlv", 0x07: "srav",
           0x08: "jr", 0x09: "jalr", 0x0C: "syscall", 0x0D: "break", 0x10: "mfhi", 0x11: "mthi",
           0x12: "mflo", 0x13: "mtlo", 0x18: "mult", 0x19: "multu", 0x1A: "div", 0x1B: "divu",
           0x20: "add", 0x21: "addu", 0x22: "sub", 0x23: "subu", 0x24: "and", 0x25: "or",
           0x26: "xor", 0x27: "nor", 0x2A: "slt", 0x2B: "sltu"}
IMM = {0x08: "addi", 0x09: "addiu", 0x0A: "slti", 0x0B: "sltiu", 0x0C: "andi", 0x0D: "ori", 0x0E: "xori"}
MEM = {0x20: "lb", 0x21: "lh", 0x22: "lwl", 0x23: "lw", 0x24: "lbu", 0x25: "lhu", 0x26: "lwr",
       0x28: "sb", 0x29: "sh", 0x2A: "swl", 0x2B: "sw", 0x2E: "swr", 0x32: "lwc2", 0x3A: "swc2"}
BRANCH = {0x04: "beq", 0x05: "bne", 0x06: "blez", 0x07: "bgtz"}
REGIMM = {0x00: "bltz", 0x01: "bgez", 0x10: "bltzal", 0x11: "bgezal"}


def disasm(pc, w):
    op, rs, rt, rd, sh, fn = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31, w & 63
    imm = w & 0xFFFF
    simm = imm - ((imm & 0x8000) << 1)
    s, t, d = REG[rs], REG[rt], REG[rd]
    if w == 0:
        return "nop"
    if op == 0:
        name = SPECIAL.get(fn)
        if name is None:
            return f".word 0x{w:08X}"
        if fn in (0, 2, 3):
            return f"{name} {d},{t},{sh}"
        if fn in (4, 6, 7):
            return f"{name} {d},{t},{s}"
        if fn == 8:
            return f"jr {s}"
        if fn == 9:
            return f"jalr {d},{s}"
        if fn in (0xC, 0xD):
            return name
        if fn in (0x10, 0x12):
            return f"{name} {d}"
        if fn in (0x11, 0x13):
            return f"{name} {s}"
        if 0x18 <= fn <= 0x1B:
            return f"{name} {s},{t}"
        return f"{name} {d},{s},{t}"
    if op == 1 and rt in REGIMM:
        return f"{REGIMM[rt]} {s},{pc + 4 + simm * 4:08X}"
    if op in (2, 3):
        return f"{'j' if op == 2 else 'jal'} {(pc & 0xF0000000) | ((w & 0x3FFFFFF) << 2):08X}"
    if op in BRANCH:
        args = f"{s},{t}," if op < 6 else f"{s},"
        return f"{BRANCH[op]} {args}{pc + 4 + simm * 4:08X}"
    if op in IMM:
        return f"{IMM[op]} {t},{s},{imm if op >= 0x0C else simm:#x}"
    if op == 0x0F:
        return f"lui {t},{imm:#06x}"
    if op in MEM:
        return f"{MEM[op]} {'gte' + str(rt) if op in (0x32, 0x3A) else t},{simm:#x}({s})"
    if op in (0x10, 0x12):
        cop = "cop0" if op == 0x10 else "gte"
        if op == 0x12 and w & (1 << 25):
            return f"gte_cmd 0x{w & 0x1FFFFFF:07X}"
        if op == 0x10 and fn == 0x10 and rs == 0x10:
            return "rfe"
        name = {0: "mfc", 2: "cfc", 4: "mtc", 6: "ctc"}.get(rs)
        if name:
            return f"{name}{0 if op == 0x10 else 2} {t},{cop}{rd}"
    return f".word 0x{w:08X}"


def main():
    with open(sys.argv[1], "rb") as f:
        data = f.read()
    base, size = struct.unpack_from("<II", data, 0x18)
    start = int(sys.argv[2], 16)
    count = int(sys.argv[3]) if len(sys.argv) > 3 else 32
    for pc in range(start, min(start + count * 4, base + size), 4):
        w, = struct.unpack_from("<I", data, 0x800 + pc - base)
        print(f"{pc:08X}  {w:08X}  {disasm(pc, w)}")


if __name__ == "__main__":
    main()
