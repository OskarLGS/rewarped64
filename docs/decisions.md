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
- **Indirect jumps that cannot be resolved statically are dispatched at run time.** A function that contains one is emitted as a loop over a `switch` on the PSX address, with a case for every instruction that can be a target; jumps that leave the function go through a global address-to-function lookup. Why: 44 jumps in the hand-written assembly depend on register values (custom link registers, jumps into unrolled loops, run-time tables). It only affects 25 functions, so the rest stays plain C.
