"""The console's picture beside the original's, at moments of the levels, all in one sheet.

Usage: python3 tools/look.py <out.png> <moment>@<frame> ...      python3 tools/look.py sheet.png 10@6200 03:9000@9250

A moment is as in tools/bench.sh, which makes its snapshot (run it first); the frame is one after it. Left, a ROM in ares (ARES; it
needs a display, or WINDOW=1); right, the PC's trace over the same recording, whose graphics chip draws what the PSX's would: the
nearest of the pictures of some frames around, because the two do not show a frame at the same instant. Prints the mean
difference, in steps of 31, and the three places that differ most (squares of 64 by 32 dots: how much, and the square's corner, across
and down): what is wrong in a small thing hardly moves the mean. The sheet shows the game: it stays on this machine. Each pair is kept
too, in full size, in a folder named as the sheet. Wants N64_INST and ARES, here or in build/tools.env.
REGION=eur or jpn: another disc. PACK: the pack for the ROM, if not that disc's short one (ares passes no messages on, pictures among
them, from a cartridge over some 64 MB, snapshot included).
WINDOW=1: a photograph of ares's window (xvfb-run, ffmpeg) and not the picture in the console's memory: what the screen's chip does to the edges is only there.
COUNT, STEP: so many pictures of each moment, every so many frames.
EXTRA: the build's options, as in tools/bench.sh. MAKE: more words for make (BUILD_DIR=../build/other). JOBS: processes at a time (all the processors).
ROMS=<folder>: keep what was built there, and use what is there. SETTINGS: ares's, as Nintendo64/ExpansionPak=false.
"""
import os
import sys
sys.path[:] = [p for p in sys.path if os.path.abspath(p or ".") != os.path.dirname(os.path.abspath(__file__))]  # our dis.py is not Python's
import concurrent.futures  # noqa: E402
import re  # noqa: E402
import shutil  # noqa: E402
import subprocess  # noqa: E402
import tempfile  # noqa: E402
import time  # noqa: E402
from PIL import Image, ImageChops, ImageDraw, ImageStat  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
get = os.environ.get
REGION = get("REGION", "usa")
exe, pack = {"usa": ("SCUS_942.44", "cart.pack"), "eur": ("SCES_014.20", "es-cart.pack"), "jpn": ("SCPS_100.73", "cart.pack")}[REGION]
own, LINES = "" if REGION == "usa" else REGION + "/", 256 if REGION == "eur" else 240
BENCH, EXE, PACK = f"{ROOT}/build/bench/{own}", f"{ROOT}/extracted/{REGION}/{exe}", os.path.abspath(get("PACK", f"{ROOT}/build/{REGION}/{pack}"))
TRACE = f"{ROOT}/build/pc{'-' + REGION if own else ''}/trace"
JOBS, COUNT, STEP, WINDOW = int(get("JOBS", os.cpu_count())), int(get("COUNT", 1)), int(get("STEP", 150)), get("WINDOW")
# where the picture is in the window of 1,280 by 960 with its bars, on a screen of 1,400 by 1,040 (a PAL console leaves black above and below, and ares cuts some dots at its sides)
SHOWN = (61, 79, 1327, 934) if REGION == "eur" else (72, 24, 1322, 986)
env = dict(os.environ)
if os.path.exists(ROOT + "/build/tools.env"):
    env.update(l.split("=", 1) for l in subprocess.run(["sh", "-c", ". build/tools.env; env"], cwd=ROOT, capture_output=True, text=True).stdout.splitlines() if re.match(r"(N64_INST|ARES)=", l))
env["PATH"] = env["N64_INST"] + "/bin:" + env["PATH"]


def names(moment):
    level, _, start = moment.partition(":")
    name = f"{level}-{start or (14820 if level == 'play' else 6000)}"
    rec = BENCH + name + ".rec"  # of a moment made by tools/heavy.py
    return BENCH + name + ".snap", ROOT + "/build/level1s.rec" if level == "play" else rec if os.path.exists(rec) else BENCH + "auto.rec"


def rom(moment, frame, to):
    snap, rec = names(moment)
    if not os.path.exists(snap):
        sys.exit(f"no snapshot of {moment}: tools/bench.sh {moment}")
    extra = f"{get('EXTRA', '')} -DDUMP_COUNT={COUNT} -DDUMP_STEP={STEP}" + (" -DDUMP_HOLD=700" if WINDOW else "")
    done = subprocess.run(["make", "-C", "n64", f"-j{JOBS}", "REGION=" + REGION] + ([f"BUILD_DIR=../build/n64{REGION}"] if own else []) + get("MAKE", "").split()
                          + ["SNAPSHOT=" + snap, "REC=" + rec, "IMAGE=" + PACK, f"SHOT={frame}", "EXTRA=" + extra], cwd=ROOT, env=env, capture_output=True, text=True)
    if done.returncode:
        sys.exit(done.stderr[-2000:])
    shutil.move(ROOT + "/n64/rewarped64.z64", to)


def console(path):
    """The pictures that come out: [(frame, picture)]"""
    if WINDOW and not env.get("IN_WINDOW"):  # each in a screen of its own
        with tempfile.TemporaryDirectory() as d:
            subprocess.run(["xvfb-run", "-a", "-s", "-screen 0 1400x1040x24", sys.executable, os.path.abspath(__file__), "photograph", path, d], env=dict(env, IN_WINDOW="1"))
            return [(int(n[:-4]), Image.open(f"{d}/{n}").convert("RGB")) for n in sorted(os.listdir(d), key=lambda n: int(n[:-4]))]
    got, rows, frame, options = [], [], 0, ["Input/Defocus=Block"] + get("SETTINGS", "").split()
    if WINDOW:
        options += ["Video/WindowWidth=1280", "Video/WindowHeight=960"]
    began = time.time()
    with subprocess.Popen([env["ARES"]] + [w for o in options for w in ("--setting", o)] + [path], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, errors="replace", env=env) as p:
        for line in p.stdout:
            if line.startswith("dump picture"):
                frame = int(line.split()[-1])
            elif line.startswith("held"):
                time.sleep(0.25)
                got.append((frame, None))
                subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "x11grab", "-draw_mouse", "0", "-video_size", "1400x1040", "-i", env["DISPLAY"], "-frames:v", "1", f"{sys.argv[3]}/{frame}.png"])
            elif line.startswith("px "):
                rows.append(line[3:].strip())
            elif rows:
                raw = b"".join((int(r[k:k + 4], 16) >> 1).to_bytes(2, "little") for r in rows for k in range(0, len(r), 4))
                got.append((frame, Image.frombytes("RGB", (len(rows[0]) // 4, len(rows)), raw, "raw", "BGR;15")))
                rows = []
            if len(got) == COUNT or "CPU EXCEPTION" in line or line.startswith("FATAL") or time.time() - began > 900:
                if len(got) < COUNT:
                    print("BAD ", os.path.basename(path), line.strip(), flush=True)
                break
        p.kill()
    return got


def original(moment, frames):
    """What the original shows around each of those frames: [(frame, picture)]"""
    snap, rec = names(moment)
    last = max(frames) + 14
    with tempfile.TemporaryDirectory() as d:
        with open(rec, "rb") as f, open(d + "/r", "wb") as g:
            g.write(f.read()[:2 * last])
        os.makedirs(d + "/build/pc")
        subprocess.run([TRACE, EXE, PACK, "999999", "r"], cwd=d, env=dict(env, R64_SNAPSHOT_IN=snap, R64_CD="direct", R64_HW="direct", R64_MUTE="1", R64_SHOWN=f"{d}/shown,{min(frames) - 11},{last}"), capture_output=True)
        with open(d + "/shown", "rb") as f:
            raw = f.read()
    at, got = 0, []
    while at < len(raw):
        end = raw.index(b"\n", at)
        _, n, lines = raw[at:end].split()
        long = 1024 * int(lines)
        if any(abs(int(n) - f) < 12 for f in frames):
            got.append((int(n), Image.frombytes("RGB", (512, int(lines)), raw[end + 1:end + 1 + long], "raw", "RGB;15")))
        at = end + 1 + long
    return got


def apart(a, b):
    return sum(ImageStat.Stat(ImageChops.difference(a, b)).mean) / 3 / 8.23


def pairs(moment, path, folder):
    """What the console and the original show of a moment, side by side; the numbers are printed. Keeps each pair in the folder and returns their names."""
    ours, made = console(path), []
    if not get("ROMS"):
        os.remove(path)
    theirs = original(moment, [f for f, _ in ours]) if ours else []
    for frame, big in ours:
        if WINDOW:
            big = big.crop(SHOWN).resize((640, 2 * LINES), Image.Resampling.BOX)
        small = big.resize((512, LINES), Image.Resampling.BOX)  # the big sizes too, brought down
        far, when, best = min(((apart(small, o), n, o) for n, o in theirs if abs(n - frame) < 12), key=lambda x: x[0], default=(99, 0, small))
        worst = sorted(((apart(small.crop(c), best.crop(c)), c[:2]) for c in ((x, y, x + 64, y + 32) for x in range(0, 512, 64) for y in range(0, LINES - 31, 16))), reverse=True)[:3]
        text = f"{moment} frame {frame}: {far:.2f} steps apart; " + ", ".join(f"{w:.1f} at {x} {y}" for w, (x, y) in worst)
        print(text, flush=True)
        pair = Image.new("RGB", (1288, 2 * LINES + 16), "#303030")
        pair.paste(big.resize((640, 2 * LINES)), (0, 16))
        pair.paste(best.resize((640, 2 * LINES), Image.Resampling.NEAREST), (648, 16))
        ImageDraw.Draw(pair).text((4, 2), f"{REGION} {text}; console, original ({when})", "white")
        made.append(f"{folder}/{moment.replace(':', '-')}-{frame}.png")
        pair.save(made[-1])
    return made


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__.split("\n\n")[1])
    if sys.argv[1] == "photograph":
        return console(sys.argv[2])
    shots = [(m, int(f)) for m, f in (a.split("@") for a in sys.argv[2:])]
    folder = sys.argv[1].rsplit(".", 1)[0]
    os.makedirs(folder, exist_ok=True)
    with tempfile.TemporaryDirectory() as d, concurrent.futures.ThreadPoolExecutor(min(2, JOBS)) as ares:
        roms, taken = get("ROMS", d), []
        os.makedirs(roms, exist_ok=True)
        for m, f in shots:
            path = f"{roms}/{REGION}-{m.replace(':', '-')}-{f}.z64"
            while len([t for t in taken if not t.done()]) > 3:  # they are 64 MB each
                time.sleep(1)
            if not os.path.exists(path):
                rom(m, f, path)
            taken.append(ares.submit(pairs, m, path, folder))
        made = [name for t in taken for name in t.result()]
    sheet = Image.new("RGB", (1288, (LINES + 8) * ((len(made) + 1) // 2)), "#303030")
    for i, name in enumerate(made):
        sheet.paste(Image.open(name).resize((644, LINES + 8)), (i % 2 * 644, i // 2 * (LINES + 8)))
    sheet.save(sys.argv[1])


if __name__ == "__main__":
    main()
