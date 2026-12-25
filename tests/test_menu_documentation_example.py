from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE = ROOT / "examples" / "c" / "selection-framing" / "selection_framing.c"
README = ROOT / "examples" / "c" / "selection-framing" / "README.md"
CMAKE = ROOT / "examples" / "c" / "CMakeLists.txt"
EXAMPLE_PATH = "examples/c/selection-framing/selection_framing.c"

DOCUMENTED_MENU_OPERATIONS = (
    "ui_menu_insert",
    "ui_menu_insert_separator",
    "ui_menu_append_separator",
    "ui_menu_enable",
    "ui_menu_check",
    "ui_menu_is_enabled",
    "ui_menu_is_checked",
    "ui_menu_set_label",
    "ui_menu_get_label",
    "ui_menu_append_submenu",
    "ui_menu_bar_set_label",
    "ui_menu_bar_get_label",
)


def preceding_doxygen_comment(source: str, position: int) -> str:
    prefix = source[:position]
    close = prefix.rfind("*/")
    start = prefix.rfind("/**", 0, close)
    if start < 0 or close < start:
        return ""
    return prefix[start : close + 2]


class MenuDocumentationExampleTests(unittest.TestCase):
    def test_documented_menu_operations_are_called_by_the_buildable_example(self) -> None:
        header = HEADER.read_text(encoding="utf-8")
        example = EXAMPLE.read_text(encoding="utf-8")
        cmake = CMAKE.read_text(encoding="utf-8")

        self.assertIn("add_subdirectory(selection-framing)", cmake)
        self.assertTrue(README.is_file())

        for operation in DOCUMENTED_MENU_OPERATIONS:
            declaration = re.search(r"\\(\\s*\\*" + re.escape(operation) + r"\\s*\\)", header)
            self.assertIsNotNone(declaration, f"Missing menu operation declaration: {operation}")
            comment = preceding_doxygen_comment(header, declaration.start())
            with self.subTest(operation=operation):
                self.assertIn(f"@example {EXAMPLE_PATH}", comment)
                self.assertRegex(example, rf"\\b{re.escape(operation)}\\s*\\(")

    def test_readme_describes_the_additional_menu_contracts(self) -> None:
        readme = README.read_text(encoding="utf-8")
        for phrase in (
            "indexed item insertion",
            "check/enable state",
            "bounded label read-back",
            "separators",
            "owned submenu",
            "menu-bar title",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, readme)


if __name__ == "__main__":
    unittest.main()
