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

    def test_popup_lifetime_is_invalidated_before_any_post_loop_api_call(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        popup = function_body(source, "show_popup_menu")

        self.assertIn("uint64_t popup_menu;", source)
        self.assertIn("watch->popup_menu = g_host->menus->ui_menu_create", popup)
        self.assertIn("watch->popup_active = 1;", popup)
        self.assertIn("watch->popup_active = 0;", popup)
        popup_return = popup[popup.index("ui_menu_popup("):]
        self.assertLess(popup_return.index("if (!watch->active)"), popup_return.index("destroy_popup_menu(watch)"))
        self.assertIn("KUA_UI_WINDOW_DESTROYING", source)

    def test_reset_during_popup_is_deferred_outside_the_nested_callback(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        reset = function_body(source, "on_editor_reset")
        popup = function_body(source, "show_popup_menu")
        deferred = function_body(source, "finish_deferred_reset")
        stop = function_body(source, "stop_watch")

        self.assertIn("int popup_active;", source)
        self.assertIn("int reset_pending;", source)
        self.assertIn("int deferred_reset_queued;", source)
        self.assertIn("if (watch->popup_active)", reset)
        self.assertIn("watch->reset_pending = 1;", reset)
        self.assertNotIn("stop_watch(watch)", reset[reset.index("if (watch->popup_active)"):reset.index("if (!stop_watch(watch))")])
        self.assertIn("post_to_gui(finish_deferred_reset, watch)", popup)
        self.assertIn("if (watch->popup_active)", stop)
        self.assertIn("if (!stop_watch(watch))", deferred)
        self.assertIn("!host->dispatch ||", source)
        self.assertIn("!host->dispatch->post_to_gui", source)
        self.assertIn("if (!g_watches[i].active && g_watches[i].editor_frame == 0 && !g_watches[i].deferred_reset_queued)", source)
        self.assertIn("watch->deferred_reset_queued = deferred_reset_queued;", source)
        self.assertIn("watch->deferred_reset_queued = 1;", popup)

    def test_example_is_registered_in_both_cmake_and_example_index(self) -> None:
        self.assertIn("add_subdirectory(menu-popup-replace)", CMAKE_ROOT.read_text(encoding="utf-8"))
        self.assertIn("kua_menu_popup_replace", CMAKE.read_text(encoding="utf-8"))
        index = (ROOT / "examples" / "README.md").read_text(encoding="utf-8")
        self.assertIn("menu-popup-replace/README.md", index)


if __name__ == "__main__":
    unittest.main()
