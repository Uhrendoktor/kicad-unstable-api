#!/usr/bin/env python3
"""Check changed C/C++ files with the repository-pinned clang-format version."""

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
    files: Sequence[Path],
    repository_root: Path,
) -> list[Path]:
    """Return files that fail clang-format's non-mutating check."""
    failed: list[Path] = []
    for path in files:
        result = subprocess.run(
            [
                executable,
                "--style=file",
                "--dry-run",
                "--Werror",
                str(path),
            ],
            cwd=repository_root,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            check=False,
        )
        if result.returncode != 0:
            failed.append(path)
            detail = result.stderr.strip() or result.stdout.strip()
            print(f"format check failed: {path}", file=sys.stderr)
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
        files = changed_cpp_files(base, head, repository_root)
        if not files:
            print("clang-format configuration valid; no changed C/C++ files to check")
            return 0

        failed = check_files(executable, files, repository_root)
    except FormatCheckError as error:
        print(f"clang-format check could not run: {error}", file=sys.stderr)
        return 2

    if failed:
        print(
            f"{len(failed)} of {len(files)} changed C/C++ files need formatting.",
            file=sys.stderr,
        )
        return 1

    print(f"clang-format {REQUIRED_CLANG_FORMAT_VERSION}: {len(files)} changed C/C++ files passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
