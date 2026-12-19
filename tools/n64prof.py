"""Names the functions in a profile printed by the N64 program (built with -DPROFILE=<frame>).

    python -I tools/n64prof.py <emulator output> <symbols>

<symbols> is the output of `mips64-elf-nm -n build/n64/rewarped64.elf`. Prints the share of
samples per function; all translated game functions (f_...) are added up in one line, and
the busiest of them are listed after.
"""
import bisect
import collections
import sys


def main():
    syms = []
    for line in open(sys.argv[2]):
        p = line.split()
        if len(p) == 3 and p[1] in "tT":
            syms.append((int(p[0][-8:], 16), p[2]))
    syms.sort()
    addrs = [a for a, _ in syms]
    per, total = collections.Counter(), 0
    for line in open(sys.argv[1], errors="replace"):
        if line.startswith("prof "):
            a, n = int(line.split()[1], 16), int(line.split()[2])
            i = bisect.bisect_right(addrs, a + 64) - 1  # a bucket is 128 bytes: name it by its middle
            per[syms[i][1] if i >= 0 else "?"] += n
            total += n
    if not total:
        sys.exit("no 'prof' lines in " + sys.argv[1])
    groups = collections.Counter()
    for name, n in per.items():
        groups["translated game code (f_*)" if name.startswith("f_") else name] += n
    print(f"{total} samples")
    for name, n in groups.most_common(30):
        print(f"{100 * n / total:5.1f}%  {name}")
    print("busiest translated functions:", ", ".join(f"{k} {100 * v / total:.1f}%" for k, v in per.most_common(80) if k.startswith("f_"))[:400])


main()
