"""Films the N64 build in the emulator and makes a progress video of it: the game on one side, a panel on the other.

Usage: python3 tools/video.py <episode.json> [film] [clip] [render]        (film and clip, if none is said)

film    builds the ROM of the episode, runs it in ares on a screen of its own (Xvfb) and films that screen, with the
        lines the ROM prints beside it, each with the time it came.
clip    the game alone, clean, for whoever edits the video: 1440 x 1080, 60 a second.
render  a whole video already put together: a title, the game with its panel (pictures a second, live; how the speed has changed; what
        is new), and an end card. 1920 x 1080, 60 a second. Also a thumbnail and a text for the description.

The emulator runs slower than the console on most machines, and more so with other work going on. So every
filmed picture is put back at the console's own time, which the ROM prints every 60 frames: the video goes at the
speed the emulator works out for the console, however slowly it was filmed. That is also why there is no sound: it
would come out in pieces. A track of your own can go in with "music".

Everything written in the video is in the episode's file, so that each one is a copy of the last with a few lines
changed: see docs/13-progress-videos.md. Needs ffmpeg, Xvfb, Pillow, and what building the ROM needs. The video shows
the game: publishing it is the decision of whoever films it. The ROM must never be published.
"""
import os
import sys
sys.path[:] = [p for p in sys.path if os.path.abspath(p or ".") != os.path.dirname(os.path.abspath(__file__))]  # our dis.py is not Python's
import bisect  # noqa: E402
import json  # noqa: E402
import re  # noqa: E402
import shutil  # noqa: E402
import subprocess  # noqa: E402
import time  # noqa: E402

from PIL import Image, ImageDraw, ImageFont  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H, GAME = 1920, 1080, 1440
PLANE, SURFACE, INK, SOFT, GRID, AXIS, BLUE, FAINT = "#0b0b0b", "#191919", "#efefef", "#9c9c9c", "#303030", "#474747", "#338ced", "#24496f"
FONTS = "/usr/share/fonts/truetype/noto/NotoSans-%s.ttf"


def font(size, bold=False):
    return ImageFont.truetype(FONTS % ("Bold" if bold else "Regular"), size)


def wrap(d, text, f, width):
    lines, line = [], ""
    for word in text.split():
        if line and d.textlength(line + " " + word, f) > width:
            lines.append(line)
            line = word
        else:
            line = (line + " " + word).strip()
    return lines + [line]


def paragraph(d, x, y, text, f, fill, width, gap=1.3):
    for line in wrap(d, text, f, width):
        d.text((x, y), line, fill, f)
        y += int(f.size * gap)
    return y


# ---- filming ----

def film(e, out):
    env = dict(os.environ)
    if "N64_INST" not in env:
        sys.exit("N64_INST does not say where the N64 tools are (docs/06)")
    env["PATH"] = env["N64_INST"] + "/bin:" + env["PATH"]
    rom = out + "/film.z64"
    if "rom_file" in e:  # one built before: an older version, to compare
        shutil.copy(e["rom_file"], rom)
    else:
        subprocess.run(["make", "-C", ROOT + "/n64", "-j4", "REC=", "SNAPSHOT="] + e["rom"], env=env, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        os.replace(ROOT + "/n64/rewarped64.z64", rom)
    screen, last = ":%d" % e.get("screen", 78), e["last_frame"]
    env["DISPLAY"] = screen
    x = subprocess.Popen(["Xvfb", screen, "-screen", "0", "1024x768x24", "+extension", "GLX"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    ares = camera = None
    try:
        time.sleep(2)
        with open(out + "/camera.log", "wb") as log:
            camera = subprocess.Popen(["ffmpeg", "-hide_banner", "-y", "-use_wallclock_as_timestamps", "1", "-f", "x11grab", "-framerate", "40", "-video_size", "1024x768",
                                       "-draw_mouse", "0", "-i", screen, "-vf", "showinfo", "-c:v", "libx264", "-preset", "ultrafast", "-crf", "12", "-fps_mode", "passthrough", out + "/film.mkv"],
                                      stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=log)
            ares = subprocess.Popen([os.environ.get("ARES", "ares"), "--kiosk", "--pseudofullscreen", rom], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            with open(out + "/console.log", "w") as lines:
                for raw in ares.stdout:
                    text = raw.decode(errors="replace")
                    lines.write("%.3f %s" % (time.time(), text))
                    m = re.match(r"frame (\d+):", text)
                    if m and int(m.group(1)) % 600 == 0:
                        print("filmed up to frame", m.group(1), "of", last, flush=True)
                    if m and int(m.group(1)) >= last:
                        break
                    if text.startswith("FATAL"):
                        sys.exit("the ROM stopped: " + text)
            time.sleep(1)
            camera.communicate(b"q")
    finally:
        for p in (ares, camera, x):
            if p and p.poll() is None:
                p.terminate()
        if os.path.exists(rom):
            os.remove(rom)


# ---- the console's time ----

def read_film(e, out):
    """The console's time of each filmed picture, and the pictures a second it was showing: (from, to, how many)."""
    log = open(out + "/camera.log", errors="replace").read()
    start = float(re.search(r"start: (\d+\.\d+)", log).group(1))
    shots = [start + float(t) for t in re.findall(r"pts_time:([\d.]+)", log)]
    marks, speed, clock, pictures = [], [], 0.0, 0
    for line in open(out + "/console.log", errors="replace"):
        wall, _, text = line.partition(" ")
        m = re.match(r"splash: over after (\d+) ms", text)
        if m:
            clock = int(m.group(1)) / 1000
            began = next(float(x.split()[0]) for x in open(out + "/console.log", errors="replace") if " splash: " in x)
            marks = [(began, 0.0), (float(wall), clock)]
        m = re.match(r"frame (\d+): (\d+) ms for 60 frames.*pictures (\d+)", text)
        if m and marks:
            took, before = int(m.group(2)) / 1000, clock
            clock += took
            marks.append((float(wall), clock))
            speed.append((before, clock, (int(m.group(3)) - pictures) / took))
            pictures = int(m.group(3))
            if int(m.group(1)) >= e["last_frame"]:
                break
    walls = [w for w, _ in marks]

    def console(w):
        i = min(max(bisect.bisect_right(walls, w) - 1, 0), len(marks) - 2)
        (a, x), (b, y) = marks[i], marks[i + 1]
        return x + (w - a) * (y - x) / (b - a)
    return [console(w) for w in shots], speed, marks[-1][1]


def game_clip(e, out, times, end):
    x, y, w, h = e.get("crop", [0, 0, 1024, 768])
    size = w * h * 3 // 2
    dec = subprocess.Popen(["ffmpeg", "-loglevel", "quiet", "-i", out + "/film.mkv", "-vf", f"crop={w}:{h}:{x}:{y},format=yuv420p", "-fps_mode", "passthrough", "-f", "rawvideo", "-"], stdout=subprocess.PIPE)
    enc = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "yuv420p", "-s", f"{w}x{h}", "-r", "60", "-i", "-",
                            "-c:v", "libx264", "-preset", "veryfast", "-crf", "12", out + "/game.mkv"], stdin=subprocess.PIPE)
    picture, following, i = dec.stdout.read(size), dec.stdout.read(size), 0
    for k in range(int(end * 60)):
        while i + 1 < len(times) and times[i + 1] <= k / 60 and len(following) == size:
            picture, following, i = following, dec.stdout.read(size), i + 1
        enc.stdin.write(picture)
    enc.stdin.close()
    enc.wait()
    dec.kill()


# ---- the pictures around it ----

def logo(size):
    return Image.open(ROOT + "/assets/logo.png").convert("RGBA").resize((size, size), Image.LANCZOS)


def bars(d, e, x, y, width, big=1.0):
    """How many pictures a second in the same stretch of a level, version by version; the target is the full width."""
    f, target = font(int(20 * big)), e["target"]
    for i, (when, fps) in enumerate(e["progress"]):
        now = i == len(e["progress"]) - 1
        d.text((x, y), when, INK if now else SOFT, font(int(20 * big), now))
        text = e["number"] % fps
        d.text((x + width - d.textlength(text, font(int(20 * big), True)), y), text, INK, font(int(20 * big), True))
        y += int(30 * big)
        d.rectangle((x, y, x + width, y + int(10 * big)), GRID)
        d.rounded_rectangle((x, y, x + int(width * min(fps / target, 1)), y + int(10 * big)), 4, BLUE if now else FAINT)
        d.rectangle((x, y, x + 4, y + int(10 * big)), BLUE if now else FAINT)  # square at the start
        y += int(26 * big)
    text = e["labels"]["target"]
    d.text((x + width - d.textlength(text, f), y - int(4 * big)), text, SOFT, f)
    return y + int(30 * big)


def panel(e, speed, t, base):
    im = base.copy()
    d = ImageDraw.Draw(im)
    now = next((v for a, b, v in speed if a <= t < b), None)
    d.text((36, 190), "–" if now is None else "%d" % round(now), INK, font(120, True))
    x0, y0, x1, y1, span, top = 36, 400, 408, 540, 30.0, 35.0  # the last half minute
    for v in (0, 15, 30):
        y = y1 - (y1 - y0) * v / top
        d.line((x0, y, x1, y), AXIS if v == 0 else GRID, 1)
        d.text((x1 + 8, y - 12), str(v), SOFT, font(17))
    begin, points = max(0.0, t - span), []
    for a, b, v in speed:
        if b > begin and a < t:
            points.append((min(max((a + b) / 2, begin), t), v))
    xy = [(x0 + (x1 - x0) * (p - begin) / span, y1 - (y1 - y0) * min(v, top) / top) for p, v in points]
    if len(xy) > 1:
        d.line(xy, BLUE, 3, "curve")
    if xy:
        x, y = xy[-1]
        d.ellipse((x - 7, y - 7, x + 7, y + 7), SURFACE)
        d.ellipse((x - 5, y - 5, x + 5, y + 5), BLUE)
    return im


def panel_base(e, version):
    im = Image.new("RGB", (W - GAME, H), SURFACE)
    d = ImageDraw.Draw(im)
    im.paste(logo(96), (28, 24), logo(96))
    d.text((136, 34), e["title"], INK, font(32, True))
    d.text((136, 78), e["episode"], SOFT, font(20))
    d.text((36, 156), e["labels"]["now"], SOFT, font(22))
    d.text((36, 354), e["labels"]["last"], SOFT, font(18))
    d.line((36, 584, 444, 584), GRID, 1)
    y = paragraph(d, 36, 600, e["labels"]["progress"], font(20, True), INK, 408) + 6
    y = bars(d, e, 36, y, 408)
    if y < 990:
        d.line((36, y + 4, 444, y + 4), GRID, 1)
    foot = font(16)
    lines = wrap(d, e["labels"]["how"], foot, 408) + [version]
    y = H - 24 - 21 * len(lines)
    for line in lines:
        d.text((36, y), line, SOFT, foot)
        y += 21
    return im


def card(e, heading, items, big_logo):
    im = Image.new("RGB", (W, H), PLANE)
    d = ImageDraw.Draw(im)
    if big_logo:
        im.paste(logo(560), (150, 260), logo(560))
        x, y = 800, 330
        d.text((x, y), heading, INK, font(96, True))
        y = paragraph(d, x, y + 130, e["subtitle"], font(38), SOFT, 960) + 24
        d.text((x, y), e["episode"], BLUE, font(38, True))
        return im
    d.text((140, 90), heading, INK, font(64, True))
    y = 210
    for title, lines in items:
        d.text((140, y), title, BLUE, font(34, True))
        y += 58
        for line in lines:
            d.ellipse((146, y + 16, 156, y + 26), SOFT)
            y = paragraph(d, 180, y, line, font(32), INK, 1000) + 8
        y += 26
    d.text((1300, 210), e["labels"]["progress_short"], BLUE, font(34, True))
    bars(d, e, 1300, 278, 480, 1.3)
    return im


def clip(e, out):
    times, speed, end = read_film(e, out)
    begin = e.get("from_second", 0)
    kept = sum(begin <= t < end for t in times) / (end - begin)
    game_clip(e, out, times, end)
    name = os.path.join(out, e["file"] + ".mp4")
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-ss", str(begin), "-i", out + "/game.mkv", "-vf", f"scale={GAME}:{H}:flags=bicubic,setsar=1", "-c:v", "libx264", "-preset", "medium", "-crf", "17",
                    "-pix_fmt", "yuv420p", "-movflags", "+faststart", name], check=True)
    os.remove(out + "/game.mkv")
    with open(name[:-4] + ".csv", "w") as f:  # the speed all along the clip, for a chart
        f.write("second,pictures_per_second\n" + "".join(f"{a - begin:.2f},{v:.1f}\n" for a, _, v in speed if a >= begin))
    inside = [(b - a, v) for a, b, v in speed if a >= begin]
    print(f"{name}: {end - begin:.0f} s, {kept:.0f} filmed pictures for each second; the game drew {sum(t * v for t, v in inside) / sum(t for t, _ in inside):.1f} a second on average")
    if kept < 25:
        print("WARNING: too few filmed pictures: film again with less running on the machine")


def thumbnail(e, film, at, to):
    thumb = Image.new("RGB", (1280, 720), PLANE)
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-ss", str(at), "-i", film, "-frames:v", "1", to], check=True)
    thumb.paste(Image.open(to).convert("RGB").resize((960, 720), Image.LANCZOS), (320, 0))
    d = ImageDraw.Draw(thumb)
    d.rectangle((0, 0, 400, 720), SURFACE)
    thumb.paste(logo(220), (90, 40), logo(220))
    d.text((40, 280), e["title"], INK, font(48, True))
    paragraph(d, 40, 345, e["episode"], font(26), SOFT, 340)
    d.text((40, 440), "%d" % round(e["progress"][-1][1]), BLUE, font(150, True))
    d.text((40, 620), e["labels"]["now"], INK, font(26))
    thumb.save(to)


def render(e, out):
    times, speed, end = read_film(e, out)
    first = next((int(m.group(1)) for m in re.finditer(r"frame (\d+): ", open(out + "/console.log").read())), 0)
    shown = [v for _, _, v in speed]
    begin = e.get("from_second", 0)
    kept = sum(begin <= t < end for t in times) / (end - begin)
    print(f"{end:.0f} s of the console, {kept:.0f} filmed pictures for each (30 are enough), from frame {first}")
    if kept < 25:
        print("WARNING: too few filmed pictures: film again with less running on the machine")
    version = re.search(r"splash: \S+ \S+\s+(\S+ \S+);", open(out + "/console.log").read())
    version = version.group(1) if version else ""
    game_clip(e, out, times, end)
    base, step = panel_base(e, version), 4  # panels a second
    side = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W - GAME}x{H}", "-r", str(step), "-i", "-",
                             "-c:v", "libx264", "-preset", "veryfast", "-crf", "12", out + "/panel.mkv"], stdin=subprocess.PIPE)
    for k in range(int((end - begin) * step) + 1):
        side.stdin.write(panel(e, speed, begin + k / step, base).tobytes())
    side.stdin.close()
    side.wait()
    card(e, e["title"], [], True).save(out + "/title.png")
    card(e, e["labels"]["summary"], [(e["labels"]["news"], e["news"]), (e["labels"]["next"], e["next"])], False).save(out + "/end.png")
    a, z, music = e.get("title_seconds", 4), e.get("end_seconds", 10), e.get("music")
    total, still = a + (end - begin) + z, "format=yuv420p,setsar=1,fps=60"
    graph = (f"[0:v]{still},fade=out:st={a - 0.4}:d=0.4[t];[1:v]setpts=PTS-STARTPTS,scale={GAME}:{H}:flags=bicubic,setsar=1[g];[2:v]fps=60,setsar=1[p];"
             f"[g][p]hstack=shortest=1,format=yuv420p,fade=in:d=0.4[m];[3:v]{still},fade=in:d=0.4,fade=out:st={z - 0.6}:d=0.6[e];[t][m][e]concat=n=3:v=1[v]")
    sound = ["-stream_loop", "-1", "-i", music] if music else ["-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo"]
    fade = ["-af", f"afade=out:st={total - 3}:d=3"] if music else []
    name = os.path.join(out, e["file"])
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-loop", "1", "-framerate", "60", "-t", str(a), "-i", out + "/title.png", "-ss", str(begin), "-i", out + "/game.mkv", "-i", out + "/panel.mkv",
                    "-loop", "1", "-framerate", "60", "-t", str(z), "-i", out + "/end.png"] + sound +
                   ["-filter_complex", graph, "-map", "[v]", "-map", "4:a", "-t", f"{total:.3f}", "-c:v", "libx264", "-preset", "medium", "-crf", "20", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k"] + fade +
                   ["-movflags", "+faststart", name + ".mp4"], check=True)
    middle = [v for (s, _, v) in speed if s >= begin]
    with open(name + ".txt", "w") as f:  # for the description
        f.write("\n".join([f"{e['title']} · {e['episode']}", "", e["subtitle"], "", e["labels"]["news"] + ":"] + ["- " + x for x in e["news"]] +
                          ["", e["labels"]["next"] + ":"] + ["- " + x for x in e["next"]] + ["", e["labels"]["how"], e.get("link", ""), ""]))
    at = e.get("thumbnail_second", begin + (end - begin) / 2)
    thumbnail(e, out + "/game.mkv", at, name + "-thumbnail.png")
    for f in ("game.mkv", "panel.mkv"):
        os.remove(os.path.join(out, f))
    print(f"{name}.mp4: {total:.0f} s; pictures a second in it: {min(middle):.0f} to {max(middle):.0f}, {sum(middle) / len(middle):.0f} on average; all {len(shown)} readings from the ROM's own lines")


def main():
    if len(sys.argv) < 2 or not os.path.isfile(sys.argv[1]):
        sys.exit(__doc__.split("\n\n")[1])
    e, what = json.load(open(sys.argv[1], encoding="utf-8")), sys.argv[2:] or ["film", "clip"]
    out = os.path.abspath(os.path.splitext(sys.argv[1])[0])  # a folder beside the episode's file, with its name
    os.makedirs(out, exist_ok=True)
    e.setdefault("file", os.path.basename(out))
    if "film" in what:
        film(e, out)
    if "clip" in what:
        clip(e, out)
    if "render" in what:
        render(e, out)


if __name__ == "__main__":
    main()
