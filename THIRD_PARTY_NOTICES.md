# Third-Party Notices

This file tracks all third-party code, libraries, and attributed adaptations included on the `main` branch of Ac3ds.

## Current status

As of 2026-12-31, the `main` branch contains **no copied third-party source code and no vendored third-party libraries**. All C source files on `main` are original clean-room implementations. Format facts for `.forge` v25 (`src/forge_v25.c`) were consulted from the MIT-licensed research repository `Banned445/AC1-Movement-Rewritten` (`e3c838833f9df9228fff49c69a6f3c6285f44ba9`, `src/assets/forge.rs`). Target executable hashes (`src/installer_plan.h`) are quoted from `missingno7/ac1_recomp` and `NecroArchive/assassins-creed-android` (both MIT).

The isolated `reference/*` branches mirror external public repositories for research; each branch keeps its own upstream license and notices and is **not** part of the Ac3ds `main` codebase. See [docs/REFERENCE_PROJECTS.md](docs/REFERENCE_PROJECTS.md) and [docs/REUSE_ANALYSIS.md](docs/REUSE_ANALYSIS.md).

## License compatibility policy for Ac3ds (`main`)

Ac3ds is licensed under the **MIT License** ([LICENSE](LICENSE)).

### Eligible for file-level review and adaptation (with attribution)

Only original code under MIT-compatible licenses may be considered for adaptation into `main`, after confirming the file is not game-derived data or covered by a separate third-party license:

| Reference branch | Upstream repository | Imported commit | Upstream license |
|---|---|---|---|
| `reference/missingno7-ac1-recomp` | `missingno7/ac1_recomp` | `1dd451ed6e6b3fc5598dd06902be8e185b825d09` | MIT (`LICENSE`) + MIT recomp-kit (`LICENSE.recomp-kit.txt`) |
| `reference/emanuele-assassins-creed-android` | `Emanuele110706/assassins-creed-android` | `ad4ff1d11c36d3cf49b3a39c111bedd1dfb369d0` | MIT (`LICENSE`, copyright zwaetschge) |
| `reference/necroarchive-assassins-creed-android` | `NecroArchive/assassins-creed-android` | `edddf0e2d5efddbf2040157e11c32f65e9c6e4ae` | MIT (`LICENSE`) |
| `reference/necroarchive-assassins-creed-android-patched` | `NecroArchive/assassins-creed-android-patched` | `481bff733097c2c3a90ecfacfa21aac81d26d36a` | MIT (`LICENSE`) |
| `reference/necroarchive-assassins-creed-2-android` | `NecroArchive/assassins-creed-2-android` | `96b883244574ab0a2c961b9b8c9d6401bbab25a0` | MIT (`LICENSE`) |
| `reference/coriantamer-assassins-creed-revelations-android` | `Coriantamer/assassins-creed-revelations-android` | `114a1d500b02fd26dbfb859a2d255bd7fad58d08` | MIT (`LICENSE`) |
| `reference/venudinesh-ac2-recomp` | `venudinesh/AC2-Recomp` | `a8fed19c284df34f23d58de251b159b1033fe393` | MIT (`LICENSE`) |
| `reference/banned445-ac1-movement-rewritten` | `Banned445/AC1-Movement-Rewritten` | `e3c838833f9df9228fff49c69a6f3c6285f44ba9` | MIT (`LICENSE`) |
| `reference/yaman111aw-ac-ii-for-android` | `YAMAN111AW/AC-II-for-android` | `f46a02172781de874040758e05092fd41f182066` | MIT (`LICENSE`) |

### Reference-only (do not copy code into `main`)

- **Copyleft (GPL-2.0-or-later / GPL-3.0-only):** `t01ik-scimitar-recomp`, `ke619-lamacelata2-ios`, `bat0oo-ac2iconpatcher`, `themperr0r-ac1-nx`.
- **No root license:** `byloth-altair`, `samou00961-ac1-ps4`, `sergeanur-eaglepatch`, `henrypdt-ac-definitive`, `kamz-dev-ac2re`, `tnrjns-shadows-of-tamriel`, `ibuhs-assassinscreed2ios`, `ibuhs-assassinscreedbrotherhoodios`, `ibuhs-assassinscreedrevelationsios`.

## Template for recording future adapted files

Whenever third-party code enters `main`, add an entry below **before** merging:

```markdown
### <component-or-file-path>
- **Upstream repository:** <url>
- **Commit SHA:** <full-sha>
- **Source file(s):** <path(s)>
- **Author / Copyright:** <copyright line>
- **License:** <SPDX identifier>
- **Modifications:** <summary of changes for Ac3ds>
- **Notice / license file:** <path to preserved license text>
```
