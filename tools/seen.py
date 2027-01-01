"""Which entries of the pack a console asks for while playing, and how much it hurts: what tools/pack.py takes with seen= (docs/14).

    python3 -I tools/seen.py <pack> <log>... [+ <pack of another disc> <log>...] > tools/seen.txt

A log is what the PC's trace writes with R64_POOL_OPENS=<file> (runtime/trace_pool.c), as it is or through gzip: what the game touches in each
frame, whatever the pack. The console's pool is then played over it (tools/poolsim.py) to see which pieces would come, when, and how long the
picture takes. The pack is any one of that disc made with cut; all the logs of a disc weigh the same, so give as many of each level.
Each line out: the sum (CRC-32) of an entry, not compressed, and how much it was wanted, in hundredths of a time for the 41 level files.
By sum, because the discs share half of them or more: of what several have, the average of theirs, so that one disc's runs help the others.
"""
import collections
import os
import struct
import sys
import zlib

sys.path.append(os.path.dirname(os.path.abspath(__file__)))  # last: our dis.py is not Python's
import pack  # noqa: E402
import poolsim  # noqa: E402

# What a time counts: in play, in a picture with so many ms of pieces that it will be late; in any other picture of play, where there is time
# to spare; and when a level comes in, which is time standing still, but under a black screen. That is: so many pieces within NEAR frames.
LATE, SPARE, LOAD = 1, .3, .6
LATE_MS, MANY, NEAR = 8, 60, 10
MOST = 60  # each of these runs begins with the same screens, and a player sees them once
LEVELS = 41


def count(name, logs):
    this = poolsim.Pack(name)
    codes, sums, times = pack.codes_in(this.data), {}, collections.Counter()
    for log in logs:
        pool, frames, when = poolsim.Pool(this, "now"), poolsim.read(log), collections.Counter()
        make, asked, now = pool.make, [], 0

        def noted(which, why):
            asked.append((now, which))
            return make(which, why)
        pool.make, took = noted, []
        for now in range(max(frames) + 1):
            took.append(pool.frame(now, frames.get(now, ())))
        when.update(f for f, _ in asked)
        last = {}
        for f, which in asked:
            load = f < 1500 or sum(when[g] for g in range(f - NEAR, f + NEAR + 1)) >= MANY
            for i in this.inside(*which):
                if last.get(i, -9) < f - 1:  # its two halves, one after the other: once
                    times[i] += LOAD if load else LATE if took[f] >= LATE_MS else SPARE
                last[i] = f
    for i in range(struct.unpack_from("<I", this.data, 16)[0]):  # all of them: that a disc has an entry and never wanted it counts too
        here, word, end = struct.unpack_from("<3I", this.data, 20 + 16 * this.n + 4 * this.pages + 8 * i)
        if word >> 24 != pack.BLOCKS and word & 0xFFFFFF <= pack.CUT:
            sums[zlib.crc32(pack.unpack(this.data[here:end], word, codes))] = min(MOST, times[i] * LEVELS / len(logs))
    return sums


def main():
    discs, rest = [], sys.argv[1:]
    while rest:
        n = rest.index("+") if "+" in rest else len(rest)
        discs.append(count(rest[0], rest[1:n]))
        rest = rest[n + 1:]
    print("# the sum of an entry, and how much it was wanted (tools/seen.py)")
    for s in sorted(set().union(*discs)):
        here = [d[s] for d in discs if s in d]
        if any(here):
            print(f"{s:08X} {max(1, round(100 * sum(here) / len(here)))}")


if __name__ == "__main__":
    main()
