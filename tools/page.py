"""What our own page of options is painted with (n64/page.c, docs/15): a sky, the project's logo and the game's letters.

python -I tools/page.py assets/logo.png <a level file of the disc: extracted/usa/S0/S0000002.NSF> <out> <logo's width> <height> [<preview.png>]

The sky is made here, from numbers. The letters are the game's: they are looked for in the player's own disc when the ROM is
made, and nothing of them is in this repo. A level file has pages of 64 KB; one kind holds pictures (512 bytes a line, 128 lines),
another the entries, and among these are the two fonts: a word with how many glyphs (65), the name of the page with their
pictures, and a record of 20 bytes for each character from the space on: colour, four corners in the picture with the palette's
place and the column, how far the next one goes, how high it stands (runtime/n_text_layout.c reads them).

Out, high byte first: the sky, SKY_W x SKY_H of 4 bytes; the logo, as wide and high as asked, of 4 bytes; and for each font, 64 lines of
8 bytes (width, height, how far the next one goes in 1/16 of a letter, 0, where its dots start); on the Japanese disc, as many for
its other letters (kana); and then the dots, a byte each: brightness
and how solid it is, 4 bits each. The sizes are also in n64/page.c."""
import math, os, random, struct, sys, unicodedata
sys.path[:] = [p for p in sys.path if os.path.abspath(p or ".") != os.path.dirname(os.path.abspath(__file__))]  # our dis.py is not Python's
sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import splash  # noqa: E402

SKY_W, SKY_H, FIRST, GLYPHS = 64, 48, 32, 64
WANTED = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!%'+,-.:?/<>_"


def sky():
    """Long clouds, slanting, blue and purple on a dark night."""
    r = random.Random(64)
    grid = [[[r.random() for _ in range(16)] for _ in range(16)] for _ in range(3)]

    def cloud(g, x, y):
        i, j = math.floor(x), math.floor(y)
        a, b = (t * t * (3 - 2 * t) for t in (x - i, y - j))
        at = lambda p, q: grid[g][q % 16][p % 16]  # noqa: E731
        return (at(i, j) * (1 - a) + at(i + 1, j) * a) * (1 - b) + (at(i, j + 1) * (1 - a) + at(i + 1, j + 1) * a) * b

    out = bytearray()
    for y in range(SKY_H):
        for x in range(SKY_W):
            u, v = x / SKY_W + y / SKY_H * 0.25, y / SKY_H - x / SKY_W * 0.35  # along the clouds, and across
            blue, red, dark = (0.65 * cloud(g, u * 1.6 + g, v * 4.5 + g) + 0.35 * cloud(g, u * 4 + g, v * 10) for g in range(3))
            blue, red = max(0, blue - 0.38) * 2.2, max(0, red - 0.4) * 1.8
            k = 0.35 + 0.55 * dark
            out += bytes(min(255, int(c * k)) for c in (10 + 30 * blue + 110 * red, 4 + 14 * blue, 34 + 190 * blue + 60 * red)) + b"\xff"
    return bytes(out)


def logo(path, across, down):
    """As tools/splash.py, but keeping how solid each dot is, with the colour of what is solid in it."""
    w, h, rows = splash.read_png(open(path, "rb").read())
    ys = [y for y in range(h) if max(rows[y][3::4]) > 64]
    xs = [x for x in range(w) if any(rows[y][x * 4 + 3] > 64 for y in ys)]
    x0, y0, cw, ch = xs[0], ys[0], xs[-1] + 1 - xs[0], ys[-1] + 1 - ys[0]
    out = bytearray()
    for y in range(down):
        for x in range(across):
            t, n = [0, 0, 0, 0], 0
            for v in range(y0 + y * ch // down, max(y0 + (y + 1) * ch // down, y0 + y * ch // down + 1)):
                for u in range(x0 + x * cw // across, max(x0 + (x + 1) * cw // across, x0 + x * cw // across + 1)):
                    r, g, b, a = rows[v][u * 4:u * 4 + 4]
                    n += 1
                    t = [t[0] + r * a, t[1] + g * a, t[2] + b * a, t[3] + a]
            out += bytes(c // t[3] for c in t[:3]) + bytes([t[3] // n]) if t[3] else bytes(4)
    return bytes(out)


def fonts(data):
    """The two fonts: {character: (width, height, step, dots)}."""
    pictures = {struct.unpack_from("<I", data, p + 4)[0]: data[p:p + 0x10000]
                for p in range(0, len(data), 0x10000) if struct.unpack_from("<HH", data, p) == (0x1234, 1)}
    found, at = [], data.find(struct.pack("<I", 0x410003))
    while at >= 0 and len(found) < 2:
        page = pictures.get(struct.unpack_from("<I", data, at + 4)[0]) if at % 4 == 0 and at + 8 + 20 * GLYPHS <= len(data) else None
        font = {c: g for c in WANTED if (g := glyph(data, at + 8 + 20 * (ord(c) - FIRST), page))} if page else {}
        if all(c in font for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789<>-:"):
            w, h, step, d = font[">"]
            font["<"] = w, h, step, b"".join(d[y * w:y * w + w][::-1] for y in range(h))  # in some files it is something else
            found.append(font)
        at = data.find(struct.pack("<I", 0x410003), at + 1)
    if len(found) < 2:
        sys.exit("the game's letters are not in that file")
    return sorted(found, key=lambda f: f["A"][0])


def glyph(data, at, page):
    colour, u0, v0, palette, u1, _, column, _, v2, _, _, step, _ = struct.unpack_from("<IBBHBBHBBBBhh", data, at)
    if colour != 0x2C808080 or u1 <= u0 or v2 <= v0:
        return None
    w, h, dots = u1 - u0 + 1, v2 - v0 + 1, bytearray()
    for y in range(h):
        for x in range(w):
            u = u0 + x
            n = page[((v0 + y) & 127) * 512 + (column & 3) * 128 + u // 2] >> 4 * (u & 1) & 15
            c, = struct.unpack_from("<H", page, (palette >> 6 & 127) * 512 + (palette & 15) * 32 + n * 2)
            light = max(c & 31, c >> 5 & 31, c >> 10 & 31)  # they are grey, half as bright as they can be: the game colours them
            dots.append(min(15, light) << 4 | (15 if c else 0))
    return w, h, step * 16 // 400, bytes(dots)


KANA_FIRST, KANA = 0x3041, 0xBE  # in the order of Unicode
KANA_AT = {0x80: "あいうえおかきくけこさしすせそたちつてとなにぬねのはひふへほまみむめもやゆよらりるれろわをんぁぃぅぇぉゃゅょっー",
           0xC0: "アイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨラリルレロワヲンァィゥェォャュョッ"}
MARKS = {"\u3099": 0xBD, "\u309A": 0xBC}  # the two that change a letter's sound


def kana(data):
    """The Japanese disc's other letters: 16 x 16 dots, in 16 lines of 2 KB as they go to the video memory from 0, 240 on; the letter
    0x80 is the fifth, and the palette is there too, in the second line. The game writes a letter with a mark as two, one over the
    other (runtime/n_text_layout.c); here they are made one."""
    colours = struct.unpack_from("<16H", data, 2048)
    place = {c: first + i for first, letters in KANA_AT.items() for i, c in enumerate(letters)}

    def dots(code):
        row, column = divmod(code - 0x7C, 16)
        out = []
        for i in range(256):
            u = column * 16 + i % 16
            c = colours[data[i // 16 * 2048 + row * 128 + u // 2] >> 4 * (u & 1) & 15]
            out.append(min(15, max(c & 31, c >> 5 & 31, c >> 10 & 31)) << 4 | (15 if c else 0))
        return out

    for i in range(KANA):
        letter, *marks = unicodedata.normalize("NFD", chr(KANA_FIRST + i))
        if letter not in place or any(m not in MARKS for m in marks):
            yield 0, 0, 16, b""
            continue
        picture = dots(place[letter])
        for m in marks:
            picture = [b if b & 15 else a for a, b in zip(picture, dots(MARKS[m]))]
        yield 16, 16, 16, bytes(picture)


def main():
    if len(sys.argv) < 6:
        sys.exit(__doc__.split("\n\n")[1])
    tables, dots = b"", b""
    for font in fonts(open(sys.argv[2], "rb").read()):
        for i in range(GLYPHS):
            w, h, step, d = font.get(chr(FIRST + i), (0, 0, 16, b""))
            tables += struct.pack(">4BI", w, h, step, 0, len(dots))
            dots += d
    others = os.path.join(os.path.dirname(sys.argv[2]), "KDAT.DAT")
    if os.path.exists(others):
        for w, h, step, d in kana(open(others, "rb").read()):
            tables += struct.pack(">4BI", w, h, step, 0, len(dots))
            dots += d
    size = int(sys.argv[4]), int(sys.argv[5])
    above, mark = sky(), logo(sys.argv[1], *size)
    with open(sys.argv[3], "wb") as f:
        f.write(above + mark + tables + dots)
    if len(sys.argv) > 6:
        from PIL import Image
        im = Image.frombytes("RGBA", (SKY_W, SKY_H), above).resize((640, 480), Image.BILINEAR)
        m = Image.frombytes("RGBA", size, mark)
        im.paste(m, (224, 20), m)
        im.save(sys.argv[6])
    print(f"page of options: {len(above + mark + tables + dots) // 1024} KB")


if __name__ == "__main__":
    main()
