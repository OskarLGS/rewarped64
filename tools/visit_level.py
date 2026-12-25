"""Send the hero to the things listed in a level, by the game's own road back to a checkpoint, and say what level code ran there.

Usage:
  python3 -I tools/visit_level.py list <level.NSF> [piece ...]      what is listed, a line for each kind of thing
  python3 -I tools/visit_level.py run <level.NSF> <snapshot> <log> [native=1|levels|check] [each=3] [frames=500] [jobs=2] [seed=1] [enter=0] [only=0,7,...] [made=1] [work=60] [snap=<file>:<frame>]
                                       [kinds=3a,14:2...] [piece ...]    visit them; the log is for tools/level_coverage.py

A thing comes to life when the camera goes by the place of its path whose row of numbers names it (properties 0x13C going
forward, 0x13B going back), so moving the hero alone is not enough. The game has a record to bring him back to after losing a
life: where he stands, the square of the level, which of its camera paths and how far along. For each visit a run of build/pc/trace
starts from the snapshot (tools/bench.sh makes them; of that level, or with enter=200 of any: it is asked for and has 200 frames to come), writes such a record with the place of the thing and calls
the game's function that goes back to it (R64_PUT). From then on the game does it all: brings the pages, makes the things of that
place and runs them, with the automatic player's buttons. docs/11, "Visiting a level".

native= is what R64_NATIVE will be: empty is the original, 1 is quick, levels compares the level code, check everything. each= at most so many visits to a kind and subtype. Pieces
are the numbers that tools/level_coverage.py files prints: only kinds whose script holds one. kinds=<kind>[:<subtype>],... in hex: only those.
seed=0: no button pressed, so the hero stays where he was put.
made=1: instead, one visit for each kind and subtype that has the pieces, where the game's own function is asked to make such a thing with
the hero as its maker: for what no list has, because another thing makes it, maybe far into a scene.
work=60: how much work each 60 frames are for the console (R64_WORK, make WORK=1), for tools/heavy.py. snap= with only=<one>: that visit stops
before the frame and writes a snapshot, and its recording beside it (.rec), for tools/bench.sh.
only= the visits of those numbers, out of a run with the same other options: to compare the ones where something new ran.
"""
import collections
import concurrent.futures
import os
import re
import shutil
import struct
import subprocess
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))  # the tools run with python -I
import autoplay  # noqa: E402
import recomp_levels as rl  # noqa: E402

RECORD, BACK, NEXT, HERO, MAKE = 0x80065DD8, 0x80030388, 0x80060AC0, 0x80060A90, 0x8001A42C  # USA


def u32(b, at):
    return struct.unpack_from("<I", b, at)[0]


def entries(path):
    """Every entry of a level file once: name -> (kind, items)."""
    out = {}
    with open(path, "rb") as f:
        data = f.read()
    for off in range(0, len(data), rl.PAGE):
        page = data[off:off + rl.PAGE]
        magic, kind, _, n = struct.unpack_from("<HHII", page)
        if magic != 0x1234 or kind == 1:
            continue
        offsets = struct.unpack_from(f"<{n + 1}I", page, 16)
        for a, b in zip(offsets, offsets[1:]):
            e = page[a:b]
            if len(e) < 16 or u32(e, 0) != 0x100FFFF:
                continue
            count = u32(e, 12)
            at = struct.unpack_from(f"<{count + 1}I", e, 16)
            out.setdefault(u32(e, 4), (u32(e, 8), [e[x:y] for x, y in zip(at, at[1:])], e))
    return out


def properties(item):
    """number -> (keys or None, rows of raw bytes, size of an element); what runtime/n_read_property.c reads."""
    out = {}
    for k in range(struct.unpack_from("<h", item, 12)[0]):
        name, at, flags, size, rows = struct.unpack_from("<HHBBH", item, 16 + 8 * k)
        at += 12
        if flags & 0x40:
            lengths = struct.unpack_from(f"<{rows}H", item, at)
            at += 2 * rows
        else:
            lengths = struct.unpack_from("<H", item, at) * rows
            at += 2
        keys = None
        if flags & 0x20:
            keys = struct.unpack_from(f"<{rows}h", item, at)
            at += 2 * rows
        at = at + 3 & ~3
        got = []
        for n in lengths:
            got.append(item[at:at + n * size])
            at += n * size
        out[name] = keys, got, size
    return out


def number(props, name, otherwise=None):
    if name not in props or not props[name][1] or not props[name][1][0]:
        return otherwise
    row, size = props[name][1][0], props[name][2]
    return int.from_bytes(row[:size], "little", signed=True)


class Thing:
    pass


def level(path):
    """The things listed in a level that some camera path brings to life, and the scripts' pieces of each kind."""
    all_of = entries(path)
    pieces = collections.defaultdict(set)  # kind -> sums
    for name, (kind, items, raw) in all_of.items():
        if kind != 11:
            continue
        raw = raw[:len(raw) & ~3]
        words = struct.unpack(f"<{len(raw) // 4}I", raw)
        lo, hi = (words[5] // 4, words[6] // 4) if words[3] > 1 else (0, 0)
        u = rl.Unit(words, lo, hi, [i + 1 for i in range(lo, hi) if words[i] == rl.MARKER])
        if len(items) > 3:
            first, states = u32(items[0], 0x10), struct.unpack(f"<{len(items[3]) // 2}H", items[3][:len(items[3]) & ~1])
            SUBTYPES[u32(items[0], 0)] = [n for n, s in enumerate(states[first:]) if s != 0xFF]
        pieces[u32(items[0], 0)].update([rl.checksum(u.words)] if u.code else [])
    things, cameras, boxes = {}, [], {}
    for name, (kind, items, _) in all_of.items():
        if kind != 7:
            continue
        head = items[0]
        first, several, listed = struct.unpack_from("<3I", head, 0x184)
        corner, size = struct.unpack_from("<3i", items[1], 0), struct.unpack_from("<3i", items[1], 12)
        boxes[name] = corner, size
        near = struct.unpack_from(f"<{min(u32(head, 0x190), 8)}I", head, 0x194)
        for k in range(listed):
            p = properties(items[first + several + k])
            t = Thing()
            t.id, t.kind, t.sub = (number(p, x, 0) for x in (0x9F, 0xA9, 0xAA))
            if 0x4B not in p:
                continue
            shift = number(p, 0x30E, 2)
            t.points = [tuple((v << shift) + c for v, c in zip(struct.unpack_from("<3h", r, i), corner))
                        for r in p[0x4B][1] for i in range(0, len(r) - 5, 6)]
            t.at, t.zone = [], name
            things[name, k] = t
        for k in range(several // 3):
            cameras.append((name, near, k, properties(items[first + 3 * k])))
    for zone, near, k, p in cameras:
        shift, corner = number(p, 0x30E, 2), boxes[zone][0]
        raw = p.get(0x4B, (None, [b""], 6))[1][0]
        points = [tuple((v << shift) + c for v, c in zip(struct.unpack_from("<3h", raw, i), corner)) for i in range(0, len(raw) - 5, 6)]
        if not points and 0x309 in p:  # a level laid out in squares, where the camera goes over the hero: no path but a row of squares
            wide, deep, _, _, column, row, x, z = struct.unpack_from("<8i", p[0x309][1][0])
            n = len(p[0x27F][1][0]) // p[0x27F][2]
            points = [(x + (column * n + i) * wide + wide // 2, 0, z + row * deep + deep // 2) for i in range(n)]
        length = len(points)
        come = collections.defaultdict(list)
        for what in (0x13C, 0x13B):
            keys, rows, _ = p.get(what, (None, [], 4))
            for key, row in zip(keys or [0] * len(rows), rows):
                for i in range(0, len(row), 4):
                    w = u32(row, i)
                    if (w & 0xFF) < len(near):
                        come[near[w & 0xFF], w >> 24].append((key, what == 0x13C))
        for who, when in come.items():
            if who not in things:
                continue
            # the places of the path where it is there; the one nearest to it, in the thing's own square if there is one
            t, there = things[who], [False] * length
            there[:] = [min(when)[1] is False] * length
            for key, appears in sorted(when):
                for i in range(max(key, 0), length):
                    there[i] = appears
            for i in range(length):
                if there[i]:
                    far = sum(abs(a - b) for a, b in zip(points[i], t.points[0]))
                    inside = all(c <= v < c + w for v, c, w in zip(t.points[0], *boxes[zone]))
                    t.at.append((not inside, far, zone, number(p, 0x173, k), i))
    return list(things.values()), pieces


ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


def visit(t, n, snapshot, native, frames, seed, enter, folder, make=None):
    """One run of the trace: its log, without the thousands of lines that a game gone astray prints."""
    start = int(re.search(r"-(\d+)\.snap$", snapshot).group(1))
    _, far, zone, path, along = min(t.at)
    x, y, z = t.points[0]
    put = [(x + 60) << 8, (y + 100) << 8, z << 8, 0, 0, 0, 0x1000, 0x1000, 0x1000, zone, path, along << 8, t.file, 1, 0xFFFFFFFF, 0]
    words = ",".join(f"{v & 0xFFFFFFFF:X}" for v in put)
    ask, first = "", start + 2
    if enter:  # any level's snapshot will do: this one is asked for as the game does, and given time to come
        ask, first = f"{first}:{NEXT:X}={t.file:X}/", first + enter
    rec = os.path.join(folder, f"{os.getpid()}-{n}.rec")
    with open(rec, "wb") as f:
        f.write(autoplay.recording(first + frames, seed * 1000 + n) if seed else b"\xFF\xFF" * (first + frames))
    env = dict(os.environ, R64_NATIVE=native, R64_HW="direct", R64_CD="direct", R64_NODRAW="1", R64_SNAPSHOT_IN=snapshot,
               R64_PUT=f"{ask}{first}:{RECORD:X}={words}/{first}:{RECORD + 0x48:X}=0*{0x300:X}/{first}:!{BACK:X}={RECORD:X}")
    trace = "build/pc/trace"
    if "work" in EXTRA:
        trace = "build/pc-work/trace"
        env.update(R64_WORK=EXTRA["work"], R64_MUTE="1", R64_NATIVE="objects")
    if "snap" in EXTRA:
        to, frame = EXTRA["snap"].rsplit(":", 1)
        env.update(R64_SNAPSHOT_OUT=os.path.abspath(to), R64_SNAPSHOT_FRAME=frame, R64_NATIVE="objects")
        shutil.copy(rec, os.path.splitext(to)[0] + ".rec")
    if make:
        env["R64_PUT"] += f"/{first + 60}:!{MAKE:X}=*{HERO:X},{make[0]:X},{make[1]:X},0,0,1"
    lines, astray = [], 0
    run = subprocess.Popen(["timeout", "1800", "nice", os.path.join(ROOT, trace), os.path.join(ROOT, "extracted/usa/SCUS_942.44"),
                            os.path.join(ROOT, "build/usa/nodemo.pack"), "999999", rec], cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    for line in run.stdout:
        line = line.decode("latin-1")
        if "unmapped address" in line:
            astray += 1
            if astray > 50000:
                run.kill()
                break
        elif re.match(r"work |snapshot |native \w+:|script interpreter|.*different$|state after|.*FATAL|.*would stop the N64: [0-9A-F]", line):
            lines.append(line)
    run.wait()
    os.remove(rec)
    ended = any(x.startswith("state") for x in lines)
    if astray:
        lines.append(f"astray: {astray} reads or writes where there is no memory\n")
    head = f"visit {n}: kind {t.kind:02X}:{t.sub} number {t.id} at {t.points[0]}, camera {zone:08X} {path} {along}, {far} away{'' if ended else ', NOT TO THE END'}\n"
    if make:
        head = head[:-1] + f"; there, one of kind {make[0]:02X}:{make[1]} made\n"
    return head + "".join(lines)


def made(things, pieces, wanted, sums, options, snapshot, log):
    """made=1: each kind and subtype whose script holds a wanted piece, made by the game's own function next to the hero, listed or not."""
    kinds = {k: subs for k, subs in SUBTYPES.items() if {sums.get(s, -1) for s in pieces.get(k, ())} & wanted and k}
    usual = next(t for t in things if t.at)
    todo = []
    for kind, subs in sorted(kinds.items()):
        near = next((t for t in things if t.kind == kind and t.at), usual)
        todo += [(near, (kind, sub)) for sub in subs]
    todo = list(enumerate(todo))
    if "only" in options:
        todo = [todo[int(n)] for n in options["only"].split(",")]
    with concurrent.futures.ThreadPoolExecutor(int(options.get("jobs", 2))) as pool, open(log, "w") as f:
        for out in pool.map(lambda v: visit(v[1][0], v[0], snapshot, options.get("native", "1"), int(options.get("frames", 500)), int(options.get("seed", 1)),
                                            int(options.get("enter", 0)), os.path.dirname(os.path.abspath(log)), v[1][1]), todo):
            f.write(out)
            f.flush()
    print(f"{len(todo)} made, log in {log}")


EXTRA = {}  # work=, snap=
SUBTYPES = {}  # kind -> the numbers its script has a beginning for


def main():
    options = dict(a.split("=", 1) for a in sys.argv[3:] if "=" in a)
    EXTRA.update({k: options[k] for k in ("work", "snap") if k in options})
    plain = [a for a in sys.argv[3:] if "=" not in a]
    things, pieces = level(sys.argv[2])
    if sys.argv[1] == "run":
        snapshot, log = os.path.abspath(plain.pop(0)), plain.pop(0)
    sums = {rl.checksum(u): n for n, u in enumerate(numbered())}
    wanted = {int(a) for a in plain}
    groups = collections.defaultdict(list)
    for t in things:
        t.file = int(os.path.basename(sys.argv[2])[1:8], 16)
        t.pieces = {sums.get(s, -1) for s in pieces.get(t.kind, ())}
        if t.kind and (not wanted or t.pieces & wanted):  # kind 0 is the hero himself
            groups[t.kind, t.sub].append(t)
    if "made" in options:
        made(things, pieces, wanted, sums, options, snapshot, log)
        return
    if sys.argv[1] == "list":
        for (kind, sub), ts in sorted(groups.items()):
            print(f"kind {kind:02X}:{sub}: {len(ts)} listed, {sum(bool(t.at) for t in ts)} on some camera path; pieces {sorted(ts[0].pieces)}")
        for kind in sorted(pieces):
            here = {sums.get(s, -1) for s in pieces[kind]}
            if here and (not wanted or here & wanted) and not any(k == kind for k, _ in groups):
                print(f"kind {kind:02X}: in no list (another thing makes it); pieces {sorted(here)}")
        return
    only = [tuple(int(x, 16) for x in a.split(":")) for a in options["kinds"].split(",")] if "kinds" in options else None
    each, visits = int(options.get("each", 3)), []
    for (kind, sub), ts in sorted(groups.items()):
        if only and (kind,) not in only and (kind, sub) not in only:
            continue
        ts = [t for t in ts if t.at]
        step = max(1, len(ts) // each)
        visits += ts[::step][:each]
    visits = list(enumerate(visits))
    if "only" in options:  # the visits with these numbers, as an earlier log has them: those worth comparing
        visits = [visits[int(n)] for n in options["only"].split(",")]
    with concurrent.futures.ThreadPoolExecutor(int(options.get("jobs", 2))) as pool, open(log, "w") as f:
        for out in pool.map(lambda v: visit(v[1], v[0], snapshot, options.get("native", "1"), int(options.get("frames", 500)),
                                            int(options.get("seed", 1)), int(options.get("enter", 0)), os.path.dirname(os.path.abspath(log))), visits):
            f.write(out)
            f.flush()
    print(f"{len(visits)} visits, log in {log}")


def numbered():
    """The pieces in the order of their numbers, as tools/level_coverage.py says them."""
    units = {}
    folder = os.path.join(os.path.dirname(os.path.abspath(sys.argv[2])), "..")
    for words, _ in rl.gool_entries(folder):
        lo, hi = (words[5] // 4, words[6] // 4) if words[3] > 1 else (0, 0)
        u = rl.Unit(words, lo, hi, [i + 1 for i in range(lo, hi) if words[i] == rl.MARKER])
        if u.code:
            units.setdefault(u.words, u)
    return list(units)


main()
