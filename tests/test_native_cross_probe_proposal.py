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


    def test_current_master_delta_leaves_cross_probe_routes_unchanged(self) -> None:
        latest = self.document.split(
            "## Current upstream-master re-verification — d51e9b", 1
        )[1]

        for phrase in (
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "f1071ac5732b8f95982ed0d2360ede483bc5fa6c",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "two commits / 27 changed paths",
            "e3efa3e925e51ac46897204142e0c7146b124539",
            "None of those changed paths includes the cross-probe protobuf schema",
            "HighlightNetsResponse.status",
            "CPS_DISABLED",
            "net_name(0)",
            "leaves root #3 and consumer #31 cross-probe capability items unchecked",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, latest)



    def test_latest_master_delta_leaves_cross_probe_transport_and_results_unchanged(self) -> None:
        latest = self.document.split(
            "## 11. Current upstream-master re-verification — b720909 (2026-12-26)",
            1,
        )[1]

        for phrase in (
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "b720909b6cf1e733af35e37b4d6fc0b513bb8731",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "10 commits / 22 changed paths",
            "CheckItemCollisions",
            "API_HANDLER_BOARD",
            "not a cross-probe sender, receiver or transport change",
            "api/proto/internal/cross_probe_commands.proto",
            "eeschema/cross-probing.cpp",
            "pcbnew/cross-probing.cpp",
            "common/api/cross_probe_client.cpp",
            "include/api/cross_probe_client.h",
            "common/kiway.cpp",
            "include/kiway.h",
            "eeschema/api/api_handler_sch.cpp",
            "pcbnew/api/api_handler_pcb.cpp",
            "only registers the new collision-query handler",
            "HighlightNetsResponse.status",
            "CROSS_PROBE_CLIENT::SendToFrame()",
            "outer API envelope result",
            "CPS_OK",
            "KIWAY::ExpressMail",
            "MAIL_CROSS_PROBE",
            "discard the typed",
            "CPS_DISABLED",
            "net_name(0)",
            "single-net or empty-for-clear",
            "transport/dispatch acceptance only",
            "PR #145",
            "source-only re-verification",
            "changes no KUA ABI/runtime",
            "root #3 / consumer #31 acceptance state",
            "does not claim that KUA has built or live-tested KiCad master",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, latest)

if __name__ == "__main__":
    unittest.main()
