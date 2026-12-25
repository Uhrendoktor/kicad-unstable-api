"""Regression checks for the native document-operations source audit."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "native-document-operations-proposal.md"


class NativeDocumentOperationsProposalTests(unittest.TestCase):
    def setUp(self) -> None:
        self.document = PROPOSAL.read_text(encoding="utf-8")

    def test_latest_field_url_audit_is_pinned_to_current_master(self) -> None:
        self.assertIn("e3efa3e925e51ac46897204142e0c7146b124539", self.document)
        self.assertIn("f1071ac5732b8f95982ed0d2360ede483bc5fa6c", self.document)
        self.assertIn("26 changed files", self.document)
        self.assertIn("source-only re-verification", self.document)

    def test_latest_field_url_delta_does_not_change_the_pcb_commit_boundary(self) -> None:
        for phrase in (
            "PCB commit boundary unchanged by the latest master field-URL delta",
            "The exact upstream comparison from that revision to current master",
            "one commit and 26 changed files",
            "does **not** include `pcbnew/board_commit.cpp`",
            "`qa/tests/pcbnew/test_board_commit.cpp`",
            "`BOARD_COMMIT::Push()` generator-cleanup behavior",
            "does not claim that KUA has built or live-tested `e3efa3e`",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.document)

    def test_uri_resolution_is_described_as_ui_action_behavior(self) -> None:
        for phrase in (
            "SCH_FIELD::ResolveUri()",
            "FinalizeTextVarExpansion(..., FOR_URI)",
            "PCB_FIELD::ResolveText(..., FOR_URI)",
            "FIELDS_TABLE_DATA_MODEL_BASE::GetResolvedValue()",
            "GetShownText(FOR_URI)",
            "presentation/action-layer correction",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.document)

    def test_raw_field_snapshots_remain_distinct_from_resolved_uris(self) -> None:
        for phrase in (
            "raw built-in-field snapshot",
            "EDA_TEXT::GetText()",
            "must not silently apply sheet-instance substitutions",
            "URI-opening operation",
            "KUA now exposes resolved field text",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.document)

    def test_source_audit_does_not_claim_a_new_kua_api_or_acceptance(self) -> None:
        for phrase in (
            "does not change a KIAPI protobuf schema",
            "does not widen the in-process dispatch route",
            "No KUA ABI, handler-dispatch or native transaction implementation is added",
            "no root #3 / consumer #31 implementation checkbox is changed",
            "not live-editor acceptance evidence",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.document)


    def test_latest_via_stack_generator_uses_native_commit_cleanup(self) -> None:
        latest = self.document.split(
            "## Latest PCB generator-membership re-verification — d51e9b", 1
        )[1]

        for phrase in (
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "one new commit and one changed path",
            "pcbnew/generators/pcb_via_stack.h",
            "PCB_VIA_STACK",
            "RequiresMembers()",
            "BOARD_COMMIT::Push()",
            "selection bookkeeping",
            "does not add a new transaction API",
            "root #3 and consumer #31 transaction/commit acceptance remain open",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, latest)


    def test_latest_upstream_delta_does_not_change_pcb_commit_boundary(self) -> None:
        latest = self.document.split(
            "## Latest PCB transaction / commit-boundary re-verification — b720909", 1
        )[1]

        for phrase in (
            "b720909b6cf1e733af35e37b4d6fc0b513bb8731",
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "10 commits / 22 changed paths",
            "CheckItemCollisions",
            "pcbnew/pcb_marker.cpp",
            "does **not** change pcbnew/board_commit.cpp",
            "qa/tests/pcbnew/test_board_commit.cpp",
            "pcbnew/generators/pcb_via_stack.h",
            "BOARD_COMMIT::Push() generator cleanup",
            "PCB_VIA_STACK::RequiresMembers()",
            "native board-commit QA cases",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, latest)

    def test_collision_query_is_not_a_pcb_transaction_endpoint(self) -> None:
        latest = self.document.split(
            "## Latest PCB transaction / commit-boundary re-verification — b720909", 1
        )[1]

        for phrase in (
            "process-wide board API-server handler",
            "DRC/model geometry query",
            "not a BOARD_COMMIT operation",
            "PCB KIFACE in-process transaction endpoint",
            "do not add an editor/document transaction service",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, latest)

    def test_latest_transaction_audit_remains_source_only_and_unaccepted(self) -> None:
        latest = self.document.split(
            "## Latest PCB transaction / commit-boundary re-verification — b720909", 1
        )[1]

        for phrase in (
            "source-only re-verification",
            "does not claim that KUA has built or live-tested KiCad master",
            "adds no KUA API or runtime behavior",
            "changes no root #3 or consumer #31 acceptance checkbox",
            "PCB commit/undo and native move handoff requirements remain open",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, latest)


if __name__ == "__main__":
    unittest.main()
