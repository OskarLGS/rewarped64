"""Level code in the N64's cartridge: where each piece goes in memory, and the file with all of them (docs/06, "Code from level files").

    python -I tools/levelcode.py place <pieces.txt> <use.txt> <room in KB> <level_places.h> <objects>...
    python -I tools/levelcode.py bind <pieces.txt> <level_places.h> <program.elf> <levels.bin> <objects>...

The pieces (tools/recomp_levels.py, "cartridge") are compiled for an address, and there is no room for all, so they share
one stretch of memory. "place" gives each its place in it: the ones that run in the same level (n64/level_use.txt; and,
with less weight, the ones that are in the same level file) must not overlap, or as little as can be. "bind", once the
program is linked, links each piece to its place and to what it calls in the program, and writes them one after another.
Among the objects are those of the functions written by hand (rt_l_*.o, runtime/level_natives.txt): each piece takes with
it a copy of the ones it calls, so they are in memory when it is.
"""
import collections
import os
import random
import re
import subprocess
import sys
import tempfile

GRAIN, SPARE = 256, 512  # places are multiples of the first; the second is for the small functions a piece may share


def tool(name, *args):
    done = subprocess.run([f"mips64-elf-{name}", *args], capture_output=True, text=True)
    if done.returncode:
        raise SystemExit(f"levelcode.py: {name} {' '.join(args)}\n{done.stderr[-2000:]}")
    return done.stdout


def read_pieces(path):
    with open(path) as f:
        return [(p[1], set(p[3:])) for p in map(str.split, f)]


def by_hand(objects):
    return [o for o in objects if os.path.basename(o).startswith("rt_l_")]


def owners(objects, n):
    """The object that has each piece."""
    of = [""] * n
    for o in objects:
        for m in re.finditer(r"^\.text\.g_(\d+)\s", tool("size", "-A", o), re.M):
            of[int(m[1])] = o
    assert all(of), "a piece is in none of the objects"
    return of


def sizes(objects, n):
    """How much each piece takes with what it calls of ours: linked, but not for any place yet."""
    size = []
    with tempfile.TemporaryDirectory() as tmp:
        whole = os.path.join(tmp, "piece.o")
        for k, o in enumerate(owners(objects, n)):
            tool("ld", "-EB", "-r", "--gc-sections", "-e", f"g_{k}", "-o", whole, o, *by_hand(objects))
            parts = re.findall(r"^\.(?:text|rodata|data|sdata|bss|sbss)\S*\s+(\d+)", tool("size", "-A", whole), re.M)
            size.append(sum(int(p) + 32 for p in parts if int(p)))
    return [-(-(s + SPARE) // GRAIN) * GRAIN for s in size]


def weights(pieces, use):
    """How bad it is that two of them overlap: in each level, the instructions of the one that runs less."""
    index = {s: n for n, (s, _) in enumerate(pieces)}
    runs = collections.defaultdict(dict)
    with open(use) as f:
        for line in f:
            p = line.split()
            if p and p[0][0] != "#":
                runs[p[0]] = {index[s]: int(c) for s, c in (x.split(":") for x in p[1:]) if s in index}
    weight = collections.Counter()
    for level in set(runs) | {v for _, files in pieces for v in files}:
        here = {n for n, (_, files) in enumerate(pieces) if level in files} | set(runs[level])
        for a in here:
            for b in here:
                if a < b:
                    weight[a, b] += 1 + min(runs[level].get(a, 0), runs[level].get(b, 0))
    return weight


def place(size, weight, room, seed):
    chance, at = random.Random(seed), {}

    def clash(i, p):
        return sum(weight[min(i, j), max(i, j)] for j, q in at.items() if j != i and q < p + size[i] and p < q + size[j])

    def best(i):  # next to another, before or after, or at either end
        tries = {0, room - size[i]} | {at[j] + size[j] for j in at if j != i} | {at[j] - size[i] for j in at if j != i}
        return min((clash(i, p), chance.random(), p) for p in sorted(tries) if 0 <= p <= room - size[i])[2]
    order = sorted(range(len(size)), key=lambda i: -size[i] * chance.uniform(0.6, 1.4))
    for i in order:
        at[i] = best(i)
    for _ in range(40):
        chance.shuffle(order)
        for i in order:
            at[i] = best(i)
    return sum(clash(i, at[i]) for i in at) // 2, seed, at


def main():
    pieces = read_pieces(sys.argv[2])
    if sys.argv[1] == "place":
        use, room, out, objects = sys.argv[3], int(sys.argv[4]) * 1024, sys.argv[5], sys.argv[6:]
        size = sizes(objects, len(pieces))
        assert max(size) <= room, f"the biggest piece takes {max(size)} bytes"
        cost, _, at = min((place(size, weights(pieces, use), room, seed) for seed in range(12)), key=lambda x: x[:2])
        lines, where = [f"/* Written by tools/levelcode.py. */\n#define LEVEL_ROOM {room}"], 0
        for n in range(len(pieces)):
            lines.append(f"#define PLACE_{n} {at[n]}")
        lines.append("#define LEVEL_PLACES \\")
        for n in range(len(pieces)):
            lines.append(f"    {{ {at[n]}, {size[n]}, {where} }},{' ' + chr(92) if n + 1 < len(pieces) else ''}")
            where += size[n]
        with open(out, "w", newline="\n") as f:
            f.write("\n".join(lines) + "\n")
        print(f"{len(pieces)} pieces, {sum(size)} bytes in the cartridge, {room} of memory; instructions of a level that cannot have both: {cost}")
        return
    places, elf, out, objects = sys.argv[3], sys.argv[4], sys.argv[5], sys.argv[6:]
    with open(places) as f:
        spots = [tuple(map(int, m)) for m in re.findall(r"\{ (\d+), (\d+), (\d+) \}", f.read())]
    of = owners(objects, len(pieces))
    room = int(re.search(r"^(\w+) \w level_room$", tool("nm", elf), re.M)[1][-8:], 16)
    with open(out + ".new", "wb") as f, tempfile.TemporaryDirectory() as tmp:
        script, piece, image = (os.path.join(tmp, x) for x in ("piece.ld", "piece.elf", "piece.bin"))
        for n, (at, size, where) in enumerate(spots):
            with open(script, "w") as s:
                s.write(f"SECTIONS {{ .piece 0x{0xFFFFFFFF00000000 | room + at:X} : {{ *(.text.g_{n}) *(.text .text.* .rodata .rodata.* .data .data.* .sdata* .bss .bss.* .sbss*) }} /DISCARD/ : {{ *(*) }} }}\n")
            tool("ld", "-EB", "--gc-sections", "-e", f"g_{n}", "-T", script, "-R", elf, "-o", piece, of[n], *by_hand(objects))
            lost = re.findall(r"^\s+[wv] (\S+)", tool("nm", piece), re.M)
            assert not lost, f"piece {n} would call address 0 for {lost}: not in the program"
            tool("objcopy", "-O", "binary", "-j", ".piece", piece, image)
            with open(image, "rb") as i:
                data = i.read()
            assert f.tell() == where and len(data) <= size, f"piece {n}: {len(data)} bytes in {size}"
            f.write(data.ljust(size, b"\0"))
    os.replace(out + ".new", out)


if __name__ == "__main__":
    main()
