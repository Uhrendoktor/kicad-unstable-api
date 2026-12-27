"""Tests for the live C++ selection-subscription lifecycle validator."""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.validate_cpp_selection_lifecycle import (
    SelectionLifecycleValidationError,
    validate_diagnostics,
    validate_editor_process_log,
)


def event(name: str, editor_kind: int, frame: int, token: int, *, count: int = -1,
          callbacks: int = 0, after: int = 0, unsubscribed: int = 0, result: int = 1,
          host_revoked: int = 0, close_vetoed: int = 0) -> str:
    return (
        "[kicad-unstable-api:1] KUA_CPP_SELECTION|"
        f"event={name}|editor_kind={editor_kind}|frame={frame}|observer_token={token}|"
        f"selection_count={count}|callbacks={callbacks}|callbacks_after_unsubscribe={after}|"
        f"unsubscribed={unsubscribed}|result={result}|host_revoked={host_revoked}|close_vetoed={close_vetoed}"
    )


def valid_process_log(editor_kind: int) -> str:
    frame = 1000 + editor_kind
    token = 2000 + editor_kind
    records = [
        event("initialized", editor_kind, 0, 0),
        event("subscribed", editor_kind, frame, token),
        event("callback", editor_kind, frame, token, count=2, callbacks=1),
        event("unsubscribed", editor_kind, frame, token, count=2, callbacks=1,
              unsubscribed=1),
        event("shutdown", editor_kind, frame, token, callbacks=1, unsubscribed=1),
    ]
    return "\n".join(records) + "\n"


class CppSelectionLifecycleValidationTests(unittest.TestCase):
    def test_live_close_veto_probe_uses_vetoable_first_close_and_stops_event_propagation(self) -> None:
        source = (ROOT / "tests" / "native" / "test_real_smoke_extension.cpp").read_text(encoding="utf-8")
        self.assertIn(
            "window->Close(is_editor_frame && require_selection_close_veto ? false : true);",
            source,
        )
        self.assertIn("(void)remaining->Close(true);", source)
        self.assertIn("selection-close-veto-armed", source)
        self.assertIn("graceful-window-close-retried", source)

        extension = (ROOT / "examples" / "cpp" / "selection_subscription_extension.cpp").read_text(
            encoding="utf-8"
        )
        start = extension.index("void SelectionObserverState::on_close")
        end = extension.index("\n/**\n * @brief Receive a coalesced native selection snapshot", start)
        close_handler = extension[start:end]
        veto = close_handler.index("event.Veto();")
        self.assertIn("StartOnce(500)", close_handler[veto:])
        self.assertRegex(close_handler[veto:], r"return;\s*}$")
        self.assertNotIn("event.Skip();", close_handler[veto:])

    def test_close_resume_uses_delayed_app_timer_not_closing_frame_events(self) -> None:
        source = (ROOT / "src" / "kiface_proxy.cpp").read_text(encoding="utf-8")
        handler_start = source.index("window->Bind(wxEVT_CLOSE_WINDOW")
        handler_end = source.index("event.Skip();", handler_start)
        close_handler = source[handler_start:handler_end]

        self.assertIn("const bool had_selection_observers = pause_selection_observers_for_frame(window);",
                      close_handler)
        self.assertIn("if (had_selection_observers)", close_handler)
        self.assertIn("schedule_selection_observer_resume(window);", close_handler)
        self.assertNotIn("CallAfter(", close_handler)
        self.assertIn("StartOnce(250);", source)
        self.assertIn("live_frame->IsBeingDeleted()", source)
        self.assertIn("cancel_selection_observer_resume(window);", source)

    def test_both_primary_editor_process_logs_pass(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            (directory / "eeschema-process.log").write_text(valid_process_log(1), encoding="utf-8")
            (directory / "pcbnew-process.log").write_text(valid_process_log(2), encoding="utf-8")
            validate_diagnostics(directory)

    def test_rejects_missing_process_log(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            (directory / "eeschema-process.log").write_text(valid_process_log(1), encoding="utf-8")
            with self.assertRaisesRegex(SelectionLifecycleValidationError, "Missing pcbnew"):
                validate_diagnostics(directory)

    def test_accepts_real_close_veto_resume_and_unsubscribe_sequence(self) -> None:
        frame, token = 1001, 2001
        records = (
            event("initialized", 1, 0, 0),
            event("subscribed", 1, frame, token),
            event("close-vetoed", 1, frame, token, count=1, close_vetoed=1),
            event("selection-mutated-after-close-veto", 1, frame, token, count=0, close_vetoed=1),
            event("callback-after-close-veto", 1, frame, token, count=0, callbacks=1, close_vetoed=1),
            event("unsubscribed", 1, frame, token, count=0, callbacks=1, unsubscribed=1, close_vetoed=1),
            event("shutdown", 1, frame, token, callbacks=1, unsubscribed=1, close_vetoed=1),
        )
        process_log = "\n".join(records)
        extension_log = "\n".join((
            "selection-close-veto-armed",
            "graceful-window-close-veto-observed",
            "graceful-window-close-retried",
        ))
        validate_editor_process_log(
            "eeschema", 1, process_log, require_close_veto=True, extension_log=extension_log
        )

    def test_close_veto_validation_reads_runner_markers_from_extension_log(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            for editor, editor_kind in (("eeschema", 1), ("pcbnew", 2)):
                frame, token = 1000 + editor_kind, 2000 + editor_kind
                records = (
                    event("initialized", editor_kind, 0, 0),
                    event("subscribed", editor_kind, frame, token),
                    event("close-vetoed", editor_kind, frame, token, count=1, close_vetoed=1),
                    event("selection-mutated-after-close-veto", editor_kind, frame, token, count=0, close_vetoed=1),
                    event("callback-after-close-veto", editor_kind, frame, token, count=0, callbacks=1, close_vetoed=1),
                    event("unsubscribed", editor_kind, frame, token, count=0, callbacks=1,
                          unsubscribed=1, close_vetoed=1),
                    event("shutdown", editor_kind, frame, token, callbacks=1, unsubscribed=1, close_vetoed=1),
                )
                process_path = directory / f"{editor}-process.log"
                process_path.write_text("\n".join(records) + "\n", encoding="utf-8")
                extension_markers = (
                    "selection-close-veto-armed",
                    "graceful-window-close-veto-observed",
                    "graceful-window-close-retried",
                )
                extension_path = directory / f"{editor}-extension.log"
                extension_path.write_text("\n".join(extension_markers) + "\n", encoding="utf-8")
            validate_diagnostics(directory, require_close_veto=True)

    def test_close_veto_validation_rejects_missing_extension_marker(self) -> None:
        frame, token = 1001, 2001
        process_log = "\n".join((
            event("initialized", 1, 0, 0),
            event("subscribed", 1, frame, token),
            event("close-vetoed", 1, frame, token, count=1, close_vetoed=1),
            event("selection-mutated-after-close-veto", 1, frame, token, count=0, close_vetoed=1),
            event("callback-after-close-veto", 1, frame, token, count=0, callbacks=1, close_vetoed=1),
            event("unsubscribed", 1, frame, token, count=0, callbacks=1, unsubscribed=1, close_vetoed=1),
            event("shutdown", 1, frame, token, callbacks=1, unsubscribed=1, close_vetoed=1),
        ))
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "extension log lacks"):
            validate_editor_process_log(
                "eeschema", 1, process_log, require_close_veto=True, extension_log="selection-close-veto-armed"
            )
    def test_close_veto_validation_rejects_missing_resumed_callback(self) -> None:
        frame, token = 1001, 2001
        process_log = "\n".join((
            event("initialized", 1, 0, 0),
            event("subscribed", 1, frame, token),
            event("close-vetoed", 1, frame, token, count=1, close_vetoed=1),
            event("selection-mutated-after-close-veto", 1, frame, token, count=0, close_vetoed=1),
            event("shutdown", 1, frame, token, callbacks=0, unsubscribed=1, close_vetoed=1),
        ))
        extension_log = "\n".join((
            "selection-close-veto-armed",
            "graceful-window-close-veto-observed",
            "graceful-window-close-retried",
        ))
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "resumed callback"):
            validate_editor_process_log(
                "eeschema", 1, process_log, require_close_veto=True, extension_log=extension_log
            )

    def test_rejects_module_that_was_not_loaded(self) -> None:
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "was not loaded"):
            validate_editor_process_log("eeschema", 1, "KiCad started without the C++ RAII extension.")

    def test_accepts_host_revoked_subscription_when_no_callback_was_delivered(self) -> None:
        log = "\n".join((
            event("initialized", 1, 0, 0),
            event("subscribed", 1, 1001, 2001),
            event("shutdown", 1, 1001, 2001, callbacks=0, unsubscribed=1, host_revoked=1),
        ))
        validate_editor_process_log("eeschema", 1, log)

    def test_rejects_no_callback_shutdown_without_host_revocation(self) -> None:
        log = "\n".join((
            event("initialized", 1, 0, 0),
            event("subscribed", 1, 1001, 2001),
            event("shutdown", 1, 1001, 2001, callbacks=0, unsubscribed=1, result=1, host_revoked=0),
        ))
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "did not prove that the host revoked"):
            validate_editor_process_log("eeschema", 1, log)

    def test_rejects_failed_unsubscription(self) -> None:
        log = valid_process_log(1).replace(
            event("unsubscribed", 1, 1001, 2001, count=2, callbacks=1, unsubscribed=1),
            event("unsubscribed", 1, 1001, 2001, count=2, callbacks=1, unsubscribed=0, result=0),
        )
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "failed to unregister"):
            validate_editor_process_log("eeschema", 1, log)

    def test_rejects_callback_after_unsubscribe(self) -> None:
        records = valid_process_log(1).replace(
            event("shutdown", 1, 1001, 2001, callbacks=1, unsubscribed=1),
            event("callback-after-unsubscribe", 1, 1001, 2001, callbacks=1, after=1, unsubscribed=1, result=0)
            + "\n" + event("shutdown", 1, 1001, 2001, callbacks=1, after=1, unsubscribed=1, result=1),
        )
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "callback-after-unsubscribe"):
            validate_editor_process_log("eeschema", 1, records)

    def test_rejects_callback_token_mismatch(self) -> None:
        log = valid_process_log(1).replace(
            event("callback", 1, 1001, 2001, count=2, callbacks=1),
            event("callback", 1, 1001, 2999, count=2, callbacks=1),
        )
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "callback token differs"):
            validate_editor_process_log("eeschema", 1, log)

    def test_rejects_unsubscribe_frame_mismatch(self) -> None:
        log = valid_process_log(1).replace(
            event("unsubscribed", 1, 1001, 2001, count=2, callbacks=1, unsubscribed=1),
            event("unsubscribed", 1, 1999, 2001, count=2, callbacks=1, unsubscribed=1),
        )
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "unsubscription record refers to a different"):
            validate_editor_process_log("eeschema", 1, log)

    def test_rejects_unsubscribe_callback_count_mismatch(self) -> None:
        log = valid_process_log(1).replace(
            event("unsubscribed", 1, 1001, 2001, count=2, callbacks=1, unsubscribed=1),
            event("unsubscribed", 1, 1001, 2001, count=2, callbacks=2, unsubscribed=1),
        )
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "unsubscription callback count differs"):
            validate_editor_process_log("eeschema", 1, log)

    def test_rejects_shutdown_token_mismatch(self) -> None:
        log = valid_process_log(1).replace(
            event("shutdown", 1, 1001, 2001, callbacks=1, unsubscribed=1),
            event("shutdown", 1, 1001, 2999, callbacks=1, unsubscribed=1),
        )
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "shutdown token differs"):
            validate_editor_process_log("eeschema", 1, log)

    def test_rejects_shutdown_before_unsubscription(self) -> None:
        records = [
            event("initialized", 1, 0, 0),
            event("subscribed", 1, 1001, 2001),
            event("callback", 1, 1001, 2001, count=2, callbacks=1),
            event("shutdown", 1, 1001, 2001, callbacks=1, unsubscribed=1),
            event("unsubscribed", 1, 1001, 2001, count=2, callbacks=1, unsubscribed=1),
        ]
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "out of order"):
            validate_editor_process_log("eeschema", 1, "\n".join(records))

    def test_rejects_shutdown_callback_count_drift(self) -> None:
        log = valid_process_log(1).replace(
            event("shutdown", 1, 1001, 2001, callbacks=1, unsubscribed=1),
            event("shutdown", 1, 1001, 2001, callbacks=2, unsubscribed=1),
        )
        with self.assertRaisesRegex(SelectionLifecycleValidationError, "callback count changed"):
            validate_editor_process_log("eeschema", 1, log)


if __name__ == "__main__":
    unittest.main()
