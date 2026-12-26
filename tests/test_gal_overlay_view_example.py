"""Contract checks for the C11 GAL overlay and view example."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE_DIR = ROOT / "examples" / "c" / "graphics-overlay-view"
EXAMPLE = EXAMPLE_DIR / "graphics_overlay_view.c"
EXAMPLE_README = EXAMPLE_DIR / "README.md"
EXAMPLE_PATH = "examples/c/graphics-overlay-view/graphics_overlay_view.c"
EXAMPLE_README_PATH = "examples/c/graphics-overlay-view/README.md"

GRAPHICS_OPERATIONS = (
    "overlay_create",
    "overlay_destroy",
    "overlay_clear",
    "overlay_set_style",
    "overlay_line",
    "overlay_circle",
    "overlay_rectangle",
    "ui_view_to_world",
    "ui_view_to_screen",
    "ui_view_get_scale",
    "ui_view_get_center",
    "ui_view_get_screen_pixel_size",
    "ui_view_get_viewport",
    "ui_view_refresh",
    "overlay_segment",
    "overlay_arc",
    "overlay_polygon",
    "overlay_polyline",
    "overlay_bitmap_text",
    "ui_view_set_layer_visible",
    "ui_view_set_layer_display_only",
    "ui_view_set_scale",
    "ui_view_set_center",
    "ui_view_fit_bounds",
)


def preceding_doxygen_comment(source: str, position: int) -> str:
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    start = prefix.rfind("/**")
    return prefix[start:] if start >= 0 else ""


def normalized_comment(comment: str) -> str:
    return " ".join(line.strip().removeprefix("*").strip() for line in comment.splitlines())


class GalOverlayViewExampleTests(unittest.TestCase):
    def test_graphics_operations_link_to_the_buildable_gal_example(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        table_match = re.search(
            r"typedef struct KUA_GraphicsApi\s*\{([\s\S]*?)\}\s*KUA_GraphicsApi\s*;",
            source,
        )
        self.assertIsNotNone(table_match, "KUA_GraphicsApi must be present in the public C ABI.")
        table = table_match.group(1)

        for name in GRAPHICS_OPERATIONS:
            with self.subTest(operation=name):
                operation = re.search(
                    rf"\b(?:uint64_t|int32_t)\s*\(\s*\*{re.escape(name)}\s*\)\s*\(",
                    table,
                )
                self.assertIsNotNone(operation, f"{name} must remain a graphics capability-table operation.")
                comment = normalized_comment(preceding_doxygen_comment(table, operation.start()))
                self.assertIn(f"@example {EXAMPLE_PATH}", comment)
                self.assertTrue(EXAMPLE.is_file())

    def test_gal_example_calls_each_documented_operation_and_is_built(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        cmake = (ROOT / "examples" / "c" / "CMakeLists.txt").read_text(encoding="utf-8")
        subproject_cmake = (EXAMPLE_DIR / "CMakeLists.txt").read_text(encoding="utf-8")

        self.assertIn("add_subdirectory(graphics-overlay-view)", cmake)
        self.assertIn("SOURCES graphics_overlay_view.c", subproject_cmake)
        self.assertIn("kua_add_extension", subproject_cmake)
        for name in GRAPHICS_OPERATIONS:
            with self.subTest(operation=name):
                self.assertRegex(source, rf"->{re.escape(name)}\s*\(")
                self.assertIn(f"host->graphics->{name}", source)

    def test_example_is_discoverable_and_documents_gal_boundaries(self) -> None:
        guide = (ROOT / "docs" / "api" / "README.md").read_text(encoding="utf-8")
        catalogue = (ROOT / "docs" / "api-capability-catalog.md").read_text(encoding="utf-8")
        examples_index = (ROOT / "examples" / "README.md").read_text(encoding="utf-8")
        readme = " ".join(EXAMPLE_README.read_text(encoding="utf-8").lower().split())

        self.assertIn("../../" + EXAMPLE_README_PATH, guide)
        self.assertIn("../" + EXAMPLE_README_PATH, catalogue)
        self.assertIn("c/graphics-overlay-view/README.md", examples_index)
        layer_row = next(
            line
            for line in catalogue.splitlines()
            if "`ui_view_set_layer_visible/set_layer_display_only`" in line
        )
        self.assertIn("native GAL layer ID", layer_row)
        self.assertIn("not an AUI docking-layer index", layer_row)
        for phrase in (
            "layer visibility/display-only calls are intentionally opt-in",
            "does not claim that a numeric layer id is portable",
            "original scale and center are then restored",
            "does not change the document, selection, active tool or undo history",
            "exact visible/topmost item hit-testing",
        ):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, readme)


if __name__ == "__main__":
    unittest.main()
