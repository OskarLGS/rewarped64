"""Call every function of the executable in made-up situations, in both engines, and compare.

Usage: python -I tools/fuzz.py <trace> <exe> <disc image> [seeds=4] [first=1] [short=<n>] [cover=<file>] [blocks=<recomp.c>] [levels=<recomp_levels.c>] [function ...]

Playing only tests the code the player reaches. This reaches the rest: each function is called
with registers and memory full of plausible nonsense (small numbers, pointers into memory), and
runs for at most one video frame. What it computes means nothing; the translated code and the
interpreter must still end in exactly the same state, or stop with the same error. With
blocks=build/<disc>/recomp.c it starts at every block of the translated code instead (a block is
a stretch with one way in), which reaches the insides of functions that give up early. short=<n> stops
each run after about n instructions: nonsense run for a whole frame often ends up writing over the
program, and then the run cannot be compared; stopped early, the same start does count. With
cover=<file> the instructions that ran are added to <file>.cov, the record tools/sweep.py keeps.
"""
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import Exe, discover


SHORT = 0  # short=<n>: stop each run after about n instructions instead of a whole frame


def run(trace, exe, image, function, seed, interpret, cover):
    env = dict(os.environ, R64_FUZZ=function if isinstance(function, str) else f"{function:X},{seed:X},FFFFFFFF,0,{SHORT:X}")
    env.pop("R64_INTERPRET", None)
    if interpret:
        env["R64_INTERPRET"] = "1"
    ran = 0
    with tempfile.TemporaryDirectory() as tmp:
        os.makedirs(os.path.join(tmp, "build", "pc"))
        if interpret and cover:
            env["R64_COVER"] = os.path.join(tmp, "cov")
        try:
            p = subprocess.run([trace, exe, image, "1"], cwd=tmp, env=env, capture_output=True, timeout=120)
            out, code = p.stdout.decode("latin-1"), p.returncode
        except subprocess.TimeoutExpired:
            out, code = "", "timeout"
        if "R64_COVER" in env and os.path.exists(env["R64_COVER"]):
            with open(env["R64_COVER"], "rb") as f:
                ran = int.from_bytes(f.read(), "little")
    # Everything that must agree: how far it got, where it stopped, the machine state, any error.
    # (searched for anywhere in a line: the function may have "printed" garbage in front of it)
    keep = re.findall(r"ran \d+ instructions.*|state after.*|FATAL.*", out)
    if not re.search(r"overwritten by the program: 0\b", out):
        code = "overwrote"  # the nonsense made it write over its own instructions (or crash the runtime): see main
    return code, [re.sub(r"\((translated code|interpreter only)\)", "", l) for l in keep], ran


def levels(trace, exe, image, options, seeds, first):
    """The same for the code that comes from level files: every instruction that can be entered."""
    with open(options["levels"]) as f:
        text = f.read()
    counts = [int(c) for c in re.findall(r"\{WORDS\(w_\d+\),(\d+),g_\d+,", text)]
    homes = [int(h, 16) or 0x80100000 for h in re.search(r"/\* homes: ([\w,]+) \*/", text).group(1).split(",")]
    keys = [(int(u), int(o)) for u, o in re.findall(r"\{0x\w+,(\d+),(\d+)\}", re.search(r"level_keys\[\] = \{(.*?)\};", text).group(1))]
    ran, bad, errors, skipped = [0] * len(counts), 0, 0, 0
    with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 2) - 2)) as pool:
        jobs = {(k, s, i): pool.submit(run, trace, exe, image, f"{homes[k[0]] + 4 * k[1]:X},{s:X},{k[0]:X},{homes[k[0]]:X}", s, i, True)
                for k in keys for s in range(first, first + seeds) for i in (0, 1)}
        for k in keys:
            for s in range(first, first + seeds):
                fast, ref = jobs.pop((k, s, 0)).result(), jobs.pop((k, s, 1)).result()
                if "overwrote" in (fast[0], ref[0]):
                    skipped += 1
                    continue
                at = (homes[k[0]] & 0x1FFFFF) >> 2
                ran[k[0]] |= ref[2] >> (at * 8) & ((1 << counts[k[0]] * 8) - 1)
                errors += ref[0] != 0
                if fast[:2] != ref[:2] or not ref[1]:
                    bad += 1
                    print(f"piece {k[0]} instruction {k[1]} seed {s}: DIFFERENT\n    translated:  {fast[0]} {fast[1]}\n    interpreter: {ref[0]} {ref[1]}", flush=True)
    hit = sum(v >> (8 * o) & 1 for u, o in keys for v in [ran[u]])
    print(f"{len(keys)} entry points in {len(counts)} pieces of level-file code, {seeds} situations each: {bad} differences "
          f"({errors} runs ended in an error, the same in both engines; {skipped} not comparable)")
    print(f"coverage: {hit} of {len(keys)} entry points ran in a run that could be compared ({100 * hit / len(keys):.1f}%)")
    sys.exit(1 if bad else 0)


def main():
    trace, exe, image = [os.path.abspath(a) for a in sys.argv[1:4]]
    options = dict(a.split("=") for a in sys.argv[4:] if "=" in a)
    global SHORT
    seeds, first, SHORT = int(options.get("seeds", 4)), int(options.get("first", 1)), int(options.get("short", 0))
    owner, starts = discover(Exe(exe))[:2]
    functions = [int(a, 16) for a in sys.argv[4:] if "=" not in a] or sorted(starts)
    if "blocks" in options:  # start at every block of the translated code, not only where functions begin
        with open(options["blocks"]) as f:
            text = f.read()
        base = int(re.search(r"recomp_base = 0x(\w+)u", text).group(1), 16)
        codes = re.search(r"recomp_map\[\] = \{([\d,]+)\}", text).group(1).split(",")
        functions = [base + 4 * i for i, c in enumerate(codes) if c not in ("0", "255")]  # 254, a way into the middle of a block, counts too
    if "levels" in options:
        return levels(trace, exe, image, options, seeds, first)
    ran = bad = errors = skipped = 0
    with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 2) - 2)) as pool:
        jobs = {(f, s, i): pool.submit(run, trace, exe, image, f, s, i, "cover" in options)
                for f in functions for s in range(first, first + seeds) for i in (0, 1)}
        for f in functions:
            for s in range(first, first + seeds):
                fast, ref = jobs.pop((f, s, 0)).result(), jobs.pop((f, s, 1)).result()  # popped: a result carries half a megabyte
                if "overwrote" in (fast[0], ref[0]):
                    # Translated code is fixed, so a function that writes over instructions cannot be compared.
                    # It also covers a kernel call given a wild pointer that takes the runtime down.
                    skipped += 1
                    continue
                ran |= ref[2]
                errors += ref[0] != 0
                if fast[:2] != ref[:2] or not ref[1]:
                    bad += 1
                    print(f"{f:08X} seed {s}: DIFFERENT\n    translated:  {fast[0]} {fast[1]}\n    interpreter: {ref[0]} {ref[1]}", flush=True)
    print(f"{len(functions)} {'blocks' if 'blocks' in options else 'functions'}, {seeds} situations each: {bad} differences ({errors} runs ended in an error, the same in both engines; "
          f"{skipped} not comparable: the made-up situation overwrote the program's code or took the runtime down)")
    if "cover" in options:
        kept = options["cover"] + ".cov"
        if os.path.exists(kept):
            with open(kept, "rb") as f:
                before = int.from_bytes(f.read(), "little")
        else:
            before = 0
        byte = lambda v, a: v >> (((a & 0x1FFFFF) >> 2) * 8) & 1
        here, both = sum(byte(ran, a) for a in owner), sum(byte(ran | before, a) for a in owner)
        was = sum(byte(before, a) for a in owner)
        print(f"coverage: these runs executed {here} of {len(owner)} instructions of the executable ({100 * here / len(owner):.1f}%); "
              f"with what had run before ({100 * was / len(owner):.1f}%), {100 * both / len(owner):.1f}%")
        with open(kept, "wb") as f:
            f.write((ran | before).to_bytes(0x80000, "little"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
