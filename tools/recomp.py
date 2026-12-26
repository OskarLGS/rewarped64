"""Translate the functions of a PS-X EXE from MIPS to C.

Usage: python -I tools/recomp.py <PS-X EXE> <output.c>

Every function found by analyze.py becomes one C function. The C code works on the same
register file and memory as the interpreter, one statement per instruction, so the two
can be compared exactly. How the pieces fit is explained in docs/04-translating-to-c.md.
"""
import hashlib
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # the tools run with python -I
from analyze import Exe, discover, reads, simm  # noqa: E402
from recomp_ways import write_ways  # noqa: E402

MAX_BLOCK = 200  # instructions; the map stores a block's length in one byte
NEAR = 2500      # instructions; in a function shorter than this, two places are never 32 KB apart on the N64
MIDDLE = 254     # in the map: a place inside a block where other functions jump to (see middles)


def is_control(w):
    op, rt, fn = w >> 26, (w >> 16) & 31, w & 63
    return (op == 0 and fn in (8, 9)) or op in (2, 3, 4, 5, 6, 7) or (op == 1 and rt in (0, 1, 0x10, 0x11))


def load_target(w):
    """Register a load fills, or 0. Reads from the coprocessors arrive late like memory loads."""
    op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
    if 0x20 <= op <= 0x26 or (op == 0x10 and rs == 0) or (op == 0x12 and not w & (1 << 25) and rs in (0, 2)):
        return rt
    return 0


def sees_old(w, r):
    """Would this instruction, run right after a load into register r, see the old value?
    The two halves of an unaligned load (lwl, lwr) merge with the value on its way instead."""
    op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
    if op in (0x22, 0x26):
        return rs == r
    return r in reads(w)


def reg(n):
    return f"R[{n}]" if n else "0u"


def assign(n, expr):
    """Register 0 is always zero: writes to it vanish, but a load still has to happen."""
    return f"R[{n}] = {expr};" if n else f"(void)({expr});"


def plain(w, pc, late=False):
    """C for one instruction that is not a jump or branch. late: a load whose value must not
    reach its register yet, because whatever runs next may still need the old one."""
    if late:
        text = plain(w, pc)
        rt = (w >> 16) & 31
        assert text.startswith(f"R[{rt}] = ")
        return f"load_waits({rt}, {text[len(f'R[{rt}] = '):-1]});"
    op, rs, rt, rd, sa, fn = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31, w & 63
    S, T, imm = reg(rs), reg(rt), w & 0xFFFF
    sx = f"0x{simm(w) & 0xFFFFFFFF:X}u"
    ea = f"{S} + {sx}" if rs else sx
    if w == 0:
        return ";"
    if op == 0:
        simple = {0x00: f"{T} << {sa}", 0x02: f"{T} >> {sa}", 0x03: f"(uint32_t)((int32_t){T} >> {sa})",
                  0x04: f"{T} << ({S} & 31)", 0x06: f"{T} >> ({S} & 31)", 0x07: f"(uint32_t)((int32_t){T} >> ({S} & 31))",
                  0x10: "cpu.hi", 0x12: "cpu.lo",
                  0x20: f"{S} + {T}", 0x21: f"{S} + {T}", 0x22: f"{S} - {T}", 0x23: f"{S} - {T}",
                  0x24: f"{S} & {T}", 0x25: f"{S} | {T}", 0x26: f"{S} ^ {T}", 0x27: f"~({S} | {T})",
                  0x2A: f"(int32_t){S} < (int32_t){T}", 0x2B: f"{S} < {T}"}
        if fn in simple:
            return assign(rd, simple[fn])
        return {0x0C: "sys_call();", 0x0D: f'fatal("break at %08X", 0x{pc:08X}u);',
                0x11: f"cpu.hi = {S};", 0x13: f"cpu.lo = {S};",
                0x18: f"op_mult({S}, {T});", 0x19: f"op_multu({S}, {T});",
                0x1A: f"op_div({S}, {T});", 0x1B: f"op_divu({S}, {T});"}.get(
                    fn, f'fatal("unknown instruction %08X at %08X", 0x{w:08X}u, 0x{pc:08X}u);')
    if op in (8, 9):
        return assign(rt, ea)
    if op == 0x0A:
        return assign(rt, f"(int32_t){S} < (int32_t){sx}")
    if op == 0x0B:
        return assign(rt, f"{S} < {sx}")
    if op in (0x0C, 0x0D, 0x0E):
        return assign(rt, f"{S} {'&|^'[op - 0x0C]} 0x{imm:X}u")
    if op == 0x0F:
        return assign(rt, f"0x{imm << 16:X}u")
    if op == 0x10:
        if rs == 0:
            return assign(rt, f"cpu.cop0[{rd}]")
        if rs == 4:
            return f"cop0_write({rd}, {T});"
        if rs == 0x10:
            return "cop0_restore();"
    if op == 0x12:
        if w & (1 << 25):
            return f"gte_command(0x{w:08X}u);"
        if rs in (0, 2):
            return assign(rt, f"gte_read({rd + (32 if rs == 2 else 0)})")
        if rs in (4, 6):
            return f"gte_write({rd + (32 if rs == 6 else 0)}, {T});"
    sum_, ea = ea, f"GUEST({S}, {sx})"
    loads = {0x20: f"mem_s8({ea})", 0x21: f"mem_s16({ea})",
             0x22: f"op_lwl({T}, {sum_})", 0x23: f"mem_r32({ea})", 0x24: f"mem_r8({ea})",
             0x25: f"mem_r16({ea})", 0x26: f"op_lwr({T}, {sum_})"}
    if op in loads:
        return assign(rt, loads[op])
    stores = {0x28: "mem_w8", 0x29: "mem_w16", 0x2A: "op_swl", 0x2B: "mem_w32", 0x2E: "op_swr"}
    if op in stores:
        return f"{stores[op]}({sum_ if op in (0x2A, 0x2E) else ea}, {T});"
    if op == 0x32:
        return f"gte_write({rt}, mem_r32({ea}));"
    if op == 0x3A:
        return f"mem_w32({ea}, gte_read({rt}));"
    return f'fatal("unknown instruction %08X at %08X", 0x{w:08X}u, 0x{pc:08X}u);'


def talks_to_hardware(exe, addrs):
    """Does this function make the address of a hardware register, or take one from the libraries' tables
    of them (a word of the executable, at a fixed address, that holds it)? On the N64 an ordinary access
    to a hardware register is very slow (n64/mem.S), so such functions go to memory the other way."""
    def is_register(v):
        return 0x1F801000 <= v & 0x1FFFFFFF < 0x1F803000
    high = {}  # register: its upper half, set by lui
    for pc in addrs:
        w = exe.word(pc)
        op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
        if op == 0x0F:
            high[rt] = (w & 0xFFFF) << 16
        elif rs in high and op in (9, 0x0D, 0x23):
            v = high[rs] | (w & 0xFFFF) if op == 0x0D else (high[rs] + simm(w)) & 0xFFFFFFFF
            if is_register(exe.word(v) if op == 0x23 and exe.has(v) else v):
                return True
            if op == 0x23:
                high.pop(rt, None)
    return False


class Function:
    def __init__(self, exe, start, addrs, owner, tables):
        self.exe, self.start, self.owner, self.tables = exe, start, owner, tables
        self.addrs = sorted(addrs)
        self.hardware = talks_to_hardware(exe, self.addrs)
        self.own = set(addrs)
        self.ok = True
        self.slots = set()    # delay slots: emitted together with their branch
        self.foreign = set()  # functions that own one of our delay slots
        self.leaders = set()  # block starts: the only places where execution can enter
        self.find_blocks()

    def find_blocks(self):
        exe, own = self.exe, self.own
        leaders = {self.start}
        for pc in self.addrs:
            w = exe.word(pc)
            if not is_control(w):
                continue
            if pc + 4 not in self.owner or is_control(exe.word(pc + 4)):
                self.ok = False  # a jump in a delay slot, or a slot nobody reached: not code
                return
            if pc + 4 in own:
                self.slots.add(pc + 4)
            else:  # hand-written code: the slot is the first instruction of the next function
                self.foreign.add(self.owner[pc + 4])
            op = w >> 26
            leaders.add(pc + 8)
            if op in (1, 4, 5, 6, 7):
                leaders.add(pc + 4 + simm(w) * 4)
            elif op == 2:
                leaders.add((pc & 0xF0000000) | ((w & 0x3FFFFFF) << 2))
            leaders.update(self.tables.get(pc, ()))
        leaders &= own
        # Whatever is not reached by falling through from the previous instruction is a block start too.
        prev = None
        for pc in self.addrs:
            if prev != pc - 4 or (pc - 8 in own and is_control(exe.word(pc - 8))):
                leaders.add(pc)
            prev = pc
        # Load delay: where the instruction after a load reads the loaded register, that instruction
        # starts a block of its own. Blocks are where a load still on its way is dealt with.
        for pc in self.addrs:
            r = load_target(exe.word(pc))
            if r and pc + 4 in own and not is_control(exe.word(pc)) and sees_old(exe.word(pc + 4), r):
                leaders.add(pc + 4)
        # Hand-written code also jumps straight into delay slots. Such a slot is emitted twice:
        # with its branch, and as a one-instruction block of its own.
        run = 0
        for pc in self.addrs:  # split very long blocks
            run = 1 if pc in leaders else run + 1
            if run > MAX_BLOCK and pc not in self.slots:
                leaders.add(pc)
                run = 1
        self.leaders = leaders
        self.middles = set()  # filled by middles()
        self.wanted = set()   # places other code may come in at: filled by ways_in()
        self.quick = set()    # leaders that only charge their time under R64_FEW; and
        self.closed = set()   # those that nobody comes in at from outside: both filled by few_checks()

    def few_checks(self):
        """With R64_FEW (docs/04) a block start asks whether the countdown ran out only where a loop closes, at the
        function's start and where a load may be on its way; and only the places somebody may come in at have a
        door. Without a question and a door there, the compiler can keep the program's registers in real ones from
        one block to the next: a door is a jump from anywhere, so at each one everything is read from memory again."""
        exe, own = self.exe, self.own
        if self.hardware or any(exe.word(pc) == 0x0000000C or exe.word(pc) >> 26 == 0x10 for pc in self.addrs):
            return  # what waits for the hardware or touches the interrupt mask keeps every question
        asks, doors = {self.start}, set(self.wanted)
        for pc in self.addrs:
            w = exe.word(pc)
            op, fn = w >> 26, w & 63
            if not is_control(w):
                if self.late(pc):
                    asks.add(pc + 4)
                continue
            t = None
            if op == 2:
                t = (pc & 0xF0000000) | ((w & 0x3FFFFFF) << 2)
            elif op in (1, 4, 5, 6, 7):
                t = pc + 4 + simm(w) * 4
                if self.late(pc + 4, pc):
                    asks.update((t, pc + 8))
            if t is not None and t <= pc:
                asks.add(t)
            if op == 3 or (op == 0 and fn == 9) or (op == 1 and (w >> 16) & 0x10):
                doors.add(pc + 8)  # a callee that did not come back here is passed up, and comes in again
            asks.update(self.tables.get(pc, ()))
        asks.update(a for a in self.leaders if is_objects(exe, a) or is_scenery(exe, a) or is_wait_loop(exe, a) or a in HAND_OK or a in PART_PLACES)
        if self.start in IN_PARTS_AT:
            asks.update(IN_PARTS_AT[self.start][1])
        self.quick = self.leaders - asks
        self.closed = self.quick - doors

    def late(self, pc, slot_of=None):
        """Must the load at pc keep its value waiting? Yes if any instruction that can run next
        reads that register, or if we cannot know what runs next."""
        exe = self.exe
        r = load_target(exe.word(pc))
        if not r:
            return False
        if slot_of is None:
            nexts = [pc + 4]
        else:
            w = exe.word(slot_of)
            op = w >> 26
            if op == 0:  # jr, jalr: anywhere
                return True
            if op in (2, 3):
                nexts = [(slot_of & 0xF0000000) | ((w & 0x3FFFFFF) << 2)]
            else:
                nexts = [slot_of + 4 + simm(w) * 4, slot_of + 8]
        return any(not exe.has(n) or sees_old(exe.word(n), r) for n in nexts)

    def block_length(self, pc):
        n = 0
        while pc in self.own and (n == 0 or pc not in self.leaders):
            n += 1
            if is_control(self.exe.word(pc)):
                return n + 1
            pc += 4
        return n

    def words_sum(self):
        """What runtime/natives.txt keeps to know the function again."""
        return hashlib.md5(b"".join(self.exe.word(x).to_bytes(4, "little") for x in sorted(self.addrs))).hexdigest()

    def emit(self, out, compiled):
        """compiled: address -> start of the compiled function that has a block there."""
        exe, name = self.exe, f"f_{self.start:08X}"

        def onward(link):  # where one of ours leaves for: the register may name a return or a jump
            return "R[31]" if link == 31 else "script_goto()" if link == 7 else f"recomp_goto(R[{link}])"

        def enter(t):  # into the function at t: straight into ours when it was rewritten by hand (HAND_OK)
            if t in IN_PARTS_AT and compiled.get(t) == t and t != self.start:
                return f"f_{t:08X}(0)" if IN_PARTS_AT[t][2] else f"IN_PARTS({IN_PARTS_AT[t][0]}, f_{t:08X})"
            if t not in HAND_OK or t not in compiled or compiled[t] == self.start:
                return call(t)
            fn, link, pc_only, whole = HAND_OK[t]
            how = "NATIVE_PC" if pc_only else "NATIVE_WHOLE" if whole else "NATIVE"
            if compiled[t] != t:  # a way into the middle of another function
                return f"({how}({fn}, 0x{t:08X}u, {link}) ? {onward(link)} : {call(t)})"
            return f"({how}({fn}, 0x{t:08X}u, {link}) ? {onward(link)} : f_{t:08X}(1))"  # 1: in at the start, without asking ours again

        def plain(*what):
            text = globals()["plain"](*what)
            return text.replace("mem_", "any_") if self.hardware else text

        def call(t):
            if compiled[t] != t:
                self.reached.add(t)
            return call_(t)

        def call_(t):  # 0 stands for the function's first block, the usual way in: shorter to pass, and no need to look it up
            return f"f_{compiled[t]:08X}({'0' if compiled[t] == t else f'0x{t:08X}u'})"

        def go(t):  # leave this function for address t
            if t in (0xA0, 0xB0, 0xC0):
                return f"return bios_call(0x{t:X}u);"
            if t in compiled:
                return f"return {call(t)};"
            return f"return 0x{t:08X}u;"

        def jump(t):
            return f"goto L_{t:08X};" if t in self.leaders else go(t)

        # A block has two labels: L_ where it starts and is charged, B_ right after, for when that is done.
        # Coming in anywhere but at the first block is rare, so it goes through a table of places (data, which
        # does not take up room in the processor's instruction cache) and the general rule in block_enter.
        doors = {a: f"B_{a:08X}" for a in self.leaders} | {a: f"M_{a:08X}" for a in self.middles}
        first, last = min(doors), max(doors)
        if self.start in ABSENT:
            # The disc's and the controllers' libraries, whose calls are answered one level higher (n_cd.c, n_hw.c): the N64 has
            # their doors, and behind them nothing. What nobody should reach would be the interpreter's work.
            guard, fn = ABSENT[self.start]
            out.append(f"#if defined R64_SMALL && defined {guard}\nuint32_t {name}(uint32_t pc)\n{{")
            if fn:
                out.append(f"    int {fn}(void);\n    if (pc <= 1) goto L;\n    if (pc != 0x{self.start:08X}u) {{ interp_force = 1; return pc; }}")
                out.append("    if (block_enter(pc)) return interp_leave;\n    goto B;")
                out.append(f"slow: if (block_slow(0x{self.start:08X}u)) return interp_leave;\n    goto B;")
                out.append(f"L: BLOCK(0, {self.block_length(self.start)}); B:\n    if ({fn}()) return R[31];")
                out.append(f"    interp_force = 1; return 0x{self.start:08X}u;\n}}\n#else")
            else:
                out.append(f"    interp_force = 1; return pc > 1 ? pc : 0x{self.start:08X}u;\n}}\n#else")
        hand = NATIVES.get(self.start) if self.start in HAND_OK else None  # a function rewritten by hand: runtime/n_<name>.c
        if self.start in DROPPED:
            # Reached only through a whole native's own table of jumps: on the N64 the interpreter takes it, if ever.
            # But a call made by ours may return into it: that goes back to ours.
            ways = {}
            for a in sorted(self.leaders):
                if a in PART_PLACES and not PART_PLACES[a][1]:
                    ways.setdefault(PART_PLACES[a][0], []).append(a)
            back = "".join("".join(f" case 0x{a:08X}u:" for a in w) + f" return block_enter(pc) ? interp_leave : {fn}(pc);" for fn, w in ways.items())
            out.append(f"#ifdef R64_SMALL\nuint32_t {name}(uint32_t pc)\n{{\n" + (f"    switch (pc) {{{back} }}\n" if back else "") + f"    interp_force = 1; return pc > 1 ? pc : 0x{self.start:08X}u;\n}}\n#else")
        if self.start in WAYS_ONLY:
            # One of a family of hand-written functions that ours does whole, coming in at several places of them (the
            # script interpreter): the N64 has those ways in and nothing of the original.
            ways = [(a, HAND_OK[a]) for a in sorted(self.leaders | self.middles) if a in HAND_OK]
            out.append(f"#ifdef R64_SMALL\nuint32_t {name}(uint32_t pc)\n{{")
            if ways:
                at_start = ways[0][0] == self.start
                out.append("    if (pc <= 1) " + ("goto L;" if at_start else f"{{ interp_force = 1; return 0x{self.start:08X}u; }}"))
                out.append("    switch (pc) {" + "".join(f" case 0x{a:08X}u:" for a, _ in ways) + " break; default: interp_force = 1; return pc; }")
                out.append("    if (block_enter(pc)) return interp_leave;")
                if at_start:
                    out.append(f"    goto B;\nslow: if (block_slow(0x{self.start:08X}u)) return interp_leave;\n    pc = 0x{self.start:08X}u; goto B;")  # BLOCK left its own number in pc
                    out.append(f"L: BLOCK(0, {self.block_length(self.start)}); pc = 0x{self.start:08X}u; B:")
                out.append("    switch (pc) {" + "".join(f" case 0x{a:08X}u: if ({h[0]}()) return {onward(h[1])}; break;" for a, h in ways) + " }")
                out.append("    interp_force = 1; return pc;\n}\n#else")
            else:
                out.append(f"    interp_force = 1; return pc > 1 ? pc : 0x{self.start:08X}u;\n}}\n#else")
        parts = IN_PARTS_AT.get(self.start)
        if parts and not parts[2]:
            # One that calls the game's functions and comes in again where they return (runtime/parts.h): on the N64
            # it is all there is. Coming in at any other place (a snapshot made elsewhere, or where ours leaves the
            # rest to the original) is the interpreter's work, a block at a time, until it returns or reaches one of ours.
            ways = "".join(f" case 0x{a:08X}u:" for a in parts[1])
            out.append(f"#ifdef R64_SMALL\nuint32_t {name}(uint32_t pc)\n{{")
            out.append(f"    if (pc <= 1 || pc == 0x{self.start:08X}u) return {parts[0]}(0);")
            out.append(f"    switch (pc) {{{ways} break; default: interp_force = 1; return pc; }}" if ways else "    interp_force = 1; return pc;")
            if ways:
                out.append(f"    if (block_enter(pc)) return interp_leave;\n    return {parts[0]}(pc);")
            out.append("}\n#else")
        if self.start in DOORS:
            # A door to the kernel: all share one way in (door_opened, with the tables), each with its address.
            out.append(f"#ifdef R64_SMALL\nuint32_t {name}(uint32_t pc) {{ return door_opened(pc, 0x{self.start:08X}u); }}\n#else")
        if hand and hand[4]:
            # One that always does the whole job: on the N64 its translated body is left out, which frees the
            # room it took. Coming in anywhere but at its start can only be a jump into its middle, which the
            # interpreter takes (interp_force), one block at a time.
            fn, link = hand[1], hand[2]
            out.append(f"#ifdef R64_SMALL\nuint32_t {name}(uint32_t pc)\n{{\n    int {fn}(void);")
            out.append(f"    if (pc <= 1) goto L;\n    if (pc != 0x{self.start:08X}u) {{ interp_force = 1; return pc; }}")
            out.append("    if (block_enter(pc)) return interp_leave;\n    goto B;")
            out.append(f"slow: if (block_slow(0x{self.start:08X}u)) return interp_leave;\n    goto B;")
            out.append(f"L: BLOCK(0, {self.block_length(self.start)}); B: {fn}();\n    return R[{link}];\n}}\n#else")
        if self.start in SCENERY_WHOLE:
            # The scenery's routine, which runtime/world.c does to the end every time on this disc (chapter 9): the N64
            # carries nothing of it. Should ours ever not know what to do, that is said, and not a picture with a hole in it.
            out.append(f"#ifdef R64_SMALL\nuint32_t {name}(uint32_t pc)\n{{\n    if (pc > 1 && pc != 0x{self.start:08X}u) {{ interp_force = 1; return pc; }}")
            out.append(f"    if (pc > 1) {{ if (block_enter(pc)) return interp_leave; goto B; }}\n    goto L;")
            out.append(f"slow: if (block_slow(0x{self.start:08X}u)) return interp_leave;\n    goto B;")
            out.append(f"L: BLOCK(0, {self.block_length(self.start)}); B:\n    if (!native_world(0x{self.start:08X}u)) fatal(\"the scenery asks for a way of drawing that world.c does not have\");\n    return R[31];\n}}\n#else")
        out.append(f"uint32_t {name}(uint32_t pc)\n{{")  # not static: the functions are spread over PARTS files
        if len(doors) > 1:
            kind = "NEAR_LABEL" if len(self.addrs) < NEAR else "int"
            out.append(f"    static const {kind} at[] DOORS = {{" + ",".join((f"DOOR(&&{doors[a]}-&&go)" if a in self.closed and a not in self.middles else f"&&{doors[a]}-&&go") if a in doors else "0" for a in range(first, last + 4, 4)) + "};")
        for a in sorted(self.leaders):
            # runtime/objects.c can do the object loop's work. Asked on the way in and not at the label,
            # because the loop itself goes back to the same address for every strip of triangles.
            if is_objects(exe, a):
                out.append(f"    if (native_on && (pc == 0x{a:08X}u{' || !pc' if a == self.start else ''}) && native_objects(0x{a:08X}u)) return R[31];")
        out.append(f"    if ({'pc <= 1' if hand else '!pc'}) goto L_{self.start:08X};")
        if any(self.tables.get(pc) for pc in self.addrs):
            out.append(f"in: if (pc - 0x{first:08X}u > 0x{last - first:X}u || (pc & 3) || !at[(pc - 0x{first:08X}u) >> 2]) return recomp_goto(pc);")
        if self.closed - self.middles:
            out.append(f"    NO_DOOR(at[(pc - 0x{first:08X}u) >> 2])")
        out.append("    if (block_enter(pc)) return interp_leave;")
        out.append(f"go: goto *(&&go + at[(pc - 0x{first:08X}u) >> 2]);" if len(doors) > 1 else f"go: goto {doors[first]};")
        out.append(f"slow: pc = 0x{first:08X}u + pc * 4; if (block_slow(pc)) return interp_leave; goto go;")
        falls = False
        prev = None
        hooks = {}
        for pc in self.addrs:
            if pc in self.slots and pc not in self.leaders:
                continue
            if falls and prev != pc - 4:
                out.append("    " + go(prev + 4))
            if pc in self.leaders:
                wait = "interp_wait_turns(~0ull); " if is_wait_loop(exe, pc) else ""  # see interp.c: the wait-for-frame loop
                idle = f" interp_idle_turn(0x{pc:08X}u, ~0ull);" if pc in IDLE_HEADS else ""  # see interp.c: the controller driver's waits
                out.append(f"L_{pc:08X}: {wait}{'QUICK' if pc in self.quick else 'BLOCK'}({(pc - first) // 4}, {self.block_length(pc)}); B_{pc:08X}:;{idle}")
                if is_scenery(exe, pc):  # runtime/world.c can do this routine's work itself
                    out.append(f"    if (native_on && native_world(0x{pc:08X}u)) return R[31];")
                if pc == self.start and pc in CD_HOOKS:  # the CD library done by hand (n_cd.c): a switch of its own, never compared call by call
                    out.append(f"    {{ int {CD_HOOKS[pc]}(void); if (cd_direct && {CD_HOOKS[pc]}()) return R[31]; }}")
                if pc == self.start and pc in HW_HOOKS:  # the pad library done by hand (n_hw.c): a switch of its own, never compared call by call
                    out.append(f"    {{ int {HW_HOOKS[pc]}(void); if (hw_direct && {HW_HOOKS[pc]}()) return R[31]; }}")
                if pc in HAND_OK:  # at the start, or a way into the middle of a function rewritten by hand
                    fn, link, pc_only, _ = HAND_OK[pc]
                    # pc is 1 when a caller has asked ours already (enter above) and ours left the call to the original
                    skip = "pc != 1 && " if pc == self.start else ""
                    out.append(f"    if ({skip}{'NATIVE_PC' if pc_only else 'NATIVE'}({fn}, 0x{pc:08X}u, {link})) return {onward(link)};")
                here = parts if parts and (pc == self.start or pc in parts[1]) else (PART_PLACES[pc][0], 0, PART_PLACES[pc][1]) if pc in PART_PLACES else None
                if here:  # a "parts" function's start or one of its places, in this function or, for a case of a jump table, in the one the analysis made of it
                    skip = "pc != 1 && " if pc == self.start else ""
                    ask = f"    {{ uint32_t t; if ({skip}native_on && native_part({here[0]}, 0x{pc:08X}u, {int(here is parts and pc == self.start)}, &t)) return t; }}"
                    out.append(f"#ifndef R64_SMALL\n{ask}\n#endif" if here[2] else ask) if here is parts or here[2] else out.append(f"#ifdef R64_SMALL\n    return {here[0]}(0x{pc:08X}u); /* the N64 asks nobody */\n#else\n{ask}\n#endif")
                if pc == self.start and pc in DOORS:
                    out.append(f"    {{ uint32_t t; if (native_on && native_part({DOORS[pc]}, 0x{pc:08X}u, 0, &t)) return t; }}")
            if pc in self.middles:
                out.append(f"M_{pc:08X}:;")
            w = exe.word(pc)
            op, rs, rt, rd, fn = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, w & 63
            falls, prev = True, pc
            if not is_control(w):
                out.append("    " + plain(w, pc, self.late(pc)))
                continue
            slot = plain(exe.word(pc + 4), pc + 4, self.late(pc + 4, pc))
            if op == 0 and slot.startswith("load_waits"):  # to an address in a register: nobody knows what it reads first
                slot = slot.replace("load_waits", "LOAD_WAITS", 1)
            ret = pc + 8
            prev = pc + 4
            # After a call, execution goes on at ret, in this function, only if the callee really
            # returned there. Anything else (an interrupt, a longjmp, a return address kept in
            # another register) is passed up until someone can deal with it.
            check = f"if (p != 0x{ret:08X}u) return p;"
            if op == 0 and fn == 8:  # jr
                if self.tables.get(pc):  # most likely to somewhere in this same function
                    out.append(f"    pc = {reg(rs)}; {slot} goto in;")
                else:
                    out.append(f"    {{ uint32_t t = {reg(rs)}; {slot} return {'t' if rs == 31 else 'recomp_goto(t)'}; }}")
                falls = False
            elif op == 0 and fn == 9:  # jalr
                out.append(f"    {{ uint32_t t = {reg(rs)}, p; {assign(rd, f'0x{ret:08X}u')} {slot} p = recomp_call(t); {check} }}")
            elif op == 2:  # j
                t = (pc & 0xF0000000) | ((w & 0x3FFFFFF) << 2)
                direct = (t in HAND_OK or t in IN_PARTS_AT) and t not in self.leaders and not self.late(pc + 4, pc)
                out.append(f"    {slot} {f'return {enter(t)};' if direct else jump(t)}")
                falls = False
            elif op == 3:  # jal
                # A function rewritten by hand is called straight, without going through the translated one's
                # first block, unless the delay slot leaves a load on its way: blocks are where that is dealt with.
                t = (pc & 0xF0000000) | ((w & 0x3FFFFFF) << 2)
                to = (enter(t) if not self.late(pc + 4, pc) else call(t)) if t in compiled else f"0x{t:08X}u"
                out.append(f"    {{ uint32_t p; R[31] = 0x{ret:08X}u; {slot} p = {to}; {check} }}")
                for loop, ours in (is_second_objects, "native_objects"), (is_second_cut, "native_cut"):  # the second game's loops have no way in of their own: they begin after this call
                    if loop(exe, ret):
                        out.append(f"    if (native_on && {ours}(0x{ret:08X}u)) return R[31];")
            else:  # conditional branches
                S, T = reg(rs), reg(rt)
                cond = {4: f"{S} == {T}", 5: f"{S} != {T}", 6: f"(int32_t){S} <= 0", 7: f"(int32_t){S} > 0",
                        1: f"(int32_t){S} {'>=' if rt & 1 else '<'} 0"}[op]
                link = f" R[31] = 0x{ret:08X}u;" if op == 1 and rt & 0x10 else ""
                t = pc + 4 + simm(w) * 4
                target = f"return {enter(t)};" if (t in HAND_OK or t in IN_PARTS_AT) and t not in self.leaders and not self.late(pc + 4, pc) else jump(t)
                native = ("native_reflection" if is_reflection(exe, t)
                          else "native_cut" if is_cut(exe, t)
                          else "native_mirror" if is_mirror(exe, t) else None)
                if native and not t <= pc < t + (0x3B8 if native == "native_mirror" else 0x1000):  # runtime/objects.c draws the whole object, reflected, cut or mirrored
                    hooks[t] = f"H_{t:08X}: if (native_on && {native}(0x{t:08X}u)) return R[31]; {target}"
                    target = f"goto H_{t:08X};"  # one call per function: the N64 has little memory to spare
                if w >> 16 == 0x1000:  # beq zero,zero: always taken
                    out.append(f"    {slot} {target}")
                    falls = False
                else:
                    out.append(f"    {{ int c = {cond};{link} {slot} if (c) {target} }}")
            if falls and pc + 4 in self.leaders:  # the slot is a block too: step over it
                out.append("    " + jump(ret))
                falls = False
        if falls:
            out.append("    " + go(prev + 4))
        out.extend(hooks.values())
        out.append("}\n#endif\n" if hand and hand[4] or parts and not parts[2] or self.start in DROPPED or self.start in WAYS_ONLY or self.start in SCENERY_WHOLE or self.start in DOORS else "}\n")
        if self.start in ABSENT:
            out.append("#endif\n")


WAIT_HEAD = (0x8FA20010, 0, 0x2442FFFF, 0xAFA20010, 0x8FA20010, 0, 0x1443000C, 0)


def is_wait_loop(exe, pc):
    """The head of the library's wait-for-frame loop, by the same instructions interp_find_wait looks for."""
    return exe.has(pc + 0x60) and all(exe.word(pc + 4 * i) == w for i, w in enumerate(WAIT_HEAD)) and exe.word(pc + 0x5C) == 0x1440FFE8


TIMER_CHECK = (0x3C031F80, 0x94631124, 0x2402FFFF, 0x10620007, 0x3C041F80, 0x34841124)


def stores_or_calls(w):
    op, fn = w >> 26, w & 63
    return 0x28 <= op <= 0x2E or op in (0x3A, 3, 0x10, 0x12) or (op == 0 and fn in (9, 12, 13))


def idle_heads(exe, leaders):
    """The heads of the controller driver's waits on timer 2, as interp.c's find_idle finds them: a call to the
    small function that looks at the timer, in a loop that stores nothing and calls nothing else."""
    words = range(exe.base, exe.base + 4 * len(exe.words), 4)
    t = None
    for a in words:
        if all(exe.word(a + 4 * i) == w for i, w in enumerate(TIMER_CHECK)):
            i = next((i for i in range(64) if exe.word(a + 4 * i) == 0x03E00008 or stores_or_calls(exe.word(a + 4 * i))), 64)
            if i < 64 and exe.word(a + 4 * i) == 0x03E00008 and not stores_or_calls(exe.word(a + 4 * i + 4)):
                t = a
                break
    heads = []
    for a in words:
        if t is None or len(heads) == 4 or exe.word(a) != 0x0C000000 | ((t >> 2) & 0x3FFFFFF) or exe.word(a + 4) or a not in leaders:
            continue
        for b in range(a + 8, a + 64, 4):
            w = exe.word(b)
            if stores_or_calls(w) or w >> 26 == 2 or (w >> 26 == 0 and w & 63 == 8):
                break
            if (w >> 26 == 1 or 4 <= w >> 26 <= 7) and b + 4 + ((w & 0xFFFF) - ((w & 0x8000) << 1)) * 4 == a:
                if not stores_or_calls(exe.word(b + 4)):
                    heads.append(a)
                break
    return heads


SCENERY_HEAD = (0x48C02800, 0x48C03000, 0x48C03800, 0x24180555, 0x48D8E800, 0x24180400, 0x48D8F000)


SECOND_SCENERY_HEAD = SCENERY_HEAD[:3] + (0x84990000, 0x24BE0018)  # the second game's: no depth scales


def natives():
    """Functions rewritten by hand, from runtime/natives.txt: address, the sum of the function's words (so that
    another disc, where something else lives at that address, keeps its translated code), its name in C (the file
    is runtime/n_<name>.c), and the register that holds where it returns to when that is not ra (hand-written code
    returns through others too); "pc" keeps one off the N64 (R64_SMALL) until it is measured faster there; "whole"
    says it never leaves a call to the original, so the N64 build need not carry the translated body, and the
    addresses after it are functions only its own jumps reach, left out too; "cd" is a call of the CD library,
    done without the drive when cd_direct is on (runtime/n_cd.c), never compared call by call; "hw" is a call of
    the controller library, done without the serial port when hw_direct is on (runtime/n_hw.c); "parts" is one that calls
    the game's own functions, and the addresses after it are where it comes in again when they return (runtime/parts.h); those
    places may lie in other functions than its own (the analysis makes each case of a jump table a function); "falls" is
    one that begins with a few instructions and falls into the next function, the sum then being of the whole run; "drops", last on a
    "parts" line, is followed by the functions that only its own jump table reaches: left out of the N64 build, and in the sum too; on
    a line that is neither "parts" nor "whole" it says that this function and those after the word are done by ours alone, coming in at
    the places of them that have lines of their own: the N64 has those ways in and nothing else of them; on a "cd" or "hw" line, that
    only that library's own calls get to those, by ours or not: with no such hardware the N64 goes without them; "scenery" is the routine that world.c does itself, found by
    how it begins (is_scenery) and compared there: the line says that on this disc it is never left to the original, so that
    the N64 build does without it and without the functions after the word, which only it reaches (they are in the sum too);
    "doors" are the pieces that enter the kernel (runtime/n_kernel_doors.c), all in one line and all in its sum, each told its own
    address; "data", in the same way, is what the analysis took for code and is not: the N64 goes without it; "spare", what is by
    hand (each has a line of its own too) and nothing in the game gets to (tools/reach.py): the N64 stops, saying so, if it does."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "runtime", "natives.txt")
    lines = [l.split() for l in open(path) if l.strip() and not l.startswith("#")]
    SCENERY.update({int(p[0], 16): (p[1], [int(x, 16) for x in p[4:]]) for p in lines if p[3:4] == ["scenery"]})
    GROUPS.update({int(p[0], 16): (p[1], p[2], p[3], [int(x, 16) for x in p[4:]]) for p in lines if p[3:4] in (["doors"], ["data"], ["spare"])})
    lines = [p for p in lines if p[3:4] not in (["scenery"], ["doors"], ["data"], ["spare"])]
    drops = {int(p[0], 16): [int(x, 16) for x in p[p.index("drops") + 1:]] for p in lines if "drops" in p}
    lines = [p[:p.index("drops")] if "drops" in p else p for p in lines]
    table = {}
    for p in lines:  # an address may have a line for each disc (another game's function at the same place): the first stays here,
        entry = (p[1], p[2], next((int(x) for x in p[3:] if x.isdigit() and len(x) <= 2), 31), "pc" in p[3:], "whole" in p[3:],
                               [int(x, 16) for x in p[3:] if len(x) == 8], "cd" in p[3:], "hw" in p[3:], "parts" in p[3:], "falls" in p[3:], drops.get(int(p[0], 16), []))
        if int(p[0], 16) in table:  # and hand_ok() takes instead the one whose sum is this disc's
            ALTERNATIVES.setdefault(int(p[0], 16), []).append(entry)
        else:
            table[int(p[0], 16)] = entry
    return table


SCENERY = {}  # the line marked "scenery": address -> (sum, the functions only it reaches)
SCENERY_WHOLE = set()  # its address, if it is that routine on this disc: filled in main()
GROUPS = {}  # the lines marked "doors", "data" and "spare": address -> (sum, name, which of the three, the other addresses)
SPARE = set()  # functions by hand that nothing in the game gets to: filled in main()
DOORS = {}  # address -> name, for those of this disc: filled in main()
ALTERNATIVES = {}  # address -> the other lines of natives.txt for it
NATIVES = natives()
IN_PARTS_AT = {}  # address -> (name, the places it comes in again, PC only), for the lines marked "parts": filled in main() too
HAND_OK = {}  # address -> (name, link register, pc only, whole), for the lines of natives.txt whose sum matches: filled in main()


def fall_chain(f, by_start):
    """The addresses of a function and of those it falls into, one after the other: the end of a function that does not
    end in a jump goes on at the next, which the analysis made a function of its own. Empty when it does not fall into one."""
    addrs, g = set(f.addrs), f
    while True:
        last = max(g.addrs)
        before = f.exe.word(last - 4)
        if before >> 26 == 2 or (before >> 26 == 0 and before & 63 == 8) or before >> 16 == 0x1000:  # j, jr, b: it does not fall
            return addrs
        g = by_start.get(last + 4)
        if g is None:
            return set()
        addrs |= set(g.addrs)


def native_words(f, native, by_start, owner_of):
    """What the sum of a line of natives.txt is of: the function; with "falls" those it falls into; and, for a "parts" line, the
    functions that hold the places where its calls return, when they are not its own (the cases of a jump table)."""
    addrs = set(f.addrs)
    if native[9]:
        addrs = fall_chain(f, by_start)
    if native[8]:
        for a in native[5]:
            if a in owner_of:
                addrs |= set(owner_of[a].addrs)
    for a in native[10]:
        if a in by_start:
            addrs |= set(by_start[a].addrs)
    return sorted(addrs)


def hand_ok(good):
    """Which lines of natives.txt are the function at their address on this disc. At a function's start the
    sum is of the whole function; at a way into its middle, from there to the first jr. A line whose sum is the
    one on this disc and still does not get hooked is a mistake, not another disc: it stops the translation."""
    owner_of = {a: f for f in good for a in f.leaders}
    by_start = {f.start: f for f in good}
    for pc, others in ALTERNATIVES.items():
        for entry in others if pc in by_start else []:
            if hashlib.md5(b"".join(by_start[pc].exe.word(x).to_bytes(4, "little") for x in native_words(by_start[pc], entry, by_start, owner_of))).hexdigest() == entry[0]:
                NATIVES[pc] = entry
    seen = set()
    for pc, (want, others) in SCENERY.items():
        if pc in by_start and all(a in by_start for a in others):
            words = sorted({x for a in [pc, *others] for x in by_start[a].addrs})
            sum_ = hashlib.md5(b"".join(by_start[pc].exe.word(x).to_bytes(4, "little") for x in words)).hexdigest()
            if sum_ != want:
                print(f"runtime/natives.txt: {pc:08X} is not that function here (its sum is {sum_})")
            elif not is_scenery(by_start[pc].exe, pc) or any(a in NATIVES for a in others):
                raise SystemExit(f"runtime/natives.txt: {pc:08X} is that function, but is not the scenery's, or one after it has a line of its own")
            else:
                SCENERY_WHOLE.add(pc)
                DROPPED.update(others)
    for pc, (want, fn, kind, others) in GROUPS.items():
        group = [pc, *others]
        if all(a in by_start for a in group):
            sum_ = hashlib.md5(b"".join(by_start[a].exe.word(x).to_bytes(4, "little") for a in group for x in sorted(by_start[a].addrs))).hexdigest()
            if sum_ != want:
                print(f"runtime/natives.txt: {pc:08X} and the others in its line are not those here (their sum is {sum_})")
            elif kind == "spare":
                SPARE.update(group)
            elif any(a in NATIVES for a in group):
                raise SystemExit(f"runtime/natives.txt: one of those in the line of {pc:08X} has a line of its own")
            elif kind == "doors":
                DOORS.update({a: fn for a in group})
            else:
                DROPPED.update(group)
    for f in good:
        for pc in sorted(f.leaders | f.middles):
            if pc not in NATIVES:
                continue
            seen.add(pc)
            want, fn, link, pc_only, whole = NATIVES[pc][:5]
            if pc == f.start:
                sum_ = hashlib.md5(b"".join(f.exe.word(x).to_bytes(4, "little") for x in native_words(f, NATIVES[pc], by_start, owner_of))).hexdigest()
            else:
                words = range(pc, next(x for x in range(pc, pc + 0x4000, 4) if f.exe.word(x) >> 26 == 0 and f.exe.word(x) & 63 == 8) + 8, 4)
                sum_ = hashlib.md5(b"".join(f.exe.word(x).to_bytes(4, "little") for x in words)).hexdigest()
            if sum_ != want:
                print(f"runtime/natives.txt: {pc:08X} is not that function here (its sum is {sum_})")
            elif NATIVES[pc][6] or NATIVES[pc][7]:
                if pc == f.start:
                    guard = "R64_NO_DRIVE" if NATIVES[pc][6] else "R64_NO_HW"
                    (CD_HOOKS if NATIVES[pc][6] else HW_HOOKS)[pc] = fn
                    ABSENT[pc] = (guard, fn)
                    for a in NATIVES[pc][10]:
                        if a not in by_start:
                            raise SystemExit(f"runtime/natives.txt: {pc:08X} ({fn}) cannot drop {a:08X}: not the start of a function")
                        ABSENT[a] = (guard, None)
            elif NATIVES[pc][8]:
                places = NATIVES[pc][5]
                if pc != f.start or not all(a in owner_of for a in places):
                    raise SystemExit(f"runtime/natives.txt: {pc:08X} ({fn}) is that function, but is not hooked: it must be at the start of a function, and every place after \"parts\" the start of a block")
                IN_PARTS_AT[pc] = (fn, [a for a in places if owner_of[a] is f], pc_only)
                for a in NATIVES[pc][10]:
                    if a not in by_start or a in NATIVES or pc_only:
                        raise SystemExit(f"runtime/natives.txt: {pc:08X} ({fn}) cannot drop {a:08X}: not the start of a function, or one with a line of its own, or ours is not on the N64")
                    DROPPED.add(a)
                for a in places:
                    if owner_of[a] is not f:  # the analysis put it in another function (a case of a jump table): that one asks ours there
                        PART_PLACES[a] = (fn, pc_only)
            else:
                HAND_OK[pc] = (fn, link, pc_only, whole)
                if NATIVES[pc][10]:
                    if pc != f.start or pc_only or any(a not in by_start for a in NATIVES[pc][10]):
                        raise SystemExit(f"runtime/natives.txt: {pc:08X} ({fn}) cannot drop what it says: it must be the start of a function, so must they, and ours has to be on the N64")
                    WAYS_ONLY.update([pc, *NATIVES[pc][10]])
    return seen


def hand_missing(seen, funcs):
    """A line of natives.txt that is the function at its address, by its sum, and which no function of the translation
    holds (it was left to the interpreter) would be dropped without a word: stop. At an address where there is no
    function, or another sum, it is another disc: the lines for those say nothing, as before."""
    by_start = {f.start: f for f in funcs}
    for pc in sorted(set(NATIVES) - seen):
        f = by_start.get(pc)
        if f and not f.ok and f.words_sum() == NATIVES[pc][0]:
            raise SystemExit(f"runtime/natives.txt: {pc:08X} is that function here, but the translation leaves it to the interpreter: not hooked")
PART_PLACES = {}  # place -> (name, PC only): where a call of a "parts" function returns, when that lies in another translated function
DROPPED = set()  # filled in main()
ABSENT = {}  # functions of the libraries that n_cd.c and n_hw.c answer for: address -> (the macro that says the N64 build has no such hardware, ours or None)
WAYS_ONLY = set()  # functions of which the N64 has only the ways in that are ours ("drops" on a line that is not "parts")
IDLE_HEADS = set()  # likewise
CD_HOOKS = {}  # the CD library's calls hooked in this executable: the interpreter takes them too (cd_hook, interp.c)
HW_HOOKS = {}  # the controller library's calls hooked in this executable (hw_hook, interp.c)


def is_scenery(exe, pc):
    """The start of the routine that draws the scenery, by how it sets the 3D coprocessor up."""
    return exe.has(pc + 0xF44) and exe.word(pc) == 0x27BDFFBC and any(all(exe.word(pc + 0x40 + 4 * i) == w for i, w in enumerate(head)) for head in (SCENERY_HEAD, SECOND_SCENERY_HEAD))


OBJECTS = {0: (0x13200075, 0xAC770018, 0x02E0F809, 0xAC68010C),  # the loop
           0x474: (0x00081342, 0x304207F8, 0x0008C140, 0x07010004, 0x00431021, 0x8C590140, 0x04010060),  # corners from one pose
           0xE14: (0x4B400006, 0x8C620120),  # commands: polished
           0xEE8: (0x3C048006,),  # its table's address
           0x1C40: (0x4B400006, 0x8C620120),  # the same, glass
           0x1474: (0x00081342, 0x304207F8, 0x0008C140, 0x07010004, 0x00431021, 0x8C590140, 0x0401008C),  # from two
           0x2F90: (0x03C01021, 0x3C182020, 0x37184088),  # commands: silhouette
           0x3E14: (0x8C7800F4, 0x8C7900F8, 0x00082180),  # two depths
           0x3E30: (0x8C620120, 0x8C7800F0, 0x00021442)}  # normal


def is_objects(exe, pc):
    """The loop that draws an object, with the routines objects.c knows where it expects them."""
    return exe.has(pc + 0x3E40) and all(exe.word(pc + at + 4 * i) == w for at, words in OBJECTS.items() for i, w in enumerate(words))


def is_second_objects(exe, pc):
    """The same loop in the second game, which has one for each way to fetch a corner."""
    return second_loop(exe, pc, (0x13200057, 0x1320FC2B), 0x8E480000)


def is_second_cut(exe, pc):
    """And its loops for objects cut along the water, which keep where each corner is."""
    return second_loop(exe, pc, (0x1320016F, 0x1320FD43), 0xAC790080)


def second_loop(exe, pc, starts, then):
    return (exe.has(pc + 0x40) and exe.word(pc) in starts and exe.word(pc + 8) >> 26 == 3
            and all(exe.word(pc + 0xC + 4 * i) == w for i, w in enumerate((0xAC680120, 0x48990000, 0x48980800, then))))


REFLECTION = {8: (0x02E0F809, 0xAC68010C, 0xAC790070, 0xAC780074, 0x8C780124, 0x0019CC03, 0x0319C823),  # the loop
              -0x2B8C: OBJECTS[0x474], -0x1B8C: OBJECTS[0x1474],  # corners from one pose, from two
              -0xB8C: OBJECTS[0x474][:6], 0x474: OBJECTS[0x1474][:6],  # the same, turned:
              -0x9E0: (0x4A4AE012, 0x48195000, 0x4A4A6012), 0x6D0: (0x4A4AE012, 0x48195000, 0x4A4A6012),
              0xB0: (0x8C780138, 0x48190000), 0x190: (0x37180200,),  # mirrored; the screen's far corner (its top half differs in Europe)
              0x724: (0xAC7F0064, 0x8C7800B8, 0x8C79009C, 0x8C640080, 0x0701000E),  # cut along the water
              0xC34: (0x8F250000, 0x8C820000, 0x3C07FFFF, 0x00A72824, 0x8C670124),  # where an edge crosses it
              0xB94: (0xAC7F005C,), 0xBA0: (0x8C7F005C, 0x240200FF), 0xBB8: (0xAC7F005C,), 0xBC4: (0x93250008, 0x90820008),
              0xD00: (0x8C640128, 0x07200007, 0x8C78012C), 0xD2C: (0x8C640128, 0x07210008, 0x8C79006C),
              0xD40: (0x8C640128, 0x00000000, 0x0324C826, 0x0721FFF5), 0xD5C: (0x8C640128, 0x3C18007F, 0x37187F7F),
              0xE14: OBJECTS[0x3E14], 0xE30: OBJECTS[0x3E30]}


def is_reflection(exe, pc):
    """The loop that draws an object reflected in water, with the routines objects.c knows where it expects them."""
    return exe.has(pc + 0xF00) and exe.has(pc - 0x2B8C) and all(exe.word(pc + at + 4 * i) == w for at, words in REFLECTION.items() for i, w in enumerate(words))


def is_cut(exe, pc):
    """The same loop without the mirrored drawing, 0x2000 bytes before it: objects cut along the water."""
    return (exe.has(pc + 0x2000) and is_reflection(exe, pc + 0x2000)
            and all(exe.word(pc + 8 + 4 * i) == w for i, w in enumerate(REFLECTION[8]))
            and all(exe.word(pc + 0x98 + 4 * i) == w for i, w in enumerate((0x000825C0, 0x10800015, 0x310600FF)))
            and all(exe.word(pc + 0xFC + 4 * i) == w for i, w in enumerate((0x37180200,)))
            and exe.word(pc + 0x16C) >> 26 == 3)  # a call: to the cut along the water


MIRROR = {4: (0xAC770018, 0x02E0F809, 0xAC68010C),  # the loop (without the branch offset to return)
          0x68: (0x8C780138, 0x48190000, 0x48041000, 0x48052000),  # mirrored vertically about P_LEVEL_2
          0xC0: (0x4A280030, 0x000825C0, 0x10800015, 0x310600FF),  # RTPT, texture lookup
          0x134: (0x37180200,),  # the screen's far corner (its top half differs in Europe)
          0x1DC: (0xAC770014, 0x8C6D0078, 0x8C6E0094, 0x8C6F00B0)}  # restore P_OUT and colours between passes


def is_mirror(exe, pc):
    """The third copy of the loop, 0x1000 bytes before the reflection: draws the object mirrored vertically and then as it is."""
    return (exe.has(pc + 0x1000) and is_reflection(exe, pc + 0x1000)
            and exe.word(pc) >> 16 == 0x1320
            and all(exe.word(pc + at + 4 * i) == w for at, words in MIRROR.items() for i, w in enumerate(words)))


def middles(good, owner, kept):
    """Hand-written code jumps into the middle of other functions' blocks. Making a block start
    there would be wrong: time is charged by blocks, and both engines and every recording agree
    on which ones there are. So such a place gets an entry that charges nothing, which is what
    the interpreter does when it is sent there."""
    by_start = {f.start: f for f in good}
    for f in good:
        for pc in f.addrs:
            w = f.exe.word(pc)
            op = w >> 26
            if op in (2, 3):
                t = (pc & 0xF0000000) | ((w & 0x3FFFFFF) << 2)
            elif is_control(w) and op:
                t = pc + 4 + simm(w) * 4
            else:
                continue
            g = by_start.get(owner.get(t))
            if g and t not in g.leaders and t not in g.slots:
                g.middles.add(t)
        # The same for the addresses it keeps in registers and tables (ways_in): without a way in, everything
        # up to the next block start was interpreted, thousands of times a second.
        f.middles.update(a for a in f.own & kept if a not in f.leaders and a not in f.slots)


def ways_in(exe, good):
    """Addresses of block starts that the program keeps somewhere: made by a pair of instructions, or a word of the
    executable. Hand-written code jumps to them through registers."""
    found = set(exe.words)
    for f in good:
        high = {}
        made = {}  # register: a whole address
        for pc in f.addrs:
            w = exe.word(pc)
            op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
            if op == 0x0F:
                high[rt] = (w & 0xFFFF) << 16
            elif rs in high and op in (8, 9, 0x0D):
                made[rt] = high[rs] | (w & 0xFFFF) if op == 0x0D else (high[rs] + simm(w)) & 0xFFFFFFFF
                found.add(made[rt])
            elif op == 0 and w & 63 == 0x21 and (rs in made or rt in made):  # plus an index: a row of jumps there
                at = made[rs if rs in made else rt]
                found.update(range(at, at + 256, 4))
    return found


PARTS = 8  # files the translated functions are spread over: the Makefiles name them recomp_p0.c to recomp_p7.c


HEADER = """/* Generated by tools/recomp.py from the game's executable. Do not edit, do not publish. */
#define TRANSLATED
#include "r64.h"

#define R cpu.r

/* Start of a block. Time is charged here for the whole block, and this is the only place
 * where compiled code can be left for an interrupt or because the host wants control back.
 * The interpreter follows the same rule at the same addresses, so both keep the same time.
 * There is one of these for every five instructions of the game, so each byte counts: all that
 * is kept here is the countdown, and the block's number for the rare times it runs out. */
#define BLOCK(k, n) do { if (__builtin_expect((countdown -= (n)) <= 0, 0)) { pc = k; goto slow; } } while (0)

/* R64_FEW (the N64; make FEW=1 on the PC): most blocks only charge their time, and have no way in from outside
 * (Function.few_checks). The interpreter knows which (RECOMP_QUICK), so both engines still agree. A load in
 * the delay slot of a jump through a register lands at once: nothing the game runs looks at the old value. */
#ifdef R64_FEW
#define QUICK(k, n) ((void)(countdown -= (n)))
#define DOOR(at) 0
#define NO_DOOR(at) if (!(at)) { interp_force = 1; return pc; }
#define LOAD_WAITS(reg, v) R[reg] = (v)
#else
#define QUICK BLOCK
#define DOOR(at) at
#define NO_DOOR(at)
#define LOAD_WAITS load_waits
#endif

/* A function rewritten by hand (runtime/natives.c): 1 = it did the whole job. On the PC through native_call,
 * which counts and, with R64_NATIVE=check, compares; on the N64 ours is called as it is, and one marked
 * "whole" always does the job, so there is nothing to ask. NATIVE_PC: one left out of the N64 build. */
#ifdef R64_SMALL
#define NATIVE(fn, a, link) (native_on && fn())
#define NATIVE_PC(fn, a, link) 0
#define NATIVE_WHOLE(fn, a, link) (fn(), 1)
#define IN_PARTS(fn, original) fn(0)
#else
#define NATIVE(fn, a, link) (native_on && native_call(fn, a, link))
#define NATIVE_PC NATIVE
#define NATIVE_WHOLE NATIVE
#define IN_PARTS(fn, original) original(0)
#endif

/* The distance between two places in a function. */
#ifdef N64
typedef short NEAR_LABEL;
#define DOORS __attribute__((section(".rodata.doors"))) /* or the shortest lists end among the busy small variables */
#else
typedef int NEAR_LABEL;
#define DOORS
#endif

void op_mult(uint32_t s, uint32_t t); /* one copy, like recomp_call below: the compiler keeps it out of line */
static inline void op_multu(uint32_t s, uint32_t t) { uint64_t x = (uint64_t)s * t; cpu.lo = (uint32_t)x; cpu.hi = (uint32_t)(x >> 32); }
static inline void op_div(uint32_t s, uint32_t t)
{
    if (t == 0) { cpu.lo = (int32_t)s < 0 ? 1 : 0xFFFFFFFF; cpu.hi = s; }
    else if (s == 0x80000000 && t == 0xFFFFFFFF) { cpu.lo = s; cpu.hi = 0; }
    else { cpu.lo = (uint32_t)((int32_t)s / (int32_t)t); cpu.hi = (uint32_t)((int32_t)s % (int32_t)t); }
}
static inline void op_divu(uint32_t s, uint32_t t)
{
    if (t == 0) { cpu.lo = 0xFFFFFFFF; cpu.hi = s; }
    else { cpu.lo = s / t; cpu.hi = s % t; }
}
static inline uint32_t op_lwl(uint32_t t, uint32_t ea) { uint32_t sh = (ea & 3) * 8; return (t & (0x00FFFFFFu >> sh)) | (mem_r32(GUEST(ea & ~3u, 0)) << (24 - sh)); }
static inline uint32_t op_lwr(uint32_t t, uint32_t ea) { uint32_t sh = (ea & 3) * 8, m = mem_r32(GUEST(ea & ~3u, 0)); return sh ? (t & (0xFFFFFF00u << (24 - sh))) | (m >> sh) : m; }
static inline void op_swl(uint32_t ea, uint32_t t) { uint32_t sh = (ea & 3) * 8, m = mem_r32(GUEST(ea & ~3u, 0)); mem_w32(GUEST(ea & ~3u, 0), sh == 24 ? t : (m & (0xFFFFFF00u << sh)) | (t >> (24 - sh))); }
static inline void op_swr(uint32_t ea, uint32_t t) { uint32_t sh = (ea & 3) * 8, m = mem_r32(GUEST(ea & ~3u, 0)); mem_w32(GUEST(ea & ~3u, 0), sh ? (m & (0x00FFFFFFu >> (24 - sh))) | (t << sh) : t); }

/* A call through a register: straight into compiled code if there is any at that address.
 * One copy for all the parts (in the file with the tables): n64/code.ld puts it among the small busy functions. */
uint32_t recomp_call(uint32_t t);

/* A jump through a register that is not ra. To a place right after a call it is a return, and the C function
 * that made the call is waiting for it; anywhere else it is a jump, and goes straight on in translated code.
 * (Handed back as a return, it undid every C call under way, and each later return went through interp_run.) */
uint32_t recomp_goto(uint32_t t);
/* The script interpreter by hand leaves for the handler in a3; or, if something it called did not come back, for where that went. */
static inline uint32_t script_goto(void) { uint32_t t = native_next; if (__builtin_expect(!t, 1)) return recomp_goto(R[7]); native_next = 0; return t; }

/* A jump through a register that is not a plain return: the BIOS is entered this way. */
static inline uint32_t recomp_jump(uint32_t t)
{
    return (t == 0xA0 || t == 0xB0 || t == 0xC0) ? bios_call(t) : t;
}
"""


def ways(good, by_start):
    """Where ours can be entered in a build with nothing translated, for write_ways: address -> (kind, name, register it returns
    through). None if some function of this disc is still translated there."""
    places = {}
    for f in good:
        if f.start in DOORS:
            places[f.start] = ("door", DOORS[f.start], 31)
        elif f.start in SCENERY_WHOLE:
            places[f.start] = ("whole", "scenery_or_stop", 31)
        elif f.start in ABSENT and ABSENT[f.start][1]:
            places[f.start] = ("asked", ABSENT[f.start][1], 31)
        elif not (f.start in DROPPED or f.start in WAYS_ONLY or f.start in ABSENT or f.start in IN_PARTS_AT and not IN_PARTS_AT[f.start][2]
                  or f.start in HAND_OK and HAND_OK[f.start][3] and not HAND_OK[f.start][2]):
            return None
    for a, (name, _, _) in IN_PARTS_AT.items():
        for place in [a, *NATIVES[a][5]]:
            if places.setdefault(place, ("parts", name, 31)) != ("parts", name, 31):
                raise SystemExit(f"runtime/natives.txt: two of ours at {place:08X}")
    for a, (name, link, _, whole) in HAND_OK.items():
        if places.setdefault(a, ("whole" if whole else "asked", name, link))[1] != name:
            raise SystemExit(f"runtime/natives.txt: two of ours at {a:08X}")
    left_out = SPARE | {a for s in SPARE & set(IN_PARTS_AT) for a in NATIVES[s][5]}
    return {a: v for a, v in places.items() if a not in left_out}


def main():
    exe = Exe(sys.argv[1])
    owner, starts, stats, code_end, _ = discover(exe)
    by_func = {}
    for a, f in owner.items():
        by_func.setdefault(f, []).append(a)
    funcs = [Function(exe, s, by_func[s], owner, stats["tables"]) for s in starts if s in by_func]
    for f in funcs:  # debugging aid: RECOMP_SKIP=addr,addr leaves those functions to the interpreter
        if f"{f.start:08X}" in os.environ.get("RECOMP_SKIP", "").upper().split(","):
            f.ok = False
        # A word this translator has no C for means the "function" is data that happens to decode.
        # Leave it whole to the interpreter, so that there is one opinion on what such a word does.
        if any("unknown instruction" in plain(exe.word(a), a) for a in f.addrs if not is_control(exe.word(a))):
            f.ok = False
    by_start = {f.start: f for f in funcs}
    while True:  # a borrowed delay slot must itself be in translated code, or time would be counted differently
        bad = [f for f in funcs if f.ok and any(not by_start[o].ok for o in f.foreign)]
        if not bad:
            break
        for f in bad:
            f.ok = False
    good = [f for f in funcs if f.ok]
    compiled = {a: f.start for f in good for a in f.leaders}
    kept = ways_in(exe, good)
    middles(good, owner, kept)
    entries = {**compiled, **{a: f.start for f in good for a in f.middles}}

    # The functions go into PARTS files of about the same size, compiled at the same time (one file took
    # 36 s for the N64); the tables stay in the named one. Each part keeps its functions in their order.
    decls = [f"uint32_t f_{f.start:08X}(uint32_t pc);" for f in good]
    bodies = []
    IDLE_HEADS.update(idle_heads(exe, compiled))
    hand_missing(hand_ok(good), funcs)
    for f in good:  # the functions that whole natives make unreachable
        if f.start in HAND_OK and HAND_OK[f.start][3]:
            DROPPED.update(NATIVES[f.start][5])
    hand_decls = [f"int {n}(void);" for n in sorted({v[0] for v in HAND_OK.values()})] + [f"uint32_t {n}(uint32_t pc);" for n, _, _ in IN_PARTS_AT.values()]
    if DOORS:
        hand_decls += [f"uint32_t {n}(uint32_t at);" for n in sorted(set(DOORS.values()))] + ["uint32_t door_opened(uint32_t pc, uint32_t at);"]
    reached = set()  # places inside a function that others jump to
    for f in good:
        f.reached = reached
        f.emit([], entries)
    for f in good:
        f.wanted = (kept | reached) & f.leaders
        f.few_checks()
    for f in good:
        body = []
        f.emit(body, entries)
        bodies.append("\n".join(body))
    total, done, parts = sum(map(len, bodies)), 0, [[] for _ in range(PARTS)]
    for b in bodies:
        parts[min(PARTS - 1, done * PARTS // total)].append(b)
        done += len(b)
    stem = sys.argv[2][:-2] if sys.argv[2].endswith(".c") else sys.argv[2]
    for i, part in enumerate(parts):
        with open(f"{stem}_p{i}.c", "w", newline="\n") as f:
            f.write("\n".join([HEADER] + decls + hand_decls + [""] + part) + "\n")
    out = [HEADER] + decls + ["", "void op_mult(uint32_t s, uint32_t t) { int64_t x = (int64_t)(int32_t)s * (int32_t)t; cpu.lo = (uint32_t)x; cpu.hi = (uint32_t)(x >> 32); }",
                               "uint32_t recomp_call(uint32_t t)", "{",
                               "    unsigned code = recomp_code(t);", "    return code && code != 255 ? recomp_run(t) : level_call(t);", "}",
                               "uint32_t recomp_goto(uint32_t t)", "{",
                               "    unsigned code = recomp_code(t);",
                               "    return code && code != 255 && !(recomp_index[(t - recomp_base) >> 2] & RECOMP_RETURN) ? recomp_run(t) : recomp_jump(t);", "}", ""]

    if DOORS:
        out += hand_decls[-2:]
        out.append(f"""#ifdef R64_SMALL
uint32_t door_opened(uint32_t pc, uint32_t at) /* every door to the kernel, on the N64: its three instructions charged as any block, then ours */
{{
    if (pc <= 1) {{ if ((countdown -= 3) <= 0 && block_slow(at)) return interp_leave; }}
    else if (pc != at) {{ interp_force = 1; return pc; }}
    else if (block_enter(pc)) return interp_leave;
    return {next(iter(DOORS.values()))}(at);
}}
#endif""")

    # The map: one byte per instruction of the image. 0 = not compiled (the interpreter runs it
    # and charges time per instruction), 255 = inside a compiled block, otherwise the length of
    # the block that starts here (or MIDDLE: 255 too, but with a way in).
    words = (code_end - exe.base) // 4
    codes, index = [0] * words, [0] * words
    returns = {pc + 8 for f in good for pc in f.addrs if exe.word(pc) >> 26 == 3 or exe.word(pc) & 0xFC00003F == 9}
    for n, f in enumerate(good):
        for a in f.addrs:
            codes[(a - exe.base) // 4] = 255
        for a in f.leaders:
            codes[(a - exe.base) // 4] = f.block_length(a)
            index[(a - exe.base) // 4] = n | (0x8000 if a == f.start else 0) | (0x4000 if a in f.quick else 0) | (0x2000 if a in returns else 0)
        for a in f.middles:
            codes[(a - exe.base) // 4] = MIDDLE
            index[(a - exe.base) // 4] = n
    assert all(0 < codes[(a - exe.base) // 4] < MIDDLE for a in compiled)
    out.append(f"const uint32_t recomp_base = 0x{exe.base:08X}u, recomp_words = {words};")
    out.append(f"const uint32_t recomp_sum = 0x{sum(exe.words) & 0xFFFFFFFF:08X}u; /* of the executable this was made from */")
    out.append("const uint8_t recomp_map[] = {" + ",".join(map(str, codes)) + "};")
    out.append("const uint16_t recomp_index[] = {" + ",".join(map(str, index)) + "};")
    out.append("const RecompFn recomp_fns[] = {" + ",".join(f"f_{f.start:08X}" for f in good) + "};")
    out.append("int cd_hook(uint32_t pc) { switch (pc) {" + "".join(f" case 0x{a:08X}u: {{ int {n}(void); return {n}(); }}" for a, n in sorted(CD_HOOKS.items())) + " default: return 0; } }")
    out.append("int hw_hook(uint32_t pc) { switch (pc) {" + "".join(f" case 0x{a:08X}u: {{ int {n}(void); return {n}(); }}" for a, n in sorted(HW_HOOKS.items())) + " default: return 0; } }")
    with open(sys.argv[2], "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    places = ways(good, by_start)
    if places:
        write_ways(stem, (exe.base, words), sum(exe.words) & 0xFFFFFFFF, {f.start for f in good}, places, SPARE,
                   [("cd_hook", CD_HOOKS), ("hw_hook", HW_HOOKS)], returns, lambda a: codes[(a - exe.base) // 4])
    n_instr = sum(len(f.addrs) for f in good)
    print(f"{len(good)} of {len(funcs)} functions translated: {n_instr} instructions in {len(compiled)} blocks ({sum(len(f.quick) for f in good)} quick, {sum(len(f.closed) for f in good)} closed), {len(entries) - len(compiled)} entries inside blocks")
    left = [f for f in funcs if not f.ok]
    print(f"left to the interpreter: {sum(len(f.addrs) for f in left)} instructions in {len(left)} functions, the largest at "
          + ", ".join(f"{f.start:08X} ({len(f.addrs)})" for f in sorted(left, key=lambda f: -len(f.addrs))[:5]))


if __name__ == "__main__":
    main()
