"""List the ISO9660 file tree of a raw PSX disc image (2352-byte sectors, Mode 2).

Usage: python -I tools/isols.py <image.bin>
"""
import struct
import sys

SECTOR = 2352
DATA_OFFSET = 24  # sync(12) + header(4) + subheader(8), Mode 2 Form 1


def read_sector(f, lba):
    f.seek(lba * SECTOR)
    raw = f.read(SECTOR)
    return raw[DATA_OFFSET:DATA_OFFSET + 2048], raw[18]  # data, submode byte


def walk(f, lba, size, path, out):
    data = b"".join(read_sector(f, lba + i)[0] for i in range((size + 2047) // 2048))
    pos = 0
    while pos < len(data):
        rec_len = data[pos]
        if rec_len == 0:  # records never span sectors: skip to the next one
            pos = (pos // 2048 + 1) * 2048
            continue
        ext_lba, ext_size = struct.unpack_from("<I4xI", data, pos + 2)
        flags = data[pos + 25]
        name_len = data[pos + 32]
        name = data[pos + 33:pos + 33 + name_len]
        pos += rec_len
        if name in (b"\x00", b"\x01"):
            continue
        full = path + name.decode("ascii").split(";")[0]
        if flags & 2:
            walk(f, ext_lba, ext_size, full + "/", out)
        else:
            form2 = bool(read_sector(f, ext_lba)[1] & 0x20)
            out.append((full, ext_lba, ext_size, form2))


def main():
    with open(sys.argv[1], "rb") as f:
        pvd, _ = read_sector(f, 16)
        assert pvd[1:6] == b"CD001", "not an ISO9660 Mode 2 image"
        root_lba, root_size = struct.unpack_from("<I4xI", pvd, 156 + 2)
        files = []
        walk(f, root_lba, root_size, "", files)
        f.seek(0, 2)
        total_sectors = f.tell() // SECTOR
    files.sort(key=lambda x: x[1])
    form1 = sum(s for _, _, s, x in files if not x)
    form2 = sum(s for _, _, s, x in files if x)
    for name, lba, size, x in files:
        print(f"{lba:7d} {size:10d} {'XA ' if x else '   '}{name}")
    if len(sys.argv) > 2:  # extract form 1 files into the given directory
        import os
        with open(sys.argv[1], "rb") as f:
            for name, lba, size, x in files:
                if x:
                    continue
                dst = os.path.join(sys.argv[2], name)
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                with open(dst, "wb") as o:
                    for i in range((size + 2047) // 2048):
                        o.write(read_sector(f, lba + i)[0])
                    o.truncate(size)
    print(f"\nfiles: {len(files)}  sectors in image: {total_sectors}")
    print(f"data (form 1): {form1 / 1e6:.1f} MB   streamed XA/STR (form 2): {form2 / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
