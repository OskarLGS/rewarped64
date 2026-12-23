"""Enters every level file and plays it with the automatic player twice: once with our own drawing routines writing
the game's commands, once with the scenery and the objects drawn the way the N64's second processor does it
(R64_NATIVE=objects, runtime/scene_ref.h). Says how much the last pictures differ, and fails over 1% (2% with against=0).

Usage: python -I tools/samepicture.py <trace> <exe> <image> <load function> [way=objects] [against=1] [frames=8000] [seed=1] [<level> ...]
With way=1 against=0: our routines writing commands against the game's own. Ours take none of the console's time, so the
two games drift apart; both therefore start from one snapshot, taken from the game's own at that frame, and only draw
the few pictures of the next 12. In any case, none of the drawing commands may be one that the graphics chip does not
know (what is there in place of a command when something was left half done).
(load function: as for tools/sweep.py)"""
import concurrent.futures
import glob
import os
import re
import subprocess
import sys
import tempfile

sys.path.append(os.path.dirname(os.path.abspath(__file__)))  # at the end: one of the tools has the name of a Python module
import autoplay

PICTURES = 240 * 2048  # both pictures, side by side at the top of video memory

named = dict(a.split("=") for a in sys.argv[1:] if re.match(r"(way|against|frames|seed)=", a))
trace, exe, image, load, *levels = [a for a in sys.argv[1:] if "=" not in a]
trace, exe, image = (os.path.abspath(p) for p in (trace, exe, image))
levels = levels or sorted({os.path.basename(p)[6:8] for p in glob.glob(os.path.dirname(exe) + "/S*/S00000??.NSF")})
LIMIT = 2 if named.get("against") == "0" else 1  # per cent. Some things move with a clock finer than the pictures
recording = autoplay.recording(int(named.get("frames", 8000)), int(named.get("seed", 1)))


def play(level, how, snapshot=None, frames=12, **more):
    with tempfile.TemporaryDirectory() as folder:
        os.makedirs(folder + "/build/pc")  # where the trace leaves the video memory
        with open(folder + "/auto.rec", "wb") as f:
            f.write(recording if not snapshot or more else recording + recording[-2:] * frames)
        env = dict(os.environ, R64_NATIVE=how, **more)
        if more or not snapshot:
            env["R64_POKE"] = f"{load},5,{level},1"
        else:
            env["R64_SNAPSHOT_IN"] = snapshot
        if how == "0":
            del env["R64_NATIVE"]  # the game's own routines
        run = subprocess.run([trace, exe, image, "999999", "auto.rec"], cwd=folder, capture_output=True, env=env)
        if run.returncode or b"state after" not in run.stdout:
            return None
        if b"commands it does not know" in run.stdout:
            print(f"{level}  R64_NATIVE={how}: drawing commands that do not exist")
            return None
        with open(folder + "/build/pc/vram.bin", "rb") as f:
            return f.read(PICTURES)


def different(a, b):
    if not a or not b:
        return 100.0
    return 200 * sum(a[i:i + 2] != b[i:i + 2] for i in range(0, PICTURES, 2)) / PICTURES


def compare(level):
    if named.get("against") == "0":
        with tempfile.TemporaryDirectory() as folder:
            snapshot = folder + "/snap"
            play(level, "0", snapshot, R64_NODRAW="1", R64_SNAPSHOT_OUT=snapshot, R64_SNAPSHOT_FRAME=str(len(recording) // 2 - 1))
            if not os.path.exists(snapshot):
                return level, 100.0
            for frames in 12, 8, 5:  # once the game's own is late with a picture nothing is where it was in ours: before that
                a, b = play(level, "0", snapshot, frames), play(level, named.get("way", "1"), snapshot, frames)
                if different(a, b) <= LIMIT:
                    break
    else:
        a, b = play(level, "1"), play(level, named.get("way", "objects"))
    return level, different(a, b)


with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
    results = sorted(pool.map(compare, levels), key=lambda r: -r[1])
for level, share in results:
    print(f"{level}  {share:.2f}% of the pixels differ")
bad = [level for level, share in results if share > LIMIT]
sys.exit(f"too different: {' '.join(bad)}" if bad or not results else 0)
