"""Call every function rewritten by hand in made-up situations and compare it with the original.

Usage: python -I tools/fuzz_natives.py <trace> <exe> <disc image or pack> [seeds=24] [jobs=8] [fix=<register>+<offset>:<value>[,<value>...][/...]] [address ...]

Playing compares only the branches that the player reaches. Here each function of runtime/natives.txt is
called with registers and memory full of plausible nonsense (R64_FUZZ, as in tools/fuzz.py) and R64_NATIVE=check
compares it with the original. A line per function that differed, with how many times and the first difference.

With levels=build/<disc>/recomp_levels_hands.c, instead, the places of the level files' code (runtime/level_natives.txt):
an address is then the piece's number and the place in it, as R64_NATIVE=check writes them (000C0694).

With fix=16+1C0:100,200 (register in decimal, offset and values in hex) a word of memory at that register plus
that offset is set in each of the 200 situations of a run, taking the values in turn: it reaches the branch of a comparison with
one exact value, which nonsense hardly ever gives. Up to forty words, set one after the other, separated by /: fix=16+198:5/16+194:5,6 sets two. Register 16 (s0) is the object of a script's stretch.
For a function of the executable, whose every situation is a run of its own, one of the values is taken by chance; there register 0 means an address
(fix=0+8005F400:1,2) and 32 and more the register itself, plus the offset (fix=36+0:0,1 sets a0, number 4).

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


FIX = ""  # R64_FIX for every run (fix=)
HOMES = {}  # place of level code -> where its piece is put


def run(trace, exe, image, address, seed):
    if address in HOMES:  # a piece of level code: R64_FUZZ=address,seed,piece,where it is put
        piece, place = int(address, 16) >> 16, int(address, 16) & 0xFFFF
        where = f"{HOMES[address] + place:X},{seed:X},{piece:X},{HOMES[address]:X}"
    else:
        where = f"{address},{seed:X}"
    env = dict(os.environ, R64_NATIVE="check", R64_FUZZ=where)
    if FIX:
        env["R64_FIX"] = FIX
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
    lines = [[a, *l[1:4]] for l in lines for a in ([l[0], *l[4:]] if "doors" in l[3:4] else [l[0]]) if l[3:4] not in (["data"], ["spare"])]
    addresses = [l[0] for l in lines if (l[0] in only if only else not {"cd", "hw", "scenery"} & set(l))]
    if "levels" in options:
        with open(options["levels"], encoding="utf-8") as f:
            text = f.read()
        homes = [int(h, 16) or 0x80100000 for h in re.search(r"/\* homes: ([\w,]+) \*/", text).group(1).split(",")]
        for where in re.findall(r"\{0x(\w+),\w+,\w+,\d\}", text):
            HOMES[f"{int(where, 16):08X}"] = homes[int(where, 16) >> 16]
        addresses = [a for a in HOMES if not only or a in only]
    if "fix" in options:
        global FIX
        FIX = "/".join(f"{int(r.split('+')[0])},{r.split('+')[1]},{v}" for r, v in (f.split(":", 1) for f in options["fix"].split("/")))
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
          f"{sum(late.values())} runs in {len(late)} functions did not end" + ": " * bool(late) + " ".join(late))


if __name__ == "__main__":
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    main()
