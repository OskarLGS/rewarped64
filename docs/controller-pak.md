# Saving on a Controller Pak (design)

**Put off** (the author, 22-12-2026): the first version shows the player the original game one to one, and this needs menus of our own. The questions at the end stay open until then; nothing here is to be built before.

The N64 build already saves games in the cartridge's 128 KB SRAM (`sram1m`), which holds one full PSX memory card of 15 blocks ([chapter 6](06-n64-first-steps.md), "Saving"). This page designs **optional extra storage on a Controller Pak** (roadmap phase 2, item 6), so a player can keep more saved games than one card holds, move saves between consoles or flashcarts, or carry backups.

Nothing here is wired into the game yet. A standalone test ROM without the game (`n64/test_cpak.c`) exists to verify Controller Pak access in an emulator and on real hardware before any game integration begins.

## Constraints and hardware facts

| Fact | Value |
|---|---|
| Controller Pak capacity | 32 KB (128 sectors of 256 bytes, `MEMPAK_BLOCK_SIZE`) |
| System area (sectors 0–4) | 5 sectors (header, two TOC copies, 16-entry note directory) |
| Usable data space (sectors 5–127) | **123 pages** = 31,488 bytes |
| Maximum notes per Pak | **16** (32-byte entries spanning sectors 3 and 4) |
| One PSX memory card block | **8,192 bytes** = **32 pages** exactly (`32 × 256`) |
| One PSX directory entry (`runtime/cardfs.c`) | 128 bytes (state, size, chain link, 20-byte filename, XOR byte) |
| Slot sharing | Shares the controller's rear slot with the Rumble Pak: one or the other |

With 123 data pages and 32 pages per uncompressed PSX block, **three saved games fit on one Controller Pak** (`3 × 32 = 96` pages, or `3 × 33 = 99` pages with a 1-page header each). The remaining **24 pages** (6,144 bytes) stay free for other N64 games; they are not enough for a fourth raw 8 KB save.

## What libdragon actually does

The design below accounts for several details found directly in libdragon's source (`src/joybus/mempak.c`, `src/joybus/joypad.c`, `src/joybus/joypad_accessory.c` and `src/joybus/joybus_accessory.c`):

1. **`vendor` and `game_id` are overwritten.** `write_mempak_entry_data()` ignores whatever the caller puts in `entry->vendor` and `entry->game_id`, replacing them with `0` and `0x4535`. Notes written through the high-level API cannot be identified by those fields alone; they must be recognised by their name prefix and a header inside page 0 of the note's data.
2. **Restricted note names.** Only uppercase `A–Z`, digits `0–9`, space, and `!"#\`*+,-./:=?@` are stored. Lowercase letters and underscores (`_`) are silently turned into spaces (`0x0F`). A note name has up to 16 characters plus a dot and a 1-character extension (`entry_structure_t.name[19]`).
3. **Errors are collapsed and not retried.** `read_mempak_sector()` and `write_mempak_sector()` return `-2` for *both* "Pak removed" (`JOYBUS_ACCESSORY_IO_STATUS_NO_PAK`) and "bad checksum" (`JOYBUS_ACCESSORY_IO_STATUS_BAD_CRC`), and perform no retries. The lower-level `joybus_accessory_read()` and `joybus_accessory_write()` return distinct status codes, allowing retries on transient CRC errors and clear messages when a Pak is pulled out.
4. **Write ordering leaves room for orphan pages.** `write_mempak_entry_data()` writes data pages *before* checking whether a directory slot (0–15) is free, and updates both TOC sectors (sectors 1 and 2) *before* writing the 32-byte directory entry (sectors 3 and 4). Similarly, `delete_mempak_entry()` clears the directory entry *before* freeing the chain in both TOCs. Pulling the Pak out in that window does not corrupt existing notes, but leaves allocated pages that belong to no note.
5. **Weak TOC checksum.** Each TOC copy is checked with a single 8-bit sum modulo 256 over odd bytes 5–127. A corrupted sector has a 1-in-256 chance of passing by luck, so our own save data needs a stronger checksum (CRC-32).
6. **Automatic hot-swap detection.** When `joypad_init()` is active, background VI polling watches the controller's accessory-status bit. When the player swaps accessories, libdragon clears rumble, sets the type to `JOYPAD_ACCESSORY_TYPE_UNKNOWN`, and runs `joypad_accessory_detect_async()`, which backs up and restores the Controller Pak's label area while probing.

## Proposed format on the Controller Pak

### One note per saved game

Each single-block PSX save is stored as **its own Controller Pak note** of **33 pages (8,448 bytes)**:

| Page(s) | Size | Contents |
|---|---|---|
| Page 0 | 256 bytes | Rewarped 64 save header (below) |
| Pages 1–32 | 8,192 bytes | Exact copy of the PSX memory card block (64 sectors of 128 bytes, original little-endian byte order) |

Keeping one note per save instead of packing three saves into one large note means:

- A player can mix Rewarped 64 saves with other N64 games' notes on the same Pak.
- Deleting or moving one save does not require rewriting the others.
- Standard N64 Controller Pak managers can see and delete individual saves.

A multi-block PSX save of *k* blocks (if the game ever creates one) takes `1 + 32 × k` pages. Up to 3 PSX blocks fit on one 32 KB Pak.

### Page 0 header (256 bytes)

All multi-byte integers are stored **little-endian** (matching the PSX card payload and `runtime/snapshot.c`):

| Offset | Size | Field |
|---|---|---|
| `0x00` | 8 | Magic: `"R64SAVE\0"` |
| `0x08` | 2 | Format version (`1`) |
| `0x0A` | 2 | Number of PSX 8 KB blocks in this note (`1` for a normal save) |
| `0x0C` | 4 | Flags (reserved, `0`) |
| `0x10` | 12 | Source disc product code, null-padded (e.g., `"SCUS-94244"`) |
| `0x1C` | 4 | CRC-32 of the 8 KB payload (pages 1–32) |
| `0x20` | 128 | Exact 128-byte PSX directory entry from block 0 of the card (`runtime/cardfs.c`: state `0x51`, size LE32 at `+0x04`, next block `0xFFFF` at `+0x08`, full 20-byte filename at `+0x0A`, XOR checksum at `+0x7F`) |
| `0xA0` | 92 | Reserved (`0`) |
| `0xFC` | 4 | CRC-32 of bytes `0x00`–`0xFB` |

Keeping the original 128-byte PSX directory entry inside page 0 preserves the exact 20-byte PSX filename (which may use characters the N64 note directory forbids) and lets a save round-trip between cartridge SRAM and a Controller Pak without losing a byte.

### Directory entry fields

- **Name:** `R64-USA-01.S` (pattern `R64-<REG>-<NN>.S`, where `<REG>` is `USA`, `EUR`, or `JPN`, and `<NN>` is `01`–`99` for the first unused slot number). Every character is in the Controller Pak's legal set.
- **Region byte:** match the disc (`0x45` `'E'` for USA, `0x50` `'P'` for Europe, `0x4A` `'J'` for Japan; all accepted by libdragon's `__validate_region()`).
- **Vendor / game ID:** default to libdragon's `0` / `0x4535` in v1 (see open question 5). Rewarped 64 identifies its notes by checking the `"R64SAVE\0"` magic and header CRC-32 inside page 0 — never by name alone.

## Connecting it to the game

There are two ways to expose Controller Pak saves to the game and the player:

- **Option A — PSX memory card slot 2 (`bu10:`).** Today `runtime/bios.c` reports "nobody answers" for slot 2 (`a0 >= 0x10`) and `runtime/cardfs.c` accepts only `bu00:`. Mapping slot 2 onto the Controller Pak (with a small in-RAM cache of the note directory invalidated on hot-swap) would require no UI of our own *if* the game's original save screen supports slot 2. That has not been checked against the disc yet, and the player would still need the Controller Pak plugged in (giving up the Rumble Pak) during the save screen.
- **Option B — Copy/move manager inside the pause/settings overlay (phase 2, step 9).** Cartridge SRAM (`sram1m`, 15 saves) stays as PSX slot 1 (`bu00:`) at all times. When the player opens our overlay (e.g. `L+R+Start`), a *Saves* screen lists the 15 blocks on cartridge SRAM alongside the notes on the Controller Pak and lets the player copy, overwrite, or delete saves between them.

**Recommended:** Option B first. It works regardless of whether the original game supports slot 2, lets the player keep the **Rumble Pak** plugged in during normal play (swapping in the Controller Pak only while paused in the overlay), and makes error handling completely clear. Option A can be layered on top later if desired.

## What the player sees

- **Start-up splash (`n64/splash.c`):** unchanged. It already detects and prints `Controller: Controller Pak`, `Controller: Rumble Pak`, or `Controller: nothing plugged in`.
- **Normal play:** zero Controller Pak access and zero slowdown. No background writes happen outside the save manager.
- **Save manager overlay:**
  - **Accessory status line:** `Controller Pak`, `Rumble Pak`, `No accessory`, `Detecting...`, or `Unsupported accessory`.
  - **Capacity line:** e.g. `66 / 123 pages free (room for 2 saves)`, plus a count of notes belonging to other N64 games (those notes are shown as read-only and never touched or deleted without explicit confirmation).
  - **Two-column list:** Cartridge SRAM (15 blocks, showing the PSX save name) and Controller Pak (up to 3 Rewarped 64 saves, showing the embedded PSX name and disc code).
  - **Actions:** Copy SRAM → Pak, Copy Pak → SRAM (confirm before overwriting), Delete from Pak (confirm), and Format Pak (only when unformatted or damaged, double confirm warning that *all* games' saves on that Pak will be erased).
  - **During a transfer:** pause the game loop and silence/hold audio briefly while the ~8.5 KB Joybus transfer runs, showing a short `Saving...` / `Loading...` line and warning not to pull the Pak out.

## Failure modes and safe handling

### Swapping Rumble Pak ↔ Controller Pak while running

- Check `joypad_get_accessory_type(JOYPAD_PORT_1)` before every operation.
- On leaving `JOYPAD_ACCESSORY_TYPE_RUMBLE_PAK`, immediately disable rumble (`joypad_set_rumble_active(port, false)` is also done by libdragon).
- On any transition away from `JOYPAD_ACCESSORY_TYPE_CONTROLLER_PAK` (including `UNKNOWN`), invalidate any cached TOC/directory data and stop issuing Pak reads or writes.
- Wait until detection settles (`type != UNKNOWN`) before enabling actions in the overlay.

### Pulled out halfway through a read

- Use `joybus_accessory_read()` directly so `NO_PAK` is distinguished from `BAD_CRC` (retry up to 3 times on `BAD_CRC`).
- Abort immediately on `NO_PAK`. The cartridge SRAM card is **never** modified until all 33 pages are read and both the header and payload CRC-32 match.
- Show: `"Controller Pak removed — nothing was loaded."`

### Pulled out halfway through a write

- Check that there is a **free directory slot (0–15)** *before* writing any data pages (avoiding libdragon's ordering quirk).
- Check free space first:
  - **Adding a new save (or replacing with >= 33 free pages):** write all 33 data pages first, read back page 0–32 to verify CRC-32, then write the backup TOC, primary TOC, and finally the 32-byte directory entry. If the Pak is pulled out at any earlier step, existing saves remain untouched. At worst, orphan pages are left allocated in the TOC.
  - **Replacing an existing save when the Pak already holds 3 saves:** `123 - 99 = 24` free pages remain, which is less than 33, so a temporary copy cannot fit alongside the old note. Warn the player clearly before deleting the old note and writing the new one. Even if the Pak is pulled out halfway, the original save in **cartridge SRAM** is still intact.
- Never delete the source save on cartridge SRAM automatically; the operation is always a copy.

### Full Pak or full directory

- Fewer than 33 free pages: `"Not enough space (need 33 pages, N free)."` Never delete another game's notes automatically.
- All 16 directory slots occupied (even if >= 33 pages are free): `"Directory full (16 / 16 notes)."`

### Unformatted or damaged Pak

- **Unformatted (`validate_mempak() == -3`):** never auto-format. Offer `"Format Controller Pak? This erases ALL data on it."` with default **Cancel**.
- **Primary TOC corrupt, backup TOC valid:** fall back to the backup TOC (as libdragon does) and warn the player.
- **Bad header or both TOCs corrupt:** warn about dirty contacts or a dead Pak battery (original Controller Paks rely on a CR2032 battery), never auto-format, and allow manual format only after double confirmation.
- **Damaged Rewarped 64 note (CRC-32 mismatch):** refuse to copy it into cartridge SRAM, display `"Save damaged (checksum mismatch)"`, and offer deletion only with confirmation.
- **Orphan allocated pages:** when comparing allocated chains in the TOC against the 16 directory entries, detect any unreachable chains and report `"N lost pages found"`. Offer an explicit *Repair* action that frees only those unreachable chains (writing backup TOC first, then primary TOC).

## Testing in ares

The emulator inspected here is `ares v148`.

### What ares exposes

From `ares --help` and `ares --dump-all-settings`:

- Relevant settings keys: `Nintendo64/ExpansionPak`, `Nintendo64/ControllerPakBankString`, `Paths/Saves`, `General/AutoSaveMemory`, and `Nintendo64/Input/Controller.Port.1` through `4`.
- There is **no** CLI `--setting` key to plug in a Controller Pak; ares reads the accessory type from the ROM's Advanced Homebrew Header (`N64_ROM_CONTROLLER1` in `n64/Makefile`, passed via `n64.mk`) or from the emulator's UI.
- Note from [chapter 6](06-n64-first-steps.md): ares writes save memory files to disk when its window closes cleanly, not when killed by a signal.

### Minimal test ROM (`n64/test_cpak.c`)

`n64/Makefile` includes a game-free test target matching `test_sound.z64`:

```sh
make -C n64 test_cpak.z64
timeout 60 <ares> n64/test_cpak.z64 > out.txt 2>&1
```

`test_cpak.z64` sets `N64_ROM_SAVETYPE = none` and `N64_ROM_CONTROLLER1 = n64,pak=controller`. It builds cleanly (`124,888` bytes text, `24,276` data, `19,256` bss; `168,420` total ELF bytes). It:

1. Polls port 1 for up to 2 seconds until accessory detection settles and checks for `JOYPAD_ACCESSORY_TYPE_CONTROLLER_PAK`.
2. Calls `validate_mempak()`, formatting only if unformatted (`-3`).
3. Logs free space and any existing directory entries.
4. Writes one **32-page (8,192-byte)** note filled with a deterministic pattern, setting custom `vendor`/`game_id` values to confirm whether libdragon replaces them.
5. Verifies free space dropped by 32 pages, reads the note back byte for byte, deletes it, and verifies free space is restored.

Run on 21-12-2026 in ares v148: all checks passed. The header flag `pak=controller` does plug in a Controller Pak; 123 pages free before, 91 with the note written, 8,192 bytes read back with none wrong, 123 again after deleting it. libdragon did replace `vendor` and `game_id` (`0` / `0x4535`), as its source says. Not tried: a Pak pulled out halfway, a full one, one that keeps its notes after closing ares, or a real one.

### Additional tests to run when implementing

1. **Persistence across restarts:** write a note, close ares cleanly, reopen, confirm the note and CRC-32 survive.
2. **Full Pak / full directory:** fill with 3 saves and confirm a 4th fails cleanly; fill all 16 directory slots with tiny notes and confirm failure happens *before* any data page is written.
3. **Corruption:** flip one byte in page 0 and one byte in pages 1–32; confirm CRC-32 catches both and refuses to load.
4. **Hot-swap:** on real hardware (and via the ares UI if supported), swap Rumble Pak ↔ Controller Pak repeatedly during play and inside the overlay; confirm no crash, no stale cache, and rumble turns off cleanly.
5. **Other emulators and hardware:** check Project64, a real console with an original battery-backed Pak (and an FRAM-modded Pak if available), and SummerCart64.

## Decisions for the author

1. Should Controller Pak support start as a **copy/move screen inside the pause/settings overlay** (L+R+Start, phase 2 step 9) instead of replacing a PSX card slot? *(yes / no)*
2. Should the runtime also map the Controller Pak to **PSX slot 2 (`bu10:`)** if the original game turns out to support a second memory card in its own save menu? *(yes / no)*
3. Should each saved game be stored as **its own Controller Pak note** (1 header page + 32 data pages = 33 pages, up to 3 saves per Pak) rather than packing all saves into one note? *(yes / no)*
4. Should saves stay **uncompressed** (exact 8 KB PSX blocks, 3 per 32 KB Pak) in the first version? *(yes / no)*
5. Should we accept libdragon's default `vendor`/`game_id` (`0` / `0x4535`) and identify our notes by name prefix and the `"R64SAVE\0"` magic + CRC-32 in page 0? *(yes / no)*
6. When **overwriting** a save on a Pak that already holds 3 saves (only 24 free pages left, so a temporary 33-page copy cannot fit), should the overlay allow **delete-then-write** after warning the player (while keeping the cartridge SRAM copy untouched)? *(yes / no)*
7. Should the save manager include a **Repair** action to reclaim orphan pages (allocated in the TOC with no directory entry) without formatting the whole Pak? *(yes / no)*
8. Should formatting an unformatted or damaged Controller Pak **always require explicit double confirmation** (never auto-format)? *(yes / no)*
9. Should `rewarped64.z64` keep `N64_ROM_CONTROLLER1 = n64,pak=rumble` as its default ROM header (keeping cartridge SRAM as the primary save path)? *(yes / no)*
10. Should a later step add a **PC helper tool** to import/export saves between Controller Pak images (`.mpk`/`.pak`) and PSX memory cards (`card1.mcd`)? *(yes / no)*
