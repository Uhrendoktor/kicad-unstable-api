"""Keep public plugin-registration macros tied to their callback contracts and examples."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "include" / "kicad_unstable_api" / "plugin_metadata.h"
ROOT_CMAKE = ROOT / "CMakeLists.txt"
C_EXAMPLE = ROOT / "examples" / "c" / "window-hierarchy-inspector" / "window_hierarchy_inspector.c"
C_EXAMPLE_CMAKE = ROOT / "examples" / "c" / "window-hierarchy-inspector" / "CMakeLists.txt"
CPP_EXAMPLE = ROOT / "examples" / "cpp" / "wx_panel_extension.cpp"
CPP_EXAMPLE_CMAKE = ROOT / "examples" / "cpp" / "CMakeLists.txt"
C_MACRO_TEST = ROOT / "tests" / "native" / "test_plugin_macro.c"
CPP_MACRO_TEST = ROOT / "tests" / "native" / "test_plugin_macro.cpp"


def doxygen_comment_before(source: str, declaration_pattern: str) -> str:
    """Return the Doxygen block immediately preceding a public macro declaration."""
    declaration = re.search(declaration_pattern, source, re.MULTILINE)
    if declaration is None:
        raise AssertionError(f"Missing public macro declaration: {declaration_pattern}")

    prefix = source[: declaration.start()].rstrip()
    if not prefix.endswith("*/"):
        raise AssertionError(f"Macro has no immediately preceding Doxygen block: {declaration_pattern}")

    comment_start = prefix.rfind("/**")
    if comment_start < 0:
        raise AssertionError(f"Macro has no Doxygen opening marker: {declaration_pattern}")
    return prefix[comment_start:]


class PluginMetadataDocumentationTests(unittest.TestCase):
    def test_custom_initializer_macro_documents_each_argument_and_buildable_examples(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        comment = doxygen_comment_before(
            source,
            r"^#define KUA_DEFINE_PLUGIN_WITH_INIT\(",
        )

        self.assertIn("@brief", comment)
        self.assertIn("@details", comment)
        self.assertEqual(
            re.findall(r"@param\s+([A-Za-z_]\w*)", comment),
            ["INITIALIZE", "EDITOR_WINDOW_CREATED", "EDITOR_RESET", "SHUTDOWN"],
        )
        for phrase in ("nonzero", "zero", "GUI thread", "callback-scoped", "host shutdown"):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase.lower(), comment.lower())

        self.assertIn("@example examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c", comment)
        self.assertIn("@see examples/cpp/wx_panel_extension.cpp", comment)

        c_example = C_EXAMPLE.read_text(encoding="utf-8")
        cpp_example = CPP_EXAMPLE.read_text(encoding="utf-8")
        self.assertRegex(c_example, r"KUA_DEFINE_PLUGIN_WITH_INIT\s*\(")
        self.assertRegex(cpp_example, r"KUA_DEFINE_PLUGIN_WITH_INIT\s*\(")
        self.assertIn("SOURCES window_hierarchy_inspector.c", C_EXAMPLE_CMAKE.read_text(encoding="utf-8"))
        self.assertIn("SOURCES wx_panel_extension.cpp", CPP_EXAMPLE_CMAKE.read_text(encoding="utf-8"))

    def test_default_initializer_macro_documents_each_argument_and_compiled_usage(self) -> None:
        source = HEADER.read_text(encoding="utf-8")
        comment = doxygen_comment_before(source, r"^#define KUA_DEFINE_PLUGIN\(")

        self.assertIn("@brief", comment)
        self.assertIn("@details", comment)
        self.assertEqual(
            re.findall(r"@param\s+([A-Za-z_]\w*)", comment),
            ["EDITOR_WINDOW_CREATED", "EDITOR_RESET", "SHUTDOWN"],
        )
        for phrase in ("always succeeds", "KUA_DEFINE_PLUGIN_WITH_INIT", "when unused"):
            with self.subTest(phrase=phrase):
                self.assertIn(phrase.lower(), comment.lower())
        self.assertGreaterEqual(comment.count("`0`"), 3)

        self.assertIn("@example tests/native/test_plugin_macro.c", comment)
        c_test = C_MACRO_TEST.read_text(encoding="utf-8")
        self.assertRegex(c_test, r"KUA_DEFINE_PLUGIN\s*\(")
        root_cmake = ROOT_CMAKE.read_text(encoding="utf-8")
        self.assertIn("add_executable(kua_plugin_macro_c_test tests/native/test_plugin_macro.c)", root_cmake)
        self.assertIn("add_test(NAME c_plugin_registration_macro COMMAND kua_plugin_macro_c_test)", root_cmake)

    def test_custom_initializer_cpp_macro_call_site_is_compiled_by_the_wx_build(self) -> None:
        cpp_test = CPP_MACRO_TEST.read_text(encoding="utf-8")
        self.assertRegex(cpp_test, r"KUA_DEFINE_PLUGIN_WITH_INIT\s*\(")
        self.assertIn("add_executable(kua_plugin_macro_cpp_test tests/native/test_plugin_macro.cpp)", ROOT_CMAKE.read_text(encoding="utf-8"))
        self.assertIn("add_test(NAME cpp_plugin_registration_macro COMMAND kua_plugin_macro_cpp_test)", ROOT_CMAKE.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
