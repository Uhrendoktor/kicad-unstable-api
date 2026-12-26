"""Keep consumer issue section references consistent with the live issue layout."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
INDEX = ROOT / "docs" / "native-integration-gates.md"
HISTORY = ROOT / "docs" / "native-validation-history.md"


class ConsumerIssueSectionReferenceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.index = INDEX.read_text(encoding="utf-8")
        cls.history = HISTORY.read_text(encoding="utf-8")

    def test_library_browser_references_target_issue_31_section_seven(self) -> None:
        provider_lines = [
            line
            for line in self.index.splitlines()
            if "library-browser" in line.lower()
            and ("consumer" in line.lower() or "issue #31" in line.lower())
        ]
        self.assertGreaterEqual(len(provider_lines), 3)
        for line in provider_lines:
            with self.subTest(line=line):
                self.assertIn("section 7", line)
                self.assertNotIn("section 2", line)

    def test_library_browser_history_uses_section_seven(self) -> None:
        self.assertIn(
            "This audit remains consumer scope #31 section 7",
            self.history,
        )
        self.assertIn(
            "provider requirement remains consumer scope #31 section 7",
            self.history,
        )
        self.assertNotIn(
            "This audit remains consumer scope #31 section 2",
            self.history,
        )
        self.assertNotIn(
            "provider requirement remains consumer scope #31 section 2",
            self.history,
        )

    def test_preview_references_remain_under_issue_31_section_two(self) -> None:
        self.assertIn(
            "preview renderer audit under consumer issue #31 section 2",
            self.index,
        )
        self.assertIn(
            "Native symbol, schematic and footprint preview renderer boundary",
            self.index,
        )
        self.assertIn("consumer issue #31 section 2", self.history)


if __name__ == "__main__":
    unittest.main()
