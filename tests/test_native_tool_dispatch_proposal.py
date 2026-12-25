"""Regression guards for the native action/transaction dispatch audit."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "native-tool-dispatch-proposal.md"


class NativeToolDispatchProposalTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.document = PROPOSAL.read_text(encoding="utf-8")
        cls.latest = cls.document.split(
            "## 8. Current KiCad master re-verification — d51e9b", 1
        )[1]

    def test_current_master_delta_is_separate_from_the_production_pin(self) -> None:
        for phrase in (
            "d51e9b12d9b4faa595033c7013ee7b1300b05f2f",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "0ddb26684c89ade26b0667bcb0920ddc01bd20d7",
            "three commits / 33 changed paths",
            "e3efa3e925e51ac46897204142e0c7146b124539",
            "f1071ac5732b8f95982ed0d2360ede483bc5fa6c",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_native_action_and_interactive_move_routes_remain_api_server_only(self) -> None:
        for phrase in (
            "RunAction",
            "InteractiveMoveItems",
            "API_HANDLER_BOARD",
            "API_HANDLER_SCH",
            "KIFACE::HandleApiRequest",
            "KIWAY::ProcessApiRequest",
            "TOOL_MANAGER",
            "does not make the API-server commands a KUA extension API",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_member_dependent_via_stack_cleanup_stays_inside_board_commit(self) -> None:
        for phrase in (
            "pcbnew/board_commit.cpp",
            "pcbnew/generators/pcb_via_stack.h",
            "BOARD_COMMIT::Push()",
            "RequiresMembers()",
            "GetItems()` is empty",
            "PCB_VIA_STACK",
            "updates native selection bookkeeping",
            "must execute inside the owning editor/document",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)

    def test_no_kua_runtime_or_acceptance_is_claimed(self) -> None:
        for phrase in (
            "It does not change the accepted production pin, KUA ABI/runtime",
            "does not claim that KUA has built or live-tested KiCad master",
            "root #3 / consumer #31 acceptance state",
            "Stable native action dispatch still needs a KiCad-owned, frame-scoped in-process service.",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, self.latest)


if __name__ == "__main__":
    unittest.main()
