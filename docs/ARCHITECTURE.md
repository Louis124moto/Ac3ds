# Ac3ds Architecture (Option B — Native New 3DS Engine)

**Decision date:** 2026-12-31
**Status:** Confirmed by project owner.

## Core decision

Ac3ds is a **native rewritten engine for New Nintendo 3DS** (ARMv6K, 256 MB FCRAM, PICA200 / `citro3d`).

- **No JIT** on the 3DS.
- **No x86-32 static recompilation** in the main runtime path (no 75 MB lifted executable, no SSE/x87 desktop emulation bottleneck).
- **100% on-device data workflow:** users copy their own legally obtained **Assassin's Creed (2007) GOG 1.02 DX9** files to `sdmc:/3ds/Ac3ds/import/`. The New 3DS validates, imports (`COPY` or `IN-PLACE MOVE`), verifies, and loads meshes, textures, and world data directly from `.forge` v25 archives.
- **Hybrid texture caching:** pre-convert hot/UI textures to PICA200 tiled 8×8 Morton format during on-device installation; decode and stream remaining world textures on demand within a bounded VRAM/RAM budget.

## Subsystem map

| Subsystem | Source files | Role in Option B |
|---|---|---|
| PICA200 renderer | `shaders/pica_tex.v.pica`, `src/main.c`, `src/d3d9_bridge.c` | Native `citro3d` GPU pipeline, VRAM budget & draw-call/triangle accounting |
| Texture pipeline | `src/dxt_decode.c`, `src/pica_tex.c` | DXT1/DXT5 software decode → PICA200 8×8 Morton ABGR8888 swizzle |
| Archive & compression | `src/forge_v25.c`, `src/lzo1x.c` | Clean-room `.forge` v25 index reader, Adler-32 (init 0) check, LZO1X container decompression |
| On-device installer (Phase 3) | `src/sha256.c`, `src/installer_plan.c`, `src/install_journal.c`, `src/file_copy.c` | Space check (`COPY`/`MOVE`), atomic JSON journal, streaming copy/verify; SHA-256 for canonical exe/critical files, fast Adler-32/size for secondary assets (guided by Azahar `SHA256 1M = 5.01 MiB/s` result) |
| Storage & input | `src/guest_vfs.c`, `src/win32_fs.c`, `src/input_map.c` | Virtual SD roots (`data/`, `saves/`, `cache/`), safe path checks, New 3DS Circle Pad / C-Stick / ZL / ZR mapping |
| Audio | `src/dsound_mix.c` | Bounded stereo 16-bit PCM software mixer (target backend: 3DS NDSP) |
| Diagnostics & benchmarks | `src/diag_format.c`, `src/bench_suite.c` | Memory/VRAM/SD/FPS reporting and deterministic ARMv6K micro-benchmarks |

## Archived research / oracle utilities

These modules were built during early feasibility work and are **kept as non-runtime research/test utilities** (not part of the Option B game engine):

- `src/guest_mem.c`, `src/pe32_parser.c` — bounded PE32/guest-address helpers (useful for validating `AssassinsCreed_Dx9.exe` headers during import).
- `src/x86_core.c`, `tools/lifter_proto.py`, `tests/test_lifter_proto.py` — x86-32 reference interpreter and differential lifter prototype.
