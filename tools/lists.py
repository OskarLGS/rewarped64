"""The draw order lists of a level, packed by what they mean (docs/08, "The lists that say everything twice"). Used by tools/pack.py;
the console's reader is unlist() in runtime/pack.c.

An entry of that type is: its head and table; the list of the first place of a camera's path, whole (how many, 0, the polygons); for each
place after it the changes (runtime/n_list_changes.c says how they are read); and the list of the last place, whole again. The game goes along
the path both ways, so each change says what goes away as well as what comes: but who follows the list knows what stands at a place that is
taken out, and at the end knows the last list too. Neither is written here. What is left are small numbers of a few kinds, and each kind has a
table of codes (Huffman's), the same for the whole pack.

A block is a stretch of an entry, 8 KB at most. One that does not start with the entry starts with the list as it is by then.

The bits of a block, the high ones of each byte first; "X" is a code of table X:
  1 it has the entry's start, 1 it has its end, 14 how many items
  with the start: 12 bytes of the entry's head, 16 how many items the entry has
  a list: 12 how many, and for each HI (place of the high byte in a row where the last used go first), 8 the low byte
  for each item of changes: N groups that go, N groups that come, N words of exchanges (254: 12 bits follow)
    each group that goes: OUT how far from the one before (254: 12 bits, and 4 for how many less one; otherwise one goes)
    each group that comes: IN how far (254: 12 bits), MANY less one, and for each HI2, 8
    each exchange: KIND the top five bits (or 64 + five bits, for those counted from the one before), FAR from the one before (254: 11 bits)
  with the start: 14 for each item that is not in the block, its length / 4
  8 how many corrections, and for each 12 which half word, 16 what it is
"""
import struct

TYPE = 4  # of entry
N, HI, OUT, IN, MANY, HI2, KIND, FAR = range(8)
TABLES, LONGEST = 8, 12  # bits of a code
LARGE = 254


class Odd(Exception):
    """Not laid out as the others: to be packed in the usual way."""


def step(now, gone, come, words):
    """The list after some changes, as the game makes it; and what was at the places taken out."""
    out, took, i = [], [], 0
    a = b = 0
    while a < len(gone) or b < len(come):
        g, c = gone[a] - 1 if a < len(gone) else 1 << 20, come[b][0] + len(took) if b < len(come) else 1 << 20
        to = min(g, c)
        if to < i or to > len(now) or to == g and g >= len(now):
            raise Odd
        out += now[i:to]
        i = to
        if g == i:
            took.append(now[i])
            i += 1
            a += 1
        else:
            out.append(come[b][1])
            b += 1
    out += now[i:]
    at = k = 0
    try:
        while k < len(words):
            w = words[k]
            k += 1
            if w == 0xFFFF:
                break
            if w & 0x8000:
                at, apart = w & 0x7FF, w >> 11 & 15
            elif w & 0x4000:
                at, apart = at + (w >> 5 & 0x1FF), (w & 31) + 16
            elif w & 0x2000:
                at = w & 0x7FF
                out[at] ^= w & 0x1800
                continue
            else:
                at, apart = w & 0xFFF, words[k] & 0xFFF
                k += 1
            out[at], out[at + apart + 1] = out[at + apart + 1], out[at]
    except IndexError:
        raise Odd from None
    return out, took


def groups(item, at, end):
    out = []
    while at < end:
        head, = struct.unpack_from("<H", item, at)
        at += 2
        if head == 0xFFFF:
            break
        n = (head >> 12) + 1
        out.append((head & 0xFFF, struct.unpack_from(f"<{n}H", item, at)))
        at += 2 * n
    return out


class Writer:
    def __init__(self):
        self.what = []  # (table or -bits, value)
        self.row = list(range(256))

    def bits(self, n, v):
        self.what.append((-n, v))

    def code(self, table, v, large=0):
        if large and v >= LARGE:
            self.what.append((table, LARGE))
            self.bits(large, v)
        else:
            self.what.append((table, v))

    def name(self, table, v):
        k = self.row.index(v >> 8)
        self.row.insert(0, self.row.pop(k))
        self.code(table, k)
        self.bits(8, v & 255)

    def list(self, names):
        self.bits(12, len(names))
        for v in names:
            self.name(HI, v)


def items_of(entry):
    n, = struct.unpack_from("<I", entry, 12)
    if not 2 < n < 4096 or len(entry) < 20 + 4 * n:
        raise Odd
    at = struct.unpack_from(f"<{n + 1}I", entry, 16)
    if at[0] != 20 + 4 * n or at[-1] != len(entry) or any(b - a < 4 or (b - a) % 4 for a, b in zip(at, at[1:])):
        raise Odd
    return [entry[a:b] for a, b in zip(at, at[1:])]


def whole(item):
    n, kind = struct.unpack_from("<2H", item)
    if kind or len(item) != 4 + (2 * n + 3) // 4 * 4 or n > 2047 or item[4 + 2 * n:].strip(b"\0"):
        raise Odd
    return list(struct.unpack_from(f"<{n}H", item, 4))


def blocks(entry, cut):
    """An entry in stretches of whole items, `cut` bytes at most, and for each what is to be written. Odd: it is not like the others."""
    items = items_of(entry)
    now, last = whole(items[0]), whole(items[-1])
    head = 20 + 4 * len(items)
    parts = -(-(len(entry) + 600) // cut)  # about as long as each other
    out, k = [], 0
    while k < len(items):
        size, first, w = head if not k else 0, k, Writer()
        goal = (len(entry) - sum(len(b) for b, _ in out)) / max(parts - len(out), 1)
        while k < len(items) and size + len(items[k]) <= cut and (size < goal or k == first):
            size += len(items[k])
            k += 1
        if k == first:
            raise Odd
        w.bits(1, first == 0)
        w.bits(1, k == len(items))
        w.bits(14, k - first)
        raw = entry[:head] if not first else b""
        if not first:
            for b in entry[:12]:
                w.bits(8, b)
            w.bits(16, len(items))
        w.list(now)
        made = bytearray(raw)
        for i in range(first, k):
            item = items[i]
            if i in (0, len(items) - 1):
                if i and now != last:
                    raise Odd
                made += item
                continue
            n, one, split, third = struct.unpack_from("<4H", item) if len(item) >= 8 else (0, 0, 0, 0)
            if one != 1 or 4 + 2 * n != len(item) or not 2 <= split <= third <= n:
                raise Odd
            gone, come = groups(item, 8, 4 + 2 * split), groups(item, 4 + 2 * split, 4 + 2 * third)
            words = struct.unpack_from(f"<{n - third}H", item, 4 + 2 * third)
            if words and words[-1] == 0xFFFF:
                words = words[:-1]
            for v in (len(gone), len(come), len(words)):
                w.code(N, v, 12)
            at, places = 0, []
            for p, names in gone:
                if p < at:
                    raise Odd
                if p - at >= LARGE or len(names) > 1:
                    w.code(OUT, LARGE)
                    w.bits(12, p - at)
                    w.bits(4, len(names) - 1)
                else:
                    w.code(OUT, p - at)
                at = p
                places += [p + j for j in range(len(names))]
            at, new = 0, []
            for p, names in come:
                if p < at:
                    raise Odd
                w.code(IN, p - at, 12)
                w.code(MANY, len(names) - 1)
                for v in names:
                    w.name(HI2, v)
                at = p
                new += [(p, v) for v in names]
            at = 0
            for v in words:
                if v & 0xC000 == 0x4000:
                    w.code(KIND, 64 | v & 31)
                    d = v >> 5 & 0x1FF
                    at += d
                else:
                    w.code(KIND, v >> 11)
                    d = (v & 0x7FF) - at & 0x7FF
                    at = v & 0x7FF
                w.code(FAR, d, 11)
            now, took = step(now, places, new, words)
            took = iter(took)
            made += item_of(gone, come, words, took)
        if not first:
            for item in items[k:]:
                if len(item) >= 65536:
                    raise Odd
                w.bits(14, len(item) // 4)
        true = raw + b"".join(items[first:k])
        wrong = [i for i in range(0, len(true), 2) if made[i:i + 2] != true[i:i + 2]] if len(made) == len(true) else [0] * 256
        if len(wrong) > 255:
            raise Odd
        w.bits(8, len(wrong))
        for i in wrong:
            w.bits(12, i // 2)
            w.bits(16, struct.unpack_from("<H", true, i)[0])
        out.append((true, w.what))
    return out


def item_of(gone, come, words, took):
    """An item of changes again, with what goes away taken from the list."""
    parts = [[], [], list(words)]
    for p, names in gone:
        parts[0] += [len(names) - 1 << 12 | p] + [next(took) for _ in names]
    for p, names in come:
        parts[1] += [len(names) - 1 << 12 | p, *names]
    for part in parts:
        if len(part) % 2:
            part.append(0xFFFF)
    a, b, c = map(len, parts)
    return struct.pack(f"<{4 + a + b + c}H", 2 + a + b + c, 1, 2 + a, 2 + a + b, *parts[0], *parts[1], *parts[2])


def lengths(counts):
    """Huffman's lengths for the 256 values of a table, LONGEST at most. Those never seen get none."""
    import heapq
    seen = [(n, v) for v, n in enumerate(counts) if n]
    while True:
        heap = [(n, i, (v,)) for i, (n, v) in enumerate(seen)]
        size, k = [0] * 256, len(heap)
        if k == 1:
            size[seen[0][1]] = 1
        heapq.heapify(heap)
        while len(heap) > 1:
            a, b = heapq.heappop(heap), heapq.heappop(heap)
            for v in a[2] + b[2]:
                size[v] += 1
            heapq.heappush(heap, (a[0] + b[0], k, a[2] + b[2]))
            k += 1
        if max(size) <= LONGEST:
            return size
        seen = [((n + 1) // 2, v) for n, v in seen]  # flatter, until it fits


def codes(size):
    """The code of each value: in order of length, and then of value."""
    out, code, last = [0] * 256, 0, 0
    for n, v in sorted((n, v) for v, n in enumerate(size) if n):
        code <<= n - last
        out[v], last = code, n
        code += 1
    return out


def tables(many):
    """The lengths of the codes of all tables, for these blocks (what blocks() says is to be written)."""
    counts = [[0] * 256 for _ in range(TABLES)]
    for what in many:
        for t, v in what:
            if t >= 0:
                counts[t][v] += 1
    return [lengths(c) for c in counts]


def write(what, size, code):
    held = n = 0
    out = bytearray()
    for t, v in what:
        k = -t if t < 0 else size[t][v]
        held = held << k | (v if t < 0 else code[t][v])
        n += k
        if n > 4096:
            out += (held >> n % 8).to_bytes(n // 8, "big")
            held &= (1 << n % 8) - 1
            n %= 8
    return bytes(out + (held << -n % 8).to_bytes((n + 7) // 8, "big"))


def read(z, length, size):
    """A block again."""
    find = [{(n, c): v for v, (n, c) in enumerate(zip(size[t], codes(size[t]))) if n} for t in range(TABLES)]
    held, at, row = int.from_bytes(z, "big"), len(z) * 8, list(range(256))

    def bits(n):
        nonlocal at
        at -= n
        return held >> at & (1 << n) - 1

    # one number as long as the block is slow to look into: a window of it
    near, left = 0, 0
    pos = 0

    def bits(n):  # noqa: F811
        nonlocal near, left, pos
        while left < n:
            near, left, pos = near << 8 | (z[pos] if pos < len(z) else 0), left + 8, pos + 1
        left -= n
        v = near >> left
        near &= (1 << left) - 1
        return v

    def code(t, large=0):
        n = c = 0
        f = find[t]
        while True:
            c, n = c << 1 | bits(1), n + 1
            if (n, c) in f:
                v = f[n, c]
                return bits(large) if large and v == LARGE else v

    def name(t):
        k = code(t)
        row.insert(0, row.pop(k))
        return row[0] << 8 | bits(8)

    first, last, n = bits(1), bits(1), bits(14)
    out, table = bytearray(), []
    if first:
        head = bytes(bits(8) for _ in range(12))
        total = bits(16)
        table.append(20 + 4 * total)
    now = [name(HI) for _ in range(bits(12))]

    def add(item):
        out.extend(item)
        table.append(table[-1] + len(item) if first else 0)

    def full():
        return struct.pack(f"<2H{len(now)}H", len(now), 0, *now) + bytes(2 * (len(now) % 2))
    if first:
        add(full())
    for _ in range(n - first - last):
        many = [code(N, 12) for _ in range(3)]
        gone, come, words, p = [], [], [], 0
        for _ in range(many[0]):
            d, k = code(OUT), 1
            if d == LARGE:
                d, k = bits(12), bits(4) + 1
            p += d
            gone.append((p, (0,) * k))
        p = 0
        for _ in range(many[1]):
            p += code(IN, 12)
            come.append((p, [name(HI2) for _ in range(code(MANY) + 1)]))
        p = 0
        for _ in range(many[2]):
            k, d = code(KIND), code(FAR, 11)
            p = p + d if k >= 64 else p + d & 0x7FF
            words.append(0x4000 | d << 5 | k & 31 if k >= 64 else k << 11 | p)
        now, took = step(now, [p + j for p, v in gone for j in range(len(v))], [(p, v) for p, names in come for v in names], words)
        add(item_of(gone, come, words, iter(took)))
    if last:
        add(full())
    if first:
        while len(table) < total + 1:
            table.append(table[-1] + 4 * bits(14))
        out[:0] = head + struct.pack(f"<{total + 2}I", total, *table)
    for _ in range(bits(8)):
        i = bits(12)
        struct.pack_into("<H", out, 2 * i, bits(16))
    assert len(out) == length
    return bytes(out)
