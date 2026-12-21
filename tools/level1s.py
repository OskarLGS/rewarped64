"""Write level1s.rec: a scripted game from power-on to level 1 of the USA disc, for measuring.

Usage: python -I tools/level1s.py <out.rec>

The recordings the speed figures of the chapters were measured with (level1b.rec and the author's
other games) were played by hand and live on one computer only. This one is written from a few
lines below, so any machine can make it again, byte for byte (docs/06, "A recording anyone can make"):

- frames 700-1,300: Start three times, through the opening screens to the title menu;
- frame 2,700: X on "new game";
- frames 3,500-12,800: X every 200 frames, which moves the opening scenes along;
- frame 13,000: in the first room of the hub, up the stairs (with three jumps) to the five buttons;
- frame 13,300: onto button 1, then into the portal in the middle; level 1 is loaded by frame 14,800;
- frames 14,800-17,000: forwards, jumping every 45 frames. The hero falls once, at about frame 15,400,
  and starts again from the beginning of the level.

Checked on 21-12-2026: the PC and the console's way of running the game (R64_NATIVE=objects
R64_CD=direct R64_HW=direct) show the same place at frames 13,400, 14,200 and 15,000.
Measuring window on the console: a snapshot at frame 14,820, the seven lines from frame 14,940 to 15,300
(the first 60 frames fill the caches).
"""
import sys

BITS = dict(select=0, start=3, up=4, right=5, down=6, left=7, l2=8, r2=9, l1=10, r1=11, tri=12, o=13, x=14, sq=15)
FRAMES = 17000


def recording():
    pad = [0xFFFF] * FRAMES  # a clear bit is a pressed button

    def press(button, at, hold=4):
        for f in range(at, min(FRAMES, at + hold)):
            pad[f] &= ~(1 << BITS[button])

    for at in (700, 1000, 1300):
        press("start", at)
    press("x", 2700)
    press("x", 3500)
    press("start", 3600)
    for at in (4300, 4500, 4700, 4900, 5100):
        press("x", at)
    for at in range(5400, 12801, 200):
        press("x", at)
    press("right", 13000, 40)  # the hub: up the stairs
    press("up", 13000, 300)
    for at in (13090, 13140, 13190):
        press("x", at, 10)
    press("down", 13300, 30)  # button 1
    press("left", 13300, 55)
    press("up", 13420, 50)  # the portal
    press("right", 13420, 35)
    press("up", 14800, 2200)  # level 1
    for at in range(14830, 16951, 45):
        press("x", at, 8)
    return b"".join(v.to_bytes(2, "little") for v in pad)


if __name__ == "__main__":
    with open(sys.argv[1], "wb") as out:
        out.write(recording())
