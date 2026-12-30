# TODO

This file tracks actual work. Items are not complete until their acceptance criteria have evidence.

## 0. Repository foundation

- [x] Create the Ac3ds repository.
- [x] Add project documentation and reference-project inventory.
- [x] Establish branch naming and upstream attribution conventions.
- [x] Add contribution rules and third-party license tracking (`LICENSE`, `CONTRIBUTING.md`, `THIRD_PARTY_NOTICES.md`).
- [x] Add CI baseline for formatting, static checks, and host-side tests (`.github/workflows/ci.yml`, `scripts/ci_check.py`).

## 1. Reference research

- [x] Inspect each reference project's README, license, build system, runtime, platform layer, renderer, input, audio, filesystem, and tests (documented in `docs/REUSE_ANALYSIS.md`).
- [x] Record exact upstream commit SHA, license, activity, supported game executable/version, and demonstrated game progress (documented in `docs/REFERENCE_PROJECTS.md` and `docs/REUSE_ANALYSIS.md`).
- [x] Identify reusable algorithms and interfaces without copying game-specific or copyrighted material (documented in `docs/REUSE_ANALYSIS.md`).
- [x] Produce a compatibility matrix for New 3DS ARM11 / PICA200 (documented in `docs/REUSE_ANALYSIS.md`).
- [ ] Review all candidate code before any adaptation into `main` (ongoing gate before any MIT code enters `main`).

## 2. New 3DS technical baseline

- [ ] Record target SDK/toolchain versions and reproducible build instructions (instructions in `docs/NEW3DS_BASELINE.md`; exact `devkitARM`/`libctru` versions to be recorded from first CI build).
- [x] Create a minimal native New 3DS homebrew application (`src/main.c` + `Makefile`; CI `build-3ds` passed on `8f72127`).
- [ ] Verify CIA and 3DSX packaging (`.3dsx`/`.smdh` built and published to `ci-latest` prerelease on `8f72127`; `.cia` and physical-device launch pending).
- [ ] Add runtime diagnostics for CPU time, memory, GPU workload, and storage (`src/diag_format.c` host-tested; `src/main.c` reports CPU tick/EMA/4-kernel bench, APP/SYS/Linear RAM, VRAM free, SD free; GPU draw workload tracking comes with renderer).
- [x] Establish emulator and physical-device test procedures (`docs/NEW3DS_BASELINE.md`).

## 3. AC1 data installation (design before implementation)

- [ ] Determine the exact supported PC release(s) and required source files (canonical executable pinned to **GOG 1.02 DX9** in `docs/TARGET_RELEASE.md`; full companion file manifest and sizes still to be verified against a user-supplied copy).
- [x] Design on-device file selection/import (`docs/ON_DEVICE_INSTALLER.md`).
- [x] Design free-space estimation and safe extraction (`docs/ON_DEVICE_INSTALLER.md`).
- [x] Design integrity checks, resumability, repair, and reinstall (`docs/ON_DEVICE_INSTALLER.md`).
- [x] Keep all proprietary game data outside Git (`.gitignore` + `scripts/ci_check.py`).
- [ ] Validate the complete workflow on the 3DS itself.

## 4. Runtime and game systems

- [ ] Inventory executable/platform dependencies (clean-room `src/pe32_parser.c` parses PE32/I386 headers/sections into `ac3ds_guest_mem_t`; import/IAT inventory pending).
- [ ] Define CPU/runtime strategy for ARM11 (4-kernel ARMv6K micro-bench verified on Azahar; clean-room `src/x86_core.c` reference interpreter executing real x86-32 bytes from `ac3ds_guest_mem_t` host-tested; real N3DS numbers & AOT lifter remain).
- [ ] Define filesystem and archive access (`src/guest_vfs.c`, `src/win32_fs.c` handle table + overlapped-offset reads, `src/forge_v25.c` index + compressed-container reader with Adler-32 init-0, and `src/lzo1x.c` host-tested).
- [ ] Define input mapping for New 3DS controls (`src/input_map.c` maps Circle Pad, C-Stick, ZL/ZR, positional face buttons to XInput; live test tab in `src/main.c`; hardware check pending).
- [ ] Define audio/video compatibility strategy (clean-room bounded stereo mixer `src/dsound_mix.c` host-tested with muted cursor advancement; NDSP output and Bink video strategy remain).
- [ ] Prototype scene loading and streaming.
- [ ] Prototype PICA200 rendering path (`src/d3d9_bridge.c` state/draw/VRAM/sync-occlusion tracker, `src/dxt_decode.c` BC1/BC3 decoder, and `src/pica_tex.c` 8×8 Morton ABGR8888 swizzler host-tested; `citro3d` draw path remains).
- [ ] Profile memory, draw calls, CPU cost, and frame pacing.
- [ ] Implement gameplay systems only after their dependencies are understood.

## 5. Quality and release

- [ ] Automated host-side tests.
- [ ] Emulator smoke tests (`Ac3ds [67326e6]` verified on Azahar; see `docs/TEST_RESULTS.md`).
- [ ] Physical New 3DS test matrix.
- [ ] CIA installation and launch test.
- [ ] 3DSX launch test.
- [ ] Document known issues and measured performance.
- [ ] Publish only builds whose status and limitations are accurately described.

## Definition of done

A task is complete only when its implementation exists, relevant tests pass, limitations are documented, and device-dependent claims have been tested on the named hardware.
