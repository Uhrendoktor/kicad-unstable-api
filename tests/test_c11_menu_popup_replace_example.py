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

    def test_popup_reset_is_deferred_until_nested_loop_and_callback_unwind(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        popup = function_body(source, "show_popup_menu")
        reset = function_body(source, "on_editor_reset")
        stop = function_body(source, "stop_watch")
        initialize = function_body(source, "initialize")
        finish = function_body(source, "finish_deferred_reset")

        popup_call = popup.index("ui_menu_popup(")
        active_guard = popup.index("if (!watch->active || watch->popup_menu != popup_menu)", popup_call)
        destroy = popup.index("ui_menu_destroy(watch->popup_menu)", active_guard)
        self.assertLess(popup.index("watch->popup_menu = popup_menu"), popup_call)
        self.assertLess(popup.index("watch->popup_active = 1"), popup_call)
        self.assertLess(popup_call, active_guard)
        self.assertLess(active_guard, destroy)

        self.assertIn("watch->popup_active", reset)
        self.assertIn("watch->reset_pending = 1", reset)
        self.assertIn("continue;", reset)
        self.assertNotIn("stop_watch(watch)", reset[reset.index("if (watch->popup_active)") : reset.index("continue;") + len("continue;")])

        self.assertIn("watch->popup_active", stop)
        self.assertIn("watch->popup_menu", stop)
        self.assertIn("ui_menu_destroy(watch->popup_menu)", stop)
        self.assertIn("watch->popup_active = 0", popup)
        queue_position = popup.index("post_to_gui(finish_deferred_reset, watch)")
        self.assertGreater(queue_position, popup_call)
        self.assertGreater(queue_position, popup.index("watch->popup_active = 0", popup_call))
        self.assertLess(destroy, queue_position)
        self.assertIn("cleanup_queued", popup)
        self.assertIn("!host->dispatch || !host->dispatch->post_to_gui", initialize)
        self.assertIn("if (!watch->active", finish)
        self.assertIn("if (!watch->reset_pending)", finish)
        self.assertIn("stop_watch(watch)", finish)

    def test_frame_destroy_invalidates_popup_without_post_return_ui_calls(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        popup = function_body(source, "show_popup_menu")
        destroying = function_body(source, "on_window_event")
        self.assertIn("clear_watch(watch)", destroying)

        popup_return = popup.index("ui_menu_popup(")
        active_guard = popup.index("if (!watch->active || watch->popup_menu != popup_menu)", popup_return)
        self.assertLess(popup_return, active_guard)
        self.assertNotIn("ui_menu_destroy", popup[active_guard : popup.index("watch->popup_active = 0", active_guard)])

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
            "never replaces a built-in KiCad menu",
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
