"""Structured documentation audit for the public C capability ABI.

This reads the public header into a C AST, then compares declarations and
Doxygen metadata with the API reference. It deliberately does not inspect
private implementation source or assert formatting/code fragments.
"""

from __future__ import annotations

import argparse
import re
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
EXPECTED_OPERATION_COUNT = 191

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



PUBLIC_STRUCT_COUNT = 17
PUBLIC_DATA_FIELD_COUNT = 104
PUBLIC_NAMED_ENUM_COUNT = 16
PUBLIC_ANONYMOUS_ENUM_COUNT = 1
PUBLIC_ENUM_VALUE_COUNT = 98
PUBLIC_CALLBACK_TYPEDEF_COUNT = 7
PUBLIC_LIFECYCLE_CALLBACK_COUNT = 4
PUBLIC_CALLBACK_TYPEDEFS = {
    "KUA_GuiCallback",
    "KUA_UiWindowEventCallback",
    "KUA_UiSelectionEventCallback",
    "KUA_UiPropertyGridEventCallback",
    "KUA_UiPropertyGridChangingCallback",
    "KUA_UiCanvasInputCallback",
    "KUA_GetExtensionApi",
}
PUBLIC_ABI_MACROS = {"KUA_EXTENSION_ABI_V1"}
PUBLIC_PLUGIN_MACROS = {"KUA_DEFINE_PLUGIN_WITH_INIT", "KUA_DEFINE_PLUGIN"}
PUBLIC_CONDITIONAL_EXPORT_MACROS = {"KUA_EXTENSION_EXPORT"}
PUBLIC_CONDITIONAL_EXPORT_REPLACEMENTS = {
    "KUA_EXTENSION_EXPORT": (
        "__declspec(dllexport)",
        '__attribute__((visibility("default")))',
    ),
}


def _walk_ast(node: c_ast.Node) -> Iterable[c_ast.Node]:
    """Yield every node in one parsed public declaration tree."""
    yield node
    for _, child in node.children():
        yield from _walk_ast(child)


def _parse_public_c_ast(
    header_path: Path,
) -> tuple[str, c_ast.FileAST, list[DoxygenComment], list[int]]:
    source = header_path.read_text(encoding="utf-8")
    comments = _scan_doxygen_comments(source)
    offsets = _line_offsets(source)
    public_c = _preprocess_public_header_for_c_parser(source)
    parser_source = C_TYPE_PRELUDE + _strip_comments_preserving_lines(public_c)
    try:
        ast = c_parser.CParser().parse(parser_source, filename=str(header_path))
    except Exception as error:
        raise ApiDocumentationError(f"Could not parse public C ABI header: {error}") from error
    return source, ast, comments, offsets


def _declaration_comment(
    source: str,
    offsets: list[int],
    comments: list[DoxygenComment],
    node: c_ast.Node,
    label: str,
) -> ParsedDoxygen:
    coord = getattr(node, "coord", None)
    if coord is None:
        raise ApiDocumentationError(f"{label}: declaration has no source coordinate")
    comment = _comment_before_declaration(source, offsets, comments, coord.line)
    if comment is None:
        raise ApiDocumentationError(f"{label}: missing immediately preceding Doxygen comment")
    return _parse_doxygen(comment)


def _validate_brief(docs: ParsedDoxygen, label: str) -> None:
    if len(docs.brief) != 1 or not docs.brief[0].strip():
        raise ApiDocumentationError(f"{label}: expected one non-empty @brief description")


def _validate_public_callable(
    docs: ParsedDoxygen,
    function: c_ast.FuncDecl,
    label: str,
    repository_root: Path,
) -> None:
    _validate_brief(docs, label)
    actual_parameters = _parameter_list(function, c_generator.CGenerator())
    documented_names = tuple(name for name, _ in docs.parameters)
    actual_names = tuple(name for name, _ in actual_parameters)
    if documented_names != actual_names:
        raise ApiDocumentationError(
            f"{label}: @param names/order {documented_names!r} do not match declaration {actual_names!r}"
        )
    if any(not description.strip() for _, description in docs.parameters):
        raise ApiDocumentationError(f"{label}: one or more @param descriptions are empty")
    if len(docs.returns) != 1 or not docs.returns[0].strip():
        raise ApiDocumentationError(f"{label}: expected one non-empty @return description")
    if not docs.example_paths:
        raise ApiDocumentationError(f"{label}: missing canonical @example/@see link")
    for relative_path in docs.example_paths:
        candidate = (repository_root / relative_path).resolve()
        try:
            candidate.relative_to(repository_root.resolve())
        except ValueError as error:
            raise ApiDocumentationError(f"{label}: example path escapes repository: {relative_path}") from error
        if not candidate.is_file():
            raise ApiDocumentationError(f"{label}: missing example path {relative_path}")


def _validate_public_c_declaration_inventory(root: Path) -> dict[str, int]:
    """Validate public C structs, fields, enums, callbacks and lifecycle fields."""
    header_path = root / "include" / "kicad_unstable_api" / "extension_api.h"
    source, ast, comments, offsets = _parse_public_c_ast(header_path)
    typedefs = [item for item in ast.ext if isinstance(item, c_ast.Typedef)]

    structures: list[tuple[str, c_ast.Typedef, c_ast.Struct]] = []
    for item in typedefs:
        structure = _find_node(item.type, c_ast.Struct)
        if isinstance(structure, c_ast.Struct) and structure.decls is not None:
            structures.append((item.name, item, structure))

    if len(structures) != PUBLIC_STRUCT_COUNT:
        raise ApiDocumentationError(
            f"Expected {PUBLIC_STRUCT_COUNT} public structs, found {len(structures)}"
        )

    data_fields = 0
    lifecycle_callbacks = 0
    for type_name, typedef, structure in structures:
        type_docs = _declaration_comment(
            source, offsets, comments, structure, f"{type_name} type"
        )
        _validate_brief(type_docs, f"{type_name} type")

        for declaration in structure.decls or ():
            field_name = declaration.name or "<anonymous field>"
            label = f"{type_name}.{field_name}"
            function = _function_declaration(declaration.type)
            if function is not None:
                if type_name == "KUA_ExtensionApi":
                    docs = _declaration_comment(source, offsets, comments, declaration, label)
                    _validate_public_callable(docs, function, label, root)
                    lifecycle_callbacks += 1
                # Capability-table function pointers are validated by the
                # operation pass. Function pointer fields are not data fields.
                continue

            docs = _declaration_comment(source, offsets, comments, declaration, label)
            _validate_brief(docs, label)
            data_fields += 1

    if data_fields != PUBLIC_DATA_FIELD_COUNT:
        raise ApiDocumentationError(
            f"Expected {PUBLIC_DATA_FIELD_COUNT} public data fields, found {data_fields}"
        )
    if lifecycle_callbacks != PUBLIC_LIFECYCLE_CALLBACK_COUNT:
        raise ApiDocumentationError(
            f"Expected {PUBLIC_LIFECYCLE_CALLBACK_COUNT} lifecycle callback fields, found {lifecycle_callbacks}"
        )

    enum_definitions = [
        node
        for node in _walk_ast(ast)
        if isinstance(node, c_ast.Enum) and node.values is not None
    ]
    named_enums = [enum for enum in enum_definitions if enum.name]
    anonymous_enums = [enum for enum in enum_definitions if not enum.name]
    if len(named_enums) != PUBLIC_NAMED_ENUM_COUNT:
        raise ApiDocumentationError(
            f"Expected {PUBLIC_NAMED_ENUM_COUNT} named public enums, found {len(named_enums)}"
        )
    if len(anonymous_enums) != PUBLIC_ANONYMOUS_ENUM_COUNT:
        raise ApiDocumentationError(
            f"Expected {PUBLIC_ANONYMOUS_ENUM_COUNT} anonymous public enum, found {len(anonymous_enums)}"
        )

    enum_values = 0
    for enum in enum_definitions:
        enum_name = enum.name or "<anonymous enum>"
        enum_docs = _declaration_comment(source, offsets, comments, enum, enum_name)
        _validate_brief(enum_docs, enum_name)
        for enumerator in enum.values.enumerators:
            value_name = enumerator.name
            value_docs = _declaration_comment(
                source, offsets, comments, enumerator, f"{enum_name}.{value_name}"
            )
            _validate_brief(value_docs, f"{enum_name}.{value_name}")
            enum_values += 1

    if enum_values != PUBLIC_ENUM_VALUE_COUNT:
        raise ApiDocumentationError(
            f"Expected {PUBLIC_ENUM_VALUE_COUNT} public enum values, found {enum_values}"
        )

    callback_typedefs: list[c_ast.Typedef] = []
    for item in typedefs:
        if isinstance(item.type, c_ast.PtrDecl) and isinstance(item.type.type, c_ast.FuncDecl):
            callback_typedefs.append(item)

    names = {item.name for item in callback_typedefs}
    if names != PUBLIC_CALLBACK_TYPEDEFS or len(callback_typedefs) != PUBLIC_CALLBACK_TYPEDEF_COUNT:
        missing = sorted(PUBLIC_CALLBACK_TYPEDEFS - names)
        extra = sorted(names - PUBLIC_CALLBACK_TYPEDEFS)
        raise ApiDocumentationError(
            f"Public callback typedef inventory mismatch; missing={missing}, extra={extra}, count={len(names)}"
        )

    for item in callback_typedefs:
        function = item.type.type
        docs = _declaration_comment(source, offsets, comments, item, item.name)
        _validate_public_callable(docs, function, item.name, root)

    return {
        "structs": len(structures),
        "data_fields": data_fields,
        "named_enums": len(named_enums),
        "anonymous_enums": len(anonymous_enums),
        "enum_values": enum_values,
        "callback_typedefs": len(callback_typedefs),
        "lifecycle_callbacks": lifecycle_callbacks,
    }


def _validate_macro_inventory(header_path: Path, expected: set[str], root: Path) -> int:
    source = header_path.read_text(encoding="utf-8")
    comments = _scan_doxygen_comments(source)
    offsets = _line_offsets(source)
    found: dict[str, tuple[tuple[str, ...], ParsedDoxygen]] = {}

    # Scan physical directive lines. Function-like macros have an
    # immediately adjacent parameter list; object-like macros do not.
    macro_pattern = re.compile(
        r"^[ \t]*#[ \t]*define[ \t]+(?P<name>[A-Za-z_][A-Za-z0-9_]*)(?P<parameters>\([^)]*\))?"
    )
    for line_number, line_text in enumerate(source.splitlines(), start=1):
        match = macro_pattern.match(line_text)
        if match is None:
            continue
        name = match.group("name")
        if name not in expected:
            continue
        comment = _comment_before_declaration(source, offsets, comments, line_number + PRELUDE_LINE_COUNT)
        if comment is None:
            raise ApiDocumentationError(f"{name}: missing immediately preceding Doxygen comment")
        docs = _parse_doxygen(comment)
        _validate_brief(docs, name)
        raw_parameters = match.group("parameters") or ""
        parameters = tuple(
            item.strip() for item in raw_parameters.strip("()").split(",") if item.strip()
        )
        documented = tuple(parameter for parameter, _ in docs.parameters)
        if documented != parameters:
            raise ApiDocumentationError(
                f"{name}: @param names/order {documented!r} do not match macro parameters {parameters!r}"
            )
        if any(not description.strip() for _, description in docs.parameters):
            raise ApiDocumentationError(f"{name}: one or more @param descriptions are empty")
        if name in PUBLIC_PLUGIN_MACROS and not docs.example_paths:
            raise ApiDocumentationError(f"{name}: missing a canonical @example/@see link")
        for relative_path in docs.example_paths:
            candidate = (root / relative_path).resolve()
            try:
                candidate.relative_to(root.resolve())
            except ValueError as error:
                raise ApiDocumentationError(f"{name}: example path escapes repository: {relative_path}") from error
            if not candidate.is_file():
                raise ApiDocumentationError(f"{name}: missing example path {relative_path}")
        found[name] = (parameters, docs)

    if set(found) != expected:
        raise ApiDocumentationError(
            f"Public macro inventory mismatch; missing={sorted(expected - set(found))}, "
            f"extra={sorted(set(found) - expected)}"
        )
    return len(found)


def _validate_conditional_macro_inventory(
    header_path: Path, expected: set[str], root: Path
) -> int:
    """Validate documented object-like macros defined by a platform conditional.

    Unlike a single object-like #define, a conditional macro's Doxygen brief
    precedes the #if group and applies to each alternative definition.
    """
    source = header_path.read_text(encoding="utf-8")
    lines = source.splitlines()
    comments = _scan_doxygen_comments(source)
    offsets = _line_offsets(source)
    definitions: dict[str, list[tuple[int, str]]] = {name: [] for name in expected}
    define_pattern = re.compile(
        r"^\s*#\s*define\s+(?P<name>[A-Za-z_][A-Za-z0-9_]*)"
        r"\s+(?P<replacement>.+?)\s*$"
    )

    for line_index, line_text in enumerate(lines):
        match = define_pattern.match(line_text)
        if match is None or match.group("name") not in expected:
            continue
        definitions[match.group("name")].append(
            (line_index, match.group("replacement").strip())
        )

    for name in expected:
        alternatives = definitions[name]
        if len(alternatives) != 2:
            raise ApiDocumentationError(
                f"{name}: expected exactly two platform-conditional definitions, found {len(alternatives)}"
            )

        (first_index, first_replacement), (second_index, second_replacement) = alternatives
        if not first_replacement or not second_replacement or first_replacement == second_replacement:
            raise ApiDocumentationError(
                f"{name}: expected two non-empty, distinct platform replacement values"
            )

        expected_replacements = PUBLIC_CONDITIONAL_EXPORT_REPLACEMENTS.get(name)
        if expected_replacements is None or (
            first_replacement, second_replacement
        ) != expected_replacements:
            raise ApiDocumentationError(
                f"{name}: Windows and non-Windows replacement values do not match the public export contract"
            )

        if first_index < 1 or second_index != first_index + 2:
            raise ApiDocumentationError(
                f"{name}: expected adjacent #if/#define and #else/#define alternatives"
            )
        if_index = first_index - 1
        else_index = first_index + 1
        endif_index = second_index + 1
        if not re.fullmatch(r"\s*#\s*if\s+defined\(_WIN32\)\s*", lines[if_index]):
            raise ApiDocumentationError(
                f"{name}: first definition must be guarded by #if defined(_WIN32)"
            )
        if not re.fullmatch(r"\s*#\s*else\s*", lines[else_index]):
            raise ApiDocumentationError(f"{name}: second definition must be in the #else branch")
        if endif_index >= len(lines) or not re.fullmatch(
            r"\s*#\s*endif\s*", lines[endif_index]
        ):
            raise ApiDocumentationError(f"{name}: conditional definition group must close with #endif")

        # The single public contract comment belongs to the conditional group,
        # not to either alternative #define line.
        comment = _comment_before_declaration(
            source, offsets, comments, if_index + 1 + PRELUDE_LINE_COUNT
        )
        if comment is None:
            raise ApiDocumentationError(
                f"{name}: missing immediately preceding Doxygen comment for conditional group"
            )
        docs = _parse_doxygen(comment)
        _validate_brief(docs, name)
        if docs.parameters or docs.returns:
            raise ApiDocumentationError(
                f"{name}: object-like conditional macro must not document parameters or a return value"
            )
        for relative_path in docs.example_paths:
            candidate = (root / relative_path).resolve()
            try:
                candidate.relative_to(root.resolve())
            except ValueError as error:
                raise ApiDocumentationError(
                    f"{name}: example path escapes repository: {relative_path}"
                ) from error
            if not candidate.is_file():
                raise ApiDocumentationError(f"{name}: missing example path {relative_path}")

    return len(expected)


def validate_public_c_declaration_docs(root: Path) -> dict[str, int]:
    """Validate public C ABI declarations and their user-facing documentation."""
    declarations = _validate_public_c_declaration_inventory(root)
    plugin_macros = _validate_macro_inventory(
        root / "include" / "kicad_unstable_api" / "plugin_metadata.h",
        PUBLIC_PLUGIN_MACROS,
        root,
    )
    abi_macros = _validate_macro_inventory(
        root / "include" / "kicad_unstable_api" / "extension_api.h",
        PUBLIC_ABI_MACROS,
        root,
    )
    export_macros = _validate_conditional_macro_inventory(
        root / "include" / "kicad_unstable_api" / "extension_api.h",
        PUBLIC_CONDITIONAL_EXPORT_MACROS,
        root,
    )
    declarations["plugin_macros"] = plugin_macros
    declarations["abi_macros"] = abi_macros
    declarations["conditional_export_macros"] = export_macros
    return declarations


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
        root = arguments.root.resolve()
        count = validate_public_api_docs(root)
        inventory = validate_public_c_declaration_docs(root)
    except ApiDocumentationError as error:
        print(f"Public API documentation validation failed: {error}", file=sys.stderr)
        return 1

    print(
        f"Validated Doxygen parameter/return/example contracts and reference index "
        f"for {count} capability operations across {len(CAPABILITY_TABLES)} tables."
    )
    print(
        "Validated public C declarations: "
        f"{inventory['structs']} structs / {inventory['data_fields']} fields, "
        f"{inventory['named_enums']} named + {inventory['anonymous_enums']} anonymous enums / "
        f"{inventory['enum_values']} values, {inventory['callback_typedefs']} callback typedefs, "
        f"{inventory['lifecycle_callbacks']} lifecycle fields, "
        f"{inventory['plugin_macros']} plugin macros, {inventory['abi_macros']} ABI macros and "
        f"{inventory['conditional_export_macros']} conditional export macros."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
