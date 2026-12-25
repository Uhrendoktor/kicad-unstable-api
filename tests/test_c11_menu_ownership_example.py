"""Contract checks for the C11 selection-framing menu ownership example."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE = ROOT / "examples" / "c" / "selection-framing" / "selection_framing.c"
README = ROOT / "examples" / "c" / "selection-framing" / "README.md"

MENU_OPERATIONS = ("ui_menu_delete", "ui_menu_bar_insert", "ui_menu_insert_submenu")
EXAMPLE_OPERATIONS = MENU_OPERATIONS + ("ui_menu_bar_append", "ui_menu_append_submenu")
EXAMPLE_LINK = "examples/c/selection-framing/selection_framing.c"


def preceding_doxygen_comment(source: str, position: int) -> str:
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    start = prefix.rfind("/**")
    return prefix[start:] if start >= 0 else ""


def normalized_comment(comment: str) -> str:
    return " ".join(line.strip().removeprefix("*").strip() for line in comment.splitlines())


class C11MenuOwnershipExampleTests(unittest.TestCase):
    def test_menu_operations_link_to_the_buildable_selection_example(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        table_match = re.search(
            r"typedef struct KUA_MenusApi\s*\{([\s\S]*?)\}\s*KUA_MenusApi\s*;",
            source,
        )
        self.assertIsNotNone(table_match, "KUA_MenusApi must be present in the public C ABI.")
        table = table_match.group(1)

        for name in MENU_OPERATIONS:
            with self.subTest(operation=name):
                operation = re.search(
                    rf"int32_t\s*\(\s*\*{re.escape(name)}\s*\)\s*\(",
                    table,
                )
                self.assertIsNotNone(operation, f"{name} must remain a capability-table operation.")
                comment = normalized_comment(preceding_doxygen_comment(table, operation.start()))
                self.assertIn(EXAMPLE_LINK, comment, f"{name} must link to the selection-framing sample.")

    def test_example_uses_both_append_and_indexed_ownership_paths(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        for name in EXAMPLE_OPERATIONS:
            with self.subTest(operation=name):
                self.assertIn(f"->{name}(", source)
        self.assertIn("ui_menu_get_item_count(watch->menu)", source)
        self.assertIn("ui_menu_bar_get_menu_count(menu_bar)", source)
        self.assertIn("int32_t append_probe_removed;", source)
        self.assertIn("append_probe_removed != 1", source)
        self.assertIn("ui_menu_destroy(append_probe_menu)", source)
        self.assertIn("!host->menus->ui_menu_delete", source)
        self.assertIn("!host->menus->ui_menu_bar_append", source)
        self.assertIn("!host->menus->ui_menu_bar_insert", source)
        self.assertIn("!host->menus->ui_menu_append_submenu", source)
        self.assertIn("!host->menus->ui_menu_insert_submenu", source)

    def test_example_readme_describes_the_ownership_round_trip(self) -> None:
        readme = README.read_text(encoding="utf-8")
        self.assertIn("temporary item deletion", readme)
        self.assertIn("owned submenu", readme)
        self.assertIn("indexed submenu insertion", readme)
        self.assertIn("indexed insertion without changing its visible order", readme)
        self.assertIn("menu-bar append ownership", readme)


    def test_temporary_menu_append_is_tracked_until_detached_and_destroyed(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        stop_watch = source[source.index("static void stop_watch"):source.index("static int add_menu_api_examples")]

        self.assertIn("uint64_t probe_menu;", source)
        self.assertIn("int probe_menu_attached;", source)
        self.assertIn("static int detach_and_destroy_probe_menu", source)
        self.assertIn("watch->probe_menu = append_probe_menu;", source)
        self.assertIn("g_host->menus->ui_menu_destroy(watch->probe_menu)", source)
        self.assertIn("watch->probe_menu_attached = 1;", source)
        self.assertIn("watch->probe_menu_attached = 0;", source)
        self.assertIn("watch->probe_menu = 0;", source)
        self.assertIn("if (!detach_and_destroy_probe_menu(watch))", stop_watch)
        self.assertLess(stop_watch.index("detach_and_destroy_probe_menu(watch)"),
                        stop_watch.index("ui_window_unobserve"))
        self.assertLess(source.index("watch->window_observer = observer;"),
                        source.index("ui_menu_bar_append(menu_bar, append_probe_menu"))

if __name__ == "__main__":
    unittest.main()
