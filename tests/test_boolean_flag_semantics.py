from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
REFERENCE = ROOT / "docs" / "api" / "reference.md"


def function_comment(header: str, field: str) -> str:
    declaration = re.search(
        rf"\\(\\*{re.escape(field)}\\)\\s*\\((.*?)\\);",
        header,
        re.DOTALL,
    )
    if declaration is None:
        raise AssertionError(f"Missing public function-pointer declaration: {field}")

    prefix = header[: declaration.start()]
    comment_end = prefix.rfind("*/")
    comment_start = prefix.rfind("/**", 0, comment_end)
    if comment_start < 0 or prefix[comment_end + 2 :].strip():
        raise AssertionError(f"Missing Doxygen comment attached to {field}")
    return prefix[comment_start : comment_end + 2]


def implementation_body(source: str, function: str) -> str:
    declaration = re.search(
        rf"\\bint32_t\\s+{re.escape(function)}\\s*\\([^)]*\\)\\s*\\{{",
        source,
    )
    if declaration is None:
        raise AssertionError(f"Missing implementation for {function}")

    opening = source.find("{", declaration.start())
    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening + 1 : index]
    raise AssertionError(f"Unterminated implementation body for {function}")


class BooleanFlagSemanticsTests(unittest.TestCase):
    def test_public_boolean_parameters_match_the_native_wx_mapping(self) -> None:
        header = HEADER.read_text(encoding="utf-8")
        reference = REFERENCE.read_text(encoding="utf-8")

        contracts = (
            (
                "ui_window_show",
                "window_api.cpp",
                "window->Show(show != 0)",
                "show",
                ("zero hides the window", "any nonzero value shows it"),
                "show == 0",
            ),
            (
                "ui_check_box_set_value",
                "window_api.cpp",
                "control->SetValue(checked != 0)",
                "checked",
                ("zero clears the checked state", "any nonzero value sets it checked"),
                "checked == 0",
            ),
            (
                "ui_window_enable",
                "window_api.cpp",
                "window->Enable(enabled != 0)",
                "enabled",
                ("zero disables the window", "any nonzero value enables it"),
                "enabled == 0",
            ),
            (
                "ui_menu_enable",
                "menu_api.cpp",
                "menu->Enable(id, enabled != 0)",
                "enabled",
                ("zero disables the menu item", "any nonzero value enables it"),
                "enabled == 0",
            ),
            (
                "ui_menu_check",
                "menu_api.cpp",
                "menu->Check(id, checked != 0)",
                "checked",
                ("zero clears the menu item's checked state", "any nonzero value sets it checked"),
                "checked == 0",
            ),
            (
                "ui_aui_pane_show",
                "aui_api.cpp",
                "Show(shown != 0)",
                "shown",
                ("zero hides the pane", "any nonzero value shows it"),
                "shown == 0",
            ),
            (
                "ui_aui_load_perspective",
                "aui_api.cpp",
                "LoadPerspective(wxString::FromUTF8(perspective), update != 0)",
                "update",
                ("zero passes `false`", "any nonzero value passes `true`"),
                "update == 0",
            ),
        )

        for field, source_name, native_call, parameter, doc_phrases, reference_phrase in contracts:
            with self.subTest(operation=field):
                comment = function_comment(header, field)
                normalized_comment = " ".join(comment.lower().replace("*", " ").split())
                source_path = ROOT / "src" / source_name
                body = implementation_body(source_path.read_text(encoding="utf-8"), field)
                reference_rows = [
                    line
                    for line in reference.splitlines()
                    if f"host->" in line and f"->{field}`" in line
                ]

                self.assertIn(f"@param {parameter}", normalized_comment)
                for phrase in doc_phrases:
                    self.assertIn(phrase, normalized_comment)
                self.assertIn(f"`{parameter} != 0`", normalized_comment)
                self.assertNotIn("unless this operation documents a stricter convention", normalized_comment)
                self.assertIn(native_call, body)
                self.assertTrue(reference_rows, f"Missing API reference row for {field}")
                self.assertTrue(
                    any(reference_phrase in line for line in reference_rows),
                    f"Reference does not describe the {parameter} mapping for {field}",
                )

        pane_show_comment = function_comment(header, "ui_aui_pane_show").lower()
        self.assertIn("`ui_aui_update`", pane_show_comment)
        pane_show_rows = [
            line for line in reference.splitlines()
            if "host->docking->ui_aui_pane_show" in line
        ]
        self.assertTrue(any("ui_aui_update" in line for line in pane_show_rows))


if __name__ == "__main__":
    unittest.main()
