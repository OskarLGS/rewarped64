"""Packs a disc image into a small file the programs can read in place of the image.

Usage: python -I tools/pack.py <image>.bin <out>.pack [nodemo | only=en|es|fr|de|it]

nodemo also closes the hidden way into the other game's demo, whose files are left out anyway.
only= does that too and keeps one language of the European disc (see one_language below).

What goes in: the game's own files only (the demo of another game and the padding are left
out: reading them gives zeros). Level files are not stored as files. The game reads them as
64 KB pages; a page is a small table followed by entries, and the same entry sits in the
pages of several levels. The pack keeps each distinct entry once, compressed (LZMA, 64 KB
window), and a recipe per page: its table and which entries follow. runtime/pack.c rebuilds
a page when one of its sectors is asked for. Nothing the game reads changes: before it
finishes, this script rebuilds every sector from the pack and compares it with the image
(with an option: the image with the changes that option makes).

Layout (little-endian words): "R64P", sectors on the disc, extents, pages, entries; then
  extents: first sector, sectors, kind (0 plain, 1 pages), where (byte offset / first page)
  pages:   byte offset of the recipe: table length, entry count, the table, entry numbers
  entries: byte offset, unpacked length (packed length = distance to the next offset;
           equal lengths mean it is stored as it is)
"""
import hashlib
import lzma
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # the tools run with python -I
import isols  # noqa: E402
from trimdisc import GAME  # noqa: E402

PAGE = 0x10000
FILTERS = [{"id": lzma.FILTER_LZMA1, "dict_size": PAGE, "lc": 3, "lp": 0, "pb": 2, "preset": 9}]


def parts(page):
    """Table and entries of a page; a page not laid out like that is one entry with no table."""
    magic, kind, _, n = struct.unpack_from("<HHII", page)
    if magic == 0x1234 and kind != 1 and 0 < n < 4096:
        offs = struct.unpack_from(f"<{n + 1}I", page, 16)
        if offs[0] == 16 + 4 * (n + 1) and all(a <= b for a, b in zip(offs, offs[1:])) and offs[-1] <= PAGE \
                and not page[offs[-1]:].strip(b"\0"):
            return page[:offs[0]], [page[a:b] for a, b in zip(offs, offs[1:])]
    return b"", [page.rstrip(b"\0")]


def unpack(blob, size):
    return blob if len(blob) == size else lzma.decompress(blob, lzma.FORMAT_RAW, filters=FILTERS)[:size]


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
    """The pages of a level file with only that language in them; every entry keeps its size and place."""
    spoken = {}  # what is said -> the letters it is said in. Not everything is speech in five
    for p in pages:  # languages: the opening's, one file per language, and some of the title's
        for a, _ in places(p) if p[2] == SPEECH else []:
            name = struct.unpack_from("<I", p, a + 4)[0]
            spoken.setdefault(name & 0x1FFFFFF, set()).add(letter(name))
    others, out = set(LETTERS.values()), []
    for p in pages:
        new = bytearray(p)
        for a, b in places(p):
            name, kind = struct.unpack_from("<2I", p, a + 4)
            if p[2] == SPEECH:
                said = spoken[name & 0x1FFFFFF]
                if others < said:
                    assert len(said) == 5, "speech in other languages than the five known"
                    if letter(name) != LETTERS.get(lang, *said - others):
                        new[a:b] = hush(p[a:b])
            elif kind == SCRIPT:
                code, end = struct.unpack_from("<2I", p, a + 20)  # the second item
                for i in range(a + code, a + end, 4):
                    if p[i:i + 4] == ASK:
                        struct.pack_into("<I", new, i, 0x11800E1F | LANGUAGES[lang] << 12)
        out.append(bytes(new))
    return out


def main():
    f = open(sys.argv[1], "rb")
    option = sys.argv[3] if len(sys.argv) > 3 else ""
    lang = option[5:] if option.startswith("only=") else ""
    if len(sys.argv) > 4 or option not in ("", "nodemo") and lang not in LANGUAGES:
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
    assert all(n % 32 == 0 for _, n in levels)

    if option:
        lba, n = next((lba, n) for name, lba, n in game if name.endswith("S000003C.NSF"))
        title = b"".join(read_pages(lba, n))
        assert title.count(QUESTION) == 1, "the hidden way in is not where it was on the discs known"
        title = title.replace(QUESTION, NEVER)
        if lang:
            assert title.count(THIRD_LINE[0]) == 4 and title.count(LAST_LINE[0]) == 1, "not the European disc, the one with five languages"
            title = title.replace(*THIRD_LINE).replace(*LAST_LINE)
        change(lba, [title[i:i + PAGE] for i in range(0, len(title), PAGE)])
    if lang:
        where = {name[-12:]: (lba, n) for name, lba, n in game}
        openings = [where[f"S00000{x}.NSF"] for x in OPENINGS.values()]
        assert len(set(n for _, n in openings)) == 1
        kept = read_pages(*where[f"S00000{OPENINGS[lang]}.NSF"])
        for lba, _ in openings:  # the five indexes are equal already
            change(lba, kept)
        for lba, n in levels:
            change(lba, one_language(read_pages(lba, n), lang))
    extents, plain, recipes, blobs, sizes, known = [], bytearray(), [], [], [], {}
    at = 0
    for lba, n in levels + [(end, 0)]:
        run = []  # plain sectors before this level file, runs of zeros left out
        for s in range(at, lba + 1):
            d = sector(s) if s < lba else b""
            if d.strip(b"\0"):
                run.append(d)
            elif run:
                extents.append((s - len(run), len(run), 0, len(plain)))
                plain += b"".join(run)
                run = []
        if n:
            extents.append((lba, n, 1, len(recipes)))
            for p in range(n // 32):
                page = b"".join(sector(lba + p * 32 + i) for i in range(32))
                table, es = parts(page)
                ids = []
                for e in es:
                    key = hashlib.md5(e).digest()
                    if key not in known:
                        known[key] = len(blobs)
                        z = lzma.compress(e, lzma.FORMAT_RAW, filters=FILTERS)
                        blobs.append(z if len(z) < len(e) else e)
                        sizes.append(len(e))
                    ids.append(known[key])
                recipes.append(struct.pack("<HH", len(table), len(ids)) + table + struct.pack(f"<{len(ids)}I", *ids))
        at = lba + n

    head = 20 + 16 * len(extents) + 4 * len(recipes) + 8 * (len(blobs) + 1)
    out = bytearray(struct.pack("<4s4I", b"R64P", disc_sectors, len(extents), len(recipes), len(blobs)))
    pos = head
    for first, n, kind, where in extents:
        out += struct.pack("<4I", first, n, kind, where if kind else head + where)
    pos += len(plain)
    for r in recipes:
        out += struct.pack("<I", pos)
        pos += len(r)
    for z, size in zip(blobs + [b""], sizes + [0]):
        out += struct.pack("<II", pos, size)
        pos += len(z)
    out += plain + b"".join(recipes) + b"".join(blobs)
    assert len(out) == pos

    # Proof: every sector below the game's end, rebuilt from the pack alone, against the image.
    cache = {}
    for first, n, kind, where in extents:
        for i in range(n):
            if kind == 0:
                got = plain[where + i * 2048:where + (i + 1) * 2048]
            else:
                p = where + i // 32
                if p not in cache:
                    cache.clear()
                    tl, ne = struct.unpack_from("<HH", recipes[p])
                    ids = struct.unpack_from(f"<{ne}I", recipes[p], 4 + tl)
                    cache[p] = (recipes[p][4:4 + tl] + b"".join(unpack(blobs[k], sizes[k]) for k in ids)).ljust(PAGE, b"\0")
                got = cache[p][(i % 32) * 2048:(i % 32 + 1) * 2048]
            assert got == sector(first + i), f"sector {first + i} differs"
    covered = set(s for first, n, _, _ in extents for s in range(first, first + n))
    assert all(not sector(s).strip(b"\0") for s in range(end) if s not in covered)
    with open(sys.argv[2], "wb") as o:
        o.write(out)
    print(f"{len(out) / 1e6:.1f} MB: {len(plain) / 1e6:.1f} plain, {len(recipes)} pages as {sum(map(len, recipes)) / 1e6:.1f} of recipes "
          f"and {len(blobs)} entries in {sum(map(len, blobs)) / 1e6:.1f} (unpacked {sum(sizes) / 1e6:.1f}); every sector checked")


if __name__ == "__main__":
    main()
