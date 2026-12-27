"""Tests for pinned KiCad live-editor diagnostic validation."""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

REPOSITORY_ROOT = Path(__file__).resolve().parents[1]
if str(REPOSITORY_ROOT) not in sys.path:
    sys.path.insert(0, str(REPOSITORY_ROOT))

from tools.validate_real_kicad_diagnostics import (
    DiagnosticsValidationError,
    validate_diagnostics,
)


NATIVE_FIELDS = (
    "document=1", "document_identity=1", "menu_ops=1", "menu_replace=1", "menu_replace_invalids=1",
    "menu_owner_destroy=1", "menu_lifetime=1", "selection=1", "selection_mutation=1", "document_focus=1", "actions=1",
    "document_focus_items=1",
    "canvas_item_candidate=1",
    "document_builtin_field_value=1",
    "footprint_scope=1",
    "project_netclasses=1",
    "aui_enumeration=1", "aui_floating=1", "property_grid_typed=1",
    "property_grid_attributes=1", "property_grid_categories=1",
    "property_grid_events=1", "property_grid_changing=1",
    "property_grid_event_owner_cleanup_armed=1", "canvas_input=1", "canvas_move=1",
    "canvas_coordinates=1", "canvas_right_down=1", "canvas_right_click_passthrough=1", "canvas_popup=1",
    "canvas_key_down=1", "canvas_unsubscribed=1", "canvas_callbacks_stopped=1",
    "view_coordinates=1",
    "view_invalids=1", "view_state=1", "view_state_invalids=1",
    "view_navigation=1", "view_navigation_invalids=1", "view_layer_ops=1",
    "view_layer_invalids=1", "aui_pane_serialization=1",
    "aui_pane_maximize=1", "aui_pane_invalids=1",
)


def make_editor_log(editor: str, kind: int) -> str:
    summary = (
        "sheet_path=1" if editor == "eeschema" else "sheet_path=-1",
        "board_counts=1" if editor == "pcbnew" else "board_counts=-1",
        "item_class=1",
        "item_bounds=1",
        "invalids=1",
    )
    records = [
        f"core-api-ready|editor={kind}|abi_match=1|editor_kind_match=1|build_tag_match=1|log=1",
        f"native-ui-ready|editor={kind}|" + "|".join(NATIVE_FIELDS),
        f"action-descriptors-ready|editor={kind}|count_nonzero=1|descriptor=1|name=1|group=1|"
        "scope=1|flags=1|toolbar=1|reserved=1|invalids=1",
        f"modal-properties-ready|editor={kind}|item=1|observer=1|input=1|"
        "first_selection_count=1|first_contains_target=1|first_target_selected=1|"
        "second_click_timer_started=1|second_click_callback_entered=1|"
        "second_click_canvas_available=1|second_click_mouse_click_sent=1|"
        "second_click_mouse_down_seen=1|second_click_mouse_up_seen=1|"
        "second_click_event_filter_seen=1|second_click_event_object_is_gl_child=1|"
        "second_click_event_position_matched=1|second_click_parent_monitor_registered=1|"
        "second_click_parent_event_seen=1|second_click_parent_event_is_gl_child=1|"
        "second_click_parent_event_position_matched=1|second_click_parent_monitor_removed=1|"
        "second_click_system_dclick_ms=500|"
        "second_click_system_dclick_x=8|second_click_system_dclick_y=8|"
        "second_click_callback_delta_ms=150|"
        "dialog=1|class=1|top_level=1|notebook=1|identity=1|"
        "close_timer_started=1|close_quasi_modal=1|end_dialog_shim=1|"
        "page_count_before=6|page_added=6|page_count_after=7|page_selected=1|page_label=1|"
        "fixture_selection_preserved=1|dialog_closed=1|dialog_stale=-1|notebook_stale=-1|page_stale=-1|"
        "observer_removed=1|watchdog=0",
        *(
            [
                "symbol-editor-open-requested|editor=1|opened=1|reused=1|class_name=1|root=1|invalids=1",
                "symbol-editor-ready|editor=3|class_id=1|handle=1|open_handle_match=1|class_name_present=1|"
                "top_level=1|observer=1|canvas=0|view=0",
                "symbol-editor-destroyed|editor=3|destroy_events=1|root_stale=-1|observer_stale=-1",
            ]
            if editor == "eeschema"
            else []
        ),
        f"submenu-ready|editor={kind}|append=1|insert=1|delete=1|"
        "parent_destroy=1|owner_destroy=1|invalids=1",
        f"selection-ready|editor={kind}|count_nonnegative=1|identity=1|"
        "class_match=1|uuid_match=1|document_uuid=1|sheet_path=1|"
        "invalids=1|restore=1|items=1|observer=1|primary_changed=1|"
        "primary_reentrant_unbind=1|primary_stale=1|primary_count=1|"
        "secondary_changed_after_unbind=1|secondary_count_after_remove=1",
        f"aui-config-ready|editor={kind}|caption=1|sizes=1|floating=1|flags=1|"
        "snapshot=1|compat=1|toolbar=1|redock=1|redock_invalids=1|redock_restore=1|"
        "redock_center=1|redock_float=1|redock_float_restore=1|default_preserves_toolbar=1|center=1|"
        "default=1|maximize=1|restore=1|icon_set=1|icon_clear=1|advanced=1|"
        "advanced_invalids=1|serialization_invalids=1|invalids=1",
        f"overlay-ready|editor={kind}|segment=1|arc=1|polygon=1|polyline=1|"
        "bitmap_text=1|overlay_invalids=1",
        f"document-summary-ready|editor={kind}|" + "|".join(summary),
        f"canvas-input-smoke-ok|editor={kind}|subscribed=1|hit_test=1|move=1|coordinates=1|"
        "pointer_enter=1|pointer_leave=1|enter_coordinates=1|leave_coordinates=1|enter_passed=1|"
        "leave_passed=1|enter_event_result=0|leave_event_result=0|right_down=1|popup_timer=1|"
        "popup_timer_fired=1|popup_result=1|right_consumed=1|right_pass_down=1|right_pass_up=1|"
        "right_pass_native=1|native_right_down=1|native_right_up=1|"
        "key_down=1|key_consumed=1|unsubscribed=1|stale_unsubscribe=-1|"
        "motion_after_unsubscribe_native=1|callbacks_stopped=1|handler_removed=1|"
        "menu_destroyed=1|stale_menu=-1|input_ok=1",
        f"graceful-windows-close-requested|editor={kind}|windows=1",
        f"shutdown|editor={kind}|attached_stale=-1|detached_stale=-1|"
        "property_grid_event_owner_cleanup=1|submenu_stale=-1|selection_observer_cleanup=1",
    ]
    for lifecycle_kind in ((1, 3) if editor == "eeschema" else (kind,)):
        records.extend([
            f"cpp-wx-panel-created|editor={lifecycle_kind}|parent=1|panel=1|button=1|button_clicks=1|handler_bound=1",
            f"cpp-wx-button-clicked|editor={lifecycle_kind}|clicks=1|label_updated=1",
            f"cpp-wx-parent-destroyed|editor={lifecycle_kind}|borrowed_parent_stale=1|"
            "parent_handler_revoked=1|panel_handler_revoked=1|button_handler_revoked=1|"
            "panel_destroy_seen=1|state_removed=1",
        ])
    records.append(
        f"cpp-wx-shutdown-fallback-probe|editor={kind}|probe_panels_before=1|"
        "parent_handler_revoked=1|panel_handler_revoked=1|button_handler_revoked=1|"
        "panel_destroy_requested=1|panel_destroyed=1|probe_parent_destroy_requested=1|"
        "probe_parent_destroyed=1|borrowed_parent_alive=1|borrowed_parent_alive_after=1|"
        "state_removed=1|poll_attempts=2"
    )
    records.append(
        "cpp-wx-shutdown|editor=0|active_panels_before_shutdown=0|active_panels_after_shutdown=0|"
        "parent_handlers_revoked=0|panel_handlers_revoked=0|button_handlers_revoked=0|"
        "panels_destroy_requested=0|fallback_probe_records_completed=1"
    )
    return "\n".join(records) + "\n"


class RealKiCadDiagnosticsTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp_dir = tempfile.TemporaryDirectory()
        self.diagnostics_dir = Path(self.temp_dir.name)
        (self.diagnostics_dir / "eeschema-extension.log").write_text(
            make_editor_log("eeschema", 1), encoding="utf-8"
        )
        (self.diagnostics_dir / "pcbnew-extension.log").write_text(
            make_editor_log("pcbnew", 2), encoding="utf-8"
        )

    def tearDown(self) -> None:
        self.temp_dir.cleanup()



    def _write_paired_cross_probe_evidence(self):
        for editor, kind in (("eeschema", 1), ("pcbnew", 2)):
            path = self.diagnostics_dir / f"{editor}-extension.log"
            lines = path.read_text(encoding="utf-8").splitlines()
            if editor == "pcbnew":
                lines = [line for line in lines if not line.startswith("modal-properties-ready|")]
                lines.append(
                    "modal-properties-skipped|editor=2|reason=paired-cross-probe-pcb-foreground-conflict"
                )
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
                lines.append(f"{event}|editor={kind}|result=1")
            lines.append(
                f"cross-probe-ready|editor={kind}|phase=2|selection_before=0|selection_after=0|"
                "modified_before=0|modified_after=0|side_effects=1"
            )
            path.write_text("\n".join(lines) + "\n", encoding="utf-8")

        (self.diagnostics_dir / "cross-probe-netlist-preflight.log").write_text(
            "cross-probe-schematic-net-ready|net=KUA_XPROBE_NET|nodes=2\n",
            encoding="utf-8",
        )
        (self.diagnostics_dir / "cross-probe-connectivity-init-order.log").write_text(
            "stage=after-eeschema-native-ui-ready-before-pcb-launch|exit_code=0|present=1\n",
            encoding="utf-8",
        )
        (self.diagnostics_dir / "live-schematic-netlist-probe.log").write_text(
            "live-api-netlist-probe|net=KUA_XPROBE_NET|present=1|item_count=2\n",
            encoding="utf-8",
        )

    def test_accepts_paired_cross_probe_highlight_clear_and_preflight(self):
        self._write_paired_cross_probe_evidence()
        result = validate_diagnostics(self.diagnostics_dir, paired_cross_probe=True)
        self.assertTrue(any("PASS eeschema bidirectional native net" in line for line in result))
        self.assertTrue(any("PASS pcbnew bidirectional native net" in line for line in result))
        self.assertTrue(any("live Eeschema KIAPI netlist probe" in line for line in result))

    def test_rejects_paired_cross_probe_that_changes_selection(self):
        self._write_paired_cross_probe_evidence()
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "selection_before=0|selection_after=0",
            "selection_before=0|selection_after=1",
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "changed selection/document-modified state"):
            validate_diagnostics(self.diagnostics_dir, paired_cross_probe=True)

    def test_rejects_paired_cross_probe_without_live_netlist_confirmation(self):
        self._write_paired_cross_probe_evidence()
        (self.diagnostics_dir / "live-schematic-netlist-probe.log").write_text(
            "live-api-netlist-probe|net=KUA_XPROBE_NET|present=0|item_count=0\n",
            encoding="utf-8",
        )
        with self.assertRaisesRegex(DiagnosticsValidationError, "did not confirm KUA_XPROBE_NET"):
            validate_diagnostics(self.diagnostics_dir, paired_cross_probe=True)

    def test_rejects_pcb_modal_skip_outside_paired_cross_probe(self):
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8")
        modal = next(line for line in content.splitlines() if line.startswith("modal-properties-ready|"))
        path.write_text(content.replace(
            modal,
            "modal-properties-skipped|editor=2|reason=paired-cross-probe-pcb-foreground-conflict",
        ), encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "skip is only permitted"):
            validate_diagnostics(self.diagnostics_dir)

    def test_accepts_complete_eeschema_and_pcbnew_diagnostics(self) -> None:
        results = validate_diagnostics(self.diagnostics_dir)
        self.assertEqual(len(results), 8)
        self.assertTrue(any("PASS eeschema Core API identity:" in line for line in results))
        self.assertTrue(any("PASS pcbnew Core API identity:" in line for line in results))
        self.assertTrue(any("PASS eeschema:" in line for line in results))
        self.assertTrue(any("PASS pcbnew:" in line for line in results))
        self.assertTrue(any("PASS Eeschema Symbol Editor discovery:" in line for line in results))
        self.assertTrue(any("PASS Eeschema Symbol Editor root cleanup:" in line for line in results))

    def test_rejects_missing_core_api_identity_evidence(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "core-api-ready|editor=1|abi_match=1|editor_kind_match=1|build_tag_match=1|log=1",
            "core-api-failed|editor=1|abi_match=0|editor_kind_match=1|build_tag_match=1|log=1",
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "Core capability identity"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_mismatched_core_build_tag(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "build_tag_match=1", "build_tag_match=0"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "build_tag_match=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_accepts_cpp_wx_parent_and_shutdown_lifecycle(self) -> None:
        results = validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)
        self.assertTrue(any("C++ wxWidgets borrowed-parent teardown" in line for line in results))
        self.assertTrue(any("C++ wxWidgets extension shutdown" in line for line in results))
        self.assertTrue(any("C++ wxWidgets live shutdown fallback probe" in line for line in results))

    def test_rejects_cpp_wx_parent_handle_that_is_not_stale(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("borrowed_parent_stale=1", "borrowed_parent_stale=0")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "borrowed_parent_stale=1"):
            validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)

    def test_rejects_cpp_wx_parent_that_did_not_observe_panel_destruction(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("panel_destroy_seen=1", "panel_destroy_seen=0", 1)
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "panel_destroy_seen=1"):
            validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)

    def test_rejects_cpp_wx_parent_that_did_not_revoke_its_destroy_handler(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("parent_handler_revoked=1", "parent_handler_revoked=0", 1)
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "parent_handler_revoked=1"):
            validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)

    def test_rejects_cpp_wx_parent_that_did_not_revoke_child_handlers(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace("button_handler_revoked=1", "button_handler_revoked=0", 1)
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "button_handler_revoked=1"):
            validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)

    def test_rejects_missing_cpp_wx_shutdown_fallback_probe(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "cpp-wx-shutdown-fallback-probe|editor=2|probe_panels_before=1|",
            "cpp-wx-shutdown-fallback-missing|editor=2|probe_panels_before=1|",
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "shutdown-fallback cleanup probe"):
            validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)

    def test_rejects_cpp_wx_shutdown_fallback_when_probe_parent_survives(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("probe_parent_destroyed=1", "probe_parent_destroyed=0")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "probe_parent_destroyed=1"):
            validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)

    def test_rejects_cpp_wx_shutdown_fallback_when_destroy_was_not_accepted(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("panel_destroy_requested=1", "panel_destroy_requested=0")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "panel_destroy_requested=1"):
            validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)

    def test_rejects_cpp_wx_shutdown_fallback_before_deferred_destroy_completed(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("panel_destroyed=1", "panel_destroyed=0")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "panel_destroyed=1"):
            validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)

    def test_rejects_cpp_wx_fallback_when_borrowed_parent_dies_before_child(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "borrowed_parent_alive_after=1", "borrowed_parent_alive_after=0"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "borrowed_parent_alive_after=1"):
            validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)

    def test_rejects_cpp_wx_shutdown_before_fallback_probe_record(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "fallback_probe_records_completed=1", "fallback_probe_records_completed=0"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "fallback_probe_records_completed=1"):
            validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)

    def test_rejects_cpp_wx_shutdown_with_live_panels(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "active_panels_before_shutdown=0", "active_panels_before_shutdown=1"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "active_panels_before_shutdown=0"):
            validate_diagnostics(self.diagnostics_dir, require_cpp_wx_lifecycle=True)

    def test_rejects_missing_symbol_editor_lifecycle_evidence(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "symbol-editor-ready|editor=3|class_id=1|handle=1|open_handle_match=1|class_name_present=1|"
            "top_level=1|observer=1|canvas=0|view=0",
            "symbol-editor-failed|editor=3|class_id=0",
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "Symbol Editor frame discovery"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_action_descriptor_evidence(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "action-descriptors-ready|editor=1|count_nonzero=1|descriptor=1|name=1|group=1|"
            "scope=1|flags=1|toolbar=1|reserved=1|invalids=1",
            "action-descriptors-failed|editor=1|count_nonzero=0",
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "native action descriptors"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_native_ui_capability(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("|menu_ops=1", "")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "menu_ops=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_native_canvas_input_evidence(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("|canvas_input=1", "")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "canvas_input=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_canvas_right_click_passthrough_evidence(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("|canvas_right_click_passthrough=1", "")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "canvas_right_click_passthrough=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_canvas_right_click_not_forwarded_to_native_handlers(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("|right_pass_native=1", "|right_pass_native=0")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "right_pass_native=1"):
            validate_diagnostics(self.diagnostics_dir)

    # Delivery is asserted via the downstream wx sentinel, not the dispatch return value.
    def test_rejects_missing_native_motion_after_unsubscribe(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("|motion_after_unsubscribe_native=1", "")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "motion_after_unsubscribe_native=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_canvas_item_candidate_evidence(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|canvas_item_candidate=1|", "|canvas_item_candidate=0|"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "canvas_item_candidate=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_document_focus_evidence(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace("|document_focus=1|", "|document_focus=0|")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "document_focus=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_multi_item_focus_evidence(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("|document_focus_items=1|", "|document_focus_items=0|")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "document_focus_items=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_builtin_field_value_evidence(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|document_builtin_field_value=1|", "|document_builtin_field_value=0|"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "document_builtin_field_value=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_footprint_field_scope_evidence(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace("|footprint_scope=1|", "|footprint_scope=0|")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "footprint_scope=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_document_item_class_evidence(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace("|item_class=1|", "|item_class=0|")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "item_class=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_empty_selection(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace("items=1", "items=0")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "non-empty selection"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_selection_observer_lifecycle_evidence(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("|primary_reentrant_unbind=1", "")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "primary_reentrant_unbind=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_shutdown_without_handle_invalidation(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("|submenu_stale=-1", "")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "submenu_stale=-1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_shutdown_without_selection_observer_cleanup(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("|selection_observer_cleanup=1", "")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "selection_observer_cleanup=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_editor_log(self) -> None:
        (self.diagnostics_dir / "pcbnew-extension.log").unlink()
        with self.assertRaisesRegex(DiagnosticsValidationError, "Missing editor diagnostics"):
            validate_diagnostics(self.diagnostics_dir)


    def test_rejects_missing_modal_properties_dialog_evidence(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace("|notebook=1", "")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "notebook=1"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_without_native_first_click_selection(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|first_contains_target=1", "|first_contains_target=0"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "first_contains_target=1"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_when_second_click_timer_did_not_start(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|second_click_timer_started=1", "|second_click_timer_started=0"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "second_click_timer_started=1"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_when_second_click_callback_never_entered(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|second_click_callback_entered=1", "|second_click_callback_entered=0"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "second_click_callback_entered=1"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_when_second_click_canvas_is_unavailable(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|second_click_canvas_available=1", "|second_click_canvas_available=0"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "second_click_canvas_available=1"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_when_second_platform_click_was_not_sent(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|second_click_mouse_click_sent=1", "|second_click_mouse_click_sent=0"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "second_click_mouse_click_sent=1"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_when_event_filter_did_not_see_canvas_event(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|second_click_event_filter_seen=1", "|second_click_event_filter_seen=0"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "second_click_event_filter_seen=1"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_when_native_double_click_is_not_from_gl_canvas_child(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|second_click_event_object_is_gl_child=1",
            "|second_click_event_object_is_gl_child=0",
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "second_click_event_object_is_gl_child=1"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_when_parent_gal_handler_did_not_receive_posted_double_click(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|second_click_parent_event_seen=1",
            "|second_click_parent_event_seen=0",
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "second_click_parent_event_seen=1"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_when_platform_click_exceeds_system_double_click_time(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|second_click_callback_delta_ms=150",
            "|second_click_callback_delta_ms=600",
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "outside wx double-click time"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_when_event_coordinates_do_not_match_target(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|second_click_event_position_matched=1",
            "|second_click_event_position_matched=0",
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "second_click_event_position_matched=1"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_notebook_page_count_without_increment(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|page_count_after=7", "|page_count_after=6"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "page insertion was not observed"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_closed_before_quasi_modal_loop(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|close_quasi_modal=1", "|close_quasi_modal=0"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "close_quasi_modal=1"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_dialog_when_fixture_selection_is_not_preserved(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "|fixture_selection_preserved=1", "|fixture_selection_preserved=0"
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(
            DiagnosticsValidationError, "fixture_selection_preserved=1"
        ):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_modal_properties_handles_that_survive_dialog_close(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("|page_stale=-1", "|page_stale=1")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "page_stale=-1"):
            validate_diagnostics(self.diagnostics_dir)

if __name__ == "__main__":
    unittest.main()
