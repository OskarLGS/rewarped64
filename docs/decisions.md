# Decisions

## 19-12-2026
- **Static recompilation, not decompilation or a rewrite.** The original executable is translated to C and the PSX hardware is replaced by our own layer. Why: it is the shortest path to something that boots, and the same C serves PC and N64.
- **PC before N64.** Why: it is where debugging is comfortable; the N64 is just another hardware layer on top of the same code.
- **USA version as the base; the European one is kept in mind for its Spanish dub.** Why: USA runs at 30 fps and is the best documented.
- **The Japanese version is not used.** Why: it adds nothing to the goal.
- **Nothing from the discs in the repo** (images, extracted files, generated ROMs). Why: it is game material; the repo only holds tools.
- **Own `unecm.py` that does not regenerate error correction.** Why: only the data is read, and it avoids installing one more tool.
- **Project name: Rewarped 64.** Why: it says it is a recompilation and does not carry the game's trademark. Chosen by the author.
- **Public repo on GitHub (`OskarLGS/rewarped64`).** Why: the author created it for this project. It forces the repo to hold only tools and documentation.
- **Own control-flow analyzer (`tools/analyze.py`) instead of Ghidra.** Why: the recompiler needs its own MIPS decoder anyway, and the analysis can be repeated with one command and nothing to install.
- **Everything in the repo in English** (README, docs, comments, commit messages). Why: asked by the author, the repo is public. The `## Estado` block in `AGENTS.md` keeps its Spanish field names because the author's status tool parses them.
- **Hybrid: recompiled C plus a MIPS interpreter for the rest.** Functions with indirect jumps that cannot be resolved statically (44 jumps, 25 functions) and native code loaded from level files run in the interpreter; everything else is recompiled. Why: code inside level files is loaded at run time, so an interpreter is needed anyway, and it doubles as the reference to check the recompiled code against. Replaces the earlier idea of a `switch` per function. The interpreted hot paths (the hand-written renderer) will need a native answer on N64 later.
- **Interpreter and hardware replacements first, translator second.** Why: it is the shortest path to something that runs, and it shows which BIOS calls and hardware the game really needs.
- **Toolchain: GCC and Make (MSYS2 on Windows).** Why: same compiler family and build style as libdragon, so PC and N64 builds stay alike. Chosen for the project, not for what happened to be installed.
- **N64 emulators: ares as the reference, Project64 as a second target.** Why: ares is the strict one and the best predictor of real hardware; the author also wants the ROM to run on Project64.
- **Optional goal: fit a 64 MB cartridge.** Why: asked by the author; it was the largest size actually released. The bundled demo and the extra languages can be dropped for it.
- **The CD drive is replaced at register level for now.** Why: the original CD library then runs unmodified, with no guessing about which library functions the game uses. The N64 port will want to replace the library calls instead, to read straight from the cartridge.
- **No console BIOS is used.** Why: the calls and the interrupt handling are replaced by our own code, so nothing from the console maker is needed to run or to distribute the tools.
- **Documentation is the main product.** Why: asked by the author; the project is educational. Every step gets a chapter in `docs/`.
- **No pictures of the game in the repo or the docs.** Why: screenshots and video memory dumps are the game's artwork. The docs describe what is seen instead.
- **The kernel replacement runs handlers on its own stack.** Why: the game's hand-written code uses the stack pointer as plain storage, so the interrupted stack pointer cannot be used.
- **Vanilla and enhanced are switches in the hardware layer, not two recompilations.** Why: the game's code only asks the coprocessor to project points and the graphics chip to draw triangles; the wobble and the warped textures of the original come from how those two answer (whole-pixel coordinates, no depth passed along). Fixing them means the coprocessor keeps the precise coordinates and the depth of each projected point on the side, and the graphics layer uses them when it recognises the vertex. The game's code does not change, so the faithful version stays available as the reference. Asked for by the author on 19-12-2026.
- **Translated functions hold no game state in C variables, take the address to start at and return the address to go on from.** Why: it lets execution leave and re-enter translated code at any block start, which solves interrupts, long jumps, odd return registers and unresolved jumps with one mechanism. It replaces the earlier decision to keep functions with unresolvable jumps out of the translator.
- **Time is charged per block, by the same table in the interpreter and in translated code.** Why: the two engines then agree exactly, so a single hash of the machine state proves a translation right or wrong. Cost: recordings made under the old per-instruction timing no longer replay the same game.
- **The generated C is a build product, not source.** Why: it is the game's code in another form; it stays in `build/`, outside git.
- **A browser build is an optional goal.** Why: asked by the author on 19-12-2026; the runtime is portable C and SDL2, and the disc image can be read from the user's machine without ever being uploaded.
