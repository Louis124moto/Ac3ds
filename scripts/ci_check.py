#!/usr/bin/env python3
"""Repository hygiene and static checks for Ac3ds.

Runs identically locally and in GitHub Actions without third-party dependencies.
"""

from __future__ import annotations

import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent

FORBIDDEN_EXTENSIONS = {
    ".3ds",
    ".3dsx",
    ".arc",
    ".bik",
    ".cia",
    ".dll",
    ".exe",
    ".forge",
    ".i64",
    ".idb",
    ".iso",
    ".nsp",
    ".pck",
    ".pkg",
    ".rom",
    ".so",
    ".xex",
    ".xci",
}

TEXT_EXTENSIONS = {
    ".c",
    ".cc",
    ".cpp",
    ".h",
    ".hpp",
    ".json",
    ".md",
    ".py",
    ".s",
    ".sh",
    ".toml",
    ".txt",
    ".yaml",
    ".yml",
}

CONFLICT_RE = re.compile(r"^(<{7}|={7}|>{7})(\s|$)", re.MULTILINE)
MD_LINK_RE = re.compile(r"!?\[[^\]]*\]\(([^)]+)\)")


def tracked_files() -> list[pathlib.Path]:
    result = subprocess.run(
        ["git", "ls-files", "-z"],
        cwd=ROOT,
        check=True,
        capture_output=True,
    )
    entries = [e for e in result.stdout.decode("utf-8").split("\0") if e]
    return [ROOT / e for e in entries]


def check_forbidden_files(files: list[pathlib.Path]) -> list[str]:
    errors: list[str] = []
    for path in files:
        if path.suffix.lower() in FORBIDDEN_EXTENSIONS:
            rel = path.relative_to(ROOT)
            errors.append(f"forbidden file extension tracked in git: {rel}")
    return errors


def check_text_files(files: list[pathlib.Path]) -> list[str]:
    errors: list[str] = []
    for path in files:
        if path.suffix.lower() not in TEXT_EXTENSIONS:
            continue
        raw = path.read_bytes()
        rel = path.relative_to(ROOT)
        try:
            text = raw.decode("utf-8")
        except UnicodeDecodeError as exc:
            errors.append(f"invalid UTF-8 in {rel}: {exc}")
            continue
        if b"\r\n" in raw:
            errors.append(f"CRLF line endings found in {rel} (use LF)")
        if CONFLICT_RE.search(text):
            errors.append(f"merge conflict marker found in {rel}")
        for idx, line in enumerate(text.splitlines(), start=1):
            if line.endswith((" ", "\t")):
                errors.append(f"trailing whitespace in {rel}:{idx}")
    return errors


def check_markdown_links(files: list[pathlib.Path]) -> list[str]:
    errors: list[str] = []
    for path in files:
        if path.suffix.lower() != ".md":
            continue
        text = path.read_text(encoding="utf-8")
        rel = path.relative_to(ROOT)
        in_fence = False
        for idx, line in enumerate(text.splitlines(), start=1):
            stripped = line.lstrip()
            if stripped.startswith("```"):
                in_fence = not in_fence
                continue
            if in_fence:
                continue
            for match in MD_LINK_RE.finditer(line):
                target = match.group(1).strip()
                if not target or target.startswith(("#", "http://", "https://", "mailto:")):
                    continue
                target_path = target.split("#", 1)[0]
                if not target_path:
                    continue
                resolved = (path.parent / target_path).resolve()
                if not resolved.exists():
                    errors.append(f"broken relative link in {rel}:{idx}: {target}")
    return errors


def main() -> int:
    files = tracked_files()
    errors: list[str] = []
    errors.extend(check_forbidden_files(files))
    errors.extend(check_text_files(files))
    errors.extend(check_markdown_links(files))

    if errors:
        print(f"ci_check: FAILED ({len(errors)} issue(s))", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    print(f"ci_check: OK ({len(files)} tracked file(s) checked)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
