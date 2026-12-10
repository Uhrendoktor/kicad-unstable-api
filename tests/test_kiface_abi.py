"""Unit tests for KIFACE adapter vtable forwarding order and test-layer boundaries."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from tools.verify_kiface_abi import (
    adapter_override_names,
    tested_dispatch_names,
    virtual_method_names,
)


class KifaceAbiTests(unittest.TestCase):
    def test_adapter_overrides_follow_the_test_kiface_contract_vtable_order(self) -> None:
        test_contract = (ROOT / "tests" / "native" / "test_kiface_contract.hpp").read_text(
            encoding="utf-8"
        )
        adapter = (ROOT / "src" / "kiface_adapter.cpp").read_text(encoding="utf-8")
        proxy_runtime = (ROOT / "src" / "kiface_proxy.cpp").read_text(encoding="utf-8")
        required = [name for name in virtual_method_names(test_contract) if name != "~KIFACE"]
        self.assertIn("class KIFACE_PROXY", adapter)
        self.assertNotIn("class KIFACE_PROXY", proxy_runtime)
        self.assertEqual(adapter_override_names(adapter), required)

    def test_adapter_unit_test_dispatches_every_forwarded_virtual_method(self) -> None:
        test_contract = (ROOT / "tests" / "native" / "test_kiface_contract.hpp").read_text(
            encoding="utf-8"
        )
        adapter_test = (ROOT / "tests" / "native" / "test_kiface_adapter.cpp").read_text(
            encoding="utf-8"
        )
        required = {name for name in virtual_method_names(test_contract) if name != "~KIFACE"}
        self.assertEqual(tested_dispatch_names(adapter_test), required)

    def test_production_proxy_sources_have_no_synthetic_abi_branch(self) -> None:
        source_paths = (
            "src/kiface_proxy.cpp",
            "src/editor_api.cpp",
            "src/property_grid_api.cpp",
            "src/property_grid_api.h",
            "src/aui_api.cpp",
            "src/menu_api.cpp",
            "src/window_api.cpp",
            "src/overlay_api.cpp",
            "CMakeLists.txt",
        )
        for relative_path in source_paths:
            with self.subTest(path=relative_path):
                content = (ROOT / relative_path).read_text(encoding="utf-8")
                self.assertNotIn("KUA_SYNTHETIC_ABI", content)

    def test_cmake_does_not_build_removed_synthetic_proxy_targets(self) -> None:
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        for target in (
            "kua_proxy_eeschema", "kua_proxy_pcbnew", "kua_original_eeschema",
            "kua_original_pcbnew", "kua_test_extension", "kua_proxy_test_host",
        ):
            with self.subTest(target=target):
                self.assertNotIn(target, cmake)


if __name__ == "__main__":
    unittest.main()
