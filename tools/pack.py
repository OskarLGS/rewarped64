"""Packs a disc image into a small file the programs can read in place of the image.

Usage: python -I tools/pack.py <image>.bin <out>.pack [nodemo]

nodemo also closes the hidden way into the other game's demo, whose files are left out anyway.

What goes in: the game's own files only (the demo of another game and the padding are left
out: reading them gives zeros). Level files are not stored as files. The game reads them as
64 KB pages; a page is a small table followed by entries, and the same entry sits in the
pages of several levels. The pack keeps each distinct entry once, compressed (LZMA, 64 KB
window), and a recipe per page: its table and which entries follow. runtime/pack.c rebuilds
a page when one of its sectors is asked for. Nothing the game reads changes: before it
finishes, this script rebuilds every sector from the pack and compares it with the image
(with nodemo: the image with that one number changed).

Layout (little-endian words): "R64P", sectors on the disc, extents, pages, entries; then
  extents: first sector, sectors, kind (0 plain, 1 pages), where (byte offset / first page)
  pages:   byte offset of the recipe: table length, entry count, the table, entry numbers
  entries: byte offset, unpacked length (packed length = distance to the next offset;
           equal lengths mean it is stored as it is)
"""
import hashlib
import lzma
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # the tools run with python -I
import isols  # noqa: E402
from trimdisc import GAME  # noqa: E402

PAGE = 0x10000
FILTERS = [{"id": lzma.FILTER_LZMA1, "dict_size": PAGE, "lc": 3, "lp": 0, "pb": 2, "preset": 9}]


def parts(page):
    """Table and entries of a page; a page not laid out like that is one entry with no table."""
    magic, kind, _, n = struct.unpack_from("<HHII", page)
    if magic == 0x1234 and kind != 1 and 0 < n < 4096:
        offs = struct.unpack_from(f"<{n + 1}I", page, 16)
        if offs[0] == 16 + 4 * (n + 1) and all(a <= b for a, b in zip(offs, offs[1:])) and offs[-1] <= PAGE \
                and not page[offs[-1]:].strip(b"\0"):
            return page[:offs[0]], [page[a:b] for a, b in zip(offs, offs[1:])]
    return b"", [page.rstrip(b"\0")]


def unpack(blob, size):
    return blob if len(blob) == size else lzma.decompress(blob, lzma.FORMAT_RAW, filters=FILTERS)[:size]


# The title screen's script counts the buttons of a secret sequence: "if the count is 8 and this
# button is pressed, add the line that starts the demo". These are the four instructions of that
# question; the count never reaches 15.
QUESTION = struct.pack("<4I", 0x04808B03, 0x3427C010, 0x1A081080, 0x3427C00D)
NEVER = struct.pack("<I", 0x0480FB03) + QUESTION[4:]


def main():
    f = open(sys.argv[1], "rb")
    changed = {}

    def sector(s):
        return changed[s] if s in changed else isols.read_sector(f, s)[0]
    pvd, _ = isols.read_sector(f, 16)
    assert pvd[1:6] == b"CD001", "not an ISO9660 Mode 2 image"
    f.seek(0, 2)
    disc_sectors = f.tell() // isols.SECTOR
    files = []
    isols.walk(f, *struct.unpack_from("<I4xI", pvd, 156 + 2), "", files)
    game = [(name, lba, (size + 2047) // 2048) for name, lba, size, _ in files if GAME.match(name)]
    end = max(lba + n for _, lba, n in game)
    levels = sorted((lba, n) for name, lba, n in game if name.endswith(".NSF"))
    assert all(n % 32 == 0 for _, n in levels)

    if sys.argv[3:] == ["nodemo"]:
        title = b"".join(sector(lba + i) for name, lba, n in game if name.endswith("S000003C.NSF") for i in range(n))
        lba = next(lba for name, lba, _ in game if name.endswith("S000003C.NSF"))
        assert title.count(QUESTION) == 1, "the hidden way in is not where it was on the discs known"
        at = title.index(QUESTION)
        title = title.replace(QUESTION, NEVER)
        for i in range(at // 2048, (at + 15) // 2048 + 1):
            changed[lba + i] = title[i * 2048:(i + 1) * 2048]
    extents, plain, recipes, blobs, sizes, known = [], bytearray(), [], [], [], {}
    at = 0
    for lba, n in levels + [(end, 0)]:
        run = []  # plain sectors before this level file, runs of zeros left out
        for s in range(at, lba + 1):
            d = sector(s) if s < lba else b""
            if d.strip(b"\0"):
                run.append(d)
            elif run:
                extents.append((s - len(run), len(run), 0, len(plain)))
                plain += b"".join(run)
                run = []
        if n:
            extents.append((lba, n, 1, len(recipes)))
            for p in range(n // 32):
                page = b"".join(sector(lba + p * 32 + i) for i in range(32))
                table, es = parts(page)
                ids = []
                for e in es:
                    key = hashlib.md5(e).digest()
                    if key not in known:
                        known[key] = len(blobs)
                        z = lzma.compress(e, lzma.FORMAT_RAW, filters=FILTERS)
                        blobs.append(z if len(z) < len(e) else e)
                        sizes.append(len(e))
                    ids.append(known[key])
                recipes.append(struct.pack("<HH", len(table), len(ids)) + table + struct.pack(f"<{len(ids)}I", *ids))
        at = lba + n

    head = 20 + 16 * len(extents) + 4 * len(recipes) + 8 * (len(blobs) + 1)
    out = bytearray(struct.pack("<4s4I", b"R64P", disc_sectors, len(extents), len(recipes), len(blobs)))
    pos = head
    for first, n, kind, where in extents:
        out += struct.pack("<4I", first, n, kind, where if kind else head + where)
    pos += len(plain)
    for r in recipes:
        out += struct.pack("<I", pos)
        pos += len(r)
    for z, size in zip(blobs + [b""], sizes + [0]):
        out += struct.pack("<II", pos, size)
        pos += len(z)
    out += plain + b"".join(recipes) + b"".join(blobs)
    assert len(out) == pos

    # Proof: every sector below the game's end, rebuilt from the pack alone, against the image.
    cache = {}
    for first, n, kind, where in extents:
        for i in range(n):
            if kind == 0:
                got = plain[where + i * 2048:where + (i + 1) * 2048]
            else:
                p = where + i // 32
                if p not in cache:
                    cache.clear()
                    tl, ne = struct.unpack_from("<HH", recipes[p])
                    ids = struct.unpack_from(f"<{ne}I", recipes[p], 4 + tl)
                    cache[p] = (recipes[p][4:4 + tl] + b"".join(unpack(blobs[k], sizes[k]) for k in ids)).ljust(PAGE, b"\0")
                got = cache[p][(i % 32) * 2048:(i % 32 + 1) * 2048]
            assert got == sector(first + i), f"sector {first + i} differs"
    covered = set(s for first, n, _, _ in extents for s in range(first, first + n))
    assert all(not sector(s).strip(b"\0") for s in range(end) if s not in covered)
    with open(sys.argv[2], "wb") as o:
        o.write(out)
    print(f"{len(out) / 1e6:.1f} MB: {len(plain) / 1e6:.1f} plain, {len(recipes)} pages as {sum(map(len, recipes)) / 1e6:.1f} of recipes "
          f"and {len(blobs)} entries in {sum(map(len, blobs)) / 1e6:.1f} (unpacked {sum(sizes) / 1e6:.1f}); every sector checked")


if __name__ == "__main__":
    main()
