#!/usr/bin/env python3
"""Check changed C/C++ line ranges with the repository-pinned clang-format version."""

from __future__ import annotations

import os
import re
import shutil
import site
import subprocess
import sys
import sysconfig
from pathlib import Path
from typing import Sequence


REQUIRED_CLANG_FORMAT_VERSION = "23.1.5"
FORMAT_CONTEXT_LINES = 24
CPP_EXTENSIONS = {
    ".c",
    ".cc",
    ".cpp",
    ".cxx",
    ".h",
    ".hh",
    ".hpp",
    ".hxx",
}
ZERO_SHA = "0" * 40


class FormatCheckError(RuntimeError):
    """Raised when the formatter or Git diff cannot be used."""


def is_cpp_source(path: str | Path) -> bool:
    """Return whether a repository path is a C or C++ source/header file."""
    return Path(path).suffix.lower() in CPP_EXTENSIONS


def _git_output(args: Sequence[str], repository_root: Path) -> bytes:
    result = subprocess.run(
        ["git", *args],
        cwd=repository_root,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=False,
    )
    if result.returncode != 0:
        detail = result.stderr.decode("utf-8", errors="replace").strip()
        raise FormatCheckError(detail or f"git {' '.join(args)} failed")
    return result.stdout


def resolve_diff_base(base: str, head: str, repository_root: Path) -> str | None:
    """Resolve a push's all-zero base to its first parent; return None for an initial commit."""
    if base and base != ZERO_SHA:
        return base

    try:
        output = _git_output(["rev-parse", "--verify", f"{head}^"], repository_root)
    except FormatCheckError:
        return None

    resolved = output.decode("ascii", errors="replace").strip()
    return resolved or None


def changed_cpp_files(
    base: str,
    head: str,
    repository_root: Path,
) -> list[Path]:
    """Return changed C/C++ paths in the base-to-head comparison."""
    resolved_base = resolve_diff_base(base, head, repository_root)
    if resolved_base is None or resolved_base == head:
        return []

    output = _git_output(
        [
            "diff",
            "--name-only",
            "--diff-filter=ACMR",
            "--no-renames",
            "-z",
            f"{resolved_base}...{head}",
        ],
        repository_root,
    )
    paths = (
        Path(raw.decode("utf-8", errors="surrogateescape"))
        for raw in output.split(b"\0")
        if raw
    )
    return sorted(path for path in paths if is_cpp_source(path))



def changed_cpp_line_ranges(
    base: str,
    head: str,
    repository_root: Path,
) -> dict[Path, list[tuple[int, int]]]:
    """Return added/modified C/C++ line ranges from the base-to-head diff."""
    resolved_base = resolve_diff_base(base, head, repository_root)
    if resolved_base is None or resolved_base == head:
        return {}

    output = _git_output(
        [
            "diff",
            "--no-ext-diff",
            "--no-color",
            "--unified=0",
            "--no-renames",
            f"{resolved_base}...{head}",
        ],
        repository_root,
    )
    ranges: dict[Path, list[tuple[int, int]]] = {}
    current_path: Path | None = None

    for line in output.decode("utf-8", errors="surrogateescape").splitlines():
        # Zero-context hunks keep formatter enforcement scoped to authored lines.
        if line.startswith("+++ "):
            new_path = line[4:]
            if new_path == "/dev/null" or not new_path.startswith("b/"):
                current_path = None
                continue
            path = Path(new_path[2:])
            current_path = path if is_cpp_source(path) else None
            continue

        if current_path is None or not line.startswith("@@"):
            continue

        match = re.match(r"^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@", line)
        if not match:
            continue

        start = int(match.group(1))
        count = int(match.group(2) or "1")
        if count == 0:
            continue
        ranges.setdefault(current_path, []).append((start, start + count - 1))

    merged: dict[Path, list[tuple[int, int]]] = {}
    for path, path_ranges in ranges.items():
        try:
            line_count = len((repository_root / path).read_text(encoding="utf-8", errors="replace").splitlines())
        except OSError as error:
            raise FormatCheckError(f"Unable to read changed C/C++ file {path}: {error}") from error

        # ClangFormat needs surrounding syntax to normalize braces and nested blocks.
        # Keep the context bounded to edited regions rather than formatting whole files.
        expanded = [
            (max(1, start - FORMAT_CONTEXT_LINES), min(line_count, end + FORMAT_CONTEXT_LINES))
            for start, end in path_ranges
        ]
        combined: list[tuple[int, int]] = []
        for start, end in sorted(expanded):
            if combined and start <= combined[-1][1] + 1:
                previous_start, previous_end = combined[-1]
                combined[-1] = (previous_start, max(previous_end, end))
            else:
                combined.append((start, end))
        merged[path] = combined

    return dict(sorted(merged.items()))

def _clang_format_executable() -> str:
    """Prefer the pinned per-user install over older runner-provided executables."""
    executable_name = "clang-format.exe" if os.name == "nt" else "clang-format"
    user_scheme = "nt_user" if os.name == "nt" else "posix_user"
    candidates: list[Path] = []

    try:
        user_scripts = sysconfig.get_path("scripts", user_scheme)
    except (KeyError, ValueError):
        user_scripts = None
    if user_scripts:
        candidates.append(Path(user_scripts) / executable_name)

    candidates.extend(
        [
            Path(site.getuserbase()) / "Scripts" / executable_name,
            Path(site.getuserbase()) / "bin" / executable_name,
            Path(sysconfig.get_path("scripts")) / executable_name,
        ]
    )
    for candidate in candidates:
        if candidate.is_file():
            return str(candidate)

    located = shutil.which("clang-format")
    if located:
        return located

    raise FormatCheckError(
        "clang-format was not found; install "
        f"clang-format=={REQUIRED_CLANG_FORMAT_VERSION} first"
    )


def validate_formatter(executable: str, repository_root: Path) -> None:
    """Validate both the exact formatter version and the checked-in style file."""
    version = subprocess.run(
        [executable, "--version"],
        cwd=repository_root,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        check=False,
    )
    if version.returncode != 0:
        raise FormatCheckError(version.stderr.strip() or "clang-format --version failed")

    match = re.search(r"\b(\d+\.\d+\.\d+)\b", version.stdout)
    if not match or match.group(1) != REQUIRED_CLANG_FORMAT_VERSION:
        actual = match.group(1) if match else version.stdout.strip()
        raise FormatCheckError(
            f"Expected clang-format {REQUIRED_CLANG_FORMAT_VERSION}, found {actual}"
        )

    config = subprocess.run(
        [executable, "--style=file", "--dump-config"],
        cwd=repository_root,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        check=False,
    )
    if config.returncode != 0:
        detail = config.stderr.strip() or "clang-format could not parse .clang-format"
        raise FormatCheckError(detail)


def check_files(
    executable: str,
    changed_ranges: dict[Path, list[tuple[int, int]]],
    repository_root: Path,
) -> list[Path]:
    """Return changed files whose added/modified lines fail clang-format."""
    failed: list[Path] = []
    for path, ranges in changed_ranges.items():
        command = [executable, "--style=file", "--dry-run", "--Werror"]
        command.extend(f"--lines={start}:{end}" for start, end in ranges)
        command.append(path.as_posix())
        result = subprocess.run(
            command,
            cwd=repository_root,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            check=False,
        )
        if result.returncode != 0:
            failed.append(path)
            detail = result.stderr.strip() or result.stdout.strip()
            range_summary = ", ".join(f"{start}-{end}" for start, end in ranges)
            print(f"format check failed: {path} (changed lines {range_summary})", file=sys.stderr)
            if detail:
                print(detail, file=sys.stderr)
    return failed


def main() -> int:
    repository_root = Path(__file__).resolve().parents[1]
    base = os.environ.get("KUA_FORMAT_BASE", ZERO_SHA)
    head = os.environ.get("KUA_FORMAT_HEAD", "").strip()

    if not head:
        result = subprocess.run(
            ["git", "rev-parse", "HEAD"],
            cwd=repository_root,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            check=False,
        )
        if result.returncode != 0:
            print("Unable to resolve HEAD for formatting check", file=sys.stderr)
            return 2
        head = result.stdout.strip()

    try:
        executable = _clang_format_executable()
        validate_formatter(executable, repository_root)
        changed_ranges = changed_cpp_line_ranges(base, head, repository_root)
        if not changed_ranges:
            print("clang-format configuration valid; no added or modified C/C++ lines to check")
            return 0

        failed = check_files(executable, changed_ranges, repository_root)
    except FormatCheckError as error:
        print(f"clang-format check could not run: {error}", file=sys.stderr)
        return 2

    if failed:
        print(
            f"{len(failed)} of {len(changed_ranges)} changed C/C++ files need formatting.",
            file=sys.stderr,
        )
        return 1

    print(f"clang-format {REQUIRED_CLANG_FORMAT_VERSION}: {len(changed_ranges)} changed C/C++ files passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
