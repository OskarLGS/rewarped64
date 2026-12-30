"""The console's picture beside the original's, at moments of the USA disc's levels, all in one sheet.

Usage: python3 tools/look.py <out.png> <moment>@<frame> ...      python3 tools/look.py sheet.png 10@6200 03:9000@9250

A moment is as in tools/bench.sh, which makes its snapshot (run it first); the frame is one after it. Left, a ROM in ares (ARES; it
needs a display); right, the PC's trace over the same recording, whose graphics chip draws what the PSX's would: the
nearest of the pictures of some frames around, because the two do not show a frame at the same instant. Prints the mean
difference, in steps of 31. The sheet shows the game: it stays on this machine. Wants N64_INST and ARES, here or in build/tools.env.
EXTRA: the build's options, as in tools/bench.sh. JOBS: processes at a time (all the processors).
"""
import os
import sys
sys.path[:] = [p for p in sys.path if os.path.abspath(p or ".") != os.path.dirname(os.path.abspath(__file__))]  # our dis.py is not Python's
import concurrent.futures  # noqa: E402
import re  # noqa: E402
import shutil  # noqa: E402
import subprocess  # noqa: E402
import tempfile  # noqa: E402
from PIL import Image, ImageChops, ImageDraw, ImageStat  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BENCH, PACK, EXE = ROOT + "/build/bench/", ROOT + "/build/usa/cart.pack", ROOT + "/extracted/usa/SCUS_942.44"
JOBS = int(os.environ.get("JOBS", os.cpu_count()))
# cart.pack, not quick.pack: ares passes no messages on, pictures among them, from a cartridge over 60 MB
env = dict(os.environ)
if os.path.exists(ROOT + "/build/tools.env"):
    env.update(l.split("=", 1) for l in subprocess.run(["sh", "-c", ". build/tools.env; env"], cwd=ROOT, capture_output=True, text=True).stdout.splitlines() if re.match(r"(N64_INST|ARES)=", l))
env["PATH"] = env["N64_INST"] + "/bin:" + env["PATH"]


def names(moment):
    level, _, start = moment.partition(":")
    name = f"{level}-{start or (14820 if level == 'play' else 6000)}"
    own = BENCH + name + ".rec"  # of a moment made by tools/heavy.py
    return BENCH + name + ".snap", ROOT + "/build/level1s.rec" if level == "play" else own if os.path.exists(own) else BENCH + "auto.rec"


def rom(moment, frame, to):
    snap, rec = names(moment)
    if not os.path.exists(snap):
        sys.exit(f"no snapshot of {moment}: tools/bench.sh {moment}")
    subprocess.run(["make", "-C", "n64", f"-j{JOBS}", "REGION=usa", "SNAPSHOT=" + snap, "REC=" + rec, "IMAGE=" + PACK, f"SHOT={frame}", "EXTRA=" + os.environ.get("EXTRA", "")], cwd=ROOT, env=env, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    shutil.move(ROOT + "/n64/rewarped64.z64", to)


def console(path):
    rows, frame = [], 0
    with subprocess.Popen([env["ARES"], "--setting", "Input/Defocus=Block", path], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, errors="replace", env=env) as p:
        for line in p.stdout:
            if line.startswith("dump picture"):
                frame = int(line.split()[-1])
            elif line.startswith("px "):
                rows.append(line[3:].strip())
            elif rows or "CPU EXCEPTION" in line:
                break
        p.kill()
    if not rows:
        return None, 0
    raw = b"".join((int(r[k:k + 4], 16) >> 1).to_bytes(2, "little") for r in rows for k in range(0, len(r), 4))
    return Image.frombytes("RGB", (len(rows[0]) // 4, len(rows)), raw, "raw", "BGR;15").resize((512, 240), Image.Resampling.BOX), frame  # the big sizes too, brought down


def original(moment, frame):
    snap, rec = names(moment)
    with tempfile.TemporaryDirectory() as d:
        os.makedirs(d + "/build/pc")
        with open(rec, "rb") as f, open(d + "/r", "wb") as g:
            g.write(f.read()[:2 * frame])
        subprocess.run([ROOT + "/build/pc/trace", EXE, PACK, "999999", "r"], cwd=d, env=dict(env, R64_SNAPSHOT_IN=snap, R64_CD="direct", R64_HW="direct", R64_MUTE="1"), capture_output=True)
        vram = Image.frombytes("RGB", (1024, 512), open(d + "/build/pc/vram.bin", "rb").read(), "raw", "RGB;15")
    return [vram.crop((x, 0, x + 512, 240)) for x in (0, 512)]


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__.split("\n\n")[1])
    shots = [(m, int(f)) for m, f in (a.split("@") for a in sys.argv[2:])]
    sheet = Image.new("RGB", (1032, 256 * len(shots)), "#303030")
    with tempfile.TemporaryDirectory() as d, concurrent.futures.ThreadPoolExecutor(2) as ares, concurrent.futures.ThreadPoolExecutor(JOBS) as pool:
        taken = []
        for i, (m, f) in enumerate(shots):
            rom(m, f, f"{d}/{i}.z64")
            taken.append(ares.submit(console, f"{d}/{i}.z64"))
        for i, (m, f) in enumerate(shots):
            ours, frame = taken[i].result()
            if not ours:
                print(f"BAD  {m}@{f}: no picture came out")
                continue
            theirs = [o for pair in pool.map(lambda g: original(m, g), range(frame - 3, frame + 5)) for o in pair]
            far, best = min(((sum(ImageStat.Stat(ImageChops.difference(ours, o)).mean) / 3 / 8.23, o) for o in theirs), key=lambda x: x[0])
            print(f"{m}@{f}: {far:.2f} steps apart")
            sheet.paste(ours, (0, i * 256 + 16))
            sheet.paste(best, (520, i * 256 + 16))
            ImageDraw.Draw(sheet).text((4, i * 256 + 2), f"{m} frame {frame}: console, original; {far:.2f}", "white")
    sheet.save(sys.argv[1])


if __name__ == "__main__":
    main()
