"""Keep every public C++ SDK helper declaration tied to buildable usage evidence."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "kua.hpp"
API_HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE = ROOT / "examples" / "cpp" / "wx_panel_extension.cpp"
EXAMPLE_CMAKE = ROOT / "examples" / "cpp" / "CMakeLists.txt"
ROOT_CMAKE = ROOT / "CMakeLists.txt"
SDK_TEST = ROOT / "tests" / "native" / "test_kua_cpp_sdk.cpp"


def doxygen_comment_before(source: str, declaration_pattern: str) -> str:
    """Return the Doxygen block immediately preceding a public declaration."""
    declaration = re.search(declaration_pattern, source, re.MULTILINE)
    if declaration is None:
        raise AssertionError(f"Missing public C++ SDK declaration: {declaration_pattern}")

    prefix = source[: declaration.start()].rstrip()
    if not prefix.endswith("*/"):
        raise AssertionError(f"Declaration has no immediately preceding Doxygen block: {declaration_pattern}")

    comment_start = prefix.rfind("/**")
    if comment_start < 0:
        raise AssertionError(f"Declaration has no Doxygen opening marker: {declaration_pattern}")
    return prefix[comment_start:]


class CppSdkDocumentationTests(unittest.TestCase):
    def test_public_sdk_declarations_have_complete_doxygen_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        declarations = {
            "borrowed_wx_window type": (
                r"^[ \t]*class borrowed_wx_window final\b",
                [],
                False,
            ),
            "borrowed_wx_window constructor": (
                r"^[ \t]*borrowed_wx_window\(",
                ["host", "window_handle"],
                False,
            ),
            "borrowed_wx_window.get": (
                r"^[ \t]*\[\[nodiscard\]\]\s+wxWindow\*\s+get\(",
                [],
                True,
            ),
            "borrowed_wx_window.handle": (
                r"^[ \t]*\[\[nodiscard\]\]\s+std::uint64_t\s+handle\(",
                [],
                True,
            ),
            "borrowed_wx_window.operator bool": (
                r"^[ \t]*\[\[nodiscard\]\]\s+explicit\s+operator\s+bool\(",
                [],
                True,
            ),
            "editor_window": (
                r"^\[\[nodiscard\]\]\s+inline\s+borrowed_wx_window\s+editor_window\(",
                ["host", "context"],
                True,
            ),
        }

        for name, (pattern, expected_params, has_return) in declarations.items():
            with self.subTest(declaration=name):
                comment = doxygen_comment_before(source, pattern)
                self.assertIn("@brief", comment)
                self.assertIn("@example examples/cpp/wx_panel_extension.cpp", comment)
                self.assertEqual(
                    re.findall(r"@param\s+([A-Za-z_]\w*)", comment),
                    expected_params,
                )
                if has_return:
                    self.assertIn("@return", comment)

    def test_sdk_documented_examples_and_contract_test_are_built(self) -> None:
        self.assertTrue(EXAMPLE.is_file())
        self.assertTrue(SDK_TEST.is_file())

        example_source = EXAMPLE.read_text(encoding="utf-8")
        sdk_test = SDK_TEST.read_text(encoding="utf-8")
        example_cmake = EXAMPLE_CMAKE.read_text(encoding="utf-8")
        root_cmake = ROOT_CMAKE.read_text(encoding="utf-8")

        # The extension example demonstrates obtaining and resolving the native parent.
        self.assertRegex(example_source, r"kua::editor_window\s*\(")
        self.assertRegex(example_source, r"parent\.get\s*\(")
        self.assertIn("SOURCES wx_panel_extension.cpp", example_cmake)

        # The compiled SDK contract test covers direct construction, bool/handle
        # semantics, repeated resolution, null contexts and stale-handle behavior.
        for snippet in (
            "kua::borrowed_wx_window borrowed(",
            "borrowed.handle()",
            "!borrowed",
            "borrowed.get()",
            "kua::editor_window(&host, &context)",
            "empty_context.handle()",
            "no_host_window_api",
        ):
            with self.subTest(contract=snippet):
                self.assertIn(snippet, sdk_test)

        self.assertIn("add_executable(kua_cpp_sdk_test tests/native/test_kua_cpp_sdk.cpp)", root_cmake)
        self.assertIn("add_test(NAME cpp_sdk_borrowed_window COMMAND kua_cpp_sdk_test)", root_cmake)
        self.assertIn("add_subdirectory(examples/cpp)", root_cmake)
        self.assertIn("if(KUA_SMOKE_WITH_WX)", root_cmake)


    def test_cpp_example_demonstrates_editor_selection_symbol_and_window_handle_operations(self) -> None:
        api = API_HEADER.read_text(encoding="utf-8")
        example_source = EXAMPLE.read_text(encoding="utf-8")
        operations = {
            "KUA_EditorApi": (
                "ui_selection_set_item_selected",
                "ui_selection_clear",
                "ui_symbol_editor_open",
            ),
            "KUA_WindowsApi": ("ui_window_get_handle",),
        }

        for table_name, names in operations.items():
            table_match = re.search(
                rf"typedef struct {table_name}\s*\{{([\s\S]*?)\}}\s*{table_name}\s*;",
                api,
            )
            self.assertIsNotNone(table_match, f"Missing {table_name}")
            table = table_match.group(1)
            for name in names:
                with self.subTest(operation=name):
                    operation = re.search(
                        rf"\(\s*\*{re.escape(name)}\s*\)\s*\(",
                        table,
                    )
                    self.assertIsNotNone(operation, f"Missing capability operation: {name}")
                    prefix = table[: operation.start()].rstrip()
                    self.assertTrue(prefix.endswith("*/"), f"{name} must have an immediate Doxygen block")
                    comment_start = prefix.rfind("/**")
                    self.assertGreaterEqual(comment_start, 0)
                    self.assertIn(
                        "@example examples/cpp/wx_panel_extension.cpp",
                        prefix[comment_start:],
                    )

        for snippet in (
            "ui_window_get_handle(native_parent)",
            "ui_selection_set_item_selected(",
            "ui_selection_clear(",
            "ui_symbol_editor_open(",
            "selection_matches_snapshot(",
            "std::vector<bool> matched(items.size(), false)",
            "current.uuid == items[expected_index].uuid",
            "current.item_class == items[expected_index].item_class",
            "!matched[expected_index]",
            "restore_selection(",
            "ui_document_is_modified(",
            "parent_handle != context->editor_window",
        ):
            with self.subTest(contract=snippet):
                self.assertIn(snippet, example_source)

        self.assertIn("context->editor_kind == KUA_EDITOR_SCHEMATIC", example_source)
        self.assertIn("Round-trip current selection", example_source)
        self.assertIn("Open / focus Symbol Editor", example_source)


if __name__ == "__main__":
    unittest.main()
