"""Lifecycle contract checks for the C11 AUI pane profile example."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "examples" / "c" / "aui-pane-profile" / "aui_pane_profile.c"
README = ROOT / "examples" / "c" / "aui-pane-profile" / "README.md"


def section_between(source: str, start: str, end: str) -> str:
    start_at = source.index(start)
    end_at = source.index(end, start_at + len(start))
    return source[start_at:end_at]


class AuiPaneProfileLifecycleTests(unittest.TestCase):
    def setUp(self) -> None:
        self.source = SOURCE.read_text(encoding="utf-8")
        self.readme = README.read_text(encoding="utf-8")

    def test_shutdown_callback_does_not_call_disabled_ui_apis(self) -> None:
        shutdown = section_between(self.source, "static void shutdown_extension(void)", "KUA_DEFINE_PLUGIN")
        self.assertIn("memset(g_states", shutdown)
        self.assertIn("g_host = NULL", shutdown)
        self.assertNotIn("destroy_state(", shutdown)
        self.assertNotIn("g_host->", shutdown)
        self.assertNotIn("ui_", shutdown)

    def test_frame_destruction_clears_state_without_using_revoked_handles(self) -> None:
        self.assertIn("uint64_t window_observer;", self.source)
        observer = section_between(
            self.source,
            "static void on_editor_window_event(",
            "static AuiProfileState* allocate_state(",
        )
        self.assertIn("KUA_UI_WINDOW_DESTROYING", observer)
        self.assertIn("window != state->editor_frame", observer)
        self.assertIn("memset(state, 0, sizeof(*state))", observer)
        self.assertNotIn("g_host->", observer)
        self.assertNotIn("ui_", observer)

    def test_frame_observer_is_registered_and_removed_during_normal_reset(self) -> None:
        editor = section_between(self.source, "static void inspect_aui_editor(", "static int32_t initialize(")
        cleanup = section_between(self.source, "static void destroy_state(", "static int create_panel_label(")
        initialize = section_between(self.source, "static int32_t initialize(", "static void on_editor_window_created(")
        self.assertIn("ui_window_observe(context->editor_window, on_editor_window_event, state)", editor)
        self.assertIn("ui_window_unobserve(state->window_observer)", cleanup)
        self.assertIn("KUA_REQUIRE_WINDOW_API(ui_window_observe)", initialize)
        self.assertIn("KUA_REQUIRE_WINDOW_API(ui_window_unobserve)", initialize)

    def test_readme_explains_reset_frame_and_shutdown_ownership(self) -> None:
        self.assertIn("frame-destruction observer", self.readme)
        self.assertIn("host disables normal GUI/API callbacks", self.readme)
        self.assertIn("normal editor-reset callback", self.readme)


if __name__ == "__main__":
    unittest.main()
