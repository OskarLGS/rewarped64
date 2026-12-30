"""Writes n64/code_usa.ld, the order of the third game's program on the N64 (docs/06, "Placed from what really happens").

    python -I tools/cachetrace/layout.py pieces <map> > pieces.txt     what place.cpp asks for
    python -I tools/cachetrace/layout.py order <map> <answer of place> > n64/code_usa.ld
    python -I tools/cachetrace/layout.py refill <map> [another file with places [and more: only what is in one of these too, orders or what misses.py prints]] > n64/code_usa.ld   the same places, the holes filled again (functions have gone)
    python -I tools/cachetrace/layout.py check <map>                   after building: did they end where that file says?

<map> is the linker's: build/n64/rewarped64.map. It must be of the ROM the lists of runs were made with.

A function that ran goes at the line of the cache place.cpp chose for it. They are put one after the other, each time the
one whose line comes next, and what is left between two is filled with functions that did not run, or hardly.
If one of them grows, what follows would slip off its line; n64/Makefile then moves it all to the next turn of the cache, up
to three times (16 KB each). So a change costs a little memory before it costs time. `check` says how many slipped, and
tools/cachetrace/again.sh does all of this from the beginning.
"""
import re
import sys

LINE, CACHE, START = 32, 0x4000, 0x400  # START: where the program begins; the linker counts from there


def pieces(path):
    """Every piece of the program the linker placed: address, size, section, file."""
    with open(path, encoding="utf-8") as f:
        text = f.read()
    text = text[text.index("__text_start = ."):]
    end = int(re.search(r"0x([0-9a-f]{8})\s+__text_end = \.", text)[1], 16)
    found = {(int(m[2], 16), int(m[3], 16), m[1], m[4]) for m in re.finditer(r"^ (\S+)\s+0x([0-9a-f]{8})\s+0x([0-9a-f]+) (\S.*)$", text, re.M)}
    return sorted(p for p in found if 0x80000000 + START <= p[0] < end and p[1] and not p[2].startswith("*"))


def name(piece):
    """The piece as the linker script asks for it."""
    lib = re.search(r"([^/]+\.a)\((.*)\)$", piece[3])
    return f"*{lib[1]}:{lib[2]}({piece[2]})" if lib else f"*{piece[3].split('/')[-1]}({piece[2]})"


def order(path, answer, script="n64/code_usa.ld", *others):
    every = [p for p in pieces(path) if ".boot" not in p[2]]
    if answer:
        with open(answer) as f:
            place = {int(a, 16) | 0x80000000: int(line) * LINE for a, line in map(str.split, f)}
    else:  # what the last order said, by name
        with open(script, encoding="utf-8") as f:
            asked = {n: (int(a, 16) + START) % CACHE for a, n in re.findall(r"^AT\((\w+)\) (\S.*)$", f.read(), re.M)}
        place = {p[0]: asked[name(p)] for p in every if name(p) in asked}
    if others:  # where there are not enough functions to fill the holes: those with a place here and none in these do it too
        known = set()
        for path in others:  # an order like this one, or what misses.py prints: its functions, the busiest first
            with open(path, encoding="utf-8") as f:
                text = f.read()
            known.update(re.findall(r"^AT\(\w+\) (\S.*)$", text, re.M) or re.findall(r"^(\w+)[.\w]* +[\d.]+ ", text, re.M))
        place = {p[0]: place[p[0]] for p in every if p[0] in place and (name(p) in known or p[2].split(".")[2:3] and p[2].split(".")[2] in known)}
    ran = [p for p in every if p[0] in place]
    rest = sorted((p for p in every if p[0] not in place and p[2] != ".text"), key=lambda p: -p[1])
    up = lambda n: -(-n // LINE) * LINE  # noqa: E731
    at = up(every[0][0] - 0x80000000)
    print("/* Made by tools/cachetrace/layout.py: do not edit. AT(n): n64/Makefile says what it becomes. */")
    print("guest_code = .; /* where translated code may be, from here on: guest_vector, n64/mem.S */")
    while ran:
        p = min(ran, key=lambda p: ((place[p[0]] - at) % CACHE, -p[1]))
        ran.remove(p)
        gap, i = (place[p[0]] - at) % CACHE, 0
        while gap and i < len(rest):
            if up(rest[i][1]) <= gap:
                gap -= up(rest[i][1])
                print(name(rest.pop(i)))
            else:
                i += 1
        if gap > 1024 and not answer:  # nothing left to fill it with: the last ones, all for the same line, would cost a turn each
            print(name(p))
            at += up(p[1])
            continue
        at += (place[p[0]] - at) % CACHE
        print(f"AT(0x{at - START:X}) {name(p)}")
        at += up(p[1])
    print("*recomp.o(.text .text.*)\n*recomp_p*.o(.text .text.*)\n*recomp_module.o(.text .text.*)\n*test_memory.o(.text .text.*)")
    print("*rt_n_*.o(.text .text.*)") # the functions by hand nobody asked for: a read with nothing behind is only served in what lies before guest_code_words
    print("guest_code_words = ABSOLUTE((. - guest_code) / 4);")


def check(path, script):
    where = {}
    for p in pieces(path):
        where.setdefault(name(p), []).append(p[0])
    with open(script, encoding="utf-8") as f:
        asked = re.findall(r"^AT\((\w+)\) (\S.*)$", f.read(), re.M)
    gone = [n for _, n in asked if n not in where]
    slipped = [n for a, n in asked if n in where and all((w - START - int(a, 16)) % CACHE for w in where[n])]
    print(f"{len(asked)} functions with a place: {len(slipped)} somewhere else, {len(gone)} not in this program")
    return len(slipped) + len(gone) > len(asked) // 10


if __name__ == "__main__":
    if sys.argv[1] == "pieces":
        for piece in pieces(sys.argv[2]):
            print(f"{piece[0] & 0x7FFFFF:x} {piece[1]:x}")
        with open(sys.argv[2], encoding="utf-8") as f:  # the level code of the moment (n64/levels.c): it has its places already
            for m in re.finditer(r"^ \.bss\.level_room\s+0x([0-9a-f]{8})\s+0x([0-9a-f]+)", f.read(), re.M):
                print(f"{int(m[1], 16) & 0x7FFFFF:x} {int(m[2], 16):x} 1")
    elif sys.argv[1] == "order":
        order(sys.argv[2], sys.argv[3])
    elif sys.argv[1] == "refill":
        order(sys.argv[2], None, *sys.argv[3:])
    else:
        sys.exit("make the order again: docs/06" if check(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "n64/code_usa.ld") else 0)
