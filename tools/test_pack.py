"""Check of pack.py's only= option on made-up pages (no disc needed).

Usage: python -I tools/test_pack.py
"""
import os
import struct
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))  # the tools run with python -I
import pack  # noqa: E402

ALPHABET = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_!"


def entry(name, kind, *items):
    word = 1 | sum(ALPHABET.index(c) << s for c, s in zip(name, (25, 19, 13, 7, 1)))
    ends = [16 + 4 * (len(items) + 1)]
    for i in items:
        ends.append(ends[-1] + len(i))
    return struct.pack(f"<4I{len(ends)}I", 0x100FFFF, word, kind, len(items), *ends) + b"".join(items)


def page(kind, gap, *entries):
    offs = [16 + 4 * (len(entries) + 1) + gap]
    for e in entries:
        offs.append(offs[-1] + len(e))
    p = struct.pack(f"<2H{3 + len(offs)}I", 0x1234, kind, 1, len(entries), 0, *offs) + bytes(gap) + b"".join(entries)
    return pack.seal(p.ljust(pack.PAGE, b"\0"))


def words(*w):
    return struct.pack(f"<{len(w)}I", *w)


SOUND = b"".join(bytes([0x2C, flag]) + b"\x5A" * 14 for flag in (0, 0, 0, 1, 7))
QUIET = b"".join(bytes([0, flag]) + bytes(14) for flag in (0, 0, 0, 1, 7))
ASK, DATA = 0x1FBE0897, 0x1FBE0897  # the same word is a question in the script and nothing in particular elsewhere

for english in "EUT":  # the three letters the game uses for it
    letters = {"en": english, "es": "S", "fr": "F", "de": "G", "it": "I"}
    names = [x + "10AO" for x in letters.values()] + ["T00AO", "S77AO"]  # the last two are not in five languages
    speech = [page(pack.SPEECH, 4, *[entry(n, 20, SOUND) for n in some]) for some in (names[:3], names[3:])]
    script = page(0, 0, entry("TestC", pack.SCRIPT, words(DATA), words(1, ASK, 2, ASK), words(DATA)), entry("TestD", 3, words(1), words(DATA)))
    for lang, code in pack.LANGUAGES.items():
        new = pack.one_language(speech + [script], lang)
        got = [p[a + 24:b] for p in new[:2] for a, b in pack.places(p)]
        assert got == [SOUND if n[0] == letters[lang] or n in names[5:] else QUIET for n in names], (lang, english)
        for was, p in zip(speech + [script], new):
            assert len(p) == pack.PAGE and p[:pack.places(p)[0][0]] == was[:pack.places(was)[0][0]]
        say = 0x11800E1F | code << 12
        assert new[2] == script.replace(words(1, ASK, 2, ASK), words(1, say, 2, say)), lang
        assert pack.seal(pack.seal(new[2])) == pack.seal(new[2]) != new[2]
print("pack.py: one language kept, the rest silent, every size the same")

# Cutting into recordings and the compressor's settings: nothing may be lost, whatever the entry holds.
one, two = SOUND[:64], bytes([0x13, 2]) + b"\x77" * 14 + bytes([0x13, 3]) + b"\x66" * 14
assert pack.recordings(b"head" + one + two) == [b"head" + one, two]
assert pack.recordings(b"other" + two + one + b"end")[1:] == [one, b"end"]
for e in (b"", b"x", bytes(range(256)) * 3, words(*range(0, 90000, 7)), one * 50):
    assert b"".join(pack.recordings(e)) == e
    assert pack.unpack(*pack.squeeze(e)) == e
assert {pack.squeeze(words(*range(0, 90000, 7)))[1] >> 24} != {0}, "other settings than the usual ones are never used"
print("pack.py: recordings cut and put back, every setting of the compressor undone")

# Recordings left as they are: cut from what the game uploads, they still add up to the page, and each is found alone.
loud = lambda n, flag: b"".join(bytes([0x1C, 0]) + bytes([n]) * 14 for _ in range(n)) + bytes([0x1C, flag]) + bytes([n]) * 14
a, b, c = loud(3, 1), loud(5, 7), loud(9, 1)
effects = page(pack.SOUND[0], 0, *[entry(f"s{i}AA0", 12, x + bytes(8)) for i, x in enumerate((a, b, c, a))])
effects = page(pack.SOUND[0], -(pack.places(effects)[0][0] + 24) % 16, *[entry(f"s{i}AA0", 12, x + bytes(8)) for i, x in enumerate((a, b, c, a))])
music = page(pack.SOUND[1], 0, entry("i0AA0", 14, bytes(8), b + bytes(32) + c + a[:16]))
for p, all_ in ((effects, [a, b, c, a]), (music, [b, c, a[:16]])):
    got = pack.sounds_apart(p)
    assert b"".join(e for e, _ in got) == p.rstrip(b"\0") or b"".join(e for e, _ in got).ljust(pack.PAGE, b"\0") == p
    assert [e for e, sound in got if sound] == all_, [(len(e), s) for e, s in got]
print("pack.py: recordings apart, the same page")

sheet = bytes(i * 7 + (i >> 8) & 255 for i in range(pack.PAGE))
assert pack.in_blocks(pack.in_blocks(sheet), back=True) == sheet != pack.in_blocks(sheet)
assert pack.in_blocks(sheet)[16:32] == sheet[512:528]  # the row below comes next
print("pack.py: a page of textures in blocks and back")

# Draw order lists: a made-up path, whose changes are written without what follows from the list itself; and entries that are something else.
import random  # noqa: E402
import lists  # noqa: E402
dice = random.Random(8)
now = dice.sample(range(0x7000), 90)
full = lambda names: struct.pack(f"<2H{len(names)}H", len(names), 0, *names) + bytes(2 * (len(names) % 2))
items = [full(now)]
for _ in range(120):
    gone = [(p, (0,)) for p in sorted(dice.sample(range(1, len(now) + 1), 9))]
    come = [(p, tuple(dice.sample(range(0x7000, 0x7800), n))) for p, n in zip(sorted(dice.sample(range(0, len(now) - 9), 6)), (1, 2, 1, 3, 1, 1))]
    marks = [0x8000 | 2 << 11 | 5, 0x4000 | 3 << 5 | 1, 0x2000 | 0x800 | 7, 40, 30]  # the four ways of an exchange
    now, took = lists.step(now, [p for p, _ in gone], [(p, v) for p, names in come for v in names], marks)
    items.append(lists.item_of(gone, come, marks, iter(took)))
items.append(full(now))
at = [20 + 4 * len(items)]
for i in items:
    at.append(at[-1] + len(i))
path = words(0x100FFFF, 0x1234567, lists.TYPE, len(items), *at) + b"".join(items)
odd = bytearray(path)
odd[at[1] + 10] ^= 1  # one name that is not the one in the list
for e in (path, bytes(odd)):
    listed = {}
    some = pack.in_pieces(e, pack.CUT, listed)
    assert b"".join(some) == e and max(map(len, some)) <= pack.CUT and list(listed) == some and len(some) > 1
    codes = lists.tables(listed.values())
    short = [lists.write(what, codes, [lists.codes(c) for c in codes]) for what in listed.values()]
    assert [pack.unpack(z, len(b) | pack.LISTS << 24, codes) for z, b in zip(short, some)] == some and sum(map(len, short)) < len(e) * .7
for e in (path[:-4], path[:8] + words(3) + path[12:], words(1, 2, lists.TYPE, 1, 24, 28, 0)):
    listed = {}
    assert b"".join(pack.in_pieces(e, pack.CUT, listed)) == e and not listed
print("pack.py: draw order lists without what they repeat, and back")
