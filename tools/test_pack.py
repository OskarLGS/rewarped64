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
