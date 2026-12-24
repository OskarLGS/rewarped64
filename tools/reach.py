"""Which functions of the executable can be reached at all, and from where.

Usage: python -I tools/reach.py <PS-X EXE> <dir with extracted files> [played=<file.cov>] [out=<file>]

tools/analyze.py finds functions generously, also those nothing seems to use. This tool starts from the
entry point and from the level files, and follows every way one function can name another:

  code    a call, a jump or a branch, falling through to the next one, or its address built with
          lui + addiu/ori (that is how a function is handed over to be called later); and, in a row of
          little pieces 32 bytes apart, the piece before it: the drawing code jumps to first + n * 32
  table   a word of the executable's data that is its address
  level   a call, a built address or a word in a level file or in the extra code file

The three are tried in that order, so a function is listed under the strongest reason. What is left is
reached by nothing we can see: its callers, if any, are left over too. An address worked out in another way
(base plus index into code) would escape, so with played= (the record of tools/sweep.py) any left-over
function that did run is shown: there must be none. The list describes the game's code: do not commit it.
"""
import collections
import glob
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # the tools run with python -I
from analyze import Exe, discover, simm  # noqa: E402
from recomp_levels import gool_entries  # noqa: E402


STEP = 32  # bytes from one piece to the next in the drawing code's rows of little pieces


def named(words, address, get):
    """The addresses that machine code at `address` (None: not known) names; get(i) is word i or None."""
    out = set()
    for i in words:
        w = get(i)
        op = w >> 26
        if op in (2, 3):
            out.add((0x80000000 if address is None else address & 0xF0000000) | (w & 0x3FFFFFF) << 2)
        elif address is not None and (op in (1, 4, 5, 6, 7)):
            out.add(address + 4 * (i + 1 + simm(w)))
        elif op == 0x0F:
            r = w >> 16 & 31
            # the low half comes soon after, or anywhere later in the function: a compiler keeps the high one for several uses
            for j in range(i + 1, i + 9) if address is None else [j for j in words if j > i]:
                v = get(j)
                if v is None:
                    break
                if v >> 21 & 31 == r and v >> 26 in (9, 0x0D):
                    low = simm(v) if v >> 26 == 9 else v & 0xFFFF
                    out.add(((w & 0xFFFF) << 16) + low & 0xFFFFFFFF)
    return out


def main():
    exe = Exe(sys.argv[1])
    options = dict(a.split("=", 1) for a in sys.argv[3:])
    owner, starts, _, code_end, _ = discover(exe)
    body = collections.defaultdict(list)
    for a, f in owner.items():
        body[f].append(a)

    def get(i):
        return exe.words[i] if 0 <= i < len(exe.words) else None

    names = {}
    for f in starts:
        found = named([(a - exe.base) // 4 for a in sorted(body[f])], exe.base, get)
        for a in body[f]:  # what runs on into the next function
            before = get((a - exe.base) // 4 - 1) or 0
            leaves = before >> 26 == 2 or before >> 16 == 0x1000 or (before >> 26 == 0 and before & 63 == 8)
            if not leaves and a + 4 in owner:
                found.add(a + 4)
        if len(body[f]) <= STEP // 4 and f + STEP in body and len(body[f + STEP]) <= STEP // 4:
            found.add(f + STEP)
        names[f] = {owner[t] for t in found if t in owner} - {f}
    callers = collections.defaultdict(set)
    for f, ts in names.items():
        for t in ts:
            callers[t].add(f)

    table = {owner[w] for a in range(exe.base, exe.end, 4) if a not in owner for w in [exe.word(a)] if w in owner}
    level = set()
    pieces = list(e for e, _ in gool_entries(sys.argv[2]))
    for path in glob.glob(os.path.join(sys.argv[2], "**", "WARP*.BIN"), recursive=True):
        with open(path, "rb") as f:
            data = f.read()
        pieces.append([int.from_bytes(data[i:i + 4], "little") for i in range(0, len(data) & ~3, 4)])
    for words in pieces:
        found = named(range(len(words)), None, lambda i, w=words: w[i] if i < len(w) else None)
        level |= {owner[t] for t in found | set(words) if t in owner}

    reached = {}
    for why, seeds in (("code", {owner[exe.entry]}), ("table", table), ("level", level)):
        todo = list(seeds)
        while todo:
            f = todo.pop()
            if f not in reached:
                reached[f] = why
                todo += names[f]
    left = [f for f in starts if f not in reached]
    total = collections.Counter(reached.get(f, "nothing") for f in starts)
    size = collections.Counter()
    for f in starts:
        size[reached.get(f, "nothing")] += len(body[f])
    for why in ("code", "table", "level", "nothing"):
        print(f"{why:8} {total[why]:5} functions {size[why]:6} instructions")
    nobody = [f for f in left if not callers[f]]
    print(f"of the last, {len(nobody)} are named by nobody and {len(left) - len(nobody)} only by others left over")

    ran = set()
    if "played" in options:
        with open(options["played"], "rb") as f:
            cover = f.read()
        ran = {f for f in starts if any(cover[(a & 0x1FFFFF) >> 2] for a in body[f])}
        print(f"ran: {len(ran)} functions; reachable that never ran: {len(set(reached) - ran)}; "
              f"left over that DID run: {' '.join(f'{f:08X}' for f in left if f in ran) or 'none'}")
    if "out" in options:
        with open(options["out"], "w", newline="\n") as f:
            for s in starts:
                f.write(f"{s:08X} {len(body[s]):5} {reached.get(s, 'nothing'):8} {'ran' if s in ran else '-':4} "
                        f"{' '.join(f'{c:08X}' for c in sorted(callers[s])[:12])}\n")


if __name__ == "__main__":
    main()
