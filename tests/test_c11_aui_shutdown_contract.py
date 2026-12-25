"""Guard the AUI example's native cleanup against shutdown callback ordering."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "examples" / "c" / "aui-pane-profile" / "aui_pane_profile.c"


def function_body(source: str, name: str) -> str:
    """Return one static C function body, including nested blocks."""
    match = re.search(rf"static\\s+[A-Za-z_][A-Za-z0-9_]*\\s+{re.escape(name)}\\s*\\(", source)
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


class AuiShutdownContractTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.source = SOURCE.read_text(encoding="utf-8")

    def test_shutdown_callback_only_discards_local_bookkeeping(self) -> None:
        shutdown = function_body(self.source, "shutdown_extension")
        self.assertIn("memset(g_states", shutdown)
        self.assertIn("g_host = NULL", shutdown)
        self.assertNotIn("destroy_state(", shutdown)
        self.assertNotRegex(shutdown, r"->ui_[A-Za-z0-9_]+\\s*\\(")

    def test_frame_destroy_observer_only_invalidates_local_state(self) -> None:
        callback = function_body(self.source, "on_editor_frame_event")
        self.assertIn("KUA_UI_WINDOW_DESTROYING", callback)
        self.assertIn("memset(state", callback)
        self.assertNotRegex(callback, r"->ui_[A-Za-z0-9_]+\\s*\\(")

    def test_native_pane_cleanup_runs_from_editor_reset_before_window_destroy(self) -> None:
        reset = function_body(self.source, "on_editor_reset")
        cleanup = function_body(self.source, "destroy_state")
        self.assertIn("destroy_state(", reset)
        unobserve = cleanup.index("ui_window_unobserve")
        detach = cleanup.index("detach_and_destroy_window")
        self.assertLess(unobserve, detach)
        self.assertIn("ui_window_destroy", function_body(self.source, "detach_and_destroy_window"))

    def test_frame_destruction_observer_is_installed_and_required(self) -> None:
        inspect = function_body(self.source, "inspect_aui_editor")
        initialize = function_body(self.source, "initialize")
        self.assertIn("ui_window_observe", inspect)
        self.assertIn("on_editor_frame_event", inspect)
        self.assertIn("KUA_REQUIRE_WINDOW_API(ui_window_observe)", initialize)
        self.assertIn("KUA_REQUIRE_WINDOW_API(ui_window_unobserve)", initialize)


if __name__ == "__main__":
    unittest.main()
