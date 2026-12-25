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
    match = re.search(rf"static\s+(?:const\s+)?[A-Za-z_][A-Za-z0-9_]*\s*\*?\s+{re.escape(name)}\s*\(", source)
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
        self.assertIn("ui_menu_popup(watch->editor_frame, watch->popup_menu, -1, -1)", source)
        self.assertIn("ui_menu_destroy(watch->popup_menu)", source)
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
            "never replaces a built-in KiCad menu",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, readme)

    def test_reset_waits_for_nested_popup_callback_to_unwind(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        stop = function_body(source, "stop_watch")
        popup = function_body(source, "show_popup_menu")
        reset = function_body(source, "on_editor_reset")
        self.assertIn("watch->popup_active", stop)
        self.assertIn("watch->reset_pending = 1", stop)
        self.assertLess(stop.index("if (watch->popup_active)"), stop.index("ui_menu_unbind"))
        self.assertLess(popup.index("watch->popup_active = 1"), popup.index("ui_menu_popup"))
        self.assertLess(popup.index("watch->popup_active = 0"), popup.index("queue_reset_cleanup"))
        self.assertIn("queue_reset_cleanup(watch)", popup)
        self.assertIn("post_to_gui(on_deferred_reset_cleanup", source)
        self.assertIn("stop_watch(watch)", function_body(source, "on_deferred_reset_cleanup"))
        self.assertIn("watch->popup_active", reset)

    def test_frame_destruction_during_popup_prevents_post_return_ui_calls(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        popup = function_body(source, "show_popup_menu")
        frame_event = function_body(source, "on_window_event")
        self.assertIn("watch->popup_menu", popup)
        self.assertIn("watch->generation", popup)
        self.assertLess(popup.index("ui_menu_popup"), popup.index("if (!watch->active || watch->generation != generation)"))
        guard = popup.index("if (!watch->active || watch->generation != generation)")
        destroy = popup.index("destroy_popup_menu(watch)", guard)
        self.assertLess(guard, destroy)
        self.assertIn("clear_watch(watch)", frame_event)
        self.assertNotRegex(frame_event, r"->ui_[A-Za-z0-9_]+\s*\(")

    def test_queued_cleanup_slots_are_not_reused_before_delivery(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        allocate = function_body(source, "allocate_watch")
        deferred = function_body(source, "on_deferred_reset_cleanup")
        clear = function_body(source, "clear_watch")
        self.assertIn("!g_watches[i].cleanup_queued", allocate)
        self.assertIn("watch->cleanup_queued = cleanup_queued", clear)
        self.assertIn("watch->generation != context->generation", deferred)
        self.assertIn("watch->cleanup_queued = 0", deferred)
        initialize = function_body(source, "initialize")
        self.assertIn("host->dispatch->post_to_gui", initialize)
        shutdown = function_body(source, "shutdown_extension")
        self.assertIn("clear_watch(&g_watches[i])", shutdown)
        self.assertNotRegex(shutdown, r"->ui_[A-Za-z0-9_]+\s*\(")

    def test_example_is_registered_in_both_cmake_and_example_index(self) -> None:
        self.assertIn("add_subdirectory(menu-popup-replace)", CMAKE_ROOT.read_text(encoding="utf-8"))
        self.assertIn("kua_menu_popup_replace", CMAKE.read_text(encoding="utf-8"))
        index = (ROOT / "examples" / "README.md").read_text(encoding="utf-8")
        self.assertIn("menu-popup-replace/README.md", index)


if __name__ == "__main__":
    unittest.main()
