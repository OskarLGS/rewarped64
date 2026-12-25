# 4. Translating the program to C

Until now every instruction of the game went through the interpreter: fetch the instruction, decode it, act on it, one at a time, forever. That is the slow way, and on a N64 it would be far too slow. This chapter does what the project is named after: the executable is translated, ahead of time, into C source code that a normal compiler turns into fast native code. This is **static recompilation**.

The translator is `tools/recomp.py`. Its output is one large C file (about 4 MB, 99,000 lines) that is generated during the build and never stored in the repository: it is the game's code in another language.

## One instruction, one statement

The translation is deliberately dumb. Each MIPS instruction becomes one C statement that does to the same register array and the same memory what the interpreter would have done. An instruction that adds two registers becomes an addition of two array elements; a load becomes a call to the same memory-read function the interpreter uses. Nothing is "understood": no variables are recovered, no loops rebuilt. The C compiler's optimiser does the clever part.

To make the idea concrete, this is the kind of code that comes out for an invented three-instruction fragment (add two registers, store the result, loop while it is not zero):

```c
L_80012340: BLOCK(16, 4); B_80012340:;
    R[2] = R[4] + R[5];
    mem_w32(GUEST(R[29], 0x10u), R[2]);
    { int c = R[2] != 0u; R[4] = R[4] + 0xFFFFFFFFu; if (c) goto L_80012340; }
```

The last line shows the one MIPS oddity that needs care: the **delay slot**. The instruction after a branch runs before the branch takes effect. So the translator first evaluates the condition, then emits the slot's instruction, then jumps.

## Blocks, and one C function per function

`tools/analyze.py` (chapter 2) already knows where the functions are and which instructions belong to each. The translator cuts every function into **blocks**: stretches of code that can only be entered at their first instruction. A block starts at the function's entry, at every branch target, after every branch and after every call. Each block gets a C label, and branches inside a function become `goto`.

Every guest function becomes one C function, and a call in the game becomes a C call. That much is the obvious design. The interesting part is what happens when things are not so tidy.

Later chapters add one exception: a function rewritten by hand (chapter 11) is called straight by the translated callers that name it in a `jal` or a `j`, without going through its translated twin; the twin is entered only when ours leaves the call to the original, or by callers the translator cannot see.

## The rule that makes everything else work

**A translated function keeps nothing of the game's state in C variables.** Registers live in the shared register array, the game's stack lives in the game's memory. The only thing a C function "knows" is where in the code it is.

It follows that execution can leave translated code at any block start and come back later, at any block start, possibly through a different path, and nothing is lost. Each C function therefore takes the address to start at (0 means its first block, the usual way in; for any other, a table at its top says which label to jump to) and returns the address where execution should go on. Three things rely on this:

- **Calls that do not come back where expected.** After a call, the caller checks that the callee returned to the instruction after the call. Normally it did, and execution continues. If it did not, because the BIOS did a long jump, or the hand-written code keeps return addresses in odd registers, the caller simply returns that address to *its* caller, and so on up to the top, where a small loop looks at the address and decides who runs it. The C stack is only a prediction of how the game will return; when the prediction fails, it is thrown away and nothing breaks.
- **Interrupts.** A real interrupt can stop the program between any two instructions. In translated code we only allow it at block starts: the block's first act is to ask "is an interrupt waiting?", and if so the function returns the address of the interrupt handler. When the handler finishes, execution re-enters the function at that same block.
- **The code we cannot translate.** A jump through a register whose target is unknown before running, or into code the translator never found, goes to the interpreter. The top loop is the interpreter itself: whenever it arrives at the start of a translated block it calls the translated function instead, and carries on with whatever address comes back.

An earlier plan (see `decisions.md`) kept the 25 functions with unresolvable jumps away from the translator entirely. With this rule that is not needed: such a jump just returns its target to the top loop.

## Three tricks of hand-written code

The first version refused 77 functions. Most turned out to be data mistaken for code, but 18 were real, and among them the hand-written drawing routines, the most expensive code in the game. They do three things a compiler never does:

- **Jumping into a delay slot.** A branch elsewhere targets the slot of another branch, using that one instruction both as "the thing after the branch" and as an ordinary instruction. The translator emits such an instruction twice: once with its branch, once as a tiny block of its own.
- **Jumping into the middle of another routine.** A block is entered at its first instruction, and 19 places in the American executable are not the first of anything, yet some other routine jumps there. At first the interpreter took over at such a place until the next block began: right, and slow. Counting what the interpreter still ran inside a level showed that one of those places, the heart of the game's script language, was 70% of it. Starting a block there would change when time is charged, and with it every recording (see "The rule" below). So the translated function has a side door there: a way in that charges nothing, which is what the interpreter does.
- **A slot that belongs to the next function.** The last jump of a routine uses the first instruction of the following routine as its delay slot. The translator copies that instruction into the place where it is needed.

After that, 1,228 of 1,296 "functions" are translated: 76,817 instructions. The 68 left over, 390 instructions, are almost all jump tables and other data that the function finder took for code; they are never executed.

## The load delay

The CPU has a second quirk besides the delay slot. A value read from memory arrives in its register one instruction late: the instruction right after a load still sees the old contents. Compilers know and never rely on it, but hand-written code may, by accident or on purpose.

The interpreter imitates it directly: a load puts its value in a waiting place, and the value moves into the register while the *next* instruction runs, after that instruction has read its inputs.

Translated code should not pay for this on every load, and almost never has to. For each load the translator looks at what can run next:

- If the next instruction does not read the loaded register, writing the register at once gives the same result. This is nearly every load, and it is translated as a plain assignment.
- If the next instruction does read it, or cannot be known (the load sits in the delay slot of a jump through a register, such as a function return), the translated code puts the value in the same waiting place the interpreter uses.

A value left waiting is dealt with at the next block start, the one place translated code already stops to think. There the block's first instruction is looked at. If it does not read the waiting register, the value simply lands. If it is, the block hands that one block over to the interpreter, which does it exactly.

In the American executable 42 loads are translated the careful way, all of them in delay slots; not a single load is followed, in a straight line, by an instruction that reads its register.

## Keeping the same time

The interpreter is not thrown away: it is the **reference** the translated code is checked against. For that, both must behave identically, including *when* things happen, because in this machine time is the instruction count (chapter 3).

Counting every instruction in translated code would waste most of the speed gained. So both sides follow one rule: **time is charged per block, at its first instruction, for the whole block.** The translator writes each block's length into a table (one byte per instruction of the executable), the interpreter reads the same table, and both add the same number at the same address. Interrupts are taken, and runs are paused, only at those addresses. Code the translator does not know is charged per instruction, by the interpreter, in both modes.

With that, a run with translated code and a run with the interpreter alone are not "similar": they are **identical**, instruction count included.

### One question per block

There is a block for every five instructions of the game, so whatever is written at its start is written fifteen thousand times. It used to be most of the translated program: take the block's length off the countdown to the next clock tick, and ask whether the tick is due, an interrupt waits, the host wants control back or a loaded value is still on its way. On the N64 that was 15 to 18 machine instructions each time.

Now it is three: subtract, compare, and a jump that is hardly ever taken. The trick is to make the other three questions look like the first. Whoever makes one of those things happen calls `interp_attend`, which takes a huge number off the countdown. The next block finds it below zero and goes to `block_slow`, which puts the number back and applies the whole rule. The true countdown is always `interp_left`. What the rule needs to know about the block, its length and what its first instruction reads, is looked up there instead of being written down at every block.

The danger of such a trick is forgetting to call `interp_attend` somewhere. The comparison with the interpreter is what catches that, and it was run again whole: every level of three discs, every entry point of the level files' code and every block of the European and Japanese executables in made-up situations, with no difference.

### No question at most blocks

On 22-12-2026 a fresh pair of eyes looked at the machine code the compiler made of all this, and saw a register of the game written to memory and read back from the same place in the next instruction, again and again. The compiler was not being silly. Every block start was two things at once: a place where the function might be left (the question), and a place where anybody might come in (the computed jump at the function's start). At such a place nothing may be kept in a real register: whoever leaves must find it in memory, and whoever comes in has only memory to bring.

Few blocks need either. The question matters where a loop closes, because that is what can go on for long, at the start of a function, at the targets of a jump table, and where a load may still be on its way. And only some blocks are ever entered from outside: where a call comes back, and the addresses the game keeps in tables or builds in registers. The rest now only charge their time: 11,538 of the 14,745. If somebody does come in at one without a door, the interpreter runs from there to the next one that has it.

An interrupt may now wait a few blocks longer, so the game goes a slightly different way from the normal PC build, as it does with the drive or the controller done by hand. The interpreter follows the same rule, block by block (`RECOMP_QUICK`), so the two engines can still be compared: `make FEW=1` is the PC build with it. On the N64 it is always on (`CHECKS=1` goes back).

### A jump is not a return

The other find of that night. A jump through any register but `ra` was handed back to the caller as if it were a return. Hand-written code jumps that way all the time, to go on somewhere else. Each time, all the C calls under way were undone one by one until the top loop, which then came in again at the new place; and when the original calls returned, there was nobody waiting, so each of those went through the top loop too. Now such a jump goes straight on (`recomp_goto`), unless the place is right after a call, which is what a return looks like.

Together, inside level 1 on the N64, the mean of four builds that differ only in where the code falls: 2,391 to 2,166 ms per 60 frames, **9.4% less**, better in all four (4.5 to 13.5%), and 64 KB of memory more.

## Checking it

`trace.exe` prints one number computed from the whole machine state at the end of a run: main memory, scratchpad, all registers and video memory. Setting the environment variable `R64_INTERPRET` makes it ignore the translated code. Two runs with the same input must print the same number.

Recorded sessions (chapter 3) make that a real test: minutes of play, with all the code that implies. Results on the USA version:

| Run | Frames | Interpreter only | Translated code |
|---|---|---|---|
| Scripted start of a new game | 2,632 | match | match |
| Recorded session 1 | 15,825 | match | match |
| Recorded session 2 | 23,881 | match | match |
| Recorded session, first level, current timing rule | 21,157 | match | match |
| European disc, recorded session, first level | 11,050 | match | match |

The check earned its keep at once. When the hand-written routines were added, the two runs disagreed by **one instruction in a thousand million**. The cause was in the interpreter, not the translator: it recognised a delay slot by noticing that a branch had been taken, which is wrong when the branch is *not* taken, and so it charged one of those dual-use slot instructions twice. Without an exact comparison, an error that small would never have been seen.

One honest limit: changing the timing rule changed the timing, so sessions recorded before this chapter no longer replay as the same game (the game's behaviour depends on its timer down to that level). They still feed both engines the same input, which is all the comparison needs, but they are no longer "the first level played to the end". Recordings are tied to the build that made them.

## The code that is not in the executable

With the executable translated, the trace was taught to count what the interpreter still had to run itself. Over a recorded session of the first level: 0.08% of all instructions. Small enough to ignore for speed, but the goal is a base with no surprises, so it was chased down to zero. It came from three places.

**Machine code inside the level files.** The game's objects (crates, enemies, the hero himself) are driven by a bytecode of the game's own, stored in the level files, and that bytecode has an instruction meaning "what follows is real machine code". The piece of machine code runs and then jumps back into the bytecode interpreter through a register kept for that purpose. There are about 6,000 such pieces on the disc, most of them a handful of instructions long.

Finding them is easy: the marker is a fixed word that can never be a valid instruction, so every occurrence in a bytecode section starts a piece, and from there the code is followed the usual way. The hard part is that **this code has no address**. A level page is loaded wherever there is room, so the same piece runs at different addresses at different moments, and what sits at an address changes as pages come and go. Three decisions deal with that:

- *The C is written relative to a base.* The code turns out to be position-independent (it only branches relative to itself and calls fixed addresses in the executable), so each function takes the base address as a second argument and computes every address it needs from it.
- *Memory is recognised by its contents.* When execution arrives at an address above the executable, the instruction word found there is looked up in a table of all entry points, sorted by word. Each candidate says "if this is me, my piece starts so many bytes earlier"; it is accepted only if the whole piece is in memory there: two sums over its words (their total, and the total of the running totals, which notices words that swapped places) must match the piece's own, and before that its second word, the level entry's name. Sums instead of the words themselves because the N64 has no memory to keep a copy of every piece. The answer is remembered per address and per piece, and checked again whenever something may have written memory in bulk since (chapter 6, "Code from level files"). No knowledge of how the game loads or moves its pages is needed, and a stale answer is impossible.
- *Every instruction is its own block.* In the executable, time is charged per block and the interpreter reads the same table, so both agree. Here there is no table the interpreter could share (it would have to recognise the code too, and it is the reference: it should stay simple). So this code charges time one instruction at a time, exactly as the interpreter does for code it knows nothing about, and can be entered and left at every instruction. It is slower than block-wise code and it does not matter: it is 0.08% of the work. It also meant the final state of the recorded sessions had to come out *identical to what it was before*, which is the strongest check available.

Identical pieces are translated once: 149 object files with machine code boil down to 57 distinct ones, about 35,000 instructions.

**A small code file of its own.** One 14 KB file on the disc is plain machine code that the game loads above the executable; the memory card screens live there. It is built for one fixed address, which the file does not state (`8006EA78` on the USA disc, `8006EC28` on the European one). Its own calls give it away: of all possible addresses, exactly one makes nearly every internal call land right behind the end of another function. From there it is translated with the same machinery as the level code (recognised by content, one instruction per block), since it too is not there until the game loads it.

**Leftovers in the executable.** The last 0.002% were a few tiny hand-written routines that the function finder of chapter 2 had missed: they are reached only through computed jumps, and sit behind a few zero words of padding instead of right behind the previous routine. The "sweep" rule now skips such padding, which found 28 more functions.

After all three, the trace reports for both recorded sessions, American and European: **interpreted: 0.00%, of 8,000 million and 4,200 million instructions, not one**; and the final states are the same as before. The interpreter is still in every build, as the reference and as a safety net: other levels may hold a jump the translator could not follow, and then it simply takes over for that stretch. Chapter 5 goes looking for exactly that, in every level of the disc.

One caveat for later: recognising memory compares bytes, which assumes the host stores numbers the way the original console does (low byte first). A PC does; the N64 does not (chapters 6 and 7 explain how that is handled).

## Speed

On the development PC, unthrottled, the game ran about 175 video frames per second in the interpreter and runs about 257 with translated code; the pure CPU side of the boot trace takes half the time. The gain is modest because much of each frame is our software graphics chip, which the translation does not touch, and because every memory access still goes through a function call. Neither matters on PC. Both will on the N64, where this is the starting point, not the result.

### Where the time goes

Before optimising anything, measure. A profiler run over three minutes of the first level (the compiler's `-pg` option and `gprof`; on Windows the program must also be linked with `-Wl,--disable-dynamicbase`, or no samples are collected) gives, after discounting the profiler's own cost:

| Share of the time | What |
|---|---|
| about 72% | Our software graphics chip: filling and shading triangles |
| about 10% | The top loop that hands execution to translated functions |
| about 5% | The translated game code, all of it |
| the rest | Sound chip, 3D coprocessor, timers |

So the recompiled code is already the small part. An obvious improvement was tried anyway: deciding "is this plain memory?" right where each access is made, without a function call. Both engines still end in the same state with it, and the speed did not change measurably, which is what the table predicts. It stays in, because it is checked and costs nothing, but the lesson is the table: on PC the next gain is in drawing, not in the translation. On the N64 drawing moves to the console's own graphics chip, and the proportions will have to be measured again there.

**Speed of the build itself.** One file of four megabytes is compiled by one processor core, however many the machine has: 36 seconds for the N64, and on the PC almost a minute, because the runtime was also compiled whole inside each of the two programs' link steps. Since 21-12-2026 `recomp.py` writes the functions into eight files of about the same size (`recomp_p0.c` to `recomp_p7.c`) and keeps the tables in `recomp.c`, and the PC's runtime is built as separate objects, once for both programs. With `make -j` all of it compiles side by side. To be in different files the functions can no longer be private to one (`static`): the two helpers the compiler kept out of line anyway (`recomp_call`, `op_mult`) are now defined once, in `recomp.c`, or each part had its own copy and the console's busiest small functions no longer fitted their place in the instruction cache (`tools/n64layout.py` said so).

## What is still missing

- The European executable is translated the same way (`make REGION=eur`): same code, shifted addresses, 1,230 functions. Its scripted run also matches the interpreter exactly, which says the translator is not secretly fitted to one executable. A program checks at start that it is given the executable it was translated from.
