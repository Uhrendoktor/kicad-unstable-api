"""Verify the C11 GAL overlay/view example covers its documented API surface."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE = ROOT / "examples" / "c" / "graphics-overlay-view"
SOURCE = EXAMPLE / "graphics_overlay_view.c"
README = EXAMPLE / "README.md"
CMAKE = EXAMPLE / "CMakeLists.txt"
EXAMPLES_INDEX = ROOT / "examples" / "README.md"

GRAPHICS_EXAMPLE_OPERATIONS = {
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
}
CANVAS_EXAMPLE_OPERATIONS = {
    "ui_canvas_input_subscribe",
    "ui_canvas_input_unsubscribe",
    "ui_canvas_query_unique_item_candidate",
}

FUNCTION_RE = re.compile(
    r"(?m)^[ \t]*(?:void\s*\*|uint64_t|int32_t|void)\s*"
    r"\(\s*\*(\w+)\s*\)\s*\(([\s\S]*?)\)\s*;"
)


def graphics_api_body(source: str) -> str:
    match = re.search(
        r"typedef struct KUA_GraphicsApi\s*\{([\s\S]*?)\}\s*KUA_GraphicsApi\s*;",
        source,
    )
    if match is None:
        raise AssertionError("Missing KUA_GraphicsApi")
    return match.group(1)


def preceding_doxygen_comment(source: str, position: int) -> str:
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    comment_start = prefix.rfind("/**")
    return prefix[comment_start:]


class GraphicsExampleTests(unittest.TestCase):
    def test_graphics_operations_have_the_correct_buildable_example_link(self) -> None:
        header = HEADER.read_text(encoding="utf-8")
        body = graphics_api_body(header)
        declarations = list(FUNCTION_RE.finditer(body))
        self.assertEqual(len(declarations), 27)

        discovered = set()
        for declaration in declarations:
            name = declaration.group(1)
            discovered.add(name)
            comment = preceding_doxygen_comment(body, declaration.start())
            with self.subTest(operation=name):
                self.assertIn("@brief", comment)
                self.assertIn("@return", comment)
                linked_paths = re.findall(r"@(example|see)\s+(examples/c/[^\s]+)", comment)
                self.assertTrue(linked_paths)
                expected = (
                    "examples/c/graphics-overlay-view/graphics_overlay_view.c"
                    if name in GRAPHICS_EXAMPLE_OPERATIONS
                    else "examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c"
                )
                self.assertIn(("example", expected), linked_paths)
                for _, path in linked_paths:
                    self.assertTrue((ROOT / path).is_file(), path)

        self.assertEqual(discovered, GRAPHICS_EXAMPLE_OPERATIONS | CANVAS_EXAMPLE_OPERATIONS)

    def test_overlay_view_example_calls_its_24_operations(self) -> None:
        source = SOURCE.read_text(encoding="utf-8")
        for name in sorted(GRAPHICS_EXAMPLE_OPERATIONS):
            with self.subTest(operation=name):
                self.assertRegex(source, rf"graphics->{re.escape(name)}\s*\(")

    def test_example_build_and_scope_are_documented(self) -> None:
        source = SOURCE.read_text(encoding="utf-8")
        readme = README.read_text(encoding="utf-8")
        index = EXAMPLES_INDEX.read_text(encoding="utf-8")
        cmake = CMAKE.read_text(encoding="utf-8")
        self.assertIn("kua_add_extension(kua_graphics_overlay_view_example", cmake)
        self.assertIn("target is `kua_graphics_overlay_view_example`", readme)
        self.assertIn("[GAL overlay and view](c/graphics-overlay-view/README.md)", index)
        self.assertIn("SOURCES graphics_overlay_view.c", cmake)
        self.assertIn("KUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE", cmake)
        self.assertIn("KUA_GRAPHICS_EXAMPLE_LAYER_ID", readme)
        self.assertRegex(readme, r"does not change the\s+document, selection, active tool or undo history")
        self.assertIn("KUA_DEFINE_PLUGIN_WITH_INIT", source)
        self.assertNotIn("KIWAY", source)
        self.assertNotIn("EDA_ITEM", source)
        self.assertNotIn("wxWindow", source)


if __name__ == "__main__":
    unittest.main()
