# 1. The disc

Before any code can be recompiled we need to know what is on the disc and how big it is. This chapter explains how a PSX disc image is laid out, how the tools in `tools/` read it, and what they measured.

## A raw disc image

A `.bin` file is a copy of the disc sector by sector. Every sector is **2352 bytes**, and only part of it is data:

| Bytes | Content |
|---|---|
| 0–11 | Sync pattern (`00 FF FF FF FF FF FF FF FF FF FF 00`) |
| 12–15 | Header: minute, second, frame (in BCD: binary-coded decimal, one digit per four bits) and the mode |
| 16–23 | Subheader, twice (file, channel, submode, coding) |
| 24–2071 | **2048 bytes of user data** (Mode 2 Form 1) |
| 2072–2351 | Error detection and correction |

PSX discs use *Mode 2*. Most sectors are *Form 1*, as in the table. Streamed audio and video use *Form 2*, which trades the error correction for 2324 bytes of data; bit 5 of the submode byte tells the two apart.

Sector numbers on the disc start two seconds in: sector 0 of the file is at 00:02:00. A disc address is converted with `(minute × 60 + second) × 75 + frame − 150`.

The `.cue` file next to the `.bin` only says "one track, Mode 2, 2352 bytes per sector".

### `.ecm` files

Some images come as `.bin.ecm`. ECM removes the sync, header and error-correction bytes, because they can be computed from the data, and stores the rest. `tools/unecm.py` puts the layout back, recomputes the error-detection and error-correction bytes, and checks the result against the checksum stored at the end of the file, rebuilding the `.bin` bit for bit.

## The file system

On top of the sectors sits a plain ISO 9660 file system:

- Sector 16 holds the *primary volume descriptor*. It starts with `01 "CD001"` and, at offset 156, contains the directory record of the root directory.
- A directory is a list of records. Each record has the first sector and the size of a file or subdirectory, a flags byte (bit 1 = directory) and a name such as `SYSTEM.CNF;1`.
- Records never cross a sector boundary; a zero length byte means "skip to the next sector".

`tools/isols.py` walks this tree, prints every file with its first sector and size, and can extract the Form 1 files.

## What is on this disc

| Item | USA | Europe |
|---|---|---|
| Executable | 334 KB | 334 KB |
| Level files (`.NSF`) | 42, 149.6 MB | 46, 201.7 MB |
| Level indexes (`.NSD`) | one small file per level | same |
| A memory card module (`.BIN`) | 14 KB | 14 KB |
| Demo of another game | 55 MB | 55 MB |
| Padding file | 42 MB | 42 MB |

`SYSTEM.CNF` is a small text file that tells the console which executable to boot.

So the game itself is about **150 MB** on the USA disc. The demo and the padding file are not part of it.

## Inside the level files

A level file is a sequence of **64 KB pages**. Every page starts with the magic number `0x1234` and a type:

| Type | Content | USA, all pages | USA, unique pages |
|---|---|---|---|
| 0 | Normal: a container of *entries* | 99.1 MB | 98.1 MB |
| 1 | Texture | 21.9 MB | 8.0 MB |
| 3 | Sound | 9.6 MB | 9.5 MB |
| 4 | Wave bank | 10.2 MB | 9.7 MB |
| 5 | Speech | 8.7 MB | 8.7 MB |

`tools/nsfstat.py` produces this table. "Unique" counts identical pages once: many texture pages are repeated from level to level.

A normal page holds a small table of offsets followed by entries. An entry has its own magic number (`0x0100FFFF`), an identifier, a type and a list of items. `tools/entrystat.py` adds up the entries by type (counting repeated ones once): zones, sort lists, scenery, animations, models, object code and so on. Together they are only **68 MB**, a lot less than the 98 MB of pages that hold them, because pages are padded to 64 KB.

Two findings matter for the rest of the project:

1. **The cartridge budget.** A N64 cartridge of the largest size actually released holds 64 MB. The page-level figure with general compression (zlib) is 79 MB, too much. Repacking at entry level (68 MB before compression) plus textures and audio fits ([chapter 8](08-fitting-the-cartridge.md)).
2. **Code lives in the levels too.** 54 of the 118 object-code entries contain what looks like native machine code, not only the game's own scripting bytecode. A recompiler that only looks at the executable would miss it.

The European disc is larger almost only because of speech: 40.9 MB against 8.7 MB, for five languages.

## Try it

```sh
python -I tools/isols.py "<image>.bin" extracted/usa
python -I tools/nsfstat.py extracted/usa
python -I tools/entrystat.py extracted/usa
```
