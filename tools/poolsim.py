"""What the pool of pieces of a 4 MB console (n64/pool.c) would cost with other ways of choosing which piece goes, without building anything (docs/14, "Which piece goes").

    python3 -I tools/poolsim.py <pack made with cut> <way>[,<way>...] <log>...

A log is what the trace writes with R64_POOL=700 R64_POOL_OPENS=<file> (runtime/trace_pool.c): every piece touched in every frame, whatever the pool did.
A way is letters and figures joined by +, or "now" for what the console does (c3+q8+m4):
    n<pieces>   how many places there are for the level pages (125: what is left in a console with 220, and what comes then is what comes there)
    c<ms>       age is divided by what the piece costs to make plus this; without it, age alone
    q<frames>   how often the pieces are closed, to see which are in use; m<pieces>: or as soon as so many have come
    b<blocks>   unpacked blocks of 8 KB kept
    a<1 or 2>   in the frames with time left, the pieces beside the last one that came, brought ahead
One line for each: milliseconds of pieces for each 60 frames from frame 3,000 on, mean, and the worst with their frame; then the counts. The costs are estimates; compare ways, not consoles."""
import bisect
import collections
import gzip
import os
import struct
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))  # last: our dis.py is not Python's
import pack as packer  # noqa: E402

STORED, HEAD = lambda b: packer.cost("bare", b, b), packer.BLOCKS
KINDS = {packer.APLIB: "aplib", packer.LISTS: "lists"}


class Pack:
    def __init__(self, name):
        with open(name, "rb") as f:
            self.data = f.read()
        _, _, self.n, self.pages, _ = struct.unpack_from("<4s4I", self.data)
        self.runs = sorted(w for w in (struct.unpack_from("<4I", self.data, 20 + 16 * i) for i in range(self.n)) if w[2] == 1)
        self.starts, self.known, self.pieces = [r[0] for r in self.runs], {}, {}

    def page(self, p):
        """Its entries: where in it, how long, packed, how, number."""
        if p not in self.known:
            d, base = self.data, 20 + 16 * self.n
            at, = struct.unpack_from("<I", d, base + 4 * p)
            o, k = struct.unpack_from("<HH", d, at)
            self.known[p] = []
            for i in struct.unpack_from(f"<{k}I", d, at + 4 + o):
                here, word, end = struct.unpack_from("<3I", d, base + 4 * self.pages + 8 * i)
                self.known[p].append((o, word & 0xFFFFFF, end - here, word >> 24, i))
                o += word & 0xFFFFFF
        return self.known[p]

    def page_of(self, word):
        """The page with that word of the disc, its first word and its last."""
        lba = word // 512
        j = bisect.bisect(self.starts, lba) - 1
        if j < 0 or lba >= self.runs[j][0] + self.runs[j][1]:
            return None
        k = (lba - self.runs[j][0]) // 32
        first = (self.runs[j][0] + k * 32) * 512
        return self.runs[j][3] + k, first, first + 32 * 512 - 1

    def inside(self, first, last):
        """The entries in the piece with those two words (plus one; 0: nothing of the disc's): number, and how many bytes of it, how long, packed, how."""
        parts, here = [], {}
        if first and last - first == 1023:
            parts = [(first - 1, last - 1)]
        else:  # it is shared by two pages
            for w, down in ((first, 0), (last, 1)):
                page = w and self.page_of(w - 1)
                if page:
                    parts.append((max(w - 1 - 1023, page[1]), w - 1) if down else (w - 1, min(w - 1 + 1023, page[2])))
        for a, b in parts:
            page = self.page_of(a)
            if page:
                a, b = (a - page[1]) * 4, (b - page[1]) * 4 + 4
                here.update({i: (min(b, o + size) - max(a, o), size, long, how) for o, size, long, how, i in self.page(page[0]) if o < b and o + size > a and how != HEAD})
        return here

    def needs(self, first, last):
        """Of the piece with those two words (plus one; 0: nothing of the disc's): what is read as it is, in ms, and the packed entries (number, ms, long?)."""
        if (first, last) not in self.pieces:
            plain, packed = .1, []
            for i, (many, size, long, how) in self.inside(first, last).items():
                if long == size:
                    plain += STORED(many)
                else:
                    packed.append((i, packer.cost(KINDS.get(how, "lzma"), size, long), size > 2048))
            self.pieces[first, last] = plain, packed
        return self.pieces[first, last]


class Pool:
    def __init__(self, pack, way):
        self.pack, o = pack, {w[0]: float(w[1:]) for w in ("c3+q8+m4" if way == "now" else way).split("+") if w[1:]}
        self.places, self.dear, self.often, self.some = int(o.get("n", 125)), o.get("c"), int(o.get("q", 1)), o.get("m", 1e9)
        self.blocks, self.ahead = int(o.get("b", 3)), int(o.get("a", 0))
        self.here, self.kept, self.count = {}, collections.OrderedDict(), collections.Counter()  # piece: [used, which, written, ms, opened, ahead]
        self.closed = self.since = 0
        self.last = self.queue = None

    def make(self, which, why):
        plain, packed = self.pack.needs(*which)
        ms = plain
        for i, cost, long in packed:
            if i in self.kept:
                self.kept.move_to_end(i)
                continue
            ms += cost
            if long:
                self.kept[i] = 1
                if len(self.kept) > self.blocks:
                    self.kept.popitem(last=False)
        self.count[why] += 1
        self.count["ms " + why] += ms
        return ms

    def goes(self, frame):
        def score(p):
            used, _, _, ms, *_ = self.here[p]
            return 0 if used >= self.closed else (frame - used + 1) / ((self.dear or 0) + ms if self.dear else 1)
        return max(self.here, key=score)

    def come(self, p, which, frame, why):
        ms = 0
        while len(self.here) >= self.places:
            gone = self.here.pop(self.goes(frame))
            self.count["ahead, for nothing"] += gone[5]
            if gone[2]:
                ms += self.make(gone[1], "put apart")
        ms += self.make(which, why)
        plain, packed = self.pack.needs(*which)
        self.here[p] = [frame, which, 0, plain + sum(c for _, c, _ in packed), -1, why == "ahead"]
        return ms

    def frame(self, frame, touched):
        ms = 0
        if frame - self.closed >= self.often or self.since >= self.some:
            self.closed, self.since = frame, 0
        for p, which, write in touched:
            if p in self.here and self.here[p][1] != which:
                del self.here[p]  # another page has landed there
            if p not in self.here:
                self.since += 1
                self.last = p, which
                ms += self.come(p, which, frame, "brought")
            q = self.here[p]
            if q[4] != self.closed:
                q[4], q[0] = self.closed, frame
                self.count["opened"] += 1
            q[2] |= write
            q[5] = 0
        if ms < 4 and len(self.here) >= self.places - 8:  # guest_idle
            rested = [p for p, q in self.here.items() if q[2] and frame - q[0] > 16]
            if rested:
                q = self.here[min(rested, key=lambda p: self.here[p][0])]
                self.make(q[1], "compared in time")
                q[2] = 0
        if self.ahead and ms < 4:
            if self.last:
                p, (a, b) = self.last
                self.last, self.queue = None, [(p + k, (a + 1024 * k, b + 1024 * k)) for k in ((1, -1, 2) if self.ahead > 1 else (1, -1))] if b - a == 1023 else []
            while self.queue:
                p, which = self.queue.pop(0)
                if p not in self.here and which[0] > 0 and self.pack.page_of(which[0]) and self.pack.page_of(which[0]) == self.pack.page_of(which[1]):
                    self.come(p, which, frame, "ahead")
                    break
        return ms


def read(log):
    """Frame: what is touched in it (piece, its words, whether to write)."""
    frames = collections.defaultdict(list)
    with (gzip.open if log.endswith(".gz") else open)(log, "rt", encoding="ascii") as f:
        for line in f:
            w = list(map(int, line.split()))
            if len(w) == 5:
                frames[w[0]].append((w[1], (w[2], w[3]), w[4]))
    return frames


def main():
    pack = Pack(sys.argv[1])
    for log in sys.argv[3:]:
        frames = read(log)
        for way in sys.argv[2].split(","):
            pool, end = Pool(pack, way), max(frames)
            took = [pool.frame(f, frames.get(f, ())) for f in range(end + 1)]
            seconds = sorted(((sum(took[f:f + 60]), f) for f in range(3000, end - 59, 60)), reverse=True)
            print(f"{log} {way}: {sum(s for s, _ in seconds) / max(1, len(seconds)):.1f} ms, worst", ", ".join(f"{s:.0f} at {f}" for s, f in seconds[:5]),
                  "; " + ", ".join(f"{k} {v:.0f}" for k, v in sorted(pool.count.items())), flush=True)


if __name__ == "__main__":
    main()
