"""Regression guards for capability-catalogue source-audit synchronization."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
CATALOG = ROOT / "docs" / "api-capability-catalog.md"


class CapabilityCatalogAuditSyncTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.document = CATALOG.read_text(encoding="utf-8")

    def test_exact_sheet_navigation_remains_unimplemented_after_pr_338(self) -> None:
        row = next(line for line in self.document.splitlines() if "`ui_schematic_get_sheet_path_count/ui_schematic_get_sheet_path_at`" in line)
        for phrase in (
            "PR #338",
            "f1071ac",
            "b720909",
            "12 commits / 49 paths",
            "FocusOnItems",
            "empty sheet",
            "KiCad-owned, frame-scoped GUI-thread bridge remains required",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, row)

    def test_symbol_editor_load_save_remains_upstream_blocked_after_pr_337(self) -> None:
        section = self.document.split("### Symbol Editor lifecycle", 1)[1].split("\n### ", 1)[0]
        for phrase in (
            "PR #337",
            "e3efa3e",
            "b720909",
            "11 commits / 23 paths",
            "IFACE::HandleApiRequest()",
            "FRAME_SCH_SYMBOL_EDITOR",
            "m_openSymbolHandler",
            "OpenLibraryItem",
            "no target-player identity",
            "no KUA load/save capability",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, section)

    def test_cross_probe_contract_remains_dispatch_only_after_pr_340(self) -> None:
        section = self.document.split("Selection/navigation:", 1)[1].split("Preserve schematic sheet paths", 1)[0]
        for phrase in (
            "PR #340",
            "d51e9b",
            "b720909",
            "10 commits / 22 paths",
            "no sender-visible acknowledgement",
            "transport/dispatch success only",
            "Keep the #145 implementation pending",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, section)

    def test_action_and_commit_bridges_remain_upstream_owned(self) -> None:
        section = self.document.split("## 9. Native tools, placement and transactions", 1)[1].split("## 10. GAL/view bindings", 1)[0]
        for phrase in (
            "PR #334",
            "PR #328",
            "CheckItemCollisions",
            "process-wide board API-server handler map",
            "do not add a KUA action or commit capability",
            "BOARD_COMMIT::Push()",
            "document-scoped service",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, section)

    def test_gal_hit_test_remains_candidate_only_after_pr_326(self) -> None:
        section = self.document.split("### Native canvas item hit-testing", 1)[1].split("### Native preview-context boundary", 1)[0]
        for phrase in (
            "PR #310",
            "PR #326",
            "c00f0ef",
            "b720909",
            "5 commits / 8 paths",
            "VIEW::Query()",
            "`HIDDEN` state",
            "draw-priority ordering",
            "not a KUA visible/topmost hit-test capability",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, section)


if __name__ == '__main__':
    unittest.main()
