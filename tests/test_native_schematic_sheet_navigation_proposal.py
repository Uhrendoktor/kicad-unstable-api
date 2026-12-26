"""Regression guards for the exact schematic sheet-navigation boundary."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "native-schematic-sheet-navigation-proposal.md"


class NativeSchematicSheetNavigationProposalTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.document = PROPOSAL.read_text(encoding="utf-8").replace("`", "")

    def test_latest_upstream_audit_is_separate_from_the_accepted_production_pin(self) -> None:
        for phrase in (
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "f1071ac5732b8f95982ed0d2360ede483bc5fa6c",
            "0ddb26684c89ade26b0667bcb0920ddc01bd20d7",
            "one commit and six changed paths",
            "source-only re-verification",
            "does not claim that KUA has built the complete production proxy",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.document)

    def test_focus_on_items_is_exact_path_focus_not_path_only_navigation(self) -> None:
        for phrase in (
            "FocusOnItems accepts a DocumentSpecifier",
            "sheet_path",
            "ResolveFocusItems",
            "GetSheetPathByKIIDPath",
            "rejects an empty item list",
            "fitting item bounds",
            "not a path-only navigate_to_sheet command",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.document)

    def test_exact_path_kiapi_handlers_are_not_exposed_by_internal_request_hook(self) -> None:
        for phrase in (
            "GetSchematicHierarchy and FocusOnItems",
            "registered on API_HANDLER_SCH",
            "HandleInternalApiRequest entry point still unpacks only GenerateNetlistRequest",
            "KIWAY::ProcessApiRequest simply forwards to KIFACE::HandleApiRequest",
            "general API_HANDLER registry",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.document)

    def test_legacy_navigation_remains_filename_first_and_ambiguous(self) -> None:
        for phrase in (
            "MAIL_SCH_NAVIGATE_TO_SHEET",
            "payload as a filename",
            "selects the first SCH_SHEET_PATH",
            "Repeated instances sharing the same SCH_SCREEN remain ambiguous",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.document)

    def test_root_acceptance_is_not_claimed_by_source_audit(self) -> None:
        self.assertIn("No KUA sheet-navigation API, runtime behavior, source pin or root checklist item changes", self.document)


    def test_latest_upstream_delta_does_not_touch_eeschema_navigation_or_dispatch(self) -> None:
        current = self.document.split(
            "## 10. Latest upstream-master re-verification — b720909 (2026-12-25)", 1
        )[1]

        for phrase in (
            "b720909b6cf1e733af35e37b4d6fc0b513bb8731",
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "10 commits / 22 changed paths",
            "api/proto/board/board_commands.proto",
            "pcbnew/api/api_handler_board_collisions.cpp",
            "pcbnew/drc/drc_provider.cpp",
            "pcbnew/drc/drc_rtree.h",
            "pcbnew/pcb_marker.cpp",
            "qa/tests/pcbnew/drc/test_drc_unconnected_items_exclusion_loss.cpp",
            "None of these 22 paths touches Eeschema sheet hierarchy, navigation",
            "eeschema/api/api_handler_sch.cpp",
            "eeschema/tools/sch_navigate_tool.cpp",
            "common/kiway.cpp",
            "common/tool/tool_manager.cpp",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)

    def test_latest_master_does_not_change_the_exact_path_focus_limitations(self) -> None:
        current = self.document.split(
            "## 10. Latest upstream-master re-verification — b720909 (2026-12-25)", 1
        )[1]

        for phrase in (
            "FocusOnItems",
            "at least one valid item",
            "zoom-fits those item bounds",
            "HandleInternalApiRequest",
            "GenerateNetlistRequest",
            "MAIL_SCH_NAVIGATE_TO_SHEET",
            "filename-first",
            "read-only sheet-path snapshots",
            "empty target sheet",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)

    def test_latest_navigation_audit_is_source_only_and_does_not_claim_acceptance(self) -> None:
        current = self.document.split(
            "## 10. Latest upstream-master re-verification — b720909 (2026-12-25)", 1
        )[1]

        for phrase in (
            "source-only re-verification",
            "does not claim that KUA has built or live-tested KiCad master",
            "No KUA API/runtime, source pin or root #3 / consumer #31 acceptance checkbox changes",
            "accepted production pin stays 984d9ebb",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)



    def test_full_upstream_navigation_delta_leaves_exact_path_bridge_unchanged(self) -> None:
        current = self.document.split(
            "## 11. Full navigation dependency re-verification — f1071ac to b720909 (2026-12-26)",
            1,
        )[1]

        for phrase in (
            "f1071ac5732b8f95982ed0d2360ede483bc5fa6c",
            "b720909b6cf1e733af35e37b4d6fc0b513bb8731",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "12 commits / 49 changed paths",
            "dialogs/dialog_lib_fields_table.cpp",
            "dialogs/dialog_symbol_fields_table.cpp",
            "fields_grid_table.cpp",
            "sch_field.cpp",
            "widgets/sch_properties_panel.cpp",
            "field URL/text resolution",
            "api/proto/schematic/schematic_commands.proto",
            "api/proto/common/commands/editor_commands.proto",
            "eeschema/api/api_handler_sch.cpp",
            "eeschema/cross-probing.cpp",
            "eeschema/tools/sch_navigate_tool.cpp",
            "eeschema/sch_edit_frame.cpp",
            "common/kiway.cpp",
            "include/kiway.h",
            "include/kiface_base.h",
            "include/tool/tool_manager.h",
            "common/tool/tool_manager.cpp",
            "GetSchematicHierarchy",
            "FocusOnItems",
            "HandleInternalApiRequest",
            "MAIL_SCH_NAVIGATE_TO_SHEET",
            "read-only snapshots",
            "SCH_ACTIONS::changeSheet",
            "source-only re-verification",
            "does not change the accepted production pin",
            "or close the root #3 / consumer #31 navigation acceptance gate",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)


    def test_latest_master_delta_reaudit_preserves_exact_path_navigation_boundary(self) -> None:
        current = self.document.split(
            "## Current KiCad master delta re-audit — 2026-12-26", 1
        )[1]

        for phrase in (
            "1ed62b5336bb1915348f6e3bf1c2b564a0921b46",
            "c00f0efac3309830e4c27f9150dc68a0b7f4dbe6",
            "23 commits and 45 changed paths",
            "eeschema/sch_sheet.cpp",
            "GetNoConnects()",
            "exact pin/no-connect position",
            "eeschema/tools/sch_navigate_tool.cpp",
            "eeschema/sch_edit_frame.cpp",
            "eeschema/cross-probing.cpp",
            "common/kiway.cpp",
            "include/kiway.h",
            "include/kiface_base.h",
            "filename-based legacy navigation mail",
            "KIID_PATH",
            "does not close the root #3 / consumer #31 navigation acceptance gate",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, current)


if __name__ == "__main__":
    unittest.main()
