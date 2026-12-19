"""Enter every level of the disc and run it for a while in both engines.

Usage: python -I tools/sweep.py <trace program> <executable> <disc image> <load function> [frames=12000] [seed=1] [fast=1] [cover=<file>] [level ...]

Nobody has to play. An input recording made by tools/autoplay.py starts a new game; the game
then loads its opening scene, and at that moment the level number is swapped for another
(the trace's R64_POKE). From there the recording is a player who runs, jumps and spins
without looking. For each level the translated code and the interpreter must end in the same
state, and the interpreter should have had nothing to run on its own.

<load function> is the address of the function that loads a level, which takes the level
number in register a1; docs/05-testing-every-level.md tells how it was found. With cover=<file> it also reports
how much of the executable's code ran at all, and lists the functions never entered; the
record of what ran is kept in <file>.cov and grows from sweep to sweep (the trace writes the same
format with R64_COVER, so a played session can be added to it). For the discs
tried: 80014BC8 (SCUS-94244), 80014C70 (SCES-01420), 80014D20 (SCPS-10073), 80014C78 (PAPX-90070).
"""
import concurrent.futures
import glob
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # the tools run with python -I
import autoplay  # noqa: E402


def run(trace, exe, image, rec, address, level, interpret, cover=None):
    env = dict(os.environ, R64_POKE=f"{address},5,{level},1")  # register 5 is a1; let the title screen's own load pass
    env.pop("R64_INTERPRET", None)
    if interpret:
        env["R64_INTERPRET"] = "1"
        if cover:
            env["R64_COVER"] = cover
    with tempfile.TemporaryDirectory() as tmp:  # the trace writes its picture dump relative to where it runs
        os.makedirs(os.path.join(tmp, "build", "pc"))
        out = subprocess.run([trace, exe, image, "999999", rec], cwd=tmp, env=env, capture_output=True).stdout.decode("latin-1")
    state = re.search(r"state after (\d+) frames .*: (\w+)", out)
    slow = re.search(r"interpreted: .*kernel area (\d+), executable (\d+), level files (\d+)", out)
    notes = sorted(set(l.strip()[:90] for l in out.splitlines() if re.search("FATAL|not implemented|unknown|timeout", l)))
    return (state.group(2) if state else "none", sum(map(int, slow.groups())) if slow else -1, notes)


def coverage(exe_path, covers, out):
    """How much of the executable's code did the interpreter runs execute, all levels together?
    Writes the list of functions never entered to `out`."""
    from analyze import Exe, discover
    exe = Exe(exe_path)
    owner, starts, _, _, _ = discover(exe)
    ran = bytearray(0x80000)
    kept = out + ".cov"  # everything that ever ran, kept between sweeps so that seeds and sessions add up
    for path in list(covers.values()) + ([kept] if os.path.exists(kept) else []):
        with open(path, "rb") as f:
            ran = bytes(a | b for a, b in zip(ran, f.read()))
    with open(kept, "wb") as f:
        f.write(ran)
    hit = {a for a in owner if ran[(a & 0x1FFFFF) >> 2]}
    entered = {owner[a] for a in hit}
    print(f"coverage: {len(hit)} of {len(owner)} instructions of the executable ran ({100 * len(hit) / len(owner):.1f}%), "
          f"in {len(entered)} of {len(starts)} functions")
    size = {}
    for a, f in owner.items():
        size[f] = size.get(f, 0) + 1
    with open(out, "w") as f:
        for s in sorted(set(starts) - entered, key=lambda s: -size.get(s, 0)):
            f.write(f"{s:08X} {size.get(s, 0)}\n")


def main():
    trace, exe, image = [os.path.abspath(a) for a in sys.argv[1:4]]
    poke = sys.argv[4]
    options = dict(a.split("=") for a in sys.argv[5:] if "=" in a)
    frames, seed = int(options.get("frames", 12000)), int(options.get("seed", 1))
    if options.get("fast"):  # no picture: the game runs the same, the test is quicker; run without it before trusting a change
        os.environ["R64_NODRAW"] = "1"
    levels = [a for a in sys.argv[5:] if "=" not in a] or sorted({os.path.basename(p)[6:8] for p in glob.glob(os.path.join(os.path.dirname(exe), "S*", "S00000??.NSF"))})
    rec = os.path.join(tempfile.mkdtemp(), "auto.rec")
    with open(rec, "wb") as f:
        f.write(autoplay.recording(frames, seed))
    with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 2) - 2)) as pool:
        covers = {l: os.path.join(os.path.dirname(rec), l + ".cov") for l in levels} if "cover" in options else {}
        jobs = {(l, i): pool.submit(run, trace, exe, image, rec, poke, l, i, covers.get(l)) for l in levels for i in (0, 1)}
        bad = 0
        for l in levels:
            (fast, slow, notes), (ref, _, _) = jobs[l, 0].result(), jobs[l, 1].result()
            ok = fast == ref and fast != "none"
            bad += not ok
            print(f"level {l}: {'same state' if ok else 'DIFFERENT'} ({fast} / {ref}), interpreter ran {slow} instructions" + "".join(f"\n    {n}" for n in notes), flush=True)
    print(f"{len(levels)} levels, {bad} with a difference")
    if covers:
        coverage(exe, covers, options["cover"])
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
