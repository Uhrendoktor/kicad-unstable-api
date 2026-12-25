"""Contract checks for the C11 native sizer-layout example."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE_DIR = ROOT / "examples" / "c" / "sizer-layout"
EXAMPLE = EXAMPLE_DIR / "sizer_layout.c"
EXAMPLE_CMAKE = EXAMPLE_DIR / "CMakeLists.txt"
EXAMPLE_MANIFEST = EXAMPLE_DIR / "kua-plugin.toml"
EXAMPLES_CMAKE = ROOT / "examples" / "c" / "CMakeLists.txt"
EXAMPLES_README = ROOT / "examples" / "README.md"

SIZER_OPERATIONS = (
    "ui_sizer_create",
    "ui_sizer_add",
    "ui_window_set_sizer",
    "ui_window_layout",
    "ui_window_set_position",
    "ui_window_set_size",
)
EXAMPLE_LINK = "examples/c/sizer-layout/sizer_layout.c"


def preceding_doxygen_comment(source: str, position: int) -> str:
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    start = prefix.rfind("/**")
    return prefix[start:] if start >= 0 else ""


def normalized_comment(comment: str) -> str:
    return " ".join(line.strip().removeprefix("*").strip() for line in comment.splitlines())


class C11SizerLayoutExampleTests(unittest.TestCase):
    def test_sizer_operations_link_to_the_buildable_example(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        table_match = re.search(
            r"typedef struct KUA_WindowsApi\s*\{([\s\S]*?)\}\s*KUA_WindowsApi\s*;",
            source,
        )
        self.assertIsNotNone(table_match, "KUA_WindowsApi must be present in the public C ABI.")
        table = table_match.group(1)

        for name in SIZER_OPERATIONS:
            with self.subTest(operation=name):
                operation = re.search(
                    rf"(?:uint64_t|int32_t)\s*\(\s*\*{re.escape(name)}\s*\)\s*\(",
                    table,
                )
                self.assertIsNotNone(operation, f"{name} must remain a capability-table operation.")
                comment = normalized_comment(preceding_doxygen_comment(table, operation.start()))
                self.assertIn(EXAMPLE_LINK, comment, f"{name} must link to the sizer-layout sample.")

    def test_example_calls_every_documented_sizer_operation(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        for name in SIZER_OPERATIONS:
            with self.subTest(operation=name):
                self.assertRegex(source, rf"api->{re.escape(name)}\s*\(")

    def test_example_build_manifest_and_index_are_wired(self) -> None:
        cmake = EXAMPLES_CMAKE.read_text(encoding="utf-8")
        example_cmake = EXAMPLE_CMAKE.read_text(encoding="utf-8")
        manifest = EXAMPLE_MANIFEST.read_text(encoding="utf-8")
        readme = EXAMPLES_README.read_text(encoding="utf-8")

        self.assertIn("add_subdirectory(sizer-layout)", cmake)
        self.assertIn("kua_add_extension(kua_sizer_layout_example", example_cmake)
        self.assertIn("SOURCES sizer_layout.c", example_cmake)
        self.assertIn('extension-id = "org.kicad-unstable-api.sizer-layout-example"', manifest)
        self.assertIn("[Native sizer layout](c/sizer-layout/README.md)", readme)
        subprojects = re.findall(r"^add_subdirectory\\(([^)]+)\\)", cmake, re.MULTILINE)
        self.assertEqual(len(subprojects), len(re.findall(r"\\| \\[[^\\]]+\\]\\(c/[^)]+/README\\.md\\) \\|", readme)))
        self.assertIn(f"all {len(subprojects)} C11 example subprojects", readme)
        self.assertIn(f"the {len(subprojects)} focused examples", readme)
        for subproject in subprojects:
            self.assertIn(f"(c/{subproject}/README.md)", readme)
        self.assertTrue((EXAMPLE_DIR / "README.md").is_file())


if __name__ == "__main__":
    unittest.main()
