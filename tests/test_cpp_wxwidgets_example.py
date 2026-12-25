"""Guard the C++/wxWidgets example's extensionless source manifest."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
EXAMPLE_DIR = ROOT / "examples" / "cpp"
EXAMPLE_CMAKE = EXAMPLE_DIR / "CMakeLists.txt"
EXAMPLE_MANIFEST = EXAMPLE_DIR / "kua-plugin.toml"
EXTENSION_HELPER = ROOT / "cmake" / "KuaExtension.cmake"
NATIVE_WORKFLOW = ROOT / ".github" / "workflows" / "native-loader.yml"


class CppWxWidgetsExampleTests(unittest.TestCase):
    def test_source_manifest_is_copied_without_cmake_suffix_substitution(self) -> None:
        cmake = EXAMPLE_CMAKE.read_text(encoding="utf-8")
        helper = EXTENSION_HELPER.read_text(encoding="utf-8")
        manifest = EXAMPLE_MANIFEST.read_text(encoding="utf-8")

        self.assertIn(
            'configure_file(\n'
            '    "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml"\n'
            '    "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"\n'
            '    COPYONLY\n)',
            cmake,
        )
        self.assertIn(
            'extension-modules = ["native/extensions/kua_cpp_wxwidgets_example"]',
            manifest,
        )
        self.assertNotIn("@KUA_MODULE_SUFFIX@", manifest)
        self.assertFalse((EXAMPLE_DIR / "kua-plugin.toml.in").exists())
        self.assertEqual(list((ROOT / "examples").rglob("*.toml.in")), [])

        self.assertIn('set(_kua_suffix ".so")', helper)
        self.assertIn('set(_kua_suffix ".dll")', helper)
        self.assertIn('set(_kua_suffix ".dylib")', helper)
        self.assertIn('SUFFIX "${_kua_suffix}"', helper)
        self.assertIn('OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions"', cmake)

    def test_pinned_wx_build_compiles_the_example_target(self) -> None:
        root_cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        workflow = NATIVE_WORKFLOW.read_text(encoding="utf-8")

        self.assertIn("if(KUA_SMOKE_WITH_WX)", root_cmake)
        self.assertIn("add_subdirectory(examples/cpp)", root_cmake)
        self.assertIn("-DKUA_SMOKE_WITH_WX=ON", workflow)
        self.assertIn("kua_cpp_wxwidgets_example", workflow)


if __name__ == "__main__":
    unittest.main()
