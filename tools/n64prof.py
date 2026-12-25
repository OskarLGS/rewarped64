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
        if len(p) == 3 and p[1] in "tT" and p[2] != "guest_code":  # a label (n64/code.ld) that shares its address with a function
            syms.append((int(p[0][-8:], 16), p[2]))
    syms.sort(key=lambda s: (s[0], not s[1].startswith("f_")))  # of two names for one place (tools/recomp_ways.py), ours: the last counts
    addrs = [a for a, _ in syms]
    per, total = collections.Counter(), 0
    for line in open(sys.argv[1], errors="replace"):
        if line.startswith("prof "):
            a, n = int(line.split()[1], 16), int(line.split()[2])
            i = bisect.bisect_right(addrs, a + 16) - 1  # a bucket is 32 bytes: name it by its middle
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
    if len(sys.argv) > 3:  # third argument: `nm -S -n` output; ranks functions by samples per byte, for placing them (n64/Makefile, HOT)
        size = {}
        for line in open(sys.argv[3]):
            p = line.split()
            if len(p) == 4 and p[2] in "tT":
                size[p[3]] = max(size.get(p[3], 0), int(p[1], 16))
        ranked = sorted(((n / max(size.get(k, 0), 32), k, n) for k, n in per.items() if size.get(k)), reverse=True)
        used = 0
        print("by samples per byte (name, share, bytes, bytes so far):")
        for _, k, n in ranked[:60]:
            used += size[k]
            print(f"  {k:28} {100 * n / total:5.1f}% {size[k]:6} {used:7}")
    print("busiest translated functions:", ", ".join(f"{k} {100 * v / total:.1f}%" for k, v in per.most_common(80) if k.startswith("f_"))[:400])


main()
