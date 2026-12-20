"""Enters every level file and plays it with the automatic player twice: once with our own drawing routines writing
the game's commands, once with the scenery and the objects drawn the way the N64's second processor does it
(R64_NATIVE=objects, runtime/scene_ref.h). Says how much the last pictures differ, and fails over 1%.

Usage: python -I tools/samepicture.py <trace> <exe> <image> <load function> [way=objects] [frames=8000] [seed=1] [<level> ...]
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

named = dict(a.split("=") for a in sys.argv[1:] if re.match(r"(way|frames|seed)=", a))
trace, exe, image, load, *levels = [a for a in sys.argv[1:] if "=" not in a]
trace, exe, image = (os.path.abspath(p) for p in (trace, exe, image))
levels = levels or sorted({os.path.basename(p)[6:8] for p in glob.glob(os.path.dirname(exe) + "/S*/S00000??.NSF")})
recording = autoplay.recording(int(named.get("frames", 8000)), int(named.get("seed", 1)))


def play(level, how):
    with tempfile.TemporaryDirectory() as folder:
        os.makedirs(folder + "/build/pc")  # where the trace leaves the video memory
        with open(folder + "/auto.rec", "wb") as f:
            f.write(recording)
        run = subprocess.run([trace, exe, image, "999999", "auto.rec"], cwd=folder, capture_output=True,
                             env=dict(os.environ, R64_NATIVE=how, R64_POKE=f"{load},5,{level},1"))
        if run.returncode or b"state after" not in run.stdout:
            return None
        with open(folder + "/build/pc/vram.bin", "rb") as f:
            return f.read(PICTURES)


def compare(level):
    a, b = play(level, "1"), play(level, named.get("way", "objects"))
    if not a or not b:
        return level, 100.0
    return level, 200 * sum(a[i:i + 2] != b[i:i + 2] for i in range(0, PICTURES, 2)) / PICTURES


with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
    results = sorted(pool.map(compare, levels), key=lambda r: -r[1])
for level, share in results:
    print(f"{level}  {share:.2f}% of the pixels differ")
bad = [level for level, share in results if share > 1]
sys.exit(f"too different: {' '.join(bad)}" if bad or not results else 0)
