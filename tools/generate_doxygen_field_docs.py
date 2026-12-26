"""Generate Doxygen @field entries for the public C capability-table callbacks.

Doxygen does not reliably expose C function-pointer struct members from their
adjacent comments as members of the containing struct. This script reads the
canonical @brief comments from extension_api.h through the same AST-backed
parser used by the documentation validator and emits temporary @field entries.
No API contracts are duplicated or hand-maintained here.
"""

from __future__ import annotations

import argparse
from pathlib import Path

from validate_public_api_docs import _parse_operations


def generate(root: Path, output: Path) -> int:
    header = root / "include" / "kicad_unstable_api" / "extension_api.h"
    operations = _parse_operations(header)
    lines: list[str] = []
    for operation in operations:
        brief = " ".join(operation.brief.split())
        lines.extend(
            [
                "/**",
                f" * @field {operation.table_type}::{operation.name} "
                f"{brief} Full parameters, return semantics and examples: "
                "@ref kua_behavior_contract.",
                " */",
                "",
            ]
        )
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(lines), encoding="utf-8")
    return len(operations)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "output",
        type=Path,
        help="Generated Doxygen .dox output path (normally build/plugin-api-fields.dox)",
    )
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    count = generate(root, args.output)
    if count != 188:
        raise SystemExit(f"Expected 188 capability fields, generated {count}")
    print(f"Generated Doxygen member summaries for {count} capability operations.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
