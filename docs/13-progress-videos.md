# 13. Progress videos

`tools/video.py` films the N64 build in the emulator, so that the state of the project can be shown and compared from one week to the next.

```sh
export N64_INST=<the N64 tools> ARES=<the emulator>
python3 tools/video.py videos/today.json              # builds, films, and leaves a clean clip
python3 tools/video.py videos/today.json clip         # the clip again, from what was filmed
python3 tools/video.py videos/today.json render       # a whole video: title, panel with the speed, end card
```

What is filmed is in a small file, and everything comes out in a folder beside it with its name:

```json
{ "file": "third-game-demo", "rom": ["IMAGE=../build/usa/nodemo.pack"], "last_frame": 7080, "crop": [124, 84, 768, 576] }
```

`rom` is what `make -C n64` is given (a snapshot, a recording and `EXTRA=-DSHOW_COUNTER` go here too), or `rom_file` a ROM built before, to film an old version beside the new. Left alone, the third game plays its own demo of the first level from about frame 4,000 to 7,000. `last_frame` is where to stop, in frames of the game; `from_second` leaves out the beginning; `crop` is where the picture is on the emulator's screen (x, y, width, height). `render` needs the texts of the video as well: title, news, what comes next, the speed of each version.

## Slow machine, true speed

An emulator on a busy computer goes slower than the console, and not always by the same amount. Filming its window gives a video that is too slow, in fits and starts. But the ROM knows what time it is on the console, and prints it every 60 frames. The screen is filmed with the computer's clock on every picture, the ROM's lines are kept with the time each came, and between the two every filmed picture gets its place in the *console's* time. The video goes at the speed the emulator works out for the console. If fewer than 25 pictures were filmed for each second of the console, the tool says so: film again with less going on.

Two things it does not do. There is no sound: played slower, it comes in pieces. And it is an emulator's idea of the console's speed, not a console's.

The clips show the game. Publishing one is the decision of whoever filmed it; the ROM must never be published.
