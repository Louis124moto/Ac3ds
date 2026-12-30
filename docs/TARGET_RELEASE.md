# Canonical Target Release

**Decision date:** 2026-12-31
**Canonical target:** Assassin's Creed (2007) — **GOG 1.02 DirectX 9** (PC, x86-32)

All executable analysis, runtime shims, memory layouts, and future validation tooling on `main` target this exact release. Do not mix offsets, catalogs, or hash assumptions from other editions.

## Why GOG 1.02 DX9

1. **DirectX 9 over DirectX 10:** Per the `zwaetschge` reference documentation, the DX9 executable does not call `D3D10CompileShader` at runtime, simplifying future shader inventory and translation toward PICA200.
2. **Strongest reference coverage:** Both `missingno7/ac1_recomp` and the `zwaetschge` / `NecroArchive` Android lineage target this exact `AssassinsCreed_Dx9.exe` binary.

## Recorded reference hashes

Values below are quoted from the mirrored MIT reference repositories (`reference/missingno7-ac1-recomp:docs/binary.md` and `reference/necroarchive-assassins-creed-android:port/ref-hashes.sha256`). They have **not** yet been independently verified against a user-supplied local copy in Ac3ds.

| File | Format / notes | Size (bytes) | SHA-256 | SHA-1 |
|---|---|---:|---|---|
| `AssassinsCreed_Dx9.exe` | PE32 / I386, image base `0x00400000`, image size `0x017BD000`, entry RVA `0x00B9F445` (VA `0x00F9F445`), MSVC 2005 (linker 8.0), static CRT | 24,666,760 | `2fa8d50c60398cc249c6d908de46b15f48e445dd0c605b5956e94fa2f445a713` | `a9ea476e70f076709cca59a802e26ec894432120` |
| `binkw32.dll` | Companion Bink video library (recorded by `zwaetschge` lineage) | TBD | `603d0a96d1f27422f88d78b20ca525975ebe5e0d7667e62b98a3db80766702b4` | TBD |
| `eax.dll` | Companion EAX audio library (recorded by `zwaetschge` lineage) | TBD | `70c38f00d9fb722bcee85e4de6b30edbe580adefb49925c641978deb01a2601b` | TBD |

> **Note:** `missingno7/ac1_recomp` notes that this SHA-1 matches EaglePatch's GOG/Steam DX9 fingerprint. Support for Steam or other distributions is **not** assumed until tested directly against the canonical hash above.

## Non-canonical releases (out of scope for address tables)

| Release | Notes |
|---|---|
| Ubisoft Connect DX9 | 24,671,912 bytes, SHA-1 `b3fff1737cf77bc3ef5bb0ede6905b40c8f4e476` (documented by `T01iK/scimitar-recomp`; adds `.nidata` section). Do not mix with GOG 1.02 addresses. |
| AC1 DX10 (`AssassinsCreed_Dx10.exe`) | Outside scope (uses DX10 shader compilation path). |
| Xbox 360 (`default.xex`, Title ID `555307D4`) | Different architecture (PowerPC) and archive layout (`Data360.forge`); outside PC-data scope. |

## Open verification items (TODO §3)

Before implementing the on-device installer/validator:

- Verify the exact directory tree and required file manifest (`DataPC*.forge`, `Resources/`, `Videos/`, localization packs, etc.) against a legally obtained user copy of GOG 1.02.
- Record total extracted size, per-file SHA-256 digests, and SD-card free-space margins required for safe installation and recovery on a New Nintendo 3DS.
- Keep all game files strictly outside Git.
