#!/usr/bin/env python3
"""Validate pinned KiCad Eeschema and PCB Editor smoke diagnostics."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path


NATIVE_UI_FIELDS = (
    "document=1",
    "document_identity=1",
    "menu_ops=1",
    "menu_replace=1",
    "menu_replace_invalids=1",
    "menu_owner_destroy=1",
    "menu_lifetime=1",
    "selection=1",
    "selection_mutation=1",
    "aui_enumeration=1",
    "aui_floating=1",
    "property_grid_typed=1",
    "property_grid_attributes=1",
    "property_grid_categories=1",
    "property_grid_events=1",
    "property_grid_changing=1",
    "property_grid_event_owner_cleanup_armed=1",
    "view_coordinates=1",
    "view_invalids=1",
    "view_state=1",
    "view_state_invalids=1",
    "view_navigation=1",
    "view_navigation_invalids=1",
    "view_layer_ops=1",
    "view_layer_invalids=1",
    "aui_pane_serialization=1",
    "aui_pane_maximize=1",
    "aui_pane_invalids=1",
)

SUBMENU_FIELDS = (
    "append=1",
    "insert=1",
    "delete=1",
    "parent_destroy=1",
    "owner_destroy=1",
    "invalids=1",
)

SELECTION_FIELDS = (
    "count_nonnegative=1",
    "identity=1",
    "class_match=1",
    "uuid_match=1",
    "document_uuid=1",
    "sheet_path=1",
    "invalids=1",
    "restore=1",
    "observer=1",
    "primary_changed=1",
    "primary_reentrant_unbind=1",
    "primary_stale=1",
    "primary_count=1",
    "secondary_changed_after_unbind=1",
    "secondary_count_after_remove=1",
)

AUI_CONFIG_FIELDS = (
    "caption=1",
    "sizes=1",
    "floating=1",
    "flags=1",
    "snapshot=1",
    "compat=1",
    "toolbar=1",
    "redock=1",
    "redock_invalids=1",
    "redock_restore=1",
    "redock_center=1",
    "redock_float=1",
    "redock_float_restore=1",
    "default_preserves_toolbar=1",
    "center=1",
    "default=1",
    "maximize=1",
    "restore=1",
    "icon_set=1",
    "icon_clear=1",
    "advanced=1",
    "advanced_invalids=1",
    "serialization_invalids=1",
    "invalids=1",
)

OVERLAY_FIELDS = (
    "segment=1",
    "arc=1",
    "polygon=1",
    "polyline=1",
    "bitmap_text=1",
    "overlay_invalids=1",
)


class DiagnosticsValidationError(ValueError):
    """Raised when an editor smoke log omits a required diagnostic."""


def _fields(line: str) -> set[str]:
    return set(line.split("|"))


def _require_record(
    editor: str,
    lines: list[str],
    prefix: str,
    description: str,
) -> list[str]:
    matches = [line for line in lines if line.startswith(prefix)]
    if not matches:
        raise DiagnosticsValidationError(
            f"{editor} did not record {description} ({prefix})"
        )
    return matches


def _require_fields(
    editor: str,
    description: str,
    lines: list[str],
    required: tuple[str, ...],
) -> None:
    available = set().union(*(_fields(line) for line in lines))
    missing = [field for field in required if field not in available]
    if missing:
        raise DiagnosticsValidationError(
            f"{editor} {description} record lacks {', '.join(missing)}"
        )


def _validate_editor(editor: str, editor_kind: int, lines: list[str]) -> list[str]:
    matching = _require_record(
        editor, lines, f"native-ui-ready|editor={editor_kind}|", "native UI readiness"
    )

    submenu_lines = _require_record(
        editor, lines, f"submenu-ready|editor={editor_kind}|", "submenu readiness"
    )
    _require_fields(editor, "submenu", submenu_lines, SUBMENU_FIELDS)

    selection_lines = _require_record(
        editor, lines, f"selection-ready|editor={editor_kind}|", "selection readiness"
    )
    selection_fields = _fields(selection_lines[-1])
    missing_selection = [field for field in SELECTION_FIELDS if field not in selection_fields]
    if missing_selection:
        raise DiagnosticsValidationError(
            f"{editor} selection record lacks {', '.join(missing_selection)}"
        )
    if "items=0" in selection_fields:
        raise DiagnosticsValidationError(
            f"{editor} smoke did not exercise a non-empty selection"
        )

    aui_lines = _require_record(
        editor, lines, f"aui-config-ready|editor={editor_kind}|", "AUI configuration"
    )
    _require_fields(editor, "AUI config", aui_lines, AUI_CONFIG_FIELDS)

    overlay_lines = _require_record(
        editor, lines, f"overlay-ready|editor={editor_kind}|", "overlay readiness"
    )
    _require_fields(editor, "overlay", overlay_lines, OVERLAY_FIELDS)
    _require_fields(editor, "native-ui-ready", matching, NATIVE_UI_FIELDS)

    summary_lines = _require_record(
        editor,
        lines,
        f"document-summary-ready|editor={editor_kind}|",
        "document summary",
    )
    summary_fields = (
        "sheet_path=1" if editor == "eeschema" else "sheet_path=-1",
        "board_counts=1" if editor == "pcbnew" else "board_counts=-1",
        "invalids=1",
    )
    _require_fields(editor, "document summary", summary_lines, summary_fields)

    shutdown_lines = _require_record(
        editor, lines, f"shutdown|editor={editor_kind}|", "extension shutdown"
    )
    _require_record(
        editor,
        lines,
        f"graceful-windows-close-requested|editor={editor_kind}|",
        "graceful top-level window close",
    )
    shutdown_fields = _fields(shutdown_lines[-1])
    shutdown_required = (
        "attached_stale=-1",
        "detached_stale=-1",
        "property_grid_event_owner_cleanup=1",
        "submenu_stale=-1",
        "selection_observer_cleanup=1",
    )
    missing_shutdown = [field for field in shutdown_required if field not in shutdown_fields]
    if missing_shutdown:
        raise DiagnosticsValidationError(
            f"{editor} shutdown record lacks {', '.join(missing_shutdown)}"
        )

    return [
        f"PASS {editor}: {matching[-1]}",
        f"PASS {editor} graceful KIFACE shutdown: {shutdown_lines[-1]}",
    ]


def _validate_symbol_editor(lines: list[str]) -> list[str]:
    open_lines = _require_record(
        "eeschema", lines, "symbol-editor-open-requested|editor=1|",
        "native Symbol Editor player open/reuse",
    )
    _require_fields(
        "eeschema", "Symbol Editor player", open_lines,
        ("player=1", "reused=1", "shown=1"),
    )
    ready_lines = _require_record(
        "eeschema", lines, "symbol-editor-ready|editor=3|",
        "Symbol Editor frame discovery",
    )
    _require_fields(
        "eeschema", "Symbol Editor frame", ready_lines,
        ("class_id=1", "handle=1", "class_name_present=1", "top_level=1",
         "observer=1", "canvas=0", "view=0"),
    )
    destroyed_lines = _require_record(
        "eeschema", lines, "symbol-editor-destroyed|editor=3|",
        "Symbol Editor root destruction and handle invalidation",
    )
    _require_fields(
        "eeschema", "Symbol Editor destruction", destroyed_lines,
        ("destroy_events=1", "root_stale=-1", "observer_stale=-1"),
    )
    return [
        f"PASS Eeschema Symbol Editor discovery: {ready_lines[-1]}",
        f"PASS Eeschema Symbol Editor root cleanup: {destroyed_lines[-1]}",
    ]


def validate_diagnostics(diagnostics_dir: Path) -> list[str]:
    """Validate both primary editor logs and Eeschema's Symbol Editor player."""
    results: list[str] = []
    for editor, editor_kind in (("eeschema", 1), ("pcbnew", 2)):
        path = diagnostics_dir / f"{editor}-extension.log"
        if not path.is_file():
            raise DiagnosticsValidationError(f"Missing editor diagnostics: {path}")
        lines = path.read_text(errors="replace").splitlines()
        results.extend(_validate_editor(editor, editor_kind, lines))
        if editor == "eeschema":
            results.extend(_validate_symbol_editor(lines))
    return results


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("diagnostics_dir", type=Path)
    args = parser.parse_args(argv)

    try:
        for message in validate_diagnostics(args.diagnostics_dir):
            print(message)
    except (OSError, DiagnosticsValidationError) as error:
        print(f"diagnostic validation failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
