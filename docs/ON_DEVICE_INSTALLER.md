# On-Device Game Data Installation Design (Phase 3)

**Status:** Design specification only — **not yet implemented**.
**Canonical target:** Assassin's Creed (2007) **GOG 1.02 DX9** (see [TARGET_RELEASE.md](TARGET_RELEASE.md)).

## 1. Goals and constraints

Ac3ds distributes **zero** copyrighted game data. Users supply their own legally obtained PC copy on the New 3DS SD card, and the intended workflow runs **on the 3DS itself**:

1. locate and validate the supplied game files;
2. estimate required free space before writing anything;
3. import/copy/convert files safely with resumability;
4. verify integrity after import;
5. support repair, clean reinstall, and clear error recovery without corrupting user data.

Hard New 3DS constraints that shape this design:

- **RAM:** 256 MB total (`APP RAM` budget is much smaller than the game's ~6–7 GB total data); all hashing, copying, and archive parsing must stream in small fixed buffers (for example 64 KiB–256 KiB).
- **SD I/O speed:** FAT32 SD writes on 3DS are slow (typically a few MiB/s); multi-GB operations must be resumable and must show clear progress and ETA.
- **FAT32 file-size limit:** individual files on standard 3DS SD cards cannot exceed 4 GiB (4,294,967,295 bytes). Any generated bundle or staging file must stay below this limit (or use chunked splitting if needed).
- **Power/sleep interruptions:** users may close the lid, lose battery, or press `HOME`. Every state transition must survive an abrupt stop.

## 2. SD card layout

All Ac3ds-managed game data lives under a single directory outside the homebrew binary folder so updating `Ac3ds.3dsx` / `Ac3ds.cia` never deletes installed data:

```text
sdmc:/3ds/Ac3ds/
├── Ac3ds.3dsx              # Homebrew executable (3DSX installs only)
├── data/                   # Validated game data (read-only at runtime)
│   ├── AssassinsCreed_Dx9.exe   # (if required by future runtime)
│   ├── DataPC*.forge
│   ├── Resources/
│   ├── Videos/
│   └── ...
├── cache/                  # Optional derived local caches (safe to wipe/rebuild)
├── saves/                  # Virtualized PC save/profile directory
└── install/                # Transient installer state
    ├── journal.json        # Atomic install state & per-file checkpoints
    └── staging/            # Partial files renamed into data/ only after verification
```

Default **user input drop zone** (user copies their legally obtained GOG 1.02 folder here before launching the installer):

```text
sdmc:/3ds/Ac3ds/import/
```

The installer should also allow selecting another folder on `sdmc:/` via a simple D-pad directory browser if the user placed the files elsewhere.

## 3. Workflow state machine

```text
IDLE
  └─> SCAN_SOURCE         (locate AssassinsCreed_Dx9.exe and required files)
        └─> VALIDATE_EXE  (stream SHA-256 vs canonical GOG 1.02 hash)
              └─> CHECK_SPACE (statvfs free bytes >= needed + safety margin)
                    └─> IMPORT_FILE [per file]
                          ├─> copy/stage to install/staging/<relpath>.part
                          ├─> compute streaming SHA-256 while writing
                          ├─> fsync/close, atomic rename to data/<relpath>
                          └─> persist checkpoint to install/journal.json
                                └─> VERIFY_MANIFEST
                                      └─> COMPLETE (clean staging, keep journal)
```

On error or abort at any step:

- keep already-verified files in `data/` intact;
- record the exact failing file, error code, and offset/phase in `install/journal.json`;
- present actionable recovery options (`Retry`, `Resume`, `Verify existing`, `Reset staging`).

## 4. Free-space estimation

Before starting any copy or extraction:

```text
required_bytes = sum(size(file) for file in missing_or_invalid_files)
               + max_single_file_size   # if staging beside final file
               + safety_margin          # e.g. 256 MiB minimum reserve
```

Because `sdmc:/` may host the source folder **and** the destination simultaneously:

- **In-place move mode** (when source is already on `sdmc:/` and the user confirms moving instead of duplicating): avoids doubling ~6–7 GB of SD space; requires only `safety_margin` plus space for any derived cache.
- **Copy mode** (safer, preserves original user folder): requires full `required_bytes` free on `sdmc:/`.

Both modes must show exact `Available`, `Required`, and `Margin` values before asking for confirmation.

## 5. Integrity checking and resumability

- **Streaming SHA-256** (64 KiB–256 KiB buffer) — zero heap spikes, low RAM footprint.
- **Per-file journal entry** in `install/journal.json`:
  - `relpath`
  - `expected_size`
  - `expected_sha256` (when pinned in manifest)
  - `state`: `pending` | `staging` | `verified` | `error`
  - `bytes_written`
  - `last_error`
- **Atomic journal updates:** write to `journal.json.tmp`, flush/close, remove old `journal.json`, rename `journal.json.tmp` → `journal.json`.
- **Resume rule:** if a file is marked `verified` and its size still matches on disk, skip re-copying during resume (full hash re-check available via `Verify existing`).
- **Repair rule:** if `Verify existing` detects a size or SHA-256 mismatch, mark only that file `pending` and re-import it from the source folder.
- **Clean reinstall:** removes `data/`, `cache/`, and `install/staging/` while preserving `saves/` by default (separate explicit prompt to delete saves).

## 6. Open items before implementation

- Verify the exact GOG 1.02 directory tree, file list, sizes, and SHA-256 manifest from a legally obtained user copy (update [TARGET_RELEASE.md](TARGET_RELEASE.md)).
- Measure real SD card read/write/SHA-256 throughput on New 3DS hardware using the Phase 2 baseline app.
- Decide whether compressed user-supplied `.zip` import is worth supporting on-device (cost: CPU/RAM/double disk space vs convenience).
- Decide whether optional local asset conversion (e.g. texture decoding or video transcoding) belongs in a separate opt-in step outside the core file importer.
- Keep all unit tests for manifest parsing, free-space math, and journal recovery runnable host-side with `gcc`/`python3`.
