"""Are the arguments that our functions declare at each call all that the called one reads?

Usage: python -I tools/callargs.py <PS-X EXE> [runtime folder]

A function in parts (runtime/parts.h) says at each CALL how many arguments it passes, and R64_NATIVE=check compares
those and no more: one left out and not declared goes unseen, and the function called works with whatever was in the
register. This walks the original of every function called, from its start along all its ways, and notes which of
a0-a3 may be read before being written (following the functions it calls in turn). A line for each call that
declares fewer. Registers only saved or handed on to a function that takes a table's address are not known: those
through a register count as reading nothing.
"""
import glob
import os
import re
import struct
import sys

sys.setrecursionlimit(100000)
ARGS = {4, 5, 6, 7}
# Read, but the original's caller puts nothing there either: what is left in the register goes nowhere.
NOBODY_SETS = {"80021B28", "80025114", "8001409C", "80012F08", "80011A20", "80017510"}


def step(w):
    """The registers that an instruction reads and the one it writes."""
    op, rs, rt, rd, fn = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w & 63
    if op == 0:
        if fn in (0, 2, 3):
            return {rt}, rd
        if fn in (8, 17, 19):
            return {rs}, None
        if fn in (16, 18):
            return set(), rd
        if fn in (12, 13):
            return set(), None
        if fn in (24, 25, 26, 27):
            return {rs, rt}, None
        return ({rs, rt}, rd)
    if op in (4, 5):
        return {rs, rt}, None
    if op in (1, 6, 7):
        return {rs}, None
    if op == 15:
        return set(), rt
    if 8 <= op <= 14:
        return {rs}, rt
    if op in (34, 38):  # lwl, lwr keep part of what was there
        return {rs}, rt
    if 32 <= op <= 38:
        return {rs}, rt
    if 40 <= op <= 46:
        return {rs, rt}, None
    if op in (50, 58):
        return {rs}, None
    if op == 18 or op == 16:
        return ({rt}, None) if rs in (4, 6) else (set(), rt if rs in (0, 2) else None)
    return set(), None


class Program:
    def __init__(self, path):
        data = open(path, "rb").read()
        self.base, size = struct.unpack_from("<II", data, 0x18)
        self.words = struct.unpack_from(f"<{size // 4}I", data, 0x800)
        self.known = {}

    def word(self, a):
        i = (a - self.base) // 4
        return self.words[i] if 0 <= i < len(self.words) else None

    def reads(self, start):
        if start in self.known:
            return self.known[start]
        self.known[start] = frozenset()  # while it is being worked out, for those that call themselves
        found, seen, todo = set(), {}, [(start, frozenset(ARGS))]
        while todo:
            a, live = todo.pop()  # live: still as the caller left them
            while live and self.word(a) is not None:
                if live <= seen.get(a, frozenset()):
                    break
                seen[a] = seen.get(a, frozenset()) | live
                w = self.word(a)
                op, fn = w >> 26, w & 63
                jump = op in (1, 2, 3, 4, 5, 6, 7) or op == 0 and fn in (8, 9)
                r, d = step(w) if op not in (2, 3) else (set(), None)
                # a register put away in the frame is not a use of it
                if not (op == 43 and (w >> 21 & 31) == 29):
                    found |= r & live
                live = live - {d}
                if not jump:
                    a += 4
                    continue
                slot = self.word(a + 4)
                r, d = step(slot)
                if not (slot >> 26 == 43 and (slot >> 21 & 31) == 29):
                    found |= r & live
                live = live - {d}
                far = (a & 0xF0000000) | (w & 0x3FFFFFF) << 2
                near = (a + 4 + ((w & 0xFFFF) ^ 0x8000) * 4 - 0x20000) & 0xFFFFFFFF
                if op == 3 or op == 0 and fn == 9:  # a call spoils all of them
                    if op == 3:
                        found |= self.reads(far) & live
                    live = frozenset()
                elif op == 2:
                    a = far
                elif op == 0:
                    break
                else:
                    todo.append((near, live))
                    if op == 4 and w >> 16 & 0x3FF == 0:
                        break
                    a += 8
        self.known[start] = frozenset(found)
        return self.known[start]


def main():
    program = Program(sys.argv[1])
    folder = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "runtime")
    calls = bad = 0
    for path in sorted(glob.glob(os.path.join(folder, "n_*.c"))):
        for n, line in enumerate(open(path, encoding="utf-8"), 1):
            for m in re.finditer(r"\bCALL(?:_OURS\(\s*\w+,|\()\s*(8[0-9A-F]{7}),\s*(\d+)\s*,\s*(\w+)", line):
                calls += 1
                used = program.reads(int(m.group(1), 16))
                need = max(used) - 3 if used else 0
                if need > int(m.group(2)) and m.group(3) not in NOBODY_SETS:
                    bad += 1
                    print(f"{os.path.basename(path)}:{n}: {m.group(1)} may read a{need - 1}, declared {m.group(2)} (comes back at {m.group(3)})")
    print(f"{calls} calls, {bad} that declare fewer arguments than may be read")
    return bad > 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    sys.exit(main())
