"""Our functions by hand, written for the USA disc, for another one of the third game (docs/11, "The other two discs").

python -I tools/handfor.py <USA executable> <the other one> <output folder>

Writes in the folder a copy of runtime/n_*.c, l_*.c and the headers that name places of the game, with the other disc's addresses
(tools/otherdisc.py says which), and its natives.txt and level_natives.txt. Nothing there is written by hand, nor kept in the repo.

A function goes in the list if it is the same one there but for addresses; or if runtime/natives_discs.txt says that ours has what the
other disc does otherwise (#if in its C: R64_EUR, R64_JPN; runtime/disc.h). What is in neither keeps its translation, and is told.
An address in the C that is already the other disc's is written THERE(80012345)."""
import collections, contextlib, glob, hashlib, io, os, re, struct, subprocess, sys, tempfile
sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import recomp  # noqa: E402
import recomp_levels  # noqa: E402
from otherdisc import Alignment, look, blocks  # noqa: E402

PLACE = re.compile(r"80[01][0-9A-F]{5}$").match
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
RUNTIME = os.path.join(ROOT, "runtime")
TOKEN = re.compile(r"/\*.*?\*/|//[^\n]*|\"(?:\\.|[^\"\\])*\"|THERE\(\s*(\w+)\s*\)|\b(0x|f_)?(80[01][0-9A-F]{5})(u?)\b", re.S)


def write(path, text):
    if not os.path.exists(path) or open(path, encoding="utf-8").read() != text:  # what does not change is not compiled again
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)


def lines_of(name):
    with open(os.path.join(RUNTIME, name), encoding="utf-8") as f:
        return [p for p in (line.split("#")[0].split() for line in f) if p]


class Program:
    def __init__(self, al, region):
        self.al = al
        with contextlib.redirect_stdout(io.StringIO()):
            self.owner, starts, *_ = recomp.discover(al.here)
        self.own = collections.defaultdict(list)
        for a, f in self.owner.items():
            self.own[f].append(a)
        mine = [p for p in lines_of("natives_discs.txt") if p[0] == region]
        self.new = [[p[1], p[2]] + p[4:] for p in mine if p[3:4] == ["new"]]  # functions the USA program does not have
        self.done = {int(p[1], 16): (p[2], p[3:4], p[4:]) for p in mine if p[3:4] not in (["new"], ["used"], ["level"])}
        self.used = {x for p in mine if p[3:4] == ["used"] for x in p[4:]}  # what only the USA one never gets to: not "spare" here

    def changed(self, p):
        """Where a line's functions are not the same on both, or None."""
        group = [int(x, 16) for x in p if PLACE(x)]
        addrs = sorted({a for g in group for a in self.own.get(self.owner.get(g, g), [])})
        if not addrs:
            return group[0]
        for a in addrs:
            if a not in self.al.at or a + 4 in self.al.at and a + 4 in addrs and self.al.at[a + 4] != self.al.at[a] + 4:
                return a
        return None


GROUPS = ["spare"], ["doors"], ["data"]  # the lines of several functions


def asked(exe, hand):
    """What tools/recomp.py says of the list, for that executable."""
    with tempfile.TemporaryDirectory() as d:
        env = {k: v for k, v in os.environ.items() if k != "HAND"}
        if hand is not None:
            with open(os.path.join(d, "natives.txt"), "w") as f:
                f.write(hand)
            env["HAND"] = d
        said = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "recomp.py"), exe, os.path.join(d, "x.c")], env=env, capture_output=True, text=True)
        return said.stdout + said.stderr


def lists(al, region, out, here, other):
    """natives.txt for the other disc. Its sums are worked out by who will ask for them: recomp.py, told a wrong one, says the right one."""
    prog = Program(al, region)
    lines, left = [], []
    others, turns = set(), []  # turns: an address may have lines of two games, which are asked one after the other
    for p in lines_of("natives.txt"):
        n = 0 if p[3:4] in GROUPS else sum(p[0] == q[0] and q[3:4] not in GROUPS for t in turns for q in t)
        if n == len(turns):
            turns.append([])
        turns[n].append(p)
    for turn in turns:
        said = asked(here, "".join(" ".join(p) + "\n" for p in turn))
        alone, of_group = set(re.findall(r": ([0-9A-F]{8}) is .*sum is", said)), set(re.findall(r": ([0-9A-F]{8}) and .*sum is", said))
        others |= {(p[0], p[1]) for p in turn if p[0] in (of_group if p[3:4] in GROUPS else alone)}
    others |= {(p[0], p[1]) for p in lines_of("natives.txt") if int(p[0], 16) not in prog.owner and p[3:4] not in (["data"], ["doors"])}
    for p in lines_of("natives.txt"):
        if p[3:4] == ["spare"]:
            p = [x for x in p if x not in prog.used]
        pc = int(p[0], 16)
        if not al.here.has(pc):
            continue
        with_hold = [x for x in p if PLACE(x)]
        if (p[0], p[1]) in others:
            continue  # the first two games' lines
        bad = None if pc in prog.done else prog.changed(p)
        if bad is not None:
            left.append((p[2], pc, bad))
            continue
        moved = {x: al.find(int(x, 16)) for x in with_hold}
        lines.append([f"{moved[p[0]][0]:08X}", "0" * 32, p[2]] + [f"{moved[x][0]:08X}" if x in moved else x for x in p[3:]])
        if pc in prog.done:
            lines[-1][1], what, places = prog.done[pc]
            if what == ["places"]:  # where its calls come back, when there are not as many or they are in another order
                lines[-1] = lines[-1][:4] + places
            elif what == ["also"]:  # one place more where a call comes back
                k = places.index("drops") if "drops" in places else len(places)
                n = lines[-1].index("drops") if "drops" in lines[-1] else len(lines[-1])
                lines[-1][n:n] = places[:k]
                lines[-1] += places[k + ("drops" in lines[-1]):]
            elif what == ["drops"]:
                lines[-1] += ([] if "drops" in lines[-1] else ["drops"]) + places
    lines += prog.new
    path = os.path.join(out, "natives.txt")

    def text():
        return "# Written by tools/handfor.py\n" + "".join(" ".join(p) + "\n" for p in lines)
    said = asked(other, text())
    sums = dict(re.findall(r": ([0-9A-F]{8}) is .*sum is ([0-9a-f]{32})\)", said))
    groups = dict(re.findall(r": ([0-9A-F]{8}) and .*sum is ([0-9a-f]{32})\)", said))
    for p in lines:
        if p[0] in groups and p[3:4] in GROUPS:  # of several; their first may have a line of its own too
            p[1] = groups[p[0]]
        elif p[1] == "0" * 32:
            p[1] = sums.get(p[0], p[1])
            if p[0] not in sums:
                p[0] = "#" + p[0]  # another game's line, most likely
                print(f"{p[2]}: nothing begins at {p[0]} there")
        elif p[0] in sums:
            print(f"{p[2]}: runtime/natives_discs.txt has another sum: {sums[p[0]]}")
    write(path, text())
    return left


def stretch_sum(words, places, home):
    """Of the code that is reached from those places, as a disc has it: what natives_discs.txt remembers of what was read."""
    u = recomp_levels.Unit(words, 0, len(words), places, home or None)
    return hashlib.md5(b"".join(struct.pack("<I", u.words[i]) for i in sorted(u.code | u.slots))).hexdigest()


def with_said(at, said):
    """Which word is which, with what natives_discs.txt says of it (the same instructions may be there twice, and be laid on the wrong
    ones), and with the words alone between two that are known."""
    at = dict(at)
    for a, b in said:
        at = {x: y for x, y in at.items() if (x < a) == (y < b) and x != a and y != b}
        at[a] = b
    for a in [x + 4 for x in at if x + 4 not in at and x + 8 in at and at[x + 8] == at[x] + 8]:
        at[a] = at[a - 4] + 4
    return at


def steps_of(at, last):
    """From which word of a piece on, how far it has moved there. What is on one disc only goes with what is before it."""
    steps = [(0, 0)]
    for a in sorted(at):
        if a <= last and at[a] - a != steps[-1][1]:
            steps.append((a, at[a] - a))
    return steps


def level_list(al, region, out, exe):
    """level_natives.txt for the other disc: the stretches that are the same there, at the same places of their piece."""
    lines, left, taken = [], [], set()
    seen_to = {(p[1], p[4]): (p[2], [tuple(int(v, 16) for v in x.split("=")) for x in p[5:]]) for p in lines_of("natives_discs.txt") if p[0] == region and p[3:4] == ["level"]}
    by_sum = {recomp_levels.checksum(w): w for w in al.pairs}
    units = {}
    for words, _ in recomp_levels.gool_entries(os.path.dirname(exe)):
        lo, hi = (words[5] // 4, words[6] // 4) if words[3] > 1 else (0, 0)
        u = recomp_levels.Unit(words, lo, hi, [i + 1 for i in range(lo, hi) if words[i] == recomp_levels.MARKER])
        if u.code:
            units[u.words] = u
    extra = al.extra_units[0]
    for p in lines_of("level_natives.txt"):
        sum_, places = int(p[0], 16), [int(x, 16) for x in p[2:] if x != "parts"]
        if sum_ in by_sum:
            u = units[by_sum[sum_]]
            best, at = al.pairs[u.words]
        elif sum_ == recomp_levels.checksum(extra.words):
            u, best = extra, al.extra_units[1].words
            at = {a - extra.home: b - al.extra_units[1].home for a, b in al.at.items() if extra.home <= a < extra.home + 4 * len(extra.words)}
        else:
            print(f"{p[1]}: no piece here has the sum {p[0]}")
            continue
        reached, todo = set(), [x // 4 for x in places]
        while todo:
            i = todo.pop()
            if i in reached or i not in u.code:
                continue
            reached |= {i, i + 1} if recomp_levels.is_control(u.words[i]) else {i}
            todo += [j for j in u.after(i) if j not in u.seeds or j * 4 in places]
        bad = next((i * 4 for i in sorted(reached) if i * 4 not in at or i + 1 in reached and i * 4 + 4 in at and at[i * 4 + 4] != at[i * 4] + 4), None)
        if bad is not None and (p[0], p[1]) in seen_to:
            at = with_said(at, seen_to[p[0], p[1]][1])
        if u is extra:  # where a call comes back may be inside what changed: the call is still found by what it calls
            for x in places:
                t, how = al.find(extra.home + x)
                if x not in at and how == "code":
                    at[x] = t - al.extra_units[1].home
        moved = {x: at.get(x) for x in places}
        shift = {moved[x] - x for x in places if moved[x] is not None}
        if bad is not None and (p[0], p[1]) in seen_to:  # read on that disc, and settled in our C
            lost = [x for x in places if x not in at]
            sum_there = stretch_sum(best, [moved[x] // 4 for x in places if x in at], al.extra_units[1].home if u is extra else 0)
            if lost and u is not extra:
                print(f"{p[0]} {p[1]}: no place there for " + " ".join(f"{x:05X}" for x in lost))
            elif sum_there != seen_to[p[0], p[1]][0]:
                print(f"{p[0]} {p[1]}: runtime/natives_discs.txt has another sum: {sum_there}")
            else:
                bad = None
        if u is extra and bad is None:  # its C has whole addresses
            lines.append([f"{recomp_levels.checksum(best):016X}", p[1]] + [x if x == "parts" else f"{moved[int(x, 16)]:05X}" for x in p[2:] if x == "parts" or moved[int(x, 16)] is not None])
            continue
        if bad is not None:
            left.append((p[1], p[0], bad, sorted(shift)))
            continue
        key = recomp_levels.checksum(best), moved[places[0]]
        if key not in taken:
            taken.add(key)
            lines.append([f"{key[0]:016X}", p[1]] + [x if x == "parts" else f"{moved[int(x, 16)]:05X}" for x in p[2:]])
            steps = steps_of(at, 4 * len(u.words))
            if len(steps) > 1:  # even if none of its places has: where it sends the script to may have
                lines[-1] += ["moved"] + [f"{a:X}:{s:X}" for a, s in steps]
    use = []  # n64/level_use.txt, with the sums of there. The extra code file too: it runs in every level, and without its line it lost its place
    there = {s: recomp_levels.checksum(al.pairs[w][0]) for s, w in by_sum.items()} | {recomp_levels.checksum(extra.words): recomp_levels.checksum(al.extra_units[1].words)}
    for p in open(os.path.join(ROOT, "n64", "level_use.txt"), encoding="utf-8"):
        said = [(int(x[:16], 16), x[16:]) for x in p.split()[1:]] if p[0] != "#" else []
        if said:
            use.append(" ".join([p.split()[0]] + [f"{there[s]:016X}{n}" for s, n in said if s in there]))
    write(os.path.join(out, "level_use.txt"), "\n".join(use) + "\n")
    write(os.path.join(out, "level_natives.txt"), "# Written by tools/handfor.py\n" + "".join(" ".join(p) + "\n" for p in lines))
    print(f"{len(lines)} stretches of the level files' code are the same there, {len(left)} are not")
    for n, sum_, bad, shift in left:
        print(f"{sum_} {n}:", f"changed from {bad:05X}" if bad is not None else "", "moved by " + " ".join(f"{x:X}" for x in shift) if shift != [0] else "")
    return left


def translate(al, text, name, guesses, gone):
    def one(m):
        if m[1]:
            return m[1]
        if not m[3]:
            return m[0]
        a = int(m[3], 16)
        if a < 0x80010000 or a & 0xFFFF == 0 or a >= 0x80080000:
            return m[0]
        t, how = al.find(a)
        if how in ("near", "outside"):
            guesses[a].add((name, t))
        return f"{m[2] or ''}{t or a:08X}{m[4]}"
    text = re.sub(r"CALL_OURS\((\w+),", lambda m: "CALL(" if m[1] in gone else m[0], text)
    return TOKEN.sub(one, text)


BY_GP = re.compile(r"((?:\[GP\]|\bgp) \+ |ENABLE_EVENT\()(0x[0-9A-Fa-f]+|\d+|[A-Z][A-Z_0-9]*)(u?)")


def small_variables(al, text, name, guesses):
    """The variables that the C names by their distance to gp: written there, or by the name of an enum of the same file."""
    def moved(n):
        t, how = al.find(al.gps[0] + n)
        if how in ("near", "outside"):
            guesses[al.gps[0] + n].add((name, t))
        return (t or al.gps[0] + n) - al.gps[1]
    comments = []
    text = re.sub(r"/\*.*?\*/", lambda m: comments.append(m[0]) or f"/*{len(comments) - 1}*/", text, flags=re.S)
    for word in {m[2] for m in BY_GP.finditer(text) if m[2][0].isalpha()} - {"GP"}:
        found = re.findall(rf"\b{word} = (0x[0-9A-Fa-f]+|\d+)", text)
        assert len(found) == 1, f"{name}: what is {word}?"
        text = re.sub(rf"\b{word} = (0x[0-9A-Fa-f]+|\d+)", lambda m: f"{word} = 0x{moved(int(m[1], 0)):X}", text)
    text = BY_GP.sub(lambda m: m[0] if m[2][0].isalpha() else f"{m[1]}0x{moved(int(m[2], 0)):X}{m[3]}", text)
    return re.sub(r"/\*(\d+)\*/", lambda m: comments[int(m[1])], text)


def script_sums(al, text):
    """n_script.c knows the interpreter it stands for by two sums of its code: the other disc's."""
    def sums(exe, code, end, table):
        h = t = 0
        for a in range(code, end, 4):
            h = (h * 31 + exe.word(a)) & 0xFFFFFFFF
        for a in range(table, table + 82 * 4, 4):
            t = (t * 31 + exe.word(a)) & 0xFFFFFFFF
        return f"0x{h:X}u", f"0x{t:X}u"
    at = 0x80038B40, 0x80039E3C, 0x8005D120
    for was, now in zip(sums(al.here, *at), sums(al.there, *(al.find(a)[0] for a in at))):
        assert text.count(was) == 1, f"n_script.c: no {was}"
        text = text.replace(was, now)
    return text


def main():
    here, other, out = sys.argv[1:4]
    region = "eur" if "SCES" in other else "jpn"
    os.makedirs(out, exist_ok=True)
    al = Alignment(here, other)
    left = lists(al, region, out, here, other)
    level_list(al, region, out, here)
    guesses = collections.defaultdict(set)
    for path in sorted(glob.glob(os.path.join(RUNTIME, "[nl]_*.c")) + glob.glob(os.path.join(RUNTIME, "*.h"))):
        name = os.path.basename(path)
        with open(path, encoding="utf-8") as f:
            text = f.read()
        new = translate(al, small_variables(al, text, name, guesses), name, guesses, {n for n, _, _ in left})
        if name == "n_script.c":
            new = script_sums(al, new)
        if name.endswith(".c") or new != text:
            write(os.path.join(out, name), new)
    for a, where in sorted(guesses.items()):
        print(f"{a:08X}: not sure it is", *sorted(f"{t or 0:08X} ({n})" for n, t in where))
    for n, pc, bad in left:
        print(f"{pc:08X} {n}: not the same there, from {bad:08X}")
    print(f"{len(left)} functions keep their translation")


if __name__ == "__main__":
    main()
