#!/usr/bin/env python3
"""Validate live KiCad execution of the C++ selection-subscription example."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path


MARKER = "KUA_CPP_SELECTION|"
EDITOR_LOGS = (("eeschema", 1), ("pcbnew", 2))


class SelectionLifecycleValidationError(ValueError):
    """Raised when an editor omits C++ selection-subscription lifecycle evidence."""


def parse_lifecycle_events(process_log: str) -> list[dict[str, str]]:
    """Extract KUA_CPP_SELECTION key/value records from one editor process log."""
    events: list[dict[str, str]] = []
    for line in process_log.splitlines():
        marker_index = line.find(MARKER)
        if marker_index < 0:
            continue

        record: dict[str, str] = {}
        for field in line[marker_index + len(MARKER):].strip().split("|"):
            key, separator, value = field.partition("=")
            if separator:
                record[key] = value
        if record.get("event"):
            events.append(record)

    return events


def validate_editor_process_log(
    editor: str,
    editor_kind: int,
    process_log: str,
    *,
    require_close_veto: bool = False,
) -> None:
    """Require ordinary unsubscribe or a real close-veto/resume lifecycle."""

    events = parse_lifecycle_events(process_log)
    if not events:
        raise SelectionLifecycleValidationError(
            f"{editor} process log contains no {MARKER} diagnostics; the RAII extension was not loaded."
        )

    for event in events:
        if event.get("editor_kind") != str(editor_kind):
            raise SelectionLifecycleValidationError(
                f"{editor} logged a selection event for unexpected editor kind {event.get('editor_kind')!r}."
            )

    names = [event["event"] for event in events]
    forbidden = [
        name for name in names
        if name in (
            "subscription-failed",
            "subscription-allocation-failed",
            "subscription-capacity-exceeded",
            "callback-after-unsubscribe",
        )
    ]
    if forbidden:
        raise SelectionLifecycleValidationError(
            f"{editor} reported C++ selection lifecycle failures: {forbidden}."
        )

    positions: dict[str, int] = {}
    for name in ("initialized", "subscribed", "shutdown"):
        matches = [index for index, value in enumerate(names) if value == name]
        if len(matches) != 1:
            raise SelectionLifecycleValidationError(
                f"{editor} expected exactly one {name!r} record, found {len(matches)}."
            )
        positions[name] = matches[0]

    subscribed = events[positions["subscribed"]]
    shutdown = events[positions["shutdown"]]
    if not positions["initialized"] < positions["subscribed"] < positions["shutdown"]:
        raise SelectionLifecycleValidationError(
            f"{editor} C++ selection events were out of order: {names}."
        )

    if subscribed.get("result") != "1" or int(subscribed.get("observer_token", "0")) == 0:
        raise SelectionLifecycleValidationError(f"{editor} did not register a nonzero selection observer token.")
    if shutdown.get("result") != "1" or shutdown.get("unsubscribed") != "1":
        raise SelectionLifecycleValidationError(f"{editor} shutdown did not disarm its RAII subscription.")
    if shutdown.get("callbacks_after_unsubscribe") != "0":
        raise SelectionLifecycleValidationError(f"{editor} delivered a callback after successful unsubscription.")
    if shutdown.get("observer_token") != subscribed.get("observer_token"):
        raise SelectionLifecycleValidationError(f"{editor} shutdown token differs from registration.")
    if shutdown.get("frame") != subscribed.get("frame"):
        raise SelectionLifecycleValidationError(f"{editor} shutdown record refers to a different editor frame.")

    if require_close_veto:
        readiness_events = [event for event in events if event["event"] == "close-veto-ready"]
        veto_events = [event for event in events if event["event"] == "close-vetoed"]
        mutation_events = [event for event in events if event["event"] == "selection-mutated-after-close-veto"]
        resumed_callbacks = [event for event in events if event["event"] == "callback-after-close-veto"]
        unsubscribed_records = [event for event in events if event["event"] == "unsubscribed"]
        if len(readiness_events) != 1:
            raise SelectionLifecycleValidationError(
                f"{editor} expected one close-veto readiness record for the subscribed frame/token."
            )
        if len(veto_events) != 1 or len(mutation_events) != 1 or len(resumed_callbacks) != 1:
            raise SelectionLifecycleValidationError(
                f"{editor} expected one veto, post-resume selection mutation and resumed callback; "
                f"found vetoes={len(veto_events)}, mutations={len(mutation_events)}, callbacks={len(resumed_callbacks)}."
            )
        if len(unsubscribed_records) != 1:
            raise SelectionLifecycleValidationError(f"{editor} expected one post-veto unsubscription.")

        ready = readiness_events[0]
        veto, mutation, callback, unsubscribed = (
            veto_events[0], mutation_events[0], resumed_callbacks[0], unsubscribed_records[0]
        )
        expected_order = (
            positions["subscribed"] < names.index("close-veto-ready") < names.index("close-vetoed")
            < names.index("selection-mutated-after-close-veto")
            < names.index("callback-after-close-veto")
            < names.index("unsubscribed") < positions["shutdown"]
        )
        if not expected_order:
            raise SelectionLifecycleValidationError(f"{editor} close-veto lifecycle was out of order: {names}.")
        if (ready.get("result") != "1" or ready.get("observer_token") != subscribed.get("observer_token") or
                ready.get("frame") != subscribed.get("frame")):
            raise SelectionLifecycleValidationError(
                f"{editor} readiness record did not prove the subscribed nonzero token on the same editor frame."
            )
        for label, item in (("close veto", veto), ("selection mutation", mutation),
                            ("resumed callback", callback), ("unsubscription", unsubscribed)):
            if item.get("observer_token") != subscribed.get("observer_token"):
                raise SelectionLifecycleValidationError(f"{editor} {label} used a different observer token.")
            if item.get("frame") != subscribed.get("frame"):
                raise SelectionLifecycleValidationError(f"{editor} {label} used a different editor frame.")
            if item.get("close_vetoed") != "1":
                raise SelectionLifecycleValidationError(f"{editor} {label} did not record the successful close veto.")
        if veto.get("result") != "1":
            raise SelectionLifecycleValidationError(f"{editor} did not veto the first editor close.")
        if mutation.get("result") != "1" or mutation.get("selection_count") != "0":
            raise SelectionLifecycleValidationError(f"{editor} did not mutate selection after close veto.")
        if callback.get("result") != "1" or callback.get("callbacks") != "1":
            raise SelectionLifecycleValidationError(f"{editor} did not deliver the resumed selection callback.")
        if unsubscribed.get("result") != "1" or unsubscribed.get("unsubscribed") != "1":
            raise SelectionLifecycleValidationError(f"{editor} failed to unsubscribe from the resumed callback.")
        if shutdown.get("callbacks") != callback.get("callbacks"):
            raise SelectionLifecycleValidationError(f"{editor} callback count changed after unsubscription.")
        if shutdown.get("callbacks_after_unsubscribe") != "0" or shutdown.get("host_revoked") == "1":
            raise SelectionLifecycleValidationError(f"{editor} delivered callbacks after unsubscription or used host revocation.")
        for marker in ("selection-close-veto-armed", "graceful-window-close-veto-observed",
                       "graceful-window-close-retried"):
            if marker not in process_log:
                raise SelectionLifecycleValidationError(f"{editor} process log lacks live close-veto evidence: {marker}.")
        return

    callbacks = [event for event in events if event["event"] == "callback"]
    unsubscribed_records = [event for event in events if event["event"] == "unsubscribed"]
    host_revoked = shutdown.get("host_revoked") == "1"

    if len(callbacks) == 1:
        if len(unsubscribed_records) != 1 or host_revoked:
            raise SelectionLifecycleValidationError(
                f"{editor} callback path must contain one native unsubscription and no host-revoked shutdown."
            )
        callback = callbacks[0]
        unsubscribed = unsubscribed_records[0]
        if not positions["subscribed"] < names.index("callback") < names.index("unsubscribed") < positions["shutdown"]:
            raise SelectionLifecycleValidationError(
                f"{editor} C++ selection callback/unsubscription events were out of order: {names}."
            )
        if callback.get("result") != "1" or int(callback.get("callbacks", "0")) < 1:
            raise SelectionLifecycleValidationError(f"{editor} did not deliver a selection-change callback.")
        if callback.get("frame") != subscribed.get("frame"):
            raise SelectionLifecycleValidationError(f"{editor} selection callback arrived for a different frame.")
        if callback.get("observer_token") != subscribed.get("observer_token"):
            raise SelectionLifecycleValidationError(f"{editor} callback token differs from registration.")
        if unsubscribed.get("result") != "1" or unsubscribed.get("unsubscribed") != "1":
            raise SelectionLifecycleValidationError(f"{editor} failed to unregister from inside its callback.")
        if unsubscribed.get("observer_token") != subscribed.get("observer_token"):
            raise SelectionLifecycleValidationError(f"{editor} unsubscription token differs from registration.")
        if unsubscribed.get("frame") != subscribed.get("frame"):
            raise SelectionLifecycleValidationError(
                f"{editor} unsubscription record refers to a different editor frame."
            )
        if unsubscribed.get("callbacks") != callback.get("callbacks"):
            raise SelectionLifecycleValidationError(
                f"{editor} unsubscription callback count differs from callback delivery."
            )
        if shutdown.get("callbacks") != unsubscribed.get("callbacks"):
            raise SelectionLifecycleValidationError(f"{editor} callback count changed after unsubscription.")
        return

    if not callbacks and not unsubscribed_records:
        if not host_revoked:
            raise SelectionLifecycleValidationError(
                f"{editor} delivered no callback and did not prove that the host revoked the observer at shutdown."
            )
        if shutdown.get("callbacks") != "0":
            raise SelectionLifecycleValidationError(
                f"{editor} host-revoked shutdown reported an unexpected callback count."
            )
        return

    raise SelectionLifecycleValidationError(
        f"{editor} expected either one callback/unsubscription or a host-revoked no-callback shutdown; "
        f"found callbacks={len(callbacks)}, unsubscriptions={len(unsubscribed_records)}."
    )


def validate_diagnostics(diagnostics_dir: Path, *, require_close_veto: bool = False) -> None:
    """Validate selection-subscription execution in both primary KiCad editors."""
    diagnostics_dir = diagnostics_dir.resolve()
    for editor, editor_kind in EDITOR_LOGS:
        path = diagnostics_dir / f"{editor}-process.log"
        if not path.is_file():
            raise SelectionLifecycleValidationError(f"Missing {editor} process log: {path}")
        validate_editor_process_log(
            editor, editor_kind, path.read_text(encoding="utf-8", errors="replace"),
            require_close_veto=require_close_veto,
        )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("diagnostics_dir", type=Path, help="Directory containing eeschema/pcbnew process logs.")
    parser.add_argument("--require-close-veto", action="store_true",
                        help="Require a live veto/resume/unsubscribe/retry cycle in both editors.")
    args = parser.parse_args(argv)
    try:
        validate_diagnostics(args.diagnostics_dir, require_close_veto=args.require_close_veto)
    except (OSError, SelectionLifecycleValidationError) as error:
        print(f"C++ selection lifecycle validation failed: {error}", file=sys.stderr)
        return 1

    print(
        "PASS: live C++ selection subscription registration, callback, unsubscription and shutdown in both editors."
        if not args.require_close_veto
        else "PASS: live C++ selection subscription retained its token across a vetoed close, resumed, delivered a callback, unsubscribed and allowed close in both editors."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
