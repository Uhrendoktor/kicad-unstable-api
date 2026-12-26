from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from tools.validate_public_api_docs import (
    ApiDocumentationError,
    _strip_comments_preserving_lines,
    _validate_conditional_macro_inventory,
    validate_public_c_declaration_docs,
)

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "validate_public_api_docs.py"


class PublicApiDocumentationContractTests(unittest.TestCase):
    def test_parser_input_strips_comments_without_changing_lines_or_literals(self) -> None:
        source = (
            'const char* url = "https://example.invalid/path";\n'
            '/* first line\n second line */ int value; // trailing comment\n'
            "char quote = '/';\n"
        )
        parsed = _strip_comments_preserving_lines(source)

        self.assertEqual(source.count("\n"), parsed.count("\n"))
        self.assertIn('"https://example.invalid/path"', parsed)
        self.assertIn("char quote = '/';", parsed)
        self.assertNotIn("first line", parsed)
        self.assertNotIn("trailing comment", parsed)

    def test_public_capability_documentation_is_derived_from_header_comments(self) -> None:
        result = subprocess.run(
            [sys.executable, str(SCRIPT), "--root", str(ROOT)],
            capture_output=True,
            text=True,
            check=False,
            timeout=30,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("188 capability operations across 8 tables", result.stdout)
        self.assertIn("from public header comments", result.stdout)

    def test_generated_api_site_does_not_consume_markdown_pages(self) -> None:
        doxyfile = (ROOT / "docs" / "Doxyfile").read_text(encoding="utf-8")
        input_section = doxyfile.split("INPUT", 1)[1].split("INPUT_ENCODING", 1)[0]

        self.assertIn("include/kicad_unstable_api", input_section)
        self.assertNotIn(".md", input_section)
        self.assertNotIn("docs/", input_section)
        self.assertNotIn("USE_MDFILE_AS_MAINPAGE", doxyfile)
        self.assertNotIn("*.md", doxyfile)

    def test_public_c_type_enum_callback_and_macro_inventories_are_documented(self) -> None:
        inventory = validate_public_c_declaration_docs(ROOT)
        self.assertEqual(
            inventory,
            {
                "structs": 16,
                "data_fields": 94,
                "named_enums": 16,
                "anonymous_enums": 1,
                "enum_values": 98,
                "callback_typedefs": 7,
                "lifecycle_callbacks": 4,
                "plugin_macros": 2,
                "abi_macros": 1,
                "conditional_export_macros": 1,
            },
        )

    def test_conditional_export_macro_uses_one_documented_windows_else_pair(self) -> None:
        source = """\\
/** @brief Export annotation for a native extension entry point. */
#if defined(_WIN32)
#  define KUA_EXTENSION_EXPORT __declspec(dllexport)
#else
#  define KUA_EXTENSION_EXPORT __attribute__((visibility("default")))
#endif
"""
        with tempfile.TemporaryDirectory(prefix="kua-export-macro-") as temporary:
            header = Path(temporary) / "extension_api.h"
            header.write_text(source, encoding="utf-8")
            self.assertEqual(
                _validate_conditional_macro_inventory(
                    header, {"KUA_EXTENSION_EXPORT"}, Path(temporary)
                ),
                1,
            )

    def test_conditional_export_macro_rejects_a_missing_platform_branch(self) -> None:
        source = """\\
/** @brief Export annotation for a native extension entry point. */
#if defined(_WIN32)
#  define KUA_EXTENSION_EXPORT __declspec(dllexport)
#else
#endif
"""
        with tempfile.TemporaryDirectory(prefix="kua-export-macro-invalid-") as temporary:
            header = Path(temporary) / "extension_api.h"
            header.write_text(source, encoding="utf-8")
            with self.assertRaisesRegex(ApiDocumentationError, "exactly two platform-conditional definitions"):
                _validate_conditional_macro_inventory(
                    header, {"KUA_EXTENSION_EXPORT"}, Path(temporary)
                )

    def test_conditional_export_macro_rejects_an_import_annotation_on_windows(self) -> None:
        source = """\\
/** @brief Export annotation for a native extension entry point. */
#if defined(_WIN32)
#  define KUA_EXTENSION_EXPORT __declspec(dllimport)
#else
#  define KUA_EXTENSION_EXPORT __attribute__((visibility("default")))
#endif
"""
        with tempfile.TemporaryDirectory(prefix="kua-export-macro-windows-invalid-") as temporary:
            header = Path(temporary) / "extension_api.h"
            header.write_text(source, encoding="utf-8")
            with self.assertRaisesRegex(ApiDocumentationError, "replacement values do not match"):
                _validate_conditional_macro_inventory(
                    header, {"KUA_EXTENSION_EXPORT"}, Path(temporary)
                )

    def test_conditional_export_macro_rejects_swapped_platform_replacements(self) -> None:
        source = """\\
/** @brief Export annotation for a native extension entry point. */
#if defined(_WIN32)
#  define KUA_EXTENSION_EXPORT __attribute__((visibility("default")))
#else
#  define KUA_EXTENSION_EXPORT __declspec(dllexport)
#endif
"""
        with tempfile.TemporaryDirectory(prefix="kua-export-macro-swapped-") as temporary:
            header = Path(temporary) / "extension_api.h"
            header.write_text(source, encoding="utf-8")
            with self.assertRaisesRegex(ApiDocumentationError, "replacement values do not match"):
                _validate_conditional_macro_inventory(
                    header, {"KUA_EXTENSION_EXPORT"}, Path(temporary)
                )

    def test_conditional_export_macro_requires_comment_before_the_group(self) -> None:
        source = """\\
/* Not a Doxygen contract comment. */
#if defined(_WIN32)
#  define KUA_EXTENSION_EXPORT __declspec(dllexport)
#else
#  define KUA_EXTENSION_EXPORT __attribute__((visibility("default")))
#endif
"""
        with tempfile.TemporaryDirectory(prefix="kua-export-macro-undocumented-") as temporary:
            header = Path(temporary) / "extension_api.h"
            header.write_text(source, encoding="utf-8")
            with self.assertRaisesRegex(ApiDocumentationError, "immediately preceding Doxygen comment"):
                _validate_conditional_macro_inventory(
                    header, {"KUA_EXTENSION_EXPORT"}, Path(temporary)
                )


if __name__ == "__main__":
    unittest.main()
