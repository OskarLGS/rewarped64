"""A map of the executable for whoever ports or optimises it: one line per function, saying
what can be known without reading it.

Usage: python -I tools/funcmap.py <PS-X EXE> <out.md> [played=<file.cov>] [tested=<file.cov>] [profile=<file>]

Per function: where it is and how big, which part of the program it belongs to, whether it is
translated, who calls it and what it calls, what it touches (kernel calls by name, 3D coprocessor
commands, hardware registers, the scratchpad), and, with the optional files, whether it has run
in play (the .cov kept by tools/sweep.py), in the made-up-state tests (tools/fuzz.py) and how
much of the run time it takes (R64_INTERPRET=1 R64_PROFILE=<file> on the trace).
The output describes the game's code, so it stays in build/: do not commit it.
"""
import collections
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import GTE, IO, Exe, discover, simm

# Kernel calls by table and number. Only the ones recognised with confidence; the rest keep their number.
KERNEL = {
    0xA0: {0x13: "setjmp", 0x14: "longjmp", 0x15: "strcat", 0x17: "strcmp", 0x19: "strcpy", 0x1B: "strlen",
           0x25: "toupper", 0x2A: "memcpy", 0x2B: "memset", 0x2F: "rand", 0x30: "srand", 0x33: "malloc",
           0x34: "free", 0x39: "InitHeap", 0x3F: "printf", 0x44: "FlushCache", 0x49: "GPU_cw",
           0x70: "_bu_init", 0x72: "_96_remove"},
    0xB0: {0x07: "DeliverEvent", 0x08: "OpenEvent", 0x09: "CloseEvent", 0x0A: "WaitEvent", 0x0B: "TestEvent",
           0x0C: "EnableEvent", 0x0D: "DisableEvent", 0x12: "InitPad", 0x13: "StartPad", 0x14: "StopPad",
           0x17: "ReturnFromException", 0x18: "SetDefaultExitFromException", 0x19: "SetCustomExitFromException",
           0x32: "open", 0x33: "lseek", 0x34: "read", 0x35: "write", 0x36: "close", 0x3D: "putchar",
           0x3F: "puts", 0x42: "firstfile", 0x43: "nextfile", 0x44: "rename", 0x45: "erase",
           0x4A: "InitCard", 0x4B: "StartCard", 0x4C: "StopCard", 0x56: "GetC0Table", 0x57: "GetB0Table",
           0x5B: "ChangeClearPad"},
    0xC0: {0x02: "SysEnqIntRP", 0x03: "SysDeqIntRP", 0x0A: "ChangeClearRCnt"},
}
# The three parts of this program, by where the hand-written code starts and ends (found in chapter 2
# by its style: no stack frames, return addresses in odd registers). Other discs: shifted a little.
PARTS = ((0x80038E28, "game"), (0x80042ED4, "drawing (hand-written)"), (1 << 32, "libraries"))


def main():
    exe = Exe(sys.argv[1])
    options = dict(a.split("=") for a in sys.argv[3:])
    owner, starts = discover(exe)[:2]
    starts = sorted(starts)
    body = collections.defaultdict(list)
    for a, f in owner.items():
        body[f].append(a)
    recomp = os.path.join("build", os.path.basename(os.path.dirname(os.path.abspath(sys.argv[2]))), "recomp.c")
    translated = None
    if os.path.exists(recomp):
        with open(recomp) as f:
            translated = {int(a, 16) for a in re.findall(r"^static uint32_t f_(\w+)\(uint32_t pc\);", f.read(), re.M)}

    def cov(name):
        if name not in options:
            return None
        with open(options[name], "rb") as f:
            return f.read()
    played, tested = cov("played"), cov("tested")
    time = collections.Counter()
    if "profile" in options:
        with open(options["profile"], "rb") as f:
            counts = struct.unpack("<524288I", f.read(4 * 0x80000))
        for a, f in owner.items():
            time[f] += counts[(a & 0x1FFFFF) >> 2]
    total = sum(time.values()) or 1

    calls, callers, notes = collections.defaultdict(set), collections.defaultdict(set), {}
    for f in starts:
        n, kernel, last_t1 = set(), None, None
        for a in sorted(body[f]):
            w = exe.word(a)
            op = w >> 26
            if op == 3:
                t = (a & 0xF0000000) | (w & 0x3FFFFFF) << 2
                if t in owner:
                    calls[f].add(owner[t])
                    callers[owner[t]].add(f)
            if op == 0 and w & 63 == 9:
                n.add("calls through a pointer")
            if op == 0x12 and w & (1 << 25):
                n.add("3D " + GTE.get(w & 63, f"{w & 63:02X}"))
            if w >> 16 == 0x3C00 | 0 and False:
                pass
            if op == 0x0F and w & 0xFFFF == 0x1F80:  # lui reg,0x1F80: scratchpad or hardware follows
                reg = (w >> 16) & 31
                for b in range(a + 4, a + 24, 4):
                    if b in owner and owner[b] == f:
                        v = exe.word(b)
                        if (v >> 26) in (0x0D, 0x09, 0x20, 0x21, 0x23, 0x24, 0x25, 0x28, 0x29, 0x2B) and (v >> 21) & 31 == reg:
                            off = (v & 0xFFFF) if v >> 26 == 0x0D else simm(v) & 0xFFFF
                            n.update(name for lo, hi, name in IO if lo <= off < hi)
            if w >> 16 == 0x2409:   # addiu t1,zero,n
                last_t1 = w & 0xFFFF
            if w >> 16 == 0x240A and (w & 0xFFFF) in KERNEL:  # addiu t2,zero,table: a kernel call
                kernel = w & 0xFFFF
        if kernel and last_t1 is not None:
            n.add(f"kernel call {kernel:02X}:{last_t1:02X} {KERNEL[kernel].get(last_t1, '')}".strip())
        notes[f] = n

    def ran(c, f):
        return c is not None and any(c[(a & 0x1FFFFF) >> 2] for a in body[f])

    lines = ["| Address | Instructions | Part | Translated | Called from | Calls | Ran in play | Ran in tests | Time | Touches |",
             "|---|---|---|---|---|---|---|---|---|---|"]
    tally = collections.Counter()
    for f in starts:
        part = next(name for end, name in PARTS if f < end)
        tr = "" if translated is None else ("yes" if f in translated else "no (data)")
        p, t = ran(played, f), ran(tested, f)
        tally[part, "functions"] += 1
        tally[part, "instructions"] += len(body[f])
        tally[part, "played"] += p
        tally[part, "time"] += time[f]
        lines.append(f"| {f:08X} | {len(body[f])} | {part} | {tr} | {len(callers[f])} | {len(calls[f])} | "
                     f"{'' if played is None else 'yes' if p else 'no'} | {'' if tested is None else 'yes' if t else 'no'} | "
                     f"{100 * time[f] / total:.2f}% | {', '.join(sorted(notes[f]))} |")
    head = ["# Map of the executable", "",
            "| Part | Functions | Instructions | Functions run in play | Share of run time |", "|---|---|---|---|---|"]
    for _, part in PARTS:
        head.append(f"| {part} | {tally[part, 'functions']} | {tally[part, 'instructions']} | {tally[part, 'played']} | {100 * tally[part, 'time'] / total:.1f}% |")
    hot = sorted(starts, key=lambda f: -time[f])[:25]
    head += ["", "## Where the time goes (the 25 busiest functions)", "", "| Address | Part | Time | Instructions | Touches |", "|---|---|---|---|---|"]
    head += [f"| {f:08X} | {next(name for end, name in PARTS if f < end)} | {100 * time[f] / total:.2f}% | {len(body[f])} | {', '.join(sorted(notes[f]))} |" for f in hot if time[f]]
    with open(sys.argv[2], "w", newline="\n") as f:
        f.write("\n".join(head + ["", "## Every function", ""] + lines) + "\n")
    print("\n".join(head[2:7]))
    for l in head[9:22]:
        print(l)


if __name__ == "__main__":
    main()
