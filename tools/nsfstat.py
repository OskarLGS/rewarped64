"""Size budget of the level files: 64 KB pages by type, duplicates and compressibility.

Usage: python -I tools/nsfstat.py <dir with extracted files>
"""
import collections
import glob
import hashlib
import os
import struct
import sys
import zlib

PAGE = 0x10000
TYPES = {0: "normal", 1: "texture", 2: "sound(old)", 3: "sound", 4: "wavebank", 5: "speech"}

raw = collections.Counter()      # bytes per type, all pages
unique = collections.Counter()   # bytes per type, identical pages counted once
packed = collections.Counter()   # zlib -9 of the unique pages
seen = set()
bad = 0

paths = sorted(glob.glob(os.path.join(sys.argv[1], "**", "*.NSF"), recursive=True))
for path in paths:
    with open(path, "rb") as f:
        data = f.read()
    for off in range(0, len(data), PAGE):
        page = data[off:off + PAGE]
        magic, kind = struct.unpack_from("<HH", page)
        if magic != 0x1234:
            bad += 1
            continue
        name = TYPES.get(kind, f"type{kind}")
        raw[name] += len(page)
        digest = hashlib.md5(page).digest()
        if digest not in seen:
            seen.add(digest)
            unique[name] += len(page)
            packed[name] += len(zlib.compress(page, 9))

print(f"{len(paths)} NSF files, {bad} pages without 0x1234 magic")
print(f"{'type':12} {'raw MB':>8} {'unique MB':>10} {'zlib MB':>8}")
for name in sorted(raw, key=raw.get, reverse=True):
    print(f"{name:12} {raw[name] / 1e6:8.1f} {unique[name] / 1e6:10.1f} {packed[name] / 1e6:8.1f}")
print(f"{'TOTAL':12} {sum(raw.values()) / 1e6:8.1f} {sum(unique.values()) / 1e6:10.1f} {sum(packed.values()) / 1e6:8.1f}")
