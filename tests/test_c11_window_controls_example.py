"""Contract checks for the C11 native window-controls example."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE_DIR = ROOT / "examples" / "c" / "window-controls"
EXAMPLE = EXAMPLE_DIR / "window_controls.c"
EXAMPLE_CMAKE = EXAMPLE_DIR / "CMakeLists.txt"
EXAMPLE_MANIFEST = EXAMPLE_DIR / "kua-plugin.toml"
EXAMPLES_CMAKE = ROOT / "examples" / "c" / "CMakeLists.txt"
EXAMPLES_README = ROOT / "examples" / "README.md"

WINDOW_OPERATIONS = (
    "ui_window_create",
    "ui_window_destroy",
    "ui_window_show",
    "ui_window_set_text",
    "ui_text_ctrl_set_value",
    "ui_text_ctrl_get_value",
    "ui_check_box_set_value",
    "ui_check_box_get_value",
    "ui_choice_append",
    "ui_choice_clear",
    "ui_choice_get_count",
    "ui_choice_set_selection",
    "ui_choice_get_selection",
    "ui_choice_get_string_selection",
    "ui_window_enable",
    "ui_window_raise",
    "ui_window_set_focus",
    "ui_window_set_size",
    "ui_window_get_size",
    "ui_window_set_position",
    "ui_window_get_position",
)

EXAMPLE_LINK = "examples/c/window-controls/window_controls.c"


def preceding_doxygen_comment(source: str, position: int) -> str:
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    start = prefix.rfind("/**")
    return prefix[start:] if start >= 0 else ""


def normalized_comment(comment: str) -> str:
    return " ".join(line.strip().removeprefix("*").strip() for line in comment.splitlines())


class C11WindowControlsExampleTests(unittest.TestCase):
    def test_each_demonstrated_windows_operation_links_to_the_example(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        table_match = re.search(
            r"typedef struct KUA_WindowsApi\s*\{([\s\S]*?)\}\s*KUA_WindowsApi\s*;",
            source,
        )
        self.assertIsNotNone(table_match, "KUA_WindowsApi must be present in the public C ABI.")
        table = table_match.group(1)

        for name in WINDOW_OPERATIONS:
            with self.subTest(operation=name):
                operation = re.search(
                    rf"(?:uint64_t|int32_t)\s*\(\s*\*{re.escape(name)}\s*\)\s*\(",
                    table,
                )
                self.assertIsNotNone(operation, f"{name} must remain a capability-table operation.")
                comment = normalized_comment(preceding_doxygen_comment(table, operation.start()))
                self.assertIn(EXAMPLE_LINK, comment, f"{name} must link to the buildable window-controls sample.")

    def test_example_calls_every_documented_windows_operation(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        for name in WINDOW_OPERATIONS:
            with self.subTest(operation=name):
                self.assertRegex(source, rf"(?:api|g_state\.host->windows)->{re.escape(name)}\s*\(")

    def test_example_build_manifest_and_index_are_wired(self) -> None:
        cmake = EXAMPLES_CMAKE.read_text(encoding="utf-8")
        example_cmake = EXAMPLE_CMAKE.read_text(encoding="utf-8")
        manifest = EXAMPLE_MANIFEST.read_text(encoding="utf-8")
        readme = EXAMPLES_README.read_text(encoding="utf-8")

        self.assertIn("add_subdirectory(window-controls)", cmake)
        self.assertIn("kua_add_extension(kua_window_controls_example", example_cmake)
        self.assertIn("SOURCES window_controls.c", example_cmake)
        self.assertIn('extension-id = "org.kicad-unstable-api.window-controls-example"', manifest)
        self.assertIn("[Native window controls](c/window-controls/README.md)", readme)
        subprojects = re.findall(r"^add_subdirectory\\(([^)]+)\\)", cmake, re.MULTILINE)
        self.assertEqual(len(subprojects), len(re.findall(r"\\| \\[[^\\]]+\\]\\(c/[^)]+/README\\.md\\) \\|", readme)))
        self.assertIn(f"all {len(subprojects)} C11 example subprojects", readme)
        self.assertIn(f"the {len(subprojects)} focused examples", readme)
        for subproject in subprojects:
            self.assertIn(f"(c/{subproject}/README.md)", readme)
        self.assertTrue((EXAMPLE_DIR / "README.md").is_file())


if __name__ == "__main__":
    unittest.main()
