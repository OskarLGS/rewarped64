"""Packs a disc image into a small file the programs can read in place of the image.

Usage: python -I tools/pack.py <image>.bin <out>.pack [nodemo | only=en|es|fr|de|it[+...]] [fast | quick[=<bytes>]] [sounds] [textures] [cut] [seen=<file>]

nodemo also closes the hidden way into the other game's demo, whose files are left out anyway.
only= does that too and keeps one language of the European disc (see one_language below), or some: only=en+es keeps two, all that a
cartridge has room for, and the N64's page of options chooses between them (n64/page.c). The first is the one it starts in.
fast stores entries with aPLib instead of LZMA: about a fifth bigger (USA 62 MB instead of 52), and
unpacked many times faster, which the N64 needs (a page of LZMA took it 155 ms). It compresses with
libdragon's mkasset (found through N64_INST, or in C:/n64/toolchain).
quick chooses for each entry: the pages that every way out of a level goes through (OFTEN, below) as they
are, not compressed, and of the rest those that save the console most time for each byte they add, with aPLib
or as they are too, until the pack is that long (without a number, QUICK_SIZE; for a ROM to play, 64800000). Any program that reads packs reads it.
sounds leaves the recordings as they are, one behind another at the end of the pack, with an index: the
N64 plays them from there while the game runs (runtime/spu_cart.c) and keeps none in memory. USA disc only.
textures does the same with the pages of textures, for runtime/gpu_cart.c.
cut stores the entries longer than 8 KB in blocks of that length, each compressed alone, so that a piece of a page can be made
without the rest (n64/guest.c, docs/14). A recipe is a list of what comes next in a page, so nothing else changes. The draw order
lists are then cut where one of their items ends, and written in a way of their own, which takes little more than half (tools/lists.py).
seen=tools/seen.txt says which entries the console asks for while playing, and how much it hurts (tools/seen.py makes it, docs/14): with
quick, what is wanted more often is made quick first.

What goes in: the game's own files only (the demo of another game and the padding are left
out: reading them gives zeros). Level files are not stored as files. The game reads them as
64 KB pages; a page is a small table followed by entries, and the same entry sits in the
pages of several levels. The pack keeps each distinct entry once, compressed (LZMA, 64 KB
window), and a recipe per page: its table and which entries follow. Sound is cut finer, into
recordings: the same one sits in many entries that differ in the rest. runtime/pack.c rebuilds
a page when one of its sectors is asked for. Nothing the game reads changes: before it
finishes, this script rebuilds every sector from the pack and compares it with the image
(with an option: the image with the changes that option makes).

Layout (little-endian words): "R64P", sectors on the disc, extents, pages, entries; then
  extents: first sector, sectors, kind (0 plain, 1 pages, 2 pages of any length), where (byte offset / first page)
  kind 2 (the first game, whose pages may be compressed on the disc): at that offset, how many pages, then for
           each its place in the file, how much of it is compressed (0: none) and its number; and where the last ends
  kind 3 (no sectors: only with cut): at that offset, the tables for the draw order lists: how long the code of each of the 256
           values of each table is, two in a byte, the even one in its high half
  pages:   byte offset of the recipe: table length, entry count, the table, entry numbers
  entries: byte offset, unpacked length (packed length = distance to the next offset;
           equal lengths mean it is stored as it is) with the compressor's settings in the
           top byte: lc + 9 * (lp + 5 * pb), 0 for the usual 3, 0, 2; 255 for aPLib; 253 for draw order lists (tools/lists.py)
With sounds, the last entries are the recordings, starting at a multiple of 16 bytes, and after them the index, a
  line for each in order of sum: the sum (two words, high half first), its place among them and its length (both in
  blocks of 16 bytes); and at the very end "R64O", where the recordings start, where the index does, how many
With more than one language of the European disc, or one and the textures apart, there is another line before those two (or it is the last): "R64L", which ones (a bit each, in the game's order), the first, 0
With textures, the pages of textures come before the recordings, not compressed but in another order (in_blocks, below;
  settings 254): one behind another at a multiple of 16 bytes. Before the last line ("R64O" or nothing) there is another:
  "R64T", where they start, where their index does, how many. The index: the second and the fourth word of each page, its
  name and its checksum
"""
import os
import sys
# A worker process (the proof below) is started with tools/ first in its path, where our dis.py hides
# Python's: out, before anything imports it. It goes back at the end, as in every tool.
sys.path[:] = [p for p in sys.path if os.path.abspath(p or ".") != os.path.dirname(os.path.abspath(__file__))]
import concurrent.futures
import lzma
import re
import struct
import subprocess
import tempfile
import zlib

sys.path.append(os.path.dirname(os.path.abspath(__file__)))  # the tools run with python -I. Last: our dis.py is not Python's
import isols  # noqa: E402
import lists  # noqa: E402

PAGE = 0x10000
GAME = re.compile(r"^(S[0-9A-F]/|SYSTEM\.CNF$|S[CL][UEP][SM]_\d+\.\d+$|PAPX_\d+\.\d+$)")  # the game's own files: level folders, boot file, executable
# Files of the first two games' discs that are filler, or another program's: left out even when they lie among the game's own.
FILLER = re.compile(r"([AZ]BSPTREE|ZTAIL)\.WAD$|ZDUMMY|BANJ/")
# What a byte is guessed from: lc bits of the one before, and its place in groups of 2^lp and 2^pb bytes.
# The first is the usual one; the second suits tables of 4-byte words, the third the 16-byte blocks of sound.
SETTINGS = [(3, 0, 2), (0, 2, 2), (0, 4, 4), (1, 1, 1)]


def parts(page):
    """Table and entries of a page; a page not laid out like that is one entry with no table."""
    magic, kind, _, n = struct.unpack_from("<HHII", page)
    if magic == 0x1234 and kind != 1 and 0 < n < 4096:
        offs = struct.unpack_from(f"<{n + 1}I", page, 16)
        if offs[0] == 16 + 4 * (n + 1) and all(a <= b for a, b in zip(offs, offs[1:])) and offs[-1] <= PAGE \
                and not page[offs[-1]:].strip(b"\0"):
            return page[:offs[0]], [page[a:b] for a, b in zip(offs, offs[1:])]
    return b"", [page.rstrip(b"\0")]


def old_pages(data):
    """The pages of a level file of the first game: place in the file, bytes compressed (0: none), the page. The end."""
    out, p = [], 0
    while p < len(data) and data[p:p + 2] in (b"\x34\x12", b"\x35\x12"):
        if data[p] == 0x34:
            out.append((p, 0, data[p:p + PAGE]))
            p += PAGE
            continue
        n, skip = struct.unpack_from("<II", data, p + 4)
        q, page = p + 12, bytearray()
        while len(page) < n:
            b = data[q]
            q += 1
            if b & 0x80:
                back, k = (b & 0x7F) << 5 | data[q] >> 3, data[q] & 7
                q += 1
                for _ in range(64 if k == 7 else k + 3):
                    page.append(page[-back])
            else:
                page += data[q:q + b]
                q += b
        assert len(page) == n and not any(data[q:q + skip])
        q += skip
        out.append((p, n, bytes(page) + data[q:q + PAGE - n]))
        p = q + PAGE - n
    assert not data[p:].strip(b"\0"), "a level file that is not made of pages"
    return out, p


def filters(lc, lp, pb):
    return [{"id": lzma.FILTER_LZMA1, "dict_size": PAGE, "lc": lc, "lp": lp, "pb": pb, "preset": 9}]


def squeeze(e):
    """The smallest of what each setting gives, and its length word."""
    tries = [(lzma.compress(e, lzma.FORMAT_RAW, filters=filters(*s)), s) for s in SETTINGS]
    z, (lc, lp, pb) = min(tries, key=lambda t: len(t[0]))
    if len(z) >= len(e):
        return e, len(e)
    return z, len(e) | (0 if (lc, lp, pb) == SETTINGS[0] else lc + 9 * (lp + 5 * pb)) << 24


APLIB = 255  # top byte of the length word


def squeeze_fast(entries):
    """aPLib by libdragon's mkasset, all cores at once: each entry and its length word."""
    tool = os.path.join(os.environ.get("N64_INST", "C:/n64/toolchain"), "bin", "mkasset")
    with tempfile.TemporaryDirectory() as tmp:
        for i, e in enumerate(entries):
            with open(os.path.join(tmp, f"{i:06d}"), "wb") as o:
                o.write(e)
        names = [f"{i:06d}" for i in range(len(entries))]
        lots = [names[i:i + 200] for i in range(0, len(names), 200)]
        os.mkdir(os.path.join(tmp, "out"))
        with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 2) as pool:
            for r in pool.map(lambda lot: subprocess.run([tool, "-c", "2", "-w", "64", "-o", "out"] + lot, cwd=tmp, capture_output=True), lots):
                if r.returncode:
                    sys.exit(f"mkasset failed: {r.stderr.decode(errors='replace')}")
        out = []
        for i, e in enumerate(entries):
            with open(os.path.join(tmp, "out", names[i]), "rb") as f:
                h = f.read()
            # libdragon's asset header, 20 bytes, big-endian: "DCA", version, algorithm, flags, packed and unpacked sizes
            assert h[:3] == b"DCA" and struct.unpack_from(">H", h, 4)[0] in (0, 2) and struct.unpack_from(">I", h, 12)[0] == len(e)
            z = h[20:20 + struct.unpack_from(">I", h, 8)[0]] if struct.unpack_from(">H", h, 4)[0] == 2 else e
            out.append((z, len(e) | APLIB << 24) if len(z) < len(e) else (e, len(e)))
        return out


def unaplib(z, size):
    """aPLib, as libdragon's decoder reads it (src/compress/aplib_dec.c)."""
    out = bytearray()
    pos, bits, held = 0, 0, 0

    def bit():
        nonlocal pos, bits, held
        if not bits:
            held, bits, pos = z[pos], 8, pos + 1
        bits -= 1
        return held >> bits & 1

    def gamma():
        v = 1
        while True:
            v = v << 1 | bit()
            if not bit():
                return v
    out.append(z[0])
    pos, nlit, off = 1, 3, 0
    while len(out) < size:
        if not bit():
            out.append(z[pos]); pos += 1; nlit = 3
            continue
        if not bit():
            hi = gamma() - nlit
            if hi >= 0:
                off = hi << 8 | z[pos]; pos += 1
                n = gamma() + (2 if off < 128 or off >= 32000 else 1 if off >= 1280 else 0)
            else:
                n = gamma()
        elif not bit():
            cmd = z[pos]; pos += 1
            if not cmd:
                break
            off, n = cmd >> 1, 2 + (cmd & 1)
        else:
            o = bit() << 3 | bit() << 2 | bit() << 1 | bit()
            out.append(out[-o] if o else 0); nlit = 3
            continue
        for _ in range(n):
            out.append(out[-off])
        nlit = 2
    return bytes(out[:size])


# The two level files read again and again: the room between levels, and the scene shown on the way there and when a life is
# lost. With LZMA the console stood still 2 to 3 seconds for the first and 0.6 for the second (docs/08).
OFTEN = ("S0000002.NSF", "S000003B.NSF")
PASSED = 4  # with seen: how many times more often a player goes through them than the runs that were counted
QUICK_SIZE = 61_400_000  # the ROM is some 3 MB more and must not pass 66,977,792; with a snapshot in it (tools/bench.sh) another 2.2


def cost(kind, size, packed):
    """Milliseconds an entry takes the console to bring, measured with the program for 4 MB (EXTRA=-DLOG_BLOCKS, 1-1-2027)."""
    each, a, b = {"lzma": (.9, 3.8, .2), "lists": (.5, 2.44, .25), "aplib": (.06, .43, .165), "bare": (.04, .25, 0)}[kind]
    return each + (a * packed + b * size) / 1024


ALL = .15  # with seen: every entry counts this much of the average of its kind, whether it was wanted or not. Whoever made the list did not get to the end of the levels, and a player does
READY = .5  # of the draw order lists that are asked for in play, how many the console has not made yet: the rest it made ahead of time (docs/14)
AT_ONCE = 4500  # of an entry left as it is only what is asked for is read: a piece of 4 KB, and now and then two


def choose(entries, blobs, sizes, often, room, wanted):
    """The entries again, compressed in the way that suits quick, with at most `room` bytes more. Those left as they are come
    first, in the order of the pages: the console reads neighbours in one go. Every length even: it cannot read odd places."""
    rest = [e for e, s in zip(entries, sizes) if s >> 24 != LISTS]
    quick = dict(zip(rest, squeeze_fast(rest)))
    kinds = [s >> 24 == LISTS for s in sizes]
    average = [sum(wanted.get(e, 0) for e, k in zip(entries, kinds) if k == kind) / max(1, kinds.count(kind)) or 1 for kind in (False, True)]
    now, ways = [(z, s) for z, s in zip(blobs, sizes)], {}
    for i, (e, z, s) in enumerate(zip(entries, blobs, sizes)):
        if len(z) == len(e):
            continue
        if e in often:
            now[i] = e, len(e)
            room -= len(e) - len(z)
            continue
        times, (a, t) = (ALL * average[kinds[i]] + wanted.get(e, 0)) * (READY if kinds[i] else 1), quick.get(e, (e, len(e)))  # a draw order list has no other way
        ways[i] = [(times * cost("lists" if kinds[i] else "lzma", len(e), len(z)), 0, (z, s)),
                   (times * cost("bare", 0, min(len(e), AT_ONCE if wanted else PAGE)), len(e) - len(z), (e, len(e)))]
        if len(a) < len(e):
            ways[i].append((times * cost("aplib", len(e), len(a)), len(a) - len(z), (a, t)))
    # How many ms a byte has to save to be worth it: the price at which all that is worth it just fits. Each entry then goes the way that is cheapest, ms and bytes.
    low, high = 1e-12, 1e6
    for _ in range(80):
        price = (low * high) ** .5
        if sum(min(w, key=lambda x: x[0] + price * x[1])[1] for w in ways.values()) > room:
            low = price
        else:
            high = price
    for i, w in ways.items():
        now[i] = min(w, key=lambda x: x[0] + high * x[1])[2]
    how = {"bare": [0, 0], "aplib": [0, 0], "lists": [0, 0], "lzma": [0, 0]}
    order = sorted(range(len(entries)), key=lambda i: len(now[i][0]) != len(entries[i]) or len(entries[i]) % 2)
    out = []
    for i in order:
        (z, s), n = now[i], len(entries[i])
        h = how["bare" if len(z) == n else {APLIB: "aplib", LISTS: "lists"}.get(s >> 24, "lzma")]
        h[0] += n
        h[1] += len(z)
        if len(z) % 2 and len(z) + 1 < n:
            z += b"\0"
        out.append((entries[i], z, s))
    print("quick:", ", ".join(f"{k} {a / 1e6:.1f} MB in {b / 1e6:.1f}" for k, (a, b) in how.items()))
    return map(list, zip(*out))


CUT = 8192  # the longest entry with cut
BLOCKS, LISTS = 254, 253  # top byte of the length word


def in_blocks(page, back=False):
    """A page of textures is 512 bytes by 128 rows of video memory. The console needs small squares of it: so it is kept by
    blocks of 16 bytes by 32 rows, each together, from left to right and then down. (back: undoes it.)"""
    out = bytearray(PAGE)
    for i in range(PAGE // 16):
        band, row, column = i // 1024, i // 32 % 32, i % 32
        there = (band * 1024 + column * 32 + row) * 16
        a, b = (there, i * 16) if back else (i * 16, there)
        out[b:b + 16] = page[a:a + 16]
    return bytes(out)


def codes_in(data):
    """The tables of a pack for its draw order lists; none in the older ones."""
    for i in range(struct.unpack_from("<I", data, 8)[0]):
        _, _, kind, at = struct.unpack_from("<4I", data, 20 + 16 * i)
        if kind == 3:
            return [[data[at + 128 * t + v // 2] >> (0 if v % 2 else 4) & 15 for v in range(256)] for t in range(lists.TABLES)]
    return None


def unpack(blob, word, codes=None):
    size, p = word & 0xFFFFFF, word >> 24
    if p == BLOCKS:
        return in_blocks(blob, back=True)
    if len(blob) == size:
        return blob
    if p == APLIB:
        return unaplib(blob, size)
    if p == LISTS:
        return lists.read(blob, size, codes)
    return lzma.LZMADecompressor(lzma.FORMAT_RAW, filters=filters(*((p % 9, p // 9 % 5, p // 45) if p else SETTINGS[0]))).decompress(blob, size)


TEXTURES = 1  # a kind of page
SOUND = (3, 4, 5)  # kinds of page: effects, instruments, speech


def in_pieces(e, cut, listed):
    """An entry in pieces of `cut` bytes at most. One of draw order lists, where its items end, and what to write for each goes to `listed`."""
    if cut < PAGE and len(e) > 16 and struct.unpack_from("<I", e, 8)[0] == lists.TYPE:
        try:
            new = lists.blocks(e, cut)
            listed.update(new)
            return [b for b, _ in new]
        except lists.Odd:
            pass
    return [e[i:i + cut] for i in range(0, len(e), cut)]


def recordings(e):
    """An entry of a sound page cut after the last block of each recording. Sound comes in blocks of 16
    bytes: how to expand it, flags (1: the last block), and the sound. The blocks may start anywhere in
    the entry: where most look like one. A wrong cut would do no harm, the pieces always add up."""
    def blocks(start):
        return range(start, len(e) - 15, 16)
    start = max(range(16), key=lambda s: sum(e[i + 1] < 8 and e[i] < 0x50 for i in blocks(s)))
    cuts = [0] + [i + 16 for i in blocks(start) if e[i + 1] & 1 and e[i + 1] < 8 and e[i] < 0x50] + [len(e)]
    return [e[a:b] for a, b in zip(cuts, cuts[1:]) if b > a]


NOTHING, HEAD = bytes(16), struct.pack("<I", 0x0100FFFF)


def pieces(upload):
    """What the game copies into the sound chip's memory in one go, cut as runtime/spu_cart.c cuts it when it gets there:
    (bytes, whether it is sound). Blocks of 16 bytes: silent ones (all zeros) apart from the rest; a piece ends after a
    recording's last block (flag 1), before silence, or after the head of an entry of the page, two blocks that nobody
    plays (nor does the page's table, at the start of some, which the game has changed by then)."""
    blocks = [upload[i:i + 16] for i in range(0, len(upload) - 15, 16)]
    table = upload[:2] == b"\x34\x12"
    out, i = [], 0
    while i < len(blocks):
        j, sound = i, blocks[i] != NOTHING
        if not sound:
            while j < len(blocks) and blocks[j] == NOTHING:
                j += 1
        while sound and j < len(blocks) and (table or blocks[j] != NOTHING):
            j += 1
            if blocks[j - 1][8:12] == HEAD:
                j, sound, table = min(j + 1, len(blocks)), False, False
            elif blocks[j - 1][1] & 1 and not table:
                break
        out.append((b"".join(blocks[i:j]), sound))
        i = j
    return out


def sounds_apart(page):
    """A sound page as the game will upload it: (bytes, whether it is a recording to be left as it is), all adding up to the page.
    Effects go up with their whole page; of an instruments' entry, its last item; of a speech entry, its first: on the Japanese
    disc 128 bytes more come behind it."""
    spans, out, at = [(0, PAGE)] if page[2] == SOUND[0] else [], [], 0
    for a, _ in places(page) if not spans else []:
        n, = struct.unpack_from("<I", page, a + 12)
        items = struct.unpack_from(f"<{n + 1}I", page, a + 16)
        spans.append((a + items[0], a + items[1]) if page[2] == SPEECH and n > 1 else (a + items[n - 1], 0))
    for k, (start, end) in enumerate(spans):
        end = end or (places(page)[k + 1][0] if k + 1 < len(spans) else PAGE)
        out += [(page[at:start], False)] + pieces(page[start:end])
        at = start + (end - start) // 16 * 16
    joined = []
    for e, sound in out + [(page[at:], False)]:
        if joined and not sound and not joined[-1][1]:
            joined[-1] = joined[-1][0] + e, False
        elif e:
            joined.append((e, sound))
    if not joined[-1][0].strip(b"\0"):
        joined.pop()  # the end of a page is zeros anyway
    return joined


def sound_sum(e):
    """The number a recording is known by in the index, the same as in runtime/spu_cart.c."""
    h = 0xCBF29CE484222325
    for w, in struct.iter_unpack("<I", e):
        h = (h ^ w) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
    return h ^ h >> 32


def seal(page):
    """The page with its checksum (the fourth word) made right. The European game checks it, and asks
    for a page that fails again and again, for ever."""
    total = 0x12345678
    for b in page[:12] + bytes(4) + page[16:]:
        total = total + b & 0xFFFFFFFF
        total = (total << 3 | total >> 29) & 0xFFFFFFFF
    return page[:12] + struct.pack("<I", total) + page[16:]


# The title screen's script counts the buttons of a secret sequence: "if the count is 8 and this
# button is pressed, add the line that starts the demo". These are the four instructions of that
# question; the count never reaches 15.
QUESTION = struct.pack("<4I", 0x04808B03, 0x3427C010, 0x1A081080, 0x3427C00D)
NEVER = struct.pack("<I", 0x0480FB03) + QUESTION[4:]


# One language. The scripts ask which language it is in one way only: "push global 97h". It becomes
# "push this constant", so it does not matter what the variable holds: not at the start (zero,
# English), not after loading a game saved in another language. The executable stays as it is; it
# reads the variable once, to choose among the five files of the opening scene, which become the same one.
LANGUAGES = {"en": 0, "es": 1, "fr": 2, "de": 3, "it": 4}  # as the game numbers them
LETTERS = {"es": "S", "fr": "F", "de": "G", "it": "I"}  # first letter of a speech entry's name; English has E, U or T
OPENINGS = {"en": "28", "es": "2D", "fr": "2E", "de": "2F", "it": "30"}
ASK = struct.pack("<I", 0x1FBE0897)
# The title screen draws its lines in a block per language: "lines = 3, draw the third" becomes
# "lines = 2, jump over the drawing". The English block, also the default one, draws the line
# numbered "lines" and then adds one: all of that is jumped over.
THIRD_LINE = struct.pack("<2I", 0x11803E3D, 0x270AEE1F), struct.pack("<2I", 0x11802E3D, 0x32094004)
LAST_LINE = struct.pack("<3I", 0x270AEE1F, 0x16E1FE3D, 0x1680080E), struct.pack("<3I", 0x32094008, 0x16E1FE3D, 0x1680080E)
SPEECH, SCRIPT = 5, 11  # a kind of page, a type of entry
MODELS, GESTURES = 0, 1  # the same: vertices that move


def letter(name):
    """First letter of an entry's name, which is five characters of six bits."""
    return "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_!"[name >> 25 & 63]


def hush(e):
    """A recording of the same length with nothing in it: whoever plays it, or waits for its end, finds
    what it expects. Sound comes in blocks of 16 bytes; the second says whether to go on or stop."""
    head = struct.unpack_from("<I", e, 16)[0]
    quiet = bytearray(len(e))
    quiet[:head] = e[:head]
    quiet[head + 1::16] = e[head + 1::16]
    return bytes(quiet)


def places(page):
    """Where each entry of a page starts and ends. Looser than parts(): sound pages leave a gap after the table."""
    magic, kind, _, n = struct.unpack_from("<HHII", page)
    if magic != 0x1234 or kind == 1:
        return []
    offs = struct.unpack_from(f"<{n + 1}I", page, 16)
    assert offs[0] >= 16 + 4 * (n + 1) and list(offs) == sorted(offs) and offs[-1] <= PAGE
    return list(zip(offs, offs[1:]))


def one_language(pages, lang):
    """The pages of a level file with only that language in them ("es"), or those ("en+es"); every entry keeps its size and place."""
    langs = lang.split("+")
    spoken = {}  # what is said -> the letters it is said in. Not everything is speech in five
    for p in pages:  # languages: the opening's, one file per language, and some of the title's
        for a, _ in places(p) if p[2] == SPEECH else []:
            name = struct.unpack_from("<I", p, a + 4)[0]
            spoken.setdefault(name & 0x1FFFFFF, set()).add(letter(name))
    acted = {}  # how it is said: the faces and gestures of the scenes that speak, one set for each language -> letter: the entry
    for p in pages:
        for a, b in places(p) if p[2] == MODELS else []:
            name, kind = struct.unpack_from("<2I", p, a + 4)
            if kind == GESTURES:
                acted.setdefault(name & 0x1FFFFFF, {})[letter(name)] = p[a:b]
    others, out = set(LETTERS.values()), []
    for p in pages:
        new = bytearray(p)
        for a, b in places(p):
            name, kind = struct.unpack_from("<2I", p, a + 4)
            if p[2] == SPEECH:
                said = spoken[name & 0x1FFFFFF]
                if others < said:
                    assert len(said) == 5, "speech in other languages than the five known"
                    if letter(name) not in [LETTERS.get(x, *said - others) for x in langs]:
                        new[a:b] = hush(p[a:b])
            elif p[2] == MODELS and kind == GESTURES:  # of a language that is not kept: those of one that is, which take no more room
                same = acted[name & 0x1FFFFFF]
                if others < set(same) and len(same) == 5 and len(set(map(len, same.values()))) == 1:
                    kept = [LETTERS.get(x, *set(same) - others) for x in langs]
                    if letter(name) not in kept:
                        new[a + 8:b] = same[kept[0]][8:]
            elif kind == SCRIPT and len(langs) == 1:  # with more, the scripts go on asking
                code, end = struct.unpack_from("<2I", p, a + 20)  # the second item
                for i in range(a + code, a + end, 4):
                    if p[i:i + 4] == ASK:
                        struct.pack_into("<I", new, i, 0x11800E1F | LANGUAGES[lang] << 12)
        out.append(bytes(new))
    return out


def main():
    f = open(sys.argv[1], "rb")
    fast, open_sounds, open_textures = ("fast" in sys.argv[3:]), ("sounds" in sys.argv[3:]), ("textures" in sys.argv[3:])
    cut = CUT if "cut" in sys.argv[3:] else PAGE
    if cut < PAGE:
        SETTINGS.remove((0, 4, 4))  # it asks for more memory than any other, and with this option the tables of the lists are there (pack.c)
    quick = next((int(a[6:] or QUICK_SIZE) for a in sys.argv[3:] if a == "quick" or a.startswith("quick=")), 0)
    args = sys.argv[:3] + [a for a in sys.argv[3:] if a not in ("fast", "sounds", "textures", "cut") and a[:5] not in ("quick", "seen=")]
    seen = {}  # sum of an entry: times
    for a in sys.argv[3:]:
        if a.startswith("seen="):
            with open(a[5:], encoding="utf-8") as lines:
                seen = {int(x, 16): int(y) for x, y in (line.split() for line in lines if line[0] != "#")}
    option = args[3] if len(args) > 3 else ""
    lang = option[5:] if option.startswith("only=") else ""
    langs = lang.split("+")
    if len(args) > 4 or option not in ("", "nodemo") and not (set(langs) <= set(LANGUAGES) and len(set(langs)) == len(langs)) or fast and quick:
        sys.exit(__doc__.split("\n\n")[1])
    changed = {}

    def sector(s):
        return changed[s] if s in changed else isols.read_sector(f, s)[0]

    def read_pages(lba, n):
        return [b"".join(sector(lba + p + i) for i in range(32)) for p in range(0, n, 32)]

    def change(lba, new):
        """Put these pages in the place of those of the level file that starts at lba."""
        for p, (was, page) in enumerate(zip(read_pages(lba, 32 * len(new)), new)):
            if page != was:
                assert seal(was) == was, "the checksum of a page is not what we think it is"
                page = seal(page)
                changed.update({lba + 32 * p + i: page[i * 2048:(i + 1) * 2048] for i in range(32)})

    pvd, _ = isols.read_sector(f, 16)
    assert pvd[1:6] == b"CD001", "not an ISO9660 Mode 2 image"
    f.seek(0, 2)
    disc_sectors = f.tell() // isols.SECTOR
    files = []
    isols.walk(f, *struct.unpack_from("<I4xI", pvd, 156 + 2), "", files)
    game = [(name, lba, (size + 2047) // 2048) for name, lba, size, _ in files if GAME.match(name)]
    end = max(lba + n for _, lba, n in game)
    levels = sorted((lba, n) for name, lba, n in game if name.endswith(".NSF"))
    filler = [(lba, lba + (size + 2047) // 2048) for name, lba, size, _ in files if FILLER.search(name)]
    old = {lba for lba, n in levels if n % 32 or any(sector(lba + s)[:4] == b"\x35\x12\0\0" for s in range(0, n, 32))}

    if option:
        lba, n = next((lba, n) for name, lba, n in game if name.endswith("S000003C.NSF"))
        title = b"".join(read_pages(lba, n))
        assert title.count(QUESTION) == 1, "the hidden way in is not where it was on the discs known"
        title = title.replace(QUESTION, NEVER)
        if lang:
            assert title.count(THIRD_LINE[0]) == 4 and title.count(LAST_LINE[0]) == 1, "not the European disc, the one with five languages"
            if len(langs) == 1 and not open_textures:  # with them apart the N64 has memory for its page of options, and the line is the way in
                title = title.replace(*THIRD_LINE).replace(*LAST_LINE)
        change(lba, [title[i:i + PAGE] for i in range(0, len(title), PAGE)])
    if lang:
        where = {name[-12:]: (lba, n) for name, lba, n in game}
        openings = [where[f"S00000{x}.NSF"] for which, x in OPENINGS.items() if which not in langs[1:]]
        assert len(set(n for _, n in openings)) == 1
        kept = read_pages(*where[f"S00000{OPENINGS[langs[0]]}.NSF"])
        for lba, _ in openings:  # the five indexes are equal already
            change(lba, kept)
        for lba, n in levels:
            change(lba, one_language(read_pages(lba, n), lang))
    through, often = {lba for name, lba, _ in game if name[-12:] in OFTEN}, set()  # the level files in OFTEN, and their entries
    extents, plain, recipes, known, bare, sheets = [], bytearray(), [], {}, {}, {}  # bare: the recordings to be left as they are; sheets: the pages of textures
    listed, cuts = {}, {}  # the blocks of draw order lists, and what to write for each; each entry, and its pieces
    at = 0
    for lba, n in levels + [(end, 0)]:
        run = []  # plain sectors before this level file, runs of zeros left out
        for s in range(at, lba + 1):
            d = sector(s) if s < lba and not any(a <= s < b for a, b in filler) else b""
            if d.strip(b"\0"):
                run.append(d)
            elif run:
                extents.append((s - len(run), len(run), 0, len(plain)))
                plain += b"".join(run)
                run = []
        if n:
            if lba in old:
                pages, stop = old_pages(b"".join(sector(lba + s) for s in range(n)))
                extents.append((lba, n, 2, len(plain)))
                plain += struct.pack("<I", len(pages)) + b"".join(struct.pack("<3I", p, z, len(recipes) + i) for i, (p, z, _) in enumerate(pages)) + struct.pack("<I", stop)
                pages = [page for _, _, page in pages]
            else:
                extents.append((lba, n, 1, len(recipes)))
                pages = read_pages(lba, n)
            for page in pages:
                table, es = parts(page)
                if page[2] in SOUND and open_sounds and page[:2] == b"\x34\x12":
                    table, es = b"", [e[i:i + (PAGE if sound else cut)] for e, sound in sounds_apart(page) for i in range(0, len(e), PAGE if sound else cut)]
                    bare.update((e, True) for e, sound in sounds_apart(page) if sound)
                elif page[2] == TEXTURES and open_textures and page[:2] == b"\x34\x12":
                    table, es = b"", [page]
                    sheets[page] = True
                elif page[2] in SOUND:
                    es = [r for e in es for r in recordings(e)]
                else:
                    es = [x for e in es for x in (cuts.get(e) or cuts.setdefault(e, in_pieces(e, cut, listed)))]
                ids = [known.setdefault(e, len(known)) for e in es]
                if lba in through:
                    often.update(es)
                recipes.append((table, ids))
        at = lba + n

    entries = [e for e in known if e not in bare and e not in sheets]
    blobs, sizes, codes = (), (), None
    with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        if entries:
            rest = [e for e in entries if e not in listed]
            done = dict(zip(rest, squeeze_fast(rest) if fast else pool.map(squeeze, rest)))
            if listed:  # their tables, for all the pack
                codes = lists.tables(listed.values())
                spelt = [lists.codes(c) for c in codes]
                done.update((e, (lists.write(what, codes, spelt), len(e) | LISTS << 24)) for e, what in listed.items())
                extents.append((0xFFFFFFFF, 0, 3, len(plain)))
                plain += bytes(c[v] << 4 | c[v + 1] for c in codes for v in range(0, 256, 2))
            blobs, sizes = zip(*(done[e] for e in entries))
    if quick:
        wanted = {e: seen[zlib.crc32(e)] for e in entries if zlib.crc32(e) in seen}
        whole = 20 + 16 * len(extents) + 12 * len(recipes) + len(plain) + sum(len(t) + 4 * len(i) for t, i in recipes) + 8 * len(known) \
            + sum(map(len, blobs)) + PAGE * len(sheets) + sum(map(len, bare)) + 16 * len(bare) + 8 * len(sheets) + 64 + len(entries)
        if cut < PAGE:  # by pieces it is known which of them are wanted: those only, and they weigh more
            wanted.update({e: wanted[e] * PASSED for e in often if e in wanted})
            often = set()
        # The root: or what all the levels have would take the room, and a level's own things, wanted once in it, would all go slow
        wanted = {e: n ** .5 for e, n in wanted.items()}
        entries, blobs, sizes = choose(entries, blobs, sizes, often, quick - whole, wanted)
        blobs, sizes = tuple(blobs), tuple(sizes)
    entries += list(sheets) + list(bare)  # last, as they are
    blobs = blobs + tuple(map(in_blocks, sheets)) + tuple(bare)
    sizes = sizes + (PAGE | BLOCKS << 24,) * len(sheets) + tuple(map(len, bare))
    number = {e: i for i, e in enumerate(entries)}
    renumber = [number[e] for e in known]
    recipes = [struct.pack("<HH", len(table), len(ids)) + table + struct.pack(f"<{len(ids)}I", *(renumber[i] for i in ids)) for table, ids in recipes]
    head = 20 + 16 * len(extents) + 4 * len(recipes) + 8 * (len(blobs) + 1)
    out = bytearray(struct.pack("<4s4I", b"R64P", disc_sectors, len(extents), len(recipes), len(blobs)))
    pos = head
    for first, n, kind, where in extents:
        out += struct.pack("<4I", first, n, kind, where if kind == 1 else head + where)
    if bare or sheets:  # they start at a multiple of 16 (with quick everything before them is of even length too)
        plain += bytes(-(head + len(plain) + sum(map(len, recipes)) + sum(map(len, blobs[:len(blobs) - len(bare) - len(sheets)]))) % 16)
    pos += len(plain)
    for r in recipes:
        out += struct.pack("<I", pos)
        pos += len(r)
    for z, size in zip(blobs + (b"",), sizes + (0,)):
        out += struct.pack("<II", pos, size)
        pos += len(z)
    out += plain + b"".join(recipes) + b"".join(blobs)
    assert len(out) == pos
    end_line = bytes(16) if sheets else b""
    if bare:
        index, at = [], 0
        for e in bare:
            index.append((sound_sum(e), at // 16, len(e) // 16))
            at += len(e)
        index.sort()
        assert (pos - at) % 16 == 0 and all(a[0] != b[0] for a, b in zip(index, index[1:])), "two recordings with the same sum"
        for sum_, first, n in index:
            out += struct.pack("<4I", sum_ >> 32, sum_ & 0xFFFFFFFF, first, n)
        end_line = struct.pack("<4s3I", b"R64O", pos - at, pos, len(index))
    language_line = struct.pack("<4s3I", b"R64L", sum(1 << LANGUAGES[x] for x in langs), LANGUAGES[langs[0]], 0) if lang and (len(langs) > 1 or sheets) else b""
    if sheets:
        names = [e[4:8] + e[12:16] for e in sheets]
        assert len(set(names)) == len(names), "two pages of textures with the same name and checksum"
        where = len(out)
        out += b"".join(names) + language_line
        out += struct.pack("<4s3I", b"R64T", pos - sum(map(len, bare)) - PAGE * len(sheets), where, len(sheets))
    else:
        out += language_line
    out += end_line

    # Proof: every entry unpacked once (all cores) against the entry it came from; then every sector
    # below the game's end, rebuilt from the recipes and those entries, against the image.
    with concurrent.futures.ProcessPoolExecutor(os.cpu_count() or 2) as procs:
        same = list(procs.map(unpack, blobs, sizes, [codes] * len(blobs), chunksize=64))
    assert all(u == e for u, e in zip(same, entries)), "an entry does not unpack to itself"
    cache = {}
    def rebuilt(p):
        tl, ne = struct.unpack_from("<HH", recipes[p])
        ids = struct.unpack_from(f"<{ne}I", recipes[p], 4 + tl)
        return (recipes[p][4:4 + tl] + b"".join(entries[k] for k in ids)).ljust(PAGE, b"\0")

    for first, n, kind, where in extents:
        if kind == 2:  # the contents only: that they compress to the same bytes is for runtime/test_pack.c to say
            pages, _ = old_pages(b"".join(sector(first + i) for i in range(n)))
            count, = struct.unpack_from("<I", plain, where)
            assert count == len(pages)
            for i, (p, z, page) in enumerate(pages):
                at, much, number = struct.unpack_from("<3I", plain, where + 4 + 12 * i)
                assert (at, much) == (p, z) and rebuilt(number) == page, f"page {i} of the level at {first} differs"
            continue
        for i in range(n):
            if kind == 0:
                got = plain[where + i * 2048:where + (i + 1) * 2048]
            else:
                p = where + i // 32
                if p not in cache:
                    cache.clear()
                    cache[p] = rebuilt(p)
                got = cache[p][(i % 32) * 2048:(i % 32 + 1) * 2048]
            assert got == sector(first + i), f"sector {first + i} differs"
    covered = set(s for first, n, _, _ in extents for s in range(first, first + n))
    assert all(not sector(s).strip(b"\0") for s in range(end) if s not in covered and not any(a <= s < b for a, b in filler))
    with open(sys.argv[2], "wb") as o:
        o.write(out)
    if sheets:
        print(f"{len(sheets)} pages of textures left as they are, {PAGE * len(sheets) / 1e6:.2f} MB")
    if bare:
        print(f"{len(bare)} recordings left as they are, {sum(map(len, bare)) / 1e6:.2f} MB")
    print(f"{len(out) / 1e6:.1f} MB: {len(plain) / 1e6:.1f} plain, {len(recipes)} pages as {sum(map(len, recipes)) / 1e6:.1f} of recipes "
          f"and {len(blobs)} entries in {sum(map(len, blobs)) / 1e6:.1f} (unpacked {sum(map(len, known)) / 1e6:.1f}); "
          + ("every sector checked" if not old else "contents checked: make packcheck compares every sector"))


if __name__ == "__main__":
    main()
