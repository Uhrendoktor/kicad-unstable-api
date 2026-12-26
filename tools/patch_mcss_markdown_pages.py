#!/usr/bin/env python3
"""Allow the pinned m.css Doxygen renderer to consume Doxygen Markdown pages.

m.css' Doxygen frontend handles page compounds using the same documentation
XML model as C++ pages, but its language guard currently rejects Doxygen's
Markdown page compounds before they reach that renderer.

This deliberately narrow patch permits Markdown only for page compounds.
C/C++ API compounds remain handled as before and all other source languages
remain rejected.
"""

from __future__ import annotations

import argparse
from pathlib import Path

OLD = "if compounddef.attrib.get('language', 'C++') not in ['C++']:"
NEW = (
    "language = compounddef.attrib.get('language', 'C++')\n"
    "    if language != 'C++' and not (language == 'Markdown' and compounddef.attrib.get('kind') == 'page'):"
)


def patch_renderer(path: Path) -> None:
    source = path.read_text(encoding="utf-8")
    if NEW in source:
        if source.count(NEW) != 2:
            raise SystemExit(f"expected exactly two patched m.css language guards in {path}")
        return

    count = source.count(OLD)
    if count != 2:
        raise SystemExit(
            f"expected exactly two unpatched m.css language guards in {path}; found {count}. "
            "The pinned renderer changed; review this compatibility patch before updating it."
        )

    source = source.replace(OLD, NEW)
    if source.count(NEW) != 2 or OLD in source:
        raise SystemExit("m.css Markdown-page compatibility patch did not apply exactly twice")

    path.write_text(source, encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("renderer", type=Path, help="path to m.css/documentation/doxygen.py")
    args = parser.parse_args()
    if not args.renderer.is_file():
        raise SystemExit(f"m.css renderer not found: {args.renderer}")
    patch_renderer(args.renderer)


if __name__ == "__main__":
    main()
