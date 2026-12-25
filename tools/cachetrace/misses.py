"""Where the console's time goes and what it waits for, from a report of cachetrace.

    python -I tools/cachetrace/misses.py <report> <symbols> [functions]

<symbols>: mips64-elf-nm -n build/n64/rewarped64.elf, of the ROM the report is of. Milliseconds of all the time counted:
the total of each function; its instructions, one cycle each; waiting for the instruction cache (48 cycles a line) and
for the data cache (40 to bring a line, 40 to write one back). What is missing to the total is in instructions that take
longer, and in accesses that go round the cache. Then, whose data the cache did not have.
"""
import bisect
import collections
import sys


def main():
    with open(sys.argv[2]) as f:
        symbols = sorted((int(p[0][-8:], 16) & 0x7FFFFF, p[1], p[2]) for p in map(str.split, f) if len(p) == 3 and p[2] != "guest_code")
        symbols.sort(key=lambda s: (s[0], not s[2].startswith("f_")))  # of two names for one place (tools/recomp_ways.py), ours: the last counts
    code = [(a, n) for a, kind, n in symbols if kind in "tT"]
    data = [(a, n) for a, kind, n in symbols if kind not in "tTaA"]
    starts = [a for a, _ in code], [a for a, _ in data]
    of, missing = collections.defaultdict(lambda: [0] * 5), collections.Counter()
    with open(sys.argv[1]) as f:
        for p in map(str.split, f):
            if p[0] in "RB":  # tasks.py's
                continue
            if p[0] == "D":
                missing[data[bisect.bisect_right(starts[1], int(p[1], 16)) - 1][1]] += int(p[2])
            else:
                name = code[bisect.bisect_right(starts[0], int(p[0], 16)) - 1][1]
                for k in range(5):
                    of[name][k] += int(p[k + 1])

    def show(name, r):
        ran, cycles, lines, brought, back = r
        print(f"{name:32}" + "".join(f"{c / 93750:9.1f}" for c in (cycles, ran, 48 * lines, 40 * brought, 40 * back)))
    print(f"{'ms':32}    total  running     code     data written back")
    show("everything", [sum(r[k] for r in of.values()) for k in range(5)])
    show("translated game code (f_*)", [sum(r[k] for n, r in of.items() if n.startswith("f_")) for k in range(5)])
    for name, r in sorted(of.items(), key=lambda x: -x[1][1])[:int(sys.argv[3]) if len(sys.argv) > 3 else 40]:
        show(name, r)
    print("data not in the cache:", ", ".join(f"{n} {40 * c / 93750:.1f}" for n, c in missing.most_common(20)), "(ram: the game's memory; end: what is asked for while running)")


if __name__ == "__main__":
    main()
