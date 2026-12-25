"""Keep public C ABI type, field, enum-value and macro comments complete."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"

STRUCT_RE = re.compile(
    r"typedef struct (?P<name>[A-Za-z_]\\w*)\\s*\\{(?P<body>[\\s\\S]*?)\\}\\s*[A-Za-z_]\\w*\\s*;"
)
# Function-pointer members are covered by test_api_documentation.py. This
# matcher inventories only fixed-layout data fields, including pointer and
# fixed-array fields.
DATA_FIELD_RE = re.compile(
    r"(?m)^[ \\t]*(?:const[ \\t]+)?[A-Za-z_]\\w*(?:[ \\t]*\\*)?[ \\t]+"
    r"(?P<name>[A-Za-z_]\\w*)[ \\t]*(?:\\[[^\\]]+\\])?[ \\t]*;[ \\t]*$"
)
NAMED_ENUM_RE = re.compile(
    r"typedef enum (?P<name>[A-Za-z_]\\w*)\\s*\\{(?P<body>[\\s\\S]*?)\\}\\s*[A-Za-z_]\\w*\\s*;"
)
ANONYMOUS_ENUM_RE = re.compile(
    r"(?m)^[ \\t]*enum[ \\t]*\\r?\\n?[ \\t]*\\{(?P<body>[\\s\\S]*?)\\}"
)
ENUM_VALUE_RE = re.compile(
    r"(?m)^[ \\t]*(?P<name>KUA_[A-Z0-9_]+)[ \\t]*(?:=[^,\\n]+)?[ \\t]*,?[ \\t]*$"
)


def preceding_doxygen_comment(source: str, position: int) -> str:
    """Return the Doxygen block immediately preceding a declaration."""
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    comment_start = prefix.rfind("/**")
    return prefix[comment_start:] if comment_start >= 0 else ""


def named_structs(source: str):
    return list(STRUCT_RE.finditer(source))


def named_enums(source: str):
    return list(NAMED_ENUM_RE.finditer(source))


def enum_values(source: str, body_start: int, body: str) -> list[tuple[str, int]]:
    return [
        (match.group("name"), body_start + match.start())
        for match in ENUM_VALUE_RE.finditer(body)
    ]


class PublicAbiTypeDocumentationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.source = HEADER.read_text(encoding="utf-8")

    def test_every_public_struct_and_data_field_has_a_brief(self) -> None:
        structures = named_structs(self.source)
        self.assertEqual(
            len(structures),
            16,
            "Update the public-structure inventory when the fixed ABI gains a struct.",
        )

        missing_types: list[str] = []
        missing_fields: list[str] = []
        data_field_count = 0

        for structure in structures:
            name = structure.group("name")
            type_comment = preceding_doxygen_comment(self.source, structure.start())
            if "@brief" not in type_comment:
                missing_types.append(name)

            body = structure.group("body")
            body_start = structure.start("body")
            for field in DATA_FIELD_RE.finditer(body):
                data_field_count += 1
                field_comment = preceding_doxygen_comment(
                    self.source, body_start + field.start()
                )
                if "@brief" not in field_comment:
                    missing_fields.append(f"{name}.{field.group('name')}")

        self.assertEqual(data_field_count, 94, "Update the data-field inventory when the ABI changes.")
        self.assertEqual([], missing_types, f"Public structures without @brief: {missing_types}")
        self.assertEqual([], missing_fields, f"Public data fields without @brief: {missing_fields}")

    def test_every_named_and_anonymous_enum_value_has_a_brief(self) -> None:
        enums = named_enums(self.source)
        self.assertEqual(
            len(enums),
            16,
            "Update the named-enum inventory when the public ABI changes.",
        )

        missing_types: list[str] = []
        missing_values: list[str] = []
        named_value_count = 0

        for enum in enums:
            name = enum.group("name")
            if "@brief" not in preceding_doxygen_comment(self.source, enum.start()):
                missing_types.append(name)

            body = enum.group("body")
            body_start = enum.start("body")
            values = enum_values(self.source, body_start, body)
            named_value_count += len(values)
            for value, position in values:
                if "@brief" not in preceding_doxygen_comment(self.source, position):
                    missing_values.append(f"{name}.{value}")

        self.assertEqual(named_value_count, 80, "Update the named-enumerator inventory when the ABI changes.")

        anonymous_enums = list(ANONYMOUS_ENUM_RE.finditer(self.source))
        self.assertEqual(
            len(anonymous_enums),
            1,
            "Update the anonymous-enum inventory when the public ABI changes.",
        )
        anonymous_value_count = 0
        for index, enum in enumerate(anonymous_enums, start=1):
            if "@brief" not in preceding_doxygen_comment(self.source, enum.start()):
                missing_types.append(f"anonymous enum {index}")

            body = enum.group("body")
            body_start = enum.start("body")
            values = enum_values(self.source, body_start, body)
            anonymous_value_count += len(values)
            for value, position in values:
                if "@brief" not in preceding_doxygen_comment(self.source, position):
                    missing_values.append(f"anonymous enum {index}.{value}")

        self.assertEqual(anonymous_value_count, 18, "Update the anonymous-enumerator inventory when the ABI changes.")
        self.assertEqual([], missing_types, f"Public enums without @brief: {missing_types}")
        self.assertEqual([], missing_values, f"Public enum values without @brief: {missing_values}")

    def test_public_abi_macros_have_brief_documentation(self) -> None:
        abi_macro = re.search(
            r"(?m)^#define KUA_EXTENSION_ABI_V1\\b",
            self.source,
        )
        self.assertIsNotNone(abi_macro)
        self.assertIn("@brief", preceding_doxygen_comment(self.source, abi_macro.start()))

        # KUA_EXTENSION_EXPORT is a platform-conditional macro. Its Doxygen
        # comment belongs to the conditional definition block rather than
        # either platform-specific #define line.
        export_block = re.search(
            r"/\\*\\*\\s*@brief Export-visibility annotation required on the "
            r"KUA_GetExtension module entry point\\.\\s*\\*/\\s*"
            r"#if defined\\(_WIN32\\)\\s*#\\s*define KUA_EXTENSION_EXPORT "
            r"__declspec\\(dllexport\\)\\s*#else\\s*"
            r"#\\s*define KUA_EXTENSION_EXPORT "
            r"__attribute__\\(\\(visibility\\(\\"default\\"\\)\\)\\)",
            self.source,
        )
        self.assertIsNotNone(export_block, "KUA_EXTENSION_EXPORT must retain its public Doxygen contract.")


if __name__ == "__main__":
    unittest.main()
