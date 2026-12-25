"""Guard Doxygen coverage for public C ABI structs, fields, enums, and values."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"

STRUCT_RE = re.compile(
    r"typedef struct (?P<name>KUA_\w+)\s*\{(?P<body>.*?)\}\s*(?P=name)\s*;",
    re.DOTALL,
)
ENUM_RE = re.compile(
    r"typedef enum(?:\s+KUA_\w+)?\s*\{(?P<body>.*?)\}\s*(?P<name>KUA_\w+)\s*;",
    re.DOTALL,
)
DOXYGEN_RE = re.compile(r"/\*\*(?P<doc>.*?)\*/", re.DOTALL)
ENUM_VALUE_RE = re.compile(
    r"^\s*(?P<name>KUA_[A-Z0-9_]+)\s*(?:=[^,\n]+)?\s*,?\s*$",
    re.MULTILINE,
)


def preceding_doxygen_comment(source: str, position: int) -> str:
    """Return the Doxygen block directly preceding a public declaration."""
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""

    start = prefix.rfind("/**")
    return prefix[start:] if start >= 0 else ""


def following_field_declaration(body: str, comment_end: int, struct_name: str) -> tuple[str, str]:
    """Return the field declaration and its name after a Doxygen field comment."""
    following = body[comment_end:]
    stripped = following.lstrip()
    if stripped.startswith(("/*", "//")):
        raise AssertionError(f"{struct_name}: Doxygen field comment is not attached directly to a field")

    declaration_match = re.match(r"\s*(?P<declaration>[\s\S]*?;)", following)
    if declaration_match is None:
        raise AssertionError(f"{struct_name}: Doxygen comment is not followed by a field declaration")
    declaration = declaration_match.group("declaration")

    function_pointer = re.search(r"\(\s*\*\s*([A-Za-z_]\w*)\s*\)", declaration)
    if function_pointer is not None:
        name = function_pointer.group(1)
    else:
        ordinary_field = re.search(
            r"([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*;\s*$",
            declaration,
        )
        if ordinary_field is None:
            raise AssertionError(f"{struct_name}: cannot identify field name in {declaration!r}")
        name = ordinary_field.group(1)

    return declaration, name


def enum_value_comment(body: str, position: int) -> str:
    """Return the Doxygen block directly preceding an enum value."""
    prefix = body[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""

    start = prefix.rfind("/**")
    return prefix[start:] if start >= 0 else ""


class PublicAbiAggregateDocumentationTests(unittest.TestCase):
    def test_every_public_struct_and_field_has_a_brief(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        structs = list(STRUCT_RE.finditer(source))
        self.assertTrue(structs, "No public KUA struct declarations were found")
        seen_names: set[str] = set()

        for struct in structs:
            name = struct.group("name")
            body = struct.group("body")
            with self.subTest(struct=name):
                self.assertNotIn(name, seen_names, "Duplicate public struct name")
                seen_names.add(name)

                type_comment = preceding_doxygen_comment(source, struct.start())
                self.assertRegex(type_comment, r"@brief\b", "Public struct has no Doxygen brief")

                field_comments = list(DOXYGEN_RE.finditer(body))
                uncommented_body = re.sub(r"/\*[\s\S]*?\*/|//[^\n]*", "", body)
                declared_field_count = uncommented_body.count(";")
                self.assertEqual(
                    len(field_comments),
                    declared_field_count,
                    "Every public struct field must have exactly one Doxygen block",
                )

                field_names: set[str] = set()
                for comment in field_comments:
                    self.assertRegex(comment.group("doc"), r"@brief\b", "Field has no Doxygen brief")
                    _, field_name = following_field_declaration(body, comment.end(), name)
                    self.assertNotIn(field_name, field_names, "Duplicate field documentation")
                    field_names.add(field_name)

    def test_every_public_enum_and_value_has_a_brief(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        enums = list(ENUM_RE.finditer(source))
        self.assertTrue(enums, "No public KUA enum declarations were found")
        seen_names: set[str] = set()

        for enum in enums:
            name = enum.group("name")
            body = enum.group("body")
            with self.subTest(enum=name):
                self.assertNotIn(name, seen_names, "Duplicate public enum name")
                seen_names.add(name)

                type_comment = preceding_doxygen_comment(source, enum.start())
                self.assertRegex(type_comment, r"@brief\b", "Public enum has no Doxygen brief")

                values = list(ENUM_VALUE_RE.finditer(body))
                self.assertTrue(values, "Public enum has no values")
                value_names: set[str] = set()
                for value in values:
                    value_name = value.group("name")
                    self.assertNotIn(value_name, value_names, "Duplicate enum value")
                    value_names.add(value_name)
                    comment = enum_value_comment(body, value.start())
                    self.assertRegex(
                        comment,
                        r"@brief\b",
                        f"{name}::{value_name} has no directly attached Doxygen brief",
                    )


if __name__ == "__main__":
    unittest.main()
