# Reference projects

This file records the public projects imported into the isolated `reference/*` branches of this repository.

- **Last import and upstream freshness check:** 2026-12-30 (`git ls-remote` matched every imported upstream commit at that time).
- **What a reference branch is:** an exact mirror of the imported upstream branch, including its commit objects, authors, timestamps, history, file tree, license files and notices. Nothing from these branches has been merged into `main`, and no code has been adapted into `main` yet.
- **What a reference branch is not:** an endorsement, a redistribution approval, or proof that the code runs on a New Nintendo 3DS. Read [REUSE_ANALYSIS.md](REUSE_ANALYSIS.md) before adapting anything.
- **License status:** every branch keeps its upstream license (or lack of one). Repositories without a root license are **reference-only**; public availability is not a license to copy or adapt their code.

## Import method

The working repository is cloned on `main`. Each `reference/<owner>-<project>` branch was created by fetching the exact upstream commit and its full ancestry from a `--mirror` clone of the upstream repository, then pushed to `origin`:

- branches that already existed as documentation-only placeholders were updated with `git push --force-with-lease=refs/heads/reference/<name>:<old-sha>` after checking the old remote SHA;
- new branches were created without force and only after checking that they did not exist on `origin`;
- upstream tags, other branches and upstream remotes are not mirrored as separate refs; the full commit ancestry of each imported tip is present;
- `main` was not modified by the imports.

### Replaced placeholder branches

These branches previously pointed to one documentation-only placeholder commit by `Louis leneveu` (`REFERENCE.md`, `README.md`, `TODO.md`, `docs/REFERENCE_PROJECTS.md`). The recorded old SHA was verified immediately before the force-with-lease push.

| Branch | Old placeholder SHA | New imported SHA |
|---|---|---|
| `reference/byloth-altair` | `fc950c626034737dd156533a47395754e9b154da` | `898e80a05218775bb21b27cdb93c3240159c0ebc` |
| `reference/emanuele-assassins-creed-android` | `01071b98bc1b40dd1540c5909fa1dbc95c87ce4a` | `ad4ff1d11c36d3cf49b3a39c111bedd1dfb369d0` |
| `reference/missingno7-ac1-recomp` | `1402b35449cc11372064f41de9ac216a8b0edf94` | `1dd451ed6e6b3fc5598dd06902be8e185b825d09` |
| `reference/samou00961-ac1-ps4` | `8bcfa0180038d9068ada6df790ad881b5f5cfe28` | `b26f6ab5df1ccd0f86b39c70f8b76735cb2ca1bd` |
| `reference/t01ik-scimitar-recomp` | `f5a36d726f4074f7ee5b9f5e3ae70f8b92c1d4f0` | `4f36655b2279205e36de9262e680687ccee3b6dc` |

### Untouched placeholder branches

| Branch | Placeholder SHA | Reason |
|---|---|---|
| `reference/neonlightning-ac1recomp` | `514331d3d5910f6b3842661539b7501c1c100489` | False positive: [NeonLightning/AC1Recomp](https://github.com/NeonLightning/AC1Recomp) recompiles the PlayStation **Armored Core** trilogy, not Assassin's Creed. Not imported. |
| `reference/zwaetschge-assassins-creed-android` | `e922aed5bf5ce976010470e0d967b4c6cf10a749` | Upstream [zwaetschge/assassins-creed-android](https://github.com/zwaetschge/assassins-creed-android) returns HTTP 404 and `git ls-remote` reports `Repository not found`. Its surviving histories are imported through the Emanuele, NecroArchive, Coriantamer and venudinesh mirrors below. |

## Imported mirrors

All repositories below are public upstream projects related to the Assassin's Creed Scimitar/Anvil family (AC1 first, then AC2, Brotherhood and Revelations where the shared engine and tooling are relevant). "Commits" is the number of commits reachable from the imported tip.

| Ac3ds branch | Upstream repository | Upstream ref imported | Imported commit | Commits | License |
|---|---|---|---|---:|---|
| `reference/missingno7-ac1-recomp` | [missingno7/ac1_recomp](https://github.com/missingno7/ac1_recomp) | `main` | `1dd451ed6e6b3fc5598dd06902be8e185b825d09` | 292 | MIT (`LICENSE`) + MIT recomp-kit (`LICENSE.recomp-kit.txt`); bundled third-party licenses/notices |
| `reference/byloth-altair` | [Byloth/altair](https://github.com/Byloth/altair) | `master` | `898e80a05218775bb21b27cdb93c3240159c0ebc` | 67 | **No root license**; project rules explicitly forbid copying GPL/unlicensed code |
| `reference/t01ik-scimitar-recomp` | [T01iK/scimitar-recomp](https://github.com/T01iK/scimitar-recomp) | `main` | `4f36655b2279205e36de9262e680687ccee3b6dc` | 138 | GPL-2.0-or-later (`LICENSE` is the GPLv2 text; README states "version 2 or later") |
| `reference/emanuele-assassins-creed-android` | [Emanuele110706/assassins-creed-android](https://github.com/Emanuele110706/assassins-creed-android) | `main` | `ad4ff1d11c36d3cf49b3a39c111bedd1dfb369d0` | 6 | MIT (`LICENSE`, copyright zwaetschge) + `THIRD_PARTY_NOTICES.md` |
| `reference/necroarchive-assassins-creed-android` | [NecroArchive/assassins-creed-android](https://github.com/NecroArchive/assassins-creed-android) | `main@archived-20261220-2055` | `edddf0e2d5efddbf2040157e11c32f65e9c6e4ae` | 16 | MIT (`LICENSE`) + `THIRD_PARTY_NOTICES.md` |
| `reference/necroarchive-assassins-creed-android-patched` | [NecroArchive/assassins-creed-android-patched](https://github.com/NecroArchive/assassins-creed-android-patched) | `main` | `481bff733097c2c3a90ecfacfa21aac81d26d36a` | 27 | MIT (`LICENSE`) + `THIRD_PARTY_NOTICES.md` |
| `reference/necroarchive-assassins-creed-2-android` | [NecroArchive/assassins-creed-2-android](https://github.com/NecroArchive/assassins-creed-2-android) | `main` | `96b883244574ab0a2c961b9b8c9d6401bbab25a0` | 31 | MIT (`LICENSE`) + `THIRD_PARTY_NOTICES.md` |
| `reference/coriantamer-assassins-creed-revelations-android` | [Coriantamer/assassins-creed-revelations-android](https://github.com/Coriantamer/assassins-creed-revelations-android) | `main` | `114a1d500b02fd26dbfb859a2d255bd7fad58d08` | 10 | MIT (`LICENSE`) + `THIRD_PARTY_NOTICES.md` |
| `reference/venudinesh-ac2-recomp` | [venudinesh/AC2-Recomp](https://github.com/venudinesh/AC2-Recomp) | `main` | `a8fed19c284df34f23d58de251b159b1033fe393` | 33 | MIT (`LICENSE`) + `THIRD_PARTY_NOTICES.md` |
| `reference/themperr0r-ac1-nx` | [themperr0r/ac1-nx](https://github.com/themperr0r/ac1-nx) | `main` | `b98cf930cbee0c4422d7e679054bc59785e8ec4d` | 8 | GPL-3.0-only for project contributions (`LICENSE`) + `THIRD_PARTY_NOTICES.md` and `LICENSES/` |
| `reference/samou00961-ac1-ps4` | [samou00961-cyber/ac1-ps4](https://github.com/samou00961-cyber/ac1-ps4) | `main` | `b26f6ab5df1ccd0f86b39c70f8b76735cb2ca1bd` | 2 | **No root license** |
| `reference/ke619-lamacelata2-ios` | [Ke619/LamaCelata2-iOS](https://github.com/Ke619/LamaCelata2-iOS) | `main` | `a982b50fd8626753b6c54b8f240e7fb6e2fa5b35` | 7 | GPL-2.0-or-later (README; GPLv2 text in `LICENSE`) |
| `reference/banned445-ac1-movement-rewritten` | [Banned445/AC1-Movement-Rewritten](https://github.com/Banned445/AC1-Movement-Rewritten) | `main` | `e3c838833f9df9228fff49c69a6f3c6285f44ba9` | 504 | MIT (`LICENSE`) |
| `reference/sergeanur-eaglepatch` | [Sergeanur/EaglePatch](https://github.com/Sergeanur/EaglePatch) | `master` | `a39dc871351cdee2244813fb558b8618ac46f7dc` | 7 | **No root license**; `patcher/LICENSE` is MIT (copyright withmorten) |
| `reference/henrypdt-ac-definitive` | [HenryPDT/AC-Definitive](https://github.com/HenryPDT/AC-Definitive) | `main` | `91ee063a69a3c35d03ff72296c121e7f6be34d89` | 32 | **No root license**; bundled third-party components keep their own licenses |
| `reference/kamz-dev-ac2re` | [kamz-dev/AC2RE](https://github.com/kamz-dev/AC2RE) | `main` | `790a2f1599db2dbd5020345d0ac5b81f4a331059` | 54 | **No root license** |
| `reference/yaman111aw-ac-ii-for-android` | [YAMAN111AW/AC-II-for-android](https://github.com/YAMAN111AW/AC-II-for-android) | `main` | `f46a02172781de874040758e05092fd41f182066` | 3 | MIT (`LICENSE`) |
| `reference/bat0oo-ac2iconpatcher` | [Bat0oo/AC2IconPatcher](https://github.com/Bat0oo/AC2IconPatcher) | `master` | `9bae16e1d6b8665e1dc7fae1922d1ea4802729fe` | 44 | GPL-2.0-or-later (`LICENSE`) |
| `reference/ibuhs-assassinscreed2ios` | [ibuhs/AssassinsCreed2iOS](https://github.com/ibuhs/AssassinsCreed2iOS) | `main` | `f41dd95fc2fbe77b12ccf3489770607512c2d29b` | 1 | **No root license**; third-party ReXGlue/XeniOS notices only |
| `reference/ibuhs-assassinscreedbrotherhoodios` | [ibuhs/AssassinsCreedBrotherhoodiOS](https://github.com/ibuhs/AssassinsCreedBrotherhoodiOS) | `main` | `0f1c27aacbc684e4044e1f15edb1a70eaf4cae29` | 1 | **No root license**; third-party ReXGlue/XeniOS notices only |
| `reference/ibuhs-assassinscreedrevelationsios` | [ibuhs/AssassinCreedRevelationsiOS](https://github.com/ibuhs/AssassinCreedRevelationsiOS) | `main` | `419f8ed659408ca20d4d221e0655ddd9bb2c11e4` | 1 | **No root license**; third-party ReXGlue/XeniOS notices only |
| `reference/tnrjns-shadows-of-tamriel` | [tnrjns/shadows-of-tamriel](https://github.com/tnrjns/shadows-of-tamriel) | `main` | `36f5a34c5840f74d1eb3779c6df8fa6ffb6cc29b` | 14 | **No root license** |

### Provenance notes

- **`missingno7/ac1_recomp`** is an independent AC1 static-recompilation project, not a fork of the zwaetschge Android port. It targets GOG `AssassinsCreed_Dx9.exe` and bundles its own lifter and a portable C runtime.
- **`zwaetschge` lineage.** The original `zwaetschge/assassins-creed-android` repository is gone (404). The Emanuele, NecroArchive and Coriantamer mirrors preserve its commits:
  - `Emanuele110706/assassins-creed-android` has the three initial commits by zwaetschge (`74daeda`, `1b54239`, `2e58789`, through v0.4.7) plus three commits by Emanuele (synchronous occlusion query default and quick-rebuild scripts).
  - `NecroArchive/assassins-creed-android` is the current home of the Android port. Its default `main` was reset to the Emanuele tip (`ad4ff1d`), while the longer history was archived as `main@archived-20261220-2055` (16 commits, through `v0.5.8-lazy`). The archived branch tip is imported here; it is a descendant of `main` and contains all of its commits.
  - `NecroArchive/assassins-creed-android-patched` has 8 zwaetschge commits through `v0.5.2-lazy` plus 19 commits by jinx/Pragatheeswaran adding widescreen, HUD, custom Vulkan driver and Turnip import patches.
  - `NecroArchive/assassins-creed-2-android` continues the same codebase for AC2 (31 commits by zwaetschge).
  - `Coriantamer/assassins-creed-revelations-android` is the Revelations continuation (10 commits, all authored by zwaetschge). Some internal identifiers and `THIRD_PARTY_NOTICES.md` text still refer to Brotherhood / `ACBSP.exe` from the shared codebase while the README and build target `ACRSP.exe`; treat names carefully.
  - `venudinesh/AC2-Recomp` is a fork of the AC2 Android port (17 commits by zwaetschge, 10 by venudinesh, 6 by killywilly), adding settings/pad editor/mod manager/patch support through v0.7.0.
- **`Ke619/LamaCelata2-iOS`** is a re-published derivative of `T01iK/scimitar-recomp` with 7 fresh commits and no upstream Git history. It retains the GPL-2.0-or-later license and adds iOS workflows, touch controls and a color-filter option. Its screenshots are part of the upstream tree.
- **`kamz-dev/AC2RE`** is an AC2 movement reverse-engineering project, but also carries `docs/AC1_WORKFLOW.md`, `reference/ac1/` tooling copied from the AC1 movement project, and IDA annotation TSV files. The repository does not track the IDA `.i64` databases or game files.
- **`tnrjns/shadows-of-tamriel`** is a Skyrim SKSE reimplementation of AC1 free-running/leap-of-faith built on `Banned445/AC1-Movement-Rewritten` research. It is included for its behaviour specifications and parameter files, not as a game port. Its `docs/demo.gif` is 14 MB.
- **`T01iK/scimitar-recomp`** tracks two small `.bin` test fixtures (`fixtures/ac2-1.0.1/lzo1x_decompress*.bin`) cut from AC2's executable; `docs/FIXTURES.md` states they are compiled open-source LZO 2.01 code and are covered by the repository's GPL-2.0-or-later license.
- **`samou00961-cyber/ac1-ps4`** is a packaging/configuration kit, not recompiler source: it downloads a prebuilt runtime and an HD texture pack from its own GitHub Releases and uses external ReXGlue/reNut/OpenOrbis/Mesa/RADV components. It also credits Nexus Mods assets (UI icons, subtitles, HD textures) that are not in the Git tree.
- **`ibuhs/*iOS`** repositories are build scripts, host wrappers and patches for ReXGlue (Xbox 360 -> ARM64) + XeniOS Metal. The three imported repos cover AC2, Brotherhood and Revelations; the separate AC3/AC3 Remastered repos were not imported (AnvilNext, outside the AC1-first scope).
- **`Sergeanur/EaglePatch`** tracks `EaglePatch/premake5.exe` (a Premake build tool, not a game file) and two large PNG assets. **`HenryPDT/AC-Definitive`** bundles third-party libraries (Dear ImGui, MinHook, kiero, etc.) under their own terms.

### What the reference trees contain

The imported trees were checked for obvious game files (executables, `.forge`, `.bik`, `.pck`, ROMs, archives): none of the imported upstream repositories tracks the original AC game executable or game data. Several do track:

- game screenshots and comparison images under `docs/` or `assets/` (copyrighted imagery, kept only on the reference branch);
- address/function catalogs and annotation files derived from analysis of game executables (for example `port/catalog/*.json.xz`, `config/ac1_dx9.json`, `IDB/annotations/*.tsv`);
- test fixtures cut from open-source library code (T01iK's LZO fixtures);
- build tools or wrapper binaries (Gradle wrapper JARs, `premake5.exe`);
- tools/scripts that read the user's own game data at build or run time.

None of that material may be merged into `main` or redistributed with Ac3ds. Any reuse must be reviewed file by file, and game-derived data/code stays excluded under the project rules in the README.

## Upstream repositories reviewed but not imported

| Repository / search result | Reason |
|---|---|
| `zwaetschge/assassins-creed-android` | Deleted/private upstream (404, `Repository not found`); surviving history imported through the mirrors above. |
| `NeonLightning/AC1Recomp` | False positive: PlayStation Armored Core trilogy recompilation, not Assassin's Creed. Existing placeholder left untouched. |
| `bloxtbc/SubtitleSynchAC1` | Subtitle overlay mod for AC1, not a recompilation/reimplementation/runtime. Uses several Git submodules (`external/imgui`, `minhook`, `patcher`, `xbyak`). |
| `GUPRON98/AssassinsCreed*-Android` results | J2ME/APK repacks or unrelated Android packaging, not genuine decompilation/recompilation source. |
| `ibuhs/AssassinsCreed3iOS`, `ibuhs/AssassinsCreed3RemasterediOS` | AnvilNext-era Assassin's Creed III ports, outside the AC1/Scimitar/Anvil first-generation scope. |
| General AC4/Unity/Shadows/Odyssey mods and repositories found by search | Different engines/titles; not relevant to AC1 research. |
| `grm2ngo/acs-anvil-research`, ACExplorer, Blacksmith and similar tooling | General research/tools without a tracked AC1 recompilation/runtime relevant to this import round. |

Search coverage was limited by GitHub search rate limits and focused on Assassin's Creed + decompilation/recompilation/port terms for AC1, AC2, Brotherhood and Revelations. The list above is not a claim that no other public project exists.

## Review requirements

For every imported branch, before any code enters `main`:

1. record the exact file(s), commit SHA and upstream author(s) being used;
2. confirm the license permits the intended use and preserve attribution/notices;
3. confirm the material is not game-derived output (generated lifted code, extracted assets, catalogs, fixtures cut from proprietary binaries, screenshots);
4. document portability work and tests on the New 3DS target;
5. keep `main` free of proprietary game files and of reference-branch code that has not passed review.

See [REUSE_ANALYSIS.md](REUSE_ANALYSIS.md) for the component-level analysis and New 3DS compatibility assessment.
