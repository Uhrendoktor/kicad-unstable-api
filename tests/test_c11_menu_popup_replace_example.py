"""Contract checks for the C11 menu replace and popup example."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE = ROOT / "examples" / "c" / "menu-popup-replace" / "menu_popup_replace.c"
README = ROOT / "examples" / "c" / "menu-popup-replace" / "README.md"
CMAKE = ROOT / "examples" / "c" / "menu-popup-replace" / "CMakeLists.txt"
CMAKE_ROOT = ROOT / "examples" / "c" / "CMakeLists.txt"
EXAMPLE_LINK = "examples/c/menu-popup-replace/menu_popup_replace.c"


def preceding_doxygen_comment(source: str, position: int) -> str:
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    start = prefix.rfind("/**")
    return prefix[start:] if start >= 0 else ""


def normalized_comment(comment: str) -> str:
    return " ".join(line.strip().removeprefix("*").strip() for line in comment.splitlines())


class C11MenuPopupReplaceExampleTests(unittest.TestCase):
    def test_menu_operations_link_to_the_buildable_example(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        table_match = re.search(
            r"typedef struct KUA_MenusApi\s*\{([\s\S]*?)\}\s*KUA_MenusApi\s*;",
            source,
        )
        self.assertIsNotNone(table_match, "KUA_MenusApi must be present in the public C ABI.")
        table = table_match.group(1)

        for name in ("ui_menu_bar_replace", "ui_menu_popup"):
            with self.subTest(operation=name):
                operation = re.search(
                    rf"int32_t\s*\(\s*\*{name}\s*\)\s*\(",
                    table,
                )
                self.assertIsNotNone(operation, f"{name} must remain a capability-table operation.")
                comment = normalized_comment(preceding_doxygen_comment(table, operation.start()))
                self.assertIn(EXAMPLE_LINK, comment, f"{name} must link to the menu example.")

    def test_example_replaces_only_its_disposable_menu_and_tracks_ownership(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        self.assertIn("ui_menu_bar_append", source)
        self.assertIn("ui_menu_bar_replace", source)
        self.assertIn("&displaced_menu", source)
        self.assertIn("watch->detached_menu", source)
        self.assertIn("destroy_detached_menu", source)
        self.assertIn("watch->menu_attached = 1", source)
        self.assertIn("ui_menu_bar_remove", source)
        self.assertIn("ui_menu_destroy", source)
        self.assertIn("ui_menu_bar_get_menu_count", source)
        self.assertIn("ui_menu_bar_get_menu", source)

    def test_popup_uses_a_detached_menu_and_borrowed_editor_root(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        self.assertIn("ui_menu_create(watch->editor_frame)", source)
        self.assertIn("ui_menu_popup(watch->editor_frame, popup_menu, -1, -1)", source)
        self.assertIn("ui_menu_destroy(popup_menu)", source)
        self.assertIn("ui_menu_bind", source)
        self.assertIn("window_observer = g_host->windows->ui_window_observe", source)
        self.assertIn("watch->detached_menu = replacement_menu", source)
        self.assertIn("show_popup_menu", source)

    def test_failure_and_lifecycle_cleanup_are_documented(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        readme = README.read_text(encoding="utf-8")
        self.assertIn("if (!stop_watch(watch))", source)
        self.assertIn("KUA_UI_WINDOW_DESTROYING", source)
        self.assertIn("on_editor_reset", source)
        for phrase in (
            "ui_menu_bar_replace",
            "ui_menu_popup",
            "temporary menu",
            "detached handle",
            "borrowed editor root handle",
            "does not replace a built-in KiCad menu",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, readme)

    def test_example_is_registered_in_both_cmake_and_example_index(self) -> None:
        self.assertIn("add_subdirectory(menu-popup-replace)", CMAKE_ROOT.read_text(encoding="utf-8"))
        self.assertIn("kua_menu_popup_replace", CMAKE.read_text(encoding="utf-8"))
        index = (ROOT / "examples" / "README.md").read_text(encoding="utf-8")
        self.assertIn("menu-popup-replace/README.md", index)


if __name__ == "__main__":
    unittest.main()
