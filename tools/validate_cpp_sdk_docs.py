"""Structured documentation audit for the public C++ SDK header.

The C++ surface is intentionally small and hand-maintained. This validator
inventories every public callable in kua.hpp and checks that its Doxygen
contract stays attached to the corresponding declaration.
"""

from __future__ import annotations

import xml.etree.ElementTree as ET
from pathlib import Path

from srcml_caller import cpp_to_srcml

from tools.validate_public_api_docs import (
    ApiDocumentationError,
    _parse_doxygen,
    _scan_doxygen_comments,
    _validate_brief,
)

PUBLIC_CPP_SDK_DECLARATIONS = {
    "borrowed_wx_window": {
        "return_type": "",
        "parameters": (
            "const KUA_HostApi* host",
            "std::uint64_t window_handle",
        ),
        "qualifiers": ("noexcept",),
        "explicit": False,
        "has_return_doc": False,
    },
    "get": {
        "return_type": "wxWindow*",
        "parameters": (),
        "qualifiers": ("const", "noexcept"),
        "explicit": False,
        "has_return_doc": True,
    },
    "handle": {
        "return_type": "std::uint64_t",
        "parameters": (),
        "qualifiers": ("const", "noexcept"),
        "explicit": False,
        "has_return_doc": True,
    },
    "operator bool": {
        "return_type": "",
        "parameters": (),
        "qualifiers": ("const", "noexcept"),
        "explicit": True,
        "has_return_doc": True,
    },
    "is_dark": {
        "return_type": "bool",
        "parameters": (),
        "qualifiers": (),
        "explicit": False,
        "has_return_doc": True,
    },
    "editor_window": {
        "return_type": "borrowed_wx_window",
        "parameters": (
            "const KUA_HostApi* host",
            "const KUA_EditorContext* context",
        ),
        "qualifiers": ("noexcept",),
        "explicit": False,
        "has_return_doc": True,
    },
    "window_handle_from_native": {
        "return_type": "std::optional<window_handle>",
        "parameters": (
            "const KUA_HostApi* host",
            "wxWindow* native_window",
        ),
        "qualifiers": ("noexcept",),
        "explicit": False,
        "has_return_doc": True,
    },
}

def _declarations(source: str):
    """Reuse the binding generator's srcML parser, including conversion operators.

    Walk declarations at namespace scope and in public access sections only.
    Function bodies, private helpers and expressions are outside the contract.
    """
    unit = ET.fromstring(cpp_to_srcml(source))
    for node in unit.iter():
        node.tag = node.tag.rpartition("}")[2]
    for scope in (unit, *unit.findall(".//namespace/block"), *unit.findall(".//class/block/public")):
        for node in scope:
            if node.tag in {"class", "function", "function_decl", "constructor", "constructor_decl"}:
                yield node


def _text(node: ET.Element) -> str:
    return " ".join("".join(node.itertext()).split())


def _comment_before(
    source: str,
    declaration_offset: int,
    comments: list,
    label: str,
):
    for comment in reversed(comments):
        if comment.end > declaration_offset:
            continue
        if not source[comment.end:declaration_offset].strip():
            return comment
        break
    raise ApiDocumentationError(
        f"{label}: missing immediately preceding Doxygen comment"
    )


def _validate_example_paths(docs, root: Path, label: str) -> None:
    if not docs.example_paths:
        raise ApiDocumentationError(
            f"{label}: missing canonical @example/@see link"
        )

    for relative_path in docs.example_paths:
        candidate = (root / relative_path).resolve()
        try:
            candidate.relative_to(root.resolve())
        except ValueError as error:
            raise ApiDocumentationError(
                f"{label}: example path escapes repository: {relative_path}"
            ) from error
        if not candidate.is_file():
            raise ApiDocumentationError(
                f"{label}: missing example path {relative_path}"
            )


def _validate_callable_docs(
    docs,
    declaration_name: str,
    expected: dict,
    root: Path,
) -> None:
    _validate_brief(docs, declaration_name)

    documented_parameters = tuple(name for name, _ in docs.parameters)
    actual_parameters = tuple(
        parameter.split()[-1].lstrip("*&")
        for parameter in expected["parameters"]
    )
    if documented_parameters != actual_parameters:
        raise ApiDocumentationError(
            f"{declaration_name}: @param names/order {documented_parameters!r} "
            f"do not match declaration {actual_parameters!r}"
        )
    if any(not description.strip() for _, description in docs.parameters):
        raise ApiDocumentationError(
            f"{declaration_name}: one or more @param descriptions are empty"
        )

    if expected["has_return_doc"]:
        if len(docs.returns) != 1 or not docs.returns[0].strip():
            raise ApiDocumentationError(
                f"{declaration_name}: expected one non-empty @return description"
            )
    elif docs.returns:
        raise ApiDocumentationError(
            f"{declaration_name}: constructors must not declare @return"
        )

    _validate_example_paths(docs, root, declaration_name)


def validate_cpp_sdk_source(source: str, root: Path) -> dict[str, int]:
    """Validate every documented public class/callable in the C++ SDK header."""
    comments = _scan_doxygen_comments(source)
    declarations = list(_declarations(source))
    lines = source.splitlines(keepends=True)

    def start(node: ET.Element) -> int:
        line, column = map(int, node.attrib["{http://www.srcML.org/srcML/position}start"].split(":"))
        return sum(map(len, lines[:line - 1])) + column - 1

    class_matches = [
        node for node in declarations
        if node.tag == "class" and node.findtext("name") == "borrowed_wx_window"
        and node.findtext("specifier") == "final"
    ]
    if len(class_matches) != 1:
        raise ApiDocumentationError(
            "Expected exactly one public borrowed_wx_window class declaration"
        )

    class_match = class_matches[0]
    class_comment = _comment_before(
        source, start(class_match), comments, "borrowed_wx_window class"
    )
    class_docs = _parse_doxygen(class_comment)
    _validate_brief(class_docs, "borrowed_wx_window class")
    _validate_example_paths(class_docs, root, "borrowed_wx_window class")
    if "@see KUA_WindowsApi" not in class_comment.body:
        raise ApiDocumentationError(
            "borrowed_wx_window class: missing @see KUA_WindowsApi backing capability relationship"
        )

    # The observer RAII facade has its own focused declaration and lifecycle
    # documentation suite. Keep this inventory scoped to the original borrowed-
    # window facade while still parsing the complete header with srcML.
    selection_class_start = source.find("class selection_subscription final")
    selection_class_end = (
        source.find("\n};", selection_class_start) + 3
        if selection_class_start >= 0 else -1
    )

    found: set[str] = set()
    for node in declarations:
        if node.tag == "class":
            continue
        declaration_offset = start(node)
        if selection_class_start >= 0 and selection_class_start <= declaration_offset < selection_class_end:
            continue
        name = _text(node.find("name"))
        if name == "observe_selection":
            continue
        if name not in PUBLIC_CPP_SDK_DECLARATIONS:
            raise ApiDocumentationError(
                f"Unexpected public C++ SDK callable declaration: {name}"
            )
        if name in found:
            raise ApiDocumentationError(
                f"Duplicate public C++ SDK callable declaration: {name}"
            )

        expected = PUBLIC_CPP_SDK_DECLARATIONS[name]
        # srcML represents the conversion keyword as a specifier in <type>.
        result = node.find("type")
        is_explicit = node.find("type/specifier[.='explicit']") is not None
        return_type = ""
        if result is not None and not is_explicit:
            return_type = _text(result).removeprefix("inline ")
        parameters = tuple(_text(param) for param in node.findall("parameter_list/parameter"))
        qualifiers = tuple(_text(child) for child in node if child.tag in {"specifier", "noexcept"})

        if return_type != expected["return_type"]:
            raise ApiDocumentationError(
                f"{name}: return type {return_type!r} does not match "
                f"{expected['return_type']!r}"
            )
        if parameters != expected["parameters"]:
            raise ApiDocumentationError(
                f"{name}: parameter declarations {parameters!r} do not match "
                f"{expected['parameters']!r}"
            )
        if qualifiers != expected["qualifiers"]:
            raise ApiDocumentationError(
                f"{name}: qualifiers {qualifiers!r} do not match "
                f"{expected['qualifiers']!r}"
            )
        if is_explicit != expected["explicit"]:
            raise ApiDocumentationError(
                f"{name}: explicit conversion declaration changed unexpectedly"
            )

        docs = _parse_doxygen(
            _comment_before(source, start(node), comments, name)
        )
        _validate_callable_docs(docs, name, expected, root)
        found.add(name)

    missing = sorted(set(PUBLIC_CPP_SDK_DECLARATIONS) - set(found))
    if missing:
        raise ApiDocumentationError(
            f"Public C++ SDK callable inventory mismatch; missing={missing}"
        )

    return {"classes": len(class_matches), "public_callables": len(found)}


def validate_cpp_sdk_docs(root: Path) -> dict[str, int]:
    """Validate the documented public C++ SDK surface in kua.hpp."""
    header = root / "include" / "kicad_unstable_api" / "kua.hpp"
    return validate_cpp_sdk_source(header.read_text(encoding="utf-8"), root)


if __name__ == "__main__":
    print(validate_cpp_sdk_docs(Path(__file__).resolve().parents[1]))
