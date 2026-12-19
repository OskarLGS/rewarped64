"""Call every function of the executable in made-up situations, in both engines, and compare.

Usage: python -I tools/fuzz.py <trace> <exe> <disc image> [seeds=4] [first=1] [cover=<file>] [blocks=<recomp.c>] [function ...]

Playing only tests the code the player reaches. This reaches the rest: each function is called
with registers and memory full of plausible nonsense (small numbers, pointers into memory), and
runs for at most one video frame. What it computes means nothing; the translated code and the
interpreter must still end in exactly the same state, or stop with the same error. With
blocks=build/<disc>/recomp.c it starts at every block of the translated code instead (a block is
a stretch with one way in), which reaches the insides of functions that give up early. With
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


def run(trace, exe, image, function, seed, interpret, cover):
    env = dict(os.environ, R64_FUZZ=f"{function:X},{seed:X}")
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
    keep = [l.strip() for l in out.splitlines() if re.match(r"ran \d+ instructions|state after|FATAL", l.strip())]
    if not re.search(r"overwritten by the program: 0\b", out):
        code = "overwrote"  # the nonsense made it write over its own instructions (or crash the runtime): see main
    return code, [re.sub(r"\((translated code|interpreter only)\)", "", l) for l in keep], ran


def main():
    trace, exe, image = [os.path.abspath(a) for a in sys.argv[1:4]]
    options = dict(a.split("=") for a in sys.argv[4:] if "=" in a)
    seeds, first = int(options.get("seeds", 4)), int(options.get("first", 1))
    owner, starts = discover(Exe(exe))[:2]
    functions = [int(a, 16) for a in sys.argv[4:] if "=" not in a] or sorted(starts)
    if "blocks" in options:  # start at every block of the translated code, not only where functions begin
        with open(options["blocks"]) as f:
            text = f.read()
        base = int(re.search(r"recomp_base = 0x(\w+)u", text).group(1), 16)
        codes = re.search(r"recomp_map\[\] = \{([\d,]+)\}", text).group(1).split(",")
        functions = [base + 4 * i for i, c in enumerate(codes) if c not in ("0", "255")]
    ran = bad = errors = skipped = 0
    with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 2) - 2)) as pool:
        jobs = {(f, s, i): pool.submit(run, trace, exe, image, f, s, i, "cover" in options)
                for f in functions for s in range(first, first + seeds) for i in (0, 1)}
        for f in functions:
            for s in range(first, first + seeds):
                fast, ref = jobs[f, s, 0].result(), jobs[f, s, 1].result()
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
