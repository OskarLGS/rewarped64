"""Where another disc of the third game (Europe, Japan) has what the USA one has: every function, place in one, and variable.

The three are the same program compiled three times, with a few functions changed. The two are laid one over the other, word by word,
leaving out what depends on where things are (jumps, and the halves of addresses); where the same instruction is on both, the
addresses it holds are the same thing on each disc. tools/handfor.py writes with this our functions by hand for the other disc.

python -I tools/otherdisc.py <USA executable> <the other one> [address...]     says how much is alike, or where those addresses are"""
import bisect, collections, contextlib, difflib, glob, io, os, struct, sys
sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import recomp_levels  # noqa: E402
from analyze import Exe  # noqa: E402

LOADS = set(range(0x20, 0x2F)) | {0x32, 0x3A, 0x09, 0x08, 0x0D}  # they add 16 bits to a register: loads, stores, addiu, ori


def s16(x):
    return (x & 0x7FFF) - (x & 0x8000)


def look(word, start, end, step=4, gp=0):
    """The words of a stretch without what depends on where things are, and the addresses each one holds."""
    shape, holds, high = [], [], {}  # high: register -> the upper half of an address, and where it was put there
    for a in range(start, end, step):
        w = word(a)
        op, rs, rt, rd = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31
        held = None
        if op in (2, 3):
            held = 0x80000000 | (w & 0x3FFFFFF) << 2
            w &= 0xFC000000
        elif op == 0x0F and rs == 0 and 0x8001 <= (w & 0xFFFF) < 0x8020:
            high[rt] = (w & 0xFFFF) << 16
            held = ("lui", high[rt])
            w &= 0xFFFF0000
        elif op in LOADS and (rs in high or rs == 28 and gp):
            base = high[rs] if rs in high else gp
            held = (base + s16(w)) & 0xFFFFFFFF if op != 0x0D else base | w & 0xFFFF
            w &= 0xFFFF0000
            if op in (0x08, 0x09, 0x0D) or 0x20 <= op < 0x27:
                high.pop(rt, None)
        elif op == 0 and w & 63 == 0x21 and (rs in high or rt in high):  # an index added to the upper half
            high[rd] = high.get(rs, high.get(rt))
        elif op == 0 and rd and w & 63 not in (8, 9, 0x18, 0x19, 0x1A, 0x1B):
            high.pop(rd, None)
        elif op in (0x0F, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E) or 0x20 <= op < 0x27:
            high.pop(rt, None)
        if 0x80010000 <= w < 0x80200000:  # data: the address of something
            held, w = w, 0x80010000
        shape.append(w)
        holds.append(held)
    return shape, holds


def find_gp(exe):
    for a in range(exe.base, exe.end - 8, 4):  # lui gp / addiu gp, at the program's start
        if exe.word(a) >> 16 == 0x3C1C and exe.word(a + 4) >> 16 == 0x279C:
            return ((exe.word(a) & 0xFFFF) << 16) + s16(exe.word(a + 4)) & 0xFFFFFFFF
    return 0


class Piece:
    """Words with a home: the extra code file, or a piece of a level file (home 0)."""

    def __init__(self, words, base):
        self.words, self.base, self.end = words, base, base + 4 * len(words)

    def has(self, a):
        return self.base <= a < self.end and a % 4 == 0

    def word(self, a):
        return self.words[(a - self.base) // 4]


def extra_file(exe):
    path, = glob.glob(os.path.join(os.path.dirname(exe), "*", "WARP*.BIN"))
    with contextlib.redirect_stdout(io.StringIO()):
        u = recomp_levels.module(path)
    with open(path, "rb") as f:
        data = f.read()
    return Piece(struct.unpack(f"<{len(data) // 4}I", data), u.home - 4 * u.lo), u


def level_pieces(exe):
    """The machine code in the level files, as tools/recomp_levels.py cuts it: [(words, the files that have it)]."""
    units, where = {}, collections.defaultdict(set)
    for words, files in recomp_levels.gool_entries(os.path.dirname(exe)):
        lo, hi = (words[5] // 4, words[6] // 4) if words[3] > 1 else (0, 0)
        u = recomp_levels.Unit(words, lo, hi, [i + 1 for i in range(lo, hi) if words[i] == recomp_levels.MARKER])
        if u.code:
            units[u.words] = u
            where[u.words] |= files
    return [(w, where[w]) for w in units]


class Alignment:
    """here: the USA program; there: the other. at: a word's address here -> there, for the words that are on both. pairs: for
    each piece of a level file here (its words), the most alike there, and which word is which."""

    def __init__(self, here, there):
        self.here, self.there = Exe(here), Exe(there)
        self.extra, self.extra_units = zip(extra_file(here), extra_file(there))
        self.gps = find_gp(self.here), find_gp(self.there)
        self.votes = collections.defaultdict(collections.Counter)
        self.at = self.lay(self.here, self.there)
        self.at.update(self.lay(*self.extra))
        self.pairs = {}
        ours, theirs = level_pieces(here), level_pieces(there)
        shapes = {w: look(Piece(w, 0).word, 0, 4 * len(w), gp=self.gps[1])[0] for w, _ in theirs}
        bags = {w: collections.Counter(s) for w, s in shapes.items()}
        for w, files in ours:
            s = collections.Counter(look(Piece(w, 0).word, 0, 4 * len(w), gp=self.gps[0])[0])
            best = max(theirs, key=lambda t: (sum((s & bags[t[0]]).values()) / max(len(w), len(t[0])), len(files & t[1])))[0]
            self.pairs[w] = best, self.lay(Piece(w, 0), Piece(best, 0))
        self.known = {p: c.most_common(1)[0][0] for p, c in self.votes.items()}
        self.doubt = {p: c for p, c in self.votes.items() if len(c) > 1}
        for p, q in self.known.items():  # a function's first word may be laid on that of a new one put right before it
            if self.at.get(p, q) != q and self.at.get(p + 4) == q + 4 and self.here.has(p) and self.here.word(p) == self.there.word(q):
                self.at[p] = q
        # lower halves whose upper half was lost sight of (a jump in between): alike if some known variable has those two halves
        self.halves = {(p & 0xFFFF, q & 0xFFFF) for p, q in self.known.items()}
        self.lost_halves(self.at, self.here, self.there)
        self.lost_halves(self.at, *self.extra)
        for w, (best, at) in self.pairs.items():
            self.lost_halves(at, Piece(w, 0), Piece(best, 0))
        self.order = sorted(self.known)

    def lay(self, here, there):
        """One stretch over the other: which word is which. The addresses they hold are noted."""
        a, holds_a = look(here.word, here.base, here.end, gp=self.gps[0])
        b, holds_b = look(there.word, there.base, there.end, gp=self.gps[1])
        at = {}
        for i, j, n in blocks(a, b):
            for k in range(n):
                at[here.base + (i + k) * 4] = there.base + (j + k) * 4
                p, q = holds_a[i + k], holds_b[j + k]
                if isinstance(p, int) and isinstance(q, int) and 0x80010000 <= p < 0x80200000 and abs(p - q) < 0x1000:
                    self.votes[p][q] += 1
        return at

    def lost_halves(self, at, here, there):
        for x in range(here.base + 4, here.end, 4):
            y = at.get(x - 4)
            if x not in at and y is not None and there.has(y + 4):
                p, q = here.word(x), there.word(y + 4)
                if p >> 16 == q >> 16 and p >> 26 in LOADS and (p & 0xFFFF, q & 0xFFFF) in self.halves:
                    at[x] = y + 4

    def calls(self, a):
        w = next((x.word(a) for x in (self.here, self.extra[0]) if x.has(a)), 0)
        return w >> 26 == 3 or w >> 26 == 0 and w & 63 == 9

    def find(self, a):
        """The other disc's address of a, and how it is known: "code" (that very word), "held" (an instruction of both names it),
        "between" (what is known before and after has moved the same), "near" (they have not: a guess); or None."""
        if a - 8 in self.at and self.calls(a - 8):  # where a call comes back, whatever was changed or put right after it
            return self.at[a - 8] + 8, "code"
        if a in self.at and a not in self.known:
            return self.at[a], "code"
        if a in self.known:
            return self.known[a], "held" if a not in self.doubt else "doubt"
        i = bisect.bisect(self.order, a)
        if not 0 < i < len(self.order):
            return None, "outside"
        p, q = self.order[i - 1], self.order[i]
        moved = self.known[p] - p
        return a + moved, "between" if self.known[q] - q == moved else "near"


def blocks(a, b, lo=0, hi=None, lo2=0, hi2=None, least=24):
    """Stretches alike of two lists of words, in order: first the long ones that are there once in each, then what is between them."""
    hi, hi2 = len(a) if hi is None else hi, len(b) if hi2 is None else hi2
    if hi <= lo or hi2 <= lo2:
        return []
    if (hi - lo) * (hi2 - lo2) < 4000 * 4000:
        m = difflib.SequenceMatcher(None, a[lo:hi], b[lo2:hi2], autojunk=False)
        return [(lo + i, lo2 + j, n) for i, j, n in m.get_matching_blocks() if n]
    if least < 3:
        return []
    def once(x, p, q):
        seen = {}
        for i in range(p, q - least + 1):
            k = tuple(x[i:i + least])
            seen[k] = None if k in seen else i
        return {k: i for k, i in seen.items() if i is not None}
    u, v = once(a, lo, hi), once(b, lo2, hi2)
    pairs = sorted((i, v[k]) for k, i in u.items() if k in v)
    # the longest chain that goes forward on both
    tails, back, idx = [], {}, []
    for i, j in pairs:
        p = bisect.bisect_left(tails, j)
        if p == len(tails):
            tails.append(j); idx.append((i, j))
        else:
            tails[p] = j; idx[p] = (i, j)
        back[i, j] = idx[p - 1] if p else None
    chain, x = [], idx[-1] if idx else None
    while x:
        chain.append(x); x = back[x]
    chain.reverse()
    if not chain:
        return blocks(a, b, lo, hi, lo2, hi2, least // 2)
    out, p, q = [], lo, lo2
    for i, j in chain:
        if i < p or j < q:
            if i - p != j - q: continue
            i, j = p, q  # goes on from the one before
            if out and out[-1][0] + out[-1][2] == i:
                n = 0
                while i + n < hi and j + n < hi2 and a[i + n] == b[j + n]: n += 1
                if n: out.append((i, j, n))
                p, q = i + n, j + n
            continue
        out += blocks(a, b, p, i, q, j, least // 2)
        n = 0
        while i + n < hi and j + n < hi2 and a[i + n] == b[j + n]: n += 1
        out.append((i, j, n))
        p, q = i + n, j + n
    return out + blocks(a, b, p, hi, q, hi2, least // 2)


def main():
    al = Alignment(*sys.argv[1:3])
    if len(sys.argv) > 3:
        for x in sys.argv[3:]:
            t, how = al.find(int(x, 16))
            print(x, f"{t:08X}" if t else "-", how)
        return
    print(f"{len(al.at)} of {(al.here.end - al.here.base) // 4} words are on both; {len(al.known)} addresses known, {len(al.doubt)} in doubt")
    for p, c in sorted(al.doubt.items()):
        print(f"{p:08X}", *(f"{q:08X}:{n}" for q, n in c.most_common(4)))


if __name__ == "__main__":
    main()
