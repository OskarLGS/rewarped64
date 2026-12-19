"""Decode an .ecm disc image back to a raw .bin.

Usage: python -I tools/unecm.py <in.bin.ecm> <out.bin>

ponytail: EDC/ECC bytes are left as zeros instead of being regenerated. Our tools
and emulators only read the user data, so layout is all that matters. If a
bit-exact image is ever needed, use the real `unecm`.
"""
import sys

SYNC = b"\x00" + b"\xff" * 10 + b"\x00"


def main():
    with open(sys.argv[1], "rb") as f:
        src = f.read()
    assert src[:4] == b"ECM\x00", "not an ECM file"
    pos = 4
    with open(sys.argv[2], "wb") as out:
        while True:
            c = src[pos]; pos += 1
            kind, num, bits = c & 3, (c >> 2) & 0x1F, 5
            while c & 0x80:
                c = src[pos]; pos += 1
                num |= (c & 0x7F) << bits
                bits += 7
            if num == 0xFFFFFFFF:
                break
            num += 1
            if kind == 0:  # raw bytes
                out.write(src[pos:pos + num]); pos += num
            elif kind == 1:  # Mode 1: address(3) + data(2048)
                for _ in range(num):
                    out.write(SYNC + src[pos:pos + 3] + b"\x01" + src[pos + 3:pos + 0x803] + bytes(288))
                    pos += 0x803
            elif kind == 2:  # Mode 2 Form 1: subheader(4) + data(2048)
                for _ in range(num):
                    out.write(src[pos:pos + 4] + src[pos:pos + 0x804] + bytes(280))
                    pos += 0x804
            else:  # Mode 2 Form 2: subheader(4) + data(2324)
                for _ in range(num):
                    out.write(src[pos:pos + 4] + src[pos:pos + 0x918] + bytes(4))
                    pos += 0x918


if __name__ == "__main__":
    main()
