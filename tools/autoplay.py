"""Write an input recording that starts a new game and then plays without looking.

Usage: python -I tools/autoplay.py <out.rec> <frames> [seed]

The first 2,000 frames press Start three times, which takes the game from power-on through
the title screen into a new game. After that the "player" holds a direction for a while,
mostly forwards, and taps jump, spin and the other buttons at random. The same seed always
gives the same recording, so a run can be repeated exactly. Used by tools/sweep.py.
"""
import random
import sys

BITS = dict(select=0, start=3, up=4, right=5, down=6, left=7, l2=8, r2=9, l1=10, r1=11, tri=12, o=13, x=14, sq=15)


def recording(frames, seed=1):
    rng = random.Random(seed)
    pad = [0xFFFF] * frames  # a clear bit is a pressed button

    def press(button, at, hold):
        for f in range(at, min(frames, at + hold)):
            pad[f] &= ~(1 << BITS[button])

    for at in (700, 1000, 1300):
        press("start", at, 4)
    f = 2000
    while f < frames:
        span = rng.randint(15, 120)
        for d in rng.choice((["up"], ["up"], ["up"], ["up", "right"], ["up", "left"], ["right"], ["right"], ["left"], ["down"], [])):
            press(d, f, span)
        for _ in range(rng.randint(0, 3)):
            press(rng.choice(("x", "x", "x", "sq", "sq", "o", "r1", "tri")), f + rng.randint(0, span), rng.randint(2, 25))
        f += span
    return b"".join(v.to_bytes(2, "little") for v in pad)


if __name__ == "__main__":
    with open(sys.argv[1], "wb") as out:
        out.write(recording(int(sys.argv[2]), int(sys.argv[3]) if len(sys.argv) > 3 else 1))
