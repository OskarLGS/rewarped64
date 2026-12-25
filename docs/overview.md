# Overview

This page shows the whole project in two diagrams: how your disc image becomes a PC program or an N64 ROM, and which part of the N64 does each job while the game runs.

For short definitions of terms, see the [glossary](glossary.md). For step-by-step commands, see the [guide](guide.md).

## From disc to PC or N64

Nothing from the game is stored in this repository. Everything inside the "Generated locally" group is created on your own machine from your own copy of the disc and ignored by git.

```mermaid
flowchart LR
    Disc["Your PSX disc image (.bin or .bin.ecm)"] --> Unecm["tools/unecm.py (only if .ecm)"]
    Unecm --> Raw["Raw .bin image (2,352 B/sector)"]
    Disc --> Raw

    Raw --> Isols["tools/isols.py (ISO 9660)"]
    Raw --> Pack["tools/pack.py (each entry once, compressed)"]

    subgraph Local["Generated locally (never committed)"]
        Exe["PS-X EXE + level files (.NSF/.NSD)"]
        RecompC["recomp.c and recomp_levels.c (translated C)"]
        Packed["disc.pack / quick.pack"]
    end

    Isols --> Exe
    Pack --> Packed

    Exe --> Analyze["tools/analyze.py (find functions)"]
    Analyze --> Recomp["tools/recomp.py and recomp_levels.py"]
    Recomp --> RecompC

    RecompC --> PC["PC build (Makefile + runtime/ + SDL2)"]
    Raw --> PC
    Packed --> PC

    RecompC --> N64["N64 ROM .z64 (n64/Makefile + libdragon)"]
    Packed --> N64
    Exe --> N64
```

On the PC, the same runtime builds two programs: `rewarped` (interactive window with SDL2 video, audio and gamepad) and `trace` (headless verification and benchmarking against the reference interpreter). On the N64, `n64/Makefile` puts in the ROM the executable's data, the packed disc and, for the USA disc, the code of the level files in a file of its own (`levels.bin`), from which each piece is brought to memory when it runs. None of the USA disc's code there is the translated one any more: functions rewritten by hand (`runtime/n_*.c`, `runtime/l_*.c`, [chapter 11](11-rewriting-by-hand.md)) have taken its place, and the translator writes only the table that finds them. The other discs still carry translated code, and have most level-file code run by the interpreter.

## Inside the N64

The N64 splits the work between its main CPU, its two graphics/media coprocessors (RSP and RDP) and the cartridge.

```mermaid
flowchart TD
    subgraph Cart["Cartridge (64 MB max)"]
        ROM["ROM: code + DFS (game.exe, disc.bin = the pack, levels.bin, logo.bin)"]
        SRAM["128 KB SRAM (sram1m = PSX memory card)"]
    end

    subgraph CPU["Main CPU (VR4300, 8 MB with Expansion Pak)"]
        Game["Game code: by hand (other discs: the rest translated C, interpreter as fallback)"]
        Runtime["Shared runtime (BIOS, disc and pad libraries by hand, SPU state, scenery and objects)"]
        TLB["TLB fast path (n64/guest.c)"]
        Draw["n64/draw.c (tile cache + command lists)"]
    end

    subgraph RSP["RSP (vector coprocessor via rspq)"]
        Scene["rsp_scene.S (scenery geometry and ordering)"]
        Obj["rsp_object.S (object poses, culling and chains)"]
        Surface["rsp_land.S, rsp_sea.S (the land flown over and the sea)"]
        Sound["rsp_sound.S (unpacking recordings, mixing voices)"]
        Tri["rdpq triangle setup"]
    end

    subgraph RDP["RDP (graphics hardware)"]
        Raster["Rasteriser, texture cache (4 KB TMEM) and blender"]
    end

    Out["TV (512x240) + Audio (22,050 Hz)"]
    Pad["Controller + Rumble Pak"]

    ROM -->|"PI DMA: unpack pages on demand"| Runtime
    SRAM <-->|"PI DMA: sector reads/writes"| Runtime
    Pad <-->|"Stick, buttons, rumble"| CPU
    Game <--> TLB
    Game --> Runtime
    Runtime --> Draw
    Draw -->|"rspq command queue"| Scene
    Draw -->|"rspq command queue"| Obj
    Runtime -->|"Voice stretch lists"| Sound
    Obj -->|"Ready triangles by depth"| Scene
    Scene --> Tri
    Tri --> Raster
    Raster --> Out
    Sound -->|"Mixed PCM samples"| Out
```

## Where to read next

- **Want to follow the story in order?** Start at [1. The disc](01-the-disc.md) and continue to the last, [14. In four megabytes?](14-in-four-megabytes.md). [10. Two consoles](10-two-consoles.md) also works by itself as a summary of how it stood on 20-12-2026, and [11. Rewriting by hand](11-rewriting-by-hand.md) is where most of the work is now.
- **Want to know what is shared across platforms?** Read [7. A map for porting](07-porting-map.md).
- **Want to know what is left to do?** Read the [roadmap](roadmap.md) and [decisions](decisions.md).
