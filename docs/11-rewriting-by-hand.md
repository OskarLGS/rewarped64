# 11. Rewriting the game's functions by hand

Chapter 4 turned every function of the game into C automatically, and chapter 9 replaced two big drawing routines with our own. This chapter is about the road between the two: taking the game's functions one by one, understanding what each does, and writing it again by hand, so that in the end nothing translated is left (the long-term goal in `docs/roadmap.md`).

## How much there is, inside level 1

The test program can count, for every instruction of the game, how many times it ran (`R64_PROFILE` with the interpreter). Taking two counts, at frames 4,800 and 5,400 of the recorded session, and subtracting, gives what ten seconds of level 1 run:

- 228 million instructions, of which 79 million are the wait for the next video frame (skipped already: chapter 6).
- 439 different functions of the executable, with 38,000 instructions between them: half of all the program.
- Only 1,131 instructions of code inside level files, run 225,000 times: 0.1%.

The time is very unequal. The first two functions of the list, the objects' loop and the scenery's routine, take 31% and are rewritten already (chapter 9). The next ten are the rest of the hand-written drawing code and take another 43%; the twelve together are 1,244 instructions. After them, function number 50 takes 0.1%, and number 100 nearly nothing.

So "rewrite level 1" means two very different jobs: a few dozen functions that matter for speed, and some four hundred that matter only for the goal of having nothing translated.

## One way in for all of them

Each rewritten function has a name that says what it does and lives in its own file, `runtime/n_<name>.c`. It is listed in `runtime/natives.txt` with that name, the address where the USA disc has it (the number the game's functions are known by until somebody understands them) and a sum of its words. The translator puts at the start of that function a call to `native_call` (`runtime/natives.c`), which calls ours; ours answers 1 when it has done the whole job, or 0, having touched nothing, to leave that call to the original. The sum is there because another disc may have something else at that address: if the words do not match, the translator says so and keeps the translated code. A third number, when there is one, is the register through which the function returns: the game's hand-written drawing code is reached through tables of pointers and goes back through `a2` or `t9` as often as through `ra`.

Two rules make the comparison possible:

- **Ours leaves what the original leaves**: the same memory, the same scratchpad, the same 3D coprocessor, and the registers a function hands back to its caller. The registers any function may spoil are not compared, nor the 4 KB under the stack pointer, where the original keeps its own variables. A hand-written function that hands back results in unusual registers says so, and those are compared too.
- **It takes no time and is never interrupted.** That changes the final state of a session by design, as with chapter 9's routines; with the rewritten functions off, the state is the usual one.

`R64_NATIVE=check` in the test program runs both at every call, from the same state, and prints the first ten differences of each function. At first each call copied and compared all 2 MB of the game's memory, and the check took five times as long as the game; now every write to memory notes its 4 KB page first, and only the pages one of the two wrote are copied and compared (600 frames of level 1: 21 s instead of 73, 15 without checking). A rewritten function must therefore write the game's memory through `mem_w8`, `mem_w16` and `mem_w32`. Interrupts are held off while the original runs for the comparison: the first try counted the work of an interrupt handler as the function's (a counter of the game one higher in the original), and blamed ours.

## The first one

The pilot is the game's sine and cosine (`sine_cosine`, at `800422A0`): an angle of 4,096 to the turn goes in, both come out, from a table of a quarter of a turn read forwards, backwards, or with the sign changed. Small, but called 54,000 times in those ten seconds, and with a peculiarity worth copying: a negated value is cut to 16 bits and a positive one is not, and a caller may notice. 0 differences in 53,647 calls of the recorded session and in 4.2 million over the 42 level files played by the automatic player; breaking one value in 256 on purpose gives 11.

## Not yet

Measured speed on the N64: none, one small function cannot show. The next ones are the hand-written drawing functions at the top of the list; a function that calls other code of the game has to wait until those are rewritten too, because ours may not call the original.
