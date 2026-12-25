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


The first sweep covered the 42 files of the American disc, entered from a session played by hand.

**No difference anywhere.** In every file the translated code and the interpreter ended in the same state, and nothing stopped with an error. The pictures show what they should: every kind of level draws.

**Code the translator had missed**, in seven files. The trace can write down exactly which instructions the interpreter ran (`R64_PROFILE`), which turns "something is missing" into an address:

- *The water.* The two diving levels kept the interpreter busy with over a hundred million instructions each, all in one 1.5 KB stretch of the executable that chapter 2 had listed as "valid code that nothing reaches". It is reached through a table of addresses that the code builds for itself, pointing into the middle of a routine. The function finder already collected addresses built in code, but only believed those that sat right behind the end of another function. Dropping that condition (the guess is still tested, as all guesses are) found this code and a few more pieces used by the title screen, the opening scene and two other levels.
- *The doors of the extra code file.* The "continue?" screen left 1,575 instructions. The small code file of chapter 4 opens with a table of pointers into itself; the program enters through them, and the tiny pieces they point at were not found by following calls. The table is now read as well.

After both, the interpreter has nothing left to run in any of the 42 files.

**Other things measured on the way.** With the checks of chapter 3 switched on, no addition or subtraction overflows in the recorded sessions (on the console those would trap; neither engine imitates that), and the game never uses the sound chip's noise, pitch modulation or volume sweeps.

## All four discs

The sweep needs one fact about a disc: where its level-loading function is. The four executables are the same program built four times, so the function was found in the other three by looking for the American one's instructions with everything that moves between builds (addresses, offsets) masked out. In the European executable the function starts differently, and the best partial match had to be taken.

| Disc | Level files | Final states agree | Left to the interpreter (at the time) |
|---|---|---|---|
| SCUS-94244 | 42 | all 42 | nothing |
| SCES-01420 | 46 | all 46 | nothing |
| SCPS-10073 | 42 | all 42 | nothing |
| PAPX-90070 (demo) | 14 | all 14 | nothing |

*(Since level-file code switched to grouped runs, see "Making the tests quicker" below for why some instructions are handed back to the interpreter while states still match.)*

Every file ends in a different state from every other on the same disc, which is the cheap proof that the swap really happened each time. That check exists because the first Japanese sweep had "passed" with 42 identical states: it had been run with a program built before the swap existed, and was comparing the same title screen with itself 42 times. A test that cannot fail is not a test; looking at the numbers it produces, not only at its verdict, is what caught it.

## How much of the code has run at all

Two engines agreeing says the translation is right *where execution went*. It says nothing about code that never ran. The interpreter can keep a record of every instruction it executes (`R64_COVER`), and the sweep can add those records up over all levels (`cover=<file>`) and compare them with the list of instructions the function finder reached.

On the American disc, one sweep (42 files, 12,000 frames each): **74.7% of the executable's instructions ran, in 870 of its 1,296 functions.** The 426 functions never entered are not spread evenly:

| Part of the executable | Never-entered functions | Their share of that part's instructions |
|---|---|---|
| The game's own code | 134 | 9% |
| The hand-written drawing code | 15 | 3% |
| The libraries linked into it | 277 | 25% |

The libraries are the expected case: a program uses a fraction of what its libraries offer, and the rest is linked in anyway. The game's own unvisited code is what a blind player cannot reach: saving, endings, bonus stages, whatever lies deep in a level. Adding a session played by hand and a second sweep with another seed and longer runs raised the total to 76.8% and 889 functions; it grows slowly, as it should, since each new run mostly repeats the others.

The number to remember is the other side: about a quarter of the translated instructions are never reached by playing this way. The next section goes after them by other means. The list of never-entered functions (`build/<disc>/never-entered.txt`) is the to-do list for whoever plays next.

## Testing the code nobody reaches

The last quarter will not be reached by playing blind, and some of it (the ending, say) is hours of skilled play away. But the question being asked of the translator does not need a game in progress. It is: *given the same starting state, do these instructions do the same thing in both engines?* Any starting state will do. Even a meaningless one.

So `tools/fuzz.py` makes states up. It loads the executable, fills the registers and the free memory with plausible nonsense (small numbers, addresses that point into memory, the odd wild value), sets the program counter to the start of a function, and lets it run for at most one video frame, once in each engine. What the function computes means nothing. The two final states must still be identical, or both must stop with the same error. Then the next function, and the same again with different nonsense.

This is cheap (a minute for every function of the executable, four situations each) and it found things on its first run that hours of recorded play had not:

- **Data dressed as code.** A few "functions" were really tables whose bytes happen to decode as instructions, including some words the translator had no C for. The translator wrote "stop with an error" there, while the interpreter, more lenient about one family of branches, carried on. Nothing ever runs those tables, so the game never showed it; but two engines with two opinions is exactly what should not exist. Now a function containing such a word is left whole to the interpreter. That moved seven "functions" out of the translation: 1,228 of 1,296 remain, and the 68 left over are data.
- **A hole in the comparison itself.** When a run stopped just after a load from memory, the value still on its way into the register (the load delay of chapter 4) was kept in a different place by each engine, outside the state being compared. In real play a run never stops there without an interrupt putting the value in place first. The test did, and the comparison now includes it.
- **The limit of translating ahead of time.** In some made-up situations a function with a wild pointer writes over the program's own instructions. The interpreter then executes the new words; the translated code, fixed when it was built, executes the old ones. No translator of this kind can follow that, so those runs are set aside as not comparable. What matters is whether the *game* ever does it, and that can be measured: the trace now counts the translated instructions that were overwritten by the end of a run. Over a complete played level: none.

Starting only where functions begin still leaves the insides of many functions untouched, because a function fed nonsense tends to notice and give up early. The translated code can be entered at the start of any block (chapter 4), so the test can start there too: 14,745 starting points instead of 1,296.

Two refinements were needed before the numbers meant what they seemed to:

- **Runs that end in an error count.** A run where both engines stop with the same error is a perfectly good comparison, but at first such runs were not adding to the record of what had been executed, because the record was written at the normal end of the program. It is now written on the way out, whatever the way.
- **Short runs.** A whole frame of nonsense is long enough for some library routines to wipe half of memory, program included, which makes the run useless. Stopping after a few hundred instructions instead (`short=512`) lets the same starting point count before the damage is done.

| Test (American disc) | Differences | Instructions of the executable that ran |
|---|---|---|
| Level sweeps and one played session | 0 | 76.9% |
| Every function, 16 situations each | 0 | 66.5% |
| Every block, 4 situations each, plus 2 short ones | 0 | 99.4% |
| All together | 0 | 99.7% |

The missing 0.3% is almost all the data mentioned above, which is not translated. Of the 76,817 translated instructions, **seven** have never run in a comparable test: one is dead code (it sits right behind a trap that stops the program, and nothing jumps to it), and six are a single block that loads two values and calls a library routine which, given made-up values, overwrites tens of thousands of instructions within a few hundred steps, every time. The block itself is as plain as code gets.

The code from level files gets the same treatment (`levels=`): each piece is placed in memory and entered at every one of its instructions.

| Disc | Executable: blocks tested, differences | Level-file code: entry points, differences, share that ran |
|---|---|---|
| SCUS-94244 | 14,745, none | 33,685, none, 100% |
| SCES-01420 | 14,770, none | 33,961, none, 100% |
| SCPS-10073 | 14,795, none | 33,228, none, 99.9% |
| PAPX-90070 (demo) | 14,785, none | 20,268, none, 99.8% |

To see that the test can fail, one line of the translator was broken on purpose (exclusive-or turned into or) and everything rebuilt: differences appeared at once. A test that has never been seen failing has not been shown to test anything.

Two kinds of evidence now cover the translation: real situations for three quarters of it, and made-up ones for practically all of it. They are not the same kind. Made-up states prove that each piece of translated code computes what the interpreter computes; only real play shows that the pieces are entered the way the game really enters them, and that what both engines compute is what the original machine would have.

## Programs that know the right answer

Every test so far compares our two engines with each other, or our two drawing roads with each other. If the imitated hardware is wrong, both sides are wrong the same way and nothing notices. What is missing is a third opinion: a real console.

There are free programs written for exactly that. People who write PSX emulators have collected small test programs (Jakub Czekański's `ps1-tests`, under the MIT licence) that poke one piece of the hardware at a time and print what they got next to what a real console gave. They are not part of this repo: they were downloaded into a folder of their own, and only what we learnt from them came here. Another agent (Antigravity, 20-12-2026) ran seventeen of them through the trace, each in both engines.

Two small changes were needed before they would start at all. A program that is not the game may leave its stack pointer at zero and count on the console's start-up code to set one, so ours does what that code does. And the trace takes a disc image; given none, opening it as a packed disc must say "not a pack" instead of stopping.

What they showed:

- **A real mistake in the 3D coprocessor.** When a point is projected, the coprocessor works out its place on the screen in a wide register and raises a flag if the number did not fit. We raised it for the vertical place and forgot the horizontal one. The test of our own coprocessor (`runtime/test_gte.c`) had the same gap, because it was written from the same reading of the documents, so it agreed. The free program's 51st test caught it; with the line added, all 250 of its tests of the coprocessor pass. The flag only goes up for a point some fifty screens or more to the side, and the game's recorded sessions never get there: `make check` over `level1s.rec` ends in the same state as before the change.
- **The translator agrees with the interpreter** on every program that does not rewrite its own code: sixteen programs out of sixteen end in the same state in both engines, or stop at the same place. The coprocessor test rewrites its own instructions on purpose, which the translator notices and leaves to the interpreter.
- **What we imitate only as far as the game needs.** Some of the programs fail, and for each the reason is known: a few bits of the graphics chip's status word that we do not keep, the ordering-table transfer not checking its own switches, transfers that finish at once instead of in pieces, timers that count close to the real speed but not exactly, an illegal instruction that stops the trace where the console would raise an exception. The game has not been seen to need any of them. They are written down, not fixed: fixing them would cost speed for nothing the game is known to do.

## What this does not show

- That the picture and sound are *right*. Both engines share the graphics and sound chips, so a mistake there is the same mistake twice. Pictures were looked at; nothing checks them automatically.
- The far end of any level. The blind player dies early, so the test covers how each level starts, not how it ends; bosses are met but never beaten.
- What only a person would notice: timing by feel, a sound that is slightly off.

It does show that entering any level from a cold start works, that every kind of level runs for minutes without stopping, and that the translation is exact there. To run it:

```sh
python -I tools/sweep.py build/pc/trace.exe extracted/usa/<executable> "<image>.bin" <load function>
python -I tools/sweep.py ... seed=2 frames=20000 cover=build/usa/never-entered.txt   # another player, and count what ran
make check IMAGE="<image>.bin" REC=<recording>     # the same comparison for one recorded session
python -I tools/fuzz.py build/pc/trace.exe extracted/usa/<executable> "<image>.bin"                              # every function, made-up states
python -I tools/fuzz.py build/pc/trace.exe extracted/usa/<executable> "<image>.bin" blocks=build/usa/recomp.c  # every block
python -I tools/fuzz.py build/pc/trace.exe extracted/usa/<executable> "<image>.bin" levels=build/usa/recomp_levels.c  # level-file code
```

## Making the tests quicker

A sweep of one disc took about ten minutes, most of it spent drawing a picture nobody looks at: the software graphics chip is 72% of the run time. `fast=1` on the sweep's command line (`R64_NODRAW=1` for the trace) makes the graphics chip read its drawing commands and drop them. The game runs exactly the same, because it never looks at what was drawn; the sweep of the USA disc takes 2 minutes 42 seconds.

The picture is then no longer part of what is compared, so the quick sweep is for working, and the full one is run before a change is trusted.

Since level-file code is translated in runs (chapter 7), the interpreter takes over for the few runs a clock tick or an interrupt falls into. "Nothing interpreted" therefore no longer holds for level files: a sweep shows around a hundred thousand interpreted instructions per level, out of thousands of millions. The states still have to match.

Seeds 4 to 7 of the made-up-state test start with interrupts let through and registers pointing at the interrupt controller, which reaches the paths where an interrupt becomes due in the middle of a block.

### Everything it takes to run them

The function that loads a level gets its number in the second argument (`a1`). Its address, which the sweep needs, is `80014BC8` on the USA disc, `80014C70` on the European one, `80014D20` on the Japanese one and `80014C78` on the Japanese demo. Look at the states a sweep prints: all of them must be different from one another, or the swap did not happen.

`tools/fuzz.py` takes, after the image: `seeds=<n>` situations for each start, from `first=<n>` on; `blocks=<file>` and `levels=<file>` (above); `short=<n>` to stop after some n instructions; `cover=<file>` to add to the record of what ran. One situation alone is `R64_FUZZ=<address>,<seed>` in front of the trace.

If a mismatch has to be hunted down, `RECOMP_SKIP=<address>,<address>` makes `tools/recomp.py` leave those functions to the interpreter: half of them, then half of that half, until one is left. And run the trace under `timeout`: a mistake in the kernel's part can make it go on for ever.

### What the other discs showed, before the sweeps

- *Europe* (19-12-2026): 1,230 functions translated. A scripted run of 6,579 frames gets to the opening scene, with the same state in both engines; so does a recorded session of 11,050 frames in level 1 (`F78A7E2D1FDDFA20`). The interpreter runs 0.13% of the instructions there, against 0.08% on the USA disc, nearly all of it code from level files (before that was translated).
- *Japan*: both discs build with no changes. The scripted start of 4,000 frames takes the retail disc to the opening scene (`7DFD5CA638D3A09F`) and the shop demo to the level hub (`A8355969585BC29F`), the same in both engines. The retail disc has files that the others lack (folders whose names begin with `BANJ`, a second executable); nobody has looked at them.

## A player that remembers

The automatic player presses buttons blindly, so it enters every level and hardly ever gets far. Tool-assisted recordings of whole games exist (made by people, frame by frame, in an emulator), and one was tried on 22-12-2026: it walks through the menus and the first room, and then drifts, because it counts on every load and every late frame lasting what they last there.

`make explore` (`runtime/main_explore.c`) builds another kind of player. It knows two things: where the hero is (three numbers in the game's memory, found by comparing memory after walking forwards, sideways and not at all) and the number of the level. The level is cut into places some thirty frames' walk wide. Whenever the hero is somewhere for the first time, the whole machine is kept, as a snapshot. Then, over and over: go back to one of the kept places, rather a new one from which little has been tried; play at random for a second, rather in the direction that led there; keep what is new. Dying costs nothing, it goes back. The PC plays some 500 frames a second this way.

On the night it was written it found its way through the whole first level: from its start to the portal at the end, over the pits and past the guards, in twenty minutes, 7,187 frames of play (two minutes). Through the portal the game takes 1,012 frames more to close the level and change its number, which is how it knows that it is out. What it leaves is a recording like any other (`best.rec`), which the trace and the console can play from the same snapshot: a whole level to look at and to time, and not only its beginning.

```sh
make explore
build/pc/explore <executable> <pack> <snapshot at the level's start> <empty folder on a big disk> 1200
```

It needs room: 4 MB for each place, up to 8,000 of them. The hero's three numbers are the USA disc's, and mean nothing in the levels with a plane or a boss.
