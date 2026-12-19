"""Bytes per entry type inside the normal pages, and a native-code check on GOOL entries.

Usage: python -I tools/entrystat.py <dir with extracted files>
"""
import collections
import glob
import os
import struct
import sys

PAGE = 0x10000
JR_RA = struct.pack("<I", 0x03E00008)
# Names as used by the community tools (CrashEdit); unverified against the game code.
NAMES = {1: "animation", 2: "model", 3: "scenery", 4: "sort list", 5: "texture", 7: "zone",
         11: "GOOL code", 12: "sound", 13: "music", 14: "instruments", 15: "collision",
         19: "demo", 20: "palettes", 21: "speech"}

size = collections.Counter()
count = collections.Counter()
seen = set()
gool_with_native = set()

for path in sorted(glob.glob(os.path.join(sys.argv[1], "**", "*.NSF"), recursive=True)):
    with open(path, "rb") as f:
        data = f.read()
    for off in range(0, len(data), PAGE):
        page = data[off:off + PAGE]
        magic, kind, _, n = struct.unpack_from("<HHII", page)
        if magic != 0x1234 or kind != 0:
            continue
        offsets = struct.unpack_from(f"<{n + 1}I", page, 16)
        for a, b in zip(offsets, offsets[1:]):
            entry = page[a:b]
            emagic, eid, etype = struct.unpack_from("<III", entry)
            if emagic != 0x100FFFF or (eid, len(entry)) in seen:
                continue
            seen.add((eid, len(entry)))  # same entry repeated across levels counts once
            size[etype] += len(entry)
            count[etype] += 1
            if etype == 11 and entry.count(JR_RA) and any(
                    entry.find(JR_RA, i) % 4 == 0 for i in range(0, len(entry), 4) if entry[i:i + 4] == JR_RA):
                gool_with_native.add(eid)

print(f"{'type':4} {'name':12} {'entries':>8} {'MB':>7}")
for t in sorted(size, key=size.get, reverse=True):
    print(f"{t:4d} {NAMES.get(t, '?'):12} {count[t]:8d} {size[t] / 1e6:7.1f}")
print(f"unique entries total: {sum(size.values()) / 1e6:.1f} MB")
print(f"GOOL entries containing an aligned 'jr ra' (possible native MIPS): {len(gool_with_native)} of {count[11]}")
