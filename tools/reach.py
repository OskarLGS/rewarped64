"""Which functions of the executable can be reached at all, from where, and which of them have never been seen running.

Usage: python3 -I tools/reach.py <PS-X EXE> <dir with extracted files> [played=<file.cov>] [logs=<file or folder>,...] [out=<file>]
       python3 -I tools/reach.py <PS-X EXE> <dir with extracted files> who=<address>

tools/analyze.py finds functions generously, also those nothing seems to use. This tool starts from the entry point and
follows every way one piece of the game can name another (docs/11, "Batch 30"):

  code    a call, a jump, a branch, falling through to the next one, an address worked out in registers (the constants are
          followed through each function, also when an index is added to them), and, in a row of little pieces 32 bytes
          apart, the piece before it: the drawing code jumps to first + n * 32
  table   a word of the executable's data that is its address, if something reached names the table it is in; when all that
          is done with the table is to read known places of it (the graphics library's table of the chip's functions), only those
  level   what the machine code in the level files' objects, any word of those objects, or the extra code file (WARP*.BIN,
          whose functions are followed one by one, like the executable's) names

What is left is sorted in groups, the first two being what the N64 can go without:

  1  nothing names it, or only others of this group; or what names it does so for an event of the music or an instruction of the
     scripts that is nowhere on the disc (IN_TUNES, IN_SCRIPTS)
  2  only through a way that the N64 has closed: CLOSED, below, and the lines "cd" and "hw" of runtime/natives.txt
  3  reached, and never seen running: a player would have to do something the recordings do not have
  4  not known: named only if a constant of one part of a function is taken for that of another ("loose"), or
     behind a question that could not be answered by reading (DOUBTFUL)

"Seen running" is what played= (the record of tools/sweep.py, R64_COVER) and logs= (R64_NATIVE=check: their lines say how many
calls each function by hand had; those of made-up situations are passed over) say. None of those may be in groups 1, 2 or 4: that is the
tool's own test, and its line says how many are. An address worked out at run time from something else than a constant would
escape: the computed jumps are listed with where they get their address. who= says what names an address. The list describes the
game's code: it goes to build/, do not commit it.
"""
import collections
import glob
import os
import re
import struct
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
from analyze import Exe, discover, explore, new_stats, simm, valid  # noqa: E402
from otherdisc import Alignment, find_gp  # noqa: E402
from recomp_levels import MARKER, Unit, gool_entries  # noqa: E402

STEP = 32  # bytes from one piece to the next in the drawing code's rows of little pieces
MOST = 12  # constants followed for one register; more than that and it is any value
MODULE = 0x8006EA78  # where the extra code file is loaded (USA); its code begins at 8006EB2C
GP = 0x80060878  # what register gp holds from the first instruction on (USA)
# Ways that are there and that nobody can take on the N64: (from, to) of a call, with to = 0 for all that a function names.
CLOSED = {
    (0x80011628, 0x80015658): "after the main loop, which ends when the word at 0x800608E4 is not 0: nothing on the disc writes it",
    (0x80072194, 0): "another program of the disc in place of this one: the bundled demo, whose way in tools/pack.py closes (nodemo)",
}
HANDLERS, KIND = 0x8005D120, 0x80035D08  # the table of the script interpreter's instructions, and the function of the one that stands for many
# Ways that only something written in the data takes: (from, to) -> what has to be there, any of them, in a tune (tunes) or in the
# scripts (scripts: a kind of the instruction KIND, and its way). The player of tunes has a table with a function for each event.
IN_TUNES = {(0x80053418, to): events for to, *events in (
    (0x80053794, "nothing: the controller 0 is done without it"), (0x80053D04, "controller 10"), (0x80053DCC, "controller 11"), (0x80053EB4, "controller 64"),
    (0x80053F5C, "controller 91"), (0x80053FE4, "controller 98"), (0x80054248, "controller 100"), (0x800542B8, "controller 101"),
    (0x80054328, "controller 121"), (0x800546CC, "tempo"))}
IN_TUNES.update({(0x8005380C, to): ["controller 100", "controller 101"] for to in (0x80057194, 0x80057488)})
IN_TUNES.update({(0x80053418, 0x80032F28 + 8 * i): ["controller 98", "another marker"] for i in range(20)})  # called when a count of markers that are no loop is 2
IN_SCRIPTS = {(0x80036738, 0x8001AAC8): (12, 7), (0x800363D0, 0x80021008): (10, 4)}
CROSSED = {(0x80053418, 0x80052F2C), (0x8003D2C0, 0x8004F088)}  # "loose" names read by hand: the two halves belong to different addresses
# Named by code that runs, but behind a question for which reading it did not find what makes the answer be yes.
DOUBTFUL = {
    **dict.fromkeys((0x8003079C, 0x800307F4, 0x800308B8, 0x80032154), "a starting place of its own, in a word where the program only writes 'none'"),
    0x80056E6C: "two flags of a track that no function sets", 0x80056648: "the tune that follows another, a number that is 'none' in what is loaded",
    **dict.fromkeys((0x800554A0, 0x80055500, 0x80055508), "the music player's clock at half speed"),
    **dict.fromkeys((0x80058CB4, 0x80058CBC, 0x80059190), "an instrument that is noise"),
    0x80057AB0: "a voice told to be freed while it is noise", 0x8005B348: "a bank of instruments without its size",
}
PRINTED = {(0x8004C284, 0x8005F3C0)}  # (function, address) of a table that the function only prints, read by hand
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
LISTS = os.path.join(ROOT, "runtime")  # where natives.txt is


def named_loosely(words, address, get):
    """The addresses that machine code at `address` (None: not known) may name, any low half with any high half before it
    in the same register; get(i) is word i or None."""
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


def other_table(exe, pc):
    """The cases of a jump table that analyze.jump_table does not see: its address made whole (lui, addiu) before the index is added."""
    before = [(a, exe.word(a)) for a in range(pc - 4, pc - 64, -4) if exe.has(a)]
    for a, w in before:
        if w >> 26 == 9 and w >> 21 & 31 == w >> 16 & 31:
            high = next((v for b, v in before if b < a and v >> 26 == 0x0F and v >> 16 & 31 == w >> 16 & 31), None)
            count = next((v & 0xFFFF for _, v in before if v >> 26 == 0x0B), 0)
            if high is not None:
                table = ((high & 0xFFFF) << 16) + simm(w)
                cases = [exe.word(t) for t in range(table, table + 4 * count, 4) if exe.has(t)]
                return cases if cases and all(exe.has(c) for c in cases) else []
    return []


class Code:
    """The executable with the extra code file at its place, and what each function of both names."""

    def __init__(self, exe_path, folder):
        self.exe = exe = Exe(exe_path)
        self.owner, starts, stats, self.code_end, _ = discover(exe)
        code_only = natives()[0]  # every function is by hand: what is not there is data that looked like code, or the odd word between two functions
        self.owner = {a: f for a, f in self.owner.items() if f in code_only}
        self.tables = {**stats["tables"], **{pc: other_table(exe, pc) for pc in stats["unresolved"]}}
        self.words = {exe.base + 4 * i: w for i, w in enumerate(exe.words)}
        self.starts = set(starts) & set(self.owner)
        self.module = set()
        for path in glob.glob(os.path.join(folder, "**", "WARP*.BIN"), recursive=True):
            with open(path, "rb") as f:
                data = f.read()
            extra = Exe.__new__(Exe)
            extra.entry, extra.base = 0, MODULE
            extra.words = struct.unpack(f"<{len(data) // 4}I", data[:len(data) & ~3])
            extra.end = MODULE + 4 * len(extra.words)
            self.words.update({MODULE + 4 * i: w for i, w in enumerate(extra.words)})
            seeds = {MODULE + 4 * i for i, w in enumerate(extra.words) if w >> 16 == 0x27BD and w & 0x8000}
            seeds |= {MODULE + 4 * (i + 2) for i, w in enumerate(extra.words[:-2]) if w == 0x03E00008 and extra.words[i + 2] and valid(extra.words[i + 2])}
            stats, owner = new_stats(), {}
            self.module = set(explore(extra, sorted(seeds, reverse=True), owner, stats))
            for pc in sorted(stats["unresolved"]):
                stats["tables"][pc] = other_table(extra, pc)
                self.module |= set(explore(extra, stats["tables"][pc], owner, stats))
            self.owner.update(owner)
            self.tables.update(stats["tables"])
        self.body = collections.defaultdict(list)
        for a, f in self.owner.items():
            self.body[f].append(a)
        self.jumps = []  # (at, function, how it gets the address)
        self.names, self.loose, self.data = {}, {}, {}
        self.slots, self.escaped = {}, set()  # places of tables read through a variable with the table's address; those variables whose value goes elsewhere
        runs = collections.defaultdict(list)
        for a, (_, first) in data_tables(self).items():
            runs[first].append(a)
        self.table_at = {x for run in runs.values() for x in range(run[0] - 16, run[-1] + 4, 4)}  # a table may begin with words that are something else
        for f in sorted(self.body):
            self.follow(f)

    def follow(self, f):
        """What function f names. Constants are followed in registers: a value is a set of (constant, is something unknown added
        to it?), None for any. Of a call only its answer is
        taken to change: that can add names, not lose them."""
        w_at, addrs = self.words, set(self.body[f])
        state, todo, code = {}, [(f, {0: frozenset([(0, False)]), 28: frozenset([(GP, False)])})], set()
        read = set()

        slots, escaped = set(), set()

        def spoil(value):
            """A table's address goes where it is not followed: all of that table counts as used."""
            escaped.update(k for _, k in value or () if k is not True and k is not False)

        def merge(into, new):
            changed = False
            for r in set(into) | set(new):
                a, b = into.get(r), new.get(r)
                c = None if a is None or b is None else a | b
                if c is not None and len(c) > MOST:
                    c = None
                if c != a:
                    changed = True
                    if c is None:
                        into.pop(r, None)
                    else:
                        into[r] = c
            return changed

        def step(pc, s):
            """The instruction at pc, on state s."""
            w = w_at[pc]
            op, rs, rt, rd, fn = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w & 63
            value, to = None, rt
            if op == 0x0F:
                value = frozenset([((w & 0xFFFF) << 16, False)])
            elif op in (8, 9, 0x0D):
                if s.get(rs) is not None:
                    low = w & 0xFFFF if op == 0x0D else simm(w)
                    value = frozenset(((c + low) & 0xFFFFFFFF if c or not k else 0, k) for c, k in s[rs])
                    if rs:  # a pointer that takes a step is no name of a function, only of data
                        (read if rs == rt and any(c & 0xFFFF for c, _ in s[rs]) else code).update(c for c, k in value if k is True or k is False)
            elif 0x20 <= op <= 0x2E or op in (0x32, 0x3A):
                if s.get(rs) is not None:
                    for c, k in s[rs]:
                        at = (c + simm(w)) & 0xFFFFFFFF
                        if k is True or k is False:
                            read.add(at)
                        elif op == 0x23:
                            slots.add((k, at))
                            value = frozenset()  # one of the table's functions
                        if op == 0x23 and k is False and self.words.get(at, 0) in self.table_at:
                            value = frozenset([(self.words[at], at)])  # the address of a table, kept in a variable
                if op >= 0x28 and op != 0x32:
                    spoil(s.get(rt))
                if op >= 0x28 and op != 0x32:
                    to = 0
            elif op == 0:
                to = rd if fn not in (8, 0x18, 0x19, 0x1A, 0x1B, 0x11, 0x13, 0x0C, 0x0D) else 0
                if fn in (0x20, 0x21, 0x25):
                    a, b = s.get(rs), s.get(rt)
                    for x, y in ((a, rt), (b, rs)):
                        if y:
                            spoil(x)
                    if a is not None and b is not None:
                        value = frozenset(((x + y) & 0xFFFFFFFF, k or l) for x, k in a for y, l in b)
                        code.update(c for c, k in value if k is True or k is False)
                    elif a is not None or b is not None:
                        value = frozenset((x, True) for x, _ in (a or b) if x >> 16)
                    if value is not None and not value or value is not None and len(value) > MOST:
                        value = None
            elif op in (0x10, 0x12):
                to = rt if rs in (0, 2) else 0
            elif op < 8:
                to = 0
            if to:
                if value is None:
                    s.pop(to, None)
                else:
                    s[to] = value

        rounds = collections.Counter()
        while True:
            while todo:
                pc, s = todo.pop()
                s = dict(s)
                while pc in addrs:
                    rounds[pc] += 1
                    if pc in state:
                        if not merge(state[pc], s) or rounds[pc] > 60:
                            break
                        s = dict(state[pc])
                    else:
                        state[pc] = dict(s)
                    w = w_at[pc]
                    op, rs, rt, fn = w >> 26, w >> 21 & 31, w >> 16 & 31, w & 63
                    if op == 0 and fn in (8, 9) or 1 <= op <= 7:
                        target = pc + 4 + 4 * simm(w) if op not in (2, 3) else pc & 0xF0000000 | (w & 0x3FFFFFF) << 2
                        before = dict(s)
                        if pc + 4 in addrs:
                            step(pc + 4, s)
                            state.setdefault(pc + 4, before)
                        if op == 0:
                            if rs != 31:
                                self.jump(pc, f, before.get(rs), code)
                            if fn == 8:
                                todo += [(t, s) for t in self.tables.get(pc, []) if t in addrs]
                                code.update(self.tables.get(pc, []))
                                break
                        else:
                            code.add(target)
                            if op != 3 and not (op == 1 and rt & 16):
                                todo.append((target, s))
                            if op == 2 or w >> 16 in (0x1000, 0x0401):  # beq zero,zero and bgez zero: always
                                break
                        if op == 3 or op == 0:
                            # what is left in an argument's register goes to who is called; but not to the kernel, nor to the table's own functions (all of one argument)
                            kernel = op == 3 and any(w_at.get(target + i, 0) >> 16 == 0x240A or w_at.get(target + i) == 0x0C for i in (0, 4))
                            if op == 3 and not kernel or op == 0 and before.get(rs) != frozenset():
                                for r in (2, 4, 5, 6, 7):
                                    spoil(s.get(r))
                            for r in (1, 2, 3):  # what a call answers, and the assembler's own register
                                s.pop(r, None)
                            for r in [r for r in range(4, 16) if any(k is not True and k is not False for _, k in s.get(r, ()))]:
                                s.pop(r)
                        pc += 8
                        continue
                    step(pc, s)
                    pc += 4
                    if pc not in addrs:
                        code.add(pc)  # runs on into the next function
            left = [a for a in addrs if a not in state]
            if not left:
                break
            todo.append((min(left), {0: frozenset([(0, False)]), 28: frozenset([(GP, False)])}))  # a place come to from elsewhere: a table's case
        everywhere = named_loosely([a // 4 for a in sorted(addrs)], 0, lambda i: w_at.get(i * 4))
        if len(addrs) <= STEP // 4 and w_at[f] >> 16 != 0x240A and f + STEP in self.body and len(self.body[f + STEP]) <= STEP // 4:
            code.add(f + STEP)
        self.slots[f], self.escaped = slots, self.escaped | escaped
        self.names[f] = {self.owner[a] for a in code if a in self.owner} - {f}
        self.data[f] = {a for a in code | read if a in self.words and a not in self.owner and (f, a) not in PRINTED}
        self.loose[f] = {self.owner[a] for a in everywhere if a in self.owner} - {f} - self.names[f] - {t for g, t in CROSSED if g == f}

    def jump(self, pc, f, value, code):
        """A jump or call through a register, for the list of those that escape."""
        if self.words.get(pc - 4, 0) >> 16 == 0x240A:  # li t2,0xA0: a door to the kernel
            return
        if self.tables.get(pc):
            return
        self.jumps.append((pc, f, "into code at " + " ".join(f"{c:08X}" for c in sorted({c for c, _ in value})) + (" + an index" if any(k for _, k in value) else "")
                           if value and any(c in self.owner for c, _ in value) else "what memory or a register says"))


def data_tables(code):
    """The words of data that are addresses of functions: word's address -> (function, first address of its table). A table is a
    run of such words, at most three other words apart (records), none of these being something the code names by itself."""
    named = set().union(*code.data.values()) if code.data else set()
    found = [a for a in sorted(code.words) if a not in code.owner and code.words[a] in code.owner]
    out, first, last = {}, None, None
    for a in found:
        if last is None or a - last > 16 or any(b in named for b in range(last + 4, a, 4)):
            first = a
        out[a] = code.owner[code.words[a]], first
        last = a
    return out


def reach(code, closed, loosely=False, stop=()):
    """function -> why it is reached. closed: (from, to) ways not taken; stop: functions followed no further."""
    tables = data_tables(code)
    runs = collections.defaultdict(list)
    for a, (f, first) in tables.items():
        runs[first].append((a, f))
    followed = {k for s in code.slots.values() for k, _ in s} - code.escaped  # variables with a table's address that is only used to read one place of it
    ends = {first: max(a for a, _ in run) for first, run in runs.items()}
    level_code, level_data = code.level
    reached, live = {}, set()
    every = sorted(set().union(*code.data.values()) | level_data | {w for a, w in code.words.items() if a not in code.owner and w in code.words and w not in code.owner})

    def go(todo):
        while todo:
            f, why = todo.pop()
            if f in reached:
                continue
            reached[f] = why
            if f in stop:
                continue
            for t in code.names[f] | (code.loose[f] if loosely else set()):
                if (f, t) not in closed and (f, 0) not in closed:
                    todo.append((t, "level" if f in code.module else why))
            if (f, 0) not in closed:
                live.update(code.data[f])

    def tables_reached():
        """The runs that something reached names: an address in the run, or the nearest named one before it, a page at most."""
        import bisect
        more = []
        points = {w for a, w in code.words.items() if a not in code.owner and w in code.words and w not in code.owner and a not in followed}
        more += [(code.owner[code.words[at]], "table") for f in reached if f not in stop for _, at in code.slots[f]
                 if code.words.get(at) in code.owner and code.owner[code.words[at]] not in reached and (f, 0) not in closed]
        marks = sorted(every)
        for first, run in runs.items():
            i = bisect.bisect_right(marks, first) - 1
            near = {marks[i]} if i >= 0 and first - marks[i] < 0x1000 else set()
            inside = set(marks[bisect.bisect_left(marks, first):bisect.bisect_right(marks, ends[first])])
            if (near | inside) & (live | points):
                more += [(f, "table") for _, f in run if f not in reached]
        return more

    go([(code.owner[code.exe.entry], "code")])
    while True:
        more = tables_reached()
        if not more:
            break
        go(more)
    live.update(level_data)
    go([(f, "level") for f in level_code])
    while True:
        more = tables_reached()
        if not more:
            break
        go(more)
    return reached


def levels(code, folder):
    """What the objects of the level files name: functions, and places in the executable's data; and who, for who=. Of the machine
    code in them (found as tools/recomp_levels.py does), calls, jumps and addresses built; and any word of the object that is
    the address where a function begins."""
    functions, data, who = set(), set(), collections.defaultdict(set)
    for words, files in gool_entries(folder):
        lo, hi = (words[5] // 4, words[6] // 4) if words[3] > 1 else (0, 0)
        unit = Unit(words, lo, hi, [i + 1 for i in range(lo, hi) if words[i] == MARKER])
        found = named_loosely(sorted(unit.code | unit.slots), None, lambda i, w=words: w[i] if i < len(w) else None)
        for t in found | (set(words) & (code.starts | code.module)) | {w for w in words if w in code.words and w not in code.owner}:
            if t in code.owner:
                functions.add(code.owner[t])
                who[code.owner[t]] |= files
            elif t in code.words and not t & 3:
                data.add(t)
    return functions, data, who


def handler_calls(code, at):
    """The functions that the instruction whose code begins at `at` calls, up to where it goes back to the interpreter's loop."""
    end = next(a for a in range(at, at + 512, 4) if (w := code.words[a]) >> 26 == 2 or w >> 26 == 0 and w & 63 == 8 or w >> 16 in (0x1000, 0x0401))
    return named_loosely(range(at // 4, end // 4 + 2), 0, lambda i: code.words[4 * i]) & code.starts | {
        0x80000000 | (code.words[a] & 0x3FFFFFF) << 2 for a in range(at, end + 4, 4) if code.words[a] >> 26 in (2, 3)} & code.starts


def scripts(code, folder):
    """Which level files have each instruction of the scripts, wherever it is written in them, whether it is run or not: number ->
    files; and of KIND, the one that stands for many, (kind, way) -> files. The words of machine code are left out."""
    kind = next(i for i in range(82) if KIND in handler_calls(code, code.words[HANDLERS + 4 * i]))
    out = collections.defaultdict(set)
    for words, files in gool_entries(folder):
        lo, hi = (words[5] // 4, words[6] // 4) if words[3] > 1 else (0, 0)
        unit = Unit(words, lo, hi, [i + 1 for i in range(lo, hi) if words[i] == MARKER])
        for i in range(lo, hi):
            if i not in unit.code and i not in unit.slots and words[i] >> 24 < 82:
                out[words[i] >> 24] |= files
                if words[i] >> 24 == kind:
                    out[words[i] >> 20 & 15, words[i] >> 15 & 31] |= files
    return kind, out


def tunes(folder):
    """The kinds of event in the tunes of all level files (the maker's format for several tunes in one file, "pQES"), and how many."""
    seen, many = set(), 0
    for path in glob.glob(os.path.join(folder, "**", "*.NSF"), recursive=True):
        with open(path, "rb") as f:
            data = f.read()
        for found in re.finditer(b"pQES", data):
            tune = found.start() + 6
            while 0 < (size := int.from_bytes(data[tune + 9:tune + 13], "big")) < 0x10000 and tune + 13 + size <= len(data) and data[tune:tune + 1] == b"\0":
                at, end, status, many = tune + 13, tune + 13 + size, 0, many + 1
                while at < end:
                    while data[at] & 0x80:  # how long to wait
                        at += 1
                    at += 1
                    if data[at] & 0x80:
                        status, at = data[at], at + 1
                    if status == 0xFF:
                        if data[at] == 0x2F:
                            break
                        if data[at] != 0x51:
                            raise SystemExit(f"{path}: an event that is not known in the tune at {tune:X}")
                        seen.add("tempo")
                        at += 4
                    elif status >> 4 == 11:
                        seen.add(f"controller {data[at]}")
                        if data[at] == 99 and data[at + 1] not in (20, 30):
                            seen.add("another marker")
                        at += 2
                    else:
                        seen.add(f"{status >> 4:X}")
                        at += 1 if status >> 4 in (12, 13) else 2
                tune += 13 + size
    return seen, many


def elsewhere(exe):
    """The addresses above are the USA disc's. For another disc of the third game they are put where that one has them, and the list of
    functions by hand is the one tools/handfor.py made for it."""
    global LISTS
    region = os.path.basename(os.path.dirname(os.path.abspath(exe)))
    LISTS = os.path.join(ROOT, "build", region, "hand")
    al = Alignment(glob.glob(os.path.join(ROOT, "extracted", "usa", "SCUS_*.*"))[0], exe)

    def there(x):
        if isinstance(x, int):
            return x if x < 0x80010000 else al.find(x)[0] or sys.exit(f"{x:08X}: not found on the other disc")
        return type(x)(map(there, x)) if isinstance(x, (tuple, set)) else {there(k): v for k, v in x.items()} if isinstance(x, dict) else x

    for name in ("MODULE", "CLOSED", "HANDLERS", "KIND", "IN_TUNES", "IN_SCRIPTS", "CROSSED", "DOUBTFUL", "PRINTED"):
        globals()[name] = there(globals()[name])
    globals()["GP"] = find_gp(Exe(exe))


def natives():
    """runtime/natives.txt: address -> (name, has C of its own?), and those of the lines "cd" and "hw"."""
    names, library, spare = {}, set(), set()
    with open(os.path.join(LISTS, "natives.txt"), encoding="utf-8") as f:
        for p in (l.split() for l in f if l.strip() and l[0] != "#"):
            others = [int(x, 16) for x in p[p.index("drops") + 1 if "drops" in p else 4 if p[3:4] in (["scenery"], ["doors"], ["whole"]) else len(p):] if len(x) == 8]
            if p[3:4] == ["spare"]:
                spare = {int(p[0], 16)} | {int(x, 16) for x in p[4:]}
            if p[3:4] in (["spare"], ["data"]):
                continue
            names[int(p[0], 16)] = p[2], True
            for a in others:
                names.setdefault(a, (p[2], p[3] == "doors"))
            if "cd" in p[3:] or "hw" in p[3:]:
                library |= {int(p[0], 16), *others}
    return names, library, spare


def seen_running(code, options):
    ran = set()
    if "played" in options:
        with open(options["played"], "rb") as f:
            cover = f.read()
        ran = {f for f in code.body if any(cover[(a & 0x1FFFFF) >> 2] for a in code.body[f] if a < code.code_end)}
    for path in filter(None, options.get("logs", "").split(",")):
        for log in glob.glob(os.path.join(path, "**", "*.log"), recursive=True) if os.path.isdir(path) else [path]:
            with open(log, encoding="latin-1") as f:
                text = f.read()
            for part in re.split(r"^(?=visit \d+:)", text, flags=re.M):  # an object made where the game never would is a made-up situation
                if not (part.startswith("visit") and part.split("\n", 1)[0].endswith(" made")) and "\nastray:" not in part:
                    ran |= {int(m[1], 16) for m in re.finditer(r"^native (8[0-9A-F]{7}): [1-9]\d* calls", part, re.M)}
    return ran & code.starts


def main():
    options = dict(a.split("=", 1) for a in sys.argv[3:])
    if "SCUS" not in os.path.basename(sys.argv[1]):
        elsewhere(sys.argv[1])
    code = Code(sys.argv[1], sys.argv[2])
    functions, data, who = levels(code, sys.argv[2])
    code.level = functions, data
    callers = collections.defaultdict(set)
    for f, ts in code.names.items():
        for t in ts:
            callers[t].add(f)
    names, library, spare = natives()

    def name(a):
        return f"{a:08X}:{names[a][0] if a in names else 'extra' if a in code.module else '?'}"

    if "who" in options:
        a = int(options["who"], 16)
        print("named by", " ".join(name(c) for c in sorted(callers[a])) or "no code")
        print("loosely by", " ".join(name(c) for c in sorted(f for f in code.loose if a in code.loose[f])) or "none")
        print("in the data at", " ".join(f"{t:08X} (table from {v[1]:08X})" for t, v in data_tables(code).items() if v[0] == a) or "none")
        print("in level files", " ".join(sorted(who[a])) or "none")
        return

    kind, used = scripts(code, sys.argv[2])
    events, many = tunes(sys.argv[2])
    unasked = {way for way, needs in IN_TUNES.items() if not events & set(needs)} | {way for way, need in IN_SCRIPTS.items() if need not in used}
    reached = reach(code, unasked)
    opened = reach(code, unasked | set(CLOSED), stop=library)
    loose = reach(code, unasked, loosely=True)
    asked = reach(code, set())
    ran = seen_running(code, options)
    group = {}
    for f in sorted(code.starts):
        if f in library:
            group[f] = 2
        elif f not in reached:
            group[f] = 4 if f in loose else 1
        elif f not in opened:
            group[f] = 2
        else:
            group[f] = 0 if f in ran else 4 if f in DOUBTFUL else 3
    n, size, own = (collections.Counter() for _ in range(3))
    for f, g in group.items():
        n[g] += 1
        size[g] += len(code.body[f])
        own[g] += names.get(f, ("", False))[1]
    for g, what in enumerate(("seen running", "nothing gets to them", "closed on the N64", "reached, never seen running", "not known")):
        print(f"{g or '-'} {what:28} {n[g]:5} functions {size[g]:6} instructions, {own[g]} with C of their own")
    wrong = [f for f, g in group.items() if g in (1, 4) and f in ran]
    unasked_for = [f for f, g in group.items() if g == 1 and f in asked]
    print(f"of group 1, {len(unasked_for)} functions are named, but for something that none of the {many} tunes nor any script on the disc has")
    print(f"seen running: {len(ran)}; of those in group 1 or 4: {len(wrong)} {' '.join(map(name, wrong))}")
    wrong = [f for f, g in group.items() if g == 2 and f in ran and f not in library]
    print(f"in group 2 and not of the disc's or controllers' libraries: {len(wrong)} {' '.join(map(name, wrong))}")
    print(f"on the line \"spare\" and in no group that allows it: {' '.join(name(f) for f in sorted(spare) if group.get(f) not in (1, 2)) or 'none'}")
    into = [j for j in code.jumps if j[2].startswith("into") and j[1] in reached]
    print(f"computed jumps and calls in what is reached: {sum(j[1] in reached for j in code.jumps)}, {len(into)} of them into code by an index")
    if "out" in options:
        with open(options["out"], "w", newline="\n") as f:
            for s in sorted(code.starts):
                f.write(f"{s:08X} {len(code.body[s]):5} group {group[s] or '-'} {opened.get(s) or reached.get(s, 'nothing'):8} {'ran' if s in ran else '-':4} {'spare' if s in spare else 'own' if names.get(s, ('', 0))[1] else 'part':5} "
                        f"{names.get(s, ('?',))[0]:28} from {' '.join(name(c) for c in sorted(callers[s])[:6])} {'levels ' + ' '.join(sorted(who[s])) if who[s] else ''}\n")
            for i in range(82):
                calls = handler_calls(code, code.words[HANDLERS + 4 * i])
                f.write(f"script instruction {i:2} at {code.words[HANDLERS + 4 * i]:08X} calls {' '.join(name(c) + (' (never seen)' if c not in ran else '') for c in sorted(calls)) or 'nothing'}: {len(used[i])} level files {' '.join(sorted(used[i])) if len(used[i]) < 9 else ''}\n")
            for (k, way), files in sorted((x for x in used.items() if isinstance(x[0], tuple))):
                f.write(f"script instruction {kind}, kind {k} way {way}: {len(files)} level files {' '.join(sorted(files)) if len(files) < 9 else ''}\n")
            for at, fn, what in sorted(set(code.jumps)):
                f.write(f"jump at {at:08X} in {name(fn)}: {what}\n")


if __name__ == "__main__":
    main()
