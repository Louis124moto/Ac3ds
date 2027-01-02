# Ac3ds

Native Assassin's Creed porting research and development for Nintendo 3DS.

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

A native archive and scene **viewer** builds (3DSX and CIA) and passes tests in an emulator with a
synthetic scene, including a third-person mode with running, free-run, hanging and climbing (placeholder capsule, no animations). It has not been tried with real game data or on hardware, and it is not the game.
Details and build instructions: [docs/PORTING.md](docs/PORTING.md).

See [TODO.md](TODO.md) for the tracked work and [docs/REFERENCE_PROJECTS.md](docs/REFERENCE_PROJECTS.md) for the isolated reference-project inventory.
