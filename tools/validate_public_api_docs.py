"""Structured documentation audit for the public C capability ABI.

This reads the public header into a C AST, then compares declarations and
Doxygen metadata with the API reference. It deliberately does not inspect
private implementation source or assert formatting/code fragments.
"""

from __future__ import annotations

import argparse
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable

from pycparser import c_ast, c_generator, c_parser


CAPABILITY_TABLES = (
    ("KUA_CoreApi", "core"),
    ("KUA_DispatchApi", "dispatch"),
    ("KUA_EditorApi", "editor"),
    ("KUA_WindowsApi", "windows"),
    ("KUA_MenusApi", "menus"),
    ("KUA_DockingApi", "docking"),
    ("KUA_PropertiesApi", "properties"),
    ("KUA_GraphicsApi", "graphics"),
)
EXPECTED_OPERATION_COUNT = 188

C_TYPE_PRELUDE = """\
typedef signed char int8_t;
typedef unsigned char uint8_t;
typedef signed short int16_t;
typedef unsigned short uint16_t;
typedef signed int int32_t;
typedef unsigned int uint32_t;
typedef signed long long int64_t;
typedef unsigned long long uint64_t;
"""
PRELUDE_LINE_COUNT = C_TYPE_PRELUDE.count("\n")


class ApiDocumentationError(RuntimeError):
    """Raised when the public declarations and their user-facing docs diverge."""


@dataclass(frozen=True)
class DoxygenComment:
    start: int
    end: int
    body: str


@dataclass
class ParsedDoxygen:
    brief: list[str] = field(default_factory=list)
    parameters: list[tuple[str, str]] = field(default_factory=list)
    returns: list[str] = field(default_factory=list)
    example_paths: list[str] = field(default_factory=list)


@dataclass(frozen=True)
class ApiOperation:
    table_type: str
    table_name: str
    name: str
    return_type: str
    parameters: tuple[tuple[str, str], ...]
    brief: str
    parameter_docs: tuple[tuple[str, str], ...]
    return_doc: str
    example_paths: tuple[str, ...]

    @property
    def reference_key(self) -> str:
        return f"host->{self.table_name}->{self.name}"


def _preprocess_public_header_for_c_parser(source: str) -> str:
    """Remove preprocessor and C-linkage wrapper lines while preserving lines."""
    lines = source.splitlines(keepends=True)
    linkage_open = next(
        (index for index, line in enumerate(lines) if line.strip() == 'extern "C" {'),
        None,
    )
    linkage_close = None
    if linkage_open is not None:
        for index in range(linkage_open + 1, len(lines)):
            if lines[index].strip() != "}":
                continue
            trailing = lines[index + 1 :]
            if all(not item.strip() or item.lstrip().startswith("#") for item in trailing):
                linkage_close = index
                break

    cleaned: list[str] = []
    for index, line in enumerate(lines):
        stripped = line.lstrip()
        if stripped.startswith("#") or index in (linkage_open, linkage_close):
            cleaned.append("\n" if line.endswith("\n") else "")
        else:
            cleaned.append(line)
    return "".join(cleaned)


def _line_offsets(source: str) -> list[int]:
    offsets = [0]
    for index, character in enumerate(source):
        if character == "\n":
            offsets.append(index + 1)
    return offsets


def _strip_comments_preserving_lines(source: str) -> str:
    """Blank C comments for pycparser without changing lines or string literals."""
    output = list(source)
    index = 0
    length = len(source)

    while index < length:
        character = source[index]

        if character in ('"', "'"):
            quote = character
            index += 1
            while index < length:
                if source[index] == "\\":
                    index += 2
                    continue
                if source[index] == quote:
                    index += 1
                    break
                index += 1
            continue

        if source.startswith("//", index):
            end = source.find("\n", index + 2)
            stop = length if end < 0 else end
            for position in range(index, stop):
                output[position] = " "
            index = stop
            continue

        if source.startswith("/*", index):
            close = source.find("*/", index + 2)
            if close < 0:
                raise ApiDocumentationError(f"Unterminated C comment at byte {index}")
            stop = close + 2
            for position in range(index, stop):
                if output[position] != "\n":
                    output[position] = " "
            index = stop
            continue

        index += 1

    return "".join(output)


def _scan_doxygen_comments(source: str) -> list[DoxygenComment]:
    """Collect /** comments while respecting C comments and quoted literals."""
    comments: list[DoxygenComment] = []
    index = 0
    length = len(source)

    while index < length:
        character = source[index]
        if character in ('"', "'"):
            quote = character
            index += 1
            while index < length:
                if source[index] == "\\":
                    index += 2
                    continue
                if source[index] == quote:
                    index += 1
                    break
                index += 1
            continue

        if source.startswith("//", index):
            newline = source.find("\n", index + 2)
            index = length if newline < 0 else newline + 1
            continue

        if source.startswith("/*", index):
            start = index
            is_doxygen = source.startswith("/**", index) or source.startswith("/*!", index)
            close = source.find("*/", index + 2)
            if close < 0:
                raise ApiDocumentationError(f"Unterminated C comment at byte {start}")
            end = close + 2
            if is_doxygen:
                body_start = index + 3
                comments.append(DoxygenComment(start, end, source[body_start:close]))
            index = end
            continue

        index += 1

    return comments


def _comment_before_declaration(
    source: str,
    offsets: list[int],
    comments: list[DoxygenComment],
    declaration_line: int,
) -> DoxygenComment | None:
    source_line = declaration_line - PRELUDE_LINE_COUNT
    if source_line < 1 or source_line > len(offsets):
        return None
    declaration_offset = offsets[source_line - 1]

    for comment in reversed(comments):
        if comment.end <= declaration_offset:
            between = source[comment.end:declaration_offset]
            if not between.strip():
                return comment
            return None
    return None


def _parse_doxygen(comment: DoxygenComment) -> ParsedDoxygen:
    parsed = ParsedDoxygen()
    active_bucket: tuple[str, int] | None = None

    for raw_line in comment.body.splitlines():
        line = raw_line.strip()
        if line.startswith("*"):
            line = line[1:].lstrip()
        if not line:
            continue

        if line.startswith("@"):
            token, _, remainder = line.partition(" ")
            tag = token[1:].split("[", 1)[0]
            remainder = remainder.strip()

            if tag == "brief":
                parsed.brief.append(remainder)
                active_bucket = ("brief", len(parsed.brief) - 1)
            elif tag == "param":
                if remainder.startswith("["):
                    direction_end = remainder.find("]")
                    if direction_end < 0:
                        raise ApiDocumentationError(f"Malformed Doxygen @param tag: {line}")
                    remainder = remainder[direction_end + 1 :].strip()
                name, separator, description = remainder.partition(" ")
                if not name:
                    raise ApiDocumentationError(f"Missing parameter name in Doxygen tag: {line}")
                parsed.parameters.append((name, description.strip() if separator else ""))
                active_bucket = ("parameters", len(parsed.parameters) - 1)
            elif tag == "return":
                parsed.returns.append(remainder)
                active_bucket = ("returns", len(parsed.returns) - 1)
            elif tag in ("example", "see"):
                target = remainder.split(None, 1)[0].rstrip(".,;") if remainder else ""
                if target.startswith("examples/"):
                    parsed.example_paths.append(target)
                active_bucket = None
            else:
                active_bucket = None
            continue

        if active_bucket is None:
            continue
        bucket_name, item_index = active_bucket
        if bucket_name == "parameters":
            name, description = parsed.parameters[item_index]
            parsed.parameters[item_index] = (name, f"{description} {line}".strip())
        else:
            bucket = getattr(parsed, bucket_name)
            bucket[item_index] = f"{bucket[item_index]} {line}".strip()

    return parsed


def _find_node(node: c_ast.Node, node_type: type[c_ast.Node]) -> c_ast.Node | None:
    if isinstance(node, node_type):
        return node
    for _, child in node.children():
        found = _find_node(child, node_type)
        if found is not None:
            return found
    return None


def _function_declaration(node: c_ast.Node) -> c_ast.FuncDecl | None:
    found = _find_node(node, c_ast.FuncDecl)
    return found if isinstance(found, c_ast.FuncDecl) else None


def _parameter_list(function: c_ast.FuncDecl, generator: c_generator.CGenerator) -> tuple[tuple[str, str], ...]:
    if function.args is None:
        return ()
    result: list[tuple[str, str]] = []
    for parameter in function.args.params:
        if isinstance(parameter, c_ast.EllipsisParam):
            result.append(("...", "..."))
            continue
        parameter_type = generator.visit(parameter.type)
        if parameter.name is None and parameter_type == "void":
            continue
        if not parameter.name:
            raise ApiDocumentationError(
                f"Unnamed parameter in public function pointer at {parameter.coord}"
            )
        result.append((parameter.name, parameter_type))
    return tuple(result)


def _parse_operations(header_path: Path) -> list[ApiOperation]:
    source = header_path.read_text(encoding="utf-8")
    comments = _scan_doxygen_comments(source)
    offsets = _line_offsets(source)
    public_c = _preprocess_public_header_for_c_parser(source)
    parser_source = C_TYPE_PRELUDE + _strip_comments_preserving_lines(public_c)

    try:
        ast = c_parser.CParser().parse(parser_source, filename=str(header_path))
    except Exception as error:  # pycparser raises different parser exception types by version
        raise ApiDocumentationError(f"Could not parse public C ABI header: {error}") from error

    generator = c_generator.CGenerator()
    typedefs: dict[str, c_ast.Struct] = {}
    for item in ast.ext:
        if not isinstance(item, c_ast.Typedef):
            continue
        structure = _find_node(item.type, c_ast.Struct)
        if isinstance(structure, c_ast.Struct) and structure.name:
            typedefs[structure.name] = structure

    operations: list[ApiOperation] = []
    for table_type, table_name in CAPABILITY_TABLES:
        structure = typedefs.get(table_type)
        if structure is None or structure.decls is None:
            raise ApiDocumentationError(f"Missing public capability table {table_type}")

        for declaration in structure.decls:
            function = _function_declaration(declaration.type)
            if function is None:
                continue

            comment = _comment_before_declaration(
                source, offsets, comments, declaration.coord.line
            )
            if comment is None:
                raise ApiDocumentationError(
                    f"{table_type}.{declaration.name} has no immediately preceding Doxygen comment"
                )
            docs = _parse_doxygen(comment)

            actual_parameters = _parameter_list(function, generator)
            documented_parameters = tuple(name for name, _ in docs.parameters)
            actual_names = tuple(name for name, _ in actual_parameters)
            if documented_parameters != actual_names:
                raise ApiDocumentationError(
                    f"{table_type}.{declaration.name}: @param names/order "
                    f"{documented_parameters!r} do not match declaration {actual_names!r}"
                )
            if any(not description.strip() for _, description in docs.parameters):
                raise ApiDocumentationError(
                    f"{table_type}.{declaration.name} has an empty @param description"
                )

            if len(docs.brief) != 1 or not docs.brief[0].strip():
                raise ApiDocumentationError(
                    f"{table_type}.{declaration.name} must have one non-empty @brief"
                )
            if len(docs.returns) != 1 or not docs.returns[0].strip():
                raise ApiDocumentationError(
                    f"{table_type}.{declaration.name} must have one non-empty @return"
                )
            if not docs.example_paths:
                raise ApiDocumentationError(
                    f"{table_type}.{declaration.name} must link to an examples/ file with @example or @see"
                )

            for relative_path in docs.example_paths:
                repository_root = header_path.parents[2]
                candidate = (repository_root / relative_path).resolve()
                try:
                    candidate.relative_to(repository_root.resolve())
                except ValueError as error:
                    raise ApiDocumentationError(
                        f"{table_type}.{declaration.name}: example path escapes repository: {relative_path}"
                    ) from error
                if not candidate.is_file():
                    raise ApiDocumentationError(
                        f"{table_type}.{declaration.name}: missing example path {relative_path}"
                    )

            operations.append(
                ApiOperation(
                    table_type=table_type,
                    table_name=table_name,
                    name=declaration.name,
                    return_type=generator.visit(function.type),
                    parameters=actual_parameters,
                    brief=docs.brief[0],
                    parameter_docs=tuple(docs.parameters),
                    return_doc=docs.returns[0],
                    example_paths=tuple(docs.example_paths),
                )
            )

    return operations


def _markdown_first_column_entries(section: str) -> list[str]:
    entries: list[str] = []
    for line in section.splitlines():
        stripped = line.strip()
        if not stripped.startswith("|"):
            continue
        cells = stripped.strip("|").split("|")
        if not cells:
            continue
        first = cells[0].strip()
        if first.startswith("`host->") and first.endswith("`"):
            entries.append(first[1:-1])
    return entries


def _extract_function_index(reference: str) -> list[str]:
    start_heading = "## Function index"
    end_heading = "## Structs and enums"
    start = reference.find(start_heading)
    end = reference.find(end_heading, start + len(start_heading))
    if start < 0 or end < 0:
        raise ApiDocumentationError("API reference is missing the Function index or Structs and enums section")
    return _markdown_first_column_entries(reference[start:end])


def validate_public_api_docs(root: Path) -> int:
    header = root / "include" / "kicad_unstable_api" / "extension_api.h"
    reference_path = root / "docs" / "api" / "reference.md"
    operations = _parse_operations(header)

    keys = [operation.reference_key for operation in operations]
    if len(keys) != EXPECTED_OPERATION_COUNT:
        raise ApiDocumentationError(
            f"Expected {EXPECTED_OPERATION_COUNT} capability operations, found {len(keys)}"
        )
    if len(set(keys)) != len(keys):
        raise ApiDocumentationError("Duplicate capability-table operation declaration detected")

    reference = reference_path.read_text(encoding="utf-8")
    documented = _extract_function_index(reference)
    if len(documented) != len(set(documented)):
        raise ApiDocumentationError("API reference function index contains duplicate operation rows")
    if set(documented) != set(keys):
        missing = sorted(set(keys) - set(documented))
        stale = sorted(set(documented) - set(keys))
        raise ApiDocumentationError(
            f"API reference/function-index mismatch; missing={missing}, stale={stale}"
        )

    current_surface = f"**Current surface:** {len(operations)} capability operations"
    if reference.count(current_surface) != 1:
        raise ApiDocumentationError(
            f"API reference must state the current surface exactly once as {current_surface!r}"
        )

    return len(operations)


def main(argv: Iterable[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--root",
        type=Path,
        default=Path(__file__).resolve().parents[1],
        help="repository root (defaults to the parent of tools/)",
    )
    arguments = parser.parse_args(list(argv) if argv is not None else None)

    try:
        count = validate_public_api_docs(arguments.root.resolve())
    except ApiDocumentationError as error:
        print(f"Public API documentation validation failed: {error}", file=sys.stderr)
        return 1

    print(
        f"Validated Doxygen parameter/return/example contracts and reference index "
        f"for {count} capability operations across {len(CAPABILITY_TABLES)} tables."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
