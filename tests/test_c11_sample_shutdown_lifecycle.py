"""Regression checks for native child-panel shutdown ordering in C11 examples."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
EXAMPLES = {
    "sizer-layout": ROOT / "examples" / "c" / "sizer-layout" / "sizer_layout.c",
    "notebook-pages": ROOT / "examples" / "c" / "notebook-pages" / "notebook_pages.c",
    "window-controls": ROOT / "examples" / "c" / "window-controls" / "window_controls.c",
}
READMES = {
    "sizer-layout": ROOT / "examples" / "c" / "sizer-layout" / "README.md",
    "notebook-pages": ROOT / "examples" / "c" / "notebook-pages" / "README.md",
    "window-controls": ROOT / "examples" / "c" / "window-controls" / "README.md",
}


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


class NativePanelShutdownLifecycleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.sources = {name: path.read_text(encoding="utf-8") for name, path in EXAMPLES.items()}
        cls.readmes = {name: path.read_text(encoding="utf-8") for name, path in READMES.items()}

    def test_shutdown_callbacks_only_clear_local_state(self) -> None:
        for name, source in self.sources.items():
            with self.subTest(example=name):
                shutdown = function_body(source, "shutdown_extension")
                self.assertIn("memset(&g_state", shutdown)
                self.assertNotIn("destroy_panel(", shutdown)
                self.assertNotIn("ui_window_", shutdown)
                self.assertNotRegex(shutdown, r"->ui_[A-Za-z0-9_]+\s*\(")

    def test_normal_reset_unobserves_then_destroys_panel(self) -> None:
        for name, source in self.sources.items():
            with self.subTest(example=name):
                reset = function_body(source, "on_editor_reset")
                cleanup = function_body(source, "destroy_panel")
                self.assertIn("destroy_panel(", reset)
                self.assertLess(cleanup.index("ui_window_unobserve"), cleanup.index("ui_window_destroy"))

    def test_frame_destroy_callback_only_clears_copied_handles(self) -> None:
        for name, source in self.sources.items():
            with self.subTest(example=name):
                callback = function_body(source, "on_editor_frame_event")
                self.assertIn("KUA_UI_WINDOW_DESTROYING", callback)
                self.assertIn("window != state->editor_frame", callback)
                self.assertIn("state->window_observer = 0", callback)
                self.assertIn("state->panel = 0", callback)
                self.assertNotIn("memset(state", callback)
                self.assertNotRegex(callback, r"->ui_[A-Za-z0-9_]+\s*\(")

    def test_observer_is_registered_before_panel_creation_and_required(self) -> None:
        for name, source in self.sources.items():
            with self.subTest(example=name):
                created = function_body(source, "on_editor_window_created")
                initialize = function_body(source, "initialize")
                self.assertIn("ui_window_observe(context->editor_window, on_editor_frame_event, &g_state)", created)
                self.assertLess(created.index("ui_window_observe"), created.index("ui_window_create"))
                self.assertIn("ui_window_observe", initialize)
                self.assertIn("ui_window_unobserve", initialize)
                self.assertIn("on_editor_reset, shutdown_extension", source)

    def test_readmes_describe_reset_frame_and_shutdown_ownership(self) -> None:
        for name, readme in self.readmes.items():
            with self.subTest(example=name):
                self.assertIn("editor reset", readme.lower())
                self.assertIn("parent frame", readme.lower())
                self.assertIn("final shutdown", readme.lower())


if __name__ == "__main__":
    unittest.main()
