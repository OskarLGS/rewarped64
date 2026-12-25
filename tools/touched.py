#!/usr/bin/env python3
"""Which parts of the game's 2 MB are used, from what the PC's trace prints with R64_TOUCHED=<from>,<step> (docs/14):

    python3 -I tools/touched.py <log>...

A line for each log: of its stretches, mean and most, in KB (pieces of 4 KB). And at the end the program's own part, all
logs together: which pieces were ever read or written."""
import re
import sys

EXE, VARS = 0x10000 >> 12, 0x61000 >> 12  # the executable as loaded: 0x51800 bytes from 80010000


def stretches(name):
    line = None
    for l in open(name, errors='replace'):
        if l.startswith('touched '):
            line = l.split()
        elif l.startswith('slots ') and line:
            w = l.split()
            yield int(line[1]), line[3], line[4], (int(w[1], 16) & 0x1FFFFF), [tuple(int(x, 10 if i in (1, 2) else 16) for i, x in enumerate(s.split(','))) for s in w[2:]]
            line = None


def main():
    ever = ['.'] * 512
    print('%-14s %5s %9s %9s %9s %9s | slots: %s' % ('log', 'n', 'exe', 'vars', 'heap', 'stack', 'n, held mean/most, KB touched in held mean/most, in others, written'))
    for name in sys.argv[1:]:
        rows = []
        for frame, level, map_, base, slots in stretches(name):
            kb = lambda a, b, kinds='rwb': 4 * sum(map_[i] in kinds for i in range(a, b))
            for i, c in enumerate(map_):
                if c != '.' and ever[i] != 'b':
                    ever[i] = c if ever[i] in ('.', c) else 'b'
            first, end = base >> 12, (base >> 12) + 16 * len(slots)
            held = others = written = 0
            for n, (state, refs, pins, page, *_) in enumerate(slots):
                t = kb(first + 16 * n, first + 16 * n + 16)
                if state != 1 and refs:
                    held += t
                else:
                    others += t
                written += kb(first + 16 * n, first + 16 * n + 16, 'wb')
            rows.append((kb(EXE, VARS), kb(VARS, 0x6F), kb(0x6F, first), kb(end, 512), len(slots), sum(s[0] != 1 and s[1] != 0 for s in slots), held, others, written, level, frame))
        if not rows:
            continue
        m = lambda k: '%4d/%4d' % (sum(r[k] for r in rows) / len(rows), max(r[k] for r in rows))
        print('%-14s %5d %s %s %s %s | %d-%d, %s, %s, %s, %s' % (re.sub(r'.*/|\.\w+$', '', name), len(rows), m(0), m(1), m(2), m(3), min(r[4] for r in rows), max(r[4] for r in rows), m(5), m(6), m(7), m(8)))
    print('the first 0x6F000 bytes, all logs, 64 KB a line:')
    for i in range(0, 0x6F, 16):
        print('  %08X %s' % (0x80000000 + i * 4096, ''.join(ever[i:i + 16])))


main()
