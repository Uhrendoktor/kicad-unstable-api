from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "window_client.hpp"


class WindowClientDocumentationTests(unittest.TestCase):
    def _doxygen_comment_before(self, source: str, declaration: str) -> str:
        offset = source.index(declaration)
        comment_start = source.rfind("/**", 0, offset)
        self.assertGreaterEqual(comment_start, 0, f"{declaration} needs a Doxygen comment")
        comment_end = source.find("*/", comment_start)
        self.assertGreater(comment_end, comment_start)
        between = source[comment_end + 2:offset].replace("[[nodiscard]]", "")
        self.assertEqual(between.strip(), "")
        return source[comment_start:comment_end + 2]

    def test_control_methods_have_parameter_and_status_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        declarations = (
            "window_operation_result enable(",
            "window_operation_result raise(",
            "window_operation_result set_focus(",
            "window_operation_result set_size(",
            "window_operation_result set_position(",
        )
        abi_members = {
            "window_operation_result enable(": "ui_window_enable",
            "window_operation_result raise(": "ui_window_raise",
            "window_operation_result set_focus(": "ui_window_set_focus",
            "window_operation_result set_size(": "ui_window_set_size",
            "window_operation_result set_position(": "ui_window_set_position",
            "window_operation_result get_size(": "ui_window_get_size",
            "window_operation_result get_position(": "ui_window_get_position",
        }
        for declaration, member in abi_members.items():
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("@brief", comment, declaration)
            self.assertIn("@param window ", comment, declaration)
            self.assertIn("@return", comment, declaration)
            self.assertIn("GUI-thread", comment, declaration)
            self.assertIn(f"@see KUA_WindowsApi::{member}", comment, declaration)

        enable = self._doxygen_comment_before(source, "window_operation_result enable(")
        self.assertIn("@param enabled ", enable)
        size = self._doxygen_comment_before(source, "window_operation_result set_size(")
        self.assertIn("@param width ", size)
        self.assertIn("@param height ", size)
        position = self._doxygen_comment_before(source, "window_operation_result set_position(")
        self.assertIn("@param x ", position)
        self.assertIn("@param y ", position)
        self.assertIn("1/-1", size)
        self.assertIn("1/-1", position)

        get_size = self._doxygen_comment_before(source, "window_operation_result get_size(")
        self.assertIn("@param width ", get_size)
        self.assertIn("@param height ", get_size)
        self.assertIn("overlapping output", get_size.casefold())
        self.assertIn("unchanged on error", get_size)
        get_position = self._doxygen_comment_before(source, "window_operation_result get_position(")
        self.assertIn("@param x ", get_position)
        self.assertIn("@param y ", get_position)
        self.assertIn("overlapping output", get_position.casefold())
        self.assertIn("unchanged on error", get_position)

    def test_text_control_and_checkbox_methods_preserve_native_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        abi_members = {
            "window_operation_result set_text_control_value(": "ui_text_ctrl_set_value",
            "window_operation_result get_text_control_value(": "ui_text_ctrl_get_value",
            "window_operation_result set_check_box_value(": "ui_check_box_set_value",
            "std::optional<bool> check_box_value(": "ui_check_box_get_value",
        }
        for declaration, member in abi_members.items():
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("@brief", comment, declaration)
            self.assertIn("@return", comment, declaration)
            self.assertIn("GUI-thread", comment, declaration)
            self.assertIn(f"@see KUA_WindowsApi::{member}", comment, declaration)

        set_text = self._doxygen_comment_before(source, "window_operation_result set_text_control_value(")
        self.assertIn("@param text_ctrl ", set_text)
        self.assertIn("@param value ", set_text)
        self.assertIn("1/-1", set_text)

        get_text = self._doxygen_comment_before(source, "window_operation_result get_text_control_value(")
        self.assertIn("@param text_ctrl ", get_text)
        self.assertIn("@param buffer ", get_text)
        self.assertIn("@param capacity ", get_text)
        self.assertIn("possibly truncated", get_text)
        self.assertIn("does not provide a length-query form", get_text)
        self.assertIn("1/-1", get_text)

        set_check_box = self._doxygen_comment_before(source, "window_operation_result set_check_box_value(")
        self.assertIn("@param check_box ", set_check_box)
        self.assertIn("@param checked ", set_check_box)
        self.assertIn("1/-1", set_check_box)

        check_box = self._doxygen_comment_before(source, "std::optional<bool> check_box_value(")
        normalized_check_box = check_box.casefold()
        self.assertIn("@param check_box ", check_box)
        self.assertIn("std::nullopt", check_box)
        self.assertIn("true or false when the host returns 1 or 0 respectively", normalized_check_box)


if __name__ == "__main__":
    unittest.main()
