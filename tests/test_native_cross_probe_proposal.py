"""Regression checks for the native cross-probe source-boundary proposal."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "native-cross-probe-proposal.md"


class NativeCrossProbeProposalTests(unittest.TestCase):
    def setUp(self) -> None:
        self.document = PROPOSAL.read_text(encoding="utf-8")

    def test_latest_upstream_audit_is_distinct_from_the_accepted_runtime_pin(self) -> None:
        self.assertIn("984d9ebb915cfca766b15527c391174a8afaab23", self.document)
        self.assertIn("0ddb26684c89ade26b0667bcb0920ddc01bd20d7", self.document)
        self.assertIn("66 commits ahead", self.document)
        self.assertIn("source-only re-verification", self.document)
        self.assertIn("does not claim that KUA has compiled the complete proxy", self.document)

    def test_standalone_result_contract_distinguishes_outer_and_typed_status(self) -> None:
        for phrase in (
            "outer `ApiResponse.status == AS_OK`",
            "`HighlightNetsResponse` whose `status` field can be `CPS_DISABLED`",
            "can still return `true`",
            "not `CPS_OK`",
            "does not unpack or inspect that inner status",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.document)

    def test_project_manager_route_is_synchronous_but_has_no_acknowledgement(self) -> None:
        for phrase in (
            "calls `ProcessEvent()` synchronously",
            "`aFromOtherThread` is false",
            "`m_apiHandler->Handle(request)`",
            "discard its return value",
            "normally synchronous but result-less",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.document)

    def test_receiver_multi_net_asymmetry_keeps_first_abi_operation_single_net(self) -> None:
        for phrase in (
            "reads only `net_name(0)`",
            "iterates all repeated names",
            "Eeschema's `SetCrossProbeConnection()`",
            "single-net or empty-for-clear",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.document)

    def test_source_audit_does_not_claim_kua_cross_probe_is_implemented(self) -> None:
        self.assertIn("**KUA C ABI not yet implemented**", self.document)
        self.assertIn("No KUA cross-probe capability is marked implemented", self.document)
        self.assertIn("PR #145", self.document)


if __name__ == "__main__":
    unittest.main()
