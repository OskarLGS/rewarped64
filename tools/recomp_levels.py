"""Translate the native code found inside the level files from MIPS to C.

Usage: python -I tools/recomp_levels.py <dir with extracted files> <output.c> [module | module=<sum>,<sum>... | cartridge]

"module" keeps only the extra code file (WARP*.BIN); "module=" also the pieces of level files
with those sums (the N64, which has no memory for all of them: docs/06). Each piece's sum is
printed and written in the output; R64_UNITS in the trace says which pieces run how much.

"cartridge" is for the N64's ROM with all of them, each brought to memory when its level needs it
(docs/06, tools/levelcode.py): <output.c> then has only the tables, <output>_0.c to _3.c the pieces,
and <output>.txt says of each piece its sum, its words and the level files that have it.

Stretches written by hand (runtime/level_natives.txt, docs/11 "The code of the level files"): <output>_hands.c says
which they are, for the PC, where both are there; in what is made for the N64 they take the place of the original.

The game's objects are driven by a bytecode of its own, stored in "GOOL" entries of the
level files. That bytecode can switch to real MIPS instructions and back: a marker word,
then machine code, until the code jumps back to the bytecode interpreter. This tool finds
those pieces, follows them and writes them as C.

Unlike the executable, this code has no fixed address: a level page lands wherever there
is room. So the C is written relative to a base address, every instruction is a place where
the function can be entered, and at run time a piece of memory is recognised by its
contents (see level_find in runtime/interp.c). docs/04-translating-to-c.md has the story.
"""
import collections
import glob
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # the tools run with python -I
from analyze import simm, valid  # noqa: E402
from recomp import HEADER, assign, is_control, load_target, plain, reg, sees_old  # noqa: E402

PAGE = 0x10000
GOOL = 11            # entry type
NEAR_LEVEL = 3000  # words; in a piece shorter than this two places are never 32 KB apart on the N64
NEAR_CODE = 800  # nor in one with fewer instructions than this still translated, the rest being by hand
MARKER = 0x49BE0BE0  # bytecode instruction "machine code follows"
BACK = 21            # register s5: where the bytecode interpreter wants to be called back


def gool_entries_of(path):
    """The GOOL entries of a level file."""
    with open(path, "rb") as f:
        data = f.read()
    for off in range(0, len(data), PAGE):
        page = data[off:off + PAGE]
        magic, kind, _, n = struct.unpack_from("<HHII", page)
        if magic != 0x1234 or kind != 0:
            continue
        offsets = struct.unpack_from(f"<{n + 1}I", page, 16)
        for a, b in zip(offsets, offsets[1:]):
            entry = page[a:b]
            if len(entry) >= 16 and struct.unpack_from("<I", entry)[0] == 0x100FFFF and struct.unpack_from("<I", entry, 8)[0] == GOOL:
                yield entry[:len(entry) & ~3]


def gool_entries(folder):
    """Every distinct GOOL entry of every level file, as a tuple of words, and the names of the files that have it."""
    seen = {}
    for path in sorted(glob.glob(os.path.join(folder, "**", "*.NSF"), recursive=True)):
        for entry in gool_entries_of(path):
            seen.setdefault(entry, set()).add(os.path.basename(path)[6:8])
    return [(struct.unpack(f"<{len(e) // 4}I", e), files) for e, files in seen.items()]


def checksum(words):
    """The sum of the words and the sum of the running sums, 32 bits each (the second sees the
    order): what level_find compares memory with (runtime/interp.c)."""
    a = b = 0
    for w in words:
        a = (a + w) & 0xFFFFFFFF
        b = (b + a) & 0xFFFFFFFF
    return b << 32 | a


ASK = 0x1FBE0897  # how a script asks which language it is; a pack with one has "push the constant", 0x11800E1F and the language << 12, there


def asks(words):
    """What of a piece's sum moves when its questions about the language are answered in the pack (one_language in
    tools/pack.py): how many it has << 24, and how much each weighs in the sum of the running sums. level_here allows for it."""
    where = [i for i, w in enumerate(words) if w == ASK]
    assert len(where) < 256 and sum(len(words) - i for i in where) < 1 << 24
    return len(where) << 24 | sum(len(words) - i for i in where)


def by_hand(sums):
    """runtime/level_natives.txt: for each piece of this disc with functions written by hand, place -> (name in C, 0 for a
    stretch of a script, 1 where a function of the extra code file begins, 2 where a call it made comes back).
    And for each piece and name whose places are not the ones its C says, because it is for another disc (tools/handfor.py): from
    which place of the USA disc on, how far they have moved."""
    hands, elsewhere, moved = {}, 0, {}
    with open(os.path.join(os.environ.get("HAND") or os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "runtime"), "level_natives.txt"), encoding="utf-8") as f:
        for line in f:
            part = line.split("#")[0].split()
            if not part:
                continue
            if int(part[0], 16) not in sums:
                elsewhere += 1
                continue
            here, kind, places = hands.setdefault(sums.index(int(part[0], 16)), {}), 0, part[2:]
            if "moved" in places:
                k = places.index("moved")
                moved[sums.index(int(part[0], 16)), part[1]] = [tuple(int(v, 16) for v in x.split(":")) for x in places[k + 1:]]
                places = places[:k]
            for k, place in enumerate(x for x in places if x != "parts"):
                kind = 0 if "parts" not in places else 1 if k == 0 else 2
                assert int(place, 16) // 4 not in here, f"runtime/level_natives.txt: {place} is there twice"
                here[int(place, 16) // 4] = part[1], kind
    if elsewhere:
        print(f"runtime/level_natives.txt: {elsewhere} lines are of pieces this disc does not have")
    return hands, moved


def for_places_moved(name, new, steps, static=""):
    """A function by hand that is called with the places of this disc and knows those of the USA one: they are changed on the way in, and
    where the script goes on (s5) on the way out."""
    def pick(at, back):
        said = f"{steps[0][1] & 0xFFFFFFFF:#x}u"
        for start, shift in steps[1:]:
            said = f"PICK({at} >= {start + (shift if back else 0):#x}u, {shift & 0xFFFFFFFF:#x}u, {said})"
        return said
    return [f"void {name}(uint32_t, uint32_t);", f"{static}void {new}(uint32_t at, uint32_t base)", "{", f"    {name}(at - {pick('at', True)}, base);",
            "    at = R[21] - base;", f"    if (R[21] && at < 0x10000) R[21] += {pick('at', False)};", "}"]


def translatable(w, i):
    return valid(w) and not (w >> 26 == 0 and w & 63 in (0x0C, 0x0D)) and (is_control(w) or "fatal(" not in plain(w, i * 4))


class Unit:
    """The machine code of one entry: the words from the first to the last instruction reached."""

    def __init__(self, words, lo, hi, seeds, address=None):
        """words[lo:hi] may hold code; seeds are instructions known to be reached. address: where
        the words are loaded, if that is fixed (then calls inside them can be followed)."""
        self.code = set()    # instructions that start with a check: places the function can be entered
        self.slots = set()   # delay slots, run together with their branch
        heads = set(seeds)   # instructions reached from somewhere other than the one before them
        todo = list(seeds)
        while todo:
            i = todo.pop()
            if i in self.code or not lo <= i < hi or not translatable(words[i], i):
                continue
            w = words[i]
            if not is_control(w):
                self.code.add(i)
                todo.append(i + 1)
                continue
            # a branch and its delay slot go together, or not at all
            if i + 1 >= hi or is_control(words[i + 1]) or not translatable(words[i + 1], i + 1):
                continue
            op, rs, fn = w >> 26, (w >> 21) & 31, w & 63
            if op not in (0, 2, 3) and not lo <= i + 1 + simm(w) < hi:
                continue                 # a branch out of the bytecode: this is not code, we strayed into data
            self.code.add(i)
            self.slots.add(i + 1)
            if op == 0 and fn == 8:      # jr: gone
                continue
            if op == 0 and fn == 9:      # jalr: a call, except the one that goes back to the bytecode
                if rs != BACK or address is not None:
                    todo.append(i + 2)
                    heads.add(i + 2)
                continue
            if op in (2, 3) and address is not None:
                todo.append(((0x80000000 | (w & 0x3FFFFFF) << 2) - address) // 4)
                heads.add(todo[-1])
            if op == 2:                  # j
                continue
            if op != 3:                  # a branch
                todo.append(i + 1 + simm(w))
                heads.add(todo[-1])
            if w >> 16 != 0x1000:        # anything but "always taken"
                todo.append(i + 2)
                heads.add(i + 2)
        self.hands, self.moved, self.starts, self.doors = {}, {}, {}, set()  # doors: what is called or in the table of the extra code file
        if self.code:
            self.seeds = {i - min(self.code) for i in seeds if i in self.code}
            self.lo, self.hi = min(self.code), max(self.code | self.slots) + 1
            self.words = words[self.lo:self.hi]
            self.home = address + 4 * self.lo if address else 0  # where the kept words sit, if that is fixed
            self.heads = self.find_heads(words, heads)
            self.code = {i - self.lo for i in self.code}
            self.heads = {i - self.lo for i in self.heads}
            self.slots = {i - self.lo for i in self.slots}

    def after(self, i):
        """The instructions that may follow this one, without going into what it calls."""
        w = self.words[i]
        if not is_control(w):
            return [i + 1]
        op, rs, fn = w >> 26, (w >> 21) & 31, w & 63
        if op == 0 and (fn == 8 or rs == 31):
            return []
        if op == 2 and self.home:  # a jump inside the extra code file, which knows where it is
            return [((0x80000000 | (w & 0x3FFFFFF) << 2) - self.home) // 4]
        return ([i + 1 + simm(w)] if op not in (0, 2, 3) else []) + ([i + 2] if op != 2 and w >> 16 != 0x1000 else [])

    def only_the_rest(self):
        """For the N64: what is written by hand goes, and with it what only it led to. (Something may still stop there
        halfway, if the game comes from a snapshot made with the original: the interpreter does that.)"""
        # What is behind the end of a function may be only the rest of the same one: no door of its own, if one by hand gets there
        inside, todo = set(), list(self.starts.values())
        while todo:
            i = todo.pop()
            if i not in inside and i in self.code:
                inside.add(i)
                todo += self.after(i)
        reached, todo = set(), [i for i in self.seeds if i not in self.hands and (i in self.doors or i not in inside)]
        while todo:
            i = todo.pop()
            if i in reached or i not in self.code or i in self.hands:
                continue
            reached.add(i)
            todo += self.after(i)
        before = len(self.code | self.slots)
        self.slots = {i + 1 for i in reached if is_control(self.words[i])}
        self.code = reached
        self.heads = self.heads & reached | set(self.hands)
        return before - len(reached | self.slots)

    def find_heads(self, words, heads):
        """Where runs start. A run is a stretch of instructions entered only at its first one,
        so time can be charged once for all of it. Besides the places execution arrives at from
        elsewhere, a run must end wherever the rule "one instruction at a time" could tell the
        difference: after an instruction that changes what interrupts are let through, and
        around a load whose value the next instruction must not see yet."""
        code = self.code
        heads = {i for i in heads if i in code}
        for i in code:
            w = words[i]
            if i - 1 not in code or is_control(words[i - 1]) or (i - 2 in code and is_control(words[i - 2])):
                heads.add(i)
            if is_control(w):
                continue
            op, fn = w >> 26, w & 63
            r = load_target(w)
            if op == 0x10 or (op == 0 and fn in (0x0C, 0x0D)):
                heads.add(i + 1)
            if r and (i + 1 >= len(words) or sees_old(words[i + 1], r)):
                heads.update((i + 1, i + 2))
        return heads & code

    def emit(self, out, name):
        words, code, heads = self.words, self.code, self.heads

        def at(i):
            return f"base + 0x{i * 4 & 0xFFFFFFFF:X}u"

        def jump(i):
            return f"goto L_{i};" if i in heads else f"return {at(i)};"

        def instr(i, in_slot):
            w = words[i]
            r = load_target(w)
            late = r and (in_slot or i + 1 >= len(words) or sees_old(words[i + 1], r))
            return plain(w, i * 4, bool(late))

        def control(i):
            """A jump or branch with its delay slot. Returns True if execution can go on below it."""
            w = words[i]
            op, rs, rt, rd, fn = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, w & 63
            slot = instr(i + 1, True)  # its time went with the run's
            ret = at(i + 2)
            if op == 0 and fn == 8:
                out.append(f"    {{ uint32_t t = {reg(rs)}; {slot} return t; }}")
                return
            if op == 0 and fn == 9 and rs == 31 and rd != 31:
                # Machine code inside a script ends like this: back to the script interpreter, which gets in a register
                # where the script goes on. A return, then, for the C function that is waiting for it: taken for a call,
                # the rest of the script ran on top of this.
                out.append(f"    {{ uint32_t t = R[31]; {assign(rd, ret)} {slot} return t; }}")
                return
            if op == 0 and fn == 9:
                done = "return p;" if i + 2 not in heads else f"if (p != {ret}) return p;"
                out.append(f"    {{ uint32_t t = {reg(rs)}, p; {assign(rd, ret)} {slot} p = recomp_call(t); {done} }}")
                if i + 2 not in heads:
                    return
            elif op in (2, 3):
                t = f"0x{0x80000000 | ((w & 0x3FFFFFF) << 2):08X}u"  # level pages all live in the same quarter of the address space
                if op == 2:
                    out.append(f"    {slot} return {t};")
                    return
                out.append(f"    {{ uint32_t p; R[31] = {ret}; {slot} p = recomp_call({t}); if (p != {ret}) return p; }}")
            else:
                S, T = reg(rs), reg(rt)
                cond = {4: f"{S} == {T}", 5: f"{S} != {T}", 6: f"(int32_t){S} <= 0", 7: f"(int32_t){S} > 0",
                        1: f"(int32_t){S} {'>=' if rt & 1 else '<'} 0"}[op]
                link = f" R[31] = {ret};" if op == 1 and rt & 0x10 else ""
                target = jump(i + 1 + simm(w))
                if w >> 16 == 0x1000:
                    out.append(f"    {slot} {target}")
                    return
                out.append(f"    {{ int c = {cond};{link} {slot} if (c) {target} }}")
            out.append("    " + jump(i + 2))  # step over the delay slot, which may be an entry of its own

        if self.small:
            for hand, steps in sorted(self.moved.items()):
                out.extend(for_places_moved(hand, f"{hand}_{name}", steps, "static "))
        self.name = name
        out.append(f"static uint32_t {name}(uint32_t pc, uint32_t base)\n{{")
        if self.small and set(heads) <= set(self.hands):
            # Nothing translated is left: all there is to say is which of ours does each place. Nearly always the same one does
            # many that follow each other, so a few comparisons say it, and there is no table as long as the piece (docs/11,
            # "Batch 28"). Only places that are ways in come here: level_find looks them up, and scripts know theirs.
            first = [h for m, h in enumerate(sorted(heads)) if not m or self.hands[h][0] != self.hands[sorted(heads)[m - 1]][0]]

            def which(lo, hi, depth):
                if hi - lo == 1:
                    return [f"{'    ' * depth}goto H_{self.hands[first[lo]][0]};"]
                mid = (lo + hi) // 2
                return [f"{'    ' * depth}if (n < {first[mid]}) {{", *which(lo, mid, depth + 1), f"{'    ' * depth}}}", *which(mid, hi, depth)]
            out.append("    uint32_t n = (pc - base) >> 2;")
            out.extend(which(0, len(first), 1))
            self.emit_hands(out)
            return
        # The ways in, as distances from one place in the function: the compiler made a tree of comparisons out of a switch,
        # eight of them all over the piece, and that was most of what a short visit cost. The time is charged in one
        # step for each run, and the rare case that needs more is written once for all of them.
        out.append(f"    static const {'NEAR_LABEL' if len(words) < NEAR_LEVEL or len(code) < NEAR_CODE else 'int'} at[] WAYS_IN({name}) = {{" + ",".join(f"&&L_{i}-&&go" if i in heads else "0" for i in range(max(heads) + 1)) + "};")
        out.append("    uint32_t n = (pc - base) >> 2, k;")
        out.append("    if (n >= sizeof at / sizeof *at || !at[n]) return recomp_bad(pc);")
        out.append("go: goto *(&&go + at[n]);")
        out.append("slow: countdown += (int)k; pc = base + n * 4; if (run_slow(k, pc)) return pc; goto go;")
        falls = None  # the instruction the previous run runs into, if any
        small = self.hands if self.small else {}
        for h in sorted(heads):
            if falls is not None and falls != h:
                out.append(f"    return {at(falls)};")
            if h in small:
                out.append(f"L_{h}: n = {h}; goto H_{small[h][0]};")
                falls = None
                continue
            run = [h]
            while not is_control(words[run[-1]]) and run[-1] + 1 in code and run[-1] + 1 not in heads:
                run.append(run[-1] + 1)
            slots = is_control(words[run[-1]])  # a delay slot takes time too
            out.append(f"L_{h}: RUN({h}, {len(run) + slots});")
            for m, i in enumerate(run):
                w = words[i]
                if is_control(w):
                    control(i)
                    falls = None
                    break
                out.append("    " + instr(i, False))
                left = len(run) + slots - m - 1
                if left and (0x20 <= w >> 26 <= 0x2E or w >> 26 in (0x32, 0x3A)):
                    out.append(f"    TOUCHED({left}, {at(i + 1)});")  # it may have reached hardware
                falls = i + 1
        if falls is not None:
            out.append(f"    return {at(falls)};")
        self.emit_hands(out)

    def emit_hands(self, out):
        for name, kind in sorted({(name, bool(kind)) for name, kind in self.hands.values()} if self.small else ()):
            out.append(f"H_{name}: {f'STRETCH_IN_PARTS({name}, {self.starts[name]})' if kind else f'STRETCH_MOVED({name}_{self.name})' if name in self.moved else f'STRETCH({name})'};")
        out.append("}\n")


EXTRA = """
#define W(x) MEMWC(x) /* the pieces' own words, as memory keeps them (only tools/fuzz.py needs them) */
#ifdef R64_SMALL
#define WORDS(w) 0 /* the N64 keeps only the sums: memory */
#else
#define WORDS(w) w
#endif
/* Level-file code is charged one instruction at a time by the interpreter, with a possible
 * stop before any of them. Translated, a run of instructions is charged at once, which gives
 * the same result as long as nothing could have stopped it inside: no clock tick falls in the
 * run (checked here) and no interrupt becomes due (checked after each access to memory, the
 * only way one can). Otherwise the interpreter takes the run, one instruction at a time. */
#define RUN(at, many) do { if (__builtin_expect((countdown -= (many)) <= 0, 0)) { n = at; k = many; goto slow; } } while (0)
/* After a memory access inside a run: if it made an interrupt due, give back the time of the
 * instructions not yet run and leave, so that it is taken exactly here. */
#ifdef R64_SMALL /* the N64 lets it wait until the next run, as it does in the executable's code */
#define TOUCHED(left, next) ((void)0)
#define WAYS_IN(name) __attribute__((section(".rodata." #name)))
#else
#define TOUCHED(left, next) do { \\
    if (hw_irq && interp_touched(left)) return next; \\
} while (0)
#define WAYS_IN(name)
#endif
/* Written by hand (runtime/level_natives.txt), on the N64: ours in place of the original. n is the place, in words. A load
 * may still be on its way when the interpreter comes here: it runs this once itself. */
#define NOT_YET if (countdown <= 0 && interp_load_reg) { interp_force = 1; return base + n * 4; }
#define STRETCH(name) NOT_YET { void name(uint32_t, uint32_t); name(n * 4, base); } return R[31]
#define STRETCH_MOVED(name) NOT_YET { name(n * 4, base); } return R[31]
#define PICK(is, one, other) ((is) ? (one) : (other))
#define STRETCH_IN_PARTS(name, start) NOT_YET { uint32_t name(uint32_t); return name(n == (start) ? 0 : base + n * 4); }
"""


def module(path):
    """The one code file besides the executable. It is built for a fixed address that the file
    does not state, but its own calls give it away: try every address they allow and keep the
    one where most calls land right behind the end of another function (a "jr ra" and its
    delay slot). Functions are then looked for at those call targets, behind every such end,
    and where the table of pointers at the start of the file points."""
    JR_RA = 0x03E00008
    with open(path, "rb") as f:
        data = f.read()
    words = struct.unpack(f"<{len(data) // 4}I", data)
    calls = sorted({0x80000000 | (w & 0x3FFFFFF) << 2 for w in words if w >> 26 == 3})
    ends = {i + 2 for i, w in enumerate(words) if w == JR_RA}

    def inside(address):
        return [(t - address) // 4 for t in calls if 0 <= t - address < len(data)]

    address = max(range(0x80010000, 0x80200000 - len(data), 4), key=lambda a: len(ends.intersection(inside(a))))
    print(f"{os.path.basename(path)}: built for {address:08X} ({len(ends.intersection(inside(address)))} of {len(inside(address))} calls into it start a function)")
    table = []  # the file opens with a table of pointers into itself: the doors the program comes in through
    for w in words:
        if not address <= w < address + len(data) or w & 3:
            break
        table.append((w - address) // 4)
    u = Unit(words, len(table), len(words), sorted(ends | set(inside(address)) | set(table)), address)
    u.doors = {i - u.lo for i in inside(address) + table}
    return u


CARTRIDGE_PARTS = 4  # n64/Makefile knows how many


def for_the_cartridge(units, files, keys, sign, path):
    """The pieces apart from the tables that find them. An entry point is one word there instead of two: 12 bits made
    from the instruction (level_hash in runtime/r64.h), the piece and the place in it. Some others fit those 12 bits;
    the piece's rarest word tells (level_here in runtime/interp.c)."""
    assert len(units) <= 64 and all(len(u.words) <= 16384 for u in units)
    stem = path[:-2]
    head = HEADER.replace("tools/recomp.py from the game's executable", "tools/recomp_levels.py from the game's level files")
    size, todo = [0] * CARTRIDGE_PARTS, [[] for _ in range(CARTRIDGE_PARTS)]
    for n in sorted(range(len(units)), key=lambda n: -len(units[n].words)):  # files of about the same size: they compile side by side
        k = size.index(min(size))
        size[k] += len(units[n].words)
        todo[k].append(n)
    for k, ns in enumerate(todo):
        out = [head, EXTRA]
        for n in ns:
            out.append(f"uint32_t g_{n}(uint32_t pc, uint32_t base);")
            units[n].emit(out, f"g_{n}")
        with open(f"{stem}_{k}.c", "w", newline="\n") as f:
            f.write("\n".join(out).replace("static uint32_t g_", "uint32_t g_") + "\n")
    packed = sorted((w * 0x9E3779B1 & 0xFFFFFFFF) >> 20 << 20 | n << 14 | i for w, n, i in keys)
    out = [head, '#include "level_places.h" /* tools/levelcode.py: where each goes in memory and lies in the cartridge */']
    out.append("const struct level_unit level_units[] = {" + ",".join(f"{{0,{len(u.words)},(LevelFn)(level_room + PLACE_{n}),0x{checksum(u.words):X}ull,{sign[n]},0x{u.words[sign[n]]:X} ASKS({asks(u.words)})}}" for n, u in enumerate(units)) + "};")
    out.append("const struct level_place level_places[] = { LEVEL_PLACES };")
    out.append("const uint32_t level_packed[] = {" + ",".join(map(hex, packed)) + "};")
    out.append(f"const uint32_t level_nkeys = {len(keys)};")
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    with open(stem + ".txt", "w", newline="\n") as f:
        for n, u in enumerate(units):
            f.write(f"{n} {checksum(u.words):016X} {len(u.words)} {' '.join(sorted(files[n]))}\n")


def main():
    cartridge = sys.argv[3:] == ["cartridge"]
    if cartridge:
        del sys.argv[3]
    units = {}
    where = {}  # the level files that have each
    # a third argument, "module", leaves the level files out: only the extra code file; "module=<sum>,..."
    # keeps those pieces of level files too (the N64: all of them do not fit in its memory)
    only = sys.argv[3].partition("=")[2] if sys.argv[3:] else None
    keep = {int(x, 16) for x in only.split(",") if x} if only is not None else None
    for words, files in gool_entries(sys.argv[1]):
        lo, hi = (words[4 + 1] // 4, words[4 + 2] // 4) if words[3] > 1 else (0, 0)  # the second item holds the bytecode
        u = Unit(words, lo, hi, [i + 1 for i in range(lo, hi) if words[i] == MARKER])
        if u.code and (keep is None or checksum(u.words) in keep):
            units.setdefault(u.words, u)  # the same code in several entries is translated once
            where.setdefault(u.words, set()).update(files)
    units = list(units.values())
    files = [where[u.words] for u in units]
    for path in sorted(glob.glob(os.path.join(sys.argv[1], "**", "WARP*.BIN"), recursive=True)):
        units.append(module(path))
        files.append(set())
    assert len(units) < 65536 and all(len(u.words) < 65536 for u in units)

    sums = [checksum(u.words) for u in units]
    hands, moved = by_hand(sums)
    small = cartridge or only is not None  # for the N64
    for n, u in enumerate(units):
        u.small, u.hands = small, hands.get(n, {})
        u.moved = {name: steps for (m, name), steps in moved.items() if m == n}
        u.starts = {name: i for i, (name, kind) in u.hands.items() if kind == 1}
        for i in u.hands:
            assert i in u.seeds or u.hands[i][1] == 2 and i in u.heads, f"runtime/level_natives.txt: nothing begins at {i * 4:05X} of {sums[n]:016X}"
        if small and u.hands:
            print(f"piece {n}: {u.only_the_rest()} of its instructions are written by hand, {len(u.code | u.slots)} are not")

    out = [HEADER.replace("tools/recomp.py from the game's executable", "tools/recomp_levels.py from the game's level files"), EXTRA]
    for n, u in enumerate(units):
        out.append("#ifndef R64_SMALL")
        out.append(f"static const uint32_t w_{n}[] = {{" + ",".join(f"W(0x{w:X})" for w in u.words) + "};")
        out.append("#endif")
        u.emit(out, f"g_{n}")
    keys = sorted((u.words[i], n, i) for n, u in enumerate(units) for i in u.heads)
    # The word that tells a piece at a glance: the rarest it has, not a short one (0 does nothing, and memory is full of it)
    often = collections.Counter(w for u in units for w in u.words)
    sign = [min(range(len(u.words)), key=lambda i, u=u: (u.words[i] < 0x10000 or u.words[i] == ASK or not u.words[i] & 0xFFFF, often[u.words[i]], i)) for u in units]
    if cartridge:
        for_the_cartridge(units, files, keys, sign, sys.argv[2])
        print(f"{len(units)} pieces of machine code from the level files, {len(keys)} entry points, for the cartridge")
        return
    out.append("const struct level_unit level_units[] = {" + ",".join(f"{{WORDS(w_{n}),{len(u.words)},g_{n},0x{checksum(u.words):X}ull,{sign[n]},0x{u.words[sign[n]]:X} ASKS({asks(u.words)})}}" for n, u in enumerate(units)) + "};")
    out.append("const struct level_key level_keys[] = {" + ",".join(f"{{0x{w:X},{n},{i}}}" for w, n, i in keys) + "};")
    out.append(f"const uint32_t level_nkeys = {len(keys)};")
    # For tools/fuzz.py: where each piece must sit to be itself (0 = anywhere).
    out.append("/* homes: " + ",".join(f"{u.home:X}" for u in units) + " */")
    if small or not os.path.exists(sys.argv[2]) or open(sys.argv[2]).read() != "\n".join(out) + "\n":  # it takes minutes to compile
        with open(sys.argv[2], "w", newline="\n") as f:
            f.write("\n".join(out) + "\n")
    if not small:
        rows = [(n, i, name, kind) for n in sorted(hands) for i, (name, kind) in sorted(hands[n].items())]
        out = [HEADER.replace("tools/recomp.py from the game's executable", "tools/recomp_levels.py from runtime/level_natives.txt")]
        out += [f"void {name}(uint32_t, uint32_t);" for name in sorted({r[2] for r in rows if not r[3]})]
        out += [f"uint32_t {name}(uint32_t);" for name in sorted({r[2] for r in rows if r[3]})]
        out.append("#define PICK(is, one, other) ((is) ? (one) : (other))")
        for (n, name), steps in sorted(moved.items()):
            out += for_places_moved(name, f"{name}_{n}", steps, "static ")
        rows = [(n, i, f"{name}_{n}" if (n, name) in moved else name, kind) for n, i, name, kind in rows]
        out.append("const struct level_hand level_hands[] = {" + ",".join(f"{{0x{n << 16 | i * 4:X},{name if not kind else 0},{name if kind else 0},{int(kind == 1)}}}" for n, i, name, kind in rows) + "};")
        out.append(f"const uint32_t level_nhands = {len(rows)};")
        out.append("/* homes: " + ",".join(f"{u.home:X}" for u in units) + " */")  # for tools/fuzz_natives.py
        with open(sys.argv[2][:-2] + "_hands.c", "w", newline="\n") as f:
            f.write("\n".join(out) + "\n")
    for n, u in enumerate(units):
        print(f"piece {n}: sum {checksum(u.words):016X}, {len(u.words)} words")
    print(f"{len(units)} pieces of machine code from the level files translated: "
          f"{sum(len(u.code) + len(u.slots - u.code) for u in units)} instructions, {len(keys)} entry points")


if __name__ == "__main__":
    main()
