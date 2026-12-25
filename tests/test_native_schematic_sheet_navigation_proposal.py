"""Regression guards for the exact schematic sheet-navigation boundary."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "native-schematic-sheet-navigation-proposal.md"
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"


class NativeSchematicSheetNavigationProposalTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.document = PROPOSAL.read_text(encoding="utf-8").replace("`", "")
        cls.header = HEADER.read_text(encoding="utf-8")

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

    def test_current_kua_sheet_path_apis_are_read_only_snapshots(self) -> None:
        self.assertIn("ui_schematic_get_sheet_path_count", self.header)
        self.assertIn("ui_schematic_get_sheet_path_at", self.header)
        self.assertNotIn("ui_schematic_navigate_to_sheet", self.header)
        self.assertIn("There is no KUA path setter or navigation function", self.document)

    def test_root_acceptance_is_not_claimed_by_source_audit(self) -> None:
        self.assertIn("No KUA sheet-navigation API, runtime behavior, source pin or root checklist item changes", self.document)

    def test_current_master_delta_preserves_the_navigation_boundary(self) -> None:
        latest = self.document.split(
            "## 9. Current upstream-master re-verification — d51e9b", 1
        )[1]

        for phrase in (
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "f1071ac5732b8f95982ed0d2360ede483bc5fa6c",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "two commits and 27 changed paths",
            "e3efa3e925e51ac46897204142e0c7146b124539",
            "None of the 27 changed paths is a schematic navigation/API route.",
            "api/proto/schematic/schematic_commands.proto",
            "eeschema/api/api_handler_sch.cpp",
            "common/kiway.cpp",
            "MAIL_SCH_NAVIGATE_TO_SHEET",
            "GenerateNetlistRequest",
            "KUA sheet-path enumeration remains read-only.",
            "The capability gate remains open.",
            "does not claim that KUA has built or live-tested KiCad master",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, latest)


if __name__ == "__main__":
    unittest.main()
