# TODO

This file tracks actual work. Items are not complete until their acceptance criteria have evidence.

## 0. Repository foundation

- [x] Create the Ac3ds repository.
- [ ] Add project documentation and reference-project inventory.
- [ ] Establish branch naming and upstream attribution conventions.
- [ ] Add contribution rules and third-party license tracking.
- [ ] Add CI baseline for formatting, static checks, and host-side tests.

## 1. Reference research

- [ ] Inspect each reference project's README, license, build system, runtime, platform layer, renderer, input, audio, filesystem, and tests.
- [ ] Record exact upstream commit SHA, license, activity, supported game executable/version, and demonstrated game progress.
- [ ] Identify reusable algorithms and interfaces without copying game-specific or copyrighted material.
- [ ] Produce a compatibility matrix for New 3DS ARM11 / PICA200.
- [ ] Review all candidate code before any adaptation into `main`.

## 2. New 3DS technical baseline

- [ ] Record target SDK/toolchain versions and reproducible build instructions.
- [ ] Create a minimal native New 3DS homebrew application.
- [ ] Verify CIA and 3DSX packaging.
- [ ] Add runtime diagnostics for CPU time, memory, GPU workload, and storage.
- [ ] Establish emulator and physical-device test procedures.

## 3. AC1 data installation (design before implementation)

- [ ] Determine the exact supported PC release(s) and required source files.
- [ ] Design on-device file selection/import.
- [ ] Design free-space estimation and safe extraction.
- [ ] Design integrity checks, resumability, repair, and reinstall.
- [ ] Keep all proprietary game data outside Git.
- [ ] Validate the complete workflow on the 3DS itself.

## 4. Runtime and game systems

- [ ] Inventory executable/platform dependencies.
- [ ] Define CPU/runtime strategy for ARM11.
- [ ] Define filesystem and archive access.
- [ ] Define input mapping for New 3DS controls.
- [ ] Define audio/video compatibility strategy.
- [ ] Prototype scene loading and streaming.
- [ ] Prototype PICA200 rendering path.
- [ ] Profile memory, draw calls, CPU cost, and frame pacing.
- [ ] Implement gameplay systems only after their dependencies are understood.

## 5. Quality and release

- [ ] Automated host-side tests.
- [ ] Emulator smoke tests.
- [ ] Physical New 3DS test matrix.
- [ ] CIA installation and launch test.
- [ ] 3DSX launch test.
- [ ] Document known issues and measured performance.
- [ ] Publish only builds whose status and limitations are accurately described.

## Definition of done

A task is complete only when its implementation exists, relevant tests pass, limitations are documented, and device-dependent claims have been tested on the named hardware.
