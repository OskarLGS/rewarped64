"""Take the code that saves and loads through made-up memory cards, ours beside the original. Nobody saves in the recordings.

Usage:
  python3 -I tools/visit_card.py <usa|eur|jpn> <trace> <executable> <image or pack> [log=<file>] [at=900] [jobs=4]

For each card a run of build/pc*/trace starts the game and, between two pictures (R64_PUT), calls the functions of the extra code
file that make the record of the games, look for them, write them and format the card, with a step of the errand (card_step) every
other picture, as the game does. The cards: a new one, one of ours, ours spoiled in several ways, other games' files with one
to three icons or with nonsense in their head, a full one and one that is not formatted. With R64_NATIVE=check every
function is compared at each call; what comes out is how many places were called and which differ. docs/11, "Saving and loading".
"""
import concurrent.futures
import os
import re
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import otherdisc  # noqa: E402

BETWEEN, EXTRA = 0x80012CBC, 0x8006EB2C
MADE, FREED, STEP, LOOKED, WRITE, FORMAT, SPOILED = 0x800716A0, 0x8007170C, 0x8006F9B8, 0x800714AC, 0x800717D8, 0x800718D0, 0x80071974
EVERY = 3  # pictures between two calls: each has to be over before the next
SECTOR, BLOCK = 128, 8192


def entry(card, block, state, size=0, next_=0xFFFF, name=b""):
    e = bytearray(SECTOR)
    e[0] = state
    struct.pack_into("<I", e, 4, size)
    struct.pack_into("<H", e, 8, next_)
    e[10:10 + len(name)] = name
    for x in e[:127]:
        e[127] ^= x
    card[block * SECTOR:(block + 1) * SECTOR] = e


def empty():
    card = bytearray(16 * BLOCK)
    card[0:2] = b"MC"
    card[127] = 0x0E
    for b in range(1, 16):
        entry(card, b, 0xA0)
    for s in range(16, 36):
        card[s * SECTOR:s * SECTOR + 4] = b"\xff\xff\xff\xff"
    return card


def other(card, block, name, head, blocks=1, size=None):
    """A file of another game: its first bytes are head."""
    for k in range(blocks):
        entry(card, block + k, 0x51 if k == 0 else 0x53 if k == blocks - 1 else 0x52, (blocks * BLOCK if size is None else size) if k == 0 else 0,
              block + k if k < blocks - 1 else 0xFFFF, name if k == 0 else b"")
    card[block * BLOCK:block * BLOCK + len(head)] = head


def head(icons, slots, title):
    return b"SC" + bytes([0x10 + icons & 0xFF, slots]) + title


def cards(ours):
    """(name, the card) of each case; ours: a card with a file of ours, or None before there is one."""
    yield "new", empty()
    c = empty()
    c[0:2] = b"\xff\xff"
    yield "not formatted", c
    c = empty()
    wide = "ＡＢ　ｃ９！．".encode("shift_jis")
    other(c, 1, b"BXXXXS-00001ONE", head(1, 1, wide))
    other(c, 2, b"BXXXXS-00002TWO", head(2, 3, b"plain letters, and more than fit in one of the lines" + bytes(9)), 3)
    other(c, 5, b"BXXXXS-00003SIX", head(3, 1, wide * 4 + b"\x81\xa0\x82\x60"))
    other(c, 6, b"BXXXXS-00004BAD", head(0xF3, 9, b"nonsense"))
    other(c, 7, b"BXXXXS-00005CUT", head(1, 1, wide), size=64)
    yield "others", c
    c = empty()
    for b in range(1, 16):
        other(c, b, b"BXXXXS-%05dALL" % b, head(1 + b % 3, 1, wide))
    yield "full", c
    if ours is None:
        return
    yield "ours", bytearray(ours)
    first = next(b for b in range(1, 16) if ours[b * SECTOR] == 0x51)
    for name, at in (("ours, head spoiled", 2), ("ours, a byte of a game", BLOCK // 2), ("ours, its mark", 4 * SECTOR), ("ours, icons that are not", 3)):
        c = bytearray(ours)
        c[first * BLOCK + at] ^= 0x15
        yield name, c
    c = bytearray(ours)
    entry(c, first, 0x51, 10 * SECTOR, 0xFFFF, bytes(ours[first * SECTOR + 10:first * SECTOR + 30]))
    yield "ours, cut short", c
    c = bytearray(ours)
    name = bytes(ours[first * SECTOR + 10:first * SECTOR + 30])
    for k, b in enumerate(b for b in range(1, 16) if b != first):  # with others before and after, and a second of ours
        if k < 3:
            other(c, b, name[:12] + b"9%dA" % (8 - k) if k == 1 else b"AXXXXS-%05dA" % k, bytes(ours[first * BLOCK:(first + 1) * BLOCK]) if k == 1 else head(1, 1, wide))
    yield "ours twice", c


def main():
    args = [a for a in sys.argv[1:] if "=" not in a]
    opt = dict(a.split("=", 1) for a in sys.argv[1:] if "=" in a)
    region, trace, exe, image = args
    there = lambda a: a  # noqa: E731
    if region != "usa":
        al = otherdisc.Alignment(os.path.join(ROOT, "extracted/usa/SCUS_942.44"), exe)
        there = lambda a: al.find(a)[0]  # noqa: E731
    at, folder = int(opt.get("at", 900)), tempfile.mkdtemp()

    def calls(errands):
        f, out = at, []
        for what, steps in errands:
            for a in [what] + [STEP] * steps:
                out.append(f"{f}:!{there(a):X}")
                f += EVERY
        return "/".join(out), f

    todo, last = calls([(MADE, 60), (LOOKED, 60), (WRITE, 60), (LOOKED, 60), (WRITE, 60), (FORMAT, 30), (SPOILED, 60), (WRITE, 40), (FREED, 0)])
    short, end = calls([(MADE, 60), (LOOKED, 60), (WRITE, 60)])

    def run(n, name, card, native, put, until):
        path = os.path.join(folder, f"{n}.mcd")
        with open(path, "wb") as f:
            f.write(card)
        rec = os.path.join(folder, f"{n}.rec")
        with open(rec, "wb") as f:
            f.write(b"\xff\xff" * (until + 30))
        env = dict(os.environ, R64_NATIVE=native, R64_CARD=path, R64_PUT=put, R64_BETWEEN=f"{there(BETWEEN):X}", R64_NODRAW="1", R64_MUTE="1", R64_HW="direct", R64_CD="direct")
        out = subprocess.run(["timeout", "900", "nice", trace, exe, image, "999999", rec], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace").stdout
        with open(path, "rb") as f:
            return name, out, f.read()

    _, out, ours = run("first", "", empty(), "", short, end)
    if not any(ours[b * SECTOR] == 0x51 for b in range(1, 16)):
        print(out[-1500:])
        sys.exit("the original wrote no file: nothing to compare with")
    called, bad, all_ = {}, 0, []
    with concurrent.futures.ThreadPoolExecutor(int(opt.get("jobs", 4))) as pool:
        for name, out, _ in pool.map(lambda c: run(c[0], c[1][0], c[1][1], "check", todo, last), enumerate(cards(ours))):
            all_.append(f"== {name}\n{out}")
            k = 0
            for m in re.finditer(r"^native (\w+): (\d+) calls, \d+ left to the original, (?:not compared, )?(\d+) different, level piece \w+ place (\w+)", out, re.M):
                called[m[4]] = called.get(m[4], 0) + int(m[2])
                k += int(m[3])
            bad += k
            print(f"{name}: {k} different" + "".join("\n  " + x for x in re.findall(r"^.*(?:differs|not over|did not come|stopped|fatal).*$", out, re.M)[:4]))
    print(f"{region}: {len(called)} places of level code called {sum(called.values())} times, {bad} different")
    if "log" in opt:
        with open(opt["log"], "w", encoding="utf-8") as f:
            f.write("\n".join(all_))
    sys.exit(bad > 0)


main()
