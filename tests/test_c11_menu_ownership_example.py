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


def function_body(source: str, name: str) -> str:
    """Return one static C function body, including nested blocks."""
    match = re.search(rf"static\s+[A-Za-z_][A-Za-z0-9_]*\s+{re.escape(name)}\s*\(", source)
    if match is None:
        raise AssertionError(f"Missing function: {name}")

    opening = source.find("{", match.end())
    if opening < 0:
        raise AssertionError(f"Missing function body: {name}")

    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening + 1:index]

    raise AssertionError(f"Unterminated function body: {name}")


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
        self.assertIn("watch->menu_attached = 1", source)
        self.assertIn("ui_menu_bar_remove(menu_bar, (uint32_t)watch->menu_bar_index) != 1", source)
        self.assertIn("ui_menu_destroy(menu)", source)
        self.assertIn("!host->menus->ui_menu_delete", source)
        self.assertIn("!host->menus->ui_menu_bar_append", source)
        self.assertIn("!host->menus->ui_menu_bar_insert", source)
        self.assertIn("!host->menus->ui_menu_append_submenu", source)
        self.assertIn("!host->menus->ui_menu_insert_submenu", source)

    def test_temporary_menu_bar_append_failure_uses_watch_cleanup(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        created = function_body(source, "on_editor_window_created")
        detach = function_body(source, "detach_and_destroy_menu")

        self.assertLess(
            created.index("ui_menu_bar_get_menu_count(menu_bar)"),
            created.index("ui_menu_bar_append(menu_bar, menu"),
        )
        self.assertLess(
            created.index("watch->menu = menu;"),
            created.index("ui_menu_bar_append(menu_bar, menu"),
        )
        self.assertLess(
            created.index("watch->menu_attached = 1"),
            created.index("ui_menu_bar_remove(menu_bar, (uint32_t)watch->menu_bar_index)"),
        )
        self.assertLess(
            created.index("ui_menu_bar_remove(menu_bar, (uint32_t)watch->menu_bar_index)"),
            created.index("ui_menu_destroy(menu)"),
        )
        self.assertIn("watch->menu_bar_index >= 0", detach)
        self.assertNotIn("cleanup_append_probe_menu", source)
        failure = created[created.rfind("failed:"):]
        self.assertIn("stop_watch(watch);", failure)

    def test_temporary_menu_bar_append_is_tracked_before_failure_cleanup(self) -> None:
        created = function_body(EXAMPLE.read_text(encoding="utf-8"), "on_editor_window_created")
        detach = function_body(EXAMPLE.read_text(encoding="utf-8"), "detach_and_destroy_menu")
        stop_watch = function_body(EXAMPLE.read_text(encoding="utf-8"), "stop_watch")

        append = created.index("ui_menu_bar_append(menu_bar, menu")
        self.assertLess(created.index("ui_window_observe"), append)
        self.assertLess(created.index("watch->menu_bar = menu_bar"), append)
        self.assertLess(created.index("watch->menu = menu"), append)
        self.assertLess(created.index("watch->menu_bar_index = menu_bar_count"), append)
        self.assertLess(created.index("watch->menu_attached = 1", append), created.index("ui_menu_bar_remove", append))
        self.assertLess(created.index("ui_menu_bar_remove", append), created.index("ui_menu_destroy", append))
        self.assertIn("watch->menu_bar_index >= 0", detach)
        self.assertIn(
            "ui_menu_bar_get_menu(watch->menu_bar, (uint32_t)watch->menu_bar_index) == watch->menu",
            detach,
        )

        retained = stop_watch.index("if (watch->menu != 0)")
        self.assertLess(stop_watch.index("return;", retained), stop_watch.index("ui_window_unobserve"))
        self.assertLess(stop_watch.index("return;", retained), stop_watch.index("clear_watch(watch)"))

    def test_example_readme_describes_the_ownership_round_trip(self) -> None:
        readme = README.read_text(encoding="utf-8")
        self.assertIn("temporary item deletion", readme)
        self.assertIn("owned submenu", readme)
        self.assertIn("indexed submenu insertion", readme)
        self.assertIn("indexed insertion without changing its visible order", readme)
        self.assertIn("menu-bar append ownership", readme)


if __name__ == "__main__":
    unittest.main()
