#!/usr/bin/env python3
"""Export clang-formatted changed C/C++ ranges for CI review."""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

from check_clang_format import (
    ZERO_SHA,
    _clang_format_executable,
    changed_cpp_line_ranges,
)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output_dir", type=Path)
    args = parser.parse_args()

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
            print("Unable to resolve HEAD for formatter export", file=sys.stderr)
            return 2
        head = result.stdout.strip()

    executable = _clang_format_executable()
    changed_ranges = changed_cpp_line_ranges(base, head, repository_root)
    if not changed_ranges:
        print("No added or modified C/C++ lines to export")
        return 0

    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    for path, ranges in changed_ranges.items():
        command = [executable, "--style=file"]
        command.extend(f"--lines={start}:{end}" for start, end in ranges)
        command.append(str(path))
        result = subprocess.run(
            command,
            cwd=repository_root,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            check=False,
        )
        if result.returncode != 0:
            print(result.stderr.strip() or f"clang-format failed for {path}", file=sys.stderr)
            return result.returncode

        # Export to a side directory; never rewrite the checked-out sources.
        destination = output_dir / path
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_text(result.stdout, encoding="utf-8")
        print(f"Exported formatted changed ranges: {destination.relative_to(output_dir)}")

    print(f"Formatter output exported to {output_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
