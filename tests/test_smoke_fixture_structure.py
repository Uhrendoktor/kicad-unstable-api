"""Guard the live-editor smoke extension's translation-unit boundaries."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / "tests" / "native"
MAX_TRANSLATION_UNIT_LINES = 800

SMOKE_TRANSLATION_UNITS = (
    "test_real_smoke_extension.cpp",
    "real_smoke_test_support.cpp",
    "real_smoke_document_view.cpp",
    "real_smoke_windows.cpp",
    "real_smoke_aui.cpp",
    "real_smoke_menus.cpp",
    "real_smoke_property_grid.cpp",
    "real_smoke_modal_properties.cpp",
)


class SmokeFixtureStructureTests(unittest.TestCase):
    def test_smoke_translation_units_stay_below_the_size_budget(self) -> None:
        for filename in SMOKE_TRANSLATION_UNITS:
            with self.subTest(filename=filename):
                path = NATIVE / filename
                self.assertTrue(path.is_file(), f"Missing smoke translation unit: {path}")
                line_count = len(path.read_text(encoding="utf-8").splitlines())
                self.assertLessEqual(
                    line_count,
                    MAX_TRANSLATION_UNIT_LINES,
                    f"{filename} has {line_count} lines; keep each domain fixture "
                    f"at or below {MAX_TRANSLATION_UNIT_LINES}",
                )

    def test_orchestrator_calls_typed_domain_fixtures(self) -> None:
        source = (NATIVE / "test_real_smoke_extension.cpp").read_text(encoding="utf-8")
        header = (NATIVE / "real_smoke_test_support.h").read_text(encoding="utf-8")

        for function_name in (
            "run_document_view_smoke",
            "run_window_controls_smoke",
            "run_aui_smoke",
            "run_menu_smoke",
            "run_property_grid_smoke",
            "run_modal_properties_smoke",
            "finish_window_smoke",
        ):
            with self.subTest(function_name=function_name):
                self.assertIn(function_name, source)
                self.assertIn(function_name, header)

        for result_type in (
            "DocumentViewResult",
            "WindowSmokeResult",
            "AuiSmokeResult",
            "MenuSmokeResult",
            "PropertyGridSmokeResult",
            "ModalPropertiesSmokeResult",
        ):
            with self.subTest(result_type=result_type):
                self.assertIn(result_type, header)

    def test_modal_properties_smoke_uses_document_owned_items(self) -> None:
        source = (NATIVE / "real_smoke_modal_properties.cpp").read_text(encoding="utf-8")
        for contract in (
            "SCH_EDIT_FRAME*>(context->frame)",
            "PCB_BASE_FRAME*>(context->frame)",
            "screen->Items().OfType(SCH_SYMBOL_T)",
            "board->Footprints().front()",
            "send_properties_double_click",
            "target->GetBoundingBox().Centre()",
            "view->ToScreen(VECTOR2D(world_point))",
            "wxEVT_LEFT_DOWN",
            "wxEVT_LEFT_UP",
            "wxEVT_LEFT_DCLICK",
            "result.input_dispatched",
        ):
            with self.subTest(contract=contract):
                self.assertIn(contract, source)

        self.assertLess(source.index("postMouseEvent(wxEVT_LEFT_DOWN)"),
                        source.index("postMouseEvent(wxEVT_LEFT_UP)"))
        self.assertLess(source.index("postMouseEvent(wxEVT_LEFT_UP)"),
                        source.index("postMouseEvent(wxEVT_LEFT_DCLICK)"))

        for hidden_boundary_call in (
            "new SCH_SYMBOL(",
            "new FOOTPRINT(",
            "schematic_screen->Append(",
            "board->Add(",
            "schematic_screen->Remove(",
            "board->Remove(",
            "selection.Add(target)",
            "target->SetFlags(SELECTED)",
            "target->ClearFlags(SELECTED)",
            "send_properties_key(",
            "wxEVT_CHAR",
        ):
            with self.subTest(hidden_boundary_call=hidden_boundary_call):
                self.assertNotIn(hidden_boundary_call, source)

    def test_modal_properties_fixtures_contain_real_editor_items(self) -> None:
        schematic = (ROOT / "tests" / "fixtures" / "modal_properties_smoke.kicad_sch").read_text(
            encoding="utf-8"
        )
        board = (ROOT / "tests" / "fixtures" / "modal_properties_smoke.kicad_pcb").read_text(
            encoding="utf-8"
        )

        self.assertIn('(symbol (lib_id "Regulator_Linear:LP3982ILD-3.3")', schematic)
        self.assertIn('(footprint "Connector_JST:JST_XH_B2B-XH-A_1x02_P2.50mm_Vertical"', board)
        self.assertIn('(footprint "Resistor_SMD:R_1206_3216Metric"', board)

    def test_on_window_defers_document_smoke_without_blocking_startup(self) -> None:
        source = (NATIVE / "test_real_smoke_extension.cpp").read_text(encoding="utf-8")
        on_window = source.split("void on_window(", maxsplit=1)[1].split("void on_reset(", maxsplit=1)[0]

        self.assertIn("class DeferredSmokeTimer final : public wxTimer", source)
        self.assertIn("g_deferred_smoke_timer.Schedule(*context)", on_window)
        self.assertIn("StartOnce(100)", source)
        self.assertIn("fixture_item_available", source)
        self.assertIn("dismiss_startup_wizard", source)
        self.assertIn("wxDynamicCast(window, wxWizard)", source)
        self.assertIn("wizard->EndModal(wxID_CANCEL)", source)
        self.assertIn("startup-wizard-dismissed", source)
        self.assertIn("run_window_smoke_now(&live_context)", source)
        deferred_timer = source.split(
            "class DeferredSmokeTimer final : public wxTimer", maxsplit=1
        )[1].split("DeferredSmokeTimer g_deferred_smoke_timer", maxsplit=1)[0]
        timer_notify = deferred_timer.split("void Notify() override", maxsplit=1)[1].split("private:", maxsplit=1)[0]
        self.assertLess(
            timer_notify.index("dismiss_startup_wizard()"),
            timer_notify.index("fixture_item_available(live_context)"),
        )
        self.assertNotIn("run_window_smoke_now(context)", on_window)
        self.assertNotIn("wxTheApp->Yield", on_window)

    def test_modal_properties_smoke_proves_first_click_selection_before_double_click(self) -> None:
        source = (NATIVE / "real_smoke_modal_properties.cpp").read_text(encoding="utf-8")

        first_click_record = source.index('record("modal-properties-first-click"')
        second_click = source.index("GetEventHandler()->ProcessEvent(double_click)")
        self.assertIn("wxTheApp->ProcessIdle()", source)
        self.assertIn("probe.first_click_target_selected = target->IsSelected()", source)
        self.assertIn("probe.first_click_contains_target = probe.first_click_contains_target || selected == target", source)
        self.assertIn("wxMouseEvent double_click(wxEVT_LEFT_DCLICK)", source)
        self.assertIn("double_click.SetId(canvas->GetId())", source)
        self.assertIn("GetEventHandler()->ProcessEvent(double_click)", source)
        self.assertIn("second_click_event_processed", source)
        self.assertNotIn("postMouseEvent(wxEVT_LEFT_DCLICK)", source)
        self.assertLess(source.index("postMouseEvent(wxEVT_LEFT_DOWN);"), first_click_record)
        self.assertLess(source.index("postMouseEvent(wxEVT_LEFT_UP);"), first_click_record)
        self.assertLess(first_click_record, second_click)

    def test_no_include_fragment_workaround_is_introduced(self) -> None:
        fragments = (
            list(NATIVE.glob("*real_smoke*.inc"))
            + list(NATIVE.glob("*real_smoke*.ipp"))
            + list(NATIVE.glob("*real_smoke*.inl"))
        )
        self.assertEqual(fragments, [], "Use independently compiled C++ domain fixtures")


if __name__ == "__main__":
    unittest.main()
