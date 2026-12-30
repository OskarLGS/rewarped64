"""Which entries of the pack a console with 4 MB asks for while playing: what tools/pack.py takes with seen= (docs/14).

    python -I tools/seen.py <pack> <log>... [+ <pack of another disc> <log>...] > tools/seen.txt

The logs are what a ROM built with FOUR=1 and EXTRA=-DLOG_PIECES prints, made with that pack or with another of the same disc and
the same options. Each line out: the sum (CRC-32) of an entry, not compressed, and how many times it was wanted. By sum, because the discs
share half of them or more. A level begins with pages that every run brings; counting them in each is right: every player waits for them each time.
"""
import collections
import os
import struct
import sys
import zlib

sys.path.append(os.path.dirname(os.path.abspath(__file__)))  # last: our dis.py is not Python's
import pack  # noqa: E402


def count(name, logs, times):
    with open(name, "rb") as f:
        data = f.read()
    _, _, extents, pages, _ = struct.unpack_from("<4s4I", data)
    asked = collections.Counter()  # page, where in it
    for log in logs:
        with open(log, encoding="utf-8", errors="replace") as f:
            for line in f:
                w = line.split()
                if len(w) == 5 and w[0] == "piece" and w[2] != "-":
                    asked[int(w[2]), int(w[3])] += 1
    sums = {}
    for (page, start), n in asked.items():
        at, = struct.unpack_from("<I", data, 20 + 16 * extents + 4 * page)
        o, k = struct.unpack_from("<HH", data, at)
        for i in struct.unpack_from(f"<{k}I", data, at + 4 + o):
            here, word, end = struct.unpack_from("<3I", data, 20 + 16 * extents + 4 * pages + 8 * i)
            size = word & 0xFFFFFF
            if o < start + 4096 and o + size > start and word >> 24 != pack.BLOCKS:
                if i not in sums:
                    sums[i] = zlib.crc32(pack.unpack(data[here:end], word))
                times[sums[i]] += n
            o += size


def main():
    times, rest = collections.Counter(), sys.argv[1:]
    while rest:
        n = rest.index("+") if "+" in rest else len(rest)
        count(rest[0], rest[1:n], times)
        rest = rest[n + 1:]
    print("# the sum of an entry, and how many times it was wanted (tools/seen.py)")
    for s, n in sorted(times.items()):
        print(f"{s:08X} {n}")


if __name__ == "__main__":
    main()
