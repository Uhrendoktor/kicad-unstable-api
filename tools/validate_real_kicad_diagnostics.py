#!/usr/bin/env python3
"""Validate pinned KiCad Eeschema and PCB Editor smoke diagnostics."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path


NATIVE_UI_FIELDS = (
    "document=1",
    "document_identity=1",
    "canvas_input=1",
    "canvas_move=1",
    "canvas_coordinates=1",
    "canvas_right_down=1",
    "canvas_right_click_passthrough=1",
    "canvas_popup=1",
    "canvas_key_down=1",
    "canvas_unsubscribed=1",
    "canvas_callbacks_stopped=1",
    "menu_ops=1",
    "menu_replace=1",
    "menu_replace_invalids=1",
    "menu_owner_destroy=1",
    "menu_lifetime=1",
    "selection=1",
    "selection_mutation=1",
    "document_focus=1",
    "document_focus_items=1",
    "canvas_item_candidate=1",
    "document_builtin_field_value=1",
    "footprint_scope=1",
    "project_netclasses=1",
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

ACTION_DESCRIPTOR_FIELDS = (
    "count_nonzero=1",
    "descriptor=1",
    "name=1",
    "group=1",
    "scope=1",
    "flags=1",
    "toolbar=1",
    "reserved=1",
    "invalids=1",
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


CANVAS_INPUT_FIELDS = (
    "subscribed=1",
    "hit_test=1",
    "move=1",
    "coordinates=1",
    "pointer_enter=1",
    "pointer_leave=1",
    "enter_coordinates=1",
    "leave_coordinates=1",
    "enter_passed=1",
    "leave_passed=1",
    "right_down=1",
    "popup_timer=1",
    "popup_timer_fired=1",
    "popup_result=1",
    "right_consumed=1",
    "right_pass_down=1",
    "right_pass_up=1",
    "right_pass_native=1",
    "native_right_down=1",
    "native_right_up=1",
    "key_down=1",
    "key_consumed=1",
    "unsubscribed=1",
    "stale_unsubscribe=-1",
    "motion_after_unsubscribe_native=1",
    "callbacks_stopped=1",
    "handler_removed=1",
    "menu_destroyed=1",
    "stale_menu=-1",
    "input_ok=1",
)


MODAL_PROPERTIES_FIELDS = (
    "item=1",
    "observer=1",
    "input=1",
    "first_contains_target=1",
    "first_target_selected=1",
    "second_click_timer_started=1",
    "second_click_callback_entered=1",
    "second_click_canvas_available=1",
    "second_click_mouse_click_sent=1",
    "second_click_event_filter_seen=1",
    "second_click_event_object_is_gl_child=1",
    "second_click_event_position_matched=1",
    "second_click_parent_monitor_registered=1",
    "second_click_parent_event_seen=1",
    "second_click_parent_event_is_gl_child=1",
    "second_click_parent_event_position_matched=1",
    "second_click_parent_monitor_removed=1",
    "dialog=1",
    "class=1",
    "top_level=1",
    "notebook=1",
    "identity=1",
    "close_timer_started=1",
    "close_quasi_modal=1",
    "end_dialog_shim=1",
    "page_selected=1",
    "page_label=1",
    "fixture_selection_preserved=1",
    "dialog_closed=1",
    "dialog_stale=-1",
    "notebook_stale=-1",
    "page_stale=-1",
    "observer_removed=1",
    "watchdog=0",
)

class DiagnosticsValidationError(ValueError):
    """Raised when an editor smoke log omits a required diagnostic."""


def _fields(line: str) -> set[str]:
    return set(line.split("|"))


def _key_values(line: str) -> dict[str, str]:
    values: dict[str, str] = {}
    for part in line.split("|"):
        key, separator, value = part.partition("=")
        if separator:
            values[key] = value
    return values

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


def _validate_editor(
    editor: str, editor_kind: int, lines: list[str], *, allow_modal_skip: bool = False
) -> list[str]:
    matching = _require_record(
        editor, lines, f"native-ui-ready|editor={editor_kind}|", "native UI readiness"
    )

    core_api_lines = _require_record(
        editor, lines, f"core-api-ready|editor={editor_kind}|", "Core capability identity"
    )
    _require_fields(
        editor,
        "Core API identity",
        core_api_lines,
        ("abi_match=1", "editor_kind_match=1", "build_tag_match=1", "log=1"),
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

    canvas_lines = _require_record(
        editor, lines, f"canvas-input-smoke-ok|editor={editor_kind}|", "canvas input and propagation"
    )
    _require_fields(editor, "canvas input", canvas_lines, CANVAS_INPUT_FIELDS)

    action_lines = _require_record(
        editor, lines, f"action-descriptors-ready|editor={editor_kind}|",
        "native action descriptors",
    )
    _require_fields(editor, "action descriptor", action_lines, ACTION_DESCRIPTOR_FIELDS)

    modal_skip_prefix = f"modal-properties-skipped|editor={editor_kind}|"
    modal_skip_lines = [line for line in lines if line.startswith(modal_skip_prefix)]
    modal_ready_prefix = f"modal-properties-ready|editor={editor_kind}|"
    modal_ready_lines = [line for line in lines if line.startswith(modal_ready_prefix)]
    modal_skipped = False

    if modal_skip_lines:
        if not allow_modal_skip or editor != "pcbnew" or editor_kind != 2:
            raise DiagnosticsValidationError(
                f"{editor} modal Properties skip is only permitted for paired PCB cross-probe smoke"
            )
        if len(modal_skip_lines) != 1 or modal_ready_lines:
            raise DiagnosticsValidationError(f"{editor} has conflicting modal Properties evidence")
        modal_skip_values = _key_values(modal_skip_lines[-1])
        if modal_skip_values.get("reason") != "paired-cross-probe-pcb-foreground-conflict":
            raise DiagnosticsValidationError(
                f"{editor} modal Properties skip lacks reason=paired-cross-probe-pcb-foreground-conflict"
            )
        modal_skipped = True
    else:
        modal_lines = _require_record(
            editor, lines, modal_ready_prefix, "real modal Properties dialog"
        )
        modal_line = modal_lines[-1]
        modal_fields = _fields(modal_line)
        missing_modal = [field for field in MODAL_PROPERTIES_FIELDS if field not in modal_fields]
        if missing_modal:
            raise DiagnosticsValidationError(
                f"{editor} modal Properties record lacks {', '.join(missing_modal)}"
            )

    if not modal_skipped:
        modal_values = _key_values(modal_line)
        try:
            first_selection_count = int(modal_values["first_selection_count"])
            page_added = int(modal_values["page_added"])
            page_count_before = int(modal_values["page_count_before"])
            page_count_after = int(modal_values["page_count_after"])
            system_dclick_ms = int(modal_values["second_click_system_dclick_ms"])
            system_dclick_x = int(modal_values["second_click_system_dclick_x"])
            system_dclick_y = int(modal_values["second_click_system_dclick_y"])
            callback_delta_ms = int(modal_values["second_click_callback_delta_ms"])
        except (KeyError, ValueError) as error:
            raise DiagnosticsValidationError(
                f"{editor} modal Properties record contains invalid selection or notebook counts"
            ) from error

        if first_selection_count != 1:
            raise DiagnosticsValidationError(
                f"{editor} first native click selected {first_selection_count} items; expected exactly one"
            )
        if system_dclick_ms <= 0 or system_dclick_x < 0 or system_dclick_y < 0:
            raise DiagnosticsValidationError(
                f"{editor} wx did not report a valid native double-click time/distance threshold"
            )
        if callback_delta_ms < 0 or callback_delta_ms > system_dclick_ms:
            raise DiagnosticsValidationError(
                f"{editor} second platform click callback arrived outside wx double-click time "
                f"(delta={callback_delta_ms} ms, threshold={system_dclick_ms} ms)"
            )
        if page_added <= 0 or page_count_before < 2 or page_count_after != page_count_before + 1:
            raise DiagnosticsValidationError(
                f"{editor} modal Properties notebook page insertion was not observed "
                f"(before={page_count_before}, added={page_added}, after={page_count_after})"
            )

    summary_lines = _require_record(
        editor,
        lines,
        f"document-summary-ready|editor={editor_kind}|",
        "document summary",
    )
    summary_fields = (
        "sheet_path=1" if editor == "eeschema" else "sheet_path=-1",
        "board_counts=1" if editor == "pcbnew" else "board_counts=-1",
        "item_class=1",
        "item_bounds=1",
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
        f"PASS {editor} Core API identity: {core_api_lines[-1]}",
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
        ("opened=1", "reused=1", "class_name=1", "root=1", "invalids=1"),
    )
    ready_lines = _require_record(
        "eeschema", lines, "symbol-editor-ready|editor=3|",
        "Symbol Editor frame discovery",
    )
    _require_fields(
        "eeschema", "Symbol Editor frame", ready_lines,
        ("class_id=1", "handle=1", "open_handle_match=1", "class_name_present=1",
         "top_level=1", "observer=1", "canvas=0", "view=0"),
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


def _validate_cpp_wx_parent_lifecycle(editor: str, editor_kind: int, lines: list[str]) -> list[str]:
    created = _require_record(
        editor, lines, f"cpp-wx-panel-created|editor={editor_kind}|",
        "C++ wxWidgets panel creation",
    )
    _require_fields(
        editor, "C++ wxWidgets panel creation", created,
        ("parent=1", "panel=1", "button=1", "button_clicks=1", "handler_bound=1"),
    )

    clicks = _require_record(
        editor, lines, f"cpp-wx-button-clicked|editor={editor_kind}|",
        "C++ wxWidgets button callback",
    )
    _require_fields(editor, "C++ wxWidgets button callback", clicks, ("clicks=1", "label_updated=1"))

    destroyed = _require_record(
        editor, lines, f"cpp-wx-parent-destroyed|editor={editor_kind}|",
        "C++ wxWidgets borrowed-parent destruction",
    )
    _require_fields(
        editor, "C++ wxWidgets parent destruction", destroyed,
        ("borrowed_parent_stale=1", "parent_handler_revoked=1", "panel_handler_revoked=1",
         "button_handler_revoked=1", "panel_destroy_seen=1", "state_removed=1"),
    )
    return [
        f"PASS {editor} C++ wxWidgets panel/button lifecycle: {created[-1]}",
        f"PASS {editor} C++ wxWidgets borrowed-parent teardown: {destroyed[-1]}",
    ]


def _validate_cpp_wx_shutdown_fallback_probe(editor: str, editor_kind: int, lines: list[str]) -> str:
    probe = _require_record(
        editor, lines, f"cpp-wx-shutdown-fallback-probe|editor={editor_kind}|",
        "C++ wxWidgets live shutdown-fallback cleanup probe",
    )
    _require_fields(
        editor, "C++ wxWidgets shutdown fallback probe", probe,
        ("probe_panels_before=1", "parent_handler_revoked=1", "panel_handler_revoked=1",
         "button_handler_revoked=1", "panel_destroy_requested=1", "panel_destroyed=1",
         "probe_parent_destroy_requested=1", "probe_parent_destroyed=1",
         "borrowed_parent_alive=1", "borrowed_parent_alive_after=1", "state_removed=1"),
    )
    return f"PASS {editor} C++ wxWidgets live shutdown fallback probe: {probe[-1]}"


def _validate_cpp_wx_shutdown(editor: str, lines: list[str]) -> str:
    shutdown = _require_record(
        editor, lines, "cpp-wx-shutdown|editor=0|",
        "C++ wxWidgets extension shutdown cleanup",
    )
    _require_fields(
        editor, "C++ wxWidgets shutdown", shutdown,
        ("active_panels_before_shutdown=0", "active_panels_after_shutdown=0",
         "parent_handlers_revoked=0", "panel_handlers_revoked=0",
         "button_handlers_revoked=0", "panels_destroy_requested=0", "fallback_probe_records_completed=1"),
    )
    return f"PASS {editor} C++ wxWidgets extension shutdown: {shutdown[-1]}"


def _validate_cross_probe(editor: str, editor_kind: int, lines: list[str]) -> list[str]:
    """Require bidirectional native net highlight/clear with no selection/document side effects."""
    events = (
        (
            "cross-probe-forward-highlight-dispatched",
            "cross-probe-reverse-highlight-observed",
            "cross-probe-forward-clear-dispatched",
        )
        if editor == "eeschema"
        else (
            "cross-probe-forward-highlight-observed",
            "cross-probe-reverse-highlight-dispatched",
            "cross-probe-forward-clear-observed",
            "cross-probe-reverse-clear-dispatched",
        )
    )
    for event in events:
        _require_record(
            editor, lines, f"{event}|editor={editor_kind}|",
            f"paired cross-probe stage {event}",
        )

    ready_lines = _require_record(
        editor, lines, f"cross-probe-ready|editor={editor_kind}|",
        "paired net highlight/clear completion",
    )
    values = _key_values(ready_lines[-1])
    try:
        selection_before = int(values["selection_before"])
        selection_after = int(values["selection_after"])
        modified_before = int(values["modified_before"])
        modified_after = int(values["modified_after"])
    except (KeyError, ValueError) as error:
        raise DiagnosticsValidationError(
            f"{editor} cross-probe completion record contains invalid selection/document state"
        ) from error

    if values.get("side_effects") != "1":
        raise DiagnosticsValidationError(
            f"{editor} cross-probe changed selection or document state: {ready_lines[-1]}"
        )
    if selection_before != selection_after or modified_before != modified_after:
        raise DiagnosticsValidationError(
            f"{editor} cross-probe changed selection/document-modified state: {ready_lines[-1]}"
        )
    return [f"PASS {editor} bidirectional native net highlight/clear: {ready_lines[-1]}"]


def _validate_cross_probe_preflight(diagnostics_dir: Path) -> list[str]:
    """Require connected fixture net and live Eeschema netlist response before PCB launch."""
    preflight_path = diagnostics_dir / "cross-probe-netlist-preflight.log"
    if not preflight_path.is_file():
        raise DiagnosticsValidationError(f"Missing schematic connectivity preflight: {preflight_path}")
    matching = [
        line for line in preflight_path.read_text(errors="replace").splitlines()
        if line.startswith("cross-probe-schematic-net-ready|")
    ]
    if not matching:
        raise DiagnosticsValidationError("Schematic export netlist did not confirm KUA_XPROBE_NET.")
    preflight = _key_values(matching[-1])
    try:
        nodes = int(preflight["nodes"])
    except (KeyError, ValueError) as error:
        raise DiagnosticsValidationError("Schematic netlist preflight has an invalid node count.") from error
    if preflight.get("net") != "KUA_XPROBE_NET" or nodes < 2:
        raise DiagnosticsValidationError(
            f"Cross-probe fixture net must have at least two connected pins: {matching[-1]}"
        )

    order_path = diagnostics_dir / "cross-probe-connectivity-init-order.log"
    if not order_path.is_file():
        raise DiagnosticsValidationError(f"Missing cross-probe connectivity order evidence: {order_path}")
    order_text = order_path.read_text(errors="replace")
    if "stage=after-eeschema-native-ui-ready-before-pcb-launch" not in order_text:
        raise DiagnosticsValidationError("Live netlist probe did not run between Eeschema and PCB startup.")
    order_records = [line for line in order_text.splitlines() if line.startswith("stage=")]
    if not order_records:
        raise DiagnosticsValidationError(
            f"Live Eeschema netlist probe emitted no connectivity-order record: {order_text}"
        )
    order_values = _key_values(order_records[-1])
    if (
        order_values.get("stage") != "after-eeschema-native-ui-ready-before-pcb-launch"
        or order_values.get("exit_code") != "0"
        or order_values.get("present") != "1"
    ):
        raise DiagnosticsValidationError(
            f"Live Eeschema netlist probe failed to find KUA_XPROBE_NET: {order_text}"
        )

    probe_path = diagnostics_dir / "live-schematic-netlist-probe.log"
    if not probe_path.is_file():
        raise DiagnosticsValidationError(f"Missing live schematic netlist probe log: {probe_path}")
    probe_text = probe_path.read_text(errors="replace")
    if "live-api-netlist-probe|" not in probe_text or "net=KUA_XPROBE_NET|present=1" not in probe_text:
        raise DiagnosticsValidationError(
            f"Live KIAPI netlist response did not confirm KUA_XPROBE_NET: {probe_text}"
        )
    return [
        f"PASS schematic fixture connectivity preflight: {matching[-1]}",
        "PASS live Eeschema KIAPI netlist probe ran after Eeschema readiness and before PCB launch.",
    ]


def validate_diagnostics(
    diagnostics_dir: Path,
    require_cpp_wx_lifecycle: bool = False,
    paired_cross_probe: bool = False,
) -> list[str]:
    """Validate primary editor diagnostics and, optionally, paired native net cross-probe."""
    results: list[str] = []
    preflight_exists = (diagnostics_dir / "cross-probe-netlist-preflight.log").is_file()
    if paired_cross_probe:
        results.extend(_validate_cross_probe_preflight(diagnostics_dir))
    elif preflight_exists:
        raise DiagnosticsValidationError(
            "Paired cross-probe evidence is present; rerun validation with paired_cross_probe=True."
        )
    for editor, editor_kind in (("eeschema", 1), ("pcbnew", 2)):
        path = diagnostics_dir / f"{editor}-extension.log"
        if not path.is_file():
            raise DiagnosticsValidationError(f"Missing editor diagnostics: {path}")
        lines = path.read_text(errors="replace").splitlines()
        results.extend(
            _validate_editor(
                editor, editor_kind, lines,
                allow_modal_skip=paired_cross_probe and editor == "pcbnew",
            )
        )
        if paired_cross_probe:
            results.extend(_validate_cross_probe(editor, editor_kind, lines))
        if require_cpp_wx_lifecycle:
            results.extend(_validate_cpp_wx_parent_lifecycle(editor, editor_kind, lines))
            results.append(_validate_cpp_wx_shutdown_fallback_probe(editor, editor_kind, lines))
            results.append(_validate_cpp_wx_shutdown(editor, lines))
        if editor == "eeschema":
            results.extend(_validate_symbol_editor(lines))
            if require_cpp_wx_lifecycle:
                results.extend(_validate_cpp_wx_parent_lifecycle(editor, 3, lines))
    return results


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("diagnostics_dir", type=Path)
    parser.add_argument(
        "--require-cpp-wx-lifecycle",
        action="store_true",
        help="Require the live C++ wxWidgets example's panel, button, parent-destroy and shutdown diagnostics.",
    )
    parser.add_argument(
        "--paired-cross-probe",
        action="store_true",
        help="Require live schematic netlist preflight and bidirectional net highlight/clear evidence.",
    )
    args = parser.parse_args(argv)

    try:
        for message in validate_diagnostics(
            args.diagnostics_dir,
            require_cpp_wx_lifecycle=args.require_cpp_wx_lifecycle,
            paired_cross_probe=args.paired_cross_probe,
        ):
            print(message)
    except (OSError, DiagnosticsValidationError) as error:
        print(f"diagnostic validation failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
