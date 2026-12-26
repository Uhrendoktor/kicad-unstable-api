"""Structured documentation audit for the public C++ SDK header.

The C++ surface is intentionally small and hand-maintained. This validator
inventories every public callable in kua.hpp and checks that its Doxygen
contract stays attached to the corresponding declaration.
"""

from __future__ import annotations

import re
from pathlib import Path

from tools.validate_public_api_docs import (
    ApiDocumentationError,
    _parse_doxygen,
    _scan_doxygen_comments,
    _strip_comments_preserving_lines,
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
}

_CLASS_PATTERN = re.compile(
    r"(?m)^[ \t]*class[ \t]+borrowed_wx_window[ \t]+final\s*\{"
)
_CALLABLE_PATTERN = re.compile(
    r"(?m)^[ \t]*(?P<prefix>(?:(?:\[\[nodiscard\]\]|inline|explicit)\s+)*)"
    r"(?:(?P<return_type>(?!operator\b)[A-Za-z_]\w*(?:::\w+)*"
    r"(?:\s*<[^>\n]+>)?(?:\s*[*&])?)\s+)?"
    r"(?P<name>operator\s+bool|[A-Za-z_]\w*)\s*"
    r"\((?P<parameters>[^)]*)\)\s*"
    r"(?P<qualifiers>(?:(?:const|noexcept)\s*)*)"
    r"(?P<initializer>:\s*[^{}]+)?\s*\{"
)
_CONTROL_KEYWORDS = {"if", "while", "for", "switch", "catch"}


def _normalise_cpp_space(value: str) -> str:
    return re.sub(r"\s+", " ", value).strip()


def _cpp_parameters(value: str) -> tuple[str, ...]:
    return tuple(
        _normalise_cpp_space(parameter)
        for parameter in value.split(",")
        if parameter.strip()
    )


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
    code = _strip_comments_preserving_lines(source)

    class_matches = list(_CLASS_PATTERN.finditer(code))
    if len(class_matches) != 1:
        raise ApiDocumentationError(
            "Expected exactly one public borrowed_wx_window class declaration"
        )

    class_match = class_matches[0]
    class_comment = _comment_before(
        source, class_match.start(), comments, "borrowed_wx_window class"
    )
    class_docs = _parse_doxygen(class_comment)
    _validate_brief(class_docs, "borrowed_wx_window class")
    _validate_example_paths(class_docs, root, "borrowed_wx_window class")
    if "@see KUA_WindowsApi" not in class_comment.body:
        raise ApiDocumentationError(
            "borrowed_wx_window class: missing @see KUA_WindowsApi backing capability relationship"
        )

    # This validator owns the original borrowed-window callable inventory.
    # The move-only selection_subscription surface has a dedicated signature
    # and lifecycle documentation suite; exclude its class body here.
    selection_class_start = code.find("class selection_subscription final")
    selection_class_end = (
        code.find("\\n};", selection_class_start) + 3
        if selection_class_start >= 0 else -1
    )

    found: dict[str, re.Match] = {}
    for match in _CALLABLE_PATTERN.finditer(code):
        if selection_class_start >= 0 and selection_class_start < match.start() < selection_class_end:
            continue
        name = _normalise_cpp_space(match.group("name"))
        if name == "observe_selection":
            continue
        if name in _CONTROL_KEYWORDS:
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
        return_type = _normalise_cpp_space(match.group("return_type") or "")
        parameters = _cpp_parameters(match.group("parameters"))
        qualifiers = tuple(
            re.findall(r"\b(?:const|noexcept)\b", match.group("qualifiers"))
        )
        is_explicit = bool(re.search(r"\bexplicit\b", match.group("prefix")))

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
            _comment_before(source, match.start(), comments, name)
        )
        _validate_callable_docs(docs, name, expected, root)
        found[name] = match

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
