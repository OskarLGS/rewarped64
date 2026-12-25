"""How long would the pack be if any 8 KB of a level page could be unpacked alone? (docs/14, "Does the pack fit")

    nice python3 -I tools/packblocks.py <pack made with nodemo sounds textures> [block=8192] [room=<bytes for the pack>]

Nothing is written: it compresses every page, not a sample, and prints sizes. Two ways:
pages: each page is cut every 8 KB and each distinct block is compressed alone. One block to unpack for a missing piece.
entries: what the pack does today, each distinct entry once, but the ones longer than a block are cut. A missing piece may
then need several of them; it says how many.
For each, LZMA (the best of pack.py's settings), aPLib, and as they are; and with room=, what part could have aPLib in place
of LZMA, with the console's cost of a block (pack.py, cost). The recordings and textures stay as in the pack."""
import collections
import concurrent.futures
import importlib.util
import os
import struct
import sys

here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("pack", os.path.join(here, "pack.py"))
pack = importlib.util.module_from_spec(spec)
sys.modules["pack"] = pack
spec.loader.exec_module(pack)
PAGE = pack.PAGE


def lz(e):
    return min(len(pack.squeeze(e)[0]), len(e))


def main():
    os.cpu_count = lambda: 3  # mkasset's jobs too: this machine is shared
    data = open(sys.argv[1], "rb").read()
    options = dict(a.split("=") for a in sys.argv[2:])
    block, room = int(options.get("block", 8192)), int(options.get("room", 0))
    _, _, n_extents, n_pages, n_entries = struct.unpack_from("<4s4I", data)
    at = 20 + 16 * n_extents
    recipes = struct.unpack_from(f"<{n_pages}I", data, at)
    index = [struct.unpack_from("<II", data, at + 4 * n_pages + 8 * i) for i in range(n_entries + 1)]
    sounds = struct.unpack_from("<I", data, len(data) - 12)[0] if data[-16:-12] == b"R64O" else len(data)
    entries = [pack.unpack(data[a:b], s) if s >> 24 != pack.BLOCKS and a < sounds else None for (a, s), (b, _) in zip(index, index[1:])]
    size = lambda i: index[i][1] & 0xFFFFFF
    today = sum(index[i + 1][0] - index[i][0] for i, e in enumerate(entries) if e is not None)
    today_all = today + sum(4 + sum(struct.unpack_from("<HH", data, r)[k] * (1, 4)[k] for k in (0, 1)) for r in recipes)
    pages, apart, apart_bytes, needs, reach = {}, 0, 0, collections.Counter(), []
    glue = {}  # what a page of sound has between its recordings stays as today
    for r in recipes:
        table, n = struct.unpack_from("<HH", data, r)
        ids = struct.unpack_from(f"<{n}I", data, r + 4 + table)
        if any(entries[i] is None for i in ids):
            apart += 1
            apart_bytes += 8 + table + 4 * n
            glue.update((i, True) for i in ids if entries[i] is not None)
            continue
        page = (data[r + 4:r + 4 + table] + b"".join(entries[i] for i in ids)).ljust(PAGE, b"\0")
        if page not in pages:
            pages[page] = True
            o = table
            touched = [set() for _ in range(16)]
            for i in ids:
                for a in range(0, size(i), block):  # each cut of the entry, and the pieces it reaches
                    b = min(a + block, size(i))
                    for p in range((o + a) // 4096, (o + b - 1) // 4096 + 1):
                        touched[p].add(entries[i][a:b])
                o += size(i)
            needs.update(len(t) for t in touched if t)
            reach += [t for t in touched if t]
    print(f"{len(data)} bytes today: {n_pages} pages, {apart} of them sound or textures, {len(pages)} different ones among the rest; "
          f"entries of these {today} bytes packed, {sum(len(e) for e in entries if e is not None)} unpacked; with recipes {today_all}", flush=True)
    rest = len(data) - today_all - 4 * n_pages - 8 * n_entries  # what stays: plain files, recordings, textures, indexes, and room for the pages' own
    glue_bytes = sum(index[i + 1][0] - index[i][0] for i in glue)

    cut = {}
    for page in pages:
        for a in range(0, PAGE, block):
            b = page[a:a + block].rstrip(b"\0")
            if b:
                cut[b] = True
    whole = collections.OrderedDict()
    for i, e in enumerate(entries):
        if e is not None and i not in glue:
            for a in range(0, len(e), block):
                whole[e[a:a + block]] = True
    # indexes: for a page the numbers of its blocks and for a block its place; for the entries the recipes and the index they have today, and two bytes a cut
    for name, blocks, extra in (("pages", list(cut), 2 * (PAGE // block) * (n_pages - apart) + 4 * len(cut) + apart_bytes + 8 * (sum(e is None for e in entries) + len(glue))),
                                ("entries", list(whole), today_all - today + 4 * n_pages + 8 * n_entries + 2 * len(whole))):
        with concurrent.futures.ThreadPoolExecutor(3) as pool:
            z = list(pool.map(lz, blocks))
        print(f"{name}: LZMA done", file=sys.stderr, flush=True)
        a = [min(len(q), len(b)) for (q, _), b in zip(pack.squeeze_fast(blocks), blocks)]
        bare = sum(map(len, blocks))
        base = rest + glue_bytes + extra
        print(f"{name}: {len(blocks)} blocks, {bare} bytes; LZMA {sum(z)} ({100 * sum(z) / bare:.1f}%), pack {base + sum(z)}; "
              f"aPLib {sum(a)} ({100 * sum(a) / bare:.1f}%), pack {base + sum(a)}; as they are, pack {base + bare}", flush=True)
        ms = lambda kind, s, p: pack.cost(kind, s, p)
        n = len(blocks)
        print(f"  a block on the console (estimate), mean: LZMA {sum(ms('lzma', len(b), k) for b, k in zip(blocks, z)) / n:.1f} ms, aPLib {sum(ms('aplib', len(b), k) for b, k in zip(blocks, a)) / n:.1f} ms")
        times = {k: (ms("bare" if q == len(k) else "lzma", len(k), q), ms("bare" if w == len(k) else "aplib", len(k), w)) for k, q, w in zip(blocks, z, a)}
        if name == "entries":  # all that a piece needs
            for way in (0, 1):
                v = sorted(sum(times[k][way] for k in t) for t in reach)
                print(f"  a piece of 4 KB with {('LZMA', 'aPLib')[way]}: mean {sum(v) / len(v):.1f} ms, one in ten over {v[len(v) * 9 // 10]:.1f}, worst {v[-1]:.1f}")
        if room:
            left, quick, total, now = room - base - sum(z), 0, 0.0, {}
            order = sorted(range(n), key=lambda i: (a[i] - z[i]) / max(ms("lzma", 0, z[i]) - ms("aplib", len(blocks[i]), a[i]), 1e-6))
            for i in order:
                if a[i] - z[i] <= left:
                    left -= a[i] - z[i]
                    quick += 1
                    now[blocks[i]] = min(times[blocks[i]])
                else:
                    now[blocks[i]] = times[blocks[i]][0]
                total += now[blocks[i]]
            print(f"  in {room} bytes: " + (f"{100 * quick / n:.0f}% of the blocks with aPLib, mean {total / n:.1f} ms a block" if left >= 0 else f"does not fit, {-left} bytes over"))
            if left >= 0 and name == "entries":
                v = sorted(sum(now[k] for k in t) for t in reach)
                print(f"  and so a piece of 4 KB: mean {sum(v) / len(v):.1f} ms, one in ten over {v[len(v) * 9 // 10]:.1f}, worst {v[-1]:.1f}")
    print("entries: compressed bits that a piece of 4 KB needs:", ", ".join(f"{k}: {100 * v / sum(needs.values()):.0f}%" for k, v in sorted(needs.items())),
          f"; mean {sum(k * v for k, v in needs.items()) / sum(needs.values()):.1f}")


if __name__ == "__main__":
    main()
