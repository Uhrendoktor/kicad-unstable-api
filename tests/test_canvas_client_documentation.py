from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "canvas_client.hpp"


class CanvasClientDocumentationTests(unittest.TestCase):
    def _doxygen_comment_before(self, source: str, declaration: str) -> str:
        offset = source.index(declaration)
        comment_start = source.rfind("/**", 0, offset)
        self.assertGreaterEqual(comment_start, 0, f"{declaration} needs a Doxygen comment")
        comment_end = source.find("*/", comment_start)
        self.assertGreater(comment_end, comment_start)
        between = source[comment_end + 2:offset].replace("[[nodiscard]]", "")
        self.assertEqual(between.strip(), "")
        return source[comment_start:comment_end + 2]

    def test_public_class_and_methods_have_doxygen_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        declarations = (
            "class canvas_client final",
            "explicit canvas_client(",
            "bool available() const noexcept",
            "canvas_candidate_result query_unique_item_candidate(",
        )
        for declaration in declarations:
            comment = self._doxygen_comment_before(source, declaration)
            self.assertIn("@brief", comment, declaration)

        query = self._doxygen_comment_before(source, "canvas_candidate_result query_unique_item_candidate(")
        for name in (
            "editor_frame", "world_x", "world_y", "accuracy_iu", "item_uuid", "item_uuid_capacity",
            "item_class", "item_class_capacity", "document_uuid", "document_uuid_capacity", "sheet_path",
            "sheet_path_capacity", "view_layer", "has_bounds", "left", "top", "right", "bottom",
            "candidate_count",
        ):
            self.assertIn(f"@param {name} ", query)
        self.assertIn("@return", query)
        self.assertIn("@example tests/native/test_kua_canvas_client.cpp", query)

    def test_source_contains_renderable_doxygen_page(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        self.assertIn("@page kua_canvas_candidate_client", source)
        self.assertIn("pixel-visible or topmost hit-test", source)


if __name__ == "__main__":
    unittest.main()
