from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "menu_client.hpp"


class MenuClientDocumentationTests(unittest.TestCase):
    def _doxygen_comment_before(self, source: str, declaration: str) -> str:
        offset = source.index(declaration)
        comment_start = source.rfind("/**", 0, offset)
        self.assertGreaterEqual(comment_start, 0, f"{declaration} needs a Doxygen comment")
        comment_end = source.find("*/", comment_start)
        self.assertGreater(comment_end, comment_start)
        between = source[comment_end + 2:offset].replace("[[nodiscard]]", "")
        self.assertEqual(between.strip(), "")
        return source[comment_start:comment_end + 2]

    def test_item_methods_have_doxygen_parameter_and_abi_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        abi_members = {
            "std::optional<std::uint32_t> item_count(": "ui_menu_get_item_count",
            "menu_operation_result append_separator(": "ui_menu_append_separator",
            "menu_operation_result insert_item(": "ui_menu_insert",
            "menu_operation_result insert_separator(": "ui_menu_insert_separator",
            "menu_operation_result enable_item(": "ui_menu_enable",
            "menu_operation_result check_item(": "ui_menu_check",
            "std::optional<bool> item_enabled(": "ui_menu_is_enabled",
            "std::optional<bool> item_checked(": "ui_menu_is_checked",
            "menu_operation_result set_item_label(": "ui_menu_set_label",
            "menu_operation_result get_item_label(": "ui_menu_get_label",
        }
        for declaration, member in abi_members.items():
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("@brief", comment, declaration)
            self.assertIn("@param menu ", comment, declaration)
            self.assertIn("@return", comment, declaration)
            self.assertIn(f"@see KUA_MenusApi::{member}", comment, declaration)

    def test_strict_and_tristate_result_contracts_are_explicit(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        strict = (
            "menu_operation_result enable_item(",
            "menu_operation_result set_item_label(",
            "menu_operation_result get_item_label(",
        )
        for declaration in strict:
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("1/-1", comment, declaration)

        checked = self._doxygen_comment_before(source, "menu_operation_result check_item(")
        self.assertIn("not_applied", checked)
        self.assertIn("error", checked)
        for declaration, positive, negative in (
            ("std::optional<bool> item_enabled(", "true when enabled", "false when disabled"),
            ("std::optional<bool> item_checked(", "true when checked", "false when unchecked"),
        ):
            comment = self._doxygen_comment_before(source, declaration)
            normalized = comment.casefold()
            self.assertIn("std::nullopt", comment)
            self.assertIn(positive, normalized)
            self.assertIn(negative, normalized)

    def test_label_output_buffer_is_caller_owned_and_truncated(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        page = source.split("@page kua_cpp_menu_client", 1)[1]
        self.assertIn("caller-owned", page)
        self.assertIn("truncates to fit", page)
        self.assertIn("do not provide a length-query form", page)

        label = self._doxygen_comment_before(source, "menu_operation_result get_item_label(")
        self.assertIn("@param buffer ", label)
        self.assertIn("@param capacity ", label)
        self.assertIn("truncated", label)
        self.assertIn("Caller-owned", label)
        self.assertIn("length-query form", label)


if __name__ == "__main__":
    unittest.main()
