"""Says whether the functions named in n64/code.ld ended where it wants them in the instruction cache.

Usage: mips64-elf-nm -S -n build/n64/rewarped64.elf > symbols.txt
       python -I tools/n64layout.py symbols.txt

The linker says nothing about a name that does not exist (renamed, or inlined by the compiler),
nor when a group grows until it goes over the shared functions. This does, and fails."""
import os
import re
import sys

CACHE, SHARED = 0x4000, 0x1800  # its size; where the shared functions end (code.ld)

here = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, "..", "n64", "code.ld"), encoding="utf-8") as f:
    script = re.sub(r"/\*.*?\*/", "", f.read(), flags=re.S)
groups = [re.findall(r"\.text\.([\w.]+)", g) for g in re.split(r"\. = ALIGN\([^;]*;", script)[1:]]
with open(sys.argv[1]) as f:
    symbols = [(int(p[0][-8:], 16), int(p[1], 16), p[3]) for p in map(str.split, f) if len(p) == 4 and p[2] in "tT"]

bad, at = 0, 0
for n, names in enumerate(groups):
    # the groups come in order, each in one piece, so a name is looked for from where the last one ended
    first = min(a for a, _, name in symbols if name in names and a >= at)
    if n:
        bad += first % CACHE != SHARED
    end = first
    for a, size, name in symbols:
        if first <= a < first + CACHE and name in names and a - end < 0x100:
            end = a + size
    inside = {name for a, _, name in symbols if first <= a < end}
    missing = [name for name in names if name not in inside]
    room = first - first % CACHE + (CACHE + 0x400 if n else SHARED)
    print(f"group {n}: {first:08X}-{end:08X}, {end - first} bytes, {room - end} to spare" + (f"; NOT THERE: {' '.join(missing)}" if missing else ""))
    bad += bool(missing) or end > room
    at = end
sys.exit(f"{bad} things wrong" if bad else 0)
