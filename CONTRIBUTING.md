# Contributing to Ac3ds

Thank you for contributing to Ac3ds. Because this project targets a constrained console and sits alongside third-party reverse-engineering research, contributions must follow strict legal, technical, and verification rules.

## License

Ac3ds original code and documentation on `main` are licensed under the [MIT License](LICENSE). By contributing, you agree that your contributions may be distributed under that license.

## Mandatory rules

1. **No proprietary game data or derived outputs.** Never commit or attach:
   - original game executables or DLLs (`.exe`, `.dll`, `.xex`, `.so`, etc.);
   - game archives, media, or extracted assets (`.forge`, `.bik`, `.pck`, `.arc`, `.rom`, `.iso`, etc.);
   - game screenshots or copyrighted artwork;
   - generated lifted/recompiled game code, address/function catalogs, IDA databases, or binary-derived annotation dumps.
   Users supply their own legally obtained copy of the game.
2. **Keep `main` isolated from `reference/*`.** Reference branches mirror external repositories for research only. Never merge a `reference/*` branch into `main`.
3. **Follow the third-party license policy.** See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md):
   - Only MIT-compatible code may be adapted into `main`, and only after file-level review and provenance logging.
   - Repositories licensed under GPL-2.0/GPL-3.0 or without a root license are **reference-only**; do not copy code from them. Reimplement cleanly from documented observations.
   - Vendored third-party libraries inside reference repositories keep their own licenses; verify each one individually before any reuse.
4. **Target one canonical PC build.** Do not mix offsets, hashes, or executable assumptions across releases. See [docs/TARGET_RELEASE.md](docs/TARGET_RELEASE.md).
5. **No unverified claims.** Follow the Definition of Done in [TODO.md](TODO.md):
   - distinguish clearly between host tests, emulator runs, and real New Nintendo 3DS hardware runs;
   - do not promise performance targets or frame rates without measurements;
   - do not mark unfinished or untested work as complete.

## Branch conventions

- `main` — native 3DS port, build system, original code, tests, and documentation.
- `reference/<owner>-<project>` — isolated upstream research mirrors (read-only reference).
- Feature/fix branches — short-lived branches merged into `main` after passing CI checks.

## Commit style

Use short imperative messages with a scope prefix when helpful (for example `docs: ...`, `ci: ...`, `build: ...`, `runtime: ...`, `gfx: ...`).

## Before opening a PR or pushing

Run the repository hygiene check locally:

```sh
python3 scripts/ci_check.py
```

Ensure:

- all links in Markdown files resolve cleanly;
- no forbidden files or merge-conflict markers are staged;
- any adapted MIT-licensed code is recorded in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md);
- [TODO.md](TODO.md) reflects only work that is genuinely complete with evidence.
