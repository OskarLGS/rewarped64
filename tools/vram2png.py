"""Turn a video memory dump (1024x512, 15-bit pixels) into a PNG.

Usage: python -I tools/vram2png.py <vram.bin> <out.png> [x y width height]

Without a rectangle the whole video memory is written, which shows the
textures and palettes next to the picture.
"""
import struct
import sys
import zlib

W, H = 1024, 512


def main():
    with open(sys.argv[1], "rb") as f:
        pixels = struct.unpack(f"<{W * H}H", f.read(W * H * 2))
    x0, y0, w, h = (int(a) for a in sys.argv[3:7]) if len(sys.argv) >= 7 else (0, 0, W, H)
    rows = bytearray()
    for y in range(y0, y0 + h):
        rows.append(0)  # PNG filter type: none
        for x in range(x0, x0 + w):
            p = pixels[(y % H) * W + x % W]
            # 5 bits per channel, red in the low bits; widen to 8
            rows += bytes(((p >> s) & 31) * 255 // 31 for s in (0, 5, 10))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    with open(sys.argv[2], "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b""))


if __name__ == "__main__":
    main()
