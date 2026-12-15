"""Guard the C++/wxWidgets example's manifest against platform suffix drift."""

from __future__ import annotations

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
EXAMPLE_DIR = ROOT / "examples" / "cpp"
EXAMPLE_CMAKE = EXAMPLE_DIR / "CMakeLists.txt"
EXAMPLE_MANIFEST = EXAMPLE_DIR / "kua-plugin.toml.in"
EXTENSION_HELPER = ROOT / "cmake" / "KuaExtension.cmake"
NATIVE_WORKFLOW = ROOT / ".github" / "workflows" / "native-loader.yml"


class CppWxWidgetsExampleTests(unittest.TestCase):
    def test_manifest_suffix_matches_the_module_suffix_on_each_platform(self) -> None:
        cmake = EXAMPLE_CMAKE.read_text(encoding="utf-8")
        helper = EXTENSION_HELPER.read_text(encoding="utf-8")
        manifest = EXAMPLE_MANIFEST.read_text(encoding="utf-8")

        example_suffix_map = re.compile(
            r'if\s*\(WIN32\)\s*'
            r'set\(KUA_MODULE_SUFFIX\s+"\.dll"\)\s*'
            r'elseif\s*\(APPLE\)\s*'
            r'set\(KUA_MODULE_SUFFIX\s+"\.dylib"\)\s*'
            r'else\s*\(\)\s*'
            r'set\(KUA_MODULE_SUFFIX\s+"\.so"\)\s*'
            r'endif\s*\(\)',
            re.DOTALL,
        )
        helper_suffix_map = re.compile(
            r'if\s*\(WIN32\)\s*'
            r'set\(_kua_suffix\s+"\.dll"\)\s*'
            r'elseif\s*\(APPLE\)\s*'
            r'set\(_kua_suffix\s+"\.dylib"\)\s*'
            r'endif\s*\(\)',
            re.DOTALL,
        )

        self.assertRegex(cmake, example_suffix_map)
        self.assertRegex(helper, helper_suffix_map)
        self.assertIn('set(_kua_suffix ".so")', helper)
        self.assertIn('SUFFIX "${_kua_suffix}"', helper)
        self.assertIn('OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions"', cmake)
        self.assertIn('extension-modules = ["native/extensions/kua_cpp_wxwidgets_example@KUA_MODULE_SUFFIX@"]', manifest)
        self.assertEqual(manifest.count("@KUA_MODULE_SUFFIX@"), 1)

        expected_module_prefix = "native/extensions/kua_cpp_wxwidgets_example"
        for suffix in (".dll", ".dylib", ".so"):
            with self.subTest(suffix=suffix):
                rendered_manifest = manifest.replace("@KUA_MODULE_SUFFIX@", suffix)
                self.assertIn(f'extension-modules = ["{expected_module_prefix}{suffix}"]', rendered_manifest)
                self.assertNotIn("@KUA_MODULE_SUFFIX@", rendered_manifest)

    def test_cpp_example_tracks_each_parent_and_revokes_destroy_handlers(self) -> None:
        source = (EXAMPLE_DIR / "wx_panel_extension.cpp").read_text(encoding="utf-8")
        runner = (ROOT / "tools" / "smoke_real_kicad.py").read_text(encoding="utf-8")
        workflow = NATIVE_WORKFLOW.read_text(encoding="utf-8")

        self.assertIn("std::unordered_map<wxWindow*, std::shared_ptr<PanelState>>", source)
        self.assertIn("wxWeakRef<wxWindow> parent", source)
        self.assertIn("wxWeakRef<wxPanel> panel", source)
        self.assertIn("borrowed_parent.get() == nullptr", source)
        self.assertIn("wxEVT_DESTROY, &PanelState::on_parent_destroy", source)
        self.assertIn("wxEVT_DESTROY, &PanelState::on_panel_destroy", source)
        self.assertIn("wxEVT_BUTTON, &PanelState::on_button", source)
        self.assertIn("revoke_parent_destroy_handler", source)
        self.assertIn("revoke_panel_destroy_handler", source)
        self.assertIn("revoke_button_handler", source)
        self.assertNotIn("wxDialog", source)
        self.assertIn("--cpp-wx-example-extension", runner)
        self.assertIn("KUA_WX_LIFECYCLE_SMOKE", runner)
        self.assertIn("--cpp-wx-example-extension", workflow)
        self.assertIn("--require-cpp-wx-lifecycle", workflow)

    def test_pinned_wx_build_compiles_the_example_target(self) -> None:
        root_cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        workflow = NATIVE_WORKFLOW.read_text(encoding="utf-8")

        self.assertIn("if(KUA_SMOKE_WITH_WX)", root_cmake)
        self.assertIn("add_subdirectory(examples/cpp)", root_cmake)
        self.assertIn("-DKUA_SMOKE_WITH_WX=ON", workflow)
        self.assertIn("kua_cpp_wxwidgets_example", workflow)


if __name__ == "__main__":
    unittest.main()
