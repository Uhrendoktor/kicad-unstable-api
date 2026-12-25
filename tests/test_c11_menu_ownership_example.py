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

    def test_temporary_menu_append_is_tracked_before_failure_cleanup(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        created = source.index("static void on_editor_window_created")
        reset = source.index("static void on_editor_reset", created)
        create_path = source[created:reset]

        append = create_path.index("ui_menu_bar_append(menu_bar, append_probe_menu")
        self.assertLess(create_path.index("watch->menu_bar = menu_bar"), append)
        self.assertLess(create_path.index("watch->menu = append_probe_menu"), append)
        self.assertLess(create_path.index("watch->menu_bar_index = append_probe_index"), append)
        self.assertLess(create_path.index("watch->menu_attached = 1", append), create_path.index("ui_menu_bar_remove", append))
        self.assertIn("ui_menu_bar_remove(menu_bar, (uint32_t)append_probe_index)", create_path)
        self.assertIn("if (append_probe_removed != 1)\n        goto failed;", create_path)
        self.assertLess(create_path.index("watch->menu_attached = 0", append), create_path.index("ui_menu_destroy(append_probe_menu)", append))

        cleanup_start = source.index("static void detach_and_destroy_menu")
        cleanup_end = source.index("static void stop_watch", cleanup_start)
        cleanup = source[cleanup_start:cleanup_end]
        self.assertIn("watch->menu_bar_index >= 0", cleanup)
        self.assertIn(
            "ui_menu_bar_get_menu(watch->menu_bar, (uint32_t)watch->menu_bar_index) == watch->menu",
            cleanup,
        )
        self.assertIn(
            "ui_menu_bar_remove(watch->menu_bar, (uint32_t)watch->menu_bar_index)",
            cleanup,
        )
        self.assertIn("ui_menu_destroy(watch->menu) == 1", cleanup)
        self.assertIn("stop_watch(watch);", create_path)

    def test_stop_watch_retains_owner_when_native_menu_cleanup_fails(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        stop_start = source.index("static void stop_watch")
        stop_end = source.index("static int add_menu_api_examples", stop_start)
        stop_watch = source[stop_start:stop_end]

        retry_guard = stop_watch.index("if (watch->menu != 0)")
        retained_return = stop_watch.index("return;", retry_guard)
        clear_state = stop_watch.index("clear_watch(watch);")
        unobserve = stop_watch.index("ui_window_unobserve")
        self.assertLess(retained_return, unobserve)
        self.assertLess(retained_return, clear_state)
        self.assertIn("watch->menu_binding = 0;", stop_watch)
        self.assertIn("watch->window_observer = 0;", stop_watch)

    def test_example_readme_describes_the_ownership_round_trip(self) -> None:
        readme = README.read_text(encoding="utf-8")
        self.assertIn("temporary item deletion", readme)
        self.assertIn("owned submenu", readme)
        self.assertIn("indexed submenu insertion", readme)
        self.assertIn("indexed insertion without changing its visible order", readme)
        self.assertIn("menu-bar append ownership", readme)


if __name__ == "__main__":
    unittest.main()
