"""Which of the level code written by hand has been run in real play, and with how many calls.

Usage:
  python3 -I tools/level_coverage.py <log> ...            add up the logs of R64_NATIVE=check runs of build/pc/trace
  python3 -I tools/level_coverage.py [pieces=<extracted/usa>] <log> ...  as the first, and a line for each piece: places called of all, calls
  python3 -I tools/level_coverage.py files <extracted/usa>  the pieces' numbers and the level files that have each

A run of the trace under R64_NATIVE=check ends with a line for each native function called, and for level code it ends
with the piece's sum and the place in it:
    native 00090120: 412 calls, 0 left to the original, 0 different, level piece 3EF3282BCE0EBDA0 place 00120
The first form adds up any number of such logs into "piece place function: calls, different" and lists the places of
runtime/level_natives.txt that no log called (the first place of each line only: the places where a function of the extra
code file gets its calls back are not entries). The second form tells, for each piece, its number as tools/recomp_levels.py
numbers them and the level files (the two hex digits of S00000xx.NSF) that carry it, so that a run can be sent where a piece is.
"""
import collections
import os
import re
import sys

LINE = re.compile(r"^native \w+: (\d+) calls, \d+ left to the original, (?:not compared, )?(\d+) different, level piece ([0-9A-F]{16}) place ([0-9A-F]+)")
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def listed():
    """runtime/level_natives.txt: (sum, place) -> function name, for the places a run can enter."""
    out = {}
    with open(os.path.join(ROOT, "runtime", "level_natives.txt"), encoding="utf-8") as f:
        for line in f:
            part = line.split("#")[0].split()
            if len(part) < 3:
                continue
            places = part[2:]
            for k, place in enumerate(p for p in places if p != "parts"):
                if "parts" in places and k > 0:
                    break  # the rest are where a call comes back
                out[(int(part[0], 16), int(place, 16))] = part[1]
    return out


def numbers(folder):
    """sum -> (piece number, level files), as tools/recomp_levels.py makes them."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import recomp_levels as rl
    units, where = {}, {}
    for words, files in rl.gool_entries(folder):
        lo, hi = (words[5] // 4, words[6] // 4) if words[3] > 1 else (0, 0)
        u = rl.Unit(words, lo, hi, [i + 1 for i in range(lo, hi) if words[i] == rl.MARKER])
        if u.code:
            units.setdefault(u.words, u)
            where.setdefault(u.words, set()).update(files)
    out = {}
    for n, u in enumerate(units.values()):
        out[rl.checksum(u.words)] = (n, sorted(where[u.words]))
    return out


def main():
    if sys.argv[1:2] == ["files"]:
        nums, names = numbers(sys.argv[2]), collections.defaultdict(list)
        for (s, place), name in listed().items():
            names[s].append(name)
        for s, (n, files) in sorted(nums.items(), key=lambda x: x[1][0]):
            print(f"piece {n:2d} {s:016X}: {len(set(names[s]))} functions; level files {' '.join(files) or '(the extra code file)'}")
        return
    seen = collections.defaultdict(lambda: [0, 0])
    folder = None
    if sys.argv[1].startswith("pieces="):
        folder = sys.argv.pop(1)[7:]
    for path in sys.argv[1:]:
        with open(path, errors="replace") as f:
            for line in f:
                m = LINE.match(line)
                if m:
                    key = (int(m[3], 16), int(m[4], 16))
                    seen[key][0] += int(m[1])
                    seen[key][1] += int(m[2])
    known = listed()
    for (s, place), (calls, wrong) in sorted(seen.items()):
        print(f"{s:016X} {place:05X} {known.get((s, place), '(not in the list)')}: {calls} calls, {wrong} different")
    never = sorted(k for k in known if k not in seen)
    print(f"places in the list: {len(known)}; called: {len(known) - len(never)}; never called: {len(never)}; calls: {sum(c for c, _ in seen.values())}; different: {sum(w for _, w in seen.values())}")
    if folder:
        nums = numbers(folder)
        every = collections.Counter(s for s, _ in known)
        for s in sorted(every, key=lambda s: nums.get(s, (57,))[0]):
            hit = [c for (t, p), (c, _w) in seen.items() if t == s and (t, p) in known]
            print(f"piece {nums.get(s, (57,))[0]:2d} {s:016X}: {len(hit)} of {every[s]} places called, {sum(hit)} calls")
    for s, place in never:
        print(f"never {s:016X} {place:05X} {known[(s, place)]}")


main()
