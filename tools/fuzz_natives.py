"""Call every function rewritten by hand in made-up situations and compare it with the original.

Usage: python -I tools/fuzz_natives.py <trace> <exe> <disc image or pack> [seeds=24] [jobs=8] [address ...]

Playing compares only the branches that the player reaches. Here each function of runtime/natives.txt is
called with registers and memory full of plausible nonsense (R64_FUZZ, as in tools/fuzz.py) and R64_NATIVE=check
compares it with the original. A line per function that differed, with how many times and the first difference.

A difference has to be read, not counted: nonsense makes some functions write over the program or walk
memory for ever, a register that no caller reads may differ, functions that count on gp being the game's give
another address, and the ways into the script interpreter cannot start from nonsense at all. What tells is a
short function, a plain value that differs, and always in the same way: a wrong divisor and a filler missing
in short names, both right in every recorded game, showed like that.
"""
import collections
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def run(trace, exe, image, address, seed):
    env = dict(os.environ, R64_NATIVE="check", R64_FUZZ=f"{address},{seed:X}")
    env.pop("R64_INTERPRET", None)
    with tempfile.TemporaryDirectory() as tmp:
        os.makedirs(os.path.join(tmp, "build", "pc"))
        try:
            out = subprocess.run([trace, exe, image, "1"], cwd=tmp, env=env, capture_output=True, timeout=10).stdout
        except subprocess.TimeoutExpired as e:
            return address, seed, None if not e.stdout else first(e.stdout) or None
    return address, seed, first(out)


def first(out):
    m = re.search(r"^.*native.* (?:at )?[0-9A-F]{8} differs in .*$", out.decode("latin-1"), re.M)
    return m.group(0)[:170] if m else ""


def main():
    options = dict(a.split("=", 1) for a in sys.argv[4:] if "=" in a)
    only = {a.upper() for a in sys.argv[4:] if "=" not in a}
    trace, exe, image = (os.path.abspath(a) for a in sys.argv[1:4])
    with open(os.path.join(HERE, "..", "runtime", "natives.txt"), encoding="utf-8") as f:
        lines = [l.split() for l in f if re.match(r"8[0-9A-F]{7} ", l)]
    addresses = [l[0] for l in lines if (l[0] in only if only else not {"cd", "hw"} & set(l))]
    seeds = range(1, int(options.get("seeds", 24)) + 1)
    seeds = [s for s in seeds if not s & 4]  # those with 4 point registers at the interrupt mask
    bad, late = collections.defaultdict(list), collections.Counter()
    with concurrent.futures.ThreadPoolExecutor(int(options.get("jobs", 8))) as pool:
        for address, seed, what in pool.map(lambda a: run(trace, exe, image, *a), [(a, s) for a in addresses for s in seeds]):
            if what is None:
                late[address] += 1
            elif what:
                bad[address].append(what)
    for address in addresses:
        if address in bad:
            print(f"{address}: {len(bad[address])} of {len(seeds)} differ: {bad[address][0]}")
    print(f"{len(addresses)} functions, {len(seeds)} situations each: {len(bad)} functions with a difference; "
          f"{sum(late.values())} runs in {len(late)} functions did not end")


if __name__ == "__main__":
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    main()
