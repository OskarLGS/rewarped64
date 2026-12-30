"""Who does what: one second of the console's time by task, and what the second processor did meanwhile (docs/06, "How busy each
processor is").

    python -I tools/cachetrace/tasks.py <report of cachetrace> <symbols> <map> <folder of the ROM's objects> [functions to name]

<symbols>: mips64-elf-nm -n of the ROM's ELF; <map>: the linker's. TASKS=1 sh tools/bench.sh <moment> does it all. Milliseconds. Each
function goes to the task of its file, or to the one its name says; `of which` names the dearest. `code` and `data` are the waits for
each cache (data: written back too); `beside` is how long the RSP was working while the CPU was at that task.
"""
import bisect
import collections
import os
import re
import struct
import sys

# The first line that fits says the task: a pattern for the function, one for its file.
TASKS = [
    ("waiting for the screen", r"display_try_get|display_get|draw_wait|rspq_flush.*|flush_internal|get_ticks.*|idle|hw_idle", r""),
    ("the picture's sum (recordings only)", r"run_all", r""),  # to compare builds, two a second; and the main loop
    ("waiting for the sound's output", r"sound_wait|feed|audio_callback|audio_write_begin|enable_interrupts|disable_interrupts", r""),  # what is over of a frame is spent there, asking (the last two, by hundreds of thousands): some 15 of them are work
    ("waiting for room in the RSP's queue", r"rspq_next_buffer|__rsp_check_assert|rspq_wait|rspq_syncpoint.*", r""),
    ("choosing scenery", r"gte_sides", r""),
    ("texture conversion", r"convert.*|tile_for|make_tile|light_of|paint|pixel|palette.*|WHITER|next_free|draw_prepare|place|forget.*|draw_written|tex_.*|gpu_part.*|solid.*|data_of", r"draw\.o|gpu_cart"),
    ("cartridge: files and unpacking", r"", r"pack\.o|gpu_cart|dfs|dragonfs|asset|levels\.o|rt_cd|n_cd|n_page|n_open_page|n_find_entry|aplib|lzh|shrinkler|dma\.o|n_disc"),
    ("sound: lists for the RSP", r"", r"rt_spu|sound\.o|audio|libsamplerate"),
    ("sound: the game's music and voices", r"", r"n_music|n_sound|n_spu|n_voice"),
    ("choosing scenery", r"", r"world\.o"),
    ("land and sea", r"", r"n_surface|n_land|n_floats"),
    ("choosing objects", r"", r"objects\.o|n_draw_list|n_queue_for|n_pose|n_scale_to|n_turn_matrix|n_matrix|n_multiply|n_object_frame|n_animation|n_sprite|n_picture_matrix|n_sine|n_view_setup|n_screen_turned"),
    ("choosing objects", r"scene_make|scene_still|draw_scenes|scene_.*|object_.*|native_.*", r"draw\.o"),
    ("triangles by the CPU", r"", r"gte\.o|n_draw_stars|n_draw_streaks|n_emit|n_primitive|n_gte|n_first"),
    ("commands for the RDP", r"", r"draw\.o|gpu\.o|rspq|rdpq|n_graphics|n_gpu|n_screen_comm|n_text|surface"),
    ("collisions and movement", r"", r"n_(movement|plan|walls|floor|collision|objects_meet|object_floor|solid|quad|touch|point_sweep|object_box|box_and|squares|object_sweep|in_reach|more_dist|distance|piece_top|tree)"),
    ("camera", r"", r"n_camera"),
    ("objects' scripts", r"", r"n_script|n_read_prop|n_property|n_object|n_wake|n_push|n_random|n_vector|n_small|n_node|n_piece|n_follow|n_angle|n_type|n_quad"),
    ("objects' code from the level's file", r"__text_end|l_.*", r""),
    ("the rest of the game", r"", r"rt_n_"),
    ("standing in for the PSX", r"", r"interp|hw\.o|bios|natives|recomp|guest|mem\.o|pad|cardfs|snapshot"),
    ("the SDK: interrupts, caches, controller", r"", r""),
]


def fnv(b):
    s = 2166136261
    for w in struct.unpack(f">{len(b) // 4}I", b):
        s = (s ^ w) * 16777619 & 0xFFFFFFFF
    return s


def sections(path):
    """An ELF's symbols and the bytes of .text, without tools."""
    with open(path, "rb") as f:
        b = f.read()
    off, = struct.unpack(">I", b[32:36])
    size, n, names = struct.unpack(">3H", b[46:52])
    heads = [struct.unpack(">10I", b[off + i * size:off + i * size + 40]) for i in range(n)]
    text = lambda at: b[at:b.index(b"\0", at)].decode()  # noqa: E731
    out, code = [], b""
    for h in heads:
        if text(heads[names][4] + h[0]) == ".text":
            code = b[h[4]:h[4] + h[5]]
        if h[1] == 2:
            for at in range(h[4], h[4] + h[5], 16):
                name, value, _, info, _, _ = struct.unpack(">IIIBBH", b[at:at + 16])
                if value >> 12 == 0xA4001 and info & 15 != 3:
                    out.append((value & 0xFFF, text(heads[h[6]][4] + name)))
    return sorted(out), code


def main():
    report, syms, mapped, folder = sys.argv[1:5]
    named = int(sys.argv[5]) if len(sys.argv) > 5 else 6
    with open(syms) as f:
        code = sorted((int(p[0][-8:], 16) & 0x7FFFFF, p[2]) for p in map(str.split, f) if len(p) == 3 and p[1] in "tT" and p[2] != "guest_code")
    with open(mapped, encoding="utf-8") as f:
        text = f.read()
    files = sorted((int(m[1], 16) & 0x7FFFFF, m[2]) for m in re.finditer(r"^ \.text\S*\s+0x([0-9a-f]{8})\s+0x[1-9a-f][0-9a-f]* (\S.*)$", text, re.M))
    starts, places = [a for a, _ in code], [a for a, _ in files]

    def task(at):
        name = code[bisect.bisect_right(starts, at) - 1][1]
        file = files[bisect.bisect_right(places, at) - 1][1] if at < code[-1][0] else ""
        name = re.sub(r"\.(isra|part|constprop|cold).*", "", name)
        return name, next(t for t, a, b in TASKS if re.fullmatch(a or ".*", name) and re.search(b, file))

    sums, funcs = collections.defaultdict(lambda: [0.0] * 5), collections.defaultdict(collections.Counter)
    known, rsp = {}, collections.defaultdict(collections.Counter)
    with open(report) as f:
        for p in map(str.split, f):
            if p[0] == "D":
                continue
            if p[0] == "R":
                rsp[int(p[1], 16)][int(p[2], 16)] += int(p[3]) / 187500
                continue
            at = int(p[1] if p[0] == "B" else p[0], 16)
            if at not in known:
                known[at] = task(at)
            name, t = known[at]
            if p[0] == "B":
                sums[t][4] += int(p[2]) / 187500
                continue
            ran, cycles, lines, brought, back = map(int, p[1:6])
            for k, v in enumerate((cycles, ran, 48 * lines, 40 * (brought + back))):
                sums[t][k] += v / 93750
            funcs[t][name] += cycles / 93750
    print(f"{'CPU, ms':42}  total running   code   data beside  of which")
    for t, r in sorted(sums.items(), key=lambda x: -x[1][0]) + [("everything", [sum(r[k] for r in sums.values()) for k in range(5)])]:
        print(f"{t:42}" + "".join(f"{v:7.0f}" for v in r) + "  " + ", ".join(f"{n} {v:.0f}" for n, v in funcs[t].most_common(named) if v >= 1))
    programs = {}
    for e in sorted(os.listdir(folder)):
        if e.startswith("rsp_") and e.endswith(".elf"):
            symbols, c = sections(os.path.join(folder, e))
            programs[fnv(c[0x288:0x788])] = e[4:-4], symbols
    print("RSP, ms")
    queue = next(iter(programs.values()))[1]
    core, by = collections.Counter(), []
    for s, places_ in rsp.items():
        name, symbols = programs.get(s, ("the SDK's own", [x for x in queue if x[0] < 0x288] + [(0x288, "everything")]))
        at, per = [a for a, _ in symbols], collections.Counter()
        for pc, v in places_.items():
            per[symbols[bisect.bisect_right(at, pc) - 1][1]] += v
        by.append((sum(per.values()), name, per))
    for total, name, per in sorted(by, reverse=True, key=lambda x: x[0]):
        print(f"{name:16}{total:7.1f}  " + ", ".join(f"{n} {v:.1f}" for n, v in per.most_common(named + 4) if v >= 0.5))
    print(f"{'everything':16}{sum(b[0] for b in by):7.1f}")


main()
