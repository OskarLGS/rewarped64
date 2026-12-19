"""Decode an .ecm disc image back to the raw .bin it was made from, bit for bit.

Usage: python -I tools/unecm.py <in.bin.ecm> <out.bin>

An .ecm file is a disc image with the redundant bytes of every sector taken out: the
error detection code (EDC) and the error correction codes (ECC), which can be computed
again from the data. This puts them back, and checks the result against the checksum
the file carries at its end. Slow (pure Python: minutes per disc), run once per image.
"""
import sys

SYNC = b"\x00" + b"\xff" * 10 + b"\x00"

# Error detection: a 32-bit CRC with the polynomial the CD-ROM standard chose.
EDC = []
for i in range(256):
    e = i
    for _ in range(8):
        e = (e >> 1) ^ (0xD8018001 if e & 1 else 0)
    EDC.append(e)
# Error correction: arithmetic in a field of 256 elements. F doubles a value, B undoes "v ^ F[v]".
F = [(i << 1) ^ (0x11D if i & 0x80 else 0) for i in range(256)]
B = [0] * 256
for i in range(256):
    B[i ^ F[i]] = i


def edc(data, e=0):
    for b in data:
        e = (e >> 8) ^ EDC[(e ^ b) & 0xFF]
    return e


def parity(src, major_count, minor_count, major_mult, minor_inc):
    """One of the two interleaved Reed-Solomon codes: each parity byte pair protects a
    diagonal (or column) of the sector."""
    size = major_count * minor_count
    out = bytearray(2 * major_count)
    for major in range(major_count):
        index = (major >> 1) * major_mult + (major & 1)
        a = b = 0
        for _ in range(minor_count):
            t = src[index]
            index += minor_inc
            if index >= size:
                index -= size
            a = F[a ^ t]
            b ^= t
        a = B[F[a] ^ b]
        out[major] = a
        out[major + major_count] = a ^ b
    return bytes(out)


def ecc(sector):
    """sector: the 2,064 bytes from the address to the end of the EDC. Returns P then Q (276 bytes)."""
    p = parity(sector, 86, 24, 2, 86)
    return p + parity(sector + p, 52, 43, 86, 88)


def main():
    with open(sys.argv[1], "rb") as f:
        src = f.read()
    assert src[:4] == b"ECM\x00", "not an ECM file"
    pos, check = 4, 0
    with open(sys.argv[2], "wb") as out:
        def put(data):
            nonlocal check
            check = edc(data, check)
            out.write(data)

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
            if kind == 0:  # bytes kept as they were
                put(src[pos:pos + num]); pos += num
            elif kind == 1:  # Mode 1: address(3) + data(2048) kept
                for _ in range(num):
                    head = SYNC + src[pos:pos + 3] + b"\x01" + src[pos + 3:pos + 0x803]
                    head += edc(head).to_bytes(4, "little") + bytes(8)
                    put(head + ecc(head[12:]))
                    pos += 0x803
            elif kind == 2:  # Mode 2 Form 1: subheader(4) + data(2048) kept; the address counts as zeros
                for _ in range(num):
                    body = src[pos:pos + 4] + src[pos:pos + 0x804]
                    body += edc(body).to_bytes(4, "little")
                    put(body + ecc(bytes(4) + body))
                    pos += 0x804
            else:  # Mode 2 Form 2: subheader(4) + data(2324) kept; no error correction in these
                for _ in range(num):
                    body = src[pos:pos + 4] + src[pos:pos + 0x918]
                    put(body + edc(body).to_bytes(4, "little"))
                    pos += 0x918
    want = int.from_bytes(src[pos:pos + 4], "little")
    print("checksum of the whole image matches" if want == check else f"CHECKSUM MISMATCH: file says {want:08X}, got {check:08X}")
    sys.exit(want != check)


if __name__ == "__main__":
    main()
