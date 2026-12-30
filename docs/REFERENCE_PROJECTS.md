# Reference projects

This inventory is a starting point for technical review, not an endorsement and not proof that code is portable to Nintendo 3DS. Re-check upstream status and license before every adaptation.

Each candidate has an isolated `reference/<owner>-<repo>` branch. At bootstrap, those branches contain only a provenance note and link to upstream: the GitHub integration used here cannot import another repository's complete Git history or mirror its source tree. No upstream source is represented as copied into Ac3ds.

| Upstream | Ac3ds reference branch | Why it is tracked |
|---|---|---|
| https://github.com/NeonLightning/AC1Recomp | `reference/neonlightning-ac1recomp` | AC1-focused recompilation project. |
| https://github.com/missingno7/ac1_recomp | `reference/missingno7-ac1-recomp` | AC1 native recompilation work. Verify the canonical GitHub repository and current state during review. |
| https://github.com/zwaetschge/assassins-creed-android | `reference/zwaetschge-assassins-creed-android` | AC1 PC executable static recompilation targeting Android ARM64. |
| https://github.com/Emanuele110706/assassins-creed-android | `reference/emanuele-assassins-creed-android` | Related AC1 Android recompilation repository; determine whether it is an independent implementation or a fork before comparing. |
| https://github.com/Byloth/altair | `reference/byloth-altair` | Clean-room recreation of AC1 movement and game-data integration; not a full recompilation. |
| https://github.com/T01iK/scimitar-recomp | `reference/t01ik-scimitar-recomp` | Scimitar/Anvil recompilation covering AC1 Windows and other related titles; potentially useful for shared engine/platform research. |
| https://github.com/samou00961-cyber/ac1-ps4 | `reference/samou00961-ac1-ps4` | AC1 recompilation targeting PS4; separate target and toolchain, status/license require direct review. |

## Review record

For every candidate, record:
- canonical upstream URL and exact commit SHA reviewed;
- license and required attribution/notices;
- supported original game edition and executable hash/version;
- host platform and target architecture;
- demonstrated progress versus claims in documentation;
- build/test reproducibility;
- components that may be technically reusable;
- components that are unsuitable for ARM11/PICA200;
- any code actually adapted into Ac3ds and its provenance.

## Important distinction

A recompilation's generated output, game-specific translated functions, executable dumps, assets, and extracted game data are not automatically reusable or redistributable. Only adapt material whose license and provenance permit it. The user's own game files remain outside this repository.
