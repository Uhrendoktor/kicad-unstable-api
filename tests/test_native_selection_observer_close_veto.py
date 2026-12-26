"""Documentation checks for the selection-observer close-veto proposal."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PROPOSAL = ROOT / "docs" / "native-selection-observer-close-veto-proposal.md"


class SelectionObserverCloseVetoProposalTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        # Normalize Markdown emphasis/code delimiters. These checks cover only
        # the proposal text; they deliberately do not infer runtime behavior
        # from implementation-source string positions.
        cls.proposal = PROPOSAL.read_text(encoding="utf-8").replace("`", "").replace("**", "")

    def test_proposal_pins_the_kua_kicad_and_wx_source_revisions(self) -> None:
        for revision in (
            "956855d0efb434eba7a5c603f00bcdbfd5976357",
            "984d9ebb915cfca766b15527c391174a8afaab23",
            "1ed62b5336bb1915348f6e3bf1c2b564a0921b46",
        ):
            with self.subTest(revision=revision):
                self.assertIn(revision, self.proposal)
        self.assertIn("wxWidgets production CI version: 3.4.0", self.proposal)

    def test_proposal_explains_the_event_order_and_veto_gap(self) -> None:
        for statement in (
            "Connect() and Bind() both register dynamic event-table entries",
            "DoBind() appends entries to the dynamic table",
            "LIFO / reverse registration order",
            "KUA erases the frame's selection-observer entries",
            "KiCad can veto the event and leave the frame alive",
            "no reliable close-cancelled signal",
            "a still-open frame must re-subscribe",
        ):
            with self.subTest(statement=statement):
                self.assertIn(statement, self.proposal)

    def test_proposal_separates_shutdown_revocation_from_close_veto(self) -> None:
        for statement in (
            "host-side revocation before shutdown",
            "a genuine unobserve failure while the token is still expected to be registered",
            "Do not weaken the public stale-token contract",
            "while a close veto leaves the same frame alive",
        ):
            with self.subTest(statement=statement):
                self.assertIn(statement, self.proposal)

    def test_proposal_states_runtime_non_claims_and_required_acceptance_evidence(self) -> None:
        for statement in (
            "This is a source-backed proposal, not a KUA implementation or live-editor test.",
            "It adds no public C ABI member, event value, runtime behavior, C++ SDK wrapper or accepted capability.",
            "KiCad-owned close-outcome hook",
            "A new KUA enum value by itself is insufficient",
            "force a real KiCad close veto",
            "no selection callback runs after revocation",
            "PR #195 owns the shared native-loader/live-runner workflow",
        ):
            with self.subTest(statement=statement):
                self.assertIn(statement, self.proposal)


if __name__ == "__main__":
    unittest.main()
