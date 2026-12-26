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


if __name__ == "__main__":
    unittest.main()
