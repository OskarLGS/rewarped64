"""The project's logo as the N64's start-up screen wants it (docs/06).

python -I tools/splash.py assets/logo.png <out> <width> <height>

Reads a PNG (8 bits a channel, RGBA, not interlaced: what the logo is), cuts away the empty border,
shrinks it to fit and puts it on black. Out: 16-bit pixels, red in the high bits, high byte first."""
import struct, sys, zlib


def read_png(data):
    assert data[:8] == b"\x89PNG\r\n\x1a\n", "not a PNG"
    at, packed = 8, b""
    while at < len(data):
        n, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + n]
        if kind == b"IHDR":
            w, h, depth, colour, _, _, interlaced = struct.unpack(">IIBBBBB", body)
            assert (depth, colour, interlaced) == (8, 6, 0), "only RGBA, 8 bits a channel, not interlaced"
        elif kind == b"IDAT":
            packed += body
        at += n + 12
    raw, rows, before, step = zlib.decompress(packed), [], bytearray(w * 4), w * 4
    for y in range(h):
        how, row = raw[y * (step + 1)], bytearray(raw[y * (step + 1) + 1:(y + 1) * (step + 1)])
        for i in range(step):  # each byte was stored as the difference with a guess made from its neighbours
            left, up, corner = row[i - 4] if i >= 4 else 0, before[i], before[i - 4] if i >= 4 else 0
            if how == 4:
                p = left + up - corner
                guess = min((left, up, corner), key=lambda v: abs(p - v))
            else:
                guess = (0, left, up, (left + up) // 2)[how]
            row[i] = (row[i] + guess) & 255
        rows.append(row)
        before = row
    return w, h, rows


def shrink(w, h, rows, out_w, out_h):
    """Average of the pixels under each new one, on black. Returns rows of (r, g, b)."""
    ys = [y for y in range(h) if max(rows[y][3::4]) > 64]
    xs = [x for x in range(w) if any(rows[y][x * 4 + 3] > 64 for y in ys)]
    x0, y0, cw, ch = xs[0], ys[0], xs[-1] + 1 - xs[0], ys[-1] + 1 - ys[0]
    size = max(cw / out_w, ch / out_h)  # how many pixels become one
    off_x, off_y = (out_w - cw / size) / 2, (out_h - ch / size) / 2
    out = []
    for y in range(out_h):
        line = []
        for x in range(out_w):
            total, n = [0, 0, 0], 0
            for v in range(int(y0 + (y - off_y) * size), max(int(y0 + (y + 1 - off_y) * size), int(y0 + (y - off_y) * size) + 1)):
                for u in range(int(x0 + (x - off_x) * size), max(int(x0 + (x + 1 - off_x) * size), int(x0 + (x - off_x) * size) + 1)):
                    n += 1
                    if y0 <= v < y0 + ch and x0 <= u < x0 + cw:
                        r, g, b, a = rows[v][u * 4:u * 4 + 4]
                        total = [total[0] + r * a, total[1] + g * a, total[2] + b * a]
            line.append(tuple(t // (n * 255) for t in total))
        out.append(line)
    return out


if __name__ == "__main__":
    src, dst, width, height = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
    with open(src, "rb") as f:
        picture = shrink(*read_png(f.read()), width, height)
    with open(dst, "wb") as f:
        for line in picture:
            f.write(b"".join(struct.pack(">H", r >> 3 << 11 | g >> 3 << 6 | b >> 3 << 1 | 1) for r, g, b in line))
