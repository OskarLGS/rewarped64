"""Turns what the N64 program prints about the controller into a recording, so that a person's game on
the console can be played again, exactly, on the PC (trace.exe ... <out>.rec with R64_STICKS=<out>.sticks)
or on the console (make -C n64 REC=<out>.rec STICKS=<out>.sticks).

Usage: python -I tools/padlog.py <emulator output> <out>.rec

The program prints "pad XXXX from frame N, kind K, sticks a b c d" whenever the buttons, the kind of
controller or a stick change (n64/main.c). Writes <out>.rec (2 bytes a frame, as the PC window writes
input.rec) and <out>.sticks (5 bytes a frame: kind, then the four stick values), up to the last frame
the output reports. Older output, without frame numbers, cannot be turned into a recording.
"""
import re
import sys

LINE = re.compile(r"^pad ([0-9A-F]{4}) from frame (\d+), kind (\d+), sticks (\d+) (\d+) (\d+) (\d+)")
FRAME = re.compile(r"^frame (\d+):")


def main():
    if len(sys.argv) != 3 or not sys.argv[2].endswith(".rec"):
        sys.exit(__doc__.split("\n\n")[1])
    changes, last = [], 0
    with open(sys.argv[1], errors="replace") as f:
        for line in f:
            m = LINE.match(line)
            if m:
                changes.append((int(m[2]), int(m[1], 16), [int(m[i]) for i in range(3, 8)]))
                last = max(last, int(m[2]) + 1)
            m = FRAME.match(line)
            if m:
                last = max(last, int(m[1]))
    if not changes or changes[0][0] != 0:
        sys.exit("no controller lines with frame numbers from frame 0 on: output of an older program?")
    rec, sticks = bytearray(), bytearray()
    for i, (frame, buttons, kind_sticks) in enumerate(changes):
        until = changes[i + 1][0] if i + 1 < len(changes) else last
        for _ in range(frame, until):
            rec += buttons.to_bytes(2, "little")
            sticks += bytes(kind_sticks)
    with open(sys.argv[2], "wb") as o:
        o.write(rec)
    with open(sys.argv[2][:-4] + ".sticks", "wb") as o:
        o.write(sticks)
    print(f"{len(rec) // 2} frames, {len(changes)} changes: {sys.argv[2]} and {sys.argv[2][:-4]}.sticks")


if __name__ == "__main__":
    main()
