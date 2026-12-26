from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "canvas_client.hpp"
DOCS = ROOT / "docs" / "api" / "canvas-client.md"


class CanvasClientDocumentationTests(unittest.TestCase):
    def test_public_class_and_methods_have_doxygen_contracts(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        declarations = (
            (r"class\s+canvas_client\s+final", "canvas_client class"),
            (r"explicit\s+canvas_client\s*\(", "canvas_client constructor"),
            (r"bool\s+available\s*\(\)", "available method"),
            (r"canvas_candidate_result\s+query_unique_item_candidate\s*\(", "query method"),
        )
        for pattern, label in declarations:
            match = re.search(pattern, source)
            self.assertIsNotNone(match, label)
            comment = re.search(r"/\*\*(?P<comment>.*?)\*/\s*$", source[:match.start()], re.DOTALL)
            self.assertIsNotNone(comment, f"{label} needs an immediately preceding Doxygen comment")
            self.assertIn("@brief", comment.group("comment"), label)
            self.assertIn("@example", comment.group("comment"), label)

        query = source.split("canvas_candidate_result query_unique_item_candidate", 1)[0].rsplit("/**", 1)[-1]
        for name in (
            "editor_frame", "world_x", "world_y", "accuracy_iu", "item_uuid", "item_uuid_capacity",
            "item_class", "item_class_capacity", "document_uuid", "document_uuid_capacity", "sheet_path",
            "sheet_path_capacity", "view_layer", "has_bounds", "left", "top", "right", "bottom",
            "candidate_count",
        ):
            self.assertRegex(query, rf"@param\s+{name}\b")
        self.assertIn("@return", query)

    def test_canonical_docs_and_example_targets_exist(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        self.assertIn("docs/api/canvas-client.md", source)
        self.assertIn("tests/native/test_kua_canvas_client.cpp", source)
        self.assertTrue(DOCS.is_file())
        self.assertTrue((ROOT / "tests" / "native" / "test_kua_canvas_client.cpp").is_file())


if __name__ == "__main__":
    unittest.main()
