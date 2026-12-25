"""Is every place where a call of ours comes back on the list of places where ours can be entered?

Usage: python -I tools/comesback.py [build/<disc>/recomp_ways.c]      from the repo's folder

A function in parts (runtime/parts.h) that is entered at a place it does not know leaves the rest to the original, and the
N64 has none: the interpreter does it. This puts each file of runtime/n_*.c and l_*.c through the compiler's
preprocessor, as the N64 has it, and compares the places after the calls (and the other cases) of each function with its
line of natives.txt or level_natives.txt. It also names whoever hands the rest over on purpose. With the table of ways
in of the N64's build, the functions called by name that nobody has written for it.
"""
import glob
import re
import subprocess
import sys

EXTRA_CODE = 0x8006EB2C  # where the extra code file's piece is, always


def listed():
    places = {}
    for name in ("runtime/natives.txt", "runtime/level_natives.txt"):
        for line in open(name, encoding="utf-8"):
            part = line.split("#")[0].split()
            if "parts" not in part:
                continue
            after = part[part.index("parts") + 1:]
            after = [a for a in after[:after.index("drops") if "drops" in after else None] if a != "falls"]
            if "level" in name:
                part, after = [0, 0, part[1]], [f"{EXTRA_CODE + int(a, 16):08X}" for a in after]
            places.setdefault(part[2], set()).update(after)
    return places


def main():
    places, seen, called, bad = listed(), set(), set(), 0
    for path in sorted(glob.glob("runtime/[nl]_*.c")):
        text = subprocess.run(["gcc", "-E", "-P", "-DR64_SMALL", "-Iruntime", path], capture_output=True, text=True, check=True).stdout
        called |= set(re.findall(r"recomp_call\(0x(8[0-9A-F]{7})", text))
        for m in re.finditer(r"^\s*uint32_t (\w+)\(uint32_t pc\)\s*\{", text, re.M):
            if m[1] not in places:
                continue
            end, depth = m.end(), 1
            while depth:
                depth += {"{": 1, "}": -1}.get(text[end], 0)
                end += 1
            body = text[m.end():end]
            seen.add(m[1])
            missing = set(re.findall(r"case 0x(8[0-9A-F]{7})u?\s*:", body)) - places[m[1]]
            on_purpose = re.findall(r"leave_it\((?!pc\))[^)]*\)", body)
            if missing or on_purpose:
                bad += 1
                print(f"{path}: {m[1]}:", *sorted(missing), *on_purpose)
    for name in sorted(set(places) - seen):
        bad += 1
        print(f"{name}: is on a list and was not found")
    print(f"{len(seen)} functions in parts, {sum(map(len, places.values()))} places: {bad} with something missing or left")
    if len(sys.argv) > 1:
        nobody = set(re.findall(r"uint32_t f_(8[0-9A-F]{7})\(uint32_t pc\) \{ return way_none", open(sys.argv[1], encoding="utf-8").read()))
        print("called by name, and not in the N64's build:", *sorted(called & nobody))
    return bad > 0


if __name__ == "__main__":
    sys.exit(main())
