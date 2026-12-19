# 4. Translating the program to C

Until now every instruction of the game went through the interpreter: fetch the instruction, decode it, act on it, one at a time, forever. That is the slow way, and on a N64 it would be far too slow. This chapter does what the project is named after: the executable is translated, ahead of time, into C source code that a normal compiler turns into fast native code. This is **static recompilation**.

The translator is `tools/recomp.py`. Its output is one large C file (about 4 MB, 99,000 lines) that is generated during the build and never stored in the repository: it is the game's code in another language.

## One instruction, one statement

The translation is deliberately dumb. Each MIPS instruction becomes one C statement that does to the same register array and the same memory what the interpreter would have done. An instruction that adds two registers becomes an addition of two array elements; a load becomes a call to the same memory-read function the interpreter uses. Nothing is "understood": no variables are recovered, no loops rebuilt. The C compiler's optimiser does the clever part.

To make the idea concrete, this is the kind of code that comes out for an invented three-instruction fragment (add two registers, store the result, loop while it is not zero):

```c
L_80012340: BLOCK(0x80012340u, 4);
    R[2] = R[4] + R[5];
    mem_w32(R[29] + 0x10u, R[2]);
    { int c = R[2] != 0u; R[4] = R[4] + 0xFFFFFFFFu; if (c) goto L_80012340; }
```

The last line shows the one MIPS oddity that needs care: the **delay slot**. The instruction after a branch runs before the branch takes effect. So the translator first evaluates the condition, then emits the slot's instruction, then jumps.

## Blocks, and one C function per function

`tools/analyze.py` (chapter 2) already knows where the functions are and which instructions belong to each. The translator cuts every function into **blocks**: stretches of code that can only be entered at their first instruction. A block starts at the function's entry, at every branch target, after every branch and after every call. Each block gets a C label, and branches inside a function become `goto`.

Every guest function becomes one C function, and a call in the game becomes a C call. That much is the obvious design. The interesting part is what happens when things are not so tidy.

## The rule that makes everything else work

**A translated function keeps nothing of the game's state in C variables.** Registers live in the shared register array, the game's stack lives in the game's memory. The only thing a C function "knows" is where in the code it is.

It follows that execution can leave translated code at any block start and come back later, at any block start, possibly through a different path, and nothing is lost. Each C function therefore takes the address to start at (a `switch` at its top jumps to the right label) and returns the address where execution should go on. Three things rely on this:

- **Calls that do not come back where expected.** After a call, the caller checks that the callee returned to the instruction after the call. Normally it did, and execution continues. If it did not, because the BIOS did a long jump, or the hand-written code keeps return addresses in odd registers, the caller simply returns that address to *its* caller, and so on up to the top, where a small loop looks at the address and decides who runs it. The C stack is only a prediction of how the game will return; when the prediction fails, it is thrown away and nothing breaks.
- **Interrupts.** A real interrupt can stop the program between any two instructions. In translated code we only allow it at block starts: the block's first act is to ask "is an interrupt waiting?", and if so the function returns the address of the interrupt handler. When the handler finishes, execution re-enters the function at that same block.
- **The code we cannot translate.** Jumps through a register whose target is unknown before running, and code loaded from level files, go to the interpreter. The top loop is the interpreter itself: whenever it arrives at the start of a translated block it calls the translated function instead, and carries on with whatever address comes back.

An earlier plan (see `decisions.md`) kept the 25 functions with unresolvable jumps away from the translator entirely. With this rule that is not needed: such a jump just returns its target to the top loop.

## Two tricks of hand-written code

The first version refused 77 functions. Most turned out to be data mistaken for code, but 18 were real, and among them the hand-written drawing routines, the most expensive code in the game. They do two things a compiler never does:

- **Jumping into a delay slot.** A branch elsewhere targets the slot of another branch, using that one instruction both as "the thing after the branch" and as an ordinary instruction. The translator emits such an instruction twice: once with its branch, once as a tiny block of its own.
- **A slot that belongs to the next function.** The last jump of a routine uses the first instruction of the following routine as its delay slot. The translator copies that instruction into the place where it is needed.

After that, 1,207 of 1,266 "functions" are translated: 76,275 instructions. The 59 left over, 348 instructions, are almost all jump tables and other data that the function finder took for code; they are never executed.

## The load delay

The CPU has a second quirk besides the delay slot. A value read from memory arrives in its register one instruction late: the instruction right after a load still sees the old contents. Compilers know and never rely on it, but hand-written code may, by accident or on purpose.

The interpreter imitates it directly: a load puts its value in a waiting place, and the value moves into the register while the *next* instruction runs, after that instruction has read its inputs.

Translated code should not pay for this on every load, and almost never has to. For each load the translator looks at what can run next:

- If the next instruction does not read the loaded register, writing the register at once gives the same result. This is nearly every load, and it is translated as a plain assignment.
- If the next instruction does read it, or cannot be known (the load sits in the delay slot of a jump through a register, such as a function return), the translated code puts the value in the same waiting place the interpreter uses.

A value left waiting is dealt with at the next block start, the one place translated code already stops to think. Each block knows which registers its first instruction reads. If the waiting register is not among them, the value simply lands. If it is, the block hands that one block over to the interpreter, which does it exactly.

In the American executable 42 loads are translated the careful way, all of them in delay slots; not a single load is followed, in a straight line, by an instruction that reads its register.

## Keeping the same time

The interpreter is not thrown away: it is the **reference** the translated code is checked against. For that, both must behave identically, including *when* things happen, because in this machine time is the instruction count (chapter 3).

Counting every instruction in translated code would waste most of the speed gained. So both sides follow one rule: **time is charged per block, at its first instruction, for the whole block.** The translator writes each block's length into a table (one byte per instruction of the executable), the interpreter reads the same table, and both add the same number at the same address. Interrupts are taken, and runs are paused, only at those addresses. Code the translator does not know is charged per instruction, by the interpreter, in both modes.

With that, a run with translated code and a run with the interpreter alone are not "similar": they are **identical**, instruction count included.

## Checking it

`trace.exe` prints one number computed from the whole machine state at the end of a run: main memory, scratchpad, all registers and video memory. Setting the environment variable `R64_INTERPRET` makes it ignore the translated code. Two runs with the same input must print the same number.

Recorded sessions (chapter 3) make that a real test: minutes of play, with all the code that implies. Results on the USA version:

| Run | Frames | Interpreter only | Translated code |
|---|---|---|---|
| Scripted start of a new game | 2,632 | match | match |
| Recorded session 1 | 15,825 | match | match |
| Recorded session 2 | 23,881 | match | match |
| Recorded session, first level, final build | 21,157 | match | match |
| European disc, recorded session, first level | 11,050 | match | match |

The check earned its keep at once. When the hand-written routines were added, the two runs disagreed by **one instruction in a thousand million**. The cause was in the interpreter, not the translator: it recognised a delay slot by noticing that a branch had been taken, which is wrong when the branch is *not* taken, and so it charged one of those dual-use slot instructions twice. Without an exact comparison, an error that small would never have been seen.

One honest limit: changing the timing rule changed the timing, so sessions recorded before this chapter no longer replay as the same game (the game's behaviour depends on its timer down to that level). They still feed both engines the same input, which is all the comparison needs, but they are no longer "the first level played to the end". Recordings are tied to the build that made them.

## Speed

On the development PC, unthrottled, the game ran about 175 video frames per second in the interpreter and runs about 257 with translated code; the pure CPU side of the boot trace takes half the time. The gain is modest because much of each frame is our software graphics chip, which the translation does not touch, and because every memory access still goes through a function call. Neither matters on PC. Both will on the N64, where this is the starting point, not the result.

## What is still missing

- Code inside level files (chapter 1 found native code in 54 object files) still runs in the interpreter, and will stay there: the trace counts what the interpreter has to run itself, and over a recorded session it is 0.08% of all instructions.
- Memory accesses are function calls with a range check. A fast path for plain memory is the obvious next gain.
- The European executable is translated the same way (`make REGION=eur`): same code, shifted addresses, 1,209 functions. Its scripted run also matches the interpreter exactly, which says the translator is not secretly fitted to one executable. A program checks at start that it is given the executable it was translated from.
