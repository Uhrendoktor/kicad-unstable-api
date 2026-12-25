"""Keep ui_symbol_editor_open linked to a safe, opt-in C11 example."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "extension_api.h"
REFERENCE = ROOT / "docs" / "api" / "reference.md"
GUIDE = ROOT / "docs" / "api" / "README.md"
CATALOG = ROOT / "docs" / "api-capability-catalog.md"
EXAMPLE = ROOT / "examples" / "c" / "window-hierarchy-inspector"
SOURCE = EXAMPLE / "window_hierarchy_inspector.c"
README = EXAMPLE / "README.md"
CMAKE = EXAMPLE / "CMakeLists.txt"

OPERATION = "ui_symbol_editor_open"
EXAMPLE_SOURCE = "examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c"
OPTION = "KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR"


def preceding_doxygen_comment(source: str, position: int) -> str:
    prefix = source[:position].rstrip()
    if not prefix.endswith("*/"):
        return ""
    return prefix[prefix.rfind("/**") :]


class SymbolEditorOpenExampleTests(unittest.TestCase):
    def test_api_operation_links_the_existing_buildable_c_example(self) -> None:
        header = HEADER.read_text(encoding="utf-8")
        declaration = re.search(
            r"(?m)^\s*uint64_t\s*\(\s*\*ui_symbol_editor_open\s*\)\s*\(",
            header,
        )
        self.assertIsNotNone(declaration)
        comment = preceding_doxygen_comment(header, declaration.start())
        self.assertIn(f"@example {EXAMPLE_SOURCE}", comment)
        self.assertTrue((ROOT / EXAMPLE_SOURCE).is_file())

    def test_example_is_opt_in_and_enumerates_only_the_returned_opaque_root(self) -> None:
        source = SOURCE.read_text(encoding="utf-8")
        cmake = CMAKE.read_text(encoding="utf-8")
        self.assertIn(f"#ifndef {OPTION}", source)
        self.assertIn(f"#if {OPTION}", source)
        self.assertIn("g_host->editor->ui_symbol_editor_open(eeschema_frame)", source)
        self.assertIn("inspect_editor_windows(symbol_editor_root, KUA_EDITOR_SYMBOL_EDITOR)", source)
        self.assertIn("ui_window_get_top_level_windows", source)
        self.assertRegex(
            cmake,
            rf"option\({OPTION}[\s\S]*?OFF\)",
        )
        self.assertIn(f"target_compile_definitions(kua_window_hierarchy_inspector PRIVATE {OPTION}=1)", cmake)
        self.assertIn("add_library(kua_window_hierarchy_symbol_editor_compile_check OBJECT", cmake)
        self.assertIn("add_dependencies(kua_window_hierarchy_symbol_editor_compile_check kua_window_hierarchy_inspector)", cmake)
        self.assertIn(f"{OPTION}=1", cmake[cmake.index("add_library(kua_window_hierarchy_symbol_editor_compile_check"):])

    def test_documentation_does_not_claim_symbol_content_load_or_save(self) -> None:
        readme = README.read_text(encoding="utf-8").lower()
        reference = REFERENCE.read_text(encoding="utf-8")
        guide = GUIDE.read_text(encoding="utf-8").lower()
        catalog = CATALOG.read_text(encoding="utf-8")
        for phrase in ("does not load", "select", "save", "library symbol"):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase, readme)
        self.assertIn("opt-in C11 window hierarchy inspector", reference)
        self.assertIn("does not load or select a library symbol", reference)
        self.assertIn("ui_symbol_editor_open", guide)
        self.assertIn("does not load or select a library symbol", guide)
        self.assertIn("[C11 window hierarchy inspector](../examples/c/window-hierarchy-inspector/README.md)", catalog)
        self.assertIn("it does not load or edit a library symbol", catalog)

    def test_source_has_no_native_symbol_or_wx_type_dependency(self) -> None:
        source = SOURCE.read_text(encoding="utf-8")
        for native_name in ("KIWAY", "SYMBOL_EDIT_FRAME", "LIB_SYMBOL", "wxWindow"):
            with self.subTest(native_name=native_name):
                self.assertNotIn(native_name, source)


if __name__ == "__main__":
    unittest.main()
