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

        self.assertIn("kua_add_extension(kua_cpp_wxwidgets_example STAGE WX", cmake)
        self.assertIn('set(_kua_manifest "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml")', helper)
        self.assertIn('configure_file("${_kua_manifest}" "${_staged_manifest}" COPYONLY)', helper)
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
        self.assertIn('set(KUA_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions")', helper)

    def test_cpp_wx_fallback_checks_destroy_result_and_deferred_weakref(self) -> None:
        source = (EXAMPLE_DIR / "wx_panel_extension.cpp").read_text(encoding="utf-8")
        runner = (ROOT / "tools" / "smoke_real_kicad.py").read_text(encoding="utf-8")
        validator = (ROOT / "tools" / "validate_real_kicad_diagnostics.py").read_text(encoding="utf-8")
        workflow = NATIVE_WORKFLOW.read_text(encoding="utf-8")

        self.assertIn("native_panel->Destroy() ? 1 : 0", source)
        self.assertIn("struct FallbackDestroyVerifier final : wxTimer", source)
        self.assertIn("const wxWeakRef<wxPanel> weak_probe_panel = state->panel", source)
        self.assertIn("const wxWeakRef<wxPanel> weak_probe_parent(probe_parent)", source)
        self.assertIn("probe_parent_destroy_requested=1", validator)
        self.assertIn("probe_parent_destroyed=1", validator)
        self.assertIn("const wxWeakRef<wxWindow> weak_host_parent(state->borrowed_parent.get())", source)
        self.assertIn("weak_host_parent.get() != nullptr", source)
        self.assertIn("fallback_probe_records_completed", source)

        self.assertIn("panel.get() == nullptr", source)
        self.assertIn("borrowed_parent_alive_after", source)
        self.assertIn("g_fallback_verifiers.push_back(verifier)", source)
        self.assertIn("g_panels.erase(found);", source)
        self.assertNotIn("g_panels.erase(found) == 1", source)
        self.assertIn("panel_destroyed=1", validator)
        self.assertIn("borrowed_parent_alive_after=1", validator)
        self.assertIn("--cpp-wx-example-extension", runner)
        self.assertIn("KUA_WX_LIFECYCLE_SMOKE", runner)
        self.assertIn("--require-cpp-wx-lifecycle", workflow)
        expected_module_path = "--cpp-wx-example-extension build/smoke-extension/examples/cpp/native/extensions/kua_cpp_wxwidgets_example.so"
        self.assertIn(expected_module_path, workflow)
        cpp_example_cmake = (EXAMPLE_DIR / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("kua_add_extension(kua_cpp_wxwidgets_example STAGE WX", cpp_example_cmake)
        self.assertTrue(expected_module_path.endswith("/examples/cpp/native/extensions/kua_cpp_wxwidgets_example.so"))


    def test_lifecycle_page_explains_matching_wx_runtime_and_borrowed_parent(self) -> None:
        source = (EXAMPLE_DIR / "wx_panel_extension.cpp").read_text(encoding="utf-8")
        page = source.split("@page kua_cpp_wx_parent_lifecycle", 1)[1].split("*/", 1)[0]
        normalized = " ".join(line.lstrip(" *").strip() for line in page.splitlines())
        self.assertIn(
            "The extension creates one child panel per editor root and is compiled against "
            "the exact wxWidgets build selected for the host runtime.",
            normalized,
        )
        self.assertIn(
            "The host owns the editor parent; the extension must never delete, reparent or retain it "
            "beyond the documented borrowed-window lifetime.",
            normalized,
        )
        self.assertNotIn("The host owns the editor The example is compiled", normalized)

    def test_pinned_wx_build_compiles_the_example_target(self) -> None:
        root_cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        workflow = NATIVE_WORKFLOW.read_text(encoding="utf-8")

        self.assertIn("if(KUA_SMOKE_WITH_WX)", root_cmake)
        self.assertIn("add_subdirectory(examples/cpp)", root_cmake)
        self.assertIn("-DKUA_SMOKE_WITH_WX=ON", workflow)
        self.assertIn("kua_cpp_wxwidgets_example", workflow)


if __name__ == "__main__":
    unittest.main()
