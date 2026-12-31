"""Which entries of the pack a console asks for while playing: what tools/pack.py takes with seen= (docs/14).

    python -I tools/seen.py [old=<list made before>] <pack> <log>... [+ <pack of another disc> <log>...] > tools/seen.txt

A log is any of these, made with that pack or with another of the same disc and the same options:
  - what a ROM built with FOUR=1 and EXTRA=-DLOG_PIECES prints: the pieces of 4 KB that a console with 4 MB brings
  - the same from the PC, in seconds: the trace's R64_POOL_TOUCHES (runtime/trace_pool.c)
  - the PC's list of what is read, R64_CDLOG=1: the pages that a console with 8 MB brings, whole
Each line out: the sum (CRC-32) of an entry, not compressed, and how much it was wanted. By sum, because the discs share half of them
or more. What comes together with much else, as when a level is entered, counts for more: that is time standing still, for every player.
old=: added to the new, three times over, for it is what a console asked for and not the PC.
"""
import collections
import os
import struct
import sys
import zlib

sys.path.append(os.path.dirname(os.path.abspath(__file__)))  # last: our dis.py is not Python's
import pack  # noqa: E402


# What a piece counts, and an entry of a page: when at least so many are read within NEAR frames, as when a level is entered, it is time standing still.
# Then the most it can come to in all: each of these runs begins with the same screens, and a player sees them once. And what it counts when
# it comes alone, in play: with 4 MB that is a halt that is seen; with 8 the page was mostly brought ahead of time.
PIECES, PAGES = (10, 30, 20, 12), (5, 8, 10, 1)
NEAR = 10


def count(name, logs, times):
    with open(name, "rb") as f:
        data = f.read()
    _, _, extents, pages, _ = struct.unpack_from("<4s4I", data)
    asked, read = collections.Counter(), collections.Counter()  # page, where in it; page
    codes = pack.codes_in(data)
    runs = [w for w in (struct.unpack_from("<4I", data, 20 + 16 * i) for i in range(extents)) if w[2] == 1]
    for log in logs:
        came, burst = set(), set()  # of the PC's logs: frame, piece; frame, page
        with open(log, encoding="utf-8", errors="replace") as f:
            for line in f:
                w = line.split()
                if len(w) == 5 and w[0] == "piece" and w[2] != "-":
                    asked[int(w[2]), int(w[3])] += 1
                if len(w) == 4 and w[0] == "touch":
                    at, byte = int(w[2]), int(w[3])
                    came.update((int(w[1]), (p + (at - a) // 32, ((at - a) % 32 * 2048 + byte) // 4096 * 4096)) for a, n, _, p in runs if a <= at < a + n)
                if len(w) == 4 and w[0] == "cdlog":
                    burst.update({(int(w[1]), p + (lba - a) // 32) for lba in range(int(w[2]), int(w[2]) + int(w[3]), 32) for a, n, _, p in runs if a <= lba < a + n})
        for these, to, (start, many, most, alone) in ((came, asked, PIECES), (burst, read, PAGES)):
            frames = collections.Counter(f for f, _ in these)
            for frame, what in these:
                to[what] = min(most, to[what] + (start if sum(frames[f] for f in range(frame - NEAR, frame + NEAR + 1)) >= many else alone))
    sums = {}
    for (page, start), n in [*asked.items(), *(((p, None), n) for p, n in read.items())]:
        at, = struct.unpack_from("<I", data, 20 + 16 * extents + 4 * page)
        o, k = struct.unpack_from("<HH", data, at)
        for i in struct.unpack_from(f"<{k}I", data, at + 4 + o):
            here, word, end = struct.unpack_from("<3I", data, 20 + 16 * extents + 4 * pages + 8 * i)
            size = word & 0xFFFFFF
            if (start is None or o < start + 4096 and o + size > start) and word >> 24 != pack.BLOCKS:
                if i not in sums:
                    sums[i] = zlib.crc32(pack.unpack(data[here:end], word, codes))
                times[sums[i]] += n
            o += size


def main():
    times, rest, old = collections.Counter(), sys.argv[1:], {}
    if rest and rest[0].startswith("old="):
        with open(rest.pop(0)[4:], encoding="utf-8") as f:
            old = {int(s, 16): int(n) for s, n in (line.split() for line in f if line[0] != "#")}
    while rest:
        n = rest.index("+") if "+" in rest else len(rest)
        this = collections.Counter()
        count(rest[0], rest[1:n], this)
        times |= this  # the larger: a player has one disc, and what the three share must not push out what is of one alone
        rest = rest[n + 1:]
    print("# the sum of an entry, and how many times it was wanted (tools/seen.py)")
    for s, n in old.items():
        times[s] += 3 * n
    for s, n in sorted(times.items()):
        print(f"{s:08X} {n}")


if __name__ == "__main__":
    main()
