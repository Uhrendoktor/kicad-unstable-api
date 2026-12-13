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
    "menu_owner_destroy=1", "menu_lifetime=1", "selection=1", "selection_mutation=1",
    "aui_enumeration=1", "aui_floating=1", "property_grid_typed=1",
    "property_grid_attributes=1", "property_grid_categories=1",
    "property_grid_events=1", "property_grid_changing=1",
    "property_grid_event_owner_cleanup_armed=1", "view_coordinates=1",
    "view_invalids=1", "view_state=1", "view_state_invalids=1",
    "view_navigation=1", "view_navigation_invalids=1", "view_layer_ops=1",
    "view_layer_invalids=1", "aui_pane_serialization=1",
    "aui_pane_maximize=1", "aui_pane_invalids=1",
)


def make_editor_log(editor: str, kind: int) -> str:
    summary = (
        "sheet_path=1" if editor == "eeschema" else "sheet_path=-1",
        "board_counts=1" if editor == "pcbnew" else "board_counts=-1",
        "invalids=1",
    )
    records = [
        f"native-ui-ready|editor={kind}|" + "|".join(NATIVE_FIELDS),
        *(
            [
                "symbol-editor-open-requested|editor=1|player=1|reused=1|shown=1",
                "symbol-editor-ready|editor=3|class_id=1|handle=1|class_name_present=1|"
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
        f"graceful-windows-close-requested|editor={kind}|windows=1",
        f"shutdown|editor={kind}|attached_stale=-1|detached_stale=-1|"
        "property_grid_event_owner_cleanup=1|submenu_stale=-1|selection_observer_cleanup=1",
    ]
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

    def test_accepts_complete_eeschema_and_pcbnew_diagnostics(self) -> None:
        results = validate_diagnostics(self.diagnostics_dir)
        self.assertEqual(len(results), 6)
        self.assertTrue(any("PASS eeschema:" in line for line in results))
        self.assertTrue(any("PASS pcbnew:" in line for line in results))
        self.assertTrue(any("PASS Eeschema Symbol Editor discovery:" in line for line in results))
        self.assertTrue(any("PASS Eeschema Symbol Editor root cleanup:" in line for line in results))

    def test_rejects_missing_symbol_editor_lifecycle_evidence(self) -> None:
        path = self.diagnostics_dir / "eeschema-extension.log"
        content = path.read_text(encoding="utf-8").replace(
            "symbol-editor-ready|editor=3|class_id=1|handle=1|class_name_present=1|"
            "top_level=1|observer=1|canvas=0|view=0",
            "symbol-editor-failed|editor=3|class_id=0",
        )
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "Symbol Editor frame discovery"):
            validate_diagnostics(self.diagnostics_dir)

    def test_rejects_missing_native_ui_capability(self) -> None:
        path = self.diagnostics_dir / "pcbnew-extension.log"
        content = path.read_text(encoding="utf-8").replace("|menu_ops=1", "")
        path.write_text(content, encoding="utf-8")
        with self.assertRaisesRegex(DiagnosticsValidationError, "menu_ops=1"):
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


if __name__ == "__main__":
    unittest.main()
