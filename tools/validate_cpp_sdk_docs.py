"""Validate the public C++ SDK declarations against a reviewed Doxygen manifest.

The manifest enumerates the deliberately small public surface in kua.hpp.
This checks declaration inventory and Doxygen tag presence/order; it does not
judge semantic completeness or validate native runtime behavior.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Any

from tools.validate_public_api_docs import (
    PRELUDE_LINE_COUNT,
    ApiDocumentationError,
    _comment_before_declaration,
    _line_offsets,
    _parse_doxygen,
    _scan_doxygen_comments,
    _strip_comments_preserving_lines,
    _validate_brief,
)


MANIFEST_PATH = Path("docs/api/cpp-sdk-contract-manifest.json")
PUBLIC_MEMBER_PATTERN = re.compile(
    r"(?m)^\\s*(?:(?:\\[\\[nodiscard\\]\\]\\s*)?(?:explicit\\s+)?"
    r"[A-Za-z_][\\w:<>*& ]*\\s+)?"
    r"(?:[A-Za-z_]\\w*|operator\\s+bool)\\s*\\([^;{}]*\\)"
    r"\\s*(?:const\\s*)?(?:noexcept)?\\s*(?:\\{|;)"
)
CLASS_PATTERN = re.compile(r"(?m)^\\s*(?:class|struct)\\s+[A-Za-z_]\\w*(?:\\s+final)?\\s*\\{")
FREE_FUNCTION_PATTERN = re.compile(
    r"(?m)^\\s*\\[\\[nodiscard\\]\\]\\s+inline\\s+[A-Za-z_]\\w*"
    r"\\s+[A-Za-z_]\\w*\\s*\\("
)


def _read_manifest(root: Path) -> dict[str, Any]:
    path = root / MANIFEST_PATH
    try:
        manifest = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise ApiDocumentationError(f"cannot read C++ SDK manifest {MANIFEST_PATH}: {error}") from error

    if manifest.get("schema_version") != 1:
        raise ApiDocumentationError("unsupported C++ SDK manifest schema_version")
    return manifest


def validate_cpp_sdk_docs(root: Path) -> int:
    """Validate all declarations in the reviewed C++ SDK manifest."""
    root = root.resolve()
    manifest = _read_manifest(root)
    header_relative = Path(manifest["header"])
    header_path = (root / header_relative).resolve()
    try:
        header_path.relative_to(root)
    except ValueError as error:
        raise ApiDocumentationError(f"C++ SDK header escapes repository: {header_relative}") from error

    source = header_path.read_text(encoding="utf-8")
    parser_source = _strip_comments_preserving_lines(source)
    comments = _scan_doxygen_comments(source)
    offsets = _line_offsets(source)

    class_count = len(CLASS_PATTERN.findall(parser_source))
    if class_count != manifest["public_class_count"]:
        raise ApiDocumentationError(
            f"C++ SDK manifest expects {manifest['public_class_count']} public classes/structs, found {class_count}"
        )

    class_start = parser_source.find("class borrowed_wx_window")
    public_start = parser_source.find("public:", class_start)
    private_start = parser_source.find("private:", public_start)
    if min(class_start, public_start, private_start) < 0:
        raise ApiDocumentationError("C++ SDK borrowed_wx_window public/private sections are missing")
    public_members = parser_source[public_start + len("public:") : private_start]
    member_count = len(PUBLIC_MEMBER_PATTERN.findall(public_members))
    if member_count != manifest["public_member_count"]:
        raise ApiDocumentationError(
            f"C++ SDK manifest expects {manifest['public_member_count']} public members, found {member_count}"
        )

    free_function_count = len(FREE_FUNCTION_PATTERN.findall(parser_source))
    if free_function_count != manifest["public_free_function_count"]:
        raise ApiDocumentationError(
            f"C++ SDK manifest expects {manifest['public_free_function_count']} public free functions, "
            f"found {free_function_count}"
        )

    declarations = manifest.get("declarations")
    if not isinstance(declarations, list):
        raise ApiDocumentationError("C++ SDK manifest declarations must be a list")
    expected_count = class_count + member_count + free_function_count
    if len(declarations) != expected_count:
        raise ApiDocumentationError(
            f"C++ SDK manifest lists {len(declarations)} declarations, but the header exposes {expected_count}"
        )

    names: set[str] = set()
    for declaration in declarations:
        name = declaration["name"]
        if name in names:
            raise ApiDocumentationError(f"C++ SDK manifest contains duplicate declaration {name}")
        names.add(name)

        pattern = re.compile(declaration["signature_regex"], re.MULTILINE)
        matches = list(pattern.finditer(parser_source))
        if len(matches) != 1:
            raise ApiDocumentationError(
                f"{name}: manifest signature must match exactly once, found {len(matches)}"
            )

        declaration_line = parser_source.count("\\n", 0, matches[0].start()) + 1
        comment = _comment_before_declaration(
            source,
            offsets,
            comments,
            declaration_line + PRELUDE_LINE_COUNT,
        )
        if comment is None:
            raise ApiDocumentationError(f"{name}: missing immediately preceding Doxygen comment")

        docs = _parse_doxygen(comment)
        _validate_brief(docs, name)

        expected_parameters = tuple(declaration["parameters"])
        actual_parameters = tuple(parameter for parameter, _ in docs.parameters)
        if actual_parameters != expected_parameters:
            raise ApiDocumentationError(
                f"{name}: @param names/order {actual_parameters!r} do not match manifest {expected_parameters!r}"
            )
        if any(not description.strip() for _, description in docs.parameters):
            raise ApiDocumentationError(f"{name}: one or more @param descriptions are empty")

        if declaration["returns"]:
            if len(docs.returns) != 1 or not docs.returns[0].strip():
                raise ApiDocumentationError(f"{name}: expected one non-empty @return description")
        elif docs.returns:
            raise ApiDocumentationError(f"{name}: unexpected @return tag on a non-returning declaration")

        expected_examples = tuple(declaration["example_paths"])
        if tuple(docs.example_paths) != expected_examples:
            raise ApiDocumentationError(
                f"{name}: @example/@see paths {tuple(docs.example_paths)!r} do not match manifest "
                f"{expected_examples!r}"
            )
        for relative_path in expected_examples:
            candidate = (root / relative_path).resolve()
            try:
                candidate.relative_to(root)
            except ValueError as error:
                raise ApiDocumentationError(f"{name}: example path escapes repository: {relative_path}") from error
            if not candidate.is_file():
                raise ApiDocumentationError(f"{name}: missing example path {relative_path}")

    return len(declarations)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    arguments = parser.parse_args(argv)
    try:
        count = validate_cpp_sdk_docs(arguments.root)
    except (ApiDocumentationError, KeyError, TypeError, ValueError) as error:
        print(f"C++ SDK documentation validation failed: {error}", file=sys.stderr)
        return 1
    print(f"Validated {count} public C++ SDK declarations from the reviewed manifest")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
