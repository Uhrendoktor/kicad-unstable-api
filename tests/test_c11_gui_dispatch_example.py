"""Contract checks for the C11 GUI-dispatch example and its public API link."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE_DIR = ROOT / "examples" / "c" / "gui-dispatch"
EXAMPLE = EXAMPLE_DIR / "gui_dispatch.c"
EXAMPLE_CMAKE = EXAMPLE_DIR / "CMakeLists.txt"
EXAMPLE_MANIFEST = EXAMPLE_DIR / "kua-plugin.toml"
EXAMPLES_CMAKE = ROOT / "examples" / "c" / "CMakeLists.txt"


def preceding_doxygen_comment(source: str, position: int) -> str:
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    start = prefix.rfind("/**")
    return prefix[start:] if start >= 0 else ""


class C11GuiDispatchExampleTests(unittest.TestCase):
    def test_public_dispatch_operation_links_to_the_c11_example(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        table_match = re.search(
            r"typedef struct KUA_DispatchApi\s*\{([\s\S]*?)\}\s*KUA_DispatchApi\s*;",
            source,
        )
        self.assertIsNotNone(table_match, "KUA_DispatchApi must be present in the public C ABI.")
        table = table_match.group(1)
        operation = re.search(r"int32_t\s*\(\s*\*post_to_gui\s*\)\s*\(([^)]*)\)\s*;", table)
        self.assertIsNotNone(operation, "post_to_gui must remain a capability-table operation.")
        comment = preceding_doxygen_comment(table, operation.start())

        self.assertIn("@brief", comment)
        self.assertIn("@details", comment)
        self.assertIn("@example examples/c/gui-dispatch/gui_dispatch.c", comment)
        self.assertEqual(
            re.findall(r"@param\s+([A-Za-z_]\w*)", comment),
            ["callback", "user_data"],
        )
        normalized_comment = " ".join(line.strip().removeprefix("*").strip() for line in comment.splitlines())
        self.assertIn("not invoked inline", normalized_comment)
        self.assertIn("does not copy or own user_data", normalized_comment)
        self.assertIn("there is no cancellation token", normalized_comment)

    def test_example_keeps_queued_user_data_valid_until_module_teardown(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        self.assertIn("static DeferredDispatchState g_dispatch_state;", source)
        self.assertIn("post_to_gui(on_deferred_gui_callback, &g_dispatch_state)", source)
        self.assertIn("if (g_dispatch_state.pending)", source)
        self.assertIn("g_dispatch_state.host = NULL;", source)
        self.assertIn("Do not free user_data here.", source)

    def test_example_is_wired_into_the_c11_example_build(self) -> None:
        cmake = EXAMPLES_CMAKE.read_text(encoding="utf-8")
        example_cmake = EXAMPLE_CMAKE.read_text(encoding="utf-8")
        manifest = EXAMPLE_MANIFEST.read_text(encoding="utf-8")

        self.assertIn("add_subdirectory(gui-dispatch)", cmake)
        self.assertIn("kua_add_extension(kua_gui_dispatch_example", example_cmake)
        self.assertIn("SOURCES gui_dispatch.c", example_cmake)
        self.assertIn("extension-id = \"org.kicad-unstable-api.gui-dispatch-example\"", manifest)
        self.assertTrue((EXAMPLE_DIR / "README.md").is_file())


if __name__ == "__main__":
    unittest.main()
