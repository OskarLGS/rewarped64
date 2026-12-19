# 5. Testing every level without playing

Chapter 4 ended with translated code and interpreter agreeing over one played level. A game has more than one level, and the others hold surprises: vehicles, water, bosses, each with drawing and movement code that the first level never touches. Somebody could play through all of it by hand, record it, and replay it in both engines. This chapter does it without anybody playing.

## Getting into a level nobody played to

The idea: let the game start loading something, and at that moment change *what* it loads.

Finding that moment took three small tools, all added to the trace program, none specific to this game:

1. **Which file is being read, and when.** The disc drive replacement can log every read (`R64_CDLOG`); matching the sector numbers against the file list of chapter 1 gives a timeline of a recorded session: title screen file, opening scene file, hub file, level file.
2. **Where the level number lives.** Level files are numbered, so somewhere in memory there is a variable holding the number of the level in play. Dump the whole memory at six moments of the session when the answer is known (`R64_RAM`), and look for the addresses that hold the right number in all six. Two addresses survived.
3. **Who writes it.** The interpreter can report every store to a given address (`R64_STORES`). That pointed at one function, called once per load, that receives the level number in a register.

With the function known, the last tool does the swap: `R64_POKE=address,register,value,skip` tells the interpreter to overwrite a register when execution reaches an address, after letting it pass a number of times. The trace runs in the interpreter until the swap has happened (translated code has no such hook, and should not have), then goes on in whichever engine is being tested; the two keep the same time, so mixing them changes nothing.

The first version swapped the level inside a session played by hand. The second needs no session at all. Pressing Start three times takes the game from power-on into a new game, whose first act is to load the opening scene: that load is the one swapped. The game arrives in the chosen level as if it were the start of a new game.

## A player who does not look

Somebody still has to hold the controller. `tools/autoplay.py` writes an input recording from a random number generator: hold a direction for a while, mostly forwards, and tap jump, spin and the other buttons now and then. The same seed gives the same recording, so every run can be repeated exactly.

This player walks into things, falls into holes, loses his lives and ends at the "continue?" screen. For a test that is fine. Every level gets loaded, drawn, simulated and heard for a few minutes, and whatever happens, it must happen identically in both engines.

`tools/sweep.py` does this for every level file on the disc, in both engines, several at a time, and prints for each one whether the final states agree and how many instructions the interpreter had to run on its own in the translated run. Since nothing in it comes from a person, anyone with the disc can repeat it.

## What is in each level file

A side product worth writing down: the level files are only numbered, and now each can be looked at. This is what each one holds on the American disc, described from one picture taken about half a minute after the load. The numbers are the file names (`S00000xx.NSF`), in hexadecimal; they are not the order the game presents its levels in.

| File | What it is |
|---|---|
| 02 | The hub: a round platform with numbered buttons, one per level |
| 03 | Boss fight in an ice cave |
| 04 | Boss fight in a great hall |
| 05 | Boss fight on the moon, against a giant machine |
| 06 | Boss fight in a Roman arena |
| 07 | Boss fight in a green underground chamber (the last one, by the look of it) |
| 0A | Riding an animal along the Great Wall, by day (played as the hero's sister) |
| 0B | Medieval village: the first level, the one played by hand |
| 0C | A dark level where only the hero's surroundings are lit |
| 0D | Jet ski on the open sea |
| 0E | Under water, with diving gear |
| 0F | Medieval village, another one |
| 10 | Another dark level |
| 11 | Riding along the Great Wall, by night |
| 12 | On foot among desert ruins and stone figures |
| 13 | Biplane fight over green country |
| 14 | Motorbike race on a desert road, at dusk |
| 15 | Motorbike race, by night |
| 16 | On foot through an Arabian town, by day |
| 17 | Biplane fight above the clouds |
| 18 | On foot inside an Egyptian tomb |
| 19 | Jet ski, another one |
| 1A | Arabian town, by night |
| 1B | On foot in a city of the future |
| 1C | Under water, another one |
| 1D | Medieval village in bad weather |
| 1E | Egyptian tomb, another one |
| 1F | Flying over a desert |
| 20 | Motorbike race, another one |
| 21 | Jet ski at sunset |
| 22 | A tomb of blue stone |
| 23 | City of the future, another one |
| 24 | On foot among ruins at dusk |
| 25 | Motorbike on a chequered floor in the dark (a hidden level, by the look of it) |
| 26 | Prehistoric: lava, and something large chasing the hero |
| 27 | Jet ski at dusk |
| 28 | The opening scene |
| 29 | The credits |
| 2A | A short scene seen through a round window |
| 3A | A scene between hub and level; it hands on to the level by itself |
| 3B | The "continue?" screen |
| 3C | The title screen and its menu |

So the 42 files are 30 levels, 5 boss fights, the hub, and 6 files of screens and scenes. Many kinds of play share one engine: on foot, riding, diving, jet ski, motorbike, aircraft, boss arenas, and dark levels with their own lighting.

## What it found


The first sweep covered the 42 files of the American disc.

**No difference anywhere.** In every file the translated code and the interpreter ended in the same state, and nothing stopped with an error. The pictures show what they should: every kind of level draws.

**Code the translator had missed**, in seven files. The trace can write down exactly which instructions the interpreter ran (`R64_PROFILE`), which turns "something is missing" into an address:

- *The water.* The two diving levels kept the interpreter busy with over a hundred million instructions each, all in one 1.5 KB stretch of the executable that chapter 2 had listed as "valid code that nothing reaches". It is reached through a table of addresses that the code builds for itself, pointing into the middle of a routine. The function finder already collected addresses built in code, but only believed those that sat right behind the end of another function. Dropping that condition (the guess is still tested, as all guesses are) found this code and a few more pieces used by the title screen, the opening scene and two other levels.
- *The doors of the extra code file.* The "continue?" screen left 1,575 instructions. The small code file of chapter 4 opens with a table of pointers into itself; the program enters through them, and the tiny pieces they point at were not found by following calls. The table is now read as well.

After both, the interpreter has nothing left to run in any of the 42 files.

**Other things measured on the way.** With the checks of chapter 3 switched on, no addition or subtraction overflows in the recorded sessions (on the console those would trap; neither engine imitates that), and the game never uses the sound chip's noise, pitch modulation or volume sweeps.

## What this does not show

- That the picture and sound are *right*. Both engines share the graphics and sound chips, so a mistake there is the same mistake twice. Pictures were looked at; nothing checks them automatically.
- The far end of any level. The blind player dies early, so the test covers how each level starts, not how it ends; bosses are met but never beaten.
- What only a person would notice: timing by feel, a sound that is slightly off.

It does show that entering any level from a cold start works, that every kind of level runs for minutes without stopping, and that the translation is exact there. To run it:

```sh
python -I tools/sweep.py build/pc/trace.exe extracted/usa/<executable> "<image>.bin" <load function>
make check IMAGE="<image>.bin" REC=<recording>     # the same comparison for one recorded session
```
