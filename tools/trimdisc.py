"""Writes a copy of a disc image with only the game in it.

Usage: python -I tools/trimdisc.py <image>.bin <trimmed>.bin

The discs carry things the game never reads: a demo of another game and a large padding
file. On every disc looked at they sit after the game's own files, so the image is simply
cut where the game ends. Sector numbers do not change, so the game finds everything where
it expects it; the directory still lists the dropped files, and reading them gives zeros.

ponytail: cut, not repacked. Repacking by file (and by entry inside the level files, see the
README) is what a 64 MB cartridge needs; a cut is enough to fit the ROM's file system.
"""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # the tools run with python -I
import isols  # noqa: E402

GAME = re.compile(r"^(S[0-9A-F]/|SYSTEM\.CNF$|S[CL][UEP][SM]_\d+\.\d+$|PAPX_\d+\.\d+$)")  # level folders, boot file, executable


def main():
    with open(sys.argv[1], "rb") as f:
        pvd, _ = isols.read_sector(f, 16)
        assert pvd[1:6] == b"CD001", "not an ISO9660 Mode 2 image"
        root_lba, root_size = struct.unpack_from("<I4xI", pvd, 156 + 2)
        files = []
        isols.walk(f, root_lba, root_size, "", files)
        keep = [(lba, size) for name, lba, size, _ in files if GAME.match(name)]
        drop = [(name, lba, size) for name, lba, size, _ in files if not GAME.match(name)]
        end = max(lba + (size + 2047) // 2048 for lba, size in keep)
        stay = [x for x in drop if x[1] < end]  # other files among the game's own (the Japanese disc has some): kept
        drop = [x for x in drop if x[1] >= end]
        with open(sys.argv[2], "wb") as o:
            f.seek(0)
            left = end * isols.SECTOR
            while left:
                chunk = f.read(min(left, 1 << 24))
                o.write(chunk)
                left -= len(chunk)
    print(f"kept {len(keep)} files in {end} sectors ({end * isols.SECTOR / 1e6:.1f} MB); "
          f"dropped {len(drop)} files ({sum(s for _, _, s in drop) / 1e6:.1f} MB) and everything after sector {end}"
          + (f"; {len(stay)} other files lie among the game's and stay" if stay else ""))


if __name__ == "__main__":
    main()
