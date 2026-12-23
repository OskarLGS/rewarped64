"""Compares the sound a ROM built with -DSOUND_CHECK played with a file of the PC's.

Usage: python -I tools/wavsum.py <what the ROM printed> <file written by the trace with R64_WAV, R64_HALF=1>

The two must start at the same frame (both from power-on, or both from the same snapshot, the trace with R64_LIST=1). The
ROM prints now and then how many values it has played and a sum of them all; here the same sum is worked out."""
import array
import re
import sys


def main():
    with open(sys.argv[1], errors="replace") as f:
        told = [(int(n), int(s, 16)) for n, s in re.findall(r"the first (\d+) sum ([0-9A-F]{8})", f.read())]
    values = array.array("H", open(sys.argv[2], "rb").read())
    if sys.byteorder == "big":
        values.byteswap()
    total, at, same = 2166136261, 0, 0
    for n, s in told:
        if n > len(values):
            break
        for v in values[at:n]:
            total = (total ^ v) * 16777619 & 0xFFFFFFFF
        at = n
        if total != s:
            sys.exit(f"different: something between value {told[same - 1][0] if same else 0} and {n}")
        same += 1
    print(f"the same: {at} values, compared at {same} places" if same else "nothing to compare")


if __name__ == "__main__":
    main()
