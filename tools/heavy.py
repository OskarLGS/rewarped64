"""Find the moments of the levels that will cost the console most, on the PC, where thousands of them can be looked at.

Usage (the trace built with make WORK=1; docs/06, "The heaviest moments"):
  python3 -I tools/heavy.py runs <folder> <pack> [seeds=1,2,3] [frames=12000] [jobs=2] [level ...]   the automatic player, from the start of each level file
  python3 -I tools/heavy.py visits <folder> [each=1] [frames=300] [jobs=2] [level ...]               and tools/visit_level.py to the things of each
  python3 -I tools/heavy.py fit <folder with <moment>.txt> <folder with <moment>.log>   what each count is worth in milliseconds: the same moments counted and timed (tools/bench.sh)
  python3 -I tools/heavy.py rank <folder> [top=40] [each=2]   the heaviest stretches of 60 frames by that; at most so many of a level file
  python3 -I tools/heavy.py snap <folder> <pack> <moment> ...   a snapshot and a recording of each for tools/bench.sh, two seconds before: 10s2:7320 (level, run with seed 2, frame), 10v5:6540 (visit 5), of its frame
  python3 -I tools/heavy.py where <output of the trace with R64_WORK_WHERE>   in which of our functions those steps were

A stretch where pages arrive from the disc is left out: that is a level being loaded or a fall, and not play.
"""
import bisect
import collections
import concurrent.futures
import glob
import os
import re
import subprocess
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import autoplay  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
EXE = "extracted/usa/SCUS_942.44"
ENTER = 200  # frames a visit gives its level to come
# Milliseconds of `game` per 60 frames for: a million steps, a thousand polygons of scenery, a hundred objects, a thousand of their
# triangles, a hundred commands, a surface in every picture; and what is always there. From heavy.py fit
WORTH = [46.4, 15.0, 16.1, -1.0, 3.0, 196.3, 172.7]


def measures(c):
    return [c[0] / 1e6, c[1] / 1e3, c[2] / 1e2, c[3] / 1e3, c[4] / 1e2, c[5] / 30, 1]


def counted(lines):
    """(frame, level, the counts) of each line of R64_WORK that is play."""
    for line in lines:
        m = re.match(r"work (\d+) level (\w+): (.*places loaded \d+)$", line.rstrip())
        if m:
            yield int(m[1]), int(m[2], 16), [int(x) for x in re.findall(r" (\d+)", " " + m[3])]


def play(c):
    return c[7] < 3 and (c[1] or c[5])


def solve(a, y):
    """The least squares, by hand: this machine need not have numpy."""
    n = len(a[0])
    m = [[sum(r[i] * r[j] for r in a) + (1e-6 if i == j else 0) for j in range(n)] + [sum(r[i] * v for r, v in zip(a, y))] for i in range(n)]
    for i in range(n):
        p = max(range(i, n), key=lambda k: abs(m[k][i]))
        m[i], m[p] = m[p], m[i]
        for k in range(n):
            if k != i:
                q = m[k][i] / m[i][i]
                m[k] = [u - q * v for u, v in zip(m[k], m[i])]
    return [m[i][n] / m[i][i] for i in range(n)]


def timed(log):
    """frame -> (all, game, pages unpacked) out of what the console printed."""
    with open(log, errors="replace") as f:
        for part in re.split(r"(?m)^(?=frame \d+: \d+ ms for)", f.read())[1:]:
            m = re.match(r"frame (\d+): (\d+) ms", part)
            g, u = re.search(r"game (\d+) \(", part), re.search(r"pages unpacked: (\d+)", part)
            if g and u:
                yield int(m[1]), (int(m[2]), int(g[1]), int(u[1]))


def fit(texts, logs):
    rows = []
    for path in sorted(glob.glob(texts + "/*.txt")):
        name = os.path.basename(path)[:-4]
        log = f"{logs}/{name}.log"
        if not os.path.exists(log):
            continue
        times = dict(timed(log))
        with open(path) as f:
            for frame, _, c in counted(f):
                if play(c) and frame in times and not times[frame][2] and frame > int(name.split("-")[1]) + 60:
                    rows.append((name, frame, times[frame][1], c))
    y = [r[2] for r in rows]
    a = [measures(r[3]) for r in rows]
    for what, worth in ("as they are", WORTH), ("fitted now", solve(a, y)):
        e = [sum(p * q for p, q in zip(r, worth)) - v for r, v in zip(a, y)]
        print(f"{what}: {[round(w, 1) for w in worth]}; of {len(e)} seconds, off by {(sum(v * v for v in e) / len(e)) ** .5:.0f} ms (root of the mean square), at most {max(map(abs, e)):.0f}")
    for i, name in enumerate("steps polygons objects triangles commands surfaces".split()):
        x = [r[3][i] for r in rows]
        mx, my = sum(x) / len(x), sum(y) / len(y)
        sx, sy = sum((v - mx) ** 2 for v in x) ** .5, sum((v - my) ** 2 for v in y) ** .5
        print(f"  {name} alone: correlation {sum((p - mx) * (q - my) for p, q in zip(x, y)) / sx / sy if sx else 0:.2f}")


def environment(**more):
    return dict(os.environ, R64_WORK="60", R64_MUTE="1", R64_NATIVE="objects", R64_NODRAW="1", R64_CD="direct", R64_HW="direct", **more)


def run(folder, pack, level, seed, frames, **more):
    """The automatic player from the start of a level file; the lines of R64_WORK."""
    rec = f"{folder}/s{seed}.rec"
    out = subprocess.run(["timeout", "900", "nice", ROOT + "/build/pc-work/trace", EXE, pack, "999999", rec], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         env=environment(R64_POKE=f"80014BC8,5,{level},1", **more)).stdout.decode("latin-1")
    if not more:
        with open(f"{folder}/{level}s{seed}.txt", "w") as f:
            f.writelines(x + "\n" for x in out.splitlines() if x.startswith("work"))
    return out


def files():
    return {os.path.basename(p)[6:8]: p for p in sorted(glob.glob(ROOT + "/extracted/usa/S?/S*.NSF"))}


def visits(folder, level, options, *more):
    a_snapshot = ROOT + "/build/bench/03-6000.snap"  # any level's will do: the one wanted is asked for
    return subprocess.run([sys.executable, "-I", ROOT + "/tools/visit_level.py", "run", files()[level], a_snapshot, f"{folder}/{level}.visits" if not more else f"{folder}/snap.log",
                           "work=60", f"enter={ENTER}", f"each={options.get('each', 1)}", f"frames={options.get('frames', 300)}", f"jobs={options.get('jobs', 2)}", *more],
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout.decode()


def found(folder):
    """(ms expected, level file it is in, name of the run, frame, counts) of every second of play."""
    for path in sorted(glob.glob(folder + "/*.txt")):
        name = os.path.basename(path)[:-4]
        if re.fullmatch(r"\w\ws\d+", name):
            with open(path) as f:
                for frame, level, c in counted(f):
                    yield frame, level, name, c
    for path in sorted(glob.glob(folder + "/*.visits")):
        with open(path) as f:
            for block in f.read().split("visit ")[1:]:
                name = os.path.basename(path)[:2] + "v" + block.split(":")[0]
                if "astray" in block:
                    continue
                for frame, level, c in counted(block.splitlines()):
                    if frame > 6000 + ENTER + 60:
                        yield frame, level, name, c


def rank(folder, top, each):
    seconds, per_level, much = [], collections.Counter(), []
    for frame, level, name, c in found(folder):
        if play(c):
            seconds.append((sum(p * q for p, q in zip(measures(c), WORTH)), level, name, frame, c))
    seconds.sort(reverse=True)
    much = [s[0] for s in seconds]
    print(f"{len(much)} seconds of play in {len({s[1] for s in seconds})} level files; expected over 700 ms: {sum(m > 700 for m in much)}, over 800: {sum(m > 800 for m in much)}, over 1,000: {sum(m > 1000 for m in much)}")
    used = collections.Counter()
    for ms, level, name, frame, c in seconds:
        if per_level[level] >= each or used[level, name]:
            continue
        per_level[level] += 1
        used[level, name] += 1
        print(f"{ms:5.0f} ms  in {level:02X}  {name}:{frame}  steps {c[0] / 1e6:.1f} M, polygons {c[1]}, objects {c[2]}, triangles {c[3]}, commands {c[4]}, surfaces {c[5]}")
        top -= 1
        if not top:
            break


def where(path):
    """The lines of R64_WORK_WHERE, added up by function."""
    names = [w.split() for w in subprocess.run(["nm", "-n", f"{ROOT}/build/pc-work/trace"], capture_output=True, text=True).stdout.splitlines()]
    names = [(int(w[0], 16), w[2]) for w in names if len(w) == 3 and w[1] in "tT"]
    starts, sums = [a for a, _ in names], collections.Counter()
    with open(path) as f:
        for line in f:
            if line.startswith("where "):
                _, at, n = line.split()
                sums[names[bisect.bisect_right(starts, int(at, 16) + 8) - 1][1]] += int(n)
    for name, n in sums.most_common(20):
        print(f"{n / 1e6:6.2f} M  {name}")


def main():
    options = dict(a.split("=", 1) for a in sys.argv[2:] if "=" in a)
    plain = [a for a in sys.argv[2:] if "=" not in a]
    folder = os.path.abspath(plain[0])
    jobs = int(options.get("jobs", 2))
    if sys.argv[1] == "fit":
        fit(folder, plain[1])
    elif sys.argv[1] == "rank":
        rank(folder, int(options.get("top", 40)), int(options.get("each", 2)))
    elif sys.argv[1] == "where":
        where(folder)
    elif sys.argv[1] == "visits":
        os.makedirs(folder, exist_ok=True)
        for level in plain[1:] or files():
            print(level, visits(folder, level, options).strip().splitlines()[-1], flush=True)
    elif sys.argv[1] == "runs":
        os.makedirs(folder, exist_ok=True)
        frames, seeds = int(options.get("frames", 12000)), options.get("seeds", "1,2,3").split(",")
        for s in seeds:
            with open(f"{folder}/s{s}.rec", "wb") as f:
                f.write(autoplay.recording(frames, int(s)))
        with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
            list(pool.map(lambda v: run(folder, os.path.abspath(plain[1]), v[0], v[1], frames), [(lv, s) for s in seeds for lv in plain[2:] or files()]))
    elif sys.argv[1] == "snap":
        for moment in plain[2:]:
            name, frame = moment.split(":")
            level, kind, n = name[:2], name[2], name[3:]
            start = max(int(frame) - 120, 6000 + ENTER + 40 if kind == "v" else 0)  # a multiple of 60; a visit: not before the hero is put there
            to = f"{ROOT}/build/bench/{name}-{start}"
            if kind == "s":
                run(folder, os.path.abspath(plain[1]), level, n, 0, R64_SNAPSHOT_OUT=to + ".snap", R64_SNAPSHOT_FRAME=str(start))
                with open(f"{folder}/s{n}.rec", "rb") as f, open(to + ".rec", "wb") as g:
                    g.write(f.read())
            else:
                visits(folder, level, options, f"only={n}", f"snap={to}.snap:{start}")
            print(f"{name}:{start}", "made" if os.path.exists(to + ".snap") else "NOT MADE")


main()
