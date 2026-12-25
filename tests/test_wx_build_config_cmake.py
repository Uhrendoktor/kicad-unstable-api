"""Guard the wxWidgets build-metadata export and consumption path."""

from __future__ import annotations

import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class WxBuildConfigIntegrationTests(unittest.TestCase):
    def test_cmake_helper_consumes_and_checks_exported_metadata(self) -> None:
        helper = (ROOT / "cmake" / "KuaExtension.cmake").read_text(encoding="utf-8")
        root_cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")

        self.assertIn("function(kua_apply_wx_build_config target config_file)", helper)
        self.assertIn("schema_version", helper)
        self.assertIn("compiler_id", helper)
        self.assertIn("compiler_version", helper)
        self.assertIn("build_type", helper)
        self.assertIn("wxWidgets compiler path mismatch", helper)
        self.assertIn("CMAKE_SYSTEM_PROCESSOR", helper)
        self.assertIn("runtime_abi_options", helper)
        self.assertIn("target_link_libraries", helper)
        self.assertIn("static wxWidgets is unsupported", helper)
        self.assertIn("Debug wxWidgets cannot be used", helper)
        self.assertIn("KUA_WX_BUILD_CONFIG", root_cmake)
        self.assertNotIn("find_package(wxWidgets", root_cmake)

    def test_cpp_example_uses_metadata_instead_of_system_discovery(self) -> None:
        example = (ROOT / "examples" / "cpp" / "CMakeLists.txt").read_text(encoding="utf-8")
        source = (ROOT / "examples" / "cpp" / "wx_panel_extension.cpp").read_text(encoding="utf-8")
        helper = (ROOT / "cmake" / "KuaExtension.cmake").read_text(encoding="utf-8")

        self.assertIn("kua_apply_wx_build_config(kua_cpp_wxwidgets_example", example)
        self.assertNotIn("find_package(wxWidgets", example)
        self.assertNotIn("wx/version.h", source)
        self.assertNotIn("KUA_EXPECTED_WX_", source)
        self.assertNotIn("KUA_EXPECTED_WX_", helper)
        self.assertIn("set(_definitions ${_wx_definitions} ${_abi_definitions})", helper)

    def test_exact_editor_workflow_exports_and_supplies_metadata(self) -> None:
        workflow = (ROOT / ".github" / "workflows" / "native-loader.yml").read_text(encoding="utf-8")
        self.assertIn("tools/export_wx_build_config.py", workflow)
        self.assertIn("CMakeCache.txt", workflow)
        self.assertIn("compile_commands.json", workflow)
        self.assertIn("-DKUA_WX_BUILD_CONFIG=", workflow)


if __name__ == "__main__":
    unittest.main()
