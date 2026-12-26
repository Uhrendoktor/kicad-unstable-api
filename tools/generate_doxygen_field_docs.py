"""Generate Doxygen struct-member summaries from adjacent public API comments.

Doxygen does not always attach comments adjacent to C function-pointer fields
to the containing struct member. This generator reads the canonical source
comments through the same AST parser as the public API validator and emits
Doxygen's documented qualified @field form. It contains no manually authored
API descriptions and is a build product, not a second documentation source.
"""

from __future__ import annotations

import argparse
from pathlib import Path

from validate_public_api_docs import EXPECTED_OPERATION_COUNT, _parse_operations


def generate(root: Path, output: Path) -> int:
    header = root / "include" / "kicad_unstable_api" / "extension_api.h"
    operations = _parse_operations(header)
    lines: list[str] = []
    for operation in operations:
        brief = " ".join(operation.brief.split()).replace("*/", "* /")
        lines.extend(
            [
                "/**",
                f" * @field {operation.table_type}::{operation.name} {brief}",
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
        help="Generated Doxygen .dox path, normally build/plugin-api-fields.dox",
    )
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    count = generate(root, args.output)
    if count != EXPECTED_OPERATION_COUNT:
        raise SystemExit(
            f"Expected {EXPECTED_OPERATION_COUNT} capability fields, generated {count}"
        )
    print(f"Generated Doxygen member summaries for {count} source-documented operations.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
