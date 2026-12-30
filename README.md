# Ac3ds

Native Assassin's Creed (2007) engine and asset port for New Nintendo 3DS.

## Architecture decision (2026-12-31)

Ac3ds targets a **native rewritten New 3DS engine** (`citro3d` / PICA200, ARMv6K) that reads `.forge` v25 assets directly from the user's legally obtained GOG 1.02 DX9 copy — **no JIT and no x86-32 static recompilation** in the runtime path. Hot/UI textures are pre-converted on-device during installation; remaining world textures stream and decode on demand. See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Project scope

- **First game:** Assassin's Creed (2007), PC version as the initial reference target.
- **Initial hardware:** New Nintendo 3DS / New Nintendo 3DS XL.
- **Later target:** Old 3DS / 2DS only if profiling and memory constraints make it realistic.
- **Distribution goals:** CIA and 3DSX.
- **Game data:** users provide their own legally obtained copy. No proprietary game executable, assets, audio, video, or extracted game data may be committed.
- **Installation:** the intended workflow is performed on the 3DS itself: validate the supplied game data, check free space, extract/import, verify, and support recovery. This is a design goal, not an implemented feature.

## Repository layout

- `main` — only the native 3DS port, its documentation, build system, tests, and original code.
- `reference/*` — isolated research branches, one per relevant public recompilation/reimplementation project. These branches are references, not part of the 3DS runtime.
- Reusable code may enter `main` only after a technical, compatibility, and license review, with attribution and required notices.

## Hardware and engineering constraints

The New 3DS has a constrained ARM11 CPU, memory budget, and PICA200 GPU. Architecture and feature decisions must be backed by measurements on hardware or a clearly identified emulator. Do not promise desktop-level settings or a fixed frame rate before profiling.

## Development principles

1. Keep AC1-specific behavior separate from genuinely reusable platform/runtime systems.
2. Avoid building a universal Assassin's Creed engine before a second title proves the abstraction is needed.
3. Preserve upstream licenses and notices when adapting third-party code.
4. Never include copyrighted game data or generated dumps in commits.
5. Every feature must have a documented status and reproducible test evidence.
6. Validate on emulator and real New 3DS hardware; emulator success alone is not hardware validation.
7. Do not mark unfinished or untested work as complete.

## Current status

Active native development — 3-tab New 3DS workbench (`DIAG`, `INST`, `INPT`) building cleanly to `.3dsx`/`.smdh` on GitHub Actions (`ci-latest` prerelease), verified on **Azahar emulator** ([docs/TEST_RESULTS.md](docs/TEST_RESULTS.md)), plus 8 host-tested clean-room C11 core suites:

- **Diagnostics & benchmarks:** `src/diag_format.c`, `src/bench_suite.c` (INT / VFP f32 / x87-ref f64 / SHA-256 throughput)
- **On-device installer core (Phase 3):** `src/sha256.c`, `src/installer_plan.c`, `src/install_journal.c`, `src/file_copy.c`
- **Runtime & format foundations:** `src/guest_mem.c` (bounded 32-bit guest mapper), `src/guest_vfs.c` (Win32 → 3DS SD paths), `src/win32_fs.c` (handle table + overlapped-offset reads), `src/x86_core.c` (x86-32 bring-up reference interpreter), `src/pe32_parser.c` (PE32/I386 parser & loader), `src/forge_v25.c` (`.forge` v25 index + compressed-container reader), `src/lzo1x.c` (bounds-checked LZO1X decoder)
- **I/O & graphics prep:** `src/input_map.c` (New 3DS → XInput), `src/dsound_mix.c` (bounded stereo PCM mixer with muted cursor tracking), `src/d3d9_bridge.c` (D3D9 state/draw/VRAM/sync-occlusion tracker), `src/dxt_decode.c` (DXT1/DXT5 decoder), `src/pica_tex.c` (PICA200 8×8 Morton ABGR8888 swizzler)

Physical New 3DS hardware test evidence is still pending before marking hardware items complete.

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — Option B native engine architecture and hybrid texture caching
- [docs/TEST_RESULTS.md](docs/TEST_RESULTS.md) — measured Azahar / New 3DS results
- [TODO.md](TODO.md) — tracked roadmap and Definition of Done
- [CONTRIBUTING.md](CONTRIBUTING.md) — contribution rules and legal constraints
- [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) — third-party license tracking
- [LICENSE](LICENSE) — MIT License for Ac3ds original code on `main`
- [docs/TARGET_RELEASE.md](docs/TARGET_RELEASE.md) — canonical AC1 PC target (`GOG 1.02 DX9`)
- [docs/NEW3DS_BASELINE.md](docs/NEW3DS_BASELINE.md) — New 3DS toolchain, build instructions, diagnostics, and test procedures
- [docs/ON_DEVICE_INSTALLER.md](docs/ON_DEVICE_INSTALLER.md) — Phase 3 design spec for on-device validation, import, and recovery
- [docs/REFERENCE_PROJECTS.md](docs/REFERENCE_PROJECTS.md) — isolated reference-project inventory
- [docs/REUSE_ANALYSIS.md](docs/REUSE_ANALYSIS.md) — New 3DS reuse and license analysis
