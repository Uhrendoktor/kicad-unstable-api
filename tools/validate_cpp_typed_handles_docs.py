"""Structured documentation audit for the public C++ opaque-handle facade.

This checks the declaration inventory and immediately preceding Doxygen
contracts in typed_handles.hpp. It validates documentation paths but does not
claim that a stored token is live or that the host resource lifecycle is safe.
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

CONTRACT_PAGE = "kua_typed_handles"
TEST_PATH = "tests/native/test_kua_typed_handles.cpp"

EXPECTED_ALIASES = {
    "value_type": "std::uint64_t",
    "window_handle": "opaque_handle<detail::window_handle_tag>",
    "editor_frame_handle": "window_handle",
    "sizer_handle": "opaque_handle<detail::sizer_handle_tag>",
    "menu_bar_handle": "opaque_handle<detail::menu_bar_handle_tag>",
    "menu_handle": "opaque_handle<detail::menu_handle_tag>",
    "menu_binding_token": "opaque_handle<detail::menu_binding_token_tag>",
    "aui_manager_handle": "opaque_handle<detail::aui_manager_handle_tag>",
    "properties_panel_handle": "window_handle",
    "property_grid_handle": "opaque_handle<detail::property_grid_handle_tag>",
    "overlay_handle": "opaque_handle<detail::overlay_handle_tag>",
    "window_observer_token": "opaque_handle<detail::window_observer_token_tag>",
    "selection_observer_token": "opaque_handle<detail::selection_observer_token_tag>",
    "canvas_input_subscription_token": "opaque_handle<detail::canvas_input_subscription_token_tag>",
    "property_grid_event_binding_token": "opaque_handle<detail::property_grid_event_binding_token_tag>",
    "preview_handle": "opaque_handle<detail::preview_handle_tag>",
}

EXPECTED_TAGS = {
    "window_handle_tag",
    "sizer_handle_tag",
    "menu_bar_handle_tag",
    "menu_handle_tag",
    "menu_binding_token_tag",
    "aui_manager_handle_tag",
    "property_grid_handle_tag",
    "overlay_handle_tag",
    "window_observer_token_tag",
    "selection_observer_token_tag",
    "canvas_input_subscription_token_tag",
    "property_grid_event_binding_token_tag",
    "preview_handle_tag",
}

ALIAS_PATTERN = re.compile(
    r"(?m)^[ \t]*using[ \t]+(?P<name>[A-Za-z_]\w*)[ \t]*=[ \t]*(?P<type>[^;]+);"
)
TAG_PATTERN = re.compile(r"(?m)^[ \t]*struct[ \t]+(?P<name>[A-Za-z_]\w*)[ \t]*;")
CLASS_PATTERN = re.compile(
    r"(?m)^[ \t]*template[ \t]*<[ \t]*typename[ \t]+Tag[ \t]*>[ \t]*"
    r"class[ \t]+opaque_handle[ \t]+final\s*\{"
)
LINK_PATTERN = re.compile(r"@(?:example|see)[ \t]+(?:\[[^\]]+\][ \t]*)?([^\s]+)")

MEMBER_CONTRACTS = {
    "default constructor": {
        "pattern": r"(?m)^[ \t]*constexpr opaque_handle\(\) noexcept = default;",
        "parameters": (),
        "has_return": False,
    },
    "token constructor": {
        "pattern": r"(?m)^[ \t]*explicit constexpr opaque_handle\(value_type value\) noexcept : m_value\(value\) \{\}",
        "parameters": ("value",),
        "has_return": False,
    },
    "value": {
        "pattern": r"(?m)^[ \t]*\[\[nodiscard\]\] constexpr value_type value\(\) const noexcept \{ return m_value; \}",
        "parameters": (),
        "has_return": True,
    },
    "boolean conversion": {
        "pattern": r"(?m)^[ \t]*\[\[nodiscard\]\] explicit constexpr operator bool\(\) const noexcept \{ return m_value != invalid_value; \}",
        "parameters": (),
        "has_return": True,
    },
    "equality": {
        "pattern": (
            r"(?m)^[ \t]*friend constexpr bool operator==\(opaque_handle lhs, opaque_handle rhs\) noexcept"
            r"\s*\{\s*return lhs\.m_value == rhs\.m_value;\s*\}"
        ),
        "parameters": ("lhs", "rhs"),
        "has_return": True,
    },
    "inequality": {
        "pattern": (
            r"(?m)^[ \t]*friend constexpr bool operator!=\(opaque_handle lhs, opaque_handle rhs\) noexcept"
            r"\s*\{ return !\(lhs == rhs\); \}"
        ),
        "parameters": ("lhs", "rhs"),
        "has_return": True,
    },
}


def _normalise_cpp_space(value: str) -> str:
    return re.sub(r"\s+", " ", value).strip()


def _comment_before(source: str, declaration_offset: int, comments: list, label: str):
    for comment in reversed(comments):
        if comment.end > declaration_offset:
            continue
        if not source[comment.end:declaration_offset].strip():
            return comment
        break
    raise ApiDocumentationError(
        f"{label}: missing immediately preceding Doxygen comment"
    )


def _validate_references(comment, root: Path, label: str) -> None:
    targets = [
        match.group(1).rstrip(".,;:)")
        for match in LINK_PATTERN.finditer(comment.body)
    ]
    if CONTRACT_PAGE not in targets:
        raise ApiDocumentationError(
            f"{label}: missing canonical source contract page {CONTRACT_PAGE}"
        )

    for target in targets:
        if not target.startswith(("docs/", "examples/", "tests/")):
            continue
        candidate = (root / target).resolve()
        try:
            candidate.relative_to(root.resolve())
        except ValueError as error:
            raise ApiDocumentationError(
                f"{label}: reference escapes repository: {target}"
            ) from error
        if not candidate.is_file():
            raise ApiDocumentationError(
                f"{label}: referenced file does not exist: {target}"
            )


def _validate_contract(
    comment,
    label: str,
    root: Path,
    parameters: tuple[str, ...] = (),
    has_return: bool = False,
) -> None:
    docs = _parse_doxygen(comment)
    _validate_brief(docs, label)

    actual_parameters = tuple(name for name, _description in docs.parameters)
    if actual_parameters != parameters:
        raise ApiDocumentationError(
            f"{label}: @param names/order {actual_parameters!r} do not match {parameters!r}"
        )
    if any(not description.strip() for _name, description in docs.parameters):
        raise ApiDocumentationError(f"{label}: one or more @param descriptions are empty")

    if has_return:
        if len(docs.returns) != 1 or not docs.returns[0].strip():
            raise ApiDocumentationError(f"{label}: expected one non-empty @return description")
    elif docs.returns:
        raise ApiDocumentationError(f"{label}: unexpected @return tag")

    _validate_references(comment, root, label)


def validate_typed_handle_source(source: str, root: Path) -> dict[str, int]:
    """Validate all public declarations in typed_handles.hpp."""
    comments = _scan_doxygen_comments(source)
    code = _strip_comments_preserving_lines(source)

    file_comments = [
        comment for comment in comments
        if comment.start < code.find("namespace kua")
    ]
    if not file_comments:
        raise ApiDocumentationError("typed_handles.hpp: missing file-level Doxygen contract")
    file_comment = file_comments[0]
    _validate_contract(file_comment, "typed_handles.hpp file contract", root)
    if TEST_PATH not in [match.group(1).rstrip(".,;:)") for match in LINK_PATTERN.finditer(file_comment.body)]:
        raise ApiDocumentationError(
            f"typed_handles.hpp file contract: missing canonical test reference {TEST_PATH}"
        )

    class_matches = list(CLASS_PATTERN.finditer(code))
    if len(class_matches) != 1:
        raise ApiDocumentationError("Expected exactly one public opaque_handle<Tag> class")
    class_comment = _comment_before(source, class_matches[0].start(), comments, "opaque_handle<Tag>")
    _validate_contract(class_comment, "opaque_handle<Tag>", root)
    if not re.search(r"@tparam[ \t]+Tag[ \t]+\S", class_comment.body):
        raise ApiDocumentationError("opaque_handle<Tag>: missing non-empty @tparam Tag description")

    aliases: dict[str, str] = {}
    alias_matches = list(ALIAS_PATTERN.finditer(code))
    for match in alias_matches:
        name = match.group("name")
        target = _normalise_cpp_space(match.group("type"))
        if name in aliases:
            raise ApiDocumentationError(f"Duplicate handle alias declaration: {name}")
        aliases[name] = target

        comment = _comment_before(source, match.start(), comments, name)
        _validate_contract(comment, name, root)

    if aliases != EXPECTED_ALIASES:
        missing = sorted(set(EXPECTED_ALIASES) - set(aliases))
        extra = sorted(set(aliases) - set(EXPECTED_ALIASES))
        changed = sorted(
            name for name in set(aliases) & set(EXPECTED_ALIASES)
            if aliases[name] != EXPECTED_ALIASES[name]
        )
        raise ApiDocumentationError(
            f"Handle alias inventory mismatch; missing={missing}, extra={extra}, changed={changed}"
        )

    tag_names = [match.group("name") for match in TAG_PATTERN.finditer(code)]
    if len(tag_names) != len(set(tag_names)) or set(tag_names) != EXPECTED_TAGS:
        missing = sorted(EXPECTED_TAGS - set(tag_names))
        extra = sorted(set(tag_names) - EXPECTED_TAGS)
        raise ApiDocumentationError(
            f"Handle tag inventory mismatch; missing={missing}, extra={extra}"
        )

    invalid_value = re.search(
        r"(?m)^[ \t]*static constexpr value_type invalid_value = 0;",
        code,
    )
    if not invalid_value:
        raise ApiDocumentationError("opaque_handle<Tag>: missing invalid_value constant")
    invalid_value_comment = _comment_before(
        source, invalid_value.start(), comments, "invalid_value"
    )
    _validate_contract(invalid_value_comment, "invalid_value", root)

    member_alias = re.search(
        r"(?m)^[ \t]*using value_type = std::uint64_t;",
        code,
    )
    if not member_alias:
        raise ApiDocumentationError("opaque_handle<Tag>: missing value_type alias")

    found_members = {}
    for name, expected in MEMBER_CONTRACTS.items():
        matches = list(re.finditer(expected["pattern"], code))
        if len(matches) != 1:
            raise ApiDocumentationError(
                f"Expected exactly one public opaque_handle member {name}, found {len(matches)}"
            )
        match = matches[0]
        comment = _comment_before(source, match.start(), comments, name)
        _validate_contract(
            comment,
            name,
            root,
            parameters=expected["parameters"],
            has_return=expected["has_return"],
        )
        found_members[name] = match

    value_type_comment = _comment_before(
        source, member_alias.start(), comments, "value_type"
    )
    _validate_contract(value_type_comment, "value_type", root)

    return {
        "classes": len(class_matches),
        "aliases": len(aliases),
        "tag_declarations": len(tag_names),
        "constants": 1,
        "public_callables": len(found_members),
    }


def validate_typed_handle_docs(root: Path) -> dict[str, int]:
    """Validate the checked-in C++ typed-handle header."""
    header = root / "include" / "kicad_unstable_api" / "typed_handles.hpp"
    return validate_typed_handle_source(header.read_text(encoding="utf-8"), root)
