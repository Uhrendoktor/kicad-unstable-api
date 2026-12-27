"""Source contract checks for Python EditorContext query/view documentation."""

from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "python_sdk.hpp"


class PythonEditorContextDocumentationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = HEADER.read_text(encoding="utf-8")

    def _comment_for(self, declaration: str) -> str:
        position = self.source.index(declaration)
        start = self.source.rfind("/**", 0, position)
        self.assertGreaterEqual(start, 0, f"Missing Doxygen comment for {declaration}")
        end = self.source.index("*/", start) + 2
        return " ".join(self.source[start:end].split())

    def test_item_lookup_documents_loaded_sheet_scope_and_snapshot_semantics(self):
        comment = self._comment_for("SelectionItem item(")
        for expected in (
            "@param uuid",
            "@param sheet_path",
            "sheet_paths()",
            "does not",
            "navigate Eeschema",
            "copied identity",
            "@throws KeyError",
            "@throws RuntimeError",
        ):
            with self.subTest(expected=expected):
                self.assertIn(expected, comment)

    def test_focus_documents_active_sheet_limit_and_per_side_margin(self):
        comment = self._comment_for("bool focus(")
        for expected in (
            "@param items",
            "Between 1 and 256",
            "currently",
            "displayed sheet instance",
            "@param margin",
            "Per-side fraction",
            "[0, 0.5)",
            "10% on every side",
            "does not",
            "switch the active schematic sheet",
            "@throws ValueError",
            "@throws RuntimeError",
        ):
            with self.subTest(expected=expected):
                self.assertIn(expected, comment)

    def test_candidate_documents_count_ambiguity_units_and_visibility_boundary(self):
        comment = self._comment_for("Candidate candidate(")
        for expected in (
            "@param x",
            "@param y",
            "world-space",
            "internal units (IU)",
            "@param accuracy",
            "hit-test tolerance in IU",
            "count 0",
            "count 1",
            "ambiguous overlap",
            "deduplicates",
            "not proof that",
            "visible",
            "topmost item",
            "does not mutate selection",
            "@throws RuntimeError",
        ):
            with self.subTest(expected=expected):
                self.assertIn(expected, comment)

    def test_coordinate_conversions_document_point_and_delta_units(self):
        to_world = self._comment_for("std::pair<double, double> to_world(")
        to_screen = self._comment_for("std::pair<double, double> to_screen(")
        self.assertIn("GAL canvas screen pixels", to_world)
        self.assertIn("internal units (IU)", to_world)
        self.assertIn("displacement", to_world)
        self.assertIn("internal units (IU)", to_screen)
        self.assertIn("GAL canvas pixel coordinates", to_screen)
        self.assertIn("screen-space delta", to_screen)

    def test_selection_subscription_documents_callback_scope_and_revocation(self):
        subscription = self._comment_for("class SelectionSubscription final")
        for expected in (
            "Move-only",
            "no native",
            "own CPython subinterpreter",
            "Editor reset",
            "plugin unload",
        ):
            with self.subTest(expected=expected):
                self.assertIn(expected, subscription)

        subscribe = self._comment_for("subscribe_selection(std::function<void(std::vector<SelectionItem>)> callback)")
        for expected in (
            "@param callback",
            "own CPython subinterpreter",
            "copied UUID",
            "GUI thread",
            "callback exceptions",
            "reset",
            "@throws RuntimeError",
        ):
            with self.subTest(expected=expected):
                self.assertIn(expected, subscribe)

    def test_bounds_and_selection_document_native_scope_and_geometry(self):
        bounds = self._comment_for("Bounds bounds(")
        selected = self._comment_for("bool set_selected(")
        self.assertIn("axis-aligned world-space", bounds)
        self.assertIn("internal units (IU)", bounds)
        self.assertIn("@throws ValueError", bounds)
        self.assertIn("currently", selected)
        self.assertIn("displayed sheet instance", selected)
        self.assertIn("native selection membership", selected)
        self.assertIn("never switches", selected)


if __name__ == "__main__":
    unittest.main()
