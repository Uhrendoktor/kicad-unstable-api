"""Source-documentation contracts for the frame-scoped C++ editor client."""

from __future__ import annotations

import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "editor_client.hpp"


def _comment_before(source: str, declaration: str) -> str:
    position = source.index(declaration)
    end = source.rfind("*/", 0, position)
    start = source.rfind("/**", 0, end)
    if start < 0 or end < start or position - end > 1200:
        raise AssertionError(f"{declaration!r} has no adjacent Doxygen contract")
    return source[start : end + 2]


class EditorClientSourceDocumentationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = HEADER.read_text(encoding="utf-8")

    def test_editor_client_is_discoverable_from_the_source_api_index(self):
        index = (ROOT / "docs" / "api" / "README.md").read_text(encoding="utf-8")
        self.assertIn(
            "[C++ Editor client](../../include/kicad_unstable_api/editor_client.hpp)",
            index,
        )

    def test_abi_string_and_scope_validation_contracts_are_documented(self):
        contracts = (
            ("inline bool valid_string", "embedded NUL", "Empty strings are valid"),
            ("inline bool valid(const document_scope& scope)", "sheet path may be empty for a PCB", "native liveness"),
            ("inline bool valid(const item_ref& item)", "does not establish", "nonempty UUID"),
            ("inline editor_result editor_outcome", "Only 1 and 0", "otherwise error"),
        )
        for declaration, *phrases in contracts:
            with self.subTest(declaration=declaration):
                comment = _comment_before(self.source, declaration)
                for phrase in phrases:
                    self.assertIn(phrase, comment)

    def test_symbol_snapshot_documents_narrow_root_sheet_resolution(self):
        comment = _comment_before(self.source, "symbol(const item_ref& item)")
        self.assertIn("selected root-sheet", comment)
        self.assertIn('exactly "/root"', comment)
        self.assertIn("nested sheets and PCB are rejected", comment)

    def test_bounded_copy_and_bounds_snapshot_semantics_are_documented(self):
        contracts = (
            ("read_text(Read read)", "length changes", "truncated prefix", "valid empty string"),
            ("copied_string(const char (&buffer)[N])", "NUL terminator", "declared capacity"),
            ("std::optional<item_identity> copy() const", "must be present and nonempty", "may be empty for a PCB identity"),
            ("read_bounds(Read read, bool allow_missing)", "found=false", "found=true", "empty rectangle"),
        )
        for declaration, *phrases in contracts:
            with self.subTest(declaration=declaration):
                comment = _comment_before(self.source, declaration)
                for phrase in phrases:
                    self.assertIn(phrase, comment)


if __name__ == "__main__":
    unittest.main()
