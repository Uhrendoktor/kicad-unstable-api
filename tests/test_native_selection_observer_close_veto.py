"""Regression guards for the selection-observer close-veto source boundary."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "native-selection-observer-close-veto-proposal.md"
PROXY = ROOT / "src" / "kiface_proxy.cpp"
RUNTIME = ROOT / "src" / "extension_runtime.cpp"
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
WORKFLOW = ROOT / ".github" / "workflows" / "native-loader.yml"


class NativeSelectionObserverCloseVetoTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.proposal = PROPOSAL.read_text(encoding="utf-8").replace("`", "").replace("**", "")
        cls.proxy = PROXY.read_text(encoding="utf-8")
        cls.runtime = RUNTIME.read_text(encoding="utf-8")
        cls.header = HEADER.read_text(encoding="utf-8")
        cls.workflow = WORKFLOW.read_text(encoding="utf-8")

    def test_proposal_pins_kua_kicad_and_wx_source_revisions(self) -> None:
        for phrase in (
            "956855d0efb434eba7a5c603f00bcdbfd5976357",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "1ed62b5336bb1915348f6e3bf1c2b564a0921b46",
            "wxWidgets production CI version: 3.4.0",
            "Connect() and Bind() both register dynamic event-table entries",
            "DoBind() appends entries to the dynamic table",
            "LIFO / reverse registration order",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.proposal)
        self.assertIn('test "$wx_version" = "3.4.0"', self.workflow)

    def test_kua_close_handler_erases_selection_observers_before_skipping(self) -> None:
        start = self.proxy.index("void notify_editor_window_created(")
        end = self.proxy.index("KUA_EditorContext context{}", start)
        handler = self.proxy[start:end]

        bind = handler.index("window->Bind(wxEVT_CLOSE_WINDOW")
        clear = handler.index("clear_selection_observers_for_frame(window);")
        skip = handler.index("event.Skip();")
        self.assertLess(bind, clear)
        self.assertLess(clear, skip)
        self.assertIn("clear_canvas_input_subscriptions_for_frame(window);", handler)
        self.assertIn("destroy_overlays_for_frame(window);", handler)

    def test_per_frame_clear_removes_tokens_and_releases_native_observer(self) -> None:
        start = self.proxy.index("void clear_selection_observers_for_frame(wxWindow* frame)\n{")
        end = self.proxy.index("\nvoid dispatch_selection_observers", start)
        body = self.proxy[start:end]
        self.assertIn("g_selection_observers.erase(it)", body)
        self.assertIn("release_native_selection_observer(editor_frame_handle)", body)

    def test_public_window_lifecycle_enum_has_no_close_outcome(self) -> None:
        match = re.search(
            r"typedef enum KUA_UiWindowEventKind\s*\{(?P<body>.*?)\}\s*KUA_UiWindowEventKind;",
            self.header,
            re.DOTALL,
        )
        self.assertIsNotNone(match)
        values = re.findall(r"\b(KUA_UI_WINDOW_[A-Z_]+)\s*=", match.group("body"))
        self.assertEqual(
            values,
            [
                "KUA_UI_WINDOW_SHOWN",
                "KUA_UI_WINDOW_HIDDEN",
                "KUA_UI_WINDOW_DESTROYING",
            ],
        )

    def test_selection_contract_promises_re_subscription_without_a_public_signal(self) -> None:
        token = "(*ui_selection_observe)"
        declaration = self.header.index(token)
        comment_start = self.header.rfind("/**", 0, declaration)
        comment_end = self.header.index("*/", declaration) + 2
        comment = self.header[comment_start:comment_end]
        self.assertIn("even if the close is later vetoed", comment)
        self.assertIn("a still-open frame must re-subscribe", comment)

        public_enum = self.header[
            self.header.index("typedef enum KUA_UiWindowEventKind"):
            self.header.index("} KUA_UiWindowEventKind;")
        ]
        self.assertNotIn("CLOSE_CANCELLED", public_enum)
        self.assertIn("close-cancelled signal", self.proposal)

    def test_kicad_shutdown_revokes_tokens_before_extension_shutdown_callback(self) -> None:
        start = self.runtime.index("void shutdown_extensions()")
        body = self.runtime[start:]
        revoke = body.index("disable_gui_callbacks_for_shutdown();")
        shutdown = body.index("invoke_extension_callback(\"shutdown\"")
        self.assertLess(revoke, shutdown)

        start = self.proxy.index("void disable_gui_callbacks_for_shutdown()\n{")
        end = self.proxy.index("\nvoid destroy_all_overlays_for_shutdown", start)
        revoke_body = self.proxy[start:end]
        self.assertIn("g_gui_callbacks_enabled.store(false", revoke_body)
        self.assertIn("g_selection_observers.clear()", revoke_body)
        self.assertIn("release_native_selection_observer(editor_frame_handle)", revoke_body)

    def test_proposal_preserves_stale_token_and_owner_boundaries(self) -> None:
        for phrase in (
            "correctly receives",
            "Do not weaken the public stale-token contract",
            "PR #195 owns the shared native-loader/live-runner workflow",
            "A new KUA enum value by itself is insufficient",
            "KiCad-owned close-outcome hook",
            "No owner branch or shared workflow is changed",
            "does not close root issue #3, consumer issue #31, or SDK issue #117 acceptance",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.proposal)


if __name__ == "__main__":
    unittest.main()
