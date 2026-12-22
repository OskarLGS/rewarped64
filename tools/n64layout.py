"""Says whether the functions named in n64/code.ld ended where it wants them in the instruction cache,
and the variables named in n64/data.ld in the data cache.

Usage: mips64-elf-nm -S -n build/n64/rewarped64.elf > symbols.txt
       python -I tools/n64layout.py symbols.txt

The linker says nothing about a name that does not exist (renamed, or inlined by the compiler),
nor when a group grows until it goes over the shared functions. This does, and fails.

A program placed by n64/code_usa.ld (the third game's, unless LAYOUT=hand) has no such groups: there only the data is
looked at here, and `tools/cachetrace/layout.py check` says whether the functions are in their places."""
import os
import re
import sys

CACHE, SHARED = 0x4000, 0x1800  # its size; where the shared functions end (code.ld)

here = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, "..", "n64", "code.ld"), encoding="utf-8") as f:
    script = f.read()
# a line that says so names what one of the games has and the others do not: not asked for
script = re.sub(r"^.*/\* not in every game.*$", "", script, flags=re.M)
script = re.sub(r"/\*.*?\*/", "", script, flags=re.S)
groups = [re.findall(r"\.text\.([\w.]+)", g) for g in re.split(r"\. = ALIGN\([^;]*;", script)[1:]]
with open(sys.argv[1]) as f:
    symbols = [(int(p[0][-8:], 16), int(p[1], 16), p[3]) for p in map(str.split, f) if len(p) == 4 and p[2] in "tT"]
with open(sys.argv[1]) as f:
    where = {p[-1]: int(p[0][-8:], 16) for p in map(str.split, f) if p}
if where["guest_code"] < where["block_slow"]:  # there it is the first of all (docs/06, "Placed from what really happens")
    print("the functions are placed by n64/code_usa.ld")
    groups = []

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
# the data: all within one turn of its cache, small variables first, leaving the end for the stack
DATA, STACK = 0x2000, 0x200
with open(os.path.join(here, "..", "n64", "data.ld"), encoding="utf-8") as f:
    names = re.findall(r"\.bss\.(\w+)", re.sub(r"/\*.*?\*/", "", f.read(), flags=re.S))
with open(sys.argv[1]) as f:
    data = [(int(p[0][-8:], 16), int(p[1], 16), re.sub(r"\.\d+$", "", p[3])) for p in map(str.split, f) if len(p) == 4 and p[2] in "bB"]
start = min(a for a, _, name in data if name == names[0]) & -DATA
found = {name: a + size - start for a, size, name in data if name in names and start <= a < start + DATA}
missing = [name for name in names if name not in found]
print(f"data: {start:08X}, {max(found.values())} bytes with the small variables, {DATA - STACK - max(found.values())} to spare" + (f"; NOT THERE: {' '.join(missing)}" if missing else ""))
bad += bool(missing) or max(found.values()) > DATA - STACK
sys.exit(f"{bad} things wrong" if bad else 0)
