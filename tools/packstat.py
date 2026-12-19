"""How small the level files can get without changing what the game reads.

The game asks for 64 KB pages. Most pages are a small table and a row of entries, and the
same entry sits in the pages of several levels. This measures a store that keeps every
distinct entry once, compressed on its own, and rebuilds a page from its entries when asked.

Usage: python -I tools/packstat.py <dir with extracted files>
"""
import collections
import glob
import hashlib
import lzma
import os
import struct
import sys
import zlib

PAGE = 0x10000
KINDS = {0: "normal", 1: "texture", 3: "sound", 4: "wavebank", 5: "speech"}
LZ = [{"id": lzma.FILTER_LZMA1, "preset": 9, "dict_size": 1 << 16}]  # a window the console can afford


def lz(b):
    return len(lzma.compress(b, format=lzma.FORMAT_RAW, filters=LZ))


def parts(page):
    """Table, entries and what is left after the last entry; None if the page is not laid out like that."""
    magic, kind, _, n = struct.unpack_from("<HHII", page)
    if magic != 0x1234 or kind == 1 or not 0 < n < 4096:
        return None
    offs = struct.unpack_from(f"<{n + 1}I", page, 16)
    if offs[0] != 16 + 4 * (n + 1) or any(a > b for a, b in zip(offs, offs[1:])) or offs[-1] > PAGE:
        return None
    return page[:offs[0]], [page[a:b] for a, b in zip(offs, offs[1:])], page[offs[-1]:]


pages = {}
for path in sorted(glob.glob(os.path.join(sys.argv[1], "**", "*.NSF"), recursive=True)):
    data = open(path, "rb").read()
    for off in range(0, len(data), PAGE):
        page = data[off:off + PAGE]
        pages.setdefault(hashlib.md5(page).digest(), page)

rows = collections.defaultdict(lambda: [0] * 7)  # pages, bytes, entry bytes, zlib, lzma, tail bytes, tails not zero
whole = {}
entries = {}
for page in pages.values():
    kind = KINDS.get(struct.unpack_from("<H", page, 2)[0], "other")
    r = rows[kind]
    r[0] += 1
    r[1] += PAGE
    p = parts(page)
    if p is None:  # kept whole
        body = page.rstrip(b"\0")
        r[2] += len(body); r[3] += len(zlib.compress(body, 9)); r[4] += lz(body)
        continue
    head, es, tail = p
    r[3] += len(head) + 3 * len(es); r[4] += len(head) + 3 * len(es)  # the table, and a reference per entry
    r[5] += len(tail); r[6] += bool(tail.strip(b"\0"))
    for e in es:
        d = hashlib.md5(e).digest()
        if d not in entries:
            entries[d] = 1
            r[2] += len(e); r[3] += len(zlib.compress(e, 9)); r[4] += lz(e)

print(f"{'pages':10} {'count':>6} {'MB':>7} {'content':>8} {'zlib':>7} {'lzma':>7} {'tail MB':>8} {'tails not zero':>15}")
tot = [0] * 7
for kind, r in sorted(rows.items(), key=lambda kv: -kv[1][1]):
    print(f"{kind:10} {r[0]:6} {r[1] / 1e6:7.1f} {r[2] / 1e6:8.1f} {r[3] / 1e6:7.1f} {r[4] / 1e6:7.1f} {r[5] / 1e6:8.1f} {r[6]:15}")
    tot = [a + b for a, b in zip(tot, r)]
print(f"{'TOTAL':10} {tot[0]:6} {tot[1] / 1e6:7.1f} {tot[2] / 1e6:8.1f} {tot[3] / 1e6:7.1f} {tot[4] / 1e6:7.1f} {tot[5] / 1e6:8.1f} {tot[6]:15}")
