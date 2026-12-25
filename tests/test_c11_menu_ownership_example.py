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



def function_body(source: str, name: str) -> str:
    signature = re.search(rf"static\\s+(?:void|int)\\s+{re.escape(name)}\\s*\\([^)]*\\)\\s*\\{{", source)
    if signature is None:
        raise AssertionError(f"Missing static function: {name}")

    opening = source.find("{", signature.start())
    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening + 1 : index]

    raise AssertionError(f"Unclosed function body: {name}")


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


    def test_temporary_menu_bar_append_probe_is_tracked_until_failure_cleanup(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        watch_match = re.search(
            r"typedef struct SelectionFocusWatch\\s*\\{([\\s\\S]*?)\\}\\s*SelectionFocusWatch\\s*;",
            source,
        )
        self.assertIsNotNone(watch_match, "SelectionFocusWatch must remain the owner of the probe.")
        watch_fields = watch_match.group(1)
        for field in ("append_probe_menu", "append_probe_index", "append_probe_attached"):
            with self.subTest(field=field):
                self.assertIn(field, watch_fields)

        created = function_body(source, "on_editor_window_created")
        tracked_handle = created.index("watch->append_probe_menu = append_probe_menu;")
        append_call = created.index("ui_menu_bar_append(menu_bar, append_probe_menu")
        attached_flag = created.index("watch->append_probe_attached = 1;", append_call)
        remove_call = created.index("ui_menu_bar_remove(menu_bar, watch->append_probe_index)", attached_flag)
        detached_flag = created.index("watch->append_probe_attached = 0;", remove_call)
        destroyed_handle = created.index("ui_menu_destroy(append_probe_menu)", detached_flag)
        cleared_handle = created.index("watch->append_probe_menu = 0;", destroyed_handle)
        self.assertLess(tracked_handle, append_call)
        self.assertLess(append_call, attached_flag)
        self.assertLess(attached_flag, remove_call)
        self.assertLess(remove_call, detached_flag)
        self.assertLess(detached_flag, destroyed_handle)
        self.assertLess(destroyed_handle, cleared_handle)

        cleanup = function_body(source, "cleanup_append_probe_menu")
        self.assertIn("watch->append_probe_attached", cleanup)
        self.assertIn("ui_menu_bar_get_menu", cleanup)
        self.assertIn("ui_menu_bar_remove", cleanup)
        self.assertIn("ui_menu_destroy(watch->append_probe_menu)", cleanup)
        self.assertIn("if (count < 0)", cleanup)
        self.assertIn("watch->append_probe_index", cleanup)

        stop = function_body(source, "stop_watch")
        cleanup_guard = stop.index("if (!cleanup_append_probe_menu(watch))")
        clear_watch = stop.index("clear_watch(watch)")
        self.assertLess(cleanup_guard, clear_watch)

if __name__ == "__main__":
    unittest.main()
