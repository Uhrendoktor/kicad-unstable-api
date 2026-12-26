"""Contract test for the live-editor project net-class settings fixture."""

from __future__ import annotations

import json
import subprocess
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

    def test_out_of_range_name_query_preserves_the_truncated_buffer(self) -> None:
        header = (ROOT / "include" / "kicad_unstable_api" / "extension_api.h").read_text(encoding="utf-8")
        c_test = (ROOT / "tests" / "native" / "test_extension_api_c.c").read_text(encoding="utf-8")
        live_smoke = (ROOT / "tests" / "native" / "real_smoke_document_view.cpp").read_text(encoding="utf-8")

        self.assertIn("leaving a supplied buffer unchanged", header)
        self.assertIn("truncated_name_before", c_test)
        self.assertIn("memcmp(truncated_name, truncated_name_before", c_test)
        self.assertIn("short_name_before_out_of_range", live_smoke)
        self.assertIn("memcmp(short_name, short_name_before_out_of_range", live_smoke)

    def test_example_builds_against_exact_source_configuration_when_available(self) -> None:
        build_dir = ROOT / "build" / "smoke-extension"
        wx_metadata = ROOT / ".cache" / "kicad-build" / "kua-wx-build-config.json"
        if not (build_dir / "CMakeCache.txt").is_file() or not wx_metadata.is_file():
            self.skipTest("Exact-source KiCad/wx build tree is not available in this test run")

        result = subprocess.run(
            [
                "cmake",
                "--build",
                str(build_dir),
                "--target",
                "kua_project_netclass_inspector",
                "--config",
                "Release",
                "--parallel",
            ],
            capture_output=True,
            text=True,
            check=False,
            timeout=240,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_example_guide_is_authored_in_the_compiled_source(self) -> None:
        source = (ROOT / "examples" / "c" / "project-netclass-inspector" / "project_netclass_inspector.c").read_text(
            encoding="utf-8"
        )
        self.assertIn("@page kua_project_netclass_inspector", source)
        self.assertIn("The snapshot is intentionally not an effective-rule resolver", source)
        self.assertNotIn("@example examples/c/project-netclass-inspector/project_netclass_inspector.c", source)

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
