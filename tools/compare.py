"""The same moment of the game in two or three pictures side by side, whole and enlarged: for showing a visual fix.

Usage: python3 tools/compare.py <out.png> <x,y,width,height> <title> <label>=<picture.png> [<label>=<picture.png> ...]

The rectangle is the part to enlarge, in the game's own pixels (512 x 240 for the whole picture), marked on each. The
original's picture comes from the PC's trace, whose graphics chip draws what the PSX's would (tools/vram2png.py), and
the console's from a ROM built with EXTRA=-DDUMP_PICTURE=<frame>: the same frame of the same recording. The "before" has to
be kept before the fix goes in.
"""
import os
import sys
sys.path[:] = [p for p in sys.path if os.path.abspath(p or ".") != os.path.dirname(os.path.abspath(__file__))]  # our dis.py is not Python's
from PIL import Image, ImageDraw, ImageFont  # noqa: E402

FONTS = "/usr/share/fonts/truetype/noto/NotoSans-%s.ttf"


def main():
    if len(sys.argv) < 6:
        sys.exit(__doc__.split("\n\n")[1])
    out, part, title = sys.argv[1], [int(v) for v in sys.argv[2].split(",")], sys.argv[3]
    shots = [(a.partition("=")[0], Image.open(a.partition("=")[2]).convert("RGB")) for a in sys.argv[4:]]
    im = Image.new("RGB", (1920, 1080), "#0b0b0b")
    d = ImageDraw.Draw(im)
    big, small = ImageFont.truetype(FONTS % "Bold", 46), ImageFont.truetype(FONTS % "Bold", 32)
    d.text((40, 28), title, "#efefef", big)
    n, gap = len(shots), 30
    w = min((1920 - 80 - gap * (n - 1)) // n, 600)  # room below for the enlarged part
    start = (1920 - w * n - gap * (n - 1)) // 2
    x, y, pw, ph = part
    for i, (label, shot) in enumerate(shots):
        left, tall = start + i * (w + gap), w * 3 // 4
        d.text((left, 116), label, "#efefef", small)
        im.paste(shot.resize((w, tall), Image.LANCZOS), (left, 170))  # the console's picture is 4:3 whatever its pixels
        sx, sy = w / shot.width, tall / shot.height
        d.rectangle((left + x * sx, 170 + y * sy, left + (x + pw) * sx, 170 + (y + ph) * sy), outline="#338ced", width=4)
        room = 1080 - (170 + tall + 24) - 30
        zoom = min(w / (pw * sx), room / (ph * sy))
        size = (int(pw * sx * zoom), int(ph * sy * zoom))
        im.paste(shot.crop((x, y, x + pw, y + ph)).resize(size, Image.NEAREST), (left + (w - size[0]) // 2, 170 + tall + 24))
    im.save(out)


if __name__ == "__main__":
    main()
