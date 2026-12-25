"""Contract checks for the C11 native notebook-pages example."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
EXAMPLE_DIR = ROOT / "examples" / "c" / "notebook-pages"
EXAMPLE = EXAMPLE_DIR / "notebook_pages.c"
EXAMPLE_CMAKE = EXAMPLE_DIR / "CMakeLists.txt"
EXAMPLE_MANIFEST = EXAMPLE_DIR / "kua-plugin.toml"
EXAMPLES_CMAKE = ROOT / "examples" / "c" / "CMakeLists.txt"
EXAMPLES_README = ROOT / "examples" / "README.md"

NOTEBOOK_OPERATIONS = (
    "ui_notebook_add_page",
    "ui_notebook_insert_page",
    "ui_notebook_remove_page",
    "ui_notebook_set_selection",
    "ui_notebook_get_page",
    "ui_notebook_set_page_text",
    "ui_notebook_delete_page",
    "ui_notebook_get_page_count",
    "ui_notebook_get_selection",
    "ui_notebook_get_page_text",
)

EXAMPLE_LINK = "examples/c/notebook-pages/notebook_pages.c"


def preceding_doxygen_comment(source: str, position: int) -> str:
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    start = prefix.rfind("/**")
    return prefix[start:] if start >= 0 else ""


def normalized_comment(comment: str) -> str:
    return " ".join(line.strip().removeprefix("*").strip() for line in comment.splitlines())


class C11NotebookPagesExampleTests(unittest.TestCase):
    def test_notebook_operations_link_to_the_buildable_example(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        table_match = re.search(
            r"typedef struct KUA_WindowsApi\s*\{([\s\S]*?)\}\s*KUA_WindowsApi\s*;",
            source,
        )
        self.assertIsNotNone(table_match, "KUA_WindowsApi must be present in the public C ABI.")
        table = table_match.group(1)

        for name in NOTEBOOK_OPERATIONS:
            with self.subTest(operation=name):
                operation = re.search(
                    rf"(?:uint64_t|int32_t)\s*\(\s*\*{re.escape(name)}\s*\)\s*\(",
                    table,
                )
                self.assertIsNotNone(operation, f"{name} must remain a capability-table operation.")
                comment = normalized_comment(preceding_doxygen_comment(table, operation.start()))
                self.assertIn(EXAMPLE_LINK, comment, f"{name} must link to the notebook-pages sample.")

    def test_example_calls_every_documented_notebook_operation(self) -> None:
        source = EXAMPLE.read_text(encoding="utf-8")
        for name in NOTEBOOK_OPERATIONS:
            with self.subTest(operation=name):
                self.assertRegex(source, rf"api->{re.escape(name)}\s*\(")

    def test_example_build_manifest_and_index_are_wired(self) -> None:
        cmake = EXAMPLES_CMAKE.read_text(encoding="utf-8")
        example_cmake = EXAMPLE_CMAKE.read_text(encoding="utf-8")
        manifest = EXAMPLE_MANIFEST.read_text(encoding="utf-8")
        readme = EXAMPLES_README.read_text(encoding="utf-8")

        self.assertIn("add_subdirectory(notebook-pages)", cmake)
        self.assertIn("kua_add_extension(kua_notebook_pages_example", example_cmake)
        self.assertIn("SOURCES notebook_pages.c", example_cmake)
        self.assertIn('extension-id = "org.kicad-unstable-api.notebook-pages-example"', manifest)
        self.assertIn("[Notebook pages](c/notebook-pages/README.md)", readme)
        subprojects = re.findall(r"^add_subdirectory\\(([^)]+)\\)", cmake, re.MULTILINE)
        self.assertEqual(len(subprojects), len(re.findall(r"\\| \\[[^\\]]+\\]\\(c/[^)]+/README\\.md\\) \\|", readme)))
        self.assertIn(f"all {len(subprojects)} C11 example subprojects", readme)
        self.assertIn(f"the {len(subprojects)} focused examples", readme)
        for subproject in subprojects:
            self.assertIn(f"(c/{subproject}/README.md)", readme)
        self.assertTrue((EXAMPLE_DIR / "README.md").is_file())


if __name__ == "__main__":
    unittest.main()
