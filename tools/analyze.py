"""Find the functions of a PS-X EXE by following control flow, and report what
the recompiler will have to deal with (GTE, BIOS calls, hardware I/O, indirect jumps).

Usage: python -I tools/analyze.py <PS-X EXE> [functions.txt]
"""
import collections
import struct
import sys

VALID_SPECIAL = {0, 2, 3, 4, 6, 7, 8, 9, 0xC, 0xD, 0x10, 0x11, 0x12, 0x13, 0x18, 0x19, 0x1A, 0x1B,
                 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x2A, 0x2B}
VALID_OP = set(range(1, 0x10)) | {0x10, 0x12, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26,
                                  0x28, 0x29, 0x2A, 0x2B, 0x2E, 0x32, 0x3A}
REG = ("zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 "
       "s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra").split()
GTE = {0x01: "RTPS", 0x06: "NCLIP", 0x0C: "OP", 0x10: "DPCS", 0x11: "INTPL", 0x12: "MVMVA",
       0x13: "NCDS", 0x14: "CDP", 0x16: "NCDT", 0x1B: "NCCS", 0x1C: "CC", 0x1E: "NCS",
       0x20: "NCT", 0x28: "SQR", 0x29: "DCPL", 0x2A: "DPCT", 0x2D: "AVSZ3", 0x2E: "AVSZ4",
       0x30: "RTPT", 0x3D: "GPF", 0x3E: "GPL", 0x3F: "NCCT"}
IO = [(0x000, 0x400, "scratchpad"), (0x1040, 0x1060, "pad/serial"), (0x1070, 0x1078, "interrupts"),
      (0x1080, 0x1100, "DMA"), (0x1100, 0x1130, "timers"), (0x1800, 0x1804, "CD-ROM"),
      (0x1810, 0x1818, "GPU"), (0x1820, 0x1828, "MDEC"), (0x1C00, 0x2000, "SPU")]


class Exe:
    def __init__(self, path):
        with open(path, "rb") as f:
            data = f.read()
        assert data[:8] == b"PS-X EXE"
        self.entry, _, self.base, size = struct.unpack_from("<IIII", data, 0x10)
        self.words = struct.unpack_from(f"<{size // 4}I", data, 0x800)
        self.end = self.base + size

    def has(self, addr):
        return self.base <= addr < self.end and addr % 4 == 0

    def word(self, addr):
        return self.words[(addr - self.base) // 4]


def valid(w):
    op = w >> 26
    return (w & 63) in VALID_SPECIAL if op == 0 else op in VALID_OP


def simm(w):
    return (w & 0xFFFF) - ((w & 0x8000) << 1)


def explore(exe, seeds, owner, stats):
    """Recursive descent. owner maps every reached instruction to its function start."""
    funcs = list(seeds)
    found = []
    while funcs:
        start = funcs.pop()
        if start in owner or not exe.has(start):
            continue
        found.append(start)
        todo = [start]
        while todo:
            pc = todo.pop()
            while exe.has(pc) and pc not in owner:
                w = exe.word(pc)
                if not valid(w):
                    stats["invalid instruction reached"] += 1
                    break
                owner[pc] = start
                op, rs, rt, fn = w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 63
                target = pc + 4 + simm(w) * 4
                jump = (pc & 0xF0000000) | ((w & 0x3FFFFFF) << 2)
                if op == 0 and fn in (8, 9) or op in (1, 2, 3, 4, 5, 6, 7):
                    if exe.has(pc + 4):
                        owner.setdefault(pc + 4, start)  # delay slot
                if op == 0 and fn in (8, 9) and rs == 0:  # jump to address 0: this is data
                    stats["invalid instruction reached"] += 1
                    del owner[pc]
                    break
                if op == 0 and fn == 8:  # jr
                    if rs != 31:
                        stats["jr to a register other than ra"] += 1
                        prev, slot = exe.word(pc - 4), exe.word(pc + 4)
                        if prev >> 16 == 0x240A and slot >> 16 == 0x2409:  # li t2,table / li t1,n
                            stats["bios"][(prev & 0xFFFF, slot & 0xFFFF)] += 1
                        else:
                            cases = jump_table(exe, pc)
                            stats["jump tables resolved" if cases else "jr NOT resolved"] += 1
                            if cases:
                                stats["tables"][pc] = cases
                                todo.extend(cases)
                            else:
                                stats["unresolved"][pc] = (start, rs)
                    break
                if op == 0 and fn == 9:
                    stats["jalr (indirect calls)"] += 1
                    pc += 8
                elif op == 2:  # j: tail call if it lands on a known function, else a local jump
                    if jump not in found:
                        todo.append(jump)
                    break
                elif op == 3:
                    funcs.append(jump)
                    pc += 8
                elif op in (4, 5, 6, 7) or (op == 1 and rt in (0, 1, 0x10, 0x11)):
                    todo.append(target)
                    if w >> 16 == 0x1000:  # beq zero,zero: unconditional
                        break
                    pc += 8
                else:
                    if op == 0 and fn == 0xC:
                        stats["syscall"] += 1
                    if op == 0x10:
                        stats["COP0 (interrupt control)"] += 1
                    if op == 0x12:
                        if w & (1 << 25):
                            stats["gte"][GTE.get(fn, f"cmd{fn:02x}")] += 1
                        else:
                            stats["GTE register moves"] += 1
                    if op in (0x32, 0x3A):
                        stats["GTE register load/store from memory"] += 1
                    if op == 0x0F and (w & 0xFFFF) == 0x1F80:  # lui reg,0x1F80
                        note_io(exe, pc, rt, stats)
                    pc += 4
    return found


def jump_table(exe, pc):
    """Case targets of the `switch` that ends in the `jr` at pc: finds the table address
    built by lui + addiu/lw just before it and the case count from the sltiu bound check."""
    hi = lo = count = None
    for back in range(1, 16):
        if not exe.has(pc - back * 4):
            break
        w = exe.word(pc - back * 4)
        op = w >> 26
        if op in (0x23, 9) and lo is None and (w >> 21) & 31 not in (29, 30):  # lw/addiu off(base)
            lo = simm(w)
        elif op == 0x0F and hi is None:
            hi = w & 0xFFFF
        elif op == 0x0B and count is None:  # sltiu
            count = w & 0xFFFF
    if hi is None or lo is None:
        return []
    table, cases = (hi << 16) + lo, []
    while exe.has(table) and exe.has(exe.word(table)) and (count is None or len(cases) < count):
        cases.append(exe.word(table))
        table += 4
    return cases


def note_io(exe, pc, reg, stats):
    """Name the hardware region touched after a `lui reg,0x1F80` (looks a few instructions ahead)."""
    for i in range(1, 9):
        if not exe.has(pc + i * 4):
            break
        w = exe.word(pc + i * 4)
        op, rs = w >> 26, (w >> 21) & 31
        if rs == reg and (op in (9, 0xD) or 0x20 <= op <= 0x2E):
            off = (w & 0xFFFF) if op == 0xD else simm(w) & 0xFFFF
            name = next((n for a, b, n in IO if a <= off < b), f"0x1F80{off:04X}")
            stats["io"][name] += 1
            return
    stats["io"]["unresolved"] += 1


def reads(w):
    """Registers an instruction reads."""
    op, rs, rt, fn = w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 63
    if op == 0:
        if fn in (0, 2, 3):
            return {rt}
        if fn in (8, 9, 0x11, 0x13):
            return {rs}
        if fn in (0x10, 0x12, 0xC, 0xD):
            return set()
        return {rs, rt}
    if op in (1, 6, 7) or 8 <= op <= 0xE or op in (0x32, 0x3A):
        return {rs}
    if op in (4, 5) or 0x28 <= op <= 0x2E:
        return {rs, rt}
    if op in (0x10, 0x12):
        return {rt} if rs in (4, 6) else set()
    if 0x20 <= op <= 0x26:
        return {rs, rt} if op in (0x22, 0x26) else {rs}
    return set()


def new_stats():
    stats = collections.Counter()
    stats["gte"], stats["bios"], stats["io"] = collections.Counter(), collections.Counter(), collections.Counter()
    stats["tables"], stats["unresolved"] = {}, {}
    return stats


def explore_guessed(exe, seeds, owner, stats, limit):
    """Like explore, for guessed starts: a guess is dropped whole if following it
    hits an invalid instruction or runs past `limit` (it was data, not code)."""
    found = []
    for seed in sorted(seeds):
        if seed in owner:
            continue
        trial, trial_stats = dict(owner), new_stats()
        explore(exe, [seed], trial, trial_stats)
        if trial_stats["invalid instruction reached"] or any(a >= limit for a in trial if a not in owner):
            continue
        found += explore(exe, [seed], owner, stats)
    return found


def discover(exe):
    """Everything the other tools need: which function owns each reached instruction,
    the function starts, the resolved jump tables and the statistics."""
    stats = new_stats()
    owner = {}

    by_calls = explore(exe, [exe.entry], owner, stats)
    reached_calls = len(owner)

    # Functions only reachable through pointers (callbacks, object tables): any word that
    # points at an `addiu sp,sp,-N` prologue we have not reached yet.
    def prologue(addr):
        w = exe.word(addr)
        return w >> 16 == 0x27BD and w & 0x8000

    ptr_seeds = {w for w in exe.words if exe.has(w) and w not in owner and prologue(w)}
    by_pointer = explore(exe, ptr_seeds, owner, stats)
    reached_ptr = len(owner)

    # Leftovers: prologues inside the code area that nothing references.
    code_end = max(owner) + 4
    gap_seeds = [a for a in range(exe.base, code_end, 4) if a not in owner and prologue(a)]
    by_gap = explore(exe, gap_seeds, owner, stats)

    # Hand-written routines have no prologue. They are found as addresses built in code
    # (lui + addiu) or simply as whatever starts right after another function ends.
    def ends(addr):
        w = exe.word(addr) if exe.has(addr) else 0
        return (w >> 26 == 0 and w & 63 == 8) or w >> 26 == 2 or w >> 16 == 0x1000

    def after_end(addr):
        if not valid(exe.word(addr)) or exe.word(addr) == 0:
            return False
        last = addr - 4  # the last instruction before the padding (zeros) that may sit in between
        while exe.has(last) and exe.word(last) == 0 and addr - last < 64:
            last -= 4
        return ends(addr - 8) or (addr - last > 4 and (ends(last) or ends(last - 4)))

    code_end = max(owner) + 4
    built = set()
    for a in range(exe.base, code_end, 4):
        w = exe.word(a)
        if w >> 26 == 0x0F:
            for i in range(1, 5):
                n = exe.word(a + i * 4) if exe.has(a + i * 4) else 0
                if n >> 26 == 9 and (n >> 21) & 31 == (w >> 16) & 31:
                    built.add(((w & 0xFFFF) << 16) + simm(n))
                    break
    # An address built in code needs no function end before it: the hand-written drawing code
    # keeps tables of such addresses for its inner pieces, which start in the middle of a routine.
    by_built = explore_guessed(exe, [a for a in built if not a & 3 and exe.has(a) and a < code_end and exe.word(a) and valid(exe.word(a))],
                               owner, stats, code_end)
    by_sweep = []
    while True:
        more = explore_guessed(exe, [a for a in range(exe.base, code_end, 4) if a not in owner and after_end(a)], owner, stats, code_end)
        if not more:
            break
        by_sweep += more
    # What is still missing and a table in the data after the code points at: the second game reaches its busiest
    # drawing loop only that way, and it sits behind more padding than the sweep looks across.
    by_table = explore_guessed(exe, {w for w in exe.words[(code_end - exe.base) // 4:]
                                     if not w & 3 and exe.has(w) and w < code_end and w not in owner and exe.word(w) and valid(exe.word(w))},
                               owner, stats, code_end)
    by_sweep += by_table
    by_gap += by_built + by_sweep

    code_end = max(owner) + 4
    unreached = [a for a in range(exe.base, code_end, 4) if a not in owner and exe.word(a) != 0]
    funcs = sorted(by_calls + by_pointer + by_gap)
    stats["counts"] = (len(by_calls), len(by_pointer), len(by_gap), reached_calls, reached_ptr, len(by_built), len(by_sweep))
    return owner, funcs, stats, code_end, unreached


def main():
    exe = Exe(sys.argv[1])
    owner, funcs, stats, code_end, unreached = discover(exe)
    n_calls, n_pointer, n_gap, reached_calls, reached_ptr, n_built, n_sweep = stats.pop("counts")
    print(f"functions without prologue: {n_built} from addresses built in code, {n_sweep} from sweeping after function ends")

    print(f"image {exe.base:08X}-{exe.end:08X}, entry {exe.entry:08X}")
    print(f"functions: {len(funcs)}  (from entry {n_calls}, via pointers {n_pointer}, unreferenced prologues {n_gap})")
    print(f"instructions reached: {len(owner)}  (from entry {reached_calls}, +pointers {reached_ptr - reached_calls}, +gaps {len(owner) - reached_ptr})")
    print(f"code ends near {code_end:08X}; after it {(exe.end - code_end) / 1024:.0f} KB of data")
    print(f"non-zero words before that not reached: {len(unreached)} ({len(unreached) * 4 / 1024:.1f} KB)")
    for key in sorted(k for k in stats if k not in ("gte", "bios", "io", "tables", "unresolved")):  # plain counters
        print(f"{key}: {stats[key]}")
    print("GTE commands:", ", ".join(f"{k} {v}" for k, v in stats["gte"].most_common()))
    print("hardware touched:", ", ".join(f"{k} {v}" for k, v in stats["io"].most_common()))
    print("BIOS calls:", ", ".join(f"{t:X}({n:02X})x{c}" for (t, n), c in sorted(stats["bios"].items())))

    # What is left cannot be known before running: return addresses kept in registers other
    # than ra, jumps into unrolled loops, tables whose address is only known at run time.
    # The recompiler has to dispatch these at run time.
    regs = collections.Counter(REG[r] for _, r in stats["unresolved"].values())
    hosts = sorted({fn for fn, _ in stats["unresolved"].values()})
    print("unresolved jr by register:", ", ".join(f"{k} {v}" for k, v in regs.most_common()))
    print(f"functions that need run-time dispatch: {len(hosts)}, from {hosts[0]:08X} to {hosts[-1]:08X}")
    # Contiguous unreached runs: code we failed to find, or data sitting between functions.
    runs, prev = [], None
    for a in unreached:
        if prev is not None and a - prev <= 16:
            runs[-1][1] = a
        else:
            runs.append([a, a])
        prev = a
    print(f"unreached runs: {len(runs)}; largest:")
    for a, b in sorted(runs, key=lambda r: r[0] - r[1])[:25]:
        ws = [exe.word(x) for x in range(a, b + 4, 4)]
        ok = sum(valid(w) for w in ws) * 100 // len(ws)
        text = sum(all(32 <= c < 127 or c == 0 for c in struct.pack("<I", w)) for w in ws) * 100 // len(ws)
        ptrs = sum(exe.has(w) for w in ws) * 100 // len(ws)
        rets = sum(w == 0x03E00008 for w in ws)
        print(f"  {a:08X}-{b + 4:08X} {(b + 4 - a):6d} B  valid {ok:3d}%  ascii {text:3d}%  pointers {ptrs:3d}%  jr-ra {rets}")

    # Load delay: on this CPU the instruction right after a load still sees the register's
    # old value. Compilers never rely on it; hand-written code sometimes does. Every hit is
    # a place where an interpreter or translator that ignores the delay may go wrong.
    # Only straight-line code is checked, not a load sitting in a branch delay slot.
    hits = collections.Counter()
    for pc in sorted(owner):
        w = exe.word(pc)
        op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
        is_load = 0x20 <= op <= 0x26 or (op in (0x10, 0x12) and rs in (0, 2))
        if not is_load or rt == 0 or pc + 4 not in owner:
            continue
        nxt = exe.word(pc + 4)
        if op in (0x22, 0x26) and nxt >> 26 in (0x22, 0x26) and (nxt >> 16) & 31 == rt:
            continue  # lwl/lwr pair: the standard unaligned load
        if rt in reads(nxt):
            hits[pc & ~0xFFF] += 1
    print(f"instructions that read a register right after it is loaded: {sum(hits.values())}")
    if hits:
        print("  by region:", ", ".join(f"{a:08X} x{n}" for a, n in sorted(hits.items())))

    if len(sys.argv) > 2:
        sizes = collections.Counter(owner.values())
        with open(sys.argv[2], "w") as f:
            for a in funcs:
                f.write(f"{a:08X} {sizes[a]}{' dispatch' if a in hosts else ''}\n")


if __name__ == "__main__":
    main()
