"""Contract test for the live-editor project net-class settings fixture."""

from __future__ import annotations

import json
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "tests" / "fixtures" / "modal_properties_smoke.kicad_pro"
FLAT_FIXTURE = ROOT / "tests" / "fixtures" / "modal_properties_flat_smoke.kicad_pro"


class ProjectNetClassFixtureTests(unittest.TestCase):
    def test_net_class_short_name_buffer_uses_single_byte_nul_terminator(self) -> None:
        source = (ROOT / "tests" / "native" / "real_smoke_document_view.cpp").read_text(encoding="utf-8")
        self.assertIn(r"short_name[1] == '\0'", source)
        self.assertNotIn(r"short_name[1] == '\\0'", source)

    def test_flat_eeschema_fixture_has_matching_project_basename(self) -> None:
        project = json.loads(FLAT_FIXTURE.read_text(encoding="utf-8"))
        self.assertEqual(project["meta"]["filename"], FLAT_FIXTURE.name)
        classes = project["net_settings"]["classes"]
        self.assertEqual([entry["name"] for entry in classes], ["Default", "KUA_Test"])

    def test_fixture_has_default_and_named_class_with_distinct_iu_dimensions(self) -> None:
        project = json.loads(FIXTURE.read_text(encoding="utf-8"))
        self.assertEqual(project["meta"]["filename"], FIXTURE.name)
        classes = project["net_settings"]["classes"]
        self.assertEqual([entry["name"] for entry in classes], ["Default", "KUA_Test"])

        default, named = classes
        self.assertEqual(default["clearance"], 0.2)
        self.assertEqual(default["track_width"], 0.2)
        self.assertEqual(default["via_diameter"], 0.6)
        self.assertEqual(default["via_drill"], 0.3)
        self.assertEqual(default["microvia_diameter"], 0.3)
        self.assertEqual(default["microvia_drill"], 0.1)
        self.assertEqual(default["diff_pair_width"], 0.2)
        self.assertEqual(default["diff_pair_gap"], 0.25)
        self.assertEqual(default["diff_pair_via_gap"], 0.25)

        self.assertEqual(named["clearance"], 0.35)
        self.assertEqual(named["track_width"], 0.4)
        self.assertEqual(named["via_diameter"], 0.8)
        self.assertEqual(named["via_drill"], 0.4)
        self.assertEqual(named["microvia_diameter"], 0.35)
        self.assertNotIn("microvia_drill", named)
        self.assertEqual(named["diff_pair_width"], 0.3)
        self.assertEqual(named["diff_pair_gap"], 0.28)
        self.assertEqual(named["diff_pair_via_gap"], 0.32)


if __name__ == "__main__":
    unittest.main()
