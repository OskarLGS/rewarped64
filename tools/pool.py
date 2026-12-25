"""The level pages in a pool of pieces (runtime/trace_pool.c, docs/14): does the game end the same, and how many pieces come?

    nice python3 -I tools/pool.py <trace program> <executable> <raw disc image> <load function> <KB>[,<ahead>[,<spoil>]] ... \\
        [frames=6000] [rec=<recording>] [jobs=3] [logs=<folder>] [level ...]

Each level file (or with rec= that recording, alone) is played by the robot of autoplay.py, once as always and once with
each pool asked for, with the N64's roads (our own functions, no drive). Then a table, for each pool: whether the state at
the end is the same, and per frame the pieces brought, mean, 99 in a hundred and worst, while playing and on entering a
place: the ENTER frames after the level's number changes or after the disc's pages come 8 or more in a frame."""
import concurrent.futures
import glob
import os
import re
import subprocess
import sys
import tempfile

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import autoplay  # noqa: E402

ENTER = 120


def play(trace, exe, image, rec, poke, level, pool, log):
    env = dict(os.environ, R64_NATIVE="objects", R64_CD="direct", R64_HW="direct", R64_NODRAW="1", R64_MUTE="1")
    if level:
        env["R64_POKE"] = f"{poke},5,{level},1"
    if pool:
        env.update(R64_POOL=pool, R64_POOL_LOG=log)
    with tempfile.TemporaryDirectory() as tmp:
        os.makedirs(os.path.join(tmp, "build", "pc"))
        r = subprocess.run(["timeout", "1500", trace, exe, image, "999999", rec], cwd=tmp, env=env, capture_output=True)
    out = r.stdout.decode("latin-1")
    state = re.search(r"state after (\d+) frames .*: (\w+)", out)
    line = re.search(r"pool: (\d+) pieces brought, (\d+) taken away \((\d+) .*?, (\d+) words .* at most (\d+) bytes, (\d+) in", out)
    return " ".join(state.groups()) if state else f"none ({r.returncode})", list(map(int, line.groups())) if line else None


def figures(log, target):
    """Rows of the log, split: playing, entering. Of a level file that was asked for, only from the moment it is entered."""
    inside, entering, was, since = [], [], None, 0
    for l in open(log):
        frame, level, *n = l.split()
        n = list(map(int, n))
        since += 1
        if target and was is None and level != target.lstrip("0"):
            continue
        if level != was or n[5] >= 8 * 32:
            since, was = 0, level
        (entering if since < ENTER else inside).append(n)
    return inside, entering


def spread(rows, k):
    v = sorted(r[k] for r in rows) or [0]
    return f"{sum(v) / len(v):6.2f} {v[min(len(v) - 1, len(v) * 99 // 100)]:3d} {v[-1]:3d}"


def main():
    trace, exe, image = [os.path.abspath(a) for a in sys.argv[1:4]]
    poke = sys.argv[4]
    rest = sys.argv[5:]
    options = dict(a.split("=") for a in rest if "=" in a)
    pools = [a for a in rest if "=" not in a and re.fullmatch(r"\d{3,4}(,\d+)*", a)]
    levels = [a for a in rest if "=" not in a and a not in pools]
    tmp = options.get("logs") or tempfile.mkdtemp()
    os.makedirs(tmp, exist_ok=True)
    rec = os.path.abspath(options["rec"]) if "rec" in options else os.path.join(tmp, "auto.rec")
    if "rec" in options:
        levels = [""]
    else:
        levels = levels or sorted({os.path.basename(p)[6:8] for p in glob.glob(os.path.join(os.path.dirname(exe), "S*", "S00000??.NSF"))})
        with open(rec, "wb") as f:
            f.write(autoplay.recording(int(options.get("frames", 6000))))
    print("each: mean, 99th of a hundred and most a frame, of pieces brought playing | entering | blocks unpacked playing | entering | kept bytes most, in use | written pieces taken away")
    alls = {p: ([], [], 0, 0) for p in pools}
    with concurrent.futures.ThreadPoolExecutor(int(options.get("jobs", 3))) as workers:
        jobs = {(l, p): workers.submit(play, trace, exe, image, rec, poke, l, p, os.path.join(tmp, f"{l or 'rec'}-{p}.log")) for l in levels for p in [""] + pools}
        for l in levels:
            want, _ = jobs[l, ""].result()
            for p in pools:
                state, line = jobs[l, p].result()
                a, b = figures(os.path.join(tmp, f"{l or 'rec'}-{p}.log"), l) if line else ([], [])
                alls[p] = alls[p][0] + a, alls[p][1] + b, alls[p][2] + (state == want), max(alls[p][3], line[5] if line else 0)
                print(f"{l or 'rec':3s} {p:7s} {'same' if state == want else 'OTHER ' + state + ' / ' + want:5s} {spread(a, 0)} | {spread(b, 0)} | {spread(a, 1)} | {spread(b, 1)} | {line[4:] if line else ''} | {line[2] if line else ''} of {line[1] if line else ''}", flush=True)
    for p, (a, b, same, kept) in alls.items():
        print(f"all {p:7s} {same} of {len(levels)} the same; {spread(a, 0)} | {spread(b, 0)} | {spread(a, 1)} | {spread(b, 1)} | kept in use at most {kept}; {len(a)} and {len(b)} frames")


if __name__ == "__main__":
    main()
